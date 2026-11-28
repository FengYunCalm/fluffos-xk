#ifndef PACKAGES_GATEWAY_GATEWAY_SESSION_INTERNAL_H_
#define PACKAGES_GATEWAY_GATEWAY_SESSION_INTERNAL_H_

/* Bookkeeping shared by the gateway session, future-watch and room-batch
 * translation units: the watch and wave records they exchange, the counters the
 * status surfaces report, and the helpers one unit calls in another. Nothing
 * here schedules, dispatches or completes work on its own. */

#include "base/package_api.h"

#include "gateway.h"

#include <event2/event.h>
#include <nlohmann/json.hpp>

#include <algorithm>
#include <atomic>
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
#include <set>
#include <string>
#include <string_view>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

enum class GatewayFutureOutputKind : uint8_t {
  kMapping = 0,
  kProtocolPayload,
  kValidatedWire,
};
struct GatewaySessionFutureWatch {
  std::string session_id;
  std::string user_ob_name;
  std::string owner_id;
  int64_t user_ob_load_time{0};
  uint64_t owner_epoch{0};
  uint64_t reservation_id{0};
  uint64_t future_id{0};
  uint64_t deadline_ms{0};
  uint64_t registered_at_ns{0};
  LPC_INT event_count{0};
  LPC_INT slot_server_seq{0};
  uint64_t projection_generation{0};
  uint64_t room_output_wave_id{0};
  size_t room_output_wave_index{0};
  GatewayFutureOutputKind output_kind{GatewayFutureOutputKind::kMapping};
};
struct GatewayPendingMessageEventProjectionWork {
  GatewayPendingMessageEventProjectionSnapshot snapshot;
  GatewayPendingMessageEventProjectionColumns columns;
  std::string prevalidated_wire_bytes;
};
using GatewayRoomOutputRetrySchedule = std::multimap<uint64_t, uint64_t>;
struct GatewayRoomOutputWaveItem {
  GatewaySessionFutureWatch watch;
  std::shared_ptr<const GatewayPendingMessageEventProjectionWork> work;
  bool terminal{false};
  bool completed{false};
  bool inline_fallback{false};
  bool reservation_closed{false};
  bool notification_finalized{false};
  std::string wire_bytes;
};
struct GatewayRoomOutputWave {
  uint64_t wave_id{0};
  std::vector<GatewayRoomOutputWaveItem> items;
  uint64_t retry_started_at_ms{0};
  uint64_t retry_due_at_ms{0};
  uint32_t retry_attempts{0};
  std::optional<GatewayRoomOutputRetrySchedule::iterator> retry_schedule;
};
struct GatewayFutureWatch {
  std::string target_ob_name;
  int64_t target_ob_load_time{0};
  uint64_t context_id{0};
  uint64_t future_id{0};
  uint64_t deadline_ms{0};
  uint64_t registered_at_ns{0};
};

constexpr const char* kGatewayCommandExecutorActivationBlocker =
    "interactive_command_requires_main_thread_io_adapter";
constexpr int kGatewayCommandMainDrainBudget = 16;
constexpr size_t kGatewayMaxFutureWatches = 65536;
constexpr int kGatewayFutureWatchPollIntervalMs = 1;
constexpr size_t kGatewayFutureWatchPollBudget = 64;
constexpr size_t kGatewayRoomOutputRetryBudget = 16;
constexpr uint64_t kGatewayRoomOutputRetryWallBudgetNs = 500000;
constexpr uint64_t kGatewayRoomOutputRetryBaseDelayMs = 2;
constexpr uint64_t kGatewayRoomOutputRetryMaxDelayMs = 128;
constexpr uint64_t kGatewayRoomOutputRetryMaxHoldMs = 2000;
constexpr uint32_t kGatewayRoomOutputRetryMaxAttempts = 12;
constexpr size_t kGatewayMessageEventTemplateCacheMaxEntries = 256;
constexpr size_t kGatewayMessageEventTemplateCacheMaxBytes = 4 * 1024 * 1024;
constexpr size_t kGatewayMessageEventTemplateCacheMaxItemBytes = 64 * 1024;
constexpr LPC_INT kGatewayOwnerRoomOutputMaxEvents = 128;

