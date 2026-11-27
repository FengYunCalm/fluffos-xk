#include "base/package_api.h"

#include "packages/core/file.h"
#include "packages/core/json.h"

#include "vm/internal/base/interpret.h"
#include "vm/frozen_value.h"

#include <nlohmann/json.hpp>

#include <cmath>
#include <cstdlib>
#include <cstdint>
#include <cstdio>
#include <limits>
#include <string>

namespace {
constexpr int k_max_json_depth = 20;

void append_frozen_json_string(const char* value, size_t length, std::string* out) {
  constexpr char k_hex_digits[] = "0123456789abcdef";
  out->push_back('"');
  for (size_t i = 0; i < length; i++) {
    const auto byte = static_cast<unsigned char>(value[i]);
    switch (byte) {
      case '\\':
        out->append("\\\\");
        break;
      case '"':
        out->append("\\\"");
        break;
      case '\b':
        out->append("\\b");
        break;
      case '\f':
        out->append("\\f");
        break;
      case '\n':
        out->append("\\n");
        break;
      case '\r':
        out->append("\\r");
        break;
      case '\t':
        out->append("\\t");
        break;
      default:
        if (byte <= 0x1f) {
          out->append("\\u00");
          out->push_back(k_hex_digits[byte >> 4]);
          out->push_back(k_hex_digits[byte & 0x0f]);
        } else {
          out->push_back(static_cast<char>(byte));
        }
        break;
    }
  }
  out->push_back('"');
}

void append_frozen_json_value(const svalue_t* value, int depth, std::string* out) {
  if (depth > k_max_json_depth) {
    error("json_encode_frozen: Maximum JSON nesting depth exceeded.\n");
  }

  switch (value->type) {
    case T_NUMBER:
      out->append(std::to_string(value->u.number));
      return;
    case T_REAL: {
      if (!std::isfinite(value->u.real)) {
        out->append("null", 4);
        return;
      }
      // Shortest decimal that parses back to the same float, matching what
      // std/json.c's json_encode() produces (the two must agree).
      char buffer[128];
      bool written = false;
      for (int digits = 1; digits <= 17; digits++) {
        std::snprintf(buffer, sizeof(buffer), "%.*f", digits, value->u.real);
        char* end = nullptr;
        const double parsed = std::strtod(buffer, &end);
        if (end != nullptr && *end == '\0' && parsed == value->u.real) {
          written = true;
          break;
        }
      }
      if (!written) {
        std::snprintf(buffer, sizeof(buffer), "%.17f", value->u.real);
      }
      out->append(buffer);
      return;
    }
    case T_STRING:
      append_frozen_json_string(value->u.string ? value->u.string : "",
                                value->u.string ? SVALUE_STRLEN(value) : 0, out);
      return;
    case T_ARRAY:
      out->push_back('[');
      for (int i = 0; i < value->u.arr->size; i++) {
        if (i > 0) {
          out->push_back(',');
        }
        append_frozen_json_value(&value->u.arr->item[i], depth + 1, out);
      }
      out->push_back(']');
      return;
    case T_MAPPING: {
      bool first = true;
      int bucket = value->u.map->table_size;
      out->push_back('{');
      do {
        for (auto* node = value->u.map->table[bucket]; node; node = node->next) {
          if (!first) {
            out->push_back(',');
          }
          first = false;
          auto* key = &node->values[0];
          append_frozen_json_string(key->u.string ? key->u.string : "",
                                    key->u.string ? SVALUE_STRLEN(key) : 0, out);
          out->push_back(':');
          append_frozen_json_value(&node->values[1], depth + 1, out);
        }
      } while (bucket-- > 0);
      out->push_back('}');
      return;
    }
    default:
      error(
          "json_encode_frozen: value must contain only numbers, strings, arrays, and string-key mappings.\n");
  }
}

nlohmann::json svalue_to_plain_json(const svalue_t* sv, int depth) {
  if (depth > k_max_json_depth) {
    error("write_json: Maximum JSON nesting depth exceeded.\n");
  }

  switch (sv->type) {
    case T_NUMBER:
      return sv->u.number;
    case T_REAL:
      return sv->u.real;
    case T_STRING:
      if (!sv->u.string) {
        return "";
      }
      return std::string(sv->u.string);
    case T_ARRAY: {
      nlohmann::json arr = nlohmann::json::array();
      for (int i = 0; i < sv->u.arr->size; i++) {
        arr.push_back(svalue_to_plain_json(&sv->u.arr->item[i], depth + 1));
      }
      return arr;
    }
    case T_MAPPING: {
      nlohmann::json obj = nlohmann::json::object();
      for_each_mapping_entry(sv->u.map, [&](mapping_node_t* node) {
        if (node->values[0].type != T_STRING) {
          error("write_json: mapping key must be string.\n");
        }
        obj[std::string(node->values[0].u.string)] =
            svalue_to_plain_json(&node->values[1], depth + 1);
      });
      return obj;
    }
    case T_OBJECT: {
      if (!sv->u.ob || (sv->u.ob->flags & O_DESTRUCTED)) {
        return nullptr;
      }
      char* name = add_slash(sv->u.ob->obname);
      std::string result(name);
      FREE_MSTR(name);
      return result;
    }
    default:
      return nullptr;
  }
}

bool json_string_is_lpc_safe(const std::string& value) {
  const auto max_string_length = CONFIG_INT(__MAX_STRING_LENGTH__);
  return value.size() <= static_cast<size_t>(max_string_length) &&
         value.find('\0') == std::string::npos;
}

// read_json must not import values that LPC containers cannot represent:
// oversized containers, strings with embedded NUL bytes, or nesting deeper than
// the conversion below can recurse. Without the depth bound, a hostile document
// would blow the C stack before json_to_svalue_plain() ever ran.
bool json_value_is_lpc_safe(const nlohmann::json& value, int depth = 0) {
  if (depth > k_max_json_depth) {
    return false;
  }
  if (value.is_object()) {
    const auto max_array_size = CONFIG_INT(__MAX_ARRAY_SIZE__);
    const auto max_mapping_size = CONFIG_INT(__MAX_MAPPING_SIZE__);
    if (value.size() > static_cast<size_t>(max_array_size) ||
        value.size() > static_cast<size_t>(max_mapping_size) ||
        value.size() > static_cast<size_t>(std::numeric_limits<int>::max())) {
      return false;
    }
    for (const auto& entry : value.items()) {
      if (!json_string_is_lpc_safe(entry.key()) ||
          !json_value_is_lpc_safe(entry.value(), depth + 1)) {
        return false;
      }
    }
    return true;
  }
  if (value.is_array()) {
    const auto max_array_size = CONFIG_INT(__MAX_ARRAY_SIZE__);
    if (value.size() > static_cast<size_t>(max_array_size) ||
        value.size() > static_cast<size_t>(std::numeric_limits<int>::max())) {
      return false;
    }
    for (const auto& item : value) {
      if (!json_value_is_lpc_safe(item, depth + 1)) {
        return false;
      }
    }
    return true;
  }
  if (value.is_string()) {
    return json_string_is_lpc_safe(value.get_ref<const std::string&>());
  }
  return true;
}

svalue_t json_to_svalue_plain(const nlohmann::json& value, int depth) {
  if (depth > k_max_json_depth) {
    error("read_json: Maximum JSON nesting depth exceeded.\n");
  }

  svalue_t sv = {};

  if (value.is_object()) {
    auto count = static_cast<int>(value.size());
    array_t* keys = allocate_array(count);
    array_t* values = nullptr;

    try {
      values = allocate_array(count);
      int i = 0;
      for (const auto& entry : value.items()) {
        keys->item[i].type = T_STRING;
        keys->item[i].subtype = STRING_MALLOC;
        keys->item[i].u.string = string_copy(entry.key().c_str(), "read_json: key");

        auto item = json_to_svalue_plain(entry.value(), depth + 1);
        assign_svalue_no_free(&values->item[i], &item);
        free_svalue(&item, "read_json: value");
        i++;
      }

      sv.type = T_MAPPING;
      sv.u.map = mkmapping(keys, values);
    } catch (...) {
      free_array(keys);
      if (values) {
        free_array(values);
      }
      throw;
    }

    free_array(keys);
    free_array(values);
    return sv;
  }

  if (value.is_array()) {
    sv.type = T_ARRAY;
    auto count = static_cast<int>(value.size());
    sv.u.arr = allocate_array(count);
    try {
      for (int i = 0; i < count; i++) {
        auto item = json_to_svalue_plain(value[i], depth + 1);
        assign_svalue_no_free(&sv.u.arr->item[i], &item);
        free_svalue(&item, "read_json: array item");
      }
    } catch (...) {
      free_array(sv.u.arr);
      throw;
    }
    return sv;
  }

  if (value.is_string()) {
    sv.type = T_STRING;
    sv.subtype = STRING_MALLOC;
    sv.u.string = string_copy(value.get<std::string>().c_str(), "read_json: string");
    return sv;
  }

  if (value.is_boolean()) {
    sv.type = T_NUMBER;
    sv.u.number = value.get<bool>() ? 1 : 0;
    return sv;
  }

  if (value.is_number_unsigned()) {
    const auto number = value.get<std::uint64_t>();
    if (number > static_cast<std::uint64_t>(std::numeric_limits<LPC_INT>::max())) {
      error("read_json: unsigned integer exceeds LPC integer range.\n");
    }
    sv.type = T_NUMBER;
    sv.u.number = static_cast<LPC_INT>(number);
    return sv;
  }

  if (value.is_number_integer()) {
    sv.type = T_NUMBER;
    sv.u.number = value.get<LPC_INT>();
    return sv;
  }

  if (value.is_number_float()) {
    sv.type = T_REAL;
    sv.u.real = value.get<LPC_FLOAT>();
    return sv;
  }

  if (value.is_null()) {
    sv.type = T_NUMBER;
    sv.u.number = 0;
    return sv;
  }

  sv.type = T_NUMBER;
  sv.u.number = 0;
  return sv;
}
}  // namespace

