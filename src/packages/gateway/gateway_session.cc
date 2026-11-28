#include "base/package_api.h"

#include "gateway.h"

#include "backend.h"
#include "base/internal/external_port.h"
#include "base/internal/port.h"
#include "comm.h"
#include "packages/core/dns.h"
#include "user.h"
#include "vm/context.h"
#include "vm/internal/simulate.h"
#include "vm/owner.h"

#include <event2/event.h>
#include <nlohmann/json.hpp>

#include <algorithm>
#include <chrono>
#include <charconv>
#include <cstdarg>
#include <cstdint>
#include <cstdio>
#include <functional>
#include <limits>
#include <list>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

#include "gateway_session_internal.h"

std::unordered_map<std::string, std::unique_ptr<GatewaySession>> g_gateway_sessions;
std::unordered_map<object_t*, GatewaySession*> g_gateway_obj_to_session;
std::unordered_map<int, size_t> g_gateway_master_output_fifo_wire_bytes;
size_t g_gateway_detached_output_fifo_wire_bytes = 0;
std::atomic<uint64_t> g_gateway_next_output_reservation_id{1};
std::atomic<uint64_t> g_gateway_next_message_event_wave_id{1};
std::atomic<uint64_t> g_gateway_projected_wire_full_validation_count{0};
std::atomic<LPC_INT> g_gateway_command_input_pending_sessions{0};
std::atomic<LPC_INT> g_gateway_command_task_pending_sessions{0};
std::unordered_map<uint64_t, GatewaySessionFutureWatch> g_gateway_session_future_watches;
std::unordered_map<uint64_t, uint64_t> g_gateway_future_to_reservation;
std::unordered_map<uint64_t, GatewayRoomOutputWave> g_gateway_room_output_waves;
GatewayRoomOutputRetrySchedule g_gateway_room_output_retry_schedule;
uint64_t g_gateway_next_room_output_wave_id = 1;
std::list<uint64_t> g_gateway_future_watch_queue;
std::unordered_map<uint64_t, std::list<uint64_t>::iterator> g_gateway_future_watch_queue_positions;
std::unordered_map<uint64_t, GatewayFutureWatch> g_gateway_future_watches;
std::list<uint64_t> g_gateway_generic_future_watch_queue;
event* g_gateway_future_watch_timer = nullptr;
event* g_gateway_future_watch_completion_event = nullptr;
std::unordered_multimap<size_t, GatewayMessageEventTemplate> g_gateway_message_event_template_cache;
size_t g_gateway_message_event_template_cache_bytes = 0;
bool g_gateway_fail_next_command_event_for_test = false;

uint64_t gateway_enqueue_pending_command_internal(object_t* user);

bool gateway_session_id_is_valid(const char* data, size_t len) {
  if (!data || len == 0 || len > kGatewayMaxSessionIdBytes) {
    return false;
  }
  for (size_t index = 0; index < len; ++index) {
    const auto byte = static_cast<unsigned char>(data[index]);
    if (byte < 0x21 || byte > 0x7e) {
      return false;
    }
  }
  return true;
}

bool gateway_session_id_c_string_is_valid(const char* session_id) {
  if (!session_id) {
    return false;
  }
  size_t len = 0;
  while (len <= kGatewayMaxSessionIdBytes && session_id[len] != '\0') {
    ++len;
  }
  return gateway_session_id_is_valid(session_id, len);
}
uint64_t gateway_session_now_ns() {
  return static_cast<uint64_t>(std::chrono::duration_cast<std::chrono::nanoseconds>(
                                   std::chrono::steady_clock::now().time_since_epoch())
                                   .count());
}

uint64_t gateway_session_now_ms() {
  return static_cast<uint64_t>(std::chrono::duration_cast<std::chrono::milliseconds>(
                                   std::chrono::steady_clock::now().time_since_epoch())
                                   .count());
}

void gateway_session_record_max(std::atomic<uint64_t>& counter, uint64_t value) {
  auto current = counter.load(std::memory_order_relaxed);
  while (value > current &&
         !counter.compare_exchange_weak(current, value, std::memory_order_relaxed)) {
  }
}

void gateway_session_record_latency(std::atomic<uint64_t>& total, std::atomic<uint64_t>& max,
                                    std::atomic<uint64_t>& samples, uint64_t elapsed_ns) {
  total.fetch_add(elapsed_ns, std::memory_order_relaxed);
  samples.fetch_add(1, std::memory_order_relaxed);
  gateway_session_record_max(max, elapsed_ns);
}

void gateway_session_record_thread_cpu(std::atomic<uint64_t>& total, std::atomic<uint64_t>& max,
                                       std::atomic<uint64_t>& samples,
                                       std::atomic<uint64_t>& unavailable, int64_t started_ns) {
  const auto finished_ns = get_current_thread_cpu_time_ns();
  if (started_ns < 0 || finished_ns <= started_ns) {
    unavailable.fetch_add(1, std::memory_order_relaxed);
    return;
  }
  gateway_session_record_latency(total, max, samples,
                                 static_cast<uint64_t>(finished_ns - started_ns));
}

void gateway_record_future_completion_thread_cpu(int64_t started_ns) {
  auto& counters = g_gateway_runtime_counters;
  gateway_session_record_thread_cpu(counters.future_watch_main_completion_thread_cpu_ns_total,
                                    counters.future_watch_main_completion_thread_cpu_ns_max,
                                    counters.future_watch_main_completion_thread_cpu_samples,
                                    counters.future_watch_main_completion_thread_cpu_unavailable,
                                    started_ns);
}

bool gateway_object_valid(object_t* ob) {
  return ob && !(ob->flags & O_DESTRUCTED) && ob->obname && ob->obname[0] != '\0';
}

bool gateway_append_json_string(const char* value, size_t length, std::string* out) {
  constexpr char kHexDigits[] = "0123456789abcdef";
  size_t index = 0;

  if (!out || (!value && length != 0)) {
    return false;
  }
  out->push_back('"');
  while (index < length) {
    const auto byte = static_cast<unsigned char>(value[index]);
    if (byte >= 0x80) {
      size_t continuation_count = 0;
      uint32_t codepoint = 0;
      uint32_t minimum_codepoint = 0;
      if (byte >= 0xc2 && byte <= 0xdf) {
        continuation_count = 1;
        codepoint = byte & 0x1f;
        minimum_codepoint = 0x80;
      } else if (byte >= 0xe0 && byte <= 0xef) {
        continuation_count = 2;
        codepoint = byte & 0x0f;
        minimum_codepoint = 0x800;
      } else if (byte >= 0xf0 && byte <= 0xf4) {
        continuation_count = 3;
        codepoint = byte & 0x07;
        minimum_codepoint = 0x10000;
      } else {
        return false;
      }
      if (continuation_count >= length - index) {
        return false;
      }
      for (size_t offset = 1; offset <= continuation_count; ++offset) {
        const auto continuation = static_cast<unsigned char>(value[index + offset]);
        if ((continuation & 0xc0) != 0x80) {
          return false;
        }
        codepoint = (codepoint << 6) | (continuation & 0x3f);
      }
      if (codepoint < minimum_codepoint || codepoint > 0x10ffff ||
          (codepoint >= 0xd800 && codepoint <= 0xdfff)) {
        return false;
      }
      out->append(value + index, continuation_count + 1);
      index += continuation_count + 1;
      continue;
    }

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
          out->push_back(kHexDigits[byte >> 4]);
          out->push_back(kHexDigits[byte & 0x0f]);
        } else {
          out->push_back(static_cast<char>(byte));
        }
        break;
    }
    ++index;
  }
  out->push_back('"');
  return true;
}

bool gateway_escape_json_string_content(std::string_view value, std::string* escaped) {
  if (!escaped) {
    return false;
  }
  std::string quoted;
  try {
    quoted.reserve(value.size() + 2);
    if (!gateway_append_json_string(value.data(), value.size(), &quoted) || quoted.size() < 2) {
      return false;
    }
    escaped->assign(quoted.data() + 1, quoted.size() - 2);
  } catch (const std::exception&) {
    escaped->clear();
    return false;
  }
  return true;
}

bool gateway_encode_inner_json_string_for_outer(std::string_view value, std::string* escaped) {
  if (!escaped) {
    return false;
  }
  std::string inner_json;
  try {
    inner_json.reserve(value.size() + 2);
    if (!gateway_append_json_string(value.data(), value.size(), &inner_json)) {
      return false;
    }
  } catch (const std::exception&) {
    return false;
  }
  return gateway_escape_json_string_content(inner_json, escaped);
}

std::string gateway_encode_output_envelope_slow(const std::string& session_id, const char* data,
                                                size_t len) {
  nlohmann::json payload{
      {"type", "output"},
      {"cid", session_id},
      {"data", std::string(data, len)},
  };
  return payload.dump();
}

std::string gateway_encode_output_envelope(const std::string& session_id, const char* data,
                                           size_t len) {
  std::string encoded;

  encoded.reserve(session_id.size() + len + 36);
  encoded.append("{\"cid\":");
  if (!gateway_append_json_string(session_id.data(), session_id.size(), &encoded)) {
    return gateway_encode_output_envelope_slow(session_id, data, len);
  }
  encoded.append(",\"data\":");
  if (!gateway_append_json_string(data, len, &encoded)) {
    return gateway_encode_output_envelope_slow(session_id, data, len);
  }
  encoded.append(",\"type\":\"output\"}");
  return encoded;
}

size_t gateway_session_output_fifo_wire_limit(const GatewaySession* sess) {
  return sess && sess->output_fifo_max_wire_bytes > 0 ? sess->output_fifo_max_wire_bytes
                                                      : gateway_write_buffer_limit();
}

int gateway_output_fifo_aggregate_bucket_key(int master_fd) {
  return master_fd < 0 ? -1 : master_fd;
}

size_t gateway_output_fifo_aggregate_bucket_bytes(int master_fd) {
  const auto bucket_key = gateway_output_fifo_aggregate_bucket_key(master_fd);
  if (bucket_key < 0) {
    return g_gateway_detached_output_fifo_wire_bytes;
  }
  auto it = g_gateway_master_output_fifo_wire_bytes.find(bucket_key);
  return it == g_gateway_master_output_fifo_wire_bytes.end() ? 0 : it->second;
}

bool gateway_output_fifo_aggregate_bucket_can_add(int master_fd, size_t wire_bytes) {
  const auto current = gateway_output_fifo_aggregate_bucket_bytes(master_fd);
  const auto limit = gateway_write_buffer_limit();
  return current <= limit && wire_bytes <= limit - current;
}

void gateway_output_fifo_aggregate_bucket_add(int master_fd, size_t wire_bytes) {
  if (wire_bytes == 0) {
    return;
  }
  const auto bucket_key = gateway_output_fifo_aggregate_bucket_key(master_fd);
  auto* current = &g_gateway_detached_output_fifo_wire_bytes;
  if (bucket_key >= 0) {
    current = &g_gateway_master_output_fifo_wire_bytes[bucket_key];
  }
  *current = wire_bytes > std::numeric_limits<size_t>::max() - *current
                 ? std::numeric_limits<size_t>::max()
                 : *current + wire_bytes;
}

void gateway_output_fifo_aggregate_bucket_remove(int master_fd, size_t wire_bytes) {
  if (wire_bytes == 0) {
    return;
  }
  const auto bucket_key = gateway_output_fifo_aggregate_bucket_key(master_fd);
  if (bucket_key < 0) {
    g_gateway_detached_output_fifo_wire_bytes =
        wire_bytes >= g_gateway_detached_output_fifo_wire_bytes
            ? 0
            : g_gateway_detached_output_fifo_wire_bytes - wire_bytes;
    return;
  }
  auto it = g_gateway_master_output_fifo_wire_bytes.find(bucket_key);
  if (it == g_gateway_master_output_fifo_wire_bytes.end()) {
    return;
  }
  if (wire_bytes >= it->second) {
    g_gateway_master_output_fifo_wire_bytes.erase(it);
  } else {
    it->second -= wire_bytes;
  }
}

bool gateway_session_output_fifo_session_can_add_wire_bytes(const GatewaySession* sess,
                                                            size_t wire_bytes) {
  if (!sess) {
    return false;
  }
  const auto limit = gateway_session_output_fifo_wire_limit(sess);
  return sess->output_fifo_wire_bytes <= limit &&
         wire_bytes <= limit - sess->output_fifo_wire_bytes;
}

bool gateway_session_output_fifo_aggregate_can_add_wire_bytes(const GatewaySession* sess,
                                                              size_t wire_bytes) {
  return sess && (!sess->output_fifo_budget_tracked ||
                  gateway_output_fifo_aggregate_bucket_can_add(sess->master_fd, wire_bytes));
}

void gateway_record_session_output_fifo_wire_rejection(GatewaySession* sess) {
  if (!sess) {
    return;
  }
  sess->output_fifo_rejected++;
  sess->output_fifo_wire_bytes_rejected++;
  g_gateway_runtime_counters.output_fifo_rejected.fetch_add(1, std::memory_order_relaxed);
  g_gateway_runtime_counters.output_fifo_wire_bytes_rejected.fetch_add(1,
                                                                       std::memory_order_relaxed);
}

void gateway_record_session_output_fifo_aggregate_rejection() {
  g_gateway_runtime_counters.output_fifo_aggregate_wire_bytes_rejected.fetch_add(
      1, std::memory_order_relaxed);
}

void gateway_remove_session_output_fifo_wire_bytes(GatewaySession* sess, size_t wire_bytes) {
  if (!sess) {
    return;
  }
  const auto removed = std::min(wire_bytes, sess->output_fifo_wire_bytes);
  gateway_output_fifo_aggregate_bucket_remove(
      sess->output_fifo_budget_tracked ? sess->master_fd : -1,
      sess->output_fifo_budget_tracked ? removed : 0);
  sess->output_fifo_wire_bytes -= removed;
}

void gateway_add_session_output_fifo_wire_bytes(GatewaySession* sess, size_t wire_bytes) {
  if (!sess || wire_bytes == 0) {
    return;
  }
  gateway_output_fifo_aggregate_bucket_add(sess->output_fifo_budget_tracked ? sess->master_fd : -1,
                                           sess->output_fifo_budget_tracked ? wire_bytes : 0);
  sess->output_fifo_wire_bytes += wire_bytes;
}

void gateway_trim_session_output_fifo_for_bucket(GatewaySession* sess, size_t max_wire_bytes) {
  if (!sess || sess->output_fifo_wire_bytes <= max_wire_bytes) {
    return;
  }

  uint64_t dropped_entries = 0;
  uint64_t dropped_wire_bytes = 0;
  // Preserve the oldest send order and every pending reservation barrier.
  auto it = sess->output_fifo.end();
  while (it != sess->output_fifo.begin() && sess->output_fifo_wire_bytes > max_wire_bytes) {
    --it;
    if (!it->ready) {
      continue;
    }
    const auto wire_bytes = it->wire_bytes.size();
    gateway_remove_session_output_fifo_wire_bytes(sess, wire_bytes);
    dropped_wire_bytes += static_cast<uint64_t>(wire_bytes);
    ++dropped_entries;
    it = sess->output_fifo.erase(it);
  }

  if (dropped_entries == 0) {
    return;
  }
  g_gateway_runtime_counters.output_fifo_destroyed_ready.fetch_add(dropped_entries,
                                                                   std::memory_order_relaxed);
  g_gateway_runtime_counters.output_fifo_rebucket_wire_bytes_dropped.fetch_add(
      dropped_wire_bytes, std::memory_order_relaxed);
}

size_t gateway_output_fifo_aggregate_bucket_available(int master_fd) {
  const auto current = gateway_output_fifo_aggregate_bucket_bytes(master_fd);
  const auto limit = gateway_write_buffer_limit();
  return current >= limit ? 0 : limit - current;
}

void gateway_track_session_output_fifo_budget(GatewaySession* sess) {
  if (!sess || sess->output_fifo_budget_tracked) {
    return;
  }
  gateway_trim_session_output_fifo_for_bucket(
      sess, gateway_output_fifo_aggregate_bucket_available(sess->master_fd));
  sess->output_fifo_budget_tracked = true;
  gateway_output_fifo_aggregate_bucket_add(sess->master_fd, sess->output_fifo_wire_bytes);
}

void gateway_move_session_output_fifo_budget(GatewaySession* sess, int new_master_fd) {
  if (!sess || !sess->output_fifo_budget_tracked ||
      gateway_output_fifo_aggregate_bucket_key(sess->master_fd) ==
          gateway_output_fifo_aggregate_bucket_key(new_master_fd)) {
    return;
  }
  gateway_trim_session_output_fifo_for_bucket(
      sess, gateway_output_fifo_aggregate_bucket_available(new_master_fd));
  gateway_output_fifo_aggregate_bucket_remove(sess->master_fd, sess->output_fifo_wire_bytes);
  gateway_output_fifo_aggregate_bucket_add(new_master_fd, sess->output_fifo_wire_bytes);
}

void gateway_untrack_session_output_fifo_budget(GatewaySession* sess) {
  if (!sess || !sess->output_fifo_budget_tracked) {
    return;
  }
  gateway_output_fifo_aggregate_bucket_remove(sess->master_fd, sess->output_fifo_wire_bytes);
  sess->output_fifo_budget_tracked = false;
}

std::optional<GatewayWireOutput> gateway_prepare_session_send_wire(GatewaySession* sess,
                                                                   nlohmann::json payload) {
  return GatewayWireOutputFactory::session_send(sess, std::move(payload));
}

int gateway_enqueue_session_wire_output(GatewaySession* sess, GatewayWireOutput wire_output);
int gateway_fill_session_wire_output_with_writer(GatewaySession* sess, uint64_t reservation_id,
                                                 GatewayWireOutput wire_output,
                                                 GatewayOutputWriter writer);
bool gateway_stage_session_wire_outputs(const std::vector<GatewaySession*>& sessions,
                                        const std::vector<uint64_t>& reservation_ids,
                                        std::vector<GatewayWireOutput>* wire_outputs);