extern std::unordered_map<std::string, std::unique_ptr<GatewaySession>> g_gateway_sessions;
extern std::unordered_map<object_t*, GatewaySession*> g_gateway_obj_to_session;
extern std::unordered_map<int, size_t> g_gateway_master_output_fifo_wire_bytes;
extern size_t g_gateway_detached_output_fifo_wire_bytes;
extern std::atomic<uint64_t> g_gateway_next_output_reservation_id;
extern std::atomic<uint64_t> g_gateway_next_message_event_wave_id;
extern std::atomic<uint64_t> g_gateway_projected_wire_full_validation_count;
extern std::atomic<LPC_INT> g_gateway_command_input_pending_sessions;
extern std::atomic<LPC_INT> g_gateway_command_task_pending_sessions;
extern std::unordered_map<uint64_t, GatewaySessionFutureWatch> g_gateway_session_future_watches;
extern std::unordered_map<uint64_t, uint64_t> g_gateway_future_to_reservation;
extern std::unordered_map<uint64_t, GatewayRoomOutputWave> g_gateway_room_output_waves;
extern GatewayRoomOutputRetrySchedule g_gateway_room_output_retry_schedule;
extern uint64_t g_gateway_next_room_output_wave_id;
extern std::list<uint64_t> g_gateway_future_watch_queue;
extern std::unordered_map<uint64_t, std::list<uint64_t>::iterator>
    g_gateway_future_watch_queue_positions;
extern std::unordered_map<uint64_t, GatewayFutureWatch> g_gateway_future_watches;
extern std::list<uint64_t> g_gateway_generic_future_watch_queue;
extern event* g_gateway_future_watch_timer;
extern event* g_gateway_future_watch_completion_event;
extern std::unordered_multimap<size_t, GatewayMessageEventTemplate>
    g_gateway_message_event_template_cache;
extern size_t g_gateway_message_event_template_cache_bytes;
extern bool g_gateway_fail_next_command_event_for_test;

std::string gateway_encode_output_envelope(const std::string& session_id, const char* data,
                                           size_t length);

class GatewayControlledLpcScope {
 public:
  GatewayControlledLpcScope() : previous_(vm_context().owner.controlled_lpc_active) {
    vm_context().owner.controlled_lpc_active = true;
  }
  ~GatewayControlledLpcScope() {
    vm_context().owner.controlled_lpc_active = previous_;
  }

 private:
  bool previous_;
};

class GatewayWireOutput {
 public:
  GatewayWireOutput(GatewayWireOutput&&) noexcept = default;
  GatewayWireOutput& operator=(GatewayWireOutput&&) noexcept = default;
  GatewayWireOutput(const GatewayWireOutput&) = delete;
  GatewayWireOutput& operator=(const GatewayWireOutput&) = delete;

  bool empty() const {
    return wire_bytes_.empty();
  }
  size_t size() const {
    return wire_bytes_.size();
  }
  bool bound_to(const GatewaySession* sess) const {
    return sess && !session_id_.empty() && session_id_ == sess->session_id;
  }
  std::string release() && {
    return std::move(wire_bytes_);
  }

 private:
  GatewayWireOutput(std::string session_id, std::string wire_bytes)
      : session_id_(std::move(session_id)), wire_bytes_(std::move(wire_bytes)) {}

  std::string session_id_;
  std::string wire_bytes_;

  friend class GatewayWireOutputFactory;
};

class GatewayWireOutputFactory {
 public:
  static std::optional<GatewayWireOutput> protocol_output(const GatewaySession* sess,
                                                          std::string_view data) {
    if (!sess || sess->session_id.empty()) {
      return std::nullopt;
    }
    try {
      auto wire_bytes = gateway_encode_output_envelope(sess->session_id, data.data(), data.size());
      if (!valid_wire_bytes(wire_bytes)) {
        return std::nullopt;
      }
      return GatewayWireOutput(sess->session_id, std::move(wire_bytes));
    } catch (const std::exception&) {
      return std::nullopt;
    }
  }

  static std::optional<GatewayWireOutput> southbound_json(const GatewaySession* sess,
                                                          const nlohmann::json& payload) {
    if (!sess || sess->session_id.empty() || !payload.is_object() || payload.size() != 3 ||
        payload.value("type", "") != "output" || payload.value("cid", "") != sess->session_id ||
        !payload.contains("data") || !payload["data"].is_string()) {
      return std::nullopt;
    }
    try {
      auto wire_bytes = payload.dump();
      if (!valid_wire_bytes(wire_bytes)) {
        return std::nullopt;
      }
      return GatewayWireOutput(sess->session_id, std::move(wire_bytes));
    } catch (const std::exception&) {
      return std::nullopt;
    }
  }

  static std::optional<GatewayWireOutput> validated_projected_wire(const GatewaySession* sess,
                                                                   std::string wire_bytes) {
    if (!sess || sess->session_id.empty() || !valid_wire_bytes(wire_bytes)) {
      return std::nullopt;
    }
    g_gateway_projected_wire_full_validation_count.fetch_add(1, std::memory_order_relaxed);
    try {
      const auto payload = nlohmann::json::parse(wire_bytes);
      if (!valid_output_envelope(sess, payload)) {
        return std::nullopt;
      }
    } catch (const std::exception&) {
      return std::nullopt;
    }
    return GatewayWireOutput(sess->session_id, std::move(wire_bytes));
  }

