#include "packages/core/json_codec.h"

#include "base/package_api.h"

#include "base/internal/rc.h"

#include <cmath>
#include <cstdint>
#include <limits>
#include <utility>

namespace {

using JsonArrayPtr = std::unique_ptr<array_t, decltype(&free_array)>;

JsonArrayPtr make_array_guard(int size) {
  return JsonArrayPtr(allocate_array(size), &free_array);
}

}  // namespace

bool json_codec_svalue_to_plain(const svalue_t* value, nlohmann::json* out, int depth) {
  if (value == nullptr || out == nullptr || depth > kJsonCodecMaxDepth) {
    return false;
  }

  switch (value->type) {
    case T_NUMBER:
      *out = value->u.number;
      return true;
    case T_REAL:
      // JSON has no NaN or infinity; both encode as null, which is what
      // nlohmann's dump() would have emitted on its own.
      *out = std::isfinite(value->u.real) ? nlohmann::json(value->u.real) : nlohmann::json(nullptr);
      return true;
    case T_STRING:
      // The value carries an explicit length, so an embedded NUL becomes
      // \u0000 instead of silently truncating the string.
      *out = value->u.string ? nlohmann::json(std::string(value->u.string, SVALUE_STRLEN(value)))
                             : nlohmann::json("");
      return true;
    case T_ARRAY: {
      nlohmann::json items = nlohmann::json::array();
      for (int i = 0; i < value->u.arr->size; i++) {
        nlohmann::json item;
        if (!json_codec_svalue_to_plain(&value->u.arr->item[i], &item, depth + 1)) {
          return false;
        }
        items.push_back(std::move(item));
      }
      *out = std::move(items);
      return true;
    }
    case T_MAPPING: {
      nlohmann::json object = nlohmann::json::object();
      for (size_t bucket = 0; bucket < mapping_bucket_count(value->u.map); bucket++) {
        for (auto* node = value->u.map->table[bucket]; node; node = node->next) {
          const svalue_t* key = &node->values[0];
          if (key->type != T_STRING || key->u.string == nullptr) {
            return false;
          }
          nlohmann::json item;
          if (!json_codec_svalue_to_plain(&node->values[1], &item, depth + 1)) {
            return false;
          }
          object[std::string(key->u.string, SVALUE_STRLEN(key))] = std::move(item);
        }
      }
      *out = std::move(object);
      return true;
    }
    case T_OBJECT:
      // obname already carries the leading slash; add_slash() here produced a
      // double slash and therefore a path that does not name the object.
      *out = (!value->u.ob || (value->u.ob->flags & O_DESTRUCTED))
                 ? nlohmann::json(nullptr)
                 : nlohmann::json(std::string(value->u.ob->obname));
      return true;
    default:
      *out = nullptr;
      return true;
  }
}

bool json_codec_string_is_lpc_safe(const std::string& value) {
  const auto max_string_length = CONFIG_INT(__MAX_STRING_LENGTH__);
  return max_string_length > 0 && value.size() <= static_cast<size_t>(max_string_length) &&
         value.find('\0') == std::string::npos;
}

bool json_codec_value_is_lpc_safe(const nlohmann::json& value, int depth) {
  if (depth > kJsonCodecMaxDepth) {
    return false;
  }
  if (value.is_object()) {
    const auto max_array_size = CONFIG_INT(__MAX_ARRAY_SIZE__);
    const auto max_mapping_size = CONFIG_INT(__MAX_MAPPING_SIZE__);
    if (max_array_size < 0 || max_mapping_size < 0 ||
        value.size() > static_cast<size_t>(max_array_size) ||
        value.size() > static_cast<size_t>(max_mapping_size) ||
        value.size() > static_cast<size_t>(std::numeric_limits<int>::max())) {
      return false;
    }
    for (const auto& entry : value.items()) {
      if (!json_codec_string_is_lpc_safe(entry.key()) ||
          !json_codec_value_is_lpc_safe(entry.value(), depth + 1)) {
        return false;
      }
    }
    return true;
  }
  if (value.is_array()) {
    const auto max_array_size = CONFIG_INT(__MAX_ARRAY_SIZE__);
    if (max_array_size < 0 || value.size() > static_cast<size_t>(max_array_size) ||
        value.size() > static_cast<size_t>(std::numeric_limits<int>::max())) {
      return false;
    }
    for (const auto& item : value) {
      if (!json_codec_value_is_lpc_safe(item, depth + 1)) {
        return false;
      }
    }
    return true;
  }
  if (value.is_string()) {
    return json_codec_string_is_lpc_safe(value.get_ref<const std::string&>());
  }
  if (value.is_number_unsigned()) {
    // LPC_INT is signed; an unsigned value above its range has no LPC number.
    return value.get<std::uint64_t>() <=
           static_cast<std::uint64_t>(std::numeric_limits<LPC_INT>::max());
  }
  return value.is_null() || value.is_boolean() || value.is_number_integer() ||
         value.is_number_float();
}

void json_codec_plain_to_svalue(const nlohmann::json& value, svalue_t* out) {
  svalue_t sv = {};

  if (value.is_object()) {
    const auto count = static_cast<int>(value.size());
    JsonArrayPtr keys = make_array_guard(count);
    JsonArrayPtr values = make_array_guard(count);
    int i = 0;
    for (const auto& entry : value.items()) {
      keys.get()->item[i].type = T_STRING;
      keys.get()->item[i].subtype = STRING_MALLOC;
      keys.get()->item[i].u.string = string_copy(entry.key().c_str(), "json_codec: key");

      svalue_t item = {};
      json_codec_plain_to_svalue(entry.value(), &item);
      assign_svalue_no_free(&values.get()->item[i], &item);
      free_svalue(&item, "json_codec: value");
      i++;
    }

    sv.type = T_MAPPING;
    sv.u.map = mkmapping(keys.get(), values.get());
    *out = sv;
    return;
  }
  if (value.is_array()) {
    JsonArrayPtr items = make_array_guard(static_cast<int>(value.size()));
    for (size_t i = 0; i < value.size(); i++) {
      svalue_t item = {};
      json_codec_plain_to_svalue(value[i], &item);
      assign_svalue_no_free(&items.get()->item[i], &item);
      free_svalue(&item, "json_codec: array item");
    }
    sv.type = T_ARRAY;
    sv.u.arr = items.release();
    *out = sv;
    return;
  }
  if (value.is_string()) {
    sv.type = T_STRING;
    sv.subtype = STRING_MALLOC;
    sv.u.string = string_copy(value.get_ref<const std::string&>().c_str(), "json_codec: string");
    *out = sv;
    return;
  }
  if (value.is_boolean()) {
    sv.type = T_NUMBER;
    sv.u.number = value.get<bool>() ? 1 : 0;
    *out = sv;
    return;
  }
  if (value.is_number_unsigned()) {
    sv.type = T_NUMBER;
    sv.u.number = static_cast<LPC_INT>(value.get<std::uint64_t>());
    *out = sv;
    return;
  }
  if (value.is_number_integer()) {
    sv.type = T_NUMBER;
    sv.u.number = value.get<LPC_INT>();
    *out = sv;
    return;
  }
  if (value.is_number_float()) {
    sv.type = T_REAL;
    sv.u.real = value.get<LPC_FLOAT>();
    *out = sv;
    return;
  }

  // null, and nothing else can reach here after the safety check.
  sv.type = T_NUMBER;
  sv.u.number = 0;
  *out = sv;
}