object_t* gateway_resolve_session_object(GatewaySession* sess) {
  if (!sess || sess->user_ob_name.empty()) {
    return nullptr;
  }

  auto* current = find_object2(sess->user_ob_name.c_str());
  if (!gateway_object_valid(current) || current != sess->user_ob ||
      current->load_time != sess->user_ob_load_time) {
    sess->user_ob = nullptr;
    return nullptr;
  }
  return current;
}

bool gateway_session_has_pending_reservation(GatewaySession* sess, uint64_t reservation_id) {
  if (!sess || reservation_id == 0) {
    return false;
  }
  for (const auto& entry : sess->output_fifo) {
    if (entry.reservation_id == reservation_id && !entry.ready) {
      return true;
    }
  }
  return false;
}

void gateway_discard_session_output_fifo(GatewaySession* sess) {
  if (!sess) {
    return;
  }
  if (sess->output_fifo.empty()) {
    gateway_remove_session_output_fifo_wire_bytes(sess, sess->output_fifo_wire_bytes);
    return;
  }
  uint64_t ready = 0;
  uint64_t pending = 0;
  for (const auto& entry : sess->output_fifo) {
    if (entry.ready) {
      ready++;
    } else {
      pending++;
    }
  }
  g_gateway_runtime_counters.output_fifo_destroyed_ready.fetch_add(ready,
                                                                   std::memory_order_relaxed);
  g_gateway_runtime_counters.output_fifo_destroyed_pending.fetch_add(pending,
                                                                     std::memory_order_relaxed);
  sess->output_fifo.clear();
  gateway_remove_session_output_fifo_wire_bytes(sess, sess->output_fifo_wire_bytes);
}

void gateway_future_watch_timer_cb(evutil_socket_t /*fd*/, short /*what*/, void* /*ctx*/);
void gateway_future_watch_completion_event_cb(evutil_socket_t /*fd*/, short /*what*/,
                                              void* /*ctx*/);

void gateway_debugf(const char* fmt, ...) {
  va_list args;
  char buffer[1024];

  if (!g_gateway_debug) {
    return;
  }
  va_start(args, fmt);
  vsnprintf(buffer, sizeof(buffer), fmt, args);
  va_end(args);
  debug_message("%s", buffer);
}

std::string gateway_pending_command_snapshot(interactive_t* user) {
  if (!user || !(user->iflags & CMD_IN_BUF) || user->text_end < user->text_start) {
    return {};
  }

  if (user->iflags & SINGLE_CHAR) {
    const int length = comm_single_char_bytes(user);
    if (length == 0) {
      return {};
    }
    return std::string(user->text + user->text_start, static_cast<size_t>(length));
  }

  auto end = user->text_start;
  while (end < user->text_end && user->text[end] != '\n' && user->text[end] != '\r') {
    end++;
  }
  return std::string(user->text + user->text_start, user->text + end);
}

bool gateway_executor_session_current(object_t* user, interactive_t* ip) {
  return ip && ::gateway_is_session(user) && user->interactive == ip && ip->ob == user &&
         !(user->flags & O_DESTRUCTED);
}

object_t* resolve_active_session_owner(const char* session_id, object_t* fallback = nullptr);

svalue_t gateway_command_task_payload(interactive_t* user, bool snapshot_ready,
                                      size_t snapshot_bytes) {
  svalue_t payload{};
  auto pending_bytes =
      user && user->text_end >= user->text_start ? user->text_end - user->text_start : 0;
#if defined(F_INPUT_TO) || defined(F_GET_CHAR)
  auto input_callback_active = user && user->input_to ? 1 : 0;
  auto input_callback_carryover_count = user ? user->num_carry : 0;
#else
  auto input_callback_active = 0;
  auto input_callback_carryover_count = 0;
#endif

  payload.type = T_MAPPING;
  payload.u.map = allocate_mapping(96);
  add_mapping_string(payload.u.map, "payload_model", "gateway_command_buffer_metadata_v1");
  add_mapping_string(payload.u.map, "payload_policy", "no_raw_command_text_in_trace");
  add_mapping_string(payload.u.map, "input_source", "interactive_text_buffer");
  add_mapping_string(payload.u.map, "vm_internal_string_encoding", "utf-8");
  add_mapping_pair(payload.u.map, "session_encoding_contract_ready", 1);
  add_mapping_pair(payload.u.map, "gateway_encoding_boundary_ready", 1);
  add_mapping_string(payload.u.map, "gateway_command_encoding_model",
                     "session_encoding_to_vm_utf8_before_owner_executor");
  add_mapping_string(payload.u.map, "gateway_command_payload_encoding", "utf-8");
  add_mapping_string(payload.u.map, "command_text_snapshot_policy",
                     "owner_private_redacted_from_trace");
  add_mapping_pair(payload.u.map, "command_text_snapshot_ready", snapshot_ready ? 1 : 0);
  add_mapping_pair(payload.u.map, "command_text_snapshot_bytes",
                   static_cast<LPC_INT>(snapshot_bytes));
  add_mapping_pair(payload.u.map, "command_text_snapshot_redacted", snapshot_ready ? 1 : 0);
  add_mapping_string(payload.u.map, "input_callback_state_policy",
                     "redacted_input_to_get_char_state_v1");
  add_mapping_pair(payload.u.map, "input_callback_state_snapshot_ready", 1);
  add_mapping_pair(payload.u.map, "input_callback_state_redacted", 1);
  add_mapping_string(payload.u.map, "input_callback_frame_model",
                     "owner_command_frame_input_callback_detach_v1");
  add_mapping_pair(payload.u.map, "input_callback_frame_detach_ready", 1);
  add_mapping_pair(payload.u.map, "input_callback_frame_executor_ready", 1);
  add_mapping_string(payload.u.map, "input_callback_apply_frame_model",
                     "owner_command_frame_input_callback_apply");
  add_mapping_string(payload.u.map, "input_callback_apply_frame_task_type",
                     "interactive_input_callback");
  add_mapping_pair(payload.u.map, "input_callback_apply_frame_ready", 1);
  add_mapping_pair(payload.u.map, "input_callback_apply_frame_executor_ready", 1);
  add_mapping_string(payload.u.map, "input_callback_mode_delta_model",
                     "owner_command_frame_input_callback_mode_delta");
  add_mapping_pair(payload.u.map, "input_callback_mode_delta_ready", 1);
  add_mapping_pair(payload.u.map, "input_callback_mode_delta_executor_ready", 1);
  add_mapping_pair(payload.u.map, "input_callback_active", input_callback_active);
  add_mapping_pair(payload.u.map, "input_callback_single_char",
                   user && (user->iflags & SINGLE_CHAR) ? 1 : 0);
  add_mapping_pair(payload.u.map, "input_callback_noescape",
                   user && (user->iflags & NOESC) ? 1 : 0);
  add_mapping_pair(payload.u.map, "input_callback_noecho", user && (user->iflags & NOECHO) ? 1 : 0);
  add_mapping_pair(payload.u.map, "input_callback_carryover_count", input_callback_carryover_count);
  add_mapping_pair(payload.u.map, "input_callback_function_redacted", input_callback_active);
  add_mapping_pair(payload.u.map, "input_callback_object_redacted", input_callback_active);
  add_mapping_string(payload.u.map, "process_input_add_action_parser_state_policy",
                     "redacted_process_input_add_action_parser_state_v1");
  add_mapping_pair(payload.u.map, "process_input_add_action_parser_state_snapshot_ready", 1);
  add_mapping_pair(payload.u.map, "process_input_add_action_parser_state_redacted", 1);
  add_mapping_pair(payload.u.map, "process_input_add_action_parser_has_process_input",
                   user && (user->iflags & HAS_PROCESS_INPUT) ? 1 : 0);
  add_mapping_pair(payload.u.map, "process_input_add_action_parser_safe_parse_fallback", 1);
  add_mapping_pair(payload.u.map, "process_input_add_action_parser_requires_command_giver", 1);
  add_mapping_pair(payload.u.map, "process_input_add_action_parser_command_giver_redacted", 1);
  add_mapping_pair(payload.u.map, "process_input_add_action_parser_command_text_redacted",
                   snapshot_ready ? 1 : 0);
  add_mapping_string(payload.u.map, "process_input_apply_frame_model",
                     "owner_command_frame_process_input_apply");
  add_mapping_string(payload.u.map, "process_input_apply_frame_task_type",
                     "interactive_command_parser");
  add_mapping_pair(payload.u.map, "process_input_apply_frame_ready", 1);
  add_mapping_pair(payload.u.map, "process_input_apply_frame_executor_ready", 1);
  add_mapping_string(payload.u.map, "process_input_add_action_parser_frame_model",
                     "owner_command_parser_context_v1");
  add_mapping_pair(payload.u.map, "process_input_add_action_parser_frame_ready", 1);
  add_mapping_pair(payload.u.map, "process_input_add_action_parser_frame_executor_ready", 1);
  add_mapping_string(payload.u.map, "process_input_add_action_parser_blocker", "");
  add_mapping_string(payload.u.map, "interactive_mode_flags_state_policy",
                     "redacted_interactive_mode_flags_v1");
  add_mapping_pair(payload.u.map, "interactive_mode_flags_state_snapshot_ready", 1);
  add_mapping_pair(payload.u.map, "interactive_mode_flags_state_redacted", 1);
  add_mapping_pair(payload.u.map, "interactive_mode_noecho",
                   user && (user->iflags & NOECHO) ? 1 : 0);
  add_mapping_string(payload.u.map, "interactive_mode_localecho_restore_model",
                     "owner_command_frame_localecho_restore");
  add_mapping_string(payload.u.map, "interactive_mode_localecho_restore_task_type",
                     "interactive_mode_flags");
  add_mapping_string(payload.u.map, "interactive_mode_localecho_restore_boundary",
                     "main_reply_queue_after_command_consume");
  add_mapping_pair(payload.u.map, "interactive_mode_localecho_restore_ready", 1);
  add_mapping_pair(payload.u.map, "interactive_mode_localecho_restore_executor_ready", 1);
  add_mapping_pair(payload.u.map, "interactive_mode_localecho_restore_required",
                   user && (user->iflags & NOECHO) ? 1 : 0);
  add_mapping_string(payload.u.map, "interactive_mode_terminal_mode_delta_boundary",
                     "main_mode_delta_queue_after_command_consume");
  add_mapping_pair(payload.u.map, "interactive_mode_terminal_mode_delta_ready", 1);
  add_mapping_pair(payload.u.map, "interactive_mode_terminal_linemode_restore_required",
                   input_callback_active && user && (user->iflags & SINGLE_CHAR) ? 1 : 0);
  add_mapping_pair(payload.u.map, "interactive_mode_terminal_charmode_restore_required",
                   user && (user->iflags & WAS_SINGLE_CHAR) ? 1 : 0);
  add_mapping_pair(payload.u.map, "interactive_mode_noescape",
                   user && (user->iflags & NOESC) ? 1 : 0);
  add_mapping_pair(payload.u.map, "interactive_mode_single_char",
                   user && (user->iflags & SINGLE_CHAR) ? 1 : 0);
  add_mapping_pair(payload.u.map, "interactive_mode_was_single_char",
                   user && (user->iflags & WAS_SINGLE_CHAR) ? 1 : 0);
  add_mapping_pair(payload.u.map, "interactive_mode_using_mxp",
                   user && (user->iflags & USING_MXP) ? 1 : 0);
  add_mapping_string(payload.u.map, "interactive_mode_mxp_tag_filter_model",
                     "owner_command_frame_mxp_tag_filter");
  add_mapping_string(payload.u.map, "interactive_mode_mxp_tag_filter_task_type",
                     "interactive_mode_flags");
  add_mapping_pair(payload.u.map, "interactive_mode_mxp_tag_filter_ready", 1);
  add_mapping_pair(payload.u.map, "interactive_mode_mxp_tag_filter_executor_ready", 1);
  add_mapping_pair(payload.u.map, "interactive_mode_mxp_tag_filter_required",
                   user && (user->iflags & USING_MXP) ? 1 : 0);
  add_mapping_string(payload.u.map, "interactive_mode_ed_command_model",
                     "owner_command_frame_ed_command");
  add_mapping_string(payload.u.map, "interactive_mode_ed_command_task_type",
                     "interactive_mode_flags");
  add_mapping_pair(payload.u.map, "interactive_mode_ed_command_ready", 1);
  add_mapping_pair(payload.u.map, "interactive_mode_ed_command_executor_ready", 1);
  add_mapping_pair(payload.u.map, "interactive_mode_ed_command_required",
                   user && user->ed_buffer ? 1 : 0);
  add_mapping_pair(payload.u.map, "interactive_mode_ed_buffer_active",
                   user && user->ed_buffer ? 1 : 0);
  add_mapping_string(payload.u.map, "prompt_telnet_reschedule_state_policy",
                     "redacted_prompt_telnet_reschedule_io_v1");
  add_mapping_pair(payload.u.map, "prompt_telnet_reschedule_state_snapshot_ready", 1);
  add_mapping_pair(payload.u.map, "prompt_telnet_reschedule_state_redacted", 1);
  add_mapping_string(payload.u.map, "prompt_telnet_reschedule_boundary",
                     "main_reply_queue_after_owner_command");
  add_mapping_pair(payload.u.map, "prompt_telnet_reschedule_reply_queue_ready", 1);
  add_mapping_pair(payload.u.map, "prompt_telnet_reschedule_blocks_activation", 0);
  add_mapping_pair(payload.u.map, "prompt_has_write_prompt",
                   user && (user->iflags & HAS_WRITE_PROMPT) ? 1 : 0);
  add_mapping_pair(payload.u.map, "prompt_text_redacted", user && user->prompt ? 1 : 0);
  add_mapping_pair(payload.u.map, "prompt_write_prompt_apply_required",
                   user && (user->iflags & HAS_WRITE_PROMPT) && !user->ed_buffer ? 1 : 0);
  add_mapping_string(payload.u.map, "prompt_write_prompt_apply_frame_model",
                     "owner_command_frame_write_prompt_apply");
  add_mapping_string(payload.u.map, "prompt_write_prompt_apply_frame_task_type", "command_reply");
  add_mapping_pair(payload.u.map, "prompt_write_prompt_apply_frame_ready", 1);
  add_mapping_pair(payload.u.map, "prompt_write_prompt_apply_frame_executor_ready", 0);
  add_mapping_pair(payload.u.map, "telnet_handle_active", user && user->telnet ? 1 : 0);
  add_mapping_pair(payload.u.map, "telnet_using_telnet",
                   user && (user->iflags & USING_TELNET) ? 1 : 0);
  add_mapping_pair(payload.u.map, "telnet_suppress_ga",
                   user && (user->iflags & SUPPRESS_GA) ? 1 : 0);
  add_mapping_pair(
      payload.u.map, "telnet_ga_required",
      user && user->telnet && (user->iflags & USING_TELNET) && !(user->iflags & SUPPRESS_GA) ? 1
                                                                                             : 0);
  add_mapping_pair(payload.u.map, "reschedule_cmd_in_buf",
                   user && (user->iflags & CMD_IN_BUF) ? 1 : 0);
  add_mapping_string(payload.u.map, "command_executor_blocker",
                     kGatewayCommandExecutorActivationBlocker);
  add_mapping_string(payload.u.map, "command_consume_model",
                     "owner_owned_snapshot_main_thread_consume");
  add_mapping_pair(payload.u.map, "command_consume_snapshot_ready", snapshot_ready ? 1 : 0);
  add_mapping_pair(payload.u.map, "command_consume_executor_ready", 0);
  add_mapping_string(payload.u.map, "command_consume_blocker",
                     snapshot_ready ? kGatewayCommandExecutorActivationBlocker
                                    : "interactive_command_buffer_not_snapshotted");
  add_mapping_string(payload.u.map, "execution_frame_restore_policy",
                     "main_thread_vmcontext_scope");
  add_mapping_pair(payload.u.map, "execution_frame_restore_ready", 1);
  add_mapping_string(payload.u.map, "execution_frame_restore_blocker", "");
  add_mapping_string(payload.u.map, "session_id",
                     user && user->gateway_session_id ? user->gateway_session_id : "");
  add_mapping_pair(payload.u.map, "pending_bytes", pending_bytes);
  add_mapping_pair(payload.u.map, "text_start", user ? user->text_start : 0);
  add_mapping_pair(payload.u.map, "text_end", user ? user->text_end : 0);
  add_mapping_pair(payload.u.map, "cmd_in_buf", user && (user->iflags & CMD_IN_BUF) ? 1 : 0);
  add_mapping_pair(payload.u.map, "gateway_session",
                   user && (user->iflags & GATEWAY_SESSION) ? 1 : 0);
  return payload;
}

void cleanup_temp_gateway_interactive(interactive_t* ip) {
  if (!ip) {
    return;
  }
  auto* owner = ip->ob;

  cancel_user_logon(ip);
  if (ip->ev_command) {
    evtimer_del(ip->ev_command);
    event_free(ip->ev_command);
    ip->ev_command = nullptr;
  }
  if (ip->gateway_session_id) {
    FREE_MSTR(ip->gateway_session_id);
    ip->gateway_session_id = nullptr;
  }
  if (ip->gateway_real_ip) {
    FREE_MSTR(ip->gateway_real_ip);
    ip->gateway_real_ip = nullptr;
  }

  user_del(ip);
  if (owner && owner->interactive == ip) {
    owner->interactive = nullptr;
  }
  ip->ob = nullptr;
  FREE(ip);
}

void gateway_command_callback(evutil_socket_t /*fd*/, short /*what*/, void* arg) {
  auto* user = reinterpret_cast<interactive_t*>(arg);
  if (!user) {
    return;
  }
  g_gateway_runtime_counters.command_callbacks.fetch_add(1, std::memory_order_relaxed);

  if (g_gateway_debug && user->gateway_session_id) {
    debug_message("[gateway] command_callback begin sid=%s\n", user->gateway_session_id);
  }

  if (user->ob && !(user->ob->flags & O_DESTRUCTED)) {
    auto task_id = gateway_enqueue_pending_command_internal(user->ob);
    if (task_id != 0) {
      auto drained = vm_owner_drain_main_tasks(kGatewayCommandMainDrainBudget);
      g_gateway_runtime_counters.main_drain_runs.fetch_add(1, std::memory_order_relaxed);
      g_gateway_runtime_counters.main_drain_tasks_total.fetch_add(static_cast<uint64_t>(drained),
                                                                  std::memory_order_relaxed);
      gateway_session_record_max(g_gateway_runtime_counters.main_drain_tasks_max,
                                 static_cast<uint64_t>(drained));
      if (drained >= kGatewayCommandMainDrainBudget) {
        g_gateway_runtime_counters.main_drain_budget_hits.fetch_add(1, std::memory_order_relaxed);
      }
    }
  } else {
    set_eval(max_eval_cost);
    process_user_command(user);
    vm_context_set_current_interactive(vm_context(), nullptr);
  }
}