  static std::optional<GatewayWireOutput> locally_encoded_projected_wire(
      const GatewaySession* sess, std::string_view encoded_session_id, std::string wire_bytes) {
    if (!sess || sess->session_id.empty() || encoded_session_id != sess->session_id ||
        !valid_wire_bytes(wire_bytes)) {
      return std::nullopt;
    }
    return GatewayWireOutput(sess->session_id, std::move(wire_bytes));
  }

  static std::optional<GatewayWireOutput> session_send(const GatewaySession* sess,
                                                       nlohmann::json payload) {
    if (!sess || sess->session_id.empty()) {
      return std::nullopt;
    }
    if (payload.is_object()) {
      payload["cid"] = sess->session_id;
    } else {
      payload = nlohmann::json{
          {"type", "output"}, {"cid", sess->session_id}, {"data", std::move(payload)}};
    }
    try {
      auto wire_bytes = payload.dump();
      if (!valid_wire_bytes(wire_bytes) || !payload.is_object() ||
          payload.value("cid", "") != sess->session_id) {
        return std::nullopt;
      }
      return GatewayWireOutput(sess->session_id, std::move(wire_bytes));
    } catch (const std::exception&) {
      return std::nullopt;
    }
  }

 private:
  static bool valid_wire_bytes(const std::string& wire_bytes) {
    return !wire_bytes.empty() && wire_bytes.size() <= g_gateway_max_packet_size;
  }

  static bool valid_output_envelope(const GatewaySession* sess, const nlohmann::json& payload) {
    return sess && payload.is_object() && payload.size() == 3 &&
           payload.value("type", "") == "output" && payload.value("cid", "") == sess->session_id &&
           payload.contains("data") && payload["data"].is_string();
  }
};

struct GatewayPendingMessageEventProjectionPrepared {
  std::string session_id_json;
  std::string outer_escaped_scope_id_json;
  size_t estimated_wire_size{0};
};

bool gateway_session_id_is_valid(const char* data, size_t len);
bool gateway_session_id_c_string_is_valid(const char* session_id);
uint64_t gateway_session_now_ns();
uint64_t gateway_session_now_ms();
void gateway_session_record_max(std::atomic<uint64_t>& counter, uint64_t value);
void gateway_session_record_latency(std::atomic<uint64_t>& total, std::atomic<uint64_t>& max,
                                    std::atomic<uint64_t>& samples, uint64_t elapsed_ns);
void gateway_session_record_thread_cpu(std::atomic<uint64_t>& total, std::atomic<uint64_t>& max,
                                       std::atomic<uint64_t>& samples,
                                       std::atomic<uint64_t>& unavailable, int64_t started_ns);
void gateway_record_future_completion_thread_cpu(int64_t started_ns);
bool gateway_object_valid(object_t* ob);
bool gateway_append_json_string(const char* value, size_t length, std::string* out);
bool gateway_escape_json_string_content(std::string_view value, std::string* escaped);
bool gateway_encode_inner_json_string_for_outer(std::string_view value, std::string* escaped);
std::string gateway_encode_output_envelope_slow(const std::string& session_id, const char* data,
                                                size_t len);
std::string gateway_encode_output_envelope(const std::string& session_id, const char* data,
                                           size_t len);
size_t gateway_session_output_fifo_wire_limit(const GatewaySession* sess);
int gateway_output_fifo_aggregate_bucket_key(int master_fd);
size_t gateway_output_fifo_aggregate_bucket_bytes(int master_fd);
bool gateway_output_fifo_aggregate_bucket_can_add(int master_fd, size_t wire_bytes);
void gateway_output_fifo_aggregate_bucket_add(int master_fd, size_t wire_bytes);
void gateway_output_fifo_aggregate_bucket_remove(int master_fd, size_t wire_bytes);
bool gateway_session_output_fifo_session_can_add_wire_bytes(const GatewaySession* sess,
                                                            size_t wire_bytes);
bool gateway_session_output_fifo_aggregate_can_add_wire_bytes(const GatewaySession* sess,
                                                              size_t wire_bytes);
void gateway_record_session_output_fifo_wire_rejection(GatewaySession* sess);
void gateway_record_session_output_fifo_aggregate_rejection();
void gateway_remove_session_output_fifo_wire_bytes(GatewaySession* sess, size_t wire_bytes);
void gateway_add_session_output_fifo_wire_bytes(GatewaySession* sess, size_t wire_bytes);
void gateway_trim_session_output_fifo_for_bucket(GatewaySession* sess, size_t max_wire_bytes);
size_t gateway_output_fifo_aggregate_bucket_available(int master_fd);
void gateway_track_session_output_fifo_budget(GatewaySession* sess);
void gateway_move_session_output_fifo_budget(GatewaySession* sess, int new_master_fd);
void gateway_untrack_session_output_fifo_budget(GatewaySession* sess);
std::optional<GatewayWireOutput> gateway_prepare_session_send_wire(GatewaySession* sess,
                                                                   nlohmann::json payload);