std::string json_encode_frozen_value(const svalue_t* value) {
  std::string validation_error;
  if (!vm_frozen_value_safe_with_max_depth(value, 0, k_max_json_depth, "json_encode_frozen value",
                                           &validation_error)) {
    error("json_encode_frozen: %s.\n", validation_error.c_str());
  }

  std::string result;
  result.reserve(256);
  append_frozen_json_value(value, 0, &result);
  return result;
}

bool try_json_encode_frozen_value(const svalue_t* value, std::string* result) {
  std::string validation_error;
  if (result == nullptr ||
      !vm_frozen_value_safe_with_max_depth(value, 0, k_max_json_depth, "json_encode_frozen value",
                                           &validation_error)) {
    return false;
  }

  result->clear();
  result->reserve(256);
  append_frozen_json_value(value, 0, result);
  return true;
}

svalue_t read_json(const char* file) {
  char* content = read_file(file, 0, 0);
  if (!content) {
    error("read_json: unable to read file '%s'.\n", file);
  }

  nlohmann::json parsed;
  try {
    parsed = nlohmann::json::parse(content);
  } catch (const nlohmann::json::exception& err) {
    FREE_MSTR(content);
    error("read_json: %s\n", err.what());
  }

  // Reject before conversion; the error() below must stay outside the
  // conversion try block, or its own throw would free content twice.
  if (!json_value_is_lpc_safe(parsed)) {
    FREE_MSTR(content);
    error("read_json: value exceeds LPC container limits or contains an embedded NUL.\n");
  }

  svalue_t result = {};
  try {
    result = json_to_svalue_plain(parsed, 0);
  } catch (...) {
    FREE_MSTR(content);
    throw;
  }

  FREE_MSTR(content);
  return result;
}

int write_json(const char* file, const svalue_t* value) {
  auto json_value = svalue_to_plain_json(value, 0);
  std::string content = json_value.dump();
  return write_file(file, content.c_str(), 1);
}

// Native JSON fast path for mudlibs: json_parse() decodes text with the same
// limits and LPC-safety checks read_json() applies to a file, and
// json_stringify() encodes with the same value validation as
// json_encode_frozen(). Both are cheaper than the LPC std/json implementation
// because the work stays in the driver.
svalue_t json_parse_text(const char* text) {
  nlohmann::json parsed;
  try {
    parsed = nlohmann::json::parse(text);
  } catch (const nlohmann::json::exception& err) {
    error("json_parse: %s\n", err.what());
  }

  if (!json_value_is_lpc_safe(parsed)) {
    error("json_parse: value exceeds LPC container limits or contains an embedded NUL.\n");
  }

  return json_to_svalue_plain(parsed, 0);
}

std::string json_stringify_value(const svalue_t* value) {
  return json_encode_frozen_value(value);
}