bool gateway_mark_command_task_pending(GatewaySession* sess) {
  if (!sess) {
    return false;
  }
  bool expected = false;
  if (!sess->command_task_pending.compare_exchange_strong(expected, true, std::memory_order_acq_rel,
                                                          std::memory_order_acquire)) {
    return false;
  }
  g_gateway_command_task_pending_sessions.fetch_add(1, std::memory_order_release);
  return true;
}

void gateway_decrement_pending_counter(std::atomic<LPC_INT>& counter) {
  auto pending = counter.load(std::memory_order_acquire);
  while (pending > 0 &&
         !counter.compare_exchange_weak(pending, pending - 1, std::memory_order_acq_rel,
                                        std::memory_order_acquire)) {
  }
}

bool gateway_mark_command_input_pending(GatewaySession* sess) {
  if (!sess) {
    return false;
  }
  bool expected = false;
  if (!sess->command_input_pending.compare_exchange_strong(
          expected, true, std::memory_order_acq_rel, std::memory_order_acquire)) {
    return false;
  }
  g_gateway_command_input_pending_sessions.fetch_add(1, std::memory_order_release);
  return true;
}

void gateway_release_command_input_pending(GatewaySession* sess) {
  if (!sess || !sess->command_input_pending.exchange(false, std::memory_order_acq_rel)) {
    return;
  }
  gateway_decrement_pending_counter(g_gateway_command_input_pending_sessions);
}

void gateway_release_command_task_pending(GatewaySession* sess) {
  if (!sess || !sess->command_task_pending.exchange(false, std::memory_order_acq_rel)) {
    return;
  }

  gateway_decrement_pending_counter(g_gateway_command_task_pending_sessions);
  g_gateway_runtime_counters.command_tasks_cleared.fetch_add(1, std::memory_order_relaxed);
}

void gateway_clear_command_task_pending(const std::string& session_id) {
  auto* sess = gateway_find_session(session_id.c_str());
  if (!sess) {
    return;
  }
  gateway_release_command_task_pending(sess);
}

void gateway_finish_command_task(const std::string& session_id, object_t* fallback) {
  auto* sess = gateway_find_session(session_id.c_str());
  if (!sess) {
    return;
  }

  gateway_release_command_task_pending(sess);
  g_gateway_runtime_counters.command_tasks_finished.fetch_add(1, std::memory_order_relaxed);
  auto* active_user = resolve_active_session_owner(session_id.c_str(), fallback);
  auto* active_ip = active_user ? active_user->interactive : nullptr;
  if (!gateway_executor_session_current(active_user, active_ip)) {
    return;
  }
  if (active_ip->iflags & CMD_IN_BUF) {
    gateway_mark_command_input_pending(sess);
  } else {
    gateway_release_command_input_pending(sess);
  }
  /*
   * Do not enqueue the next buffered command here. process_user_command_text()
   * queues command reply side effects, and that path reschedules the command
   * event if CMD_IN_BUF is still set. Keeping the next command behind a fresh
   * event preserves the driver command fairness rule and prevents one gateway
   * drain from chasing a large buffered burst on the main thread.
   */
  (void)active_ip;
}

object_t* resolve_active_session_owner(const char* session_id, object_t* fallback) {
  auto* sess = gateway_find_session(session_id);
  auto* session_ob = gateway_resolve_session_object(sess);
  if (session_ob && session_ob->interactive && session_ob->interactive->ob == session_ob) {
    return session_ob;
  }
  if (gateway_object_valid(fallback) && fallback->interactive &&
      fallback->interactive->ob == fallback) {
    return fallback;
  }
  return nullptr;
}

bool gateway_session_pending_reservation_has_ready_successor(const GatewaySession* sess,
                                                             uint64_t reservation_id) {
  if (!sess || reservation_id == 0) {
    return false;
  }
  bool found_pending_reservation = false;
  for (const auto& entry : sess->output_fifo) {
    if (!found_pending_reservation) {
      if (entry.reservation_id != reservation_id) {
        continue;
      }
      if (entry.ready) {
        return false;
      }
      found_pending_reservation = true;
      continue;
    }
    if (entry.ready) {
      return true;
    }
  }
  return false;
}

int gateway_get_session_count() {
  return static_cast<int>(g_gateway_sessions.size());
}

LPC_INT gateway_room_output_projection_pending_count() {
  size_t pending = 0;
  for (const auto& [wave_id, wave] : g_gateway_room_output_waves) {
    (void)wave_id;
    for (const auto& item : wave.items) {
      if (item.terminal) {
        continue;
      }
      if (pending == static_cast<size_t>(std::numeric_limits<LPC_INT>::max())) {
        return std::numeric_limits<LPC_INT>::max();
      }
      ++pending;
    }
  }
  return static_cast<LPC_INT>(pending);
}

LPC_INT gateway_room_output_projection_wave_count() {
  return g_gateway_room_output_waves.size() >
                 static_cast<size_t>(std::numeric_limits<LPC_INT>::max())
             ? std::numeric_limits<LPC_INT>::max()
             : static_cast<LPC_INT>(g_gateway_room_output_waves.size());
}

LPC_INT gateway_room_output_projection_reservation_count() {
  size_t reservations = 0;
  for (const auto& [wave_id, wave] : g_gateway_room_output_waves) {
    (void)wave_id;
    for (const auto& item : wave.items) {
      if (item.reservation_closed) {
        continue;
      }
      if (reservations == static_cast<size_t>(std::numeric_limits<LPC_INT>::max())) {
        return std::numeric_limits<LPC_INT>::max();
      }
      ++reservations;
    }
  }
  return static_cast<LPC_INT>(reservations);
}

LPC_INT gateway_room_output_projection_retry_count() {
  return g_gateway_room_output_retry_schedule.size() >
                 static_cast<size_t>(std::numeric_limits<LPC_INT>::max())
             ? std::numeric_limits<LPC_INT>::max()
             : static_cast<LPC_INT>(g_gateway_room_output_retry_schedule.size());
}

GatewaySession* gateway_find_session(const char* session_id) {
  if (!gateway_session_id_c_string_is_valid(session_id)) {
    return nullptr;
  }
  auto it = g_gateway_sessions.find(session_id);
  return it == g_gateway_sessions.end() ? nullptr : it->second.get();
}

GatewaySession* gateway_find_session_by_object(object_t* ob) {
  if (!gateway_object_valid(ob)) {
    return nullptr;
  }
  auto it = g_gateway_obj_to_session.find(ob);
  if (it == g_gateway_obj_to_session.end()) {
    return nullptr;
  }

  auto* sess = it->second;
  if (!sess || gateway_resolve_session_object(sess) != ob) {
    g_gateway_obj_to_session.erase(it);
    return nullptr;
  }
  return sess;
}

LPC_INT gateway_session_fifo_depth_total() {
  LPC_INT depth = 0;
  for (const auto& entry : g_gateway_sessions) {
    depth += static_cast<LPC_INT>(entry.second->output_fifo.size());
  }
  return depth;
}

LPC_INT gateway_session_fifo_pending_reservations_total() {
  LPC_INT pending = 0;
  for (const auto& session_entry : g_gateway_sessions) {
    for (const auto& output_entry : session_entry.second->output_fifo) {
      if (!output_entry.ready) {
        pending++;
      }
    }
  }
  return pending;
}

LPC_INT gateway_session_command_input_pending_count() {
  return g_gateway_command_input_pending_sessions.load(std::memory_order_acquire);
}

LPC_INT gateway_session_command_task_pending_count() {
  return g_gateway_command_task_pending_sessions.load(std::memory_order_acquire);
}

LPC_INT gateway_session_command_pending_count() {
  return gateway_session_command_input_pending_count() +
         gateway_session_command_task_pending_count();
}

uint64_t gateway_session_fifo_enqueued_total() {
  uint64_t total = 0;
  for (const auto& entry : g_gateway_sessions) {
    total += entry.second->output_fifo_enqueued;
  }
  return total;
}

uint64_t gateway_session_fifo_flushed_total() {
  uint64_t total = 0;
  for (const auto& entry : g_gateway_sessions) {
    total += entry.second->output_fifo_flushed;
  }
  return total;
}

uint64_t gateway_session_fifo_rejected_total() {
  uint64_t total = 0;
  for (const auto& entry : g_gateway_sessions) {
    total += entry.second->output_fifo_rejected;
  }
  return total;
}

uint64_t gateway_session_fifo_wire_bytes_total() {
  uint64_t total = 0;
  for (const auto& entry : g_gateway_sessions) {
    total += entry.second->output_fifo_wire_bytes;
  }
  return total;
}

uint64_t gateway_session_fifo_wire_bytes_rejected_total() {
  uint64_t total = 0;
  for (const auto& entry : g_gateway_sessions) {
    total += entry.second->output_fifo_wire_bytes_rejected;
  }
  return total;
}

size_t gateway_session_fifo_wire_aggregate_limit() {
  return gateway_write_buffer_limit();
}

size_t gateway_session_fifo_wire_detached_bytes() {
  return g_gateway_detached_output_fifo_wire_bytes;
}

int gateway_flush_session_output_fifo_with_writer(GatewaySession* sess,
                                                  GatewayOutputWriter writer) {
  int flushed = 0;
  if (!sess || sess->master_fd < 0 || !writer) {
    return 0;
  }
  while (!sess->output_fifo.empty()) {
    const auto& entry = sess->output_fifo.front();
    if (!entry.ready) {
      break;
    }
    const auto wire_bytes = entry.wire_bytes.size();
    if (entry.wire_bytes.size() > g_gateway_max_packet_size) {
      gateway_remove_session_output_fifo_wire_bytes(sess, wire_bytes);
      sess->output_fifo.pop_front();
      g_gateway_runtime_counters.output_fifo_oversize_dropped.fetch_add(1,
                                                                        std::memory_order_relaxed);
      continue;
    }
    if (!writer(sess->master_fd, entry.wire_bytes.c_str(), entry.wire_bytes.size())) {
      g_gateway_runtime_counters.output_fifo_writer_failures.fetch_add(1,
                                                                       std::memory_order_relaxed);
      break;
    }
    gateway_remove_session_output_fifo_wire_bytes(sess, wire_bytes);
    sess->output_fifo.pop_front();
    sess->output_fifo_flushed++;
    g_gateway_runtime_counters.output_fifo_flushed.fetch_add(1, std::memory_order_relaxed);
    flushed = 1;
  }
  return flushed;
}

int gateway_flush_session_output_fifo(GatewaySession* sess) {
  return gateway_flush_session_output_fifo_with_writer(sess, gateway_send_raw_to_fd);
}

int gateway_flush_master_output_fifos(int master_fd, size_t budget) {
  if (master_fd < 0 || budget == 0) {
    return 0;
  }
  g_gateway_runtime_counters.master_output_scan_runs_total.fetch_add(1, std::memory_order_relaxed);
  std::vector<GatewaySession*> sessions;
  sessions.reserve(std::min(budget, g_gateway_sessions.size()));
  size_t scanned = 0;
  size_t ready_hits = 0;
  size_t remaining_ready = 0;
  bool budget_hit = false;
  for (const auto& entry : g_gateway_sessions) {
    scanned++;
    if (entry.second && entry.second->master_fd == master_fd &&
        !entry.second->output_fifo.empty() && entry.second->output_fifo.front().ready) {
      if (sessions.size() < budget) {
        ready_hits++;
        sessions.push_back(entry.second.get());
      } else {
        // Budget exhausted: any further ready session remains for the next
        // scheduled continuation flush.
        budget_hit = true;
        remaining_ready++;
      }
    }
  }
  g_gateway_runtime_counters.master_output_scan_entries_total.fetch_add(scanned,
                                                                        std::memory_order_relaxed);
  g_gateway_runtime_counters.master_output_ready_selected_total.fetch_add(
      ready_hits, std::memory_order_relaxed);
  g_gateway_runtime_counters.master_output_ready_remaining_total.fetch_add(
      remaining_ready, std::memory_order_relaxed);
  int flushed = 0;
  for (auto* sess : sessions) {
    flushed += gateway_flush_session_output_fifo(sess);
  }
  g_gateway_runtime_counters.master_output_sessions_flushed_total.fetch_add(
      static_cast<uint64_t>(flushed), std::memory_order_relaxed);
  // A continuation is needed exactly when the budget was exhausted and at
  // least one ready session was left behind.
  if (budget_hit && remaining_ready > 0) {
    g_gateway_runtime_counters.master_output_continuation_needed_total.fetch_add(
        1, std::memory_order_relaxed);
  }
  return flushed;
}

bool gateway_master_output_pending(int master_fd) {
  if (master_fd < 0) {
    return false;
  }
  for (const auto& entry : g_gateway_sessions) {
    if (entry.second && entry.second->master_fd == master_fd &&
        !entry.second->output_fifo.empty() && entry.second->output_fifo.front().ready) {
      return true;
    }
  }
  return false;
}

int gateway_enqueue_session_wire_output(GatewaySession* sess, GatewayWireOutput wire_output) {
  if (!sess || wire_output.empty() || !wire_output.bound_to(sess)) {
    return 0;
  }
  if (sess->output_fifo.size() >= sess->output_fifo_max_depth) {
    sess->output_fifo_rejected++;
    g_gateway_runtime_counters.output_fifo_rejected.fetch_add(1, std::memory_order_relaxed);
    return 0;
  }
  const auto wire_bytes = wire_output.size();
  const auto session_capacity =
      gateway_session_output_fifo_session_can_add_wire_bytes(sess, wire_bytes);
  const auto aggregate_capacity =
      gateway_session_output_fifo_aggregate_can_add_wire_bytes(sess, wire_bytes);
  if (!session_capacity || !aggregate_capacity) {
    if (!aggregate_capacity) {
      gateway_record_session_output_fifo_aggregate_rejection();
    }
    gateway_record_session_output_fifo_wire_rejection(sess);
    return 0;
  }
  GatewayOutputEntry entry;
  entry.wire_bytes = std::move(wire_output).release();
  sess->output_fifo.push_back(std::move(entry));
  gateway_add_session_output_fifo_wire_bytes(sess, wire_bytes);
  sess->output_fifo_enqueued++;
  g_gateway_runtime_counters.output_fifo_enqueued.fetch_add(1, std::memory_order_relaxed);
  sess->last_active = get_current_time();
  gateway_flush_session_output_fifo(sess);
  return 1;
}

int gateway_enqueue_session_protocol_output(GatewaySession* sess, const char* data, size_t len) {
  if (!data) {
    return 0;
  }
  auto wire_output = GatewayWireOutputFactory::protocol_output(sess, std::string_view(data, len));
  return wire_output ? gateway_enqueue_session_wire_output(sess, std::move(*wire_output)) : 0;
}

uint64_t gateway_reserve_session_output(GatewaySession* sess) {
  auto reserve_started_ns = gateway_session_now_ns();
  if (!sess) {
    return 0;
  }
  if (sess->output_fifo.size() >= sess->output_fifo_max_depth) {
    sess->output_fifo_rejected++;
    g_gateway_runtime_counters.output_fifo_rejected.fetch_add(1, std::memory_order_relaxed);
    return 0;
  }

  auto reservation_id =
      g_gateway_next_output_reservation_id.fetch_add(1, std::memory_order_relaxed);
  if (reservation_id == 0 ||
      reservation_id > static_cast<uint64_t>(std::numeric_limits<LPC_INT>::max())) {
    sess->output_fifo_rejected++;
    g_gateway_runtime_counters.output_fifo_rejected.fetch_add(1, std::memory_order_relaxed);
    return 0;
  }
  GatewayOutputEntry entry;
  entry.reservation_id = reservation_id;
  entry.ready = false;
  sess->output_fifo.push_back(std::move(entry));
  sess->output_fifo_enqueued++;
  g_gateway_runtime_counters.output_fifo_enqueued.fetch_add(1, std::memory_order_relaxed);
  g_gateway_runtime_counters.output_fifo_reserved.fetch_add(1, std::memory_order_relaxed);
  sess->last_active = get_current_time();
  gateway_session_record_latency(g_gateway_runtime_counters.output_reserve_ns_total,
                                 g_gateway_runtime_counters.output_reserve_ns_max,
                                 g_gateway_runtime_counters.output_reserve_samples,
                                 gateway_session_now_ns() - reserve_started_ns);
  return reservation_id;
}