bool gateway_json_object_members(std::string_view encoded, std::string_view* members);
bool gateway_parse_json_object(std::string_view encoded, nlohmann::json* object);
bool gateway_validate_chat_stable_child_json(std::string_view encoded);
bool gateway_validate_chat_outer_dynamic_json(std::string_view encoded, std::string_view* members);
bool gateway_append_lpc_int(LPC_INT value, std::string* out);
bool gateway_build_preencoded_chat_batch_frame(
    const std::vector<std::string_view>& stable_children_json, LPC_INT message_epoch,
    LPC_INT first_server_seq, LPC_INT sent_at, std::string_view outer_dynamic_json,
    std::string* frame);
bool gateway_parse_and_validate_stable_message_event(std::string_view encoded,
                                                     GatewayMessageEventTemplate* message_template);
size_t gateway_message_event_template_bytes(const GatewayMessageEventTemplate& message_template);
const GatewayMessageEventTemplate* gateway_resolve_message_event_template(
    std::string_view encoded, GatewayMessageEventTemplate* uncached);
bool gateway_append_message_event_template(const GatewayMessageEventTemplate& message_template,
                                           std::string_view scope_type, std::string_view scope_id,
                                           LPC_INT message_seq, LPC_INT server_seq, LPC_INT epoch,
                                           LPC_INT sent_at, std::string* frame);
bool gateway_build_preencoded_message_event_batch_frame_impl(
    const std::vector<std::string_view>& stable_children_json,
    const std::vector<const GatewayMessageEventTemplate*>* validated_templates,
    const std::vector<std::string_view>& scope_types, std::string_view scope_id,
    const std::vector<LPC_INT>& message_seqs, const std::vector<LPC_INT>& server_seqs,
    const std::vector<LPC_INT>& message_epochs, const std::vector<LPC_INT>& sent_ats,
    LPC_INT slot_server_seq, LPC_INT slot_epoch, LPC_INT slot_sent_at, std::string* frame);
bool gateway_build_preencoded_message_event_batch_frame(
    const std::vector<std::string_view>& stable_children_json,
    const std::vector<std::string_view>& scope_types, std::string_view scope_id,
    const std::vector<LPC_INT>& message_seqs, const std::vector<LPC_INT>& server_seqs,
    const std::vector<LPC_INT>& message_epochs, const std::vector<LPC_INT>& sent_ats,
    LPC_INT slot_server_seq, LPC_INT slot_epoch, LPC_INT slot_sent_at, std::string* frame);
object_t* gateway_resolve_session_object(GatewaySession* sess);
bool gateway_session_has_pending_reservation(GatewaySession* sess, uint64_t reservation_id);
void gateway_discard_session_output_fifo(GatewaySession* sess);
std::string gateway_future_mapping_state(mapping_t* future);
bool gateway_future_mapping_flag(mapping_t* future, const char* key);
void gateway_stop_future_watch_timer();
bool gateway_has_future_watches();
bool gateway_future_watch_limit_reached();
void gateway_owner_future_terminal_notified();
bool gateway_enable_future_watch_completion_event();
void gateway_schedule_future_watch_timer();
void gateway_future_watch_timer_cb(evutil_socket_t /*fd*/, short /*what*/, void* /*ctx*/);
void gateway_future_watch_completion_event_cb(evutil_socket_t /*fd*/, short /*what*/,
                                              void* /*ctx*/);
void gateway_cleanup_future_watch_timer();
void gateway_consume_cancelled_future(uint64_t future_id, const char* reason);
void gateway_cancel_session_future_watches(const std::string& session_id, GatewaySession* sess,
                                           const char* reason, bool release_reservations);
bool gateway_dispatch_future_watch_callback(object_t* ob, uint64_t reservation_id,
                                            mapping_t* future);
bool gateway_dispatch_future_watch_cancelled_callback(object_t* ob, uint64_t reservation_id,
                                                      uint64_t future_id, const char* reason);
bool gateway_dispatch_future_output_notification(object_t* ob, uint64_t reservation_id,
                                                 const char* state, LPC_INT event_count,
                                                 LPC_INT slot_server_seq);
object_t* gateway_resolve_future_watch_object(const GatewayFutureWatch& watch);
bool gateway_dispatch_generic_future_watch_callback(object_t* ob, uint64_t context_id,
                                                    mapping_t* future);
void gateway_debugf(const char* fmt, ...);
std::string gateway_pending_command_snapshot(interactive_t* user);
bool gateway_executor_session_current(object_t* user, interactive_t* ip);
svalue_t gateway_command_task_payload(interactive_t* user, bool snapshot_ready,
                                      size_t snapshot_bytes);
