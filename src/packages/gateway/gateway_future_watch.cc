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

std::string gateway_future_mapping_state(mapping_t* future) {
  auto* state = future ? find_string_in_mapping(future, "state") : nullptr;
  return state && state->type == T_STRING && state->u.string ? state->u.string : "unknown";
}

bool gateway_future_mapping_flag(mapping_t* future, const char* key) {
  auto* value = future && key ? find_string_in_mapping(future, key) : nullptr;
  return value && value->type == T_NUMBER && value->u.number != 0;
}

void gateway_stop_future_watch_timer() {
  vm_owner_set_future_terminal_notifier(nullptr);
  if (g_gateway_future_watch_timer) {
    evtimer_del(g_gateway_future_watch_timer);
  }
}

bool gateway_has_future_watches() {
  return !g_gateway_session_future_watches.empty() || !g_gateway_future_watches.empty() ||
         !g_gateway_room_output_waves.empty();
}

bool gateway_future_watch_limit_reached() {
  return g_gateway_session_future_watches.size() + g_gateway_future_watches.size() >=
         kGatewayMaxFutureWatches;
}

void gateway_owner_future_terminal_notified() {
  if (!g_gateway_future_watch_completion_event) {
    return;
  }
  g_gateway_runtime_counters.future_watch_completion_notifications.fetch_add(
      1, std::memory_order_relaxed);
  event_active(g_gateway_future_watch_completion_event, EV_TIMEOUT, 0);
}

bool gateway_enable_future_watch_completion_event() {
  if (!g_event_base) {
    return false;
  }
  if (!g_gateway_future_watch_completion_event) {
    g_gateway_future_watch_completion_event =
        event_new(g_event_base, -1, EV_PERSIST, gateway_future_watch_completion_event_cb, nullptr);
    if (!g_gateway_future_watch_completion_event ||
        event_add(g_gateway_future_watch_completion_event, nullptr) != 0) {
      if (g_gateway_future_watch_completion_event) {
        event_free(g_gateway_future_watch_completion_event);
        g_gateway_future_watch_completion_event = nullptr;
      }
      return false;
    }
  }
  vm_owner_set_future_terminal_notifier(gateway_owner_future_terminal_notified);
  return true;
}

void gateway_schedule_future_watch_timer() {
  if (!g_event_base || !gateway_has_future_watches()) {
    return;
  }
  if (!g_gateway_future_watch_timer) {
    g_gateway_future_watch_timer =
        evtimer_new(g_event_base, gateway_future_watch_timer_cb, nullptr);
  }
  if (!g_gateway_future_watch_timer ||
      event_pending(g_gateway_future_watch_timer, EV_TIMEOUT, nullptr)) {
    return;
  }
  uint64_t delay_ms = kGatewayFutureWatchPollIntervalMs;
  if (g_gateway_session_future_watches.empty() && g_gateway_future_watches.empty() &&
      !g_gateway_room_output_retry_schedule.empty()) {
    const auto now_ms = gateway_session_now_ms();
    const auto due_at_ms = g_gateway_room_output_retry_schedule.begin()->first;
    delay_ms = due_at_ms > now_ms ? due_at_ms - now_ms : 1;
  }
  timeval delay{static_cast<time_t>(delay_ms / 1000),
                static_cast<decltype(timeval{}.tv_usec)>((delay_ms % 1000) * 1000)};
  evtimer_add(g_gateway_future_watch_timer, &delay);
}

void gateway_future_watch_timer_cb(evutil_socket_t /*fd*/, short /*what*/, void* /*ctx*/) {
  g_gateway_runtime_counters.future_watch_timer_wakeups.fetch_add(1, std::memory_order_relaxed);
  gateway_process_session_future_watches_at(gateway_session_now_ms());
  gateway_process_future_watches_at(gateway_session_now_ms());
  gateway_schedule_future_watch_timer();
}

void gateway_future_watch_completion_event_cb(evutil_socket_t /*fd*/, short /*what*/,
                                              void* /*ctx*/) {
  g_gateway_runtime_counters.future_watch_completion_wakeups.fetch_add(1,
                                                                       std::memory_order_relaxed);
  gateway_process_session_future_watches_at(gateway_session_now_ms());
  gateway_process_future_watches_at(gateway_session_now_ms());
  gateway_schedule_future_watch_timer();
}

void gateway_cleanup_future_watch_timer() {
  vm_owner_set_future_terminal_notifier(nullptr);
  if (g_gateway_future_watch_completion_event) {
    event_del(g_gateway_future_watch_completion_event);
    event_free(g_gateway_future_watch_completion_event);
    g_gateway_future_watch_completion_event = nullptr;
  }
  if (!g_gateway_future_watch_timer) {
    return;
  }
  evtimer_del(g_gateway_future_watch_timer);
  event_free(g_gateway_future_watch_timer);
  g_gateway_future_watch_timer = nullptr;
}

void gateway_consume_cancelled_future(uint64_t future_id, const char* reason) {
  auto* cancelled = vm_owner_future_cancel_queued_task(future_id, reason);
  free_mapping(cancelled);
  auto* consumed = vm_owner_future_take(future_id);
  free_mapping(consumed);
}