bool gateway_reserve_session_outputs(const std::vector<GatewaySession*>& sessions,
                                     const std::vector<uint64_t>& existing_reservation_ids,
                                     GatewaySessionBatchReservationResult* result) {
  std::unordered_set<GatewaySession*> unique_sessions;
  std::vector<std::pair<GatewaySession*, uint64_t>> created;

  if (!result || sessions.empty() || sessions.size() != existing_reservation_ids.size()) {
    return false;
  }
  result->reservation_ids.clear();
  result->reused.clear();
  result->wave_id = 0;
  result->reservation_ids.reserve(sessions.size());
  result->reused.reserve(sessions.size());
  created.reserve(sessions.size());

  // Validate the complete wave before appending anything. A caller may offer
  // an earlier unresolved reservation, but it is reusable only while it is
  // still the tail; any intervening output forces a new FIFO slot.
  for (size_t index = 0; index < sessions.size(); ++index) {
    auto* sess = sessions[index];
    const auto existing_id = existing_reservation_ids[index];
    if (!sess || !unique_sessions.insert(sess).second) {
      return false;
    }
    const bool can_reuse = existing_id > 0 && !sess->output_fifo.empty() &&
                           sess->output_fifo.back().reservation_id == existing_id &&
                           !sess->output_fifo.back().ready &&
                           (!sess->output_fifo.back().pending_message_batch ||
                            !sess->output_fifo.back().pending_message_batch->projection_sealed);
    if (!can_reuse && sess->output_fifo.size() >= sess->output_fifo_max_depth) {
      return false;
    }
  }

  for (size_t index = 0; index < sessions.size(); ++index) {
    auto* sess = sessions[index];
    const auto existing_id = existing_reservation_ids[index];
    const bool can_reuse = existing_id > 0 && !sess->output_fifo.empty() &&
                           sess->output_fifo.back().reservation_id == existing_id &&
                           !sess->output_fifo.back().ready &&
                           (!sess->output_fifo.back().pending_message_batch ||
                            !sess->output_fifo.back().pending_message_batch->projection_sealed);
    if (can_reuse) {
      result->reservation_ids.push_back(existing_id);
      result->reused.push_back(true);
      continue;
    }

    const auto reservation_id = gateway_reserve_session_output(sess);
    if (reservation_id == 0) {
      for (auto it = created.rbegin(); it != created.rend(); ++it) {
        gateway_release_session_output_with_writer(it->first, it->second,
                                                   [](int, const char*, size_t) -> int {
                                                     return 0;
                                                   });
      }
      result->reservation_ids.clear();
      result->reused.clear();
      return false;
    }
    created.emplace_back(sess, reservation_id);
    result->reservation_ids.push_back(reservation_id);
    result->reused.push_back(false);
  }
  return true;
}

GatewayOutputEntry* gateway_find_pending_output_entry(GatewaySession* sess,
                                                      uint64_t reservation_id) {
  if (!sess || reservation_id == 0) {
    return nullptr;
  }
  for (auto& entry : sess->output_fifo) {
    if (entry.reservation_id == reservation_id && !entry.ready) {
      return &entry;
    }
  }
  return nullptr;
}

const GatewayOutputEntry* gateway_find_pending_output_entry(const GatewaySession* sess,
                                                            uint64_t reservation_id) {
  if (!sess || reservation_id == 0) {
    return nullptr;
  }
  for (const auto& entry : sess->output_fifo) {
    if (entry.reservation_id == reservation_id && !entry.ready) {
      return &entry;
    }
  }
  return nullptr;
}

bool gateway_stage_session_wire_output(GatewaySession* sess, uint64_t reservation_id,
                                       GatewayWireOutput wire_output) {
  if (!sess || reservation_id == 0 || wire_output.empty() || !wire_output.bound_to(sess)) {
    return false;
  }
  const auto wire_bytes = wire_output.size();
  for (auto it = sess->output_fifo.begin(); it != sess->output_fifo.end(); ++it) {
    auto& entry = *it;
    if (entry.reservation_id != reservation_id || entry.ready) {
      continue;
    }
    const auto session_capacity =
        gateway_session_output_fifo_session_can_add_wire_bytes(sess, wire_bytes);
    const auto aggregate_capacity =
        gateway_session_output_fifo_aggregate_can_add_wire_bytes(sess, wire_bytes);
    if (!session_capacity || !aggregate_capacity) {
      if (!aggregate_capacity) {
        gateway_record_session_output_fifo_aggregate_rejection();
      }
      gateway_record_session_output_fifo_wire_rejection(sess);
      return false;
    }
    entry.wire_bytes = std::move(wire_output).release();
    entry.ready = true;
    gateway_add_session_output_fifo_wire_bytes(sess, wire_bytes);
    g_gateway_runtime_counters.output_fifo_filled.fetch_add(1, std::memory_order_relaxed);
    if (it != sess->output_fifo.begin() && !sess->output_fifo.front().ready) {
      auto preceding_count = static_cast<uint64_t>(std::distance(sess->output_fifo.begin(), it));
      auto& counters = g_gateway_runtime_counters;
      counters.output_fifo_head_blocked_fills.fetch_add(1, std::memory_order_relaxed);
      counters.output_fifo_head_blocked_predecessors_total.fetch_add(preceding_count,
                                                                     std::memory_order_relaxed);
      auto observed =
          counters.output_fifo_head_blocked_predecessors_max.load(std::memory_order_relaxed);
      while (observed < preceding_count &&
             !counters.output_fifo_head_blocked_predecessors_max.compare_exchange_weak(
                 observed, preceding_count, std::memory_order_relaxed, std::memory_order_relaxed)) {
      }
    }
    sess->last_active = get_current_time();
    return true;
  }
  g_gateway_runtime_counters.output_fifo_reservation_misses.fetch_add(1, std::memory_order_relaxed);
  return false;
}

bool gateway_stage_session_wire_outputs(const std::vector<GatewaySession*>& sessions,
                                        const std::vector<uint64_t>& reservation_ids,
                                        std::vector<GatewayWireOutput>* wire_outputs) {
  struct PendingStage {
    GatewaySession* session{nullptr};
    GatewayOutputEntry* entry{nullptr};
    uint64_t preceding_count{0};
    size_t wire_bytes{0};
  };
  const auto count = sessions.size();
  std::vector<PendingStage> stages;
  std::unordered_set<uint64_t> unique_reservations;
  std::unordered_map<GatewaySession*, size_t> staged_wire_bytes;
  std::unordered_map<int, size_t> staged_aggregate_wire_bytes;
  if (!wire_outputs || count == 0 || reservation_ids.size() != count ||
      wire_outputs->size() != count) {
    return false;
  }
  try {
    stages.reserve(count);
    unique_reservations.reserve(count);
    staged_wire_bytes.reserve(count);
    staged_aggregate_wire_bytes.reserve(count);
    for (size_t index = 0; index < count; ++index) {
      auto* sess = sessions[index];
      const auto reservation_id = reservation_ids[index];
      if (!sess || reservation_id == 0 || (*wire_outputs)[index].empty() ||
          !(*wire_outputs)[index].bound_to(sess) ||
          !unique_reservations.insert(reservation_id).second) {
        return false;
      }
      auto* entry = gateway_find_pending_output_entry(sess, reservation_id);
      if (!entry) {
        return false;
      }
      const auto wire_bytes = (*wire_outputs)[index].size();
      auto& session_staged_wire_bytes = staged_wire_bytes[sess];
      if (wire_bytes > std::numeric_limits<size_t>::max() - session_staged_wire_bytes) {
        return false;
      }
      session_staged_wire_bytes += wire_bytes;
      if (sess->output_fifo_budget_tracked) {
        auto& aggregate_wire_bytes =
            staged_aggregate_wire_bytes[gateway_output_fifo_aggregate_bucket_key(sess->master_fd)];
        if (wire_bytes > std::numeric_limits<size_t>::max() - aggregate_wire_bytes) {
          return false;
        }
        aggregate_wire_bytes += wire_bytes;
      }
      uint64_t preceding_count = 0;
      for (auto it = sess->output_fifo.begin(); it != sess->output_fifo.end(); ++it) {
        if (&*it == entry) {
          break;
        }
        ++preceding_count;
      }
      stages.push_back({sess, entry, preceding_count, wire_bytes});
    }
  } catch (const std::exception&) {
    return false;
  }

  bool wire_capacity_rejected = false;
  for (const auto& [sess, wire_bytes] : staged_wire_bytes) {
    if (gateway_session_output_fifo_session_can_add_wire_bytes(sess, wire_bytes)) {
      continue;
    }
    gateway_record_session_output_fifo_wire_rejection(sess);
    wire_capacity_rejected = true;
  }
  if (wire_capacity_rejected) {
    return false;
  }

  std::unordered_set<int> rejected_aggregate_buckets;
  for (const auto& [master_fd, wire_bytes] : staged_aggregate_wire_bytes) {
    if (!gateway_output_fifo_aggregate_bucket_can_add(master_fd, wire_bytes)) {
      rejected_aggregate_buckets.insert(master_fd);
    }
  }
  if (!rejected_aggregate_buckets.empty()) {
    g_gateway_runtime_counters.output_fifo_aggregate_wire_bytes_rejected.fetch_add(
        rejected_aggregate_buckets.size(), std::memory_order_relaxed);
    for (const auto& [sess, wire_bytes] : staged_wire_bytes) {
      (void)wire_bytes;
      if (sess->output_fifo_budget_tracked &&
          rejected_aggregate_buckets.count(
              gateway_output_fifo_aggregate_bucket_key(sess->master_fd))) {
        gateway_record_session_output_fifo_wire_rejection(sess);
      }
    }
    return false;
  }

  // No operation below this point can reject an item. The complete wave is
  // committed before any writer is invoked.
  for (size_t index = 0; index < count; ++index) {
    auto& stage = stages[index];
    stage.entry->wire_bytes = std::move((*wire_outputs)[index]).release();
    stage.entry->ready = true;
    gateway_add_session_output_fifo_wire_bytes(stage.session, stage.wire_bytes);
    g_gateway_runtime_counters.output_fifo_filled.fetch_add(1, std::memory_order_relaxed);
    if (stage.preceding_count > 0 && !stage.session->output_fifo.front().ready) {
      auto& counters = g_gateway_runtime_counters;
      counters.output_fifo_head_blocked_fills.fetch_add(1, std::memory_order_relaxed);
      counters.output_fifo_head_blocked_predecessors_total.fetch_add(stage.preceding_count,
                                                                     std::memory_order_relaxed);
      auto observed =
          counters.output_fifo_head_blocked_predecessors_max.load(std::memory_order_relaxed);
      while (observed < stage.preceding_count &&
             !counters.output_fifo_head_blocked_predecessors_max.compare_exchange_weak(
                 observed, stage.preceding_count, std::memory_order_relaxed,
                 std::memory_order_relaxed)) {
      }
    }
    stage.session->last_active = get_current_time();
  }
  return true;
}

int gateway_fill_session_wire_output_with_writer(GatewaySession* sess, uint64_t reservation_id,
                                                 GatewayWireOutput wire_output,
                                                 GatewayOutputWriter writer) {
  if (!writer || !gateway_stage_session_wire_output(sess, reservation_id, std::move(wire_output))) {
    return 0;
  }
  gateway_flush_session_output_fifo_with_writer(sess, writer);
  return 1;
}

bool gateway_force_remove_session_output(GatewaySession* sess, uint64_t reservation_id) {
  if (!sess || reservation_id == 0) {
    return false;
  }
  for (auto it = sess->output_fifo.begin(); it != sess->output_fifo.end(); ++it) {
    if (it->reservation_id != reservation_id) {
      continue;
    }
    if (it->ready) {
      gateway_remove_session_output_fifo_wire_bytes(sess, it->wire_bytes.size());
      g_gateway_runtime_counters.output_fifo_destroyed_ready.fetch_add(1,
                                                                       std::memory_order_relaxed);
    } else {
      g_gateway_runtime_counters.output_fifo_destroyed_pending.fetch_add(1,
                                                                         std::memory_order_relaxed);
    }
    sess->output_fifo.erase(it);
    g_gateway_runtime_counters.room_output_projection_forced_cleanup.fetch_add(
        1, std::memory_order_relaxed);
    return true;
  }
  return false;
}

bool gateway_stage_session_output_release(GatewaySession* sess, uint64_t reservation_id) {
  if (!sess || reservation_id == 0) {
    return false;
  }
  for (auto it = sess->output_fifo.begin(); it != sess->output_fifo.end(); ++it) {
    if (it->reservation_id != reservation_id || it->ready) {
      continue;
    }
    sess->output_fifo.erase(it);
    g_gateway_runtime_counters.output_fifo_released.fetch_add(1, std::memory_order_relaxed);
    sess->last_active = get_current_time();
    return true;
  }
  return false;
}

mapping_t* gateway_owner_output_quiesce(const char* reason) {
  if (!vm_context_is_main_thread()) {
    auto* result = allocate_mapping(24);
    add_mapping_pair(result, "success", 0);
    add_mapping_string(result, "state", "main_thread_required");
    add_mapping_string(result, "quiesce_model", "drain_then_immediate_owner_stop_v1");
    add_mapping_pair(result, "counts_available", 0);
    add_mapping_pair(result, "room_waves_before", -1);
    add_mapping_pair(result, "room_pending_before", -1);
    add_mapping_pair(result, "room_watches_before", -1);
    add_mapping_pair(result, "room_reservations_before", -1);
    add_mapping_pair(result, "session_watches_before", -1);
    add_mapping_pair(result, "session_reservations_before", -1);
    add_mapping_pair(result, "cancelled_futures", 0);
    add_mapping_pair(result, "released_reservations", 0);
    add_mapping_pair(result, "room_waves_after", -1);
    add_mapping_pair(result, "room_pending_after", -1);
    add_mapping_pair(result, "room_watches_after", -1);
    add_mapping_pair(result, "room_reservations_after", -1);
    add_mapping_pair(result, "session_watches_after", -1);
    add_mapping_pair(result, "session_reservations_after", -1);
    add_mapping_pair(result, "requires_immediate_owner_stop", 1);
    add_mapping_pair(result, "main_thread", 0);
    return result;
  }

  const auto count_room_watches = [] {
    LPC_INT count = 0;
    for (const auto& [reservation_id, watch] : g_gateway_session_future_watches) {
      (void)reservation_id;
      if (watch.output_kind == GatewayFutureOutputKind::kValidatedWire &&
          watch.room_output_wave_id != 0) {
        ++count;
      }
    }
    return count;
  };
  const auto count_session_watches = [] {
    return g_gateway_session_future_watches.size() >
                   static_cast<size_t>(std::numeric_limits<LPC_INT>::max())
               ? std::numeric_limits<LPC_INT>::max()
               : static_cast<LPC_INT>(g_gateway_session_future_watches.size());
  };
  const auto count_reservations = [](bool room_only) {
    LPC_INT count = 0;
    const auto increment = [&count] {
      if (count < std::numeric_limits<LPC_INT>::max()) {
        ++count;
      }
    };
    for (const auto& [reservation_id, watch] : g_gateway_session_future_watches) {
      (void)reservation_id;
      const auto room_watch = watch.output_kind == GatewayFutureOutputKind::kValidatedWire &&
                              watch.room_output_wave_id != 0;
      if (room_only && !room_watch) {
        continue;
      }
      auto* sess = gateway_find_session(watch.session_id.c_str());
      if (gateway_session_has_pending_reservation(sess, watch.reservation_id)) {
        increment();
      }
    }
    for (const auto& [wave_id, wave] : g_gateway_room_output_waves) {
      (void)wave_id;
      for (const auto& item : wave.items) {
        if (item.reservation_closed ||
            g_gateway_session_future_watches.find(item.watch.reservation_id) !=
                g_gateway_session_future_watches.end()) {
          continue;
        }
        auto* sess = gateway_find_session(item.watch.session_id.c_str());
        if (gateway_session_has_pending_reservation(sess, item.watch.reservation_id)) {
          increment();
        }
      }
    }
    return count;
  };

  const auto waves_before = static_cast<LPC_INT>(g_gateway_room_output_waves.size());
  const auto pending_before = gateway_room_output_projection_pending_count();
  const auto watches_before = count_room_watches();
  const auto reservations_before = count_reservations(true);
  const auto session_watches_before = count_session_watches();
  const auto session_reservations_before = count_reservations(false);
  size_t cancelled_futures = 0;

  while (!g_gateway_room_output_waves.empty()) {
    cancelled_futures += gateway_abort_room_output_wave(
        g_gateway_room_output_waves.begin()->first,
        reason && reason[0] ? reason : "gateway owner output quiesce", nullptr);
  }

  while (!g_gateway_session_future_watches.empty()) {
    const auto reservation_id = g_gateway_session_future_watches.begin()->first;
    auto detached = gateway_detach_session_future_watch(reservation_id);
    if (!detached) {
      break;
    }
    gateway_consume_cancelled_future(detached->future_id,
                                     reason && reason[0] ? reason : "gateway owner output quiesce");
    gateway_finalize_cancelled_session_future_watch(
        *detached, reason && reason[0] ? reason : "gateway owner output quiesce", true);
    ++cancelled_futures;
    g_gateway_runtime_counters.future_watches_cancelled.fetch_add(1, std::memory_order_relaxed);
    if (detached->output_kind == GatewayFutureOutputKind::kValidatedWire) {
      g_gateway_runtime_counters.room_output_projection_failed.fetch_add(1,
                                                                         std::memory_order_relaxed);
      g_gateway_runtime_counters.room_output_projection_released.fetch_add(
          1, std::memory_order_relaxed);
    }
  }

  const auto waves_after = static_cast<LPC_INT>(g_gateway_room_output_waves.size());
  const auto pending_after = gateway_room_output_projection_pending_count();
  const auto watches_after = count_room_watches();
  const auto reservations_after = count_reservations(true);
  const auto session_watches_after = count_session_watches();
  const auto session_reservations_after = count_reservations(false);
  const auto success = waves_after == 0 && pending_after == 0 && watches_after == 0 &&
                       reservations_after == 0 && session_watches_after == 0 &&
                       session_reservations_after == 0;
  auto* result = allocate_mapping(24);
  add_mapping_pair(result, "success", success ? 1 : 0);
  add_mapping_string(result, "state", success ? "quiesced" : "quiesce_incomplete");
  add_mapping_string(result, "quiesce_model", "drain_then_immediate_owner_stop_v1");
  add_mapping_pair(result, "counts_available", 1);
  add_mapping_pair(result, "room_waves_before", waves_before);
  add_mapping_pair(result, "room_pending_before", pending_before);
  add_mapping_pair(result, "room_watches_before", watches_before);
  add_mapping_pair(result, "room_reservations_before", reservations_before);
  add_mapping_pair(result, "session_watches_before", session_watches_before);
  add_mapping_pair(result, "session_reservations_before", session_reservations_before);
  add_mapping_pair(result, "cancelled_futures", static_cast<LPC_INT>(cancelled_futures));
  add_mapping_pair(result, "released_reservations",
                   std::max<LPC_INT>(0, session_reservations_before - session_reservations_after));
  add_mapping_pair(result, "room_waves_after", waves_after);
  add_mapping_pair(result, "room_pending_after", pending_after);
  add_mapping_pair(result, "room_watches_after", watches_after);
  add_mapping_pair(result, "room_reservations_after", reservations_after);
  add_mapping_pair(result, "session_watches_after", session_watches_after);
  add_mapping_pair(result, "session_reservations_after", session_reservations_after);
  add_mapping_pair(result, "requires_immediate_owner_stop", 1);
  add_mapping_pair(result, "main_thread", 1);
  return result;
}