void cleanup_temp_gateway_interactive(interactive_t* ip);
void gateway_command_callback(evutil_socket_t /*fd*/, short /*what*/, void* arg);
bool gateway_mark_command_task_pending(GatewaySession* sess);
void gateway_decrement_pending_counter(std::atomic<LPC_INT>& counter);
bool gateway_mark_command_input_pending(GatewaySession* sess);
void gateway_release_command_input_pending(GatewaySession* sess);
void gateway_release_command_task_pending(GatewaySession* sess);
void gateway_clear_command_task_pending(const std::string& session_id);
void gateway_finish_command_task(const std::string& session_id, object_t* fallback);
object_t* resolve_active_session_owner(const char* session_id, object_t* fallback);
bool gateway_session_pending_reservation_has_ready_successor(const GatewaySession* sess,
                                                             uint64_t reservation_id);
int gateway_get_session_count();
LPC_INT gateway_room_output_projection_pending_count();
LPC_INT gateway_room_output_projection_wave_count();
LPC_INT gateway_room_output_projection_reservation_count();
LPC_INT gateway_room_output_projection_retry_count();
GatewaySession* gateway_find_session(const char* session_id);
GatewaySession* gateway_find_session_by_object(object_t* ob);
bool gateway_register_session_future_watch_state(GatewaySessionFutureWatch watch);
bool gateway_requeue_session_future_watch(uint64_t reservation_id);
bool gateway_register_generic_future_watch_state(GatewayFutureWatch watch);
bool gateway_requeue_generic_future_watch(uint64_t future_id);
int gateway_watch_session_future_for_object_internal(
    object_t* ob, uint64_t reservation_id, uint64_t future_id, int timeout_ms,
    GatewayFutureOutputKind output_kind, LPC_INT event_count, LPC_INT slot_server_seq,
    uint64_t projection_generation, uint64_t room_output_wave_id, size_t room_output_wave_index);
int gateway_watch_session_future_for_object(object_t* ob, uint64_t reservation_id,
                                            uint64_t future_id, int timeout_ms);
int gateway_watch_session_future_output_for_object(object_t* ob, uint64_t reservation_id,
                                                   uint64_t future_id, int timeout_ms);
int gateway_process_session_future_watches_at(uint64_t now_ms);
LPC_INT gateway_session_future_watch_count();
int gateway_watch_future_for_object(object_t* ob, uint64_t context_id, uint64_t future_id,
                                    int timeout_ms);
int gateway_process_future_watches_at(uint64_t now_ms);
LPC_INT gateway_future_watch_count();
LPC_INT gateway_session_fifo_depth_total();
LPC_INT gateway_session_fifo_pending_reservations_total();
LPC_INT gateway_session_command_input_pending_count();
LPC_INT gateway_session_command_task_pending_count();
LPC_INT gateway_session_command_pending_count();
uint64_t gateway_session_fifo_enqueued_total();
uint64_t gateway_session_fifo_flushed_total();
uint64_t gateway_session_fifo_rejected_total();
uint64_t gateway_session_fifo_wire_bytes_total();
uint64_t gateway_session_fifo_wire_bytes_rejected_total();
size_t gateway_session_fifo_wire_aggregate_limit();
size_t gateway_session_fifo_wire_detached_bytes();
int gateway_flush_session_output_fifo_with_writer(GatewaySession* sess, GatewayOutputWriter writer);
int gateway_flush_session_output_fifo(GatewaySession* sess);
int gateway_flush_master_output_fifos(int master_fd, size_t budget);
bool gateway_master_output_pending(int master_fd);
int gateway_enqueue_session_wire_output(GatewaySession* sess, GatewayWireOutput wire_output);
int gateway_enqueue_session_protocol_output(GatewaySession* sess, const char* data, size_t len);
uint64_t gateway_reserve_session_output(GatewaySession* sess);
bool gateway_reserve_session_outputs(const std::vector<GatewaySession*>& sessions,
                                     const std::vector<uint64_t>& existing_reservation_ids,
                                     GatewaySessionBatchReservationResult* result);
GatewayOutputEntry* gateway_find_pending_output_entry(GatewaySession* sess,
                                                      uint64_t reservation_id);
const GatewayOutputEntry* gateway_find_pending_output_entry(const GatewaySession* sess,
                                                            uint64_t reservation_id);
bool gateway_pending_message_event_projection_matches(const GatewaySession* sess,
                                                      uint64_t reservation_id, uint64_t generation,
                                                      bool require_sealed);
bool gateway_seal_pending_message_event_projections(const std::vector<GatewaySession*>& sessions,
                                                    const std::vector<uint64_t>& reservation_ids,
                                                    const std::vector<uint64_t>& generations);
uint64_t gateway_next_message_event_wave_id();
bool gateway_append_validated_message_event_wave(
    const std::vector<GatewaySession*>& sessions, const std::vector<uint64_t>& reservation_ids,
    const std::vector<LPC_INT>& slot_server_seqs, const std::vector<LPC_INT>& message_server_seqs,
    const std::vector<LPC_INT>& message_epochs, const std::vector<LPC_INT>& message_seqs,
    const std::string& scope_type, LPC_INT sent_at, size_t batch_limit,
    const GatewayMessageEventTemplate& message_template, uint64_t wave_id,
    const std::vector<bool>* reservation_reused, size_t text_length, uint64_t appended_at_ns);