void gateway_cancel_session_future_watches(const std::string& session_id, GatewaySession* sess,
                                           const char* reason, bool release_reservations) {
  gateway_cancel_room_output_wave_session_items(session_id, sess, reason, release_reservations);

  std::vector<GatewaySessionFutureWatch> cancelled;
  for (auto it = g_gateway_session_future_watches.begin();
       it != g_gateway_session_future_watches.end();) {
    if (it->second.session_id != session_id) {
      ++it;
      continue;
    }
    cancelled.push_back(it->second);
    g_gateway_future_to_reservation.erase(it->second.future_id);
    auto queue_it = g_gateway_future_watch_queue_positions.find(it->second.reservation_id);
    if (queue_it != g_gateway_future_watch_queue_positions.end()) {
      g_gateway_future_watch_queue.erase(queue_it->second);
      g_gateway_future_watch_queue_positions.erase(queue_it);
    }
    it = g_gateway_session_future_watches.erase(it);
  }

  for (const auto& watch : cancelled) {
    gateway_consume_cancelled_future(watch.future_id, reason);
    gateway_finalize_cancelled_session_future_watch(watch, reason, release_reservations);
    g_gateway_runtime_counters.future_watches_cancelled.fetch_add(1, std::memory_order_relaxed);
  }
  if (g_gateway_session_future_watches.empty()) {
    g_gateway_future_watch_queue.clear();
    g_gateway_future_watch_queue_positions.clear();
    if (!gateway_has_future_watches()) {
      gateway_stop_future_watch_timer();
    }
  }
}

bool gateway_dispatch_future_watch_callback(object_t* ob, uint64_t reservation_id,
                                            mapping_t* future) {
  if (!gateway_object_valid(ob) || !future ||
      !function_exists("gateway_owner_future_completed", ob, 0)) {
    return false;
  }

  bool callback_ok = false;
  save_command_giver(ob);
  {
    VMOwnerScope owner_scope(vm_context(), vm_owner_id(ob), vm_owner_epoch(ob));
    VMCurrentInteractiveScope interactive_scope(vm_context(), ob);
    GatewayControlledLpcScope controlled_scope;
    set_eval(max_eval_cost);
    push_number(static_cast<LPC_INT>(reservation_id));
    push_mapping(future);
    auto* ret = safe_apply("gateway_owner_future_completed", ob, 2, ORIGIN_DRIVER);
    callback_ok = ret && ret->type == T_NUMBER && ret->u.number != 0;
  }
  restore_command_giver();
  return callback_ok;
}

bool gateway_dispatch_future_watch_cancelled_callback(object_t* ob, uint64_t reservation_id,
                                                      uint64_t future_id, const char* reason) {
  if (!gateway_object_valid(ob) || !function_exists("gateway_owner_future_cancelled", ob, 0)) {
    return false;
  }

  bool callback_ok = false;
  save_command_giver(ob);
  {
    VMOwnerScope owner_scope(vm_context(), vm_owner_id(ob), vm_owner_epoch(ob));
    VMCurrentInteractiveScope interactive_scope(vm_context(), ob);
    GatewayControlledLpcScope controlled_scope;
    set_eval(max_eval_cost);
    push_number(static_cast<LPC_INT>(reservation_id));
    push_number(static_cast<LPC_INT>(future_id));
    copy_and_push_string(reason && reason[0] ? reason : "gateway owner future cancelled");
    auto* ret = safe_apply("gateway_owner_future_cancelled", ob, 3, ORIGIN_DRIVER);
    callback_ok = ret && ret->type == T_NUMBER && ret->u.number != 0;
  }
  restore_command_giver();
  return callback_ok;
}

bool gateway_dispatch_future_output_notification(object_t* ob, uint64_t reservation_id,
                                                 const char* state, LPC_INT event_count = 0,
                                                 LPC_INT slot_server_seq = 0) {
  if (!gateway_object_valid(ob)) {
    return false;
  }
  if (event_count > 0 && event_count <= kGatewayOwnerRoomOutputMaxEvents && slot_server_seq > 0 &&
      function_exists("gateway_owner_room_output_completed", ob, 0)) {
    bool callback_ok = false;
    save_command_giver(ob);
    {
      VMOwnerScope owner_scope(vm_context(), vm_owner_id(ob), vm_owner_epoch(ob));
      VMCurrentInteractiveScope interactive_scope(vm_context(), ob);
      GatewayControlledLpcScope controlled_scope;
      set_eval(max_eval_cost);
      push_number(static_cast<LPC_INT>(reservation_id));
      copy_and_push_string(state && state[0] ? state : "released");
      push_number(event_count);
      push_number(slot_server_seq);
      auto* ret = safe_apply("gateway_owner_room_output_completed", ob, 4, ORIGIN_DRIVER);
      callback_ok = ret && ret->type == T_NUMBER && ret->u.number != 0;
    }
    restore_command_giver();
    return callback_ok;
  }
  if (!function_exists("gateway_owner_future_output_completed", ob, 0)) {
    return true;
  }

  bool callback_ok = false;
  save_command_giver(ob);
  {
    VMOwnerScope owner_scope(vm_context(), vm_owner_id(ob), vm_owner_epoch(ob));
    VMCurrentInteractiveScope interactive_scope(vm_context(), ob);
    GatewayControlledLpcScope controlled_scope;
    set_eval(max_eval_cost);
    push_number(static_cast<LPC_INT>(reservation_id));
    copy_and_push_string(state && state[0] ? state : "released");
    auto* ret = safe_apply("gateway_owner_future_output_completed", ob, 2, ORIGIN_DRIVER);
    callback_ok = ret && ret->type == T_NUMBER && ret->u.number != 0;
  }
  restore_command_giver();
  return callback_ok;
}