int gateway_fill_session_protocol_output_with_writer(GatewaySession* sess, uint64_t reservation_id,
                                                     const char* data, size_t len,
                                                     GatewayOutputWriter writer) {
  if (!data || !writer) {
    return 0;
  }
  auto wire_output = GatewayWireOutputFactory::protocol_output(sess, std::string_view(data, len));
  return wire_output ? gateway_fill_session_wire_output_with_writer(sess, reservation_id,
                                                                    std::move(*wire_output), writer)
                     : 0;
}

int gateway_release_session_output_with_writer(GatewaySession* sess, uint64_t reservation_id,
                                               GatewayOutputWriter writer) {
  if (!sess || reservation_id == 0 || !writer) {
    return 0;
  }
  for (auto it = sess->output_fifo.begin(); it != sess->output_fifo.end(); ++it) {
    if (it->reservation_id != reservation_id || it->ready) {
      continue;
    }
    sess->output_fifo.erase(it);
    g_gateway_runtime_counters.output_fifo_released.fetch_add(1, std::memory_order_relaxed);
    gateway_flush_session_output_fifo_with_writer(sess, writer);
    return 1;
  }
  g_gateway_runtime_counters.output_fifo_reservation_misses.fetch_add(1, std::memory_order_relaxed);
  return 0;
}

int gateway_release_session_output(GatewaySession* sess, uint64_t reservation_id) {
  return gateway_release_session_output_with_writer(sess, reservation_id, gateway_send_raw_to_fd);
}

uint64_t gateway_reserve_session_output_for_object(object_t* ob) {
  if (!vm_context_is_main_thread()) {
    return 0;
  }
  return gateway_reserve_session_output(gateway_find_session_by_object(ob));
}

int gateway_fill_session_output_for_object(object_t* ob, uint64_t reservation_id, const char* data,
                                           size_t len) {
  if (!vm_context_is_main_thread() || !data) {
    return 0;
  }
  auto* sess = gateway_find_session_by_object(ob);
  if (!sess) {
    return 0;
  }

  if (!gateway_fill_session_protocol_output_with_writer(sess, reservation_id, data, len,
                                                        gateway_send_raw_to_fd)) {
    return 0;
  }
  return 1;
}

int gateway_release_session_output_for_object(object_t* ob, uint64_t reservation_id) {
  if (!vm_context_is_main_thread()) {
    return 0;
  }
  auto* sess = gateway_find_session_by_object(ob);
  if (!sess || !gateway_release_session_output(sess, reservation_id)) {
    return 0;
  }
  return 1;
}

int gateway_session_pending_reservation_has_ready_successor_for_object(object_t* ob,
                                                                       uint64_t reservation_id) {
  if (!vm_context_is_main_thread() || !gateway_object_valid(ob)) {
    return 0;
  }
  return gateway_session_pending_reservation_has_ready_successor(gateway_find_session_by_object(ob),
                                                                 reservation_id)
             ? 1
             : 0;
}

int gateway_bind_session_object(const char* session_id, object_t* ob, const char* ip, int port,
                                int master_fd) {
  GatewaySession* sess;

  if (!gateway_object_valid(ob) || !gateway_session_id_c_string_is_valid(session_id)) {
    return 0;
  }

  sess = gateway_find_session(session_id);
  if (!sess) {
    if (g_gateway_max_sessions > 0 && gateway_get_session_count() >= g_gateway_max_sessions) {
      return 0;
    }
    auto created = std::make_unique<GatewaySession>();
    created->session_id = session_id;
    created->connected_at = get_current_time();
    created->last_active = created->connected_at;
    sess = created.get();
    g_gateway_sessions[session_id] = std::move(created);
  }

  sess->real_ip = ip ? ip : "";
  sess->real_port = port;
  gateway_track_session_output_fifo_budget(sess);
  gateway_move_session_output_fifo_budget(sess, master_fd);
  sess->master_fd = master_fd;
  sess->detached_at = 0;
  sess->user_ob = ob;
  sess->user_ob_name = ob->obname ? ob->obname : "";
  sess->user_ob_load_time = ob->load_time;
  sess->last_active = get_current_time();
  g_gateway_obj_to_session[ob] = sess;
  return 1;
}

object_t* gateway_rebind_session_internal(const char* session_id, const char* ip, int port,
                                          int master_fd) {
  g_gateway_runtime_counters.session_rebind_attempts.fetch_add(1, std::memory_order_relaxed);
  auto* sess = gateway_find_session(session_id);
  auto* ob = gateway_resolve_session_object(sess);
  if (!sess || !gateway_object_valid(ob) || !ob->interactive ||
      !(ob->interactive->iflags & GATEWAY_SESSION) || master_fd < 0) {
    g_gateway_runtime_counters.session_rebind_rejected.fetch_add(1, std::memory_order_relaxed);
    return nullptr;
  }

  auto* user = ob->interactive;
  sess->real_ip = ip ? ip : "";
  sess->real_port = port;
  gateway_track_session_output_fifo_budget(sess);
  gateway_move_session_output_fifo_budget(sess, master_fd);
  sess->master_fd = master_fd;
  sess->detached_at = 0;
  sess->last_active = get_current_time();
  user->gateway_master_fd = master_fd;
  user->gateway_real_port = port;
  user->last_time = sess->last_active;
  if (user->gateway_real_ip) {
    FREE_MSTR(user->gateway_real_ip);
  }
  user->gateway_real_ip = string_copy(ip ? ip : "", "gateway_real_ip");
  gateway_flush_session_output_fifo(sess);
  g_gateway_runtime_counters.session_rebind_completed.fetch_add(1, std::memory_order_relaxed);
  return ob;
}

void gateway_unbind_session_object(object_t* ob) {
  auto* sess = gateway_find_session_by_object(ob);
  if (!sess) {
    return;
  }
  std::string session_id = sess->session_id;
  gateway_cancel_session_future_watches(session_id, sess, "gateway session unbound", false);
  sess = gateway_find_session(session_id.c_str());
  auto object_it = g_gateway_obj_to_session.find(ob);
  if (!sess || gateway_resolve_session_object(sess) != ob ||
      object_it == g_gateway_obj_to_session.end() || object_it->second != sess) {
    return;
  }
  gateway_release_command_input_pending(sess);
  gateway_release_command_task_pending(sess);
  g_gateway_obj_to_session.erase(object_it);
  gateway_discard_session_output_fifo(sess);
  gateway_untrack_session_output_fifo_budget(sess);
  g_gateway_sessions.erase(session_id);
}

void gateway_cleanup_master_sessions(int master_fd) {
  for (const auto& entry : g_gateway_sessions) {
    auto* sess = entry.second.get();
    if (!sess || sess->master_fd != master_fd) {
      continue;
    }
    gateway_move_session_output_fifo_budget(sess, -1);
    sess->master_fd = -1;
    sess->detached_at = get_current_time();
    if (auto* ob = gateway_resolve_session_object(sess);
        gateway_object_valid(ob) && ob->interactive) {
      ob->interactive->gateway_master_fd = -1;
    }
    g_gateway_runtime_counters.sessions_detached.fetch_add(1, std::memory_order_relaxed);
  }
}

bool gateway_is_session(object_t* ob) {
  return ob && ob->interactive && (ob->interactive->iflags & GATEWAY_SESSION);
}

int gateway_probe_suppress_once_for_object(object_t* ob) {
  auto* sess = gateway_find_session_by_object(ob);
  if (!sess) {
    return 0;
  }
  sess->probe_suppressed_once = true;
  return 1;
}

bool gateway_probe_suppressed_for_object(object_t* ob) {
  auto* sess = gateway_find_session_by_object(ob);
  return sess && sess->probe_suppressed_once;
}

void gateway_probe_finish_suppressed_command_for_object(object_t* ob) {
  auto* sess = gateway_find_session_by_object(ob);
  if (sess) {
    sess->probe_suppressed_once = false;
  }
}

uint64_t gateway_enqueue_pending_command_internal(object_t* user) {
  if (!gateway_is_session(user) || !user->interactive || !user->obname ||
      (user->flags & O_DESTRUCTED)) {
    g_gateway_runtime_counters.command_tasks_rejected.fetch_add(1, std::memory_order_relaxed);
    return 0;
  }

  auto* sess = gateway_find_session_by_object(user);
  if (!gateway_mark_command_task_pending(sess)) {
    g_gateway_runtime_counters.command_tasks_rejected.fetch_add(1, std::memory_order_relaxed);
    g_gateway_runtime_counters.command_tasks_rejected_pending.fetch_add(1,
                                                                        std::memory_order_relaxed);
    return 0;
  }
  auto* ip = user->interactive;
  auto command_snapshot = gateway_pending_command_snapshot(ip);
  std::string session_id = ip->gateway_session_id ? ip->gateway_session_id : "";
  auto snapshot_ready = (ip->iflags & CMD_IN_BUF) != 0;
  auto payload = gateway_command_task_payload(ip, snapshot_ready, command_snapshot.size());
  /*
   * process_user_command_snapshot() still consumes interactive_t, command_giver
   * and global VM parser state. Keep this path on the main thread until command
   * execution is fully detached from interactive/session objects.
   */
  auto main_task_policy = VM_OWNER_MAIN_TASK_IO_ADAPTER;
  auto enqueued_at = gateway_session_now_ns();
  auto task_id = vm_owner_enqueue_main_task_with_payload(
      user, "gateway_command_execute", "process_user_command", "gateway_command_input", &payload,
      [user, session_id, command_snapshot, enqueued_at] {
        gateway_session_record_latency(
            g_gateway_runtime_counters.command_enqueue_to_dispatch_ns_total,
            g_gateway_runtime_counters.command_enqueue_to_dispatch_ns_max,
            g_gateway_runtime_counters.command_enqueue_to_dispatch_samples,
            gateway_session_now_ns() - enqueued_at);
        auto* active_user = resolve_active_session_owner(session_id.c_str(), user);
        auto* active_ip = active_user ? active_user->interactive : nullptr;
        if (!gateway_executor_session_current(active_user, active_ip)) {
          vm_owner_record_task_trace(user ? vm_owner_id(user) : vm_owner_default_id(),
                                     "gateway_command_execute", "process_user_command",
                                     user ? vm_owner_epoch(user) : 0, "session_stale");
          g_gateway_runtime_counters.command_tasks_stale.fetch_add(1, std::memory_order_relaxed);
          gateway_clear_command_task_pending(session_id);
          vm_context_set_current_interactive(vm_context(), nullptr);
          return;
        }
        set_eval(max_eval_cost);
        auto execute_started_at = gateway_session_now_ns();
        process_user_command_snapshot(active_ip, command_snapshot.c_str(), command_snapshot.size());
        gateway_session_record_latency(g_gateway_runtime_counters.command_execute_ns_total,
                                       g_gateway_runtime_counters.command_execute_ns_max,
                                       g_gateway_runtime_counters.command_execute_samples,
                                       gateway_session_now_ns() - execute_started_at);
        gateway_finish_command_task(session_id, active_user);
        vm_context_set_current_interactive(vm_context(), nullptr);
      },
      [session_id] {
        gateway_clear_command_task_pending(session_id);
      },
      "gateway_command_execution_frame_v1", "owner_scope_current_interactive_command_giver",
      "owner_owned_snapshot_main_thread_consume", kGatewayCommandExecutorActivationBlocker, true,
      true, "main_thread_vmcontext_scope", "", snapshot_ready ? command_snapshot.c_str() : nullptr,
      command_snapshot.size(), main_task_policy);
  if (task_id == 0) {
    g_gateway_runtime_counters.command_tasks_rejected.fetch_add(1, std::memory_order_relaxed);
    gateway_clear_command_task_pending(session_id);
  } else {
    g_gateway_runtime_counters.command_tasks_enqueued.fetch_add(1, std::memory_order_relaxed);
  }
  free_svalue(&payload, "gateway_command_task_payload");
  return task_id;
}

int gateway_process_pending_command_internal(object_t* user) {
  if (!gateway_is_session(user) || !user->interactive) {
    return 0;
  }
  gateway_command_callback(0, 0, user->interactive);
  auto drained = vm_owner_drain_main_tasks(kGatewayCommandMainDrainBudget);
  g_gateway_runtime_counters.main_drain_runs.fetch_add(1, std::memory_order_relaxed);
  g_gateway_runtime_counters.main_drain_tasks_total.fetch_add(static_cast<uint64_t>(drained),
                                                              std::memory_order_relaxed);
  gateway_session_record_max(g_gateway_runtime_counters.main_drain_tasks_max,
                             static_cast<uint64_t>(drained));
  if (drained >= kGatewayCommandMainDrainBudget) {
    g_gateway_runtime_counters.main_drain_budget_hits.fetch_add(1, std::memory_order_relaxed);
  }
  return 1;
}

void gateway_session_exec_update(object_t* new_ob, object_t* old_ob) {
  auto* sess = gateway_find_session_by_object(old_ob);

  if (!sess || !new_ob || !old_ob || !new_ob->interactive) {
    return;
  }
  const std::string session_id = sess->session_id;
  gateway_cancel_session_future_watches(session_id, sess, "gateway session exec", true);
  sess = gateway_find_session(session_id.c_str());
  if (!sess || !gateway_object_valid(new_ob) || !gateway_object_valid(old_ob) ||
      !new_ob->interactive || gateway_resolve_session_object(sess) != old_ob) {
    return;
  }
  new_ob->interactive->ob = new_ob;
  g_gateway_obj_to_session.erase(old_ob);
  g_gateway_obj_to_session[new_ob] = sess;
  sess->user_ob = new_ob;
  sess->user_ob_name = new_ob->obname ? new_ob->obname : "";
  sess->user_ob_load_time = new_ob->load_time;
}

void gateway_handle_remove_interactive(interactive_t* ip) {
  if (!ip || !(ip->iflags & GATEWAY_SESSION)) {
    return;
  }
  gateway_unbind_session_object(ip->ob);
}

int gateway_send_to_session(const char* session_id, const char* data, size_t len) {
  auto* sess = gateway_find_session(session_id);

  if (!sess || !data) {
    return 0;
  }

  if (g_gateway_debug) {
    debug_message("[gateway] output sid=%s len=%zu\n", session_id, len);
  }
  return gateway_enqueue_session_protocol_output(sess, data, len);
}

std::string gateway_encode_output_envelope_for_test(const std::string& session_id, const char* data,
                                                    size_t len) {
  return gateway_encode_output_envelope(session_id, data, len);
}

int gateway_enqueue_session_wire_json_for_test(GatewaySession* sess, const std::string& wire_json) {
  try {
    auto payload = nlohmann::json::parse(wire_json);
    auto wire_output = GatewayWireOutputFactory::southbound_json(sess, payload);
    return wire_output ? gateway_enqueue_session_wire_output(sess, std::move(*wire_output)) : 0;
  } catch (const std::exception&) {
    return 0;
  }
}

int gateway_enqueue_session_payload_json_for_test(GatewaySession* sess,
                                                  const std::string& payload_json) {
  try {
    auto wire_output = gateway_prepare_session_send_wire(sess, nlohmann::json::parse(payload_json));
    return wire_output ? gateway_enqueue_session_wire_output(sess, std::move(*wire_output)) : 0;
  } catch (const std::exception&) {
    return 0;
  }
}

bool gateway_fill_projected_wires_for_test(const std::vector<GatewaySession*>& sessions,
                                           const std::vector<uint64_t>& reservation_ids,
                                           const std::vector<std::string>& wire_json,
                                           GatewayOutputWriter writer) {
  if (sessions.empty() || sessions.size() != reservation_ids.size() ||
      sessions.size() != wire_json.size() || !writer) {
    return false;
  }
  std::vector<GatewayWireOutput> wire_outputs;
  wire_outputs.reserve(sessions.size());
  for (size_t index = 0; index < sessions.size(); ++index) {
    auto wire_output =
        GatewayWireOutputFactory::validated_projected_wire(sessions[index], wire_json[index]);
    if (!wire_output) {
      return false;
    }
    wire_outputs.push_back(std::move(*wire_output));
  }
  if (!gateway_stage_session_wire_outputs(sessions, reservation_ids, &wire_outputs)) {
    return false;
  }
  for (auto* sess : sessions) {
    gateway_flush_session_output_fifo_with_writer(sess, writer);
  }
  return true;
}

void gateway_reset_projected_wire_full_validation_count_for_test() {
  g_gateway_projected_wire_full_validation_count.store(0, std::memory_order_relaxed);
}

uint64_t gateway_projected_wire_full_validation_count_for_test() {
  return g_gateway_projected_wire_full_validation_count.load(std::memory_order_relaxed);
}

bool gateway_drop_room_output_wave_for_test(uint64_t reservation_id) {
  const auto watch_it = g_gateway_session_future_watches.find(reservation_id);
  if (watch_it == g_gateway_session_future_watches.end() ||
      watch_it->second.room_output_wave_id == 0) {
    return false;
  }
  const auto wave_it = g_gateway_room_output_waves.find(watch_it->second.room_output_wave_id);
  if (wave_it == g_gateway_room_output_waves.end()) {
    return false;
  }
  if (wave_it->second.retry_schedule) {
    g_gateway_room_output_retry_schedule.erase(*wave_it->second.retry_schedule);
  }
  g_gateway_room_output_waves.erase(wave_it);
  return true;
}

std::string gateway_encode_preencoded_chat_batch_for_test(
    const std::vector<std::string>& stable_children_json, LPC_INT message_epoch,
    LPC_INT first_server_seq, LPC_INT sent_at, const std::string& outer_dynamic_json) {
  std::vector<std::string_view> views;
  std::string frame;

  views.reserve(stable_children_json.size());
  for (const auto& stable_json : stable_children_json) {
    views.emplace_back(stable_json);
  }
  if (!gateway_build_preencoded_chat_batch_frame(views, message_epoch, first_server_seq, sent_at,
                                                 outer_dynamic_json, &frame)) {
    return "";
  }
  return frame;
}