bool gateway_append_preencoded_message_event_wave(
    const std::vector<GatewaySession*>& sessions, const std::vector<uint64_t>& reservation_ids,
    const std::vector<LPC_INT>& slot_server_seqs, const std::vector<LPC_INT>& message_server_seqs,
    const std::vector<LPC_INT>& message_epochs, const std::vector<LPC_INT>& message_seqs,
    const std::string& stable_json, const std::string& scope_type, LPC_INT sent_at,
    size_t batch_limit);
bool gateway_reserve_and_append_preencoded_message_event_wave(
    const std::vector<GatewaySession*>& sessions,
    const std::vector<uint64_t>& existing_reservation_ids, LPC_INT first_server_seq,
    const std::vector<LPC_INT>& message_epochs, const std::vector<LPC_INT>& message_seqs,
    const std::string& stable_json, const std::string& scope_type, LPC_INT sent_at,
    size_t batch_limit, GatewaySessionBatchReservationResult* result);
bool gateway_reserve_and_append_compact_preencoded_message_event_wave(
    const std::vector<GatewaySession*>& sessions, LPC_INT first_server_seq,
    const std::vector<LPC_INT>& message_epochs, const std::vector<LPC_INT>& message_seqs,
    const std::string& stable_json, const std::string& scope_type, LPC_INT sent_at,
    size_t batch_limit, size_t text_length, GatewaySessionCompactMessageEventWaveResult* result);
bool gateway_commit_compact_preencoded_message_event_wave(
    const std::vector<GatewaySession*>& sessions, uint64_t wave_id);
bool gateway_rollback_compact_preencoded_message_event_wave_with_writer(
    const std::vector<GatewaySession*>& sessions, uint64_t wave_id, GatewayOutputWriter writer);
bool gateway_pending_message_event_batch_status(const GatewaySession* sess, uint64_t reservation_id,
                                                GatewayPendingMessageEventBatchStatus* status);
bool gateway_rollback_preencoded_message_event_wave_with_writer(
    const std::vector<GatewaySession*>& sessions, const std::vector<uint64_t>& reservation_ids,
    const std::vector<bool>& reused, uint64_t wave_id, GatewayOutputWriter writer);
size_t gateway_pending_message_event_count(const GatewaySession* sess, uint64_t reservation_id);
bool gateway_snapshot_pending_message_event_batch(
    const GatewaySession* sess, uint64_t reservation_id, const std::string& scope_id,
    LPC_INT slot_epoch, GatewayPendingMessageEventProjectionSnapshot* snapshot,
    GatewayPendingMessageEventProjectionColumns* columns);
bool gateway_prepare_pending_message_event_projection(
    const GatewayPendingMessageEventProjectionSnapshot& snapshot,
    const GatewayPendingMessageEventProjectionColumns& columns,
    GatewayPendingMessageEventProjectionPrepared* prepared);
bool gateway_append_outer_escaped_message_event(const GatewayPreencodedMessageEventWave& wave,
                                                std::string_view outer_escaped_scope_id_json,
                                                LPC_INT message_seq, LPC_INT server_seq,
                                                LPC_INT epoch, LPC_INT sent_at, std::string* wire);
bool gateway_encode_pending_message_event_projection_wire(
    const GatewayPendingMessageEventProjectionSnapshot& snapshot,
    const GatewayPendingMessageEventProjectionColumns& columns, std::string* wire_bytes);
bool gateway_encode_pending_message_event_projection_inner(
    const GatewayPendingMessageEventProjectionSnapshot& snapshot,
    const GatewayPendingMessageEventProjectionColumns& columns, std::string* frame);
bool gateway_prevalidate_pending_message_event_projection_work(
    GatewaySession* sess, GatewayPendingMessageEventProjectionWork* work);
bool gateway_encode_pending_message_event_projection(
    const GatewayPendingMessageEventProjectionSnapshot& snapshot,
    const GatewayPendingMessageEventProjectionColumns& columns, std::string* wire_bytes);
bool gateway_encode_pending_message_event_projection_inline(
    const GatewayPendingMessageEventProjectionSnapshot& snapshot,
    const GatewayPendingMessageEventProjectionColumns& columns, std::string* wire_bytes);
std::optional<GatewayWireOutput> gateway_encode_pending_message_event_projection_output_inline(
    GatewaySession* sess, const GatewayPendingMessageEventProjectionSnapshot& snapshot,
    const GatewayPendingMessageEventProjectionColumns& columns);
bool gateway_build_pending_message_event_batch_frame(GatewaySession* sess, uint64_t reservation_id,
                                                     const std::string& scope_id,
                                                     LPC_INT slot_epoch, std::string* frame,
                                                     LPC_INT* event_count,
                                                     LPC_INT* slot_server_seq);