object_t* gateway_resolve_future_watch_object(const GatewayFutureWatch& watch) {
  if (watch.target_ob_name.empty()) {
    return nullptr;
  }
  auto* ob = find_object2(watch.target_ob_name.c_str());
  if (!gateway_object_valid(ob) || ob->load_time != watch.target_ob_load_time) {
    return nullptr;
  }
  return ob;
}

bool gateway_dispatch_generic_future_watch_callback(object_t* ob, uint64_t context_id,
                                                    mapping_t* future) {
  if (!gateway_object_valid(ob) || !future ||
      !function_exists("owner_future_watch_completed", ob, 0)) {
    return false;
  }

  bool callback_ok = false;
  {
    VMOwnerScope owner_scope(vm_context(), vm_owner_id(ob), vm_owner_epoch(ob));
    GatewayControlledLpcScope controlled_scope;
    set_eval(max_eval_cost);
    push_number(static_cast<LPC_INT>(context_id));
    push_mapping(future);
    auto* ret = safe_apply("owner_future_watch_completed", ob, 2, ORIGIN_DRIVER);
    callback_ok = ret && ret->type == T_NUMBER && ret->u.number != 0;
  }
  return callback_ok;
}

bool gateway_register_session_future_watch_state(GatewaySessionFutureWatch watch) {
  const auto reservation_id = watch.reservation_id;
  const auto future_id = watch.future_id;
  bool watch_inserted = false;
  bool future_inserted = false;
  bool queue_inserted = false;
  try {
    watch_inserted =
        g_gateway_session_future_watches.emplace(reservation_id, std::move(watch)).second;
    if (!watch_inserted) {
      return false;
    }
    future_inserted = g_gateway_future_to_reservation.emplace(future_id, reservation_id).second;
    if (!future_inserted) {
      g_gateway_session_future_watches.erase(reservation_id);
      return false;
    }
    g_gateway_future_watch_queue.push_back(reservation_id);
    queue_inserted = true;
    const auto queue_position = std::prev(g_gateway_future_watch_queue.end());
    if (!g_gateway_future_watch_queue_positions.emplace(reservation_id, queue_position).second) {
      g_gateway_future_watch_queue.erase(queue_position);
      g_gateway_future_to_reservation.erase(future_id);
      g_gateway_session_future_watches.erase(reservation_id);
      return false;
    }
  } catch (const std::exception&) {
    if (queue_inserted) {
      g_gateway_future_watch_queue.pop_back();
    }
    if (future_inserted) {
      g_gateway_future_to_reservation.erase(future_id);
    }
    if (watch_inserted) {
      g_gateway_session_future_watches.erase(reservation_id);
    }
    return false;
  }
  return true;
}

bool gateway_requeue_session_future_watch(uint64_t reservation_id) {
  try {
    g_gateway_future_watch_queue.push_back(reservation_id);
  } catch (const std::exception&) {
    return false;
  }
  const auto queue_position = std::prev(g_gateway_future_watch_queue.end());
  try {
    if (g_gateway_future_watch_queue_positions.emplace(reservation_id, queue_position).second) {
      return true;
    }
  } catch (const std::exception&) {
  }
  g_gateway_future_watch_queue.erase(queue_position);
  return false;
}

bool gateway_register_generic_future_watch_state(GatewayFutureWatch watch) {
  const auto future_id = watch.future_id;
  try {
    if (!g_gateway_future_watches.emplace(future_id, std::move(watch)).second) {
      return false;
    }
    try {
      g_gateway_generic_future_watch_queue.push_back(future_id);
    } catch (const std::exception&) {
      g_gateway_future_watches.erase(future_id);
      return false;
    }
  } catch (const std::exception&) {
    return false;
  }
  return true;
}

bool gateway_requeue_generic_future_watch(uint64_t future_id) {
  try {
    g_gateway_generic_future_watch_queue.push_back(future_id);
    return true;
  } catch (const std::exception&) {
    return false;
  }
}