std::string gateway_encode_preencoded_message_event_batch_for_test(
    const std::vector<std::string>& stable_children_json,
    const std::vector<std::string>& scope_types, const std::string& scope_id,
    const std::vector<LPC_INT>& message_seqs, const std::vector<LPC_INT>& server_seqs,
    const std::vector<LPC_INT>& message_epochs, const std::vector<LPC_INT>& sent_ats,
    LPC_INT slot_server_seq, LPC_INT slot_epoch, LPC_INT slot_sent_at) {
  std::vector<std::string_view> stable_views;
  std::vector<std::string_view> scope_type_views;
  std::string frame;

  stable_views.reserve(stable_children_json.size());
  for (const auto& stable_json : stable_children_json) {
    stable_views.emplace_back(stable_json);
  }
  scope_type_views.reserve(scope_types.size());
  for (const auto& scope_type : scope_types) {
    scope_type_views.emplace_back(scope_type);
  }
  if (!gateway_build_preencoded_message_event_batch_frame(
          stable_views, scope_type_views, scope_id, message_seqs, server_seqs, message_epochs,
          sent_ats, slot_server_seq, slot_epoch, slot_sent_at, &frame)) {
    return {};
  }
  return frame;
}

void gateway_clear_message_event_template_cache_for_test() {
  g_gateway_message_event_template_cache.clear();
  g_gateway_message_event_template_cache_bytes = 0;
}

void gateway_fail_next_command_event_for_test() {
  g_gateway_fail_next_command_event_for_test = true;
}

object_t* gateway_create_session_internal(const char* session_id, svalue_t* data_val,
                                          const char* ip, int port, int master_fd) {
  object_t* ob;
  svalue_t* ret;
  interactive_t* user;
  int has_gateway_logon;

  if (!gateway_session_id_c_string_is_valid(session_id) || gateway_find_session(session_id) ||
      !g_event_base ||
      (g_gateway_max_sessions > 0 && gateway_get_session_count() >= g_gateway_max_sessions)) {
    return nullptr;
  }

  if (g_gateway_debug) {
    debug_message("[gateway] create_session sid=%s ip=%s port=%d master_fd=%d\n", session_id,
                  ip ? ip : "", port, master_fd);
  }

  save_command_giver(master_ob);
  master_ob->flags |= O_ONCE_INTERACTIVE;

  user = user_add();
  if (!user) {
    master_ob->flags &= ~O_ONCE_INTERACTIVE;
    restore_command_giver();
    return nullptr;
  }
  user->connection_type = PORT_TYPE_GATEWAY;
  user->ob = master_ob;
  user->last_time = get_current_time();
  user->fd = -1;
  user->local_port = 0;
  user->external_port = -1;
  user->iflags |= GATEWAY_SESSION;
  user->gateway_session_id = string_copy(session_id, "gateway_session_id");
  user->gateway_real_ip = string_copy(ip ? ip : "", "gateway_real_ip");
  user->gateway_real_port = port;
  user->gateway_master_fd = master_fd;
  if (g_gateway_fail_next_command_event_for_test) {
    g_gateway_fail_next_command_event_for_test = false;
    user->ev_command = nullptr;
  } else {
    user->ev_command = evtimer_new(g_event_base, gateway_command_callback, user);
  }
  if (!user->ev_command) {
    cleanup_temp_gateway_interactive(user);
    master_ob->flags &= ~O_ONCE_INTERACTIVE;
    restore_command_giver();
    return nullptr;
  }

  master_ob->interactive = user;
  set_eval(max_eval_cost);
  ret = safe_apply_master_ob(APPLY_CONNECT, 0);
  restore_command_giver();
  if (!ret || ret == (svalue_t*)-1 || ret->type != T_OBJECT) {
    cleanup_temp_gateway_interactive(master_ob->interactive);
    master_ob->flags &= ~O_ONCE_INTERACTIVE;
    return nullptr;
  }

  ob = ret->u.ob;
  ob->interactive = master_ob->interactive;
  ob->interactive->ob = ob;
  ob->interactive->iflags |= (HAS_WRITE_PROMPT | HAS_PROCESS_INPUT);
  ob->flags |= O_ONCE_INTERACTIVE;
  master_ob->flags &= ~O_ONCE_INTERACTIVE;
  master_ob->interactive = nullptr;
  add_ref(ob, "gateway_create_session");

  query_name_by_addr(ob);
  save_command_giver(ob);
  set_prompt("> ");
  restore_command_giver();

  if (!gateway_bind_session_object(session_id, ob, ip, port, master_fd)) {
    if (ob->interactive) {
      remove_interactive(ob, 1);
    } else {
      free_object(&ob, "gateway_create_session_failed_bind");
    }
    return nullptr;
  }

  has_gateway_logon = function_exists("gateway_logon", ob, 0) ? 1 : 0;
  save_command_giver(ob);
  {
    VMOwnerScope owner_scope(vm_context(), vm_owner_id(ob), vm_owner_epoch(ob));
    VMCurrentInteractiveScope interactive_scope(vm_context(), ob);
    vm_owner_record_task_trace(vm_owner_id(ob), "gateway",
                               has_gateway_logon ? "gateway_logon" : "logon", vm_owner_epoch(ob),
                               "dispatched");
    if (has_gateway_logon) {
      if (data_val) {
        push_svalue(data_val);
        ret = safe_apply("gateway_logon", ob, 1, ORIGIN_DRIVER);
      } else {
        ret = safe_apply("gateway_logon", ob, 0, ORIGIN_DRIVER);
      }
    } else {
      ret = safe_apply("logon", ob, 0, ORIGIN_DRIVER);
    }
  }
  restore_command_giver();

  if (!ret) {
    auto* active_ob = resolve_active_session_owner(session_id, ob);
    if (active_ob && active_ob->interactive) {
      remove_interactive(active_ob, 0);
    } else {
      gateway_unbind_session_object(ob);
      free_object(&ob, "gateway_create_session_failed_logon");
    }
    return nullptr;
  }

  return resolve_active_session_owner(session_id, ob);
}

int gateway_destroy_session_internal(const char* session_id, const char* reason_code,
                                     const char* reason_text) {
  if (!gateway_session_id_c_string_is_valid(session_id)) {
    return 0;
  }
  const std::string session_key = session_id ? session_id : "";
  auto* sess = gateway_find_session(session_key.c_str());
  auto* ob = gateway_resolve_session_object(sess);
  const char* reason_code_str = reason_code && reason_code[0] ? reason_code : "client_disconnected";
  const char* reason_text_str = reason_text && reason_text[0] ? reason_text : reason_code_str;

  if (!sess) {
    return 0;
  }
  gateway_cancel_session_future_watches(session_key, sess, "gateway session destroyed", false);
  sess = gateway_find_session(session_key.c_str());
  if (!sess) {
    return 1;
  }
  ob = gateway_resolve_session_object(sess);
  if (gateway_object_valid(ob) && ob->interactive) {
    save_command_giver(ob);
    {
      VMOwnerScope owner_scope(vm_context(), vm_owner_id(ob), vm_owner_epoch(ob));
      VMCurrentInteractiveScope interactive_scope(vm_context(), ob);
      vm_owner_record_task_trace(vm_owner_id(ob), "gateway", "gateway_disconnected",
                                 vm_owner_epoch(ob), "dispatched");
      set_eval(max_eval_cost);
      copy_and_push_string(reason_code_str);
      copy_and_push_string(reason_text_str);
      safe_apply("gateway_disconnected", ob, 2, ORIGIN_DRIVER);
    }
    restore_command_giver();

    sess = gateway_find_session(session_key.c_str());
    if (!sess) {
      return 1;
    }
    gateway_move_session_output_fifo_budget(sess, -1);
    sess->master_fd = -1;
    ob = resolve_active_session_owner(session_key.c_str(), ob);
    if (!ob || !ob->interactive) {
      auto* session_ob = gateway_resolve_session_object(sess);
      if (session_ob) {
        gateway_unbind_session_object(session_ob);
      } else {
        sess = gateway_find_session(session_key.c_str());
        if (!sess) {
          return 1;
        }
        gateway_release_command_input_pending(sess);
        gateway_release_command_task_pending(sess);
        gateway_discard_session_output_fifo(sess);
        gateway_untrack_session_output_fifo_budget(sess);
        g_gateway_sessions.erase(session_key);
      }
      return 1;
    }
    remove_interactive(ob, 0);
    return 1;
  }
  if (gateway_object_valid(ob)) {
    gateway_unbind_session_object(ob);
  } else {
    sess = gateway_find_session(session_key.c_str());
    if (!sess) {
      return 1;
    }
    gateway_release_command_input_pending(sess);
    gateway_release_command_task_pending(sess);
    gateway_discard_session_output_fifo(sess);
    gateway_untrack_session_output_fifo_budget(sess);
    g_gateway_sessions.erase(session_key);
  }
  return 1;
}

int gateway_inject_input_internal(object_t* user, const char* input) {
  interactive_t* ip;
  size_t input_len;

  if (!gateway_is_session(user) || !input) {
    return 0;
  }
  ip = user->interactive;
  input_len = strlen(input);
  while (input_len > 0 && (input[input_len - 1] == '\n' || input[input_len - 1] == '\r')) {
    input_len--;
  }
  if (input_len == 0 || ip->text_end + static_cast<int>(input_len) + 2 >= MAX_TEXT) {
    return 0;
  }

  memcpy(ip->text + ip->text_end, input, input_len);
  ip->text_end += static_cast<int>(input_len);
  ip->text[ip->text_end++] = '\n';
  ip->text[ip->text_end] = '\0';

  if (cmd_in_buf(ip)) {
    ip->iflags |= CMD_IN_BUF;
    if (ip->ev_command) {
      timeval zero = {0, 0};
      evtimer_del(ip->ev_command);
      evtimer_add(ip->ev_command, &zero);
    }
  }

  if (auto* sess = gateway_find_session_by_object(user)) {
    if (ip->iflags & CMD_IN_BUF) {
      gateway_mark_command_input_pending(sess);
    }
    sess->last_active = get_current_time();
    if (g_gateway_debug) {
      debug_message("[gateway] inject_input sid=%s text=%s\n", sess->session_id.c_str(), input);
    }
  }

  return 1;
}

void gateway_check_session_timeouts() {
  std::vector<std::string> to_remove;

  for (const auto& entry : g_gateway_sessions) {
    auto* sess = entry.second.get();
    if (!sess) {
      to_remove.push_back(entry.first);
      continue;
    }
    auto* session_ob = gateway_resolve_session_object(sess);
    if (!session_ob || !session_ob->interactive) {
      to_remove.push_back(entry.first);
      continue;
    }
    if (sess->master_fd >= 0 && gateway_has_master(sess->master_fd)) {
      continue;
    }
    if (sess->master_fd >= 0) {
      gateway_move_session_output_fifo_budget(sess, -1);
      sess->master_fd = -1;
      sess->detached_at = get_current_time();
      session_ob->interactive->gateway_master_fd = -1;
      g_gateway_runtime_counters.sessions_detached.fetch_add(1, std::memory_order_relaxed);
      continue;
    }
    if (sess->detached_at <= 0) {
      sess->detached_at = get_current_time();
      continue;
    }
    if (g_gateway_reconnect_grace > 0 &&
        (get_current_time() - sess->detached_at) <= g_gateway_reconnect_grace) {
      continue;
    }
    g_gateway_runtime_counters.session_reconnect_expired.fetch_add(1, std::memory_order_relaxed);
    to_remove.push_back(entry.first);
  }

  for (const auto& session_id : to_remove) {
    gateway_destroy_session_internal(session_id.c_str(), "session_timeout", "session cleanup");
  }
}

void cleanup_gateway_sessions() {
  auto* quiesced = gateway_owner_output_quiesce("gateway cleanup");
  free_mapping(quiesced);
  std::vector<std::string> session_ids;

  session_ids.reserve(g_gateway_sessions.size());
  for (const auto& entry : g_gateway_sessions) {
    session_ids.push_back(entry.first);
  }

  for (const auto& session_id : session_ids) {
    gateway_destroy_session_internal(session_id.c_str(), "gateway_cleanup", "gateway cleanup");
  }
  while (!g_gateway_room_output_waves.empty()) {
    gateway_abort_room_output_wave(g_gateway_room_output_waves.begin()->first, "gateway cleanup",
                                   nullptr);
  }
  g_gateway_room_output_retry_schedule.clear();

  for (const auto& entry : g_gateway_sessions) {
    gateway_discard_session_output_fifo(entry.second.get());
    gateway_untrack_session_output_fifo_budget(entry.second.get());
  }
  g_gateway_sessions.clear();
  g_gateway_obj_to_session.clear();
  g_gateway_master_output_fifo_wire_bytes.clear();
  g_gateway_detached_output_fifo_wire_bytes = 0;
  g_gateway_command_input_pending_sessions.store(0, std::memory_order_release);
  g_gateway_command_task_pending_sessions.store(0, std::memory_order_release);
  for (const auto& entry : g_gateway_future_watches) {
    gateway_consume_cancelled_future(entry.first, "gateway cleanup");
    g_gateway_runtime_counters.generic_future_watches_cancelled.fetch_add(
        1, std::memory_order_relaxed);
  }
  g_gateway_future_watches.clear();
  g_gateway_generic_future_watch_queue.clear();
  gateway_cleanup_future_watch_timer();
}

void f_gateway_session_send() {
  int num_args = st_num_arg;
  object_t* ob = num_args >= 1 ? (sp - num_args + 1)->u.ob : nullptr;
  svalue_t* data_sv = num_args >= 2 ? (sp - num_args + 2) : nullptr;
  GatewaySession* sess = gateway_find_session_by_object(ob);
  nlohmann::json payload;
  std::string payload_json;
  int result = 0;

  if (!sess || !data_sv || !gateway_svalue_to_json_string(data_sv, &payload_json)) {
    pop_n_elems(num_args);
    push_number(0);
    return;
  }

  try {
    payload = nlohmann::json::parse(payload_json);
  } catch (...) {
    pop_n_elems(num_args);
    push_number(0);
    return;
  }

  auto wire_output = gateway_prepare_session_send_wire(sess, std::move(payload));

  if (wire_output) {
    result = gateway_enqueue_session_wire_output(sess, std::move(*wire_output));
  }

  pop_n_elems(num_args);
  push_number(result);
}

void f_gateway_probe_suppress_once() {
  auto* ob = sp->u.ob;
  if (sp->type != T_OBJECT || !ob || (ob->flags & O_DESTRUCTED)) {
    if (sp->type == T_OBJECT) {
      free_object(&sp->u.ob, "f_gateway_probe_suppress_once");
    } else {
      pop_stack();
    }
    put_number(0);
    return;
  }
  free_object(&sp->u.ob, "f_gateway_probe_suppress_once");
  put_number(gateway_probe_suppress_once_for_object(ob));
}

void f_gateway_session_reserve() {
  auto* ob = sp->u.ob;
  auto reservation_id = gateway_reserve_session_output_for_object(ob);
  pop_stack();
  push_number(static_cast<LPC_INT>(reservation_id));
}

void f_gateway_session_pending_reservation_has_ready_successor() {
  auto reservation_id = static_cast<uint64_t>(sp->u.number);
  auto* ob = (sp - 1)->u.ob;
  auto result =
      gateway_session_pending_reservation_has_ready_successor_for_object(ob, reservation_id);
  pop_2_elems();
  push_number(result);
}

void f_gateway_sessions_reserve_or_reuse() {
  auto* existing_ids = sp->u.arr;
  auto* targets = (sp - 1)->u.arr;
  std::vector<GatewaySession*> sessions;
  std::vector<uint64_t> requested_ids;
  GatewaySessionBatchReservationResult result;
  mapping_t* response;
  array_t* reservation_ids;
  array_t* reused;
  bool ok = false;

  if (targets && existing_ids && targets->size > 0 && targets->size == existing_ids->size &&
      vm_context_is_main_thread()) {
    sessions.reserve(static_cast<size_t>(targets->size));
    requested_ids.reserve(static_cast<size_t>(targets->size));
    ok = true;
    for (int index = 0; index < targets->size; ++index) {
      const auto* target = &targets->item[index];
      const auto* existing = &existing_ids->item[index];
      if (target->type != T_OBJECT || !gateway_object_valid(target->u.ob) ||
          existing->type != T_NUMBER || existing->u.number < 0) {
        ok = false;
        break;
      }
      auto* sess = gateway_find_session_by_object(target->u.ob);
      if (!sess) {
        ok = false;
        break;
      }
      sessions.push_back(sess);
      requested_ids.push_back(static_cast<uint64_t>(existing->u.number));
    }
    if (ok) {
      ok = gateway_reserve_session_outputs(sessions, requested_ids, &result);
    }
  }

  reservation_ids = allocate_array(ok ? static_cast<int>(result.reservation_ids.size()) : 0);
  reused = allocate_array(ok ? static_cast<int>(result.reused.size()) : 0);
  if (ok) {
    for (size_t index = 0; index < result.reservation_ids.size(); ++index) {
      reservation_ids->item[index].type = T_NUMBER;
      reservation_ids->item[index].u.number = static_cast<LPC_INT>(result.reservation_ids[index]);
      reused->item[index].type = T_NUMBER;
      reused->item[index].u.number = result.reused[index] ? 1 : 0;
    }
  }

  response = allocate_mapping(3);
  add_mapping_pair(response, "ok", ok ? 1 : 0);
  add_mapping_array(response, "reservation_ids", reservation_ids);
  add_mapping_array(response, "reused", reused);
  free_array(reservation_ids);
  free_array(reused);
  pop_2_elems();
  push_refed_mapping(response);
}