int gateway_fill_pending_message_event_batch_with_writer(GatewaySession* sess,
                                                         uint64_t reservation_id,
                                                         const std::string& scope_id,
                                                         LPC_INT slot_epoch,
                                                         GatewayOutputWriter writer);
bool gateway_fill_pending_message_event_batches_with_writer(
    const std::vector<GatewaySession*>& sessions, const std::vector<uint64_t>& reservation_ids,
    const std::vector<std::string>& scope_ids, const std::vector<LPC_INT>& slot_epochs,
    GatewayOutputWriter writer, GatewayPendingMessageEventBatchFillResult* result);
std::optional<GatewayWireOutput> gateway_prepare_projection_wire(
    GatewaySession* sess,
    const std::shared_ptr<const GatewayPendingMessageEventProjectionWork>& work);
bool gateway_submit_pending_message_event_batches_for_objects(
    const std::vector<object_t*>& targets, const std::vector<uint64_t>& reservation_ids,
    const std::vector<std::string>& scope_ids, const std::vector<LPC_INT>& slot_epochs,
    int timeout_ms, GatewayPendingMessageEventBatchOwnerSubmitResult* result);
int gateway_fill_pending_message_event_batch_for_object(object_t* ob, uint64_t reservation_id,
                                                        const char* scope_id, size_t scope_id_len,
                                                        LPC_INT slot_epoch);
bool gateway_stage_session_wire_output(GatewaySession* sess, uint64_t reservation_id,
                                       GatewayWireOutput wire_output);
bool gateway_stage_session_wire_outputs(const std::vector<GatewaySession*>& sessions,
                                        const std::vector<uint64_t>& reservation_ids,
                                        std::vector<GatewayWireOutput>* wire_outputs);
int gateway_fill_session_wire_output_with_writer(GatewaySession* sess, uint64_t reservation_id,
                                                 GatewayWireOutput wire_output,
                                                 GatewayOutputWriter writer);
std::optional<GatewaySessionFutureWatch> gateway_detach_session_future_watch(
    uint64_t reservation_id);
bool gateway_session_future_watch_session_is_current(const GatewaySessionFutureWatch& watch,
                                                     GatewaySession** session, object_t** target);
bool gateway_session_future_watch_is_current(const GatewaySessionFutureWatch& watch,
                                             GatewaySession** session, object_t** target);
GatewaySession* gateway_session_future_watch_cleanup_session(
    const GatewaySessionFutureWatch& watch);
bool gateway_session_future_watch_cleanup_target(const GatewaySessionFutureWatch& watch,
                                                 GatewaySession** session, object_t** target);
void gateway_finalize_cancelled_session_future_watch(const GatewaySessionFutureWatch& watch,
                                                     const char* reason,
                                                     bool release_non_mapping_reservation);
bool gateway_force_remove_session_output(GatewaySession* sess, uint64_t reservation_id);
bool gateway_stage_session_output_release(GatewaySession* sess, uint64_t reservation_id);
bool gateway_notify_room_output_wave_item(GatewayRoomOutputWaveItem* item, const char* state,
                                          bool require_current);
bool gateway_release_room_output_wave_item(GatewayRoomOutputWaveItem* item,
                                           GatewaySession* known_session);
bool gateway_fail_room_output_wave_item(uint64_t wave_id, size_t item_index,
                                        const GatewaySessionFutureWatch& observed_watch,
                                        const char* reason);
bool gateway_mark_room_output_wave_item_inline_fallback(GatewayRoomOutputWaveItem* item,
                                                        GatewaySession* sess);
bool gateway_room_output_wave_all_terminal(const GatewayRoomOutputWave& wave);
size_t gateway_abort_room_output_wave(uint64_t wave_id, const char* reason,
                                      const std::string* skip_release_session);
bool gateway_queue_room_output_publish_retry(uint64_t wave_id);
bool gateway_publish_room_output_wave(uint64_t wave_id);
void gateway_process_room_output_publish_retries(uint64_t now_ms);
void gateway_cancel_room_output_wave_session_items(const std::string& session_id,
                                                   GatewaySession* sess, const char* reason,
                                                   bool release_reservations);
int gateway_process_room_output_wave_watch(const GatewaySessionFutureWatch& watch, uint64_t now_ms);
mapping_t* gateway_owner_output_quiesce(const char* reason);
int gateway_fill_session_protocol_output_with_writer(GatewaySession* sess, uint64_t reservation_id,
                                                     const char* data, size_t len,
                                                     GatewayOutputWriter writer);
int gateway_release_session_output_with_writer(GatewaySession* sess, uint64_t reservation_id,
                                               GatewayOutputWriter writer);