int gateway_watch_session_future_for_object_internal(
    object_t* ob, uint64_t reservation_id, uint64_t future_id, int timeout_ms,
    GatewayFutureOutputKind output_kind, LPC_INT event_count = 0, LPC_INT slot_server_seq = 0,
    uint64_t projection_generation = 0, uint64_t room_output_wave_id = 0,
    size_t room_output_wave_index = 0) {
  auto register_started_ns = gateway_session_now_ns();
  if (!vm_context_is_main_thread() || reservation_id == 0 || future_id == 0 || timeout_ms <= 0 ||
      gateway_future_watch_limit_reached()) {
    g_gateway_runtime_counters.future_watches_rejected.fetch_add(1, std::memory_order_relaxed);
    return 0;
  }

  auto* sess = gateway_find_session_by_object(ob);
  if (!sess || !gateway_session_has_pending_reservation(sess, reservation_id) ||
      (output_kind == GatewayFutureOutputKind::kMapping &&
       (!function_exists("gateway_owner_future_completed", ob, 0) ||
        !function_exists("gateway_owner_future_cancelled", ob, 0))) ||
      (output_kind == GatewayFutureOutputKind::kValidatedWire &&
       (event_count <= 0 || event_count > kGatewayOwnerRoomOutputMaxEvents ||
        slot_server_seq <= 0 || room_output_wave_id == 0 ||
        !gateway_pending_message_event_projection_matches(sess, reservation_id,
                                                          projection_generation, true))) ||
      g_gateway_session_future_watches.find(reservation_id) !=
          g_gateway_session_future_watches.end() ||
      g_gateway_future_to_reservation.find(future_id) != g_gateway_future_to_reservation.end() ||
      g_gateway_future_watches.find(future_id) != g_gateway_future_watches.end()) {
    g_gateway_runtime_counters.future_watches_rejected.fetch_add(1, std::memory_order_relaxed);
    return 0;
  }
  if (vm_owner_future_state(future_id) == VM_OWNER_FUTURE_UNKNOWN ||
      !vm_owner_future_targets_object(future_id, ob)) {
    g_gateway_runtime_counters.future_watches_rejected.fetch_add(1, std::memory_order_relaxed);
    return 0;
  }

  auto now_ms = gateway_session_now_ms();
  auto timeout = static_cast<uint64_t>(timeout_ms);
  auto deadline_ms = timeout > std::numeric_limits<uint64_t>::max() - now_ms
                         ? std::numeric_limits<uint64_t>::max()
                         : now_ms + timeout;
  try {
    GatewaySessionFutureWatch watch;
    watch.session_id = sess->session_id;
    watch.user_ob_name = sess->user_ob_name;
    watch.user_ob_load_time = sess->user_ob_load_time;
    watch.owner_id = vm_owner_id(ob);
    watch.owner_epoch = vm_owner_epoch(ob);
    watch.reservation_id = reservation_id;
    watch.future_id = future_id;
    watch.deadline_ms = deadline_ms;
    watch.registered_at_ns = register_started_ns;
    watch.event_count = event_count;
    watch.slot_server_seq = slot_server_seq;
    watch.projection_generation = projection_generation;
    watch.room_output_wave_id = room_output_wave_id;
    watch.room_output_wave_index = room_output_wave_index;
    watch.output_kind = output_kind;
    if (!gateway_register_session_future_watch_state(std::move(watch))) {
      g_gateway_runtime_counters.future_watches_rejected.fetch_add(1, std::memory_order_relaxed);
      return 0;
    }
  } catch (const std::exception&) {
    g_gateway_runtime_counters.future_watches_rejected.fetch_add(1, std::memory_order_relaxed);
    return 0;
  }
  g_gateway_runtime_counters.future_watches_registered.fetch_add(1, std::memory_order_relaxed);
  auto completion_event_ready = gateway_enable_future_watch_completion_event();
  if (completion_event_ready && vm_owner_future_state(future_id) != VM_OWNER_FUTURE_PENDING) {
    gateway_owner_future_terminal_notified();
  }
  gateway_schedule_future_watch_timer();
  gateway_session_record_latency(g_gateway_runtime_counters.future_watch_register_ns_total,
                                 g_gateway_runtime_counters.future_watch_register_ns_max,
                                 g_gateway_runtime_counters.future_watch_register_samples,
                                 gateway_session_now_ns() - register_started_ns);
  return 1;
}

int gateway_watch_session_future_for_object(object_t* ob, uint64_t reservation_id,
                                            uint64_t future_id, int timeout_ms) {
  return gateway_watch_session_future_for_object_internal(ob, reservation_id, future_id, timeout_ms,
                                                          GatewayFutureOutputKind::kMapping);
}

int gateway_watch_session_future_output_for_object(object_t* ob, uint64_t reservation_id,
                                                   uint64_t future_id, int timeout_ms) {
  return gateway_watch_session_future_for_object_internal(
      ob, reservation_id, future_id, timeout_ms, GatewayFutureOutputKind::kProtocolPayload);
}