void f_gateway_sessions_append_preencoded_message_event_wave() {
  const auto batch_limit = sp->u.number;
  const auto sent_at = (sp - 1)->u.number;
  auto* message_epochs = (sp - 2)->u.arr;
  auto* message_server_seqs = (sp - 3)->u.arr;
  auto* message_seqs = (sp - 4)->u.arr;
  const auto* scope_type = (sp - 5)->u.string;
  const auto scope_type_len = SVALUE_STRLEN(sp - 5);
  const auto* stable_json = (sp - 6)->u.string;
  const auto stable_json_len = SVALUE_STRLEN(sp - 6);
  auto* slot_server_seqs = (sp - 7)->u.arr;
  auto* reservation_ids = (sp - 8)->u.arr;
  auto* targets = (sp - 9)->u.arr;
  std::vector<GatewaySession*> sessions;
  std::vector<uint64_t> ids;
  std::vector<LPC_INT> slot_seqs;
  std::vector<LPC_INT> child_seqs;
  std::vector<LPC_INT> epochs;
  std::vector<LPC_INT> seqs;
  int result = 0;

  const auto append_ints = [](array_t* source, std::vector<LPC_INT>* target, bool positive) {
    if (!source || !target || source->size <= 0) {
      return false;
    }
    target->reserve(static_cast<size_t>(source->size));
    for (int index = 0; index < source->size; ++index) {
      const auto* value = &source->item[index];
      if (value->type != T_NUMBER || (positive ? value->u.number <= 0 : value->u.number < 0)) {
        return false;
      }
      target->push_back(value->u.number);
    }
    return true;
  };

  if (targets && reservation_ids && targets->size > 0 && targets->size == reservation_ids->size &&
      stable_json && stable_json_len > 0 && scope_type && scope_type_len > 0 && sent_at > 0 &&
      batch_limit > 0 && vm_context_is_main_thread() &&
      append_ints(slot_server_seqs, &slot_seqs, true) &&
      append_ints(message_server_seqs, &child_seqs, true) &&
      append_ints(message_epochs, &epochs, false) && append_ints(message_seqs, &seqs, true) &&
      slot_seqs.size() == static_cast<size_t>(targets->size) &&
      child_seqs.size() == static_cast<size_t>(targets->size) &&
      epochs.size() == static_cast<size_t>(targets->size) &&
      seqs.size() == static_cast<size_t>(targets->size)) {
    sessions.reserve(static_cast<size_t>(targets->size));
    ids.reserve(static_cast<size_t>(targets->size));
    result = 1;
    for (int index = 0; index < targets->size; ++index) {
      const auto* target = &targets->item[index];
      const auto* reservation = &reservation_ids->item[index];
      if (target->type != T_OBJECT || !gateway_object_valid(target->u.ob) ||
          reservation->type != T_NUMBER || reservation->u.number <= 0) {
        result = 0;
        break;
      }
      auto* sess = gateway_find_session_by_object(target->u.ob);
      if (!sess) {
        result = 0;
        break;
      }
      sessions.push_back(sess);
      ids.push_back(static_cast<uint64_t>(reservation->u.number));
    }
    if (result) {
      result =
          gateway_append_preencoded_message_event_wave(
              sessions, ids, slot_seqs, child_seqs, epochs, seqs,
              std::string(stable_json, stable_json_len), std::string(scope_type, scope_type_len),
              sent_at, static_cast<size_t>(batch_limit))
              ? 1
              : 0;
    }
  }

  pop_n_elems(10);
  push_number(result);
}

void f_gateway_sessions_reserve_and_append_preencoded_message_event_wave() {
  const auto batch_limit = sp->u.number;
  const auto sent_at = (sp - 1)->u.number;
  auto* message_epochs = (sp - 2)->u.arr;
  auto* message_seqs = (sp - 3)->u.arr;
  const auto* scope_type = (sp - 4)->u.string;
  const auto scope_type_len = SVALUE_STRLEN(sp - 4);
  const auto* stable_json = (sp - 5)->u.string;
  const auto stable_json_len = SVALUE_STRLEN(sp - 5);
  const auto first_server_seq = (sp - 6)->u.number;
  auto* existing_ids = (sp - 7)->u.arr;
  auto* targets = (sp - 8)->u.arr;
  std::vector<GatewaySession*> sessions;
  std::vector<uint64_t> requested_ids;
  std::vector<LPC_INT> epochs;
  std::vector<LPC_INT> seqs;
  GatewaySessionBatchReservationResult result;
  mapping_t* response;
  array_t* reservation_ids;
  array_t* reused;
  bool ok = false;

  const auto append_ints = [](array_t* source, std::vector<LPC_INT>* target, bool positive) {
    if (!source || !target || source->size <= 0) {
      return false;
    }
    target->reserve(static_cast<size_t>(source->size));
    for (int index = 0; index < source->size; ++index) {
      const auto* value = &source->item[index];
      if (value->type != T_NUMBER || (positive ? value->u.number <= 0 : value->u.number < 0)) {
        return false;
      }
      target->push_back(value->u.number);
    }
    return true;
  };

  if (targets && existing_ids && targets->size > 0 && targets->size == existing_ids->size &&
      stable_json && stable_json_len > 0 && scope_type && scope_type_len > 0 && sent_at > 0 &&
      batch_limit > 0 && first_server_seq > 0 && vm_context_is_main_thread() &&
      append_ints(message_epochs, &epochs, false) && append_ints(message_seqs, &seqs, true) &&
      epochs.size() == static_cast<size_t>(targets->size) &&
      seqs.size() == static_cast<size_t>(targets->size)) {
    sessions.reserve(static_cast<size_t>(targets->size));
    requested_ids.reserve(static_cast<size_t>(targets->size));
    ok = true;
    for (int index = 0; index < targets->size; ++index) {
      const auto* target = &targets->item[index];
      const auto* existing = &existing_ids->item[index];
      if (target->type != T_OBJECT || !gateway_object_valid(target->u.ob) ||
          existing->type != T_NUMBER || existing->u.number < 0) {
        ok = false;
        break;
      }
      auto* sess = gateway_find_session_by_object(target->u.ob);
      if (!sess) {
        ok = false;
        break;
      }
      sessions.push_back(sess);
      requested_ids.push_back(static_cast<uint64_t>(existing->u.number));
    }
    if (ok) {
      ok = gateway_reserve_and_append_preencoded_message_event_wave(
          sessions, requested_ids, first_server_seq, epochs, seqs,
          std::string(stable_json, stable_json_len), std::string(scope_type, scope_type_len),
          sent_at, static_cast<size_t>(batch_limit), &result);
    }
  }

  reservation_ids = allocate_array(ok ? static_cast<int>(result.reservation_ids.size()) : 0);
  reused = allocate_array(ok ? static_cast<int>(result.reused.size()) : 0);
  if (ok) {
    for (size_t index = 0; index < result.reservation_ids.size(); ++index) {
      reservation_ids->item[index].type = T_NUMBER;
      reservation_ids->item[index].u.number = static_cast<LPC_INT>(result.reservation_ids[index]);
      reused->item[index].type = T_NUMBER;
      reused->item[index].u.number = result.reused[index] ? 1 : 0;
    }
  }
  response = allocate_mapping(4);
  add_mapping_pair(response, "ok", ok ? 1 : 0);
  add_mapping_array(response, "reservation_ids", reservation_ids);
  add_mapping_array(response, "reused", reused);
  add_mapping_pair(response, "wave_id", ok ? static_cast<LPC_INT>(result.wave_id) : 0);
  free_array(reservation_ids);
  free_array(reused);
  pop_n_elems(9);
  push_refed_mapping(response);
}

void f_gateway_sessions_rollback_preencoded_message_event_wave() {
  const auto wave_id = static_cast<uint64_t>(sp->u.number);
  auto* reused = (sp - 1)->u.arr;
  auto* reservation_ids = (sp - 2)->u.arr;
  auto* targets = (sp - 3)->u.arr;
  std::vector<GatewaySession*> sessions;
  std::vector<uint64_t> ids;
  std::vector<bool> reuse_flags;
  int result = 0;

  if (targets && reservation_ids && reused && targets->size > 0 &&
      targets->size == reservation_ids->size && targets->size == reused->size && wave_id > 0 &&
      vm_context_is_main_thread()) {
    sessions.reserve(static_cast<size_t>(targets->size));
    ids.reserve(static_cast<size_t>(targets->size));
    reuse_flags.reserve(static_cast<size_t>(targets->size));
    result = 1;
    for (int index = 0; index < targets->size; ++index) {
      const auto* target = &targets->item[index];
      const auto* reservation = &reservation_ids->item[index];
      const auto* reuse = &reused->item[index];
      if (target->type != T_OBJECT || !gateway_object_valid(target->u.ob) ||
          reservation->type != T_NUMBER || reservation->u.number <= 0 || reuse->type != T_NUMBER ||
          (reuse->u.number != 0 && reuse->u.number != 1)) {
        result = 0;
        break;
      }
      auto* sess = gateway_find_session_by_object(target->u.ob);
      if (!sess) {
        result = 0;
        break;
      }
      sessions.push_back(sess);
      ids.push_back(static_cast<uint64_t>(reservation->u.number));
      reuse_flags.push_back(reuse->u.number == 1);
    }
    if (result) {
      result = gateway_rollback_preencoded_message_event_wave_with_writer(
                   sessions, ids, reuse_flags, wave_id, gateway_send_raw_to_fd)
                   ? 1
                   : 0;
    }
  }
  pop_n_elems(4);
  push_number(result);
}

void f_gateway_sessions_reserve_and_append_compact_preencoded_message_event_wave() {
  const auto text_length = sp->u.number;
  const auto batch_limit = (sp - 1)->u.number;
  const auto sent_at = (sp - 2)->u.number;
  auto* message_epochs = (sp - 3)->u.arr;
  auto* message_seqs = (sp - 4)->u.arr;
  const auto* scope_type = (sp - 5)->u.string;
  const auto scope_type_len = SVALUE_STRLEN(sp - 5);
  const auto* stable_json = (sp - 6)->u.string;
  const auto stable_json_len = SVALUE_STRLEN(sp - 6);
  const auto first_server_seq = (sp - 7)->u.number;
  auto* targets = (sp - 8)->u.arr;
  std::vector<GatewaySession*> sessions;
  std::vector<LPC_INT> epochs;
  std::vector<LPC_INT> seqs;
  GatewaySessionCompactMessageEventWaveResult result;
  mapping_t* response;
  array_t* created_indices;
  array_t* created_ids;
  array_t* created_slot_seqs;
  array_t* full_indices;
  bool ok = false;

  const auto append_ints = [](array_t* source, std::vector<LPC_INT>* target, bool positive) {
    if (!source || !target || source->size <= 0) {
      return false;
    }
    target->reserve(static_cast<size_t>(source->size));
    for (int index = 0; index < source->size; ++index) {
      const auto* value = &source->item[index];
      if (value->type != T_NUMBER || (positive ? value->u.number <= 0 : value->u.number < 0)) {
        return false;
      }
      target->push_back(value->u.number);
    }
    return true;
  };

  if (targets && targets->size > 0 && stable_json && stable_json_len > 0 && scope_type &&
      scope_type_len > 0 && first_server_seq > 0 && sent_at > 0 && batch_limit > 0 &&
      text_length > 0 && vm_context_is_main_thread() &&
      append_ints(message_epochs, &epochs, false) && append_ints(message_seqs, &seqs, true) &&
      epochs.size() == static_cast<size_t>(targets->size) &&
      seqs.size() == static_cast<size_t>(targets->size)) {
    sessions.reserve(static_cast<size_t>(targets->size));
    ok = true;
    for (int index = 0; index < targets->size; ++index) {
      const auto* target = &targets->item[index];
      if (target->type != T_OBJECT || !gateway_object_valid(target->u.ob)) {
        ok = false;
        break;
      }
      auto* sess = gateway_find_session_by_object(target->u.ob);
      if (!sess) {
        ok = false;
        break;
      }
      sessions.push_back(sess);
    }
    if (ok) {
      ok = gateway_reserve_and_append_compact_preencoded_message_event_wave(
          sessions, first_server_seq, epochs, seqs, std::string(stable_json, stable_json_len),
          std::string(scope_type, scope_type_len), sent_at, static_cast<size_t>(batch_limit),
          static_cast<size_t>(text_length), &result);
    }
  }

  const auto created_count = ok ? static_cast<int>(result.created_indices.size()) : 0;
  const auto full_count = ok ? static_cast<int>(result.full_indices.size()) : 0;
  created_indices = allocate_array(created_count);
  created_ids = allocate_array(created_count);
  created_slot_seqs = allocate_array(created_count);
  full_indices = allocate_array(full_count);
  for (int index = 0; index < created_count; ++index) {
    created_indices->item[index].type = T_NUMBER;
    created_indices->item[index].u.number = static_cast<LPC_INT>(result.created_indices[index]);
    created_ids->item[index].type = T_NUMBER;
    created_ids->item[index].u.number = static_cast<LPC_INT>(result.created_reservation_ids[index]);
    created_slot_seqs->item[index].type = T_NUMBER;
    created_slot_seqs->item[index].u.number = result.created_slot_server_seqs[index];
  }
  for (int index = 0; index < full_count; ++index) {
    full_indices->item[index].type = T_NUMBER;
    full_indices->item[index].u.number = static_cast<LPC_INT>(result.full_indices[index]);
  }
  response = allocate_mapping(8);
  add_mapping_pair(response, "ok", ok ? 1 : 0);
  add_mapping_array(response, "created_indices", created_indices);
  add_mapping_array(response, "created_reservation_ids", created_ids);
  add_mapping_array(response, "created_slot_server_seqs", created_slot_seqs);
  add_mapping_array(response, "full_indices", full_indices);
  add_mapping_pair(response, "created_count", created_count);
  add_mapping_pair(response, "reused_count", ok ? static_cast<LPC_INT>(result.reused_count) : 0);
  add_mapping_pair(response, "wave_id", ok ? static_cast<LPC_INT>(result.wave_id) : 0);
  free_array(created_indices);
  free_array(created_ids);
  free_array(created_slot_seqs);
  free_array(full_indices);
  pop_n_elems(9);
  push_refed_mapping(response);
}

void f_gateway_sessions_commit_compact_preencoded_message_event_wave() {
  const auto wave_id = static_cast<uint64_t>(sp->u.number);
  auto* targets = (sp - 1)->u.arr;
  std::vector<GatewaySession*> sessions;
  int result = 0;
  if (targets && targets->size > 0 && wave_id > 0 && vm_context_is_main_thread()) {
    sessions.reserve(static_cast<size_t>(targets->size));
    result = 1;
    for (int index = 0; index < targets->size; ++index) {
      const auto* target = &targets->item[index];
      if (target->type != T_OBJECT || !gateway_object_valid(target->u.ob)) {
        result = 0;
        break;
      }
      auto* sess = gateway_find_session_by_object(target->u.ob);
      if (!sess) {
        result = 0;
        break;
      }
      sessions.push_back(sess);
    }
    if (result) {
      result = gateway_commit_compact_preencoded_message_event_wave(sessions, wave_id) ? 1 : 0;
    }
  }
  pop_n_elems(2);
  push_number(result);
}

void f_gateway_sessions_rollback_compact_preencoded_message_event_wave() {
  const auto wave_id = static_cast<uint64_t>(sp->u.number);
  auto* targets = (sp - 1)->u.arr;
  std::vector<GatewaySession*> sessions;
  int result = 0;
  if (targets && targets->size > 0 && wave_id > 0 && vm_context_is_main_thread()) {
    sessions.reserve(static_cast<size_t>(targets->size));
    result = 1;
    for (int index = 0; index < targets->size; ++index) {
      const auto* target = &targets->item[index];
      if (target->type != T_OBJECT || !gateway_object_valid(target->u.ob)) {
        result = 0;
        break;
      }
      auto* sess = gateway_find_session_by_object(target->u.ob);
      if (!sess) {
        result = 0;
        break;
      }
      sessions.push_back(sess);
    }
    if (result) {
      result = gateway_rollback_compact_preencoded_message_event_wave_with_writer(
                   sessions, wave_id, gateway_send_raw_to_fd)
                   ? 1
                   : 0;
    }
  }
  pop_n_elems(2);
  push_number(result);
}

void f_gateway_session_pending_message_event_batch_status() {
  const auto reservation_id = static_cast<uint64_t>(sp->u.number);
  auto* ob = (sp - 1)->u.ob;
  GatewayPendingMessageEventBatchStatus status;
  mapping_t* response;
  auto* sess = gateway_find_session_by_object(ob);
  const auto ok = vm_context_is_main_thread() && sess && reservation_id > 0 &&
                  gateway_pending_message_event_batch_status(sess, reservation_id, &status);
  response = allocate_mapping(6);
  add_mapping_pair(response, "ok", ok ? 1 : 0);
  add_mapping_pair(response, "event_count", ok ? static_cast<LPC_INT>(status.event_count) : 0);
  add_mapping_pair(response, "text_length_total",
                   ok ? static_cast<LPC_INT>(status.text_length_total) : 0);
  add_mapping_pair(response, "created_at_ns", ok ? static_cast<LPC_INT>(status.created_at_ns) : 0);
  add_mapping_pair(response, "last_append_at_ns",
                   ok ? static_cast<LPC_INT>(status.last_append_at_ns) : 0);
  add_mapping_pair(response, "registered", ok && status.registered ? 1 : 0);
  pop_n_elems(2);
  push_refed_mapping(response);
}

void f_gateway_session_fill() {
  auto* data = sp;
  auto reservation_id = static_cast<uint64_t>((sp - 1)->u.number);
  auto* ob = (sp - 2)->u.ob;
  auto result = gateway_fill_session_output_for_object(ob, reservation_id, data->u.string,
                                                       SVALUE_STRLEN(data));
  pop_n_elems(3);
  push_number(result);
}

void f_gateway_session_fill_preencoded_chat_batch() {
  const auto* outer_dynamic_json = sp->u.string;
  const auto outer_dynamic_json_len = SVALUE_STRLEN(sp);
  const auto sent_at = (sp - 1)->u.number;
  const auto first_server_seq = (sp - 2)->u.number;
  const auto message_epoch = (sp - 3)->u.number;
  auto* stable_children = (sp - 4)->u.arr;
  const auto reservation_id = static_cast<uint64_t>((sp - 5)->u.number);
  auto* ob = (sp - 6)->u.ob;
  std::vector<std::string_view> stable_children_json;
  std::string frame;
  int result = 0;

  if (stable_children && stable_children->size > 0 && outer_dynamic_json &&
      vm_context_is_main_thread()) {
    stable_children_json.reserve(static_cast<size_t>(stable_children->size));
    for (int index = 0; index < stable_children->size; ++index) {
      const auto* child = &stable_children->item[index];
      if (child->type != T_STRING || !child->u.string) {
        stable_children_json.clear();
        break;
      }
      stable_children_json.emplace_back(child->u.string, SVALUE_STRLEN(child));
    }
    if (!stable_children_json.empty() &&
        gateway_build_preencoded_chat_batch_frame(
            stable_children_json, message_epoch, first_server_seq, sent_at,
            std::string_view(outer_dynamic_json, outer_dynamic_json_len), &frame)) {
      result =
          gateway_fill_session_output_for_object(ob, reservation_id, frame.data(), frame.size());
    }
  }

  pop_n_elems(7);
  push_number(result);
}