int gateway_release_session_output(GatewaySession* sess, uint64_t reservation_id);
uint64_t gateway_reserve_session_output_for_object(object_t* ob);
int gateway_fill_session_output_for_object(object_t* ob, uint64_t reservation_id, const char* data,
                                           size_t len);
int gateway_release_session_output_for_object(object_t* ob, uint64_t reservation_id);
int gateway_session_pending_reservation_has_ready_successor_for_object(object_t* ob,
                                                                       uint64_t reservation_id);
int gateway_bind_session_object(const char* session_id, object_t* ob, const char* ip, int port,
                                int master_fd);
object_t* gateway_rebind_session_internal(const char* session_id, const char* ip, int port,
                                          int master_fd);
void gateway_unbind_session_object(object_t* ob);
void gateway_cleanup_master_sessions(int master_fd);
bool gateway_is_session(object_t* ob);
int gateway_probe_suppress_once_for_object(object_t* ob);
bool gateway_probe_suppressed_for_object(object_t* ob);
void gateway_probe_finish_suppressed_command_for_object(object_t* ob);
uint64_t gateway_enqueue_pending_command_internal(object_t* user);
int gateway_process_pending_command_internal(object_t* user);
void gateway_session_exec_update(object_t* new_ob, object_t* old_ob);
void gateway_handle_remove_interactive(interactive_t* ip);
int gateway_send_to_session(const char* session_id, const char* data, size_t len);
std::string gateway_encode_output_envelope_for_test(const std::string& session_id, const char* data,
                                                    size_t len);
int gateway_enqueue_session_wire_json_for_test(GatewaySession* sess, const std::string& wire_json);
int gateway_enqueue_session_payload_json_for_test(GatewaySession* sess,
                                                  const std::string& payload_json);
bool gateway_fill_projected_wires_for_test(const std::vector<GatewaySession*>& sessions,
                                           const std::vector<uint64_t>& reservation_ids,
                                           const std::vector<std::string>& wire_json,
                                           GatewayOutputWriter writer);
void gateway_reset_projected_wire_full_validation_count_for_test();
uint64_t gateway_projected_wire_full_validation_count_for_test();
bool gateway_drop_room_output_wave_for_test(uint64_t reservation_id);
std::string gateway_encode_preencoded_chat_batch_for_test(
    const std::vector<std::string>& stable_children_json, LPC_INT message_epoch,
    LPC_INT first_server_seq, LPC_INT sent_at, const std::string& outer_dynamic_json);
std::string gateway_encode_preencoded_message_event_batch_for_test(
    const std::vector<std::string>& stable_children_json,
    const std::vector<std::string>& scope_types, const std::string& scope_id,
    const std::vector<LPC_INT>& message_seqs, const std::vector<LPC_INT>& server_seqs,
    const std::vector<LPC_INT>& message_epochs, const std::vector<LPC_INT>& sent_ats,
    LPC_INT slot_server_seq, LPC_INT slot_epoch, LPC_INT slot_sent_at);
void gateway_clear_message_event_template_cache_for_test();
void gateway_fail_next_command_event_for_test();
object_t* gateway_create_session_internal(const char* session_id, svalue_t* data_val,
                                          const char* ip, int port, int master_fd);
int gateway_destroy_session_internal(const char* session_id, const char* reason_code,
                                     const char* reason_text);
int gateway_inject_input_internal(object_t* user, const char* input);
void gateway_check_session_timeouts();
void cleanup_gateway_sessions();
void f_gateway_session_send();
void f_gateway_probe_suppress_once();
void f_gateway_session_reserve();
void f_gateway_session_pending_reservation_has_ready_successor();
void f_gateway_sessions_reserve_or_reuse();
void f_gateway_sessions_append_preencoded_message_event_wave();
void f_gateway_sessions_reserve_and_append_preencoded_message_event_wave();
void f_gateway_sessions_rollback_preencoded_message_event_wave();
void f_gateway_sessions_reserve_and_append_compact_preencoded_message_event_wave();
void f_gateway_sessions_commit_compact_preencoded_message_event_wave();
void f_gateway_sessions_rollback_compact_preencoded_message_event_wave();
void f_gateway_session_pending_message_event_batch_status();
void f_gateway_session_fill();
void f_gateway_session_fill_preencoded_chat_batch();
void f_gateway_session_fill_preencoded_message_event_batch();
void f_gateway_session_fill_pending_message_event_batch();
void f_gateway_sessions_fill_pending_message_event_batches();
void f_gateway_sessions_submit_pending_message_event_batches();
void f_gateway_session_release();
void f_gateway_session_watch_future();
void f_gateway_session_watch_future_output();
void f_gateway_future_watch();
void f_gateway_owner_output_quiesce();
void f_gateway_create_session();
void f_gateway_destroy_session();
void f_gateway_sessions();
void f_gateway_session_info();
void f_gateway_inject_input();

#endif  // PACKAGES_GATEWAY_GATEWAY_SESSION_INTERNAL_H_