int gateway_process_session_future_watches_at(uint64_t now_ms) {
  if (!vm_context_is_main_thread()) {
    return 0;
  }

  g_gateway_runtime_counters.future_watch_poll_runs.fetch_add(1, std::memory_order_relaxed);
  auto queued_at_start = g_gateway_future_watch_queue.size();
  auto poll_count = std::min(queued_at_start, kGatewayFutureWatchPollBudget);
  if (queued_at_start > kGatewayFutureWatchPollBudget) {
    g_gateway_runtime_counters.future_watch_poll_budget_hits.fetch_add(1,
                                                                       std::memory_order_relaxed);
  }
  int processed = 0;
  for (size_t index = 0; index < poll_count && !g_gateway_future_watch_queue.empty(); index++) {
    auto reservation_id = g_gateway_future_watch_queue.front();
    g_gateway_future_watch_queue.pop_front();
    g_gateway_future_watch_queue_positions.erase(reservation_id);
    auto watch_it = g_gateway_session_future_watches.find(reservation_id);
    if (watch_it == g_gateway_session_future_watches.end()) {
      continue;
    }
    g_gateway_runtime_counters.future_watch_poll_items.fetch_add(1, std::memory_order_relaxed);
    auto watch = watch_it->second;
    if (watch.output_kind == GatewayFutureOutputKind::kValidatedWire &&
        watch.room_output_wave_id != 0) {
      processed += gateway_process_room_output_wave_watch(watch, now_ms);
      continue;
    }
    auto completion_cpu_started_ns = get_current_thread_cpu_time_ns();
    auto* sess = gateway_find_session(watch.session_id.c_str());
    auto* ob = gateway_resolve_session_object(sess);
    auto session_current = sess && ob && sess->session_id == watch.session_id &&
                           sess->user_ob_name == watch.user_ob_name &&
                           sess->user_ob_load_time == watch.user_ob_load_time &&
                           watch.owner_id == vm_owner_id(ob) &&
                           vm_owner_epoch_matches(ob, watch.owner_id.c_str(), watch.owner_epoch);
    if (!session_current) {
      g_gateway_future_to_reservation.erase(watch.future_id);
      g_gateway_session_future_watches.erase(watch_it);
      gateway_consume_cancelled_future(watch.future_id, "gateway session stale");
      gateway_finalize_cancelled_session_future_watch(watch, "gateway session stale", true);
      g_gateway_runtime_counters.future_watches_cancelled.fetch_add(1, std::memory_order_relaxed);
      gateway_record_future_completion_thread_cpu(completion_cpu_started_ns);
      processed++;
      continue;
    }
    const auto reservation_pending =
        gateway_session_has_pending_reservation(sess, watch.reservation_id);
    const auto projection_current =
        watch.output_kind != GatewayFutureOutputKind::kValidatedWire ||
        gateway_pending_message_event_projection_matches(sess, watch.reservation_id,
                                                         watch.projection_generation, true);
    if (!reservation_pending || !projection_current) {
      g_gateway_future_to_reservation.erase(watch.future_id);
      g_gateway_session_future_watches.erase(watch_it);
      gateway_consume_cancelled_future(watch.future_id, "gateway reservation stale");
      gateway_finalize_cancelled_session_future_watch(watch, "gateway reservation stale",
                                                      reservation_pending);
      g_gateway_runtime_counters.future_watches_cancelled.fetch_add(1, std::memory_order_relaxed);
      gateway_record_future_completion_thread_cpu(completion_cpu_started_ns);
      processed++;
      continue;
    }

    auto future_state = vm_owner_future_state(watch.future_id);
    if (future_state == VM_OWNER_FUTURE_PENDING && now_ms < watch.deadline_ms) {
      if (!gateway_requeue_session_future_watch(reservation_id)) {
        g_gateway_future_to_reservation.erase(watch.future_id);
        g_gateway_session_future_watches.erase(watch_it);
        gateway_consume_cancelled_future(watch.future_id, "gateway future watch requeue failed");
        gateway_finalize_cancelled_session_future_watch(
            watch, "gateway future watch requeue failed", true);
        g_gateway_runtime_counters.future_watches_cancelled.fetch_add(1, std::memory_order_relaxed);
        gateway_record_future_completion_thread_cpu(completion_cpu_started_ns);
        ++processed;
      }
      continue;
    }

    mapping_t* future = nullptr;
    VMOwnerFutureStringTakeResult output_future;
    uint64_t terminal_at_ns = 0;
    uint64_t take_started_ns = 0;
    uint64_t take_finished_ns = 0;
    if (future_state == VM_OWNER_FUTURE_PENDING) {
      auto* timed_out = vm_owner_future_timeout(watch.future_id, "gateway owner future timed out");
      const auto terminal_changed = gateway_future_mapping_flag(timed_out, "terminal_changed");
      free_mapping(timed_out);
      take_started_ns = gateway_session_now_ns();
      if (watch.output_kind != GatewayFutureOutputKind::kMapping) {
        output_future = vm_owner_future_take_string(watch.future_id);
        terminal_at_ns = output_future.terminal_at_ns;
      } else {
        future = vm_owner_future_take(watch.future_id, &terminal_at_ns);
      }
      take_finished_ns = gateway_session_now_ns();
      if (terminal_changed) {
        g_gateway_runtime_counters.future_watches_timed_out.fetch_add(1, std::memory_order_relaxed);
      }
    } else if (future_state == VM_OWNER_FUTURE_COMPLETED ||
               future_state == VM_OWNER_FUTURE_FAILED) {
      take_started_ns = gateway_session_now_ns();
      if (watch.output_kind != GatewayFutureOutputKind::kMapping) {
        output_future = vm_owner_future_take_string(watch.future_id);
        terminal_at_ns = output_future.terminal_at_ns;
      } else {
        future = vm_owner_future_take(watch.future_id, &terminal_at_ns);
      }
      take_finished_ns = gateway_session_now_ns();
    } else {
      if (watch.output_kind != GatewayFutureOutputKind::kMapping) {
        output_future = vm_owner_future_take_string(watch.future_id);
      } else {
        future = vm_owner_future_poll(watch.future_id);
      }
    }
    if (take_finished_ns >= take_started_ns && take_started_ns > 0) {
      gateway_session_record_latency(g_gateway_runtime_counters.future_watch_take_ns_total,
                                     g_gateway_runtime_counters.future_watch_take_ns_max,
                                     g_gateway_runtime_counters.future_watch_take_samples,
                                     take_finished_ns - take_started_ns);
    }
    if (terminal_at_ns > 0 && take_started_ns >= terminal_at_ns) {
      gateway_session_record_latency(g_gateway_runtime_counters.future_watch_terminal_lag_ns_total,
                                     g_gateway_runtime_counters.future_watch_terminal_lag_ns_max,
                                     g_gateway_runtime_counters.future_watch_terminal_lag_samples,
                                     take_started_ns - terminal_at_ns);
    }
    std::string state;
    if (watch.output_kind != GatewayFutureOutputKind::kMapping) {
      if (output_future.state == VM_OWNER_FUTURE_COMPLETED && output_future.string_result) {
        state = "completed";
      } else if (output_future.state == VM_OWNER_FUTURE_PENDING) {
        state = "pending";
      } else if (output_future.state == VM_OWNER_FUTURE_UNKNOWN) {
        state = "unknown";
      } else {
        state = "failed";
      }
    } else {
      state = gateway_future_mapping_state(future);
    }

    g_gateway_future_to_reservation.erase(watch.future_id);
    g_gateway_session_future_watches.erase(watch_it);
    processed++;
    if (state == "completed") {
      g_gateway_runtime_counters.future_watches_completed.fetch_add(1, std::memory_order_relaxed);
    } else {
      g_gateway_runtime_counters.future_watches_failed.fetch_add(1, std::memory_order_relaxed);
    }

    g_gateway_runtime_counters.future_watch_callbacks.fetch_add(1, std::memory_order_relaxed);
    auto callback_started_ns = gateway_session_now_ns();
    bool callback_ok = false;
    if (watch.output_kind != GatewayFutureOutputKind::kMapping) {
      const auto publish_started_ns = gateway_session_now_ns();
      bool output_filled = false;
      if (state == "completed") {
        if (watch.output_kind == GatewayFutureOutputKind::kValidatedWire) {
          auto wire_output = GatewayWireOutputFactory::validated_projected_wire(
              sess, std::move(output_future.value));
          output_filled = wire_output && gateway_fill_session_wire_output_with_writer(
                                             sess, watch.reservation_id, std::move(*wire_output),
                                             gateway_send_raw_to_fd) != 0;
        } else {
          output_filled = gateway_fill_session_output_for_object(ob, watch.reservation_id,
                                                                 output_future.value.data(),
                                                                 output_future.value.size()) != 0;
        }
        callback_ok = output_filled ||
                      gateway_release_session_output_for_object(ob, watch.reservation_id) != 0;
      } else {
        callback_ok = gateway_release_session_output_for_object(ob, watch.reservation_id) != 0;
      }
      auto* output_state = output_filled ? "completed" : "released";
      callback_ok =
          gateway_dispatch_future_output_notification(ob, watch.reservation_id, output_state,
                                                      watch.event_count, watch.slot_server_seq) &&
          callback_ok;
      if (watch.output_kind == GatewayFutureOutputKind::kValidatedWire) {
        gateway_session_record_latency(
            g_gateway_runtime_counters.room_output_projection_publish_ns_total,
            g_gateway_runtime_counters.room_output_projection_publish_ns_max,
            g_gateway_runtime_counters.room_output_projection_publish_samples,
            gateway_session_now_ns() - publish_started_ns);
        if (!callback_ok) {
          g_gateway_runtime_counters.room_output_projection_failed.fetch_add(
              1, std::memory_order_relaxed);
        }
      }
    } else {
      callback_ok = gateway_dispatch_future_watch_callback(ob, watch.reservation_id, future);
    }
    auto callback_finished_ns = gateway_session_now_ns();
    gateway_session_record_latency(g_gateway_runtime_counters.future_watch_callback_ns_total,
                                   g_gateway_runtime_counters.future_watch_callback_ns_max,
                                   g_gateway_runtime_counters.future_watch_callback_samples,
                                   callback_finished_ns - callback_started_ns);
    if (watch.registered_at_ns > 0 && callback_finished_ns >= watch.registered_at_ns) {
      gateway_session_record_latency(g_gateway_runtime_counters.future_watch_end_to_end_ns_total,
                                     g_gateway_runtime_counters.future_watch_end_to_end_ns_max,
                                     g_gateway_runtime_counters.future_watch_end_to_end_samples,
                                     callback_finished_ns - watch.registered_at_ns);
    }
    if (future) {
      free_mapping(future);
    }

    if (!callback_ok && watch.output_kind == GatewayFutureOutputKind::kMapping) {
      gateway_finalize_cancelled_session_future_watch(watch, "gateway owner future callback failed",
                                                      true);
    }

    sess = gateway_find_session(watch.session_id.c_str());
    ob = gateway_resolve_session_object(sess);
    session_current = sess && ob && sess->session_id == watch.session_id &&
                      sess->user_ob_name == watch.user_ob_name &&
                      sess->user_ob_load_time == watch.user_ob_load_time &&
                      watch.owner_id == vm_owner_id(ob) &&
                      vm_owner_epoch_matches(ob, watch.owner_id.c_str(), watch.owner_epoch);
    if (!callback_ok) {
      g_gateway_runtime_counters.future_watch_callback_failures.fetch_add(
          1, std::memory_order_relaxed);
    }
    if (session_current && gateway_session_has_pending_reservation(sess, watch.reservation_id)) {
      gateway_release_session_output(sess, watch.reservation_id);
    }
    gateway_record_future_completion_thread_cpu(completion_cpu_started_ns);
  }

  gateway_process_room_output_publish_retries(gateway_session_now_ms());

  if (g_gateway_session_future_watches.empty()) {
    g_gateway_future_watch_queue.clear();
    g_gateway_future_watch_queue_positions.clear();
    if (!gateway_has_future_watches()) {
      gateway_stop_future_watch_timer();
    }
  }
  return processed;
}