void f_gateway_session_fill_preencoded_message_event_batch() {
  const auto slot_sent_at = sp->u.number;
  const auto slot_epoch = (sp - 1)->u.number;
  const auto slot_server_seq = (sp - 2)->u.number;
  auto* sent_ats = (sp - 3)->u.arr;
  auto* message_epochs = (sp - 4)->u.arr;
  auto* server_seqs = (sp - 5)->u.arr;
  auto* message_seqs = (sp - 6)->u.arr;
  const auto* scope_id = (sp - 7)->u.string;
  const auto scope_id_len = SVALUE_STRLEN(sp - 7);
  auto* scope_types = (sp - 8)->u.arr;
  auto* stable_children = (sp - 9)->u.arr;
  const auto reservation_id = static_cast<uint64_t>((sp - 10)->u.number);
  auto* ob = (sp - 11)->u.ob;
  std::vector<std::string_view> stable_children_json;
  std::vector<std::string_view> scope_type_values;
  std::vector<LPC_INT> message_seq_values;
  std::vector<LPC_INT> server_seq_values;
  std::vector<LPC_INT> message_epoch_values;
  std::vector<LPC_INT> sent_at_values;
  std::string frame;
  int result = 0;

  const auto append_strings = [](array_t* source, std::vector<std::string_view>* target) {
    if (!source || !target || source->size <= 0) {
      return false;
    }
    target->reserve(static_cast<size_t>(source->size));
    for (int index = 0; index < source->size; ++index) {
      const auto* value = &source->item[index];
      if (value->type != T_STRING || !value->u.string) {
        target->clear();
        return false;
      }
      target->emplace_back(value->u.string, SVALUE_STRLEN(value));
    }
    return true;
  };
  const auto append_ints = [](array_t* source, std::vector<LPC_INT>* target) {
    if (!source || !target || source->size <= 0) {
      return false;
    }
    target->reserve(static_cast<size_t>(source->size));
    for (int index = 0; index < source->size; ++index) {
      const auto* value = &source->item[index];
      if (value->type != T_NUMBER) {
        target->clear();
        return false;
      }
      target->push_back(value->u.number);
    }
    return true;
  };

  if (scope_id && scope_id_len > 0 && vm_context_is_main_thread() &&
      append_strings(stable_children, &stable_children_json) &&
      append_strings(scope_types, &scope_type_values) &&
      append_ints(message_seqs, &message_seq_values) &&
      append_ints(server_seqs, &server_seq_values) &&
      append_ints(message_epochs, &message_epoch_values) &&
      append_ints(sent_ats, &sent_at_values) &&
      gateway_build_preencoded_message_event_batch_frame(
          stable_children_json, scope_type_values, std::string_view(scope_id, scope_id_len),
          message_seq_values, server_seq_values, message_epoch_values, sent_at_values,
          slot_server_seq, slot_epoch, slot_sent_at, &frame)) {
    result = gateway_fill_session_output_for_object(ob, reservation_id, frame.data(), frame.size());
  }

  pop_n_elems(12);
  push_number(result);
}

void f_gateway_session_fill_pending_message_event_batch() {
  const auto slot_epoch = sp->u.number;
  const auto* scope_id = (sp - 1)->u.string;
  const auto scope_id_len = SVALUE_STRLEN(sp - 1);
  const auto reservation_id = static_cast<uint64_t>((sp - 2)->u.number);
  auto* ob = (sp - 3)->u.ob;
  const auto result = gateway_fill_pending_message_event_batch_for_object(
      ob, reservation_id, scope_id, scope_id_len, slot_epoch);
  pop_n_elems(4);
  push_number(result);
}

void f_gateway_sessions_fill_pending_message_event_batches() {
  auto* slot_epochs = sp->u.arr;
  auto* scope_ids = (sp - 1)->u.arr;
  auto* reservation_ids = (sp - 2)->u.arr;
  auto* targets = (sp - 3)->u.arr;
  std::vector<GatewaySession*> sessions;
  std::vector<uint64_t> ids;
  std::vector<std::string> scopes;
  std::vector<LPC_INT> epochs;
  GatewayPendingMessageEventBatchFillResult result;
  mapping_t* response;
  array_t* filled;
  array_t* event_counts;
  array_t* text_length_totals;
  array_t* slot_server_seqs;
  bool ok = false;

  if (targets && reservation_ids && scope_ids && slot_epochs && targets->size > 0 &&
      reservation_ids->size == targets->size && scope_ids->size == targets->size &&
      slot_epochs->size == targets->size && vm_context_is_main_thread()) {
    const auto count = static_cast<size_t>(targets->size);
    sessions.reserve(count);
    ids.reserve(count);
    scopes.reserve(count);
    epochs.reserve(count);
    ok = true;
    for (int index = 0; index < targets->size; ++index) {
      const auto* target = &targets->item[index];
      const auto* reservation = &reservation_ids->item[index];
      const auto* scope = &scope_ids->item[index];
      const auto* epoch = &slot_epochs->item[index];
      if (target->type != T_OBJECT || !gateway_object_valid(target->u.ob) ||
          reservation->type != T_NUMBER || reservation->u.number <= 0 || scope->type != T_STRING ||
          !scope->u.string || SVALUE_STRLEN(scope) == 0 || epoch->type != T_NUMBER ||
          epoch->u.number < 0) {
        ok = false;
        break;
      }
      auto* sess = gateway_find_session_by_object(target->u.ob);
      if (!sess) {
        ok = false;
        break;
      }
      sessions.push_back(sess);
      ids.push_back(static_cast<uint64_t>(reservation->u.number));
      scopes.emplace_back(scope->u.string, SVALUE_STRLEN(scope));
      epochs.push_back(epoch->u.number);
    }
    if (ok) {
      ok = gateway_fill_pending_message_event_batches_with_writer(sessions, ids, scopes, epochs,
                                                                  gateway_send_raw_to_fd, &result);
    }
  }

  const auto result_count = ok ? static_cast<int>(result.filled.size()) : 0;
  filled = allocate_array(result_count);
  event_counts = allocate_array(result_count);
  text_length_totals = allocate_array(result_count);
  slot_server_seqs = allocate_array(result_count);
  for (int index = 0; index < result_count; ++index) {
    filled->item[index].type = T_NUMBER;
    filled->item[index].u.number = result.filled[index] ? 1 : 0;
    event_counts->item[index].type = T_NUMBER;
    event_counts->item[index].u.number = result.event_counts[index];
    text_length_totals->item[index].type = T_NUMBER;
    text_length_totals->item[index].u.number = result.text_length_totals[index];
    slot_server_seqs->item[index].type = T_NUMBER;
    slot_server_seqs->item[index].u.number = result.slot_server_seqs[index];
  }
  response = allocate_mapping(5);
  add_mapping_pair(response, "ok", ok ? 1 : 0);
  add_mapping_array(response, "filled", filled);
  add_mapping_array(response, "event_counts", event_counts);
  add_mapping_array(response, "text_length_totals", text_length_totals);
  add_mapping_array(response, "slot_server_seqs", slot_server_seqs);
  free_array(filled);
  free_array(event_counts);
  free_array(text_length_totals);
  free_array(slot_server_seqs);
  pop_n_elems(4);
  push_refed_mapping(response);
}

void f_gateway_sessions_submit_pending_message_event_batches() {
  const auto timeout_ms = static_cast<int>(sp->u.number);
  auto* slot_epochs = (sp - 1)->u.arr;
  auto* scope_ids = (sp - 2)->u.arr;
  auto* reservation_ids = (sp - 3)->u.arr;
  auto* targets = (sp - 4)->u.arr;
  std::vector<object_t*> target_objects;
  std::vector<uint64_t> ids;
  std::vector<std::string> scopes;
  std::vector<LPC_INT> epochs;
  GatewayPendingMessageEventBatchOwnerSubmitResult result;
  bool ok = false;

  if (targets && reservation_ids && scope_ids && slot_epochs && targets->size > 0 &&
      reservation_ids->size == targets->size && scope_ids->size == targets->size &&
      slot_epochs->size == targets->size && timeout_ms > 0 && vm_context_is_main_thread()) {
    const auto count = static_cast<size_t>(targets->size);
    target_objects.reserve(count);
    ids.reserve(count);
    scopes.reserve(count);
    epochs.reserve(count);
    ok = true;
    for (int index = 0; index < targets->size; ++index) {
      const auto* target = &targets->item[index];
      const auto* reservation = &reservation_ids->item[index];
      const auto* scope = &scope_ids->item[index];
      const auto* epoch = &slot_epochs->item[index];
      if (target->type != T_OBJECT || !gateway_object_valid(target->u.ob) ||
          reservation->type != T_NUMBER || reservation->u.number <= 0 || scope->type != T_STRING ||
          !scope->u.string || SVALUE_STRLEN(scope) == 0 || epoch->type != T_NUMBER ||
          epoch->u.number < 0) {
        ok = false;
        break;
      }
      target_objects.push_back(target->u.ob);
      ids.push_back(static_cast<uint64_t>(reservation->u.number));
      scopes.emplace_back(scope->u.string, SVALUE_STRLEN(scope));
      epochs.push_back(epoch->u.number);
    }
    if (ok) {
      ok = gateway_submit_pending_message_event_batches_for_objects(target_objects, ids, scopes,
                                                                    epochs, timeout_ms, &result);
    }
  }

  const auto result_count = ok ? static_cast<int>(result.submitted.size()) : 0;
  auto* submitted = allocate_array(result_count);
  auto* filled_inline = allocate_array(result_count);
  auto* event_counts = allocate_array(result_count);
  auto* text_length_totals = allocate_array(result_count);
  auto* slot_server_seqs = allocate_array(result_count);
  auto* future_ids = allocate_array(result_count);
  for (int index = 0; index < result_count; ++index) {
    submitted->item[index].type = T_NUMBER;
    submitted->item[index].u.number = result.submitted[index] ? 1 : 0;
    filled_inline->item[index].type = T_NUMBER;
    filled_inline->item[index].u.number = result.filled_inline[index] ? 1 : 0;
    event_counts->item[index].type = T_NUMBER;
    event_counts->item[index].u.number = result.event_counts[index];
    text_length_totals->item[index].type = T_NUMBER;
    text_length_totals->item[index].u.number = result.text_length_totals[index];
    slot_server_seqs->item[index].type = T_NUMBER;
    slot_server_seqs->item[index].u.number = result.slot_server_seqs[index];
    future_ids->item[index].type = T_NUMBER;
    future_ids->item[index].u.number = static_cast<LPC_INT>(result.future_ids[index]);
  }
  auto* response = allocate_mapping(7);
  add_mapping_pair(response, "ok", ok ? 1 : 0);
  add_mapping_array(response, "submitted", submitted);
  add_mapping_array(response, "filled_inline", filled_inline);
  add_mapping_array(response, "event_counts", event_counts);
  add_mapping_array(response, "text_length_totals", text_length_totals);
  add_mapping_array(response, "slot_server_seqs", slot_server_seqs);
  add_mapping_array(response, "future_ids", future_ids);
  free_array(submitted);
  free_array(filled_inline);
  free_array(event_counts);
  free_array(text_length_totals);
  free_array(slot_server_seqs);
  free_array(future_ids);
  pop_n_elems(5);
  push_refed_mapping(response);
}

void f_gateway_session_release() {
  auto reservation_id = static_cast<uint64_t>(sp->u.number);
  auto* ob = (sp - 1)->u.ob;
  auto result = gateway_release_session_output_for_object(ob, reservation_id);
  pop_2_elems();
  push_number(result);
}

void f_gateway_session_watch_future() {
  auto timeout_ms = static_cast<int>(sp->u.number);
  auto future_id = static_cast<uint64_t>((sp - 1)->u.number);
  auto reservation_id = static_cast<uint64_t>((sp - 2)->u.number);
  auto* ob = (sp - 3)->u.ob;
  auto result = gateway_watch_session_future_for_object(ob, reservation_id, future_id, timeout_ms);
  pop_n_elems(4);
  push_number(result);
}

void f_gateway_session_watch_future_output() {
  auto timeout_ms = static_cast<int>(sp->u.number);
  auto future_id = static_cast<uint64_t>((sp - 1)->u.number);
  auto reservation_id = static_cast<uint64_t>((sp - 2)->u.number);
  auto* ob = (sp - 3)->u.ob;
  auto result =
      gateway_watch_session_future_output_for_object(ob, reservation_id, future_id, timeout_ms);
  pop_n_elems(4);
  push_number(result);
}

void f_gateway_future_watch() {
  auto timeout_ms = static_cast<int>(sp->u.number);
  auto future_id = static_cast<uint64_t>((sp - 1)->u.number);
  auto context_id = static_cast<uint64_t>((sp - 2)->u.number);
  auto* ob = (sp - 3)->u.ob;
  auto result = gateway_watch_future_for_object(ob, context_id, future_id, timeout_ms);
  pop_n_elems(4);
  push_number(result);
}

void f_gateway_owner_output_quiesce() {
  auto* result = gateway_owner_output_quiesce("gateway owner output quiesce efun");
  push_refed_mapping(result);
}

void f_gateway_create_session() {
  int num_args = st_num_arg;
  svalue_t* args = sp - num_args + 1;
  const char* session_id = args[0].u.string;
  svalue_t* data = num_args >= 2 ? &args[1] : nullptr;
  const char* ip = (num_args >= 3 && args[2].type == T_STRING) ? args[2].u.string : "";
  int port = (num_args >= 4 && args[3].type == T_NUMBER) ? args[3].u.number : 0;
  int master_fd = (num_args >= 5 && args[4].type == T_NUMBER) ? args[4].u.number : -1;
  object_t* ob;

  ob = gateway_create_session_internal(session_id, data, ip, port, master_fd);
  pop_n_elems(num_args);
  if (ob) {
    push_object(ob);
  } else {
    push_number(0);
  }
}

void f_gateway_destroy_session() {
  if (sp->type != T_STRING || !sp->u.string) {
    pop_stack();
    push_number(0);
    return;
  }
  const std::string session_id(sp->u.string, SVALUE_STRLEN(sp));
  pop_stack();
  push_number(gateway_destroy_session_internal(session_id.c_str(), "efun_destroy", "efun"));
}

void f_gateway_sessions() {
  array_t* arr;
  int index = 0;

  arr = allocate_array(gateway_get_session_count());
  for (const auto& entry : g_gateway_sessions) {
    auto* session_ob = gateway_resolve_session_object(entry.second.get());
    if (session_ob) {
      arr->item[index].type = T_OBJECT;
      arr->item[index].u.ob = session_ob;
      add_ref(session_ob, "gateway_sessions");
      index++;
    }
  }
  arr->size = index;
  push_refed_array(arr);
}

void f_gateway_session_info() {
  auto* ob = sp->u.ob;
  auto* sess = gateway_find_session_by_object(ob);
  mapping_t* map;

  if (!sess) {
    pop_stack();
    push_number(0);
    return;
  }

  map = allocate_mapping(20);
  add_mapping_string(map, "session_id", sess->session_id.c_str());
  add_mapping_string(map, "ip", sess->real_ip.c_str());
  add_mapping_pair(map, "port", sess->real_port);
  add_mapping_pair(map, "master_fd", sess->master_fd);
  add_mapping_pair(map, "connected_at", sess->connected_at);
  add_mapping_pair(map, "last_active", sess->last_active);
  auto* session_ob = gateway_resolve_session_object(sess);
  add_mapping_string(map, "object_name", session_ob ? session_ob->obname : "");
  add_mapping_string(map, "owner_id", session_ob ? vm_owner_id(session_ob) : "");
  add_mapping_pair(map, "owner_epoch",
                   session_ob ? static_cast<LPC_INT>(vm_owner_epoch(session_ob)) : 0);
  add_mapping_pair(map, "session_fifo_contract_ready", 1);
  add_mapping_pair(map, "session_fifo_depth", static_cast<LPC_INT>(sess->output_fifo.size()));
  LPC_INT pending_reservations = 0;
  for (const auto& entry : sess->output_fifo) {
    if (!entry.ready) {
      pending_reservations++;
    }
  }
  add_mapping_pair(map, "session_fifo_pending_reservations", pending_reservations);
  add_mapping_pair(map, "session_fifo_wire_bytes",
                   static_cast<LPC_INT>(sess->output_fifo_wire_bytes));
  add_mapping_pair(map, "session_fifo_wire_limit_bytes",
                   static_cast<LPC_INT>(gateway_session_output_fifo_wire_limit(sess)));
  add_mapping_pair(map, "session_fifo_wire_bytes_rejected",
                   static_cast<LPC_INT>(sess->output_fifo_wire_bytes_rejected));
  add_mapping_pair(map, "session_fifo_max_depth",
                   static_cast<LPC_INT>(sess->output_fifo_max_depth));
  add_mapping_pair(map, "session_fifo_enqueued", static_cast<LPC_INT>(sess->output_fifo_enqueued));
  add_mapping_pair(map, "session_fifo_flushed", static_cast<LPC_INT>(sess->output_fifo_flushed));
  add_mapping_pair(map, "session_fifo_rejected", static_cast<LPC_INT>(sess->output_fifo_rejected));
  add_mapping_string(map, "gateway_io_boundary", "main_thread_io_adapter");
  pop_stack();
  push_refed_mapping(map);
}

void f_gateway_inject_input() {
  const char* input = sp->u.string;
  auto* ob = (sp - 1)->u.ob;
  const auto result = gateway_inject_input_internal(ob, input);

  pop_2_elems();
  push_number(result);
}
