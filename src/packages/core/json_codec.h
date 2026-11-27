#pragma once

/* One nlohmann::json <-> svalue_t conversion and one set of LPC-safety guards,
 * shared by the native JSON efuns (core/json.cc) and the gateway wire codecs
 * (gateway.cc). Both used to carry their own copy and had already drifted. */

#include <nlohmann/json.hpp>

#include <string>

struct svalue_t;

/* Deepest JSON tree either direction accepts. The gateway derives its wire
 * pre-scan bound from this. */
inline constexpr int kJsonCodecMaxDepth = 20;

/* --- LPC -> JSON ------------------------------------------------------- */

/* Converts `value` at `depth` into `out`. Returns false for a value plain JSON
 * cannot represent (a non-string mapping key, an unsupported type) and for a
 * tree deeper than kJsonCodecMaxDepth. Never raises an error: the caller decides
 * whether that is an efun error or a rejected frame. */
bool json_codec_svalue_to_plain(const svalue_t* value, nlohmann::json* out, int depth = 0);

/* --- JSON -> LPC ------------------------------------------------------- */

/* An LPC string cannot hold a NUL, and nothing longer than
 * __MAX_STRING_LENGTH__ can be stored, so both are refused at the boundary. */
bool json_codec_string_is_lpc_safe(const std::string& value);

/* True when `value` fits the LPC containers: bounded depth, bounded container
 * sizes, no embedded NUL in keys or strings, and an unsigned integer that
 * LPC_INT can hold. A caller must check this before json_codec_plain_to_svalue(),
 * which assumes the tree fits. */
bool json_codec_value_is_lpc_safe(const nlohmann::json& value, int depth = 0);

/* Builds the LPC value for an already-validated tree. Allocates LPC memory, so
 * an allocation error still propagates as an LPC error. */
void json_codec_plain_to_svalue(const nlohmann::json& value, svalue_t* out);