LPC_INT gateway_session_future_watch_count() {
  return static_cast<LPC_INT>(g_gateway_session_future_watches.size());
}

int gateway_watch_future_for_object(object_t* ob, uint64_t context_id, uint64_t future_id,
                                    int timeout_ms) {
  if (!vm_context_is_main_thread() || !gateway_object_valid(ob) || context_id == 0 ||
      future_id == 0 || timeout_ms <= 0 || gateway_future_watch_limit_reached() ||
      g_gateway_future_watches.find(future_id) != g_gateway_future_watches.end() ||
      g_gateway_future_to_reservation.find(future_id) != g_gateway_future_to_reservation.end() ||
      !function_exists("owner_future_watch_completed", ob, 0)) {
    g_gateway_runtime_counters.generic_future_watches_rejected.fetch_add(1,
                                                                         std::memory_order_relaxed);
    return 0;
  }
  if (vm_owner_future_state(future_id) == VM_OWNER_FUTURE_UNKNOWN ||
      !vm_owner_future_targets_object(future_id, ob)) {
    g_gateway_runtime_counters.generic_future_watches_rejected.fetch_add(1,
                                                                         std::memory_order_relaxed);
    return 0;
  }

  auto now_ms = gateway_session_now_ms();
  auto timeout = static_cast<uint64_t>(timeout_ms);
  auto deadline_ms = timeout > std::numeric_limits<uint64_t>::max() - now_ms
                         ? std::numeric_limits<uint64_t>::max()
                         : now_ms + timeout;
  try {
    GatewayFutureWatch watch;
    watch.target_ob_name = ob->obname;
    watch.target_ob_load_time = ob->load_time;
    watch.context_id = context_id;
    watch.future_id = future_id;
    watch.deadline_ms = deadline_ms;
    watch.registered_at_ns = gateway_session_now_ns();
    if (!gateway_register_generic_future_watch_state(std::move(watch))) {
      g_gateway_runtime_counters.generic_future_watches_rejected.fetch_add(
          1, std::memory_order_relaxed);
      return 0;
    }
  } catch (const std::exception&) {
    g_gateway_runtime_counters.generic_future_watches_rejected.fetch_add(1,
                                                                         std::memory_order_relaxed);
    return 0;
  }
  g_gateway_runtime_counters.generic_future_watches_registered.fetch_add(1,
                                                                         std::memory_order_relaxed);

  auto completion_event_ready = gateway_enable_future_watch_completion_event();
  if (completion_event_ready && vm_owner_future_state(future_id) != VM_OWNER_FUTURE_PENDING) {
    gateway_owner_future_terminal_notified();
  }
  gateway_schedule_future_watch_timer();
  return 1;
}

