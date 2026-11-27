#include "base/package_api.h"

#include "packages/core/file.h"
#include "packages/core/json.h"
#include "packages/core/json_codec.h"

#include "vm/internal/base/interpret.h"
#include "vm/frozen_value.h"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <charconv>
#include <cmath>
#include <string>

namespace {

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
  if (depth > kJsonCodecMaxDepth) {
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
      // std/json.c's json_encode() produces. to_chars picks the fixed or the
      // exponent form that is shorter, so 1e200 stays "1e+200" instead of the
      // 200 digits %f would need in a buffer sized for neither.
      char buffer[32];
      const auto converted = std::to_chars(buffer, buffer + sizeof(buffer), value->u.real);
      if (converted.ec != std::errc()) {
        error("json_encode_frozen: cannot format the real value.\n");
      }
      const char* const text_begin = buffer;
      const char* const text_end = converted.ptr;
      const auto has_marker = [text_begin, text_end](char marker) {
        return std::find(text_begin, text_end, marker) != text_end;
      };
      out->append(text_begin, static_cast<size_t>(text_end - text_begin));
      // A value with neither a fraction nor an exponent keeps the ".0" marker,
      // so an integral real still reads as one after a round trip.
      if (!has_marker('.') && !has_marker('e') && !has_marker('E')) {
        out->append(".0", 2);
      }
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

}  // namespace

std::string json_encode_frozen_value(const svalue_t* value) {
  std::string validation_error;
  if (!vm_frozen_value_safe_with_max_depth(value, 0, kJsonCodecMaxDepth, "json_encode_frozen value",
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
      !vm_frozen_value_safe_with_max_depth(value, 0, kJsonCodecMaxDepth, "json_encode_frozen value",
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
  if (!json_codec_value_is_lpc_safe(parsed)) {
    FREE_MSTR(content);
    error("read_json: value exceeds LPC container limits or contains an embedded NUL.\n");
  }

  svalue_t result = {};
  try {
    json_codec_plain_to_svalue(parsed, &result);
  } catch (...) {
    FREE_MSTR(content);
    throw;
  }

  FREE_MSTR(content);
  return result;
}

int write_json(const char* file, const svalue_t* value) {
  nlohmann::json json_value;
  if (!json_codec_svalue_to_plain(value, &json_value)) {
    error(
        "write_json: value must be numbers, strings, arrays and mappings with string keys, no "
        "deeper than %d levels.\n",
        kJsonCodecMaxDepth);
  }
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

  if (!json_codec_value_is_lpc_safe(parsed)) {
    error("json_parse: value exceeds LPC container limits or contains an embedded NUL.\n");
  }

  svalue_t result = {};
  json_codec_plain_to_svalue(parsed, &result);
  return result;
}

std::string json_stringify_value(const svalue_t* value) {
  return json_encode_frozen_value(value);
}