int gateway_process_future_watches_at(uint64_t now_ms) {
  if (!vm_context_is_main_thread()) {
    return 0;
  }

  g_gateway_runtime_counters.generic_future_watch_poll_runs.fetch_add(1, std::memory_order_relaxed);
  auto queued_at_start = g_gateway_generic_future_watch_queue.size();
  auto poll_count = std::min(queued_at_start, kGatewayFutureWatchPollBudget);
  if (queued_at_start > kGatewayFutureWatchPollBudget) {
    g_gateway_runtime_counters.generic_future_watch_poll_budget_hits.fetch_add(
        1, std::memory_order_relaxed);
  }
  int processed = 0;
  for (size_t index = 0; index < poll_count; index++) {
    auto future_id = g_gateway_generic_future_watch_queue.front();
    g_gateway_generic_future_watch_queue.pop_front();
    auto watch_it = g_gateway_future_watches.find(future_id);
    if (watch_it == g_gateway_future_watches.end()) {
      continue;
    }
    g_gateway_runtime_counters.generic_future_watch_poll_items.fetch_add(1,
                                                                         std::memory_order_relaxed);
    auto watch = watch_it->second;
    auto completion_cpu_started_ns = get_current_thread_cpu_time_ns();
    auto* ob = gateway_resolve_future_watch_object(watch);
    if (!ob) {
      g_gateway_future_watches.erase(watch_it);
      gateway_consume_cancelled_future(future_id, "gateway future watch target stale");
      g_gateway_runtime_counters.generic_future_watches_cancelled.fetch_add(
          1, std::memory_order_relaxed);
      gateway_record_future_completion_thread_cpu(completion_cpu_started_ns);
      processed++;
      continue;
    }

    auto future_state = vm_owner_future_state(future_id);
    if (future_state == VM_OWNER_FUTURE_PENDING && now_ms < watch.deadline_ms) {
      if (!gateway_requeue_generic_future_watch(future_id)) {
        g_gateway_future_watches.erase(watch_it);
        gateway_consume_cancelled_future(future_id, "gateway generic future watch requeue failed");
        g_gateway_runtime_counters.generic_future_watches_cancelled.fetch_add(
            1, std::memory_order_relaxed);
        gateway_record_future_completion_thread_cpu(completion_cpu_started_ns);
        ++processed;
      }
      continue;
    }

    mapping_t* future = nullptr;
    if (future_state == VM_OWNER_FUTURE_PENDING) {
      auto* timed_out = vm_owner_future_timeout(future_id, "gateway future watch timed out");
      const auto terminal_changed = gateway_future_mapping_flag(timed_out, "terminal_changed");
      free_mapping(timed_out);
      future = vm_owner_future_take(future_id);
      if (terminal_changed) {
        g_gateway_runtime_counters.generic_future_watches_timed_out.fetch_add(
            1, std::memory_order_relaxed);
      }
    } else if (future_state == VM_OWNER_FUTURE_COMPLETED ||
               future_state == VM_OWNER_FUTURE_FAILED) {
      future = vm_owner_future_take(future_id);
    } else {
      future = vm_owner_future_poll(future_id);
    }

    g_gateway_future_watches.erase(watch_it);
    processed++;
    auto state = gateway_future_mapping_state(future);
    if (state == "completed") {
      g_gateway_runtime_counters.generic_future_watches_completed.fetch_add(
          1, std::memory_order_relaxed);
    } else {
      g_gateway_runtime_counters.generic_future_watches_failed.fetch_add(1,
                                                                         std::memory_order_relaxed);
    }
    g_gateway_runtime_counters.generic_future_watch_callbacks.fetch_add(1,
                                                                        std::memory_order_relaxed);
    if (!gateway_dispatch_generic_future_watch_callback(ob, watch.context_id, future)) {
      g_gateway_runtime_counters.generic_future_watch_callback_failures.fetch_add(
          1, std::memory_order_relaxed);
    }
    free_mapping(future);
    gateway_record_future_completion_thread_cpu(completion_cpu_started_ns);
  }

  if (g_gateway_future_watches.empty()) {
    g_gateway_generic_future_watch_queue.clear();
    if (!gateway_has_future_watches()) {
      gateway_stop_future_watch_timer();
    }
  }
  return processed;
}

LPC_INT gateway_future_watch_count() {
  return static_cast<LPC_INT>(g_gateway_future_watches.size());
}

std::optional<GatewaySessionFutureWatch> gateway_detach_session_future_watch(
    uint64_t reservation_id) {
  auto watch_it = g_gateway_session_future_watches.find(reservation_id);
  if (watch_it == g_gateway_session_future_watches.end()) {
    return std::nullopt;
  }
  auto watch = watch_it->second;
  g_gateway_future_to_reservation.erase(watch.future_id);
  auto queue_it = g_gateway_future_watch_queue_positions.find(reservation_id);
  if (queue_it != g_gateway_future_watch_queue_positions.end()) {
    g_gateway_future_watch_queue.erase(queue_it->second);
    g_gateway_future_watch_queue_positions.erase(queue_it);
  }
  g_gateway_session_future_watches.erase(watch_it);
  if (g_gateway_session_future_watches.empty() && !gateway_has_future_watches()) {
    gateway_stop_future_watch_timer();
  }
  return watch;
}

bool gateway_session_future_watch_session_is_current(const GatewaySessionFutureWatch& watch,
                                                     GatewaySession** session, object_t** target) {
  auto* sess = gateway_find_session(watch.session_id.c_str());
  auto* ob = gateway_resolve_session_object(sess);
  if (session) {
    *session = sess;
  }
  if (target) {
    *target = ob;
  }
  return sess && ob && sess->session_id == watch.session_id &&
         sess->user_ob_name == watch.user_ob_name &&
         sess->user_ob_load_time == watch.user_ob_load_time;
}

bool gateway_session_future_watch_is_current(const GatewaySessionFutureWatch& watch,
                                             GatewaySession** session, object_t** target) {
  GatewaySession* sess = nullptr;
  object_t* ob = nullptr;
  const auto session_current = gateway_session_future_watch_session_is_current(watch, &sess, &ob);
  if (session) {
    *session = sess;
  }
  if (target) {
    *target = ob;
  }
  return session_current && watch.owner_id == vm_owner_id(ob) &&
         vm_owner_epoch_matches(ob, watch.owner_id.c_str(), watch.owner_epoch);
}

GatewaySession* gateway_session_future_watch_cleanup_session(
    const GatewaySessionFutureWatch& watch) {
  auto* sess = gateway_find_session(watch.session_id.c_str());
  if (!sess || sess->user_ob_name != watch.user_ob_name ||
      sess->user_ob_load_time != watch.user_ob_load_time) {
    return nullptr;
  }
  return sess;
}

bool gateway_session_future_watch_cleanup_target(const GatewaySessionFutureWatch& watch,
                                                 GatewaySession** session, object_t** target) {
  auto* sess = gateway_session_future_watch_cleanup_session(watch);
  auto* ob = gateway_resolve_session_object(sess);
  if (session) {
    *session = sess;
  }
  if (target) {
    *target = ob;
  }
  return sess && ob;
}

void gateway_finalize_cancelled_session_future_watch(const GatewaySessionFutureWatch& watch,
                                                     const char* reason,
                                                     bool release_non_mapping_reservation) {
  if (watch.output_kind == GatewayFutureOutputKind::kMapping) {
    GatewaySession* callback_session = nullptr;
    object_t* callback_target = nullptr;
    if (gateway_session_future_watch_cleanup_target(watch, &callback_session, &callback_target) &&
        !gateway_dispatch_future_watch_cancelled_callback(callback_target, watch.reservation_id,
                                                          watch.future_id, reason)) {
      g_gateway_runtime_counters.future_watch_callback_failures.fetch_add(
          1, std::memory_order_relaxed);
    }

    // The callback may release, destruct, disconnect, or recursively destroy
    // the session. Never reuse callback_session or callback_target here.
    auto* release_session = gateway_session_future_watch_cleanup_session(watch);
    if (gateway_session_has_pending_reservation(release_session, watch.reservation_id)) {
      gateway_release_session_output(release_session, watch.reservation_id);
    }
    return;
  }

  if (release_non_mapping_reservation) {
    auto* release_session = gateway_session_future_watch_cleanup_session(watch);
    if (gateway_session_has_pending_reservation(release_session, watch.reservation_id)) {
      gateway_release_session_output(release_session, watch.reservation_id);
    }
  }

  GatewaySession* notification_session = nullptr;
  object_t* notification_target = nullptr;
  if (gateway_session_future_watch_cleanup_target(watch, &notification_session,
                                                  &notification_target) &&
      !gateway_dispatch_future_output_notification(notification_target, watch.reservation_id,
                                                   "released", watch.event_count,
                                                   watch.slot_server_seq)) {
    g_gateway_runtime_counters.future_watch_callback_failures.fetch_add(1,
                                                                        std::memory_order_relaxed);
  }
}
