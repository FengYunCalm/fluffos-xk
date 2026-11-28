#include "base/package_api.h"

#include "base/internal/port.h"

#include "vm/context.h"
#include "vm/frozen_value.h"
#include "vm/object_handle.h"
#include "vm/owner.h"
#include "vm/vm.h"
#include "vm/internal/owner_executor.h"
#include "vm/internal/owner_internal.h"
#include "vm/internal/owner_future_store.h"
#include "vm/internal/owner_runtime_coordinator.h"
#include "vm/internal/owner_runtime_metrics.h"
#include "vm/internal/owner_scheduler_state.h"
#include "vm/internal/owner_service_registry.h"
#include "vm/internal/owner_task_manifest.h"
#include "vm/internal/owner_trace_store.h"
#include "vm/internal/lpc_vm_profile.h"
#include "vm/internal/recompile.h"
#include "vm/internal/apply.h"
#include "compiler/internal/lpc_source_encoding.h"

#include <array>
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstdlib>
#include <cstring>
#include <deque>
#include <functional>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <thread>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace {

void clear_owner_apply_return() {
  vm_apply_return_clear();
}

class OwnerProgramPin {
 public:
  OwnerProgramPin(program_t* program, const char* reason) : program_(program) {
    if (program_) {
      reference_prog(program_, reason);
    }
#ifdef DEBUGMALLOC_EXTENSIONS
    previous_ = active_;
    active_ = this;
#endif
  }

  ~OwnerProgramPin() {
#ifdef DEBUGMALLOC_EXTENSIONS
    active_ = previous_;
#endif
    if (program_) {
      auto* program = program_;
      program_ = nullptr;
      free_prog(&program);
    }
  }

  OwnerProgramPin(const OwnerProgramPin&) = delete;
  OwnerProgramPin& operator=(const OwnerProgramPin&) = delete;

#ifdef DEBUGMALLOC_EXTENSIONS
  static void mark_debug_refs() {
    for (auto* pin = active_; pin; pin = pin->previous_) {
      if (pin->program_) {
        pin->program_->extra_ref++;
      }
    }
  }
#endif

 private:
  program_t* program_{nullptr};
#ifdef DEBUGMALLOC_EXTENSIONS
  // Stack-scoped pins are used only by the main callback adapter.
  inline static OwnerProgramPin* active_ = nullptr;
  OwnerProgramPin* previous_ = nullptr;
#endif
};

class OwnerControlledLpcScope {
 public:
  OwnerControlledLpcScope() : previous_(vm_context().owner.controlled_lpc_active) {
    vm_context().owner.controlled_lpc_active = true;
  }

  ~OwnerControlledLpcScope() {
    vm_context().owner.controlled_lpc_active = previous_;
  }

  OwnerControlledLpcScope(const OwnerControlledLpcScope&) = delete;
  OwnerControlledLpcScope& operator=(const OwnerControlledLpcScope&) = delete;

 private:
  bool previous_;
};



OwnerRuntimeMetrics& owner_runtime_metrics = owner_runtime_metrics_instance();
#define OWNER_RUNTIME_METRIC_ALIAS(name, initial) \
  std::atomic<uint64_t>& name = owner_runtime_metrics.name;
OWNER_RUNTIME_METRIC_FIELDS(OWNER_RUNTIME_METRIC_ALIAS)
#undef OWNER_RUNTIME_METRIC_ALIAS

struct OwnerExecutorCallbackCleanup {
  uint64_t task_id;
  uint64_t sequence;
  uint64_t owner_epoch;
  std::string owner_id;
  std::string task_type;
  std::string task_key;
  std::function<void()> callback;
};

// Package callbacks prepare their cleanup node before leaving the creating
// thread. The intrusive stack is the no-allocation commit path used when a
// worker must hand an LPC-owning cleanup back to main.
std::atomic<VMOwnerCallbackCleanupRecord*> owner_prepared_callback_cleanups{nullptr};
std::deque<OwnerExecutorCallbackCleanup> owner_executor_callback_main_cleanups;
std::vector<object_t*> owner_deferred_target_releases;
OwnerFutureStore& owner_future_store = owner_future_store_instance();
OwnerSchedulerState& owner_scheduler_state = owner_scheduler_state_instance();
OwnerTraceStore& owner_trace_store = owner_trace_store_instance();
std::atomic<VMOwnerFutureTerminalNotifier> owner_future_terminal_notifier{nullptr};
std::mutex& owner_runtime_mutex = owner_runtime_mutex_instance();
std::condition_variable& owner_runtime_cv = owner_runtime_cv_instance();
bool& owner_thread_stopping = owner_thread_stopping_flag();
bool& owner_main_draining = owner_main_draining_flag();
std::vector<std::thread>& owner_threads = owner_threads_instance();

#ifdef DEBUGMALLOC_EXTENSIONS
// The acquired reference outlives this diagnostic-only scope on the main thread.
class OwnerTargetDiagnosticScope {
 public:
  explicit OwnerTargetDiagnosticScope(object_t* object) : object_(object) {
    if (object_) {
      object_->owner_runtime_refs++;
    }
  }
  ~OwnerTargetDiagnosticScope() {
    if (object_) {
      DEBUG_CHECK(!object_->owner_runtime_refs, "Unregistered owner target reference\n");
      object_->owner_runtime_refs--;
    }
  }
  OwnerTargetDiagnosticScope(const OwnerTargetDiagnosticScope&) = delete;
  OwnerTargetDiagnosticScope& operator=(const OwnerTargetDiagnosticScope&) = delete;

 private:
  object_t* object_;
};
#endif

void owner_object_target_add_ref(object_t* object, const char* reason) {
  if (!object) {
    return;
  }
#ifdef DEBUGMALLOC_EXTENSIONS
  object->owner_runtime_refs++;
#endif
  vm_object_store_note_object_ref_mutation();
  add_ref(object, reason);
}

void owner_object_target_free_ref(object_t** object, const char* reason) {
  if (!object || !*object) {
    return;
  }
#ifdef DEBUGMALLOC_EXTENSIONS
  DEBUG_CHECK(!(*object)->owner_runtime_refs, "Unregistered owner target reference\n");
  (*object)->owner_runtime_refs--;
#endif
  vm_object_store_note_object_ref_mutation();
  free_object(object, reason);
}

// Worker-thread reference guard: hands the reference back to the main
// thread via the deferred release queue instead of free_object() directly.
// Worker threads must never mutate plain object_t refcounts themselves.
class OwnerWorkerRefGuard {
 public:
  explicit OwnerWorkerRefGuard(object_t* obj) : object_(obj) {}
  ~OwnerWorkerRefGuard() {
    release();
  }
  OwnerWorkerRefGuard(const OwnerWorkerRefGuard&) = delete;
  OwnerWorkerRefGuard& operator=(const OwnerWorkerRefGuard&) = delete;
  object_t* get() const {
    return object_;
  }
  object_t* release() {
    auto* obj = object_;
    object_ = nullptr;
    if (obj) {
      if (vm_context_is_main_thread()) {
        owner_object_target_free_ref(&obj, "owner worker ref guard");
      } else {
        std::lock_guard<std::mutex> lock(owner_runtime_mutex);
        owner_deferred_target_releases.push_back(obj);
      }
    }
    return obj;
  }

 private:
  object_t* object_{nullptr};
};

uint64_t append_owner_task_trace(uint64_t task_id, uint64_t sequence, const std::string& owner_id,
                                 uint64_t owner_epoch, const std::string& task_type,
                                 const std::string& task_key, const char* state);
uint64_t append_owner_task_trace(const OwnerMailboxTask& task, const char* state);
uint64_t append_owner_task_trace(const OwnerMainTask& task, const char* state);

bool valid_owner_id(const char* owner_id) {
  return owner_id && owner_id[0] != '\0';
}

const char* normalize_owner_id(const char* owner_id) {
  return valid_owner_id(owner_id) ? owner_id : kDefaultOwnerId;
}

bool owner_id_is_default(const char* owner_id) {
  return std::strcmp(normalize_owner_id(owner_id), kDefaultOwnerId) == 0;
}

const char* normalize_task_text(const char* text, const char* fallback) {
  return text && text[0] != '\0' ? text : fallback;
}

template <typename Task>
uint64_t initialize_owner_task_identity(Task& task, const char* owner_id, uint64_t owner_epoch,
                                        const char* task_type, const char* task_key) {
  task.task_id = next_mailbox_task_id.fetch_add(1, std::memory_order_relaxed);
  task.sequence = total_enqueued.fetch_add(1, std::memory_order_relaxed) + 1;
  task.owner_epoch = owner_epoch;
  task.owner_id = normalize_owner_id(owner_id);
  task.task_type = normalize_task_text(task_type, "generic");
  task.task_key = normalize_task_text(task_key, "");
  return task.task_id;
}

uint64_t owner_now_ms() {
  using namespace std::chrono;
  return static_cast<uint64_t>(
      duration_cast<milliseconds>(steady_clock::now().time_since_epoch()).count());
}

uint64_t owner_now_ns() {
  using namespace std::chrono;
  return static_cast<uint64_t>(
      duration_cast<nanoseconds>(steady_clock::now().time_since_epoch()).count());
}

void owner_record_latency(std::atomic<uint64_t>& total, std::atomic<uint64_t>& max,
                          std::atomic<uint64_t>& samples, uint64_t elapsed_ns) {
  total.fetch_add(elapsed_ns, std::memory_order_relaxed);
  samples.fetch_add(1, std::memory_order_relaxed);
  auto current = max.load(std::memory_order_relaxed);
  while (elapsed_ns > current &&
         !max.compare_exchange_weak(current, elapsed_ns, std::memory_order_relaxed,
                                    std::memory_order_relaxed)) {
  }
}

void owner_record_thread_cpu(std::atomic<uint64_t>& total, std::atomic<uint64_t>& unavailable,
                             int64_t started_ns) {
  auto finished_ns = get_current_thread_cpu_time_ns();
  if (started_ns < 0 || finished_ns <= started_ns) {
    unavailable.fetch_add(1, std::memory_order_relaxed);
    return;
  }
  total.fetch_add(static_cast<uint64_t>(finished_ns - started_ns), std::memory_order_relaxed);
}

std::mutex owner_future_notifier_mutex;
std::vector<VMOwnerFutureTerminalNotifier> owner_future_subscribers;

void notify_owner_future_terminal() {
  auto notifier = owner_future_terminal_notifier.load(std::memory_order_acquire);
  if (notifier) {
    notifier();
  }
  std::vector<VMOwnerFutureTerminalNotifier> subscribers;
  {
    std::lock_guard<std::mutex> const lock(owner_future_notifier_mutex);
    subscribers = owner_future_subscribers;
  }
  for (auto* subscriber : subscribers) {
    subscriber();
  }
}

std::string stale_target_error(VMObjectHandleResolveStatus status) {
  return std::string("stale target: ") + vm_object_handle_resolve_status_name(status);
}



bool command_giver_owner_applies(object_t* source, object_t* target) {
  return vm_context().owner.current_owner_id == kDefaultOwnerId &&
         vm_owner_has_explicit_id(command_giver) &&
         (source == command_giver || target == command_giver);
}

const char* effective_source_owner_id(object_t* source, object_t* target) {
  if (!vm_context().owner.current_owner_id.empty() &&
      vm_context().owner.current_owner_id != kDefaultOwnerId) {
    if (owner_id_is_default(vm_owner_id(source))) {
      return vm_owner_id(source);
    }
    return vm_context().owner.current_owner_id.c_str();
  }
  if (command_giver_owner_applies(source, target)) {
    return vm_owner_id(command_giver);
  }
  return vm_owner_id(source);
}

uint64_t effective_source_owner_epoch(object_t* source, object_t* target) {
  if (!vm_context().owner.current_owner_id.empty() &&
      vm_context().owner.current_owner_id != kDefaultOwnerId) {
    if (owner_id_is_default(vm_owner_id(source))) {
      return vm_owner_epoch(source);
    }
    return vm_context().owner.current_owner_epoch;
  }
  if (command_giver_owner_applies(source, target)) {
    return vm_owner_epoch(command_giver);
  }
  return vm_owner_epoch(source);
}

const char* owner_access_policy_mode(const char* operation, bool cross_owner) {
  if (!cross_owner) {
    return "same_owner";
  }
  if (std::strcmp(operation, "environment") == 0 || std::strcmp(operation, "all_inventory") == 0) {
    return "snapshot";
  }
  if (std::strcmp(operation, "call_other") == 0 || std::strcmp(operation, "move_object") == 0 ||
      std::strcmp(operation, "destruct") == 0 || std::strcmp(operation, "present") == 0) {
    return "message";
  }
  return "reject";
}

bool owner_policy_allows_direct_access(const char* policy_mode) {
  return std::strcmp(policy_mode, "same_owner") == 0 || std::strcmp(policy_mode, "snapshot") == 0;
}

void record_owner_access_policy_counter(const char* policy_mode) {
  if (std::strcmp(policy_mode, "snapshot") == 0) {
    total_cross_owner_snapshot_accesses.fetch_add(1, std::memory_order_relaxed);
  } else if (std::strcmp(policy_mode, "message") == 0) {
    total_cross_owner_message_accesses.fetch_add(1, std::memory_order_relaxed);
  } else if (std::strcmp(policy_mode, "reject") == 0) {
    total_cross_owner_rejected_accesses.fetch_add(1, std::memory_order_relaxed);
  }
}

int64_t owner_mailbox_depth(const std::string& owner_id) {
  return owner_scheduler_state.mailbox_depth(owner_id);
}



int64_t owner_main_queue_depth(const std::string& owner_id) {
  return owner_scheduler_state.main_queue_depth(owner_id);
}

int64_t owner_mailbox_active_owners() {
  return owner_scheduler_state.mailbox_active_owners();
}





std::shared_ptr<VMFrozenValue> frozen_compute_result_mapping(const OwnerMailboxTask& task) {
  if (task.compute_result_fields.empty()) {
    return nullptr;
  }

  auto* map = allocate_mapping(static_cast<int>(task.compute_result_fields.size()));
  for (const auto& field : task.compute_result_fields) {
    if (field.key.empty()) {
      continue;
    }
    if (field.is_string) {
      add_mapping_string(map, field.key.c_str(), field.string_value.c_str());
    } else {
      add_mapping_pair(map, field.key.c_str(), static_cast<LPC_INT>(field.number_value));
    }
  }

  svalue_t value{T_MAPPING, 0, {0}};
  value.u.map = map;
  auto frozen = vm_clone_frozen_value(&value);
  free_svalue(&value, "worker compute result mapping");
  return frozen;
}



bool owner_handle_status_destructed(VMObjectHandleResolveStatus status) {
  return status == VMObjectHandleResolveStatus::kObjectDestructed ||
         status == VMObjectHandleResolveStatus::kRecordDestructed;
}

bool owner_handle_status_epoch_mismatch(VMObjectHandleResolveStatus status) {
  return status == VMObjectHandleResolveStatus::kOwnerEpochMismatch ||
         status == VMObjectHandleResolveStatus::kLiveOwnerEpochMismatch;
}

VMObjectHandleResolveResult owner_worker_target_status(const OwnerMailboxTask& task) {
  VMObjectHandleResolveResult result;
  if (!task.has_target_handle || !task.target) {
    return result;
  }
  // Compare only immutable admission data here. A caller that supplies an
  // owner route different from the captured target capability must remain a
  // stale-owner rejection even when that capability itself is current.
  if (task.owner_id != task.target_handle.owner_id) {
    result.status = VMObjectHandleResolveStatus::kOwnerMismatch;
    return result;
  }
  if (task.owner_epoch != task.target_handle.owner_epoch) {
    result.status = VMObjectHandleResolveStatus::kOwnerEpochMismatch;
    return result;
  }
  result = vm_object_handle_resolve_owner_local_status(task.target_handle);
  if (result.status == VMObjectHandleResolveStatus::kCurrent && result.object != task.target) {
    result.object = nullptr;
    result.status = VMObjectHandleResolveStatus::kObjectIdMismatch;
  }
  return result;
}

void apply_owner_task_manifest_v2(OwnerMailboxTask& task) {
  const auto& descriptor = owner_executor_task_descriptor(task);
  task.manifest_version = 2;
  task.manifest_schema = kOwnerTaskManifestSchemaV2;
  task.task_kind = owner_executor_dispatch_kind_name(descriptor.dispatch_kind);
  task.payload_policy = owner_manifest_payload_policy(
      descriptor.dispatch_kind, task.has_target_handle, task.payload != nullptr);
  task.cleanup_policy =
      owner_manifest_cleanup_policy(descriptor.dispatch_kind, task.has_target_handle);
  task.reply_future_policy = owner_manifest_reply_future_policy(descriptor.dispatch_kind);
  task.admission_policy = kOwnerTaskAdmissionPolicyV2;
  task.admission_state = descriptor.rejected ? OwnerAdmissionState::kAcceptedDispatchRejected
                                             : OwnerAdmissionState::kAccepted;
  task.trace_schema = kOwnerExecutorTraceSchemaV2;
  const auto& tick_group = owner_tick_group_for_executor_task(task.task_type.c_str());
  task.tick_group = tick_group.name;
  task.scheduler_priority = tick_group.priority;
  task.scheduler_budget = tick_group.budget;
  task.scheduler_max_queue_depth = tick_group.max_queue_depth;
  task.backpressure_policy = tick_group.backpressure_policy;
}


void release_owner_task_target(OwnerMailboxTask* task) {
  if (task && task->target) {
    auto* target = task->target;
    if (vm_context_is_main_thread()) {
      owner_object_target_free_ref(&target, "owner mailbox task");
    } else {
      std::lock_guard<std::mutex> lock(owner_runtime_mutex);
      owner_deferred_target_releases.push_back(target);
    }
    task->target = nullptr;
  }
}

void release_owner_main_task_target(OwnerMainTask* task) {
  if (task && task->target) {
    auto* target = task->target;
    if (vm_context_is_main_thread()) {
      owner_object_target_free_ref(&target, "owner main task");
    } else {
      std::lock_guard<std::mutex> lock(owner_runtime_mutex);
      owner_deferred_target_releases.push_back(target);
    }
    task->target = nullptr;
  }
}

void release_deferred_owner_targets_on_main() {
  if (!vm_context_is_main_thread()) {
    return;
  }
  std::vector<object_t*> releases;
  {
    std::lock_guard<std::mutex> lock(owner_runtime_mutex);
    releases.swap(owner_deferred_target_releases);
  }
  for (auto* target : releases) {
    if (target) {
      owner_object_target_free_ref(&target, "owner mailbox task deferred release");
    }
  }
}

// Both mailbox tasks and main-queue tasks carry the same cleanup payload, so one
// template serves both instead of two copies that must stay in step.
template <typename Task>
void enqueue_owner_executor_callback_cleanup_locked(Task& task) {
  if (!task.drop_callback) {
    return;
  }

  OwnerExecutorCallbackCleanup cleanup;
  cleanup.task_id = task.task_id;
  cleanup.sequence = task.sequence;
  cleanup.owner_epoch = task.owner_epoch;
  cleanup.owner_id = task.owner_id;
  cleanup.task_type = task.task_type;
  cleanup.task_key = task.task_key;
  cleanup.callback = std::move(task.drop_callback);
  append_owner_task_trace(task, "executor_callback_main_cleanup_queued");
  owner_executor_callback_main_cleanups.push_back(std::move(cleanup));
  owner_executor_callback_main_cleanup_queued.fetch_add(1, std::memory_order_relaxed);
}

void schedule_owner_executor_callback_cleanup_on_main(OwnerMailboxTask& task) {
  std::lock_guard<std::mutex> lock(owner_runtime_mutex);
  enqueue_owner_executor_callback_cleanup_locked(task);
}

struct OwnerTaskAdmissionResult {
  bool accepted{false};
};

OwnerTaskAdmissionResult reject_owner_executor_callback_admission_locked(
    OwnerMailboxTask& task, const char* state, OwnerAdmissionState admission_state, bool dropped) {
  task.admission_state = admission_state;
  append_owner_task_trace(task, state);
  if (dropped) {
    owner_executor_admission_dropped.fetch_add(1, std::memory_order_relaxed);
    owner_executor_callback_dropped.fetch_add(1, std::memory_order_relaxed);
    owner_executor_stale_drop.fetch_add(1, std::memory_order_relaxed);
    enqueue_owner_executor_callback_cleanup_locked(task);
  } else {
    owner_executor_admission_rejected.fetch_add(1, std::memory_order_relaxed);
  }
  return OwnerTaskAdmissionResult{false};
}

OwnerTaskAdmissionResult admit_owner_executor_callback_task_locked(OwnerMailboxTask& task) {
  apply_owner_task_manifest_v2(task);

  const auto* descriptor = find_owner_executor_task_descriptor(task.task_type);
  auto callback_route_allowed =
      descriptor && descriptor->dispatch_kind == OwnerExecutorDispatchKind::ExecutorCallback &&
      !descriptor->rejected &&
      ((descriptor->executor_runnable != 0 && descriptor->executor_safe != 0) ||
       (descriptor->main_required != 0 && descriptor->requires_owner_main_queue != 0));
  if (!callback_route_allowed) {
    return reject_owner_executor_callback_admission_locked(
        task, "executor_callback_admission_rejected",
        OwnerAdmissionState::kRejectedCallbackNotAllowlisted, false);
  }

  if (!task.callback || !task.has_target_handle || !task.target || !task.target_handle.valid ||
      task.owner_id.empty()) {
    return reject_owner_executor_callback_admission_locked(
        task, "executor_callback_admission_dropped",
        OwnerAdmissionState::kDroppedCallbackInvalidTarget, true);
  }

  task.admission_state = OwnerAdmissionState::kAccepted;
  owner_executor_admission_accepted.fetch_add(1, std::memory_order_relaxed);
  append_owner_task_trace(task, "executor_callback_admission_accepted");
  return OwnerTaskAdmissionResult{true};
}

bool owner_executor_callback_main_adapter_required(const OwnerMailboxTask& task) {
  const auto& descriptor = owner_executor_task_descriptor(task);
  return descriptor.dispatch_kind == OwnerExecutorDispatchKind::ExecutorCallback &&
         descriptor.main_required != 0 && descriptor.requires_owner_main_queue != 0;
}

bool enqueue_owner_executor_callback_main_adapter_locked(OwnerMailboxTask& task) {
  if (!task.callback || !task.target) {
    return false;
  }

  OwnerMainTask main_task;
  main_task.task_id = task.task_id;
  main_task.sequence = task.sequence;
  main_task.owner_epoch = task.owner_epoch;
  main_task.owner_id = task.owner_id;
  main_task.task_type = task.task_type;
  main_task.task_key = task.task_key;
  main_task.future_state = task.future_state;
  main_task.future_error = task.future_error;
  main_task.target_object = task.target_object;
  main_task.target = task.target;
  main_task.has_target_handle = task.has_target_handle;
  main_task.target_handle = task.target_handle;
  main_task.main_task_policy = VM_OWNER_MAIN_TASK_IO_ADAPTER;
  main_task.callback = std::move(task.callback);
  main_task.drop_callback = std::move(task.drop_callback);

  append_owner_task_trace(task, "executor_callback_queued");
  append_owner_task_trace(task, "executor_callback_main_adapter_queued");
  append_owner_task_trace(main_task, "main_queued");
  owner_scheduler_state.enqueue_main_task(std::move(main_task));
  owner_main_queued.fetch_add(1, std::memory_order_relaxed);
  owner_main_io_adapter_count.fetch_add(1, std::memory_order_relaxed);

  task.target = nullptr;
  task.has_target_handle = false;
  task.callback = nullptr;
  task.drop_callback = nullptr;
  return true;
}

int drain_owner_executor_callback_cleanups(int limit, uint64_t started_at_ns = 0,
                                           uint64_t wall_budget_ns = 0,
                                           bool* wall_budget_reached = nullptr) {
  if (!vm_context_is_main_thread()) {
    return 0;
  }

  auto budget = limit <= 0 ? kOwnerExecutorTaskBudget : limit;
  int dispatched = 0;

  // First drain records prepared by package-owned requests. Detach and
  // reverse the intrusive LIFO batch before invoking callbacks; no callback
  // can run while the batch is being relinked, and no allocation is needed
  // on the producer (often a worker) path.
  auto* prepared = owner_prepared_callback_cleanups.exchange(nullptr, std::memory_order_acq_rel);
  VMOwnerCallbackCleanupRecord* ordered_prepared = nullptr;
  while (prepared) {
    auto* next = prepared->next;
    prepared->next = ordered_prepared;
    ordered_prepared = prepared;
    prepared = next;
  }
  while (ordered_prepared && dispatched < budget) {
    auto* record = ordered_prepared;
    ordered_prepared = record->next;
    const auto task_id = record->task_id;
    const auto sequence = record->sequence;
    const auto owner_epoch = record->owner_epoch;
    const char* owner_id = record->owner_id;
    const char* task_type = record->task_type;
    const char* task_key = record->task_key;
    auto callback = record->callback;
    auto* callback_context = record->callback_context;
    append_owner_task_trace(task_id, sequence, owner_id ? owner_id : "", owner_epoch,
                            task_type ? task_type : "executor_callback_cleanup",
                            task_key ? task_key : "", "executor_callback_main_cleanup_queued");
    append_owner_task_trace(task_id, sequence, owner_id ? owner_id : "", owner_epoch,
                            task_type ? task_type : "executor_callback_cleanup",
                            task_key ? task_key : "", "executor_callback_main_cleanup_dispatched");
    // The callback may delete the object containing record. Do not touch
    // record after this call.
    if (callback) {
      callback(callback_context);
    }
    owner_prepared_callback_cleanup_depth.fetch_sub(1, std::memory_order_acq_rel);
    owner_executor_callback_main_cleanup_dispatched.fetch_add(1, std::memory_order_relaxed);
    dispatched++;
    if (wall_budget_ns > 0 && started_at_ns > 0 &&
        owner_now_ns() - started_at_ns >= wall_budget_ns) {
      if (wall_budget_reached) {
        *wall_budget_reached = true;
      }
      break;
    }
  }
  if (ordered_prepared) {
    auto* head = owner_prepared_callback_cleanups.load(std::memory_order_relaxed);
    VMOwnerCallbackCleanupRecord* tail = ordered_prepared;
    while (tail->next) {
      tail = tail->next;
    }
    do {
      tail->next = head;
    } while (!owner_prepared_callback_cleanups.compare_exchange_weak(
        head, ordered_prepared, std::memory_order_release, std::memory_order_relaxed));
  }

  while (dispatched < budget) {
    OwnerExecutorCallbackCleanup cleanup;
    {
      std::lock_guard<std::mutex> lock(owner_runtime_mutex);
      if (owner_executor_callback_main_cleanups.empty()) {
        break;
      }
      cleanup = std::move(owner_executor_callback_main_cleanups.front());
      owner_executor_callback_main_cleanups.pop_front();
    }
    append_owner_task_trace(cleanup.task_id, cleanup.sequence, cleanup.owner_id,
                            cleanup.owner_epoch, cleanup.task_type, cleanup.task_key,
                            "executor_callback_main_cleanup_dispatched");
    if (cleanup.callback) {
      cleanup.callback();
    }
    owner_executor_callback_main_cleanup_dispatched.fetch_add(1, std::memory_order_relaxed);
    dispatched++;
    if (wall_budget_ns > 0 && started_at_ns > 0 &&
        owner_now_ns() - started_at_ns >= wall_budget_ns) {
      if (wall_budget_reached) {
        *wall_budget_reached = true;
      }
      break;
    }
  }
  return dispatched;
}

void record_owner_mailbox_task_drained(const OwnerMailboxTask& task) {
  if (task.task_type == "owner_message") {
    vm_object_store_remove_message(task.owner_id.c_str(), task.task_id);
  }
}

int64_t owner_executor_runnable_queue_depth(const std::string& owner_id);
int64_t owner_executor_safe_queue_depth(const std::string& owner_id);
int64_t owner_main_required_queue_depth(const std::string& owner_id);

mapping_t* owner_access_trace_mapping(const OwnerAccessTrace& trace) {
  auto policy_mode = owner_access_policy_mode(trace.operation.c_str(), trace.cross_owner);
  auto* map = allocate_mapping(16);
  add_mapping_pair(map, "access_id", static_cast<LPC_INT>(trace.access_id));
  add_mapping_string(map, "trace_model", "cross_owner_access_policy_event");
  add_mapping_pair(map, "sequence", static_cast<LPC_INT>(trace.sequence));
  add_mapping_pair(map, "source_owner_epoch", static_cast<LPC_INT>(trace.source_owner_epoch));
  add_mapping_pair(map, "target_owner_epoch", static_cast<LPC_INT>(trace.target_owner_epoch));
  add_mapping_pair(map, "cross_owner", trace.cross_owner ? 1 : 0);
  add_mapping_string(map, "source_owner_id", trace.source_owner_id.c_str());
  add_mapping_string(map, "target_owner_id", trace.target_owner_id.c_str());
  add_mapping_string(map, "source_object", trace.source_object.c_str());
  add_mapping_string(map, "target_object", trace.target_object.c_str());
  add_mapping_string(map, "operation", trace.operation.c_str());
  add_mapping_string(map, "access_mode", policy_mode);
  add_mapping_pair(map, "snapshot_only", std::strcmp(policy_mode, "snapshot") == 0 ? 1 : 0);
  add_mapping_pair(map, "message_only_cross_owner",
                   std::strcmp(policy_mode, "message") == 0 ? 1 : 0);
  add_mapping_pair(map, "rejected_by_default", std::strcmp(policy_mode, "reject") == 0 ? 1 : 0);
  add_mapping_pair(map, "direct_cross_owner_write", 0);
  return map;
}

mapping_t* owner_message_trace_mapping(const OwnerMessageTrace& trace) {
  auto pending = trace.state == "message_submitted" || trace.state == "pending";
  auto completed = trace.state == "completed";
  auto failed = trace.state == "failed";
  auto target_handle_current = !trace.has_target_handle || trace.target_handle_status == "current";
  auto* map = allocate_mapping(27);
  add_mapping_pair(map, "message_id", static_cast<LPC_INT>(trace.message_id));
  add_mapping_string(map, "trace_model", "owner_message_lifecycle_event");
  add_mapping_pair(map, "sequence", static_cast<LPC_INT>(trace.sequence));
  add_mapping_pair(map, "target_task_id", static_cast<LPC_INT>(trace.target_task_id));
  add_mapping_string(map, "source_owner_id", trace.source_owner_id.c_str());
  add_mapping_string(map, "target_owner_id", trace.target_owner_id.c_str());
  add_mapping_string(map, "message_type", trace.message_type.c_str());
  add_mapping_string(map, "payload_key", trace.payload_key.c_str());
  add_mapping_string(map, "state", trace.state.c_str());
  add_mapping_string(map, "route", trace.route.c_str());
  add_mapping_string(map, "result_key", trace.result_key.c_str());
  add_mapping_string(map, "error", trace.error.c_str());
  add_mapping_pair(map, "pending", pending ? 1 : 0);
  add_mapping_pair(map, "completed", completed ? 1 : 0);
  add_mapping_pair(map, "failed", failed ? 1 : 0);
  add_mapping_pair(map, "terminal", (completed || failed) ? 1 : 0);
  add_mapping_pair(map, "direct_cross_owner_write", 0);
  add_mapping_pair(map, "payload_frozen", 1);
  add_mapping_pair(map, "frozen_result", trace.frozen_result ? 1 : 0);
  add_mapping_pair(map, "has_target_handle", trace.has_target_handle ? 1 : 0);
  add_mapping_pair(map, "target_handle_current", target_handle_current ? 1 : 0);
  add_mapping_string(map, "target_handle_status", trace.target_handle_status.c_str());
  add_mapping_pair(map, "requires_owner_mailbox", trace.requires_owner_mailbox ? 1 : 0);
  add_mapping_pair(map, "requires_owner_main_queue", trace.requires_owner_main_queue ? 1 : 0);
  add_mapping_pair(map, "main_required", trace.requires_owner_main_queue ? 1 : 0);
  add_mapping_pair(map, "queued_on_main", trace.queued_on_main ? 1 : 0);
  add_mapping_pair(map, "message_only_cross_owner", 1);
  return map;
}

mapping_t* owner_commit_trace_mapping(const OwnerCommitTrace& trace) {
  auto* map = allocate_mapping(10);
  add_mapping_pair(map, "commit_id", static_cast<LPC_INT>(trace.commit_id));
  add_mapping_string(map, "trace_model", "owner_commit_boundary_event");
  add_mapping_pair(map, "sequence", static_cast<LPC_INT>(trace.sequence));
  add_mapping_pair(map, "message_id", static_cast<LPC_INT>(trace.message_id));
  add_mapping_pair(map, "direct_write", trace.direct_write ? 1 : 0);
  add_mapping_string(map, "source_owner_id", trace.source_owner_id.c_str());
  add_mapping_string(map, "target_owner_id", trace.target_owner_id.c_str());
  add_mapping_string(map, "operation", trace.operation.c_str());
  add_mapping_string(map, "state", trace.state.c_str());
  add_mapping_pair(map, "commit_boundary_only", 1);
  return map;
}

OwnerCommitTrace build_owner_commit_trace(const char* source_owner_id, const char* target_owner_id,
                                          const char* operation, uint64_t message_id,
                                          const char* state) {
  OwnerCommitTrace trace;
  trace.message_id = message_id;
  trace.direct_write = false;
  trace.source_owner_id = normalize_owner_id(source_owner_id);
  trace.target_owner_id = normalize_owner_id(target_owner_id);
  trace.operation = normalize_task_text(operation, "commit");
  trace.state = normalize_task_text(state, "commit_guarded");
  return trace;
}

mapping_t* owner_executor_trace_mapping(const OwnerExecutorTrace& trace) {
  auto* map = allocate_mapping(18);
  add_mapping_pair(map, "trace_id", static_cast<LPC_INT>(trace.trace_id));
  add_mapping_pair(map, "sequence", static_cast<LPC_INT>(trace.sequence));
  add_mapping_string(map, "trace_model", "owner_executor_scheduler_event");
  add_mapping_string(map, "trace_schema", kOwnerExecutorTraceSchemaV2);
  add_mapping_string(map, "owner_task_manifest_schema", kOwnerTaskManifestSchemaV2);
  add_mapping_string(map, "admission_policy", kOwnerTaskAdmissionPolicyV2);
  add_mapping_string(map, "executor_contract_version", kOwnerExecutorContractVersion);
  add_mapping_string(map, "executor_model", "owner_executor");
  add_mapping_string(map, "executor_dispatch_model", "descriptor_manifest");
  add_mapping_string(map, "owner_id", trace.owner_id.c_str());
  add_mapping_string(map, "event", trace.event.c_str());
  add_mapping_pair(map, "backlog", trace.backlog);
  add_mapping_pair(map, "runnable_backlog", trace.runnable_backlog);
  add_mapping_pair(map, "safe_backlog", trace.safe_backlog);
  add_mapping_pair(map, "main_required_backlog", trace.main_required_backlog);
  add_mapping_pair(map, "runnable_owners", trace.runnable_owners);
  add_mapping_pair(map, "claimed_owners", trace.claimed_owners);
  add_mapping_pair(map, "active_claims", trace.active_claims);
  return map;
}

uint64_t append_owner_task_trace(uint64_t task_id, uint64_t sequence, const std::string& owner_id,
                                 uint64_t owner_epoch, const std::string& task_type,
                                 const std::string& task_key, const char* state) {
  OwnerTaskTrace trace;
  trace.task_id = task_id;
  trace.sequence = sequence;
  trace.owner_epoch = owner_epoch;
  trace.owner_id = owner_id;
  trace.task_type = task_type;
  trace.task_key = task_key;
  trace.state = normalize_task_text(state, "observed");
  return owner_trace_store.append_task(std::move(trace));
}

uint64_t append_owner_task_trace(const OwnerMailboxTask& task, const char* state) {
  OwnerTaskTrace trace;
  trace.task_id = task.task_id;
  trace.sequence = task.sequence;
  trace.owner_epoch = task.owner_epoch;
  trace.manifest_version = task.manifest_version;
  trace.deadline_ms = task.deadline_ms;
  trace.target_handle = task.target_handle;
  trace.payload = task.payload;
  trace.owner_id = task.owner_id;
  trace.task_type = task.task_type;
  trace.task_key = task.task_key;
  trace.state = normalize_task_text(state, "observed");
  trace.target_object =
      task.target_object.empty() ? owner_object_name(task.target) : task.target_object;
  trace.manifest_schema = task.manifest_schema;
  trace.task_kind = task.task_kind;
  trace.payload_policy = task.payload_policy;
  trace.cleanup_policy = task.cleanup_policy;
  trace.reply_future_policy = task.reply_future_policy;
  trace.admission_policy = task.admission_policy;
  trace.admission_state = task.admission_state;
  trace.trace_schema = task.trace_schema;
  trace.tick_group = task.tick_group;
  trace.scheduler_priority = task.scheduler_priority;
  trace.scheduler_budget = task.scheduler_budget;
  trace.scheduler_max_queue_depth = task.scheduler_max_queue_depth;
  trace.backpressure_policy = task.backpressure_policy;
  trace.has_target_handle = task.has_target_handle;
  return owner_trace_store.append_task(std::move(trace));
}

const char* owner_main_task_policy_name(VMOwnerMainTaskPolicy policy) {
  switch (policy) {
    case VM_OWNER_MAIN_TASK_EXPLICIT_FALLBACK:
      return "explicit_fallback";
    case VM_OWNER_MAIN_TASK_OFF_MODE_FALLBACK:
      return "off_mode_fallback";
    case VM_OWNER_MAIN_TASK_IO_ADAPTER:
      return "io_adapter";
    case VM_OWNER_MAIN_TASK_CLEANUP_ADAPTER:
      return "cleanup_adapter";
    case VM_OWNER_MAIN_TASK_NORMAL_PATH_FALLBACK:
      return "normal_path_fallback";
  }
  return "explicit_fallback";
}

uint64_t append_owner_task_trace(const OwnerMainTask& task, const char* state) {
  OwnerTaskTrace trace;
  trace.task_id = task.task_id;
  trace.sequence = task.sequence;
  trace.owner_epoch = task.owner_epoch;
  trace.target_handle = task.target_handle;
  trace.payload = task.payload;
  trace.owner_id = task.owner_id;
  trace.task_type = task.task_type;
  trace.task_key = task.task_key;
  trace.state = normalize_task_text(state, "observed");
  trace.target_object =
      task.target_object.empty() ? owner_object_name(task.target) : task.target_object;
  trace.payload_key = task.payload_key;
  trace.command_text_snapshot = task.command_text_snapshot;
  trace.command_text_snapshot_ready = task.command_text_snapshot_ready;
  trace.command_consume_model = task.command_consume_model;
  trace.command_consume_blocker = task.command_consume_blocker;
  trace.command_consume_snapshot_ready = task.command_consume_snapshot_ready;
  trace.command_consume_executor_ready = task.command_consume_executor_ready;
  trace.execution_frame_model = task.execution_frame_model;
  trace.execution_frame_policy = task.execution_frame_policy;
  trace.execution_frame_restore_policy = task.execution_frame_restore_policy;
  trace.execution_frame_restore_blocker = task.execution_frame_restore_blocker;
  trace.execution_frame_requires_current_interactive =
      task.execution_frame_requires_current_interactive;
  trace.execution_frame_requires_command_giver = task.execution_frame_requires_command_giver;
  trace.execution_frame_executor_ready = task.execution_frame_executor_ready;
  trace.execution_frame_restore_ready = task.execution_frame_restore_ready;
  trace.main_task_policy = owner_main_task_policy_name(task.main_task_policy);
  trace.has_target_handle = task.has_target_handle;
  const auto& descriptor = owner_executor_task_descriptor(task);
  if (descriptor.dispatch_kind == OwnerExecutorDispatchKind::ExecutorCallback) {
    trace.manifest_version = 2;
    trace.manifest_schema = kOwnerTaskManifestSchemaV2;
    trace.task_kind = owner_executor_dispatch_kind_name(descriptor.dispatch_kind);
    trace.payload_policy = owner_manifest_payload_policy(
        descriptor.dispatch_kind, task.has_target_handle, task.payload != nullptr);
    trace.cleanup_policy =
        owner_manifest_cleanup_policy(descriptor.dispatch_kind, task.has_target_handle);
    trace.reply_future_policy = owner_manifest_reply_future_policy(descriptor.dispatch_kind);
    trace.admission_policy = kOwnerTaskAdmissionPolicyV2;
    trace.admission_state = descriptor.rejected ? OwnerAdmissionState::kAcceptedDispatchRejected
                                                : OwnerAdmissionState::kAccepted;
    trace.trace_schema = kOwnerExecutorTraceSchemaV2;
    const auto& tick_group = owner_tick_group_for_executor_task(task.task_type.c_str());
    trace.tick_group = tick_group.name;
    trace.scheduler_priority = tick_group.priority;
    trace.scheduler_budget = tick_group.budget;
    trace.scheduler_max_queue_depth = tick_group.max_queue_depth;
    trace.backpressure_policy = tick_group.backpressure_policy;
  }
  return owner_trace_store.append_task(std::move(trace));
}

uint64_t append_owner_task_trace_threadsafe(const OwnerMailboxTask& task, const char* state) {
  return append_owner_task_trace(task, state);
}

uint64_t append_owner_executor_trace_locked(const std::string& owner_id, const char* event) {
  OwnerExecutorTrace trace;
  trace.owner_id = owner_id;
  trace.event = normalize_task_text(event, "observed");
  trace.backlog = owner_mailbox_depth(owner_id);
  trace.runnable_backlog = owner_executor_runnable_queue_depth(owner_id);
  trace.safe_backlog = owner_executor_safe_queue_depth(owner_id);
  trace.main_required_backlog = owner_main_required_queue_depth(owner_id);
  trace.runnable_owners = owner_runnable_owner_count();
  trace.claimed_owners = owner_scheduler_state.active_owner_count();
  trace.active_claims = owner_scheduler_state.active_claim_count();
  return owner_trace_store.append_executor(std::move(trace));
}

mapping_t* owner_future_mapping(const OwnerFutureRecord& record) {
  auto target_status = record.has_target_handle
                           ? vm_object_handle_resolve_status(record.target_handle).status
                           : VMObjectHandleResolveStatus::kCurrent;
  auto* map = allocate_mapping(29);
  add_mapping_pair(map, "success", 1);
  add_mapping_pair(map, "future_id", static_cast<LPC_INT>(record.future_id));
  add_mapping_pair(map, "target_task_id", static_cast<LPC_INT>(record.target_task_id));
  add_mapping_string(map, "source_owner_id", record.source_owner_id.c_str());
  add_mapping_string(map, "target_owner_id", record.target_owner_id.c_str());
  add_mapping_string(map, "message_type", record.message_type.c_str());
  add_mapping_string(map, "payload_key", record.payload_key.c_str());
  add_mapping_string(map, "state", owner_future_state_name(record.state));
  add_mapping_string(map, "result_key", record.result_key.c_str());
  add_mapping_string(map, "error", record.error.c_str());
  add_mapping_pair(map, "requires_owner_message_completion",
                   record.state == OwnerFutureState::kPending ? 1 : 0);
  add_mapping_pair(map, "direct_cross_owner_write", 0);
  add_mapping_pair(map, "payload_frozen", 1);
  add_mapping_pair(map, "frozen_result", record.result || record.native_string_result ? 1 : 0);
  add_mapping_pair(map, "created_at_ms", static_cast<LPC_INT>(record.created_at_ms));
  add_mapping_pair(map, "deadline_ms", static_cast<LPC_INT>(record.deadline_ms));
  add_mapping_pair(map, "terminal_at_ns", static_cast<LPC_INT>(record.terminal_at_ns));
  add_mapping_pair(map, "cancelled", record.cancelled ? 1 : 0);
  add_mapping_pair(map, "timed_out", record.timed_out ? 1 : 0);
  add_mapping_pair(map, "terminal_cleanup_required", record.terminal_cleanup_required ? 1 : 0);
  add_mapping_string(map, "future_policy", "owner_future_timeout_cancel_v2");
  add_mapping_pair(map, "has_target_handle", record.has_target_handle ? 1 : 0);
  add_mapping_pair(map, "target_handle_current",
                   target_status == VMObjectHandleResolveStatus::kCurrent ? 1 : 0);
  add_mapping_string(map, "target_handle_status",
                     vm_object_handle_resolve_status_name(target_status));
  add_mapping_pair(map, "target_object_id", static_cast<LPC_INT>(record.target_handle.object_id));
  add_mapping_string(map, "target_object_path", record.target_handle.object_path.c_str());
  add_mapping_pair(map, "target_owner_epoch",
                   static_cast<LPC_INT>(record.target_handle.owner_epoch));
  if (record.result) {
    add_mapping_svalue(map, "result", &record.result->value);
  }
  return map;
}

bool owner_message_target_current(const OwnerMailboxTask& task) {
  return !task.has_target_handle || vm_object_handle_resolve_status(task.target_handle).status ==
                                        VMObjectHandleResolveStatus::kCurrent;
}

void update_owner_message_trace_state_for_task_locked(
    uint64_t target_task_id, const char* state, const char* result_key, const char* error,
    bool frozen_result, VMObjectHandleResolveStatus target_handle_status);

void complete_owner_future_locked(uint64_t future_id, const char* state, const char* result_key,
                                  const char* error,
                                  std::shared_ptr<VMFrozenValue> result = nullptr) {
  auto completion =
      owner_future_store.complete(future_id, state, result_key, error, std::move(result));
  if (!completion) {
    return;
  }
  update_owner_message_trace_state_for_task_locked(
      completion->record.target_task_id, owner_future_state_name(completion->record.state),
      completion->record.result_key.c_str(), completion->record.error.c_str(),
      completion->completed_with_frozen_result, completion->target_status);
  notify_owner_future_terminal();
}

void update_owner_message_trace_state_for_task_locked(
    uint64_t target_task_id, const char* state, const char* result_key, const char* error,
    bool frozen_result, VMObjectHandleResolveStatus target_handle_status) {
  owner_trace_store.update_message_state_for_task(target_task_id, state, result_key, error,
                                                  frozen_result, target_handle_status);
}

void complete_owner_future_for_task_locked(uint64_t target_task_id, const char* state,
                                           const char* result_key, const char* error,
                                           std::shared_ptr<VMFrozenValue> result = nullptr) {
  auto completion = owner_future_store.complete_for_task(target_task_id, state, result_key, error,
                                                         std::move(result));
  if (!completion) {
    return;
  }
  update_owner_message_trace_state_for_task_locked(
      target_task_id, owner_future_state_name(completion->record.state),
      completion->record.result_key.c_str(), completion->record.error.c_str(),
      completion->completed_with_frozen_result, completion->target_status);
  notify_owner_future_terminal();
}

void complete_owner_future_for_task_threadsafe(uint64_t target_task_id, const char* state,
                                               const char* result_key, const char* error,
                                               std::shared_ptr<VMFrozenValue> result = nullptr) {
  complete_owner_future_for_task_locked(target_task_id, state, result_key, error,
                                        std::move(result));
}

void complete_owner_future_string_for_task_threadsafe(uint64_t target_task_id,
                                                      const char* result_key, std::string result) {
  auto completion =
      owner_future_store.complete_string_for_task(target_task_id, result_key, std::move(result));
  if (!completion) {
    return;
  }
  update_owner_message_trace_state_for_task_locked(
      target_task_id, owner_future_state_name(completion->record.state),
      completion->record.result_key.c_str(), completion->record.error.c_str(),
      completion->completed_with_frozen_result, completion->target_status);
  notify_owner_future_terminal();
}

mapping_t* mark_owner_future_failed_terminal(uint64_t future_id, const char* reason, bool cancelled,
                                             bool timed_out) {
  auto result = owner_future_store.fail_terminal(future_id, reason, cancelled, timed_out);
  if (!result.found) {
    auto* map = allocate_mapping(11);
    add_mapping_pair(map, "success", 0);
    add_mapping_pair(map, "future_id", static_cast<LPC_INT>(future_id));
    add_mapping_string(map, "state", "unknown");
    add_mapping_string(map, "error", "unknown future");
    add_mapping_pair(map, "cancelled", cancelled ? 1 : 0);
    add_mapping_pair(map, "timed_out", timed_out ? 1 : 0);
    add_mapping_pair(map, "requires_owner_message_completion", 0);
    add_mapping_pair(map, "direct_cross_owner_write", 0);
    add_mapping_pair(map, "terminal_cleanup_required", 0);
    add_mapping_pair(map, "terminal_changed", 0);
    add_mapping_string(map, "future_policy", "owner_future_timeout_cancel_v2");
    return map;
  }

  if (result.changed) {
    update_owner_message_trace_state_for_task_locked(
        result.record.target_task_id, owner_future_state_name(result.record.state),
        result.record.result_key.c_str(), result.record.error.c_str(), false, result.target_status);
    if (cancelled) {
      owner_executor_future_cancelled.fetch_add(1, std::memory_order_relaxed);
    }
    if (timed_out) {
      owner_executor_future_timeout.fetch_add(1, std::memory_order_relaxed);
    }
    notify_owner_future_terminal();
  }
  auto* map = owner_future_mapping(result.record);
  add_mapping_pair(map, "terminal_changed", result.changed ? 1 : 0);
  return map;
}

void complete_owner_message_task_locked(const OwnerMailboxTask& task) {
  if (owner_message_target_current(task)) {
    complete_owner_future_for_task_locked(task.task_id, "completed", task.task_key.c_str(), "");
  } else {
    complete_owner_future_for_task_locked(task.task_id, "failed", "", "stale target");
  }
}

void complete_owner_message_task_threadsafe(const OwnerMailboxTask& task, const char* state,
                                            const char* result_key, const char* error,
                                            std::shared_ptr<VMFrozenValue> result = nullptr) {
  complete_owner_future_for_task_locked(task.task_id, state, result_key, error, std::move(result));
}

void complete_owner_main_message_task_threadsafe(const OwnerMainTask& task, const char* state,
                                                 const char* result_key, const char* error,
                                                 std::shared_ptr<VMFrozenValue> result = nullptr) {
  complete_owner_future_for_task_locked(task.task_id, state, result_key, error, std::move(result));
  vm_object_store_remove_message(task.owner_id.c_str(), task.task_id);
}

void dispatch_owner_main_message(const OwnerMainTask& task) {
  if (!task.has_target_handle) {
    complete_owner_main_message_task_threadsafe(task, "failed", "", "missing target handle");
    return;
  }

  auto target_status = vm_object_handle_resolve_status(task.target_handle);
  if (target_status.status != VMObjectHandleResolveStatus::kCurrent) {
    auto error = stale_target_error(target_status.status);
    complete_owner_main_message_task_threadsafe(task, "failed", "", error.c_str());
    return;
  }

  // Acquire an owning reference: the object-store lock is released after
  // resolve, so the raw pointer must not be used without a reference.
  VMObjectRefGuard target_guard(vm_object_handle_acquire(task.target_handle));
#ifdef DEBUGMALLOC_EXTENSIONS
  OwnerTargetDiagnosticScope target_diagnostic_scope(target_guard.get());
#endif
  auto* target = target_guard.get();
  if (!target || (target->flags & O_DESTRUCTED) ||
      !vm_owner_epoch_matches(target, task.owner_id.c_str(), task.owner_epoch)) {
    complete_owner_main_message_task_threadsafe(task, "failed", "", "stale target");
    return;
  }

  set_eval(max_eval_cost);
  int num_args = 0;
  if (task.payload) {
    push_svalue(&task.payload->value);
    num_args = 1;
  }
  auto* result = safe_apply(task.task_key.c_str(), target, num_args, ORIGIN_DRIVER);
  if (!result) {
    clear_owner_apply_return();
    complete_owner_main_message_task_threadsafe(task, "failed", "", "lpc call failed");
    return;
  }
  auto frozen_result = vm_clone_frozen_value(result);
  clear_owner_apply_return();
  if (!frozen_result) {
    complete_owner_main_message_task_threadsafe(task, "failed", "",
                                                "owner async result must be frozen data");
    return;
  }
  complete_owner_main_message_task_threadsafe(task, "completed", task.task_key.c_str(), "",
                                              std::move(frozen_result));
}

void dispatch_owner_message_in_current_context(const OwnerMailboxTask& task) {
  auto dispatch_started_ns = owner_now_ns();
  if (task.has_target_handle && task.enqueued_at_ns > 0 &&
      dispatch_started_ns >= task.enqueued_at_ns) {
    owner_record_latency(owner_async_queue_wait_ns_total, owner_async_queue_wait_ns_max,
                         owner_async_queue_wait_samples, dispatch_started_ns - task.enqueued_at_ns);
  }
  if (!task.has_target_handle) {
    complete_owner_message_task_locked(task);
    return;
  }
  // Worker validity comes only from the object-store lifecycle record. The
  // live object owner string and flags are main-thread mutable and must not be
  // read directly here while an owner migration or destruct is publishing.
  auto target_status = owner_worker_target_status(task);
  if (target_status.status != VMObjectHandleResolveStatus::kCurrent) {
    auto error = stale_target_error(target_status.status);
    complete_owner_message_task_threadsafe(task, "failed", "", error.c_str());
    return;
  }
  // The target reference was acquired on the main thread during admission
  // (one object-store lock domain, no TOCTOU) and handed to the worker via
  // task.target. The worker only consumes the already-held reference and
  // never mutates plain object_t refcounts; release happens through
  // release_owner_task_target() (deferred to the main thread).
  auto* target = target_status.object;

  VMOwnerScope owner_scope(vm_context(), task.owner_id.c_str(), task.owner_epoch);
  VMExecutionState execution;
  execution.current_object = target;
  execution.current_prog = target->prog;
  VMExecutionScope execution_scope(vm_context(), execution);
  OwnerControlledLpcScope controlled_lpc_scope;
  set_eval(max_eval_cost);
  int num_args = 0;
  if (task.payload) {
    push_svalue(&task.payload->value);
    num_args = 1;
  }
  auto lpc_started_ns = owner_now_ns();
  auto lpc_cpu_started_ns = get_current_thread_cpu_time_ns();
  auto* result = safe_apply(task.task_key.c_str(), target, num_args, ORIGIN_DRIVER);
  owner_record_thread_cpu(owner_async_lpc_execute_thread_cpu_ns_total,
                          owner_async_lpc_execute_thread_cpu_unavailable, lpc_cpu_started_ns);
  owner_record_latency(owner_async_lpc_execute_ns_total, owner_async_lpc_execute_ns_max,
                       owner_async_lpc_execute_samples, owner_now_ns() - lpc_started_ns);
  auto completion_started_ns = owner_now_ns();
  auto completion_cpu_started_ns = get_current_thread_cpu_time_ns();
  if (!result) {
    clear_owner_apply_return();
    complete_owner_message_task_threadsafe(task, "failed", "", "lpc call failed");
    owner_record_thread_cpu(owner_async_result_completion_thread_cpu_ns_total,
                            owner_async_result_completion_thread_cpu_unavailable,
                            completion_cpu_started_ns);
    owner_record_latency(
        owner_async_result_completion_ns_total, owner_async_result_completion_ns_max,
        owner_async_result_completion_samples, owner_now_ns() - completion_started_ns);
    return;
  }
  auto frozen_result = vm_clone_frozen_value(result);
  clear_owner_apply_return();
  if (!frozen_result) {
    complete_owner_message_task_threadsafe(task, "failed", "",
                                           "owner async result must be frozen data");
    owner_record_thread_cpu(owner_async_result_completion_thread_cpu_ns_total,
                            owner_async_result_completion_thread_cpu_unavailable,
                            completion_cpu_started_ns);
    owner_record_latency(
        owner_async_result_completion_ns_total, owner_async_result_completion_ns_max,
        owner_async_result_completion_samples, owner_now_ns() - completion_started_ns);
    return;
  }
  complete_owner_message_task_threadsafe(task, "completed", task.task_key.c_str(), "",
                                         std::move(frozen_result));
  owner_record_thread_cpu(owner_async_result_completion_thread_cpu_ns_total,
                          owner_async_result_completion_thread_cpu_unavailable,
                          completion_cpu_started_ns);
  owner_record_latency(owner_async_result_completion_ns_total, owner_async_result_completion_ns_max,
                       owner_async_result_completion_samples,
                       owner_now_ns() - completion_started_ns);
}

void complete_owner_compute_result_task_locked(const OwnerMailboxTask& task) {
  auto target_task_id = task.future_target_task_id == 0 ? task.task_id : task.future_target_task_id;
  auto failed = task.future_state == "failed";
  if (failed) {
    complete_owner_future_for_task_locked(target_task_id, "failed", "", task.future_error.c_str());
    return;
  }

  auto result = frozen_compute_result_mapping(task);
  if (!result) {
    complete_owner_future_for_task_locked(target_task_id, "failed", "",
                                          "worker compute result must contain frozen data");
    return;
  }
  complete_owner_future_for_task_locked(target_task_id, "completed", task.task_key.c_str(), "",
                                        std::move(result));
}




int64_t owner_executor_runnable_queue_depth(const std::string& owner_id) {
  return owner_scheduler_state.mailbox_depth_if(owner_id, owner_task_executor_runnable);
}

int64_t owner_executor_safe_queue_depth(const std::string& owner_id) {
  return owner_scheduler_state.mailbox_depth_if(owner_id, owner_task_executor_safe);
}

int64_t owner_main_required_queue_depth(const std::string& owner_id) {
  return owner_scheduler_state.mailbox_depth_if(owner_id, owner_task_requires_main_drain);
}

void record_owner_executor_budget_yield_locked(const std::string& owner_id) {
  owner_executor_budget_yields.fetch_add(1, std::memory_order_relaxed);
  owner_executor_last_budget_yield_owner = owner_id;
  owner_executor_last_budget_yield_backlog = owner_mailbox_depth(owner_id);
  owner_executor_last_budget_yield_safe_backlog = owner_executor_safe_queue_depth(owner_id);
  append_owner_executor_trace_locked(owner_id, "budget_yield");
}








void store_max_atomic(std::atomic<uint64_t>& target, uint64_t value) {
  auto current = target.load(std::memory_order_relaxed);
  while (value > current && !target.compare_exchange_weak(current, value, std::memory_order_relaxed,
                                                          std::memory_order_relaxed)) {
  }
}

bool enqueue_owner_task_locked(OwnerMailboxTask& task, const std::string& owner_id,
                               bool* notify_owner_thread, bool admission_recorded = false) {
  // E3 P1 quiescence gate: while CLOSING/FROZEN (recompile_object() in
  // flight), new owner submissions are stably rejected. The gate lives at
  // the central enqueue so every public submit path converges here.
  if (owner_runtime_coordinator().recompile_state() != OwnerRecompileState::kOpen) {
    // Quiescence rejection (E3 P1): distinct from the pre-existing
    // owner_executor_admission_rejected counter, which counts backpressure
    // and manifest rejections. Both are observable in runtime status.
    owner_runtime_coordinator().note_admission_rejected_locked();
    if (task.drop_callback) {
      enqueue_owner_executor_callback_cleanup_locked(task);
    }
    return false;
  }
  if (task.manifest_version == 0 || task.admission_policy.empty()) {
    apply_owner_task_manifest_v2(task);
  }
  if (owner_scheduler_state.mailbox_depth(owner_id) >= kOwnerSchedulerMaxOwnerQueueDepth) {
    task.admission_state = OwnerAdmissionState::kRejectedBackpressure;
    append_owner_task_trace(task, "backpressure_rejected");
    owner_executor_backpressure_rejected.fetch_add(1, std::memory_order_relaxed);
    if (task.drop_callback) {
      owner_executor_admission_dropped.fetch_add(1, std::memory_order_relaxed);
      owner_executor_callback_dropped.fetch_add(1, std::memory_order_relaxed);
      enqueue_owner_executor_callback_cleanup_locked(task);
    } else {
      owner_executor_admission_rejected.fetch_add(1, std::memory_order_relaxed);
    }
    return false;
  }
  if (!admission_recorded) {
    owner_executor_admission_accepted.fetch_add(1, std::memory_order_relaxed);
  }
  append_owner_task_trace(task, "queued");
  auto task_requires_main = owner_task_requires_main_drain(task);
  task.enqueued_at_ns = owner_now_ns();
  if (owner_scheduler_state.enqueue_owner_task(std::move(task), owner_id, task_requires_main,
                                               owner_task_executor_runnable)) {
    *notify_owner_thread = true;
  }
  return true;
}

void finish_active_main_owner_task(const std::string& owner_id) {
  std::lock_guard<std::mutex> lock(owner_runtime_mutex);
  if (owner_scheduler_state.release_active_main_owner(owner_id)) {
    owner_main_owner_releases.fetch_add(1, std::memory_order_relaxed);
  }
}

void finish_active_owner_task(const std::string& owner_id) {
  bool notify_owner_thread = false;
  {
    std::lock_guard<std::mutex> lock(owner_runtime_mutex);
    auto release =
        owner_scheduler_state.release_active_owner(owner_id, owner_task_executor_runnable);
    if (release.released) {
      owner_executor_owner_releases.fetch_add(1, std::memory_order_relaxed);
    }
    notify_owner_thread = release.should_notify;
    if (release.released) {
      append_owner_executor_trace_locked(owner_id, "owner_released");
    }
  }
  if (notify_owner_thread) {
    owner_runtime_cv.notify_one();
  }
}

bool pop_next_schedulable_task(OwnerMailboxTask* out, bool claim_owner) {
  auto result = owner_scheduler_state.pop_next_schedulable_task(out, claim_owner,
                                                                owner_task_executor_runnable);
  if (result.skipped_non_runnable > 0) {
    owner_executor_main_required_skipped.fetch_add(
        static_cast<uint64_t>(result.skipped_non_runnable), std::memory_order_relaxed);
  }
  if (!result.found) {
    return false;
  }
  if (claim_owner) {
    if (result.claim_conflict) {
      owner_executor_same_owner_claim_conflicts.fetch_add(1, std::memory_order_relaxed);
    }
    store_max_atomic(owner_executor_max_owner_parallel, static_cast<uint64_t>(result.owner_claims));
    store_max_atomic(owner_executor_max_parallel_owners,
                     static_cast<uint64_t>(result.active_owner_count));
    owner_executor_owner_claims.fetch_add(1, std::memory_order_relaxed);
  }
  return true;
}

bool pop_next_main_task(OwnerMainTask* out, bool claim_owner) {
  auto found = owner_scheduler_state.pop_next_main_task(out, claim_owner);
  if (found && claim_owner) {
    owner_main_owner_claims.fetch_add(1, std::memory_order_relaxed);
  }
  return found;
}

bool pop_next_executor_task_for_owner(const std::string& owner_id, OwnerMailboxTask* out) {
  auto result = owner_scheduler_state.pop_next_executor_task_for_owner(
      owner_id, out, owner_task_executor_runnable);
  if (result.skipped_non_runnable > 0) {
    owner_executor_main_required_skipped.fetch_add(
        static_cast<uint64_t>(result.skipped_non_runnable), std::memory_order_relaxed);
  }
  return result.found;
}

bool owner_execution_state_cleared() {
  const auto& execution = vm_context().execution;
  const auto& error = vm_context().error;
  const auto& eval_stack = vm_context().eval_stack;
  const auto& control_stack = vm_context().control_stack;
  const auto& value_stack = vm_context().value_stack;
  const auto& apply_return = vm_context().apply_return;
  const auto& object_store = vm_context().object_store;
  return execution.current_object == nullptr && execution.command_giver == nullptr &&
         execution.current_interactive == nullptr && execution.previous_ob == nullptr &&
         execution.current_prog == nullptr && execution.caller_type == 0 &&
         execution.call_origin == 0 && execution.function_index_offset == 0 &&
         execution.variable_index_offset == 0 && execution.stack_in_use_as_temporary == 0 &&
         eval_stack.empty && !eval_stack.owner_bound && control_stack.empty &&
         !control_stack.owner_bound && value_stack.empty && !value_stack.owner_bound &&
         apply_return.empty && !apply_return.owner_bound &&
         error.current_error_context == nullptr && error.too_deep_error == 0 &&
         error.max_eval_error == 0 && error.error_depth == 0 && error.mudlib_error_depth == 0 &&
         object_store.load_object_depth == 0 && object_store.restricted_destruct_object == nullptr;
}

bool owner_lpc_task_allowed(const OwnerMailboxTask& task) {
  return find_owner_lpc_task_descriptor(task.task_key) != nullptr;
}

void maybe_delay_owner_executor_probe() {
  auto* value = std::getenv("FLUFFOS_OWNER_EXECUTOR_PROBE_DELAY_MS");
  if (!value) {
    return;
  }
  auto delay_ms = std::atoi(value);
  if (delay_ms > 0) {
    std::this_thread::sleep_for(std::chrono::milliseconds(delay_ms));
  }
}

void record_owner_context_cleanup(const OwnerMailboxTask& task) {
  vm_context_sync_eval_stack(vm_context());
  vm_context_sync_control_stack(vm_context());
  vm_context_sync_value_stack(vm_context());
  vm_context_clear_apply_return(vm_context());
  vm_context_sync_apply_return(vm_context());
  auto owner_cleared =
      vm_context().owner.current_owner_id.empty() && vm_context().owner.current_owner_epoch == 0;
  auto eval_stack_cleared = vm_context().eval_stack.empty && !vm_context().eval_stack.owner_bound;
  auto control_stack_cleared =
      vm_context().control_stack.empty && !vm_context().control_stack.owner_bound;
  auto value_stack_cleared =
      vm_context().value_stack.empty && !vm_context().value_stack.owner_bound;
  auto apply_return_cleared =
      vm_context().apply_return.empty && !vm_context().apply_return.owner_bound;
  auto execution_cleared = owner_execution_state_cleared();
  auto canary_cleared =
      !vm_context().owner.lpc_canary_active && !vm_context().owner.controlled_lpc_active;

  if (owner_cleared) {
    owner_thread_owner_cleared.fetch_add(1, std::memory_order_relaxed);
  }
  if (execution_cleared) {
    owner_thread_execution_cleared.fetch_add(1, std::memory_order_relaxed);
  }
  if (eval_stack_cleared) {
    owner_thread_eval_stack_cleared.fetch_add(1, std::memory_order_relaxed);
  } else {
    owner_thread_eval_stack_leak_detected.fetch_add(1, std::memory_order_relaxed);
  }
  if (control_stack_cleared) {
    owner_thread_control_stack_cleared.fetch_add(1, std::memory_order_relaxed);
  } else {
    owner_thread_control_stack_leak_detected.fetch_add(1, std::memory_order_relaxed);
  }
  if (value_stack_cleared) {
    owner_thread_value_stack_cleared.fetch_add(1, std::memory_order_relaxed);
  } else {
    owner_thread_value_stack_leak_detected.fetch_add(1, std::memory_order_relaxed);
  }
  if (apply_return_cleared) {
    owner_thread_apply_return_cleared.fetch_add(1, std::memory_order_relaxed);
  } else {
    owner_thread_apply_return_leak_detected.fetch_add(1, std::memory_order_relaxed);
  }
  if (canary_cleared) {
    owner_thread_lpc_canary_flag_cleared.fetch_add(1, std::memory_order_relaxed);
  }
  if (!owner_cleared || !execution_cleared || !eval_stack_cleared || !control_stack_cleared ||
      !value_stack_cleared || !apply_return_cleared || !canary_cleared) {
    append_owner_task_trace_threadsafe(task, "thread_context_leak_detected");
    owner_thread_context_leak_detected.fetch_add(1, std::memory_order_relaxed);
  }
}

void run_owner_lpc_probe(const OwnerMailboxTask& task) {
  auto off_main_context = &vm_context() != &vm_main_context();
  auto object_store_isolated =
      !vm_context().object_store.main_thread_owned && vm_context().object_store.objects == nullptr;
  auto owner_bound = vm_context().owner.current_owner_id == task.owner_id &&
                     vm_context().owner.current_owner_epoch == task.owner_epoch;
  if (off_main_context && object_store_isolated && owner_bound && !task.target_object.empty()) {
    append_owner_task_trace_threadsafe(task, "thread_lpc_probe_guarded");
    owner_thread_lpc_probe_guarded.fetch_add(1, std::memory_order_relaxed);
  } else {
    append_owner_task_trace_threadsafe(task, "thread_lpc_probe_failed");
    owner_thread_lpc_probe_failed.fetch_add(1, std::memory_order_relaxed);
  }
}

void run_owner_lpc_canary(const OwnerMailboxTask& task) {
  auto off_main_context = &vm_context() != &vm_main_context();
  auto object_store_isolated =
      !vm_context().object_store.main_thread_owned && vm_context().object_store.objects == nullptr;
  auto owner_bound = vm_context().owner.current_owner_id == task.owner_id &&
                     vm_context().owner.current_owner_epoch == task.owner_epoch;
  auto method_allowed = task.task_key == "owner_lpc_canary";
  auto target_status = owner_worker_target_status(task);
  auto* target = target_status.object;

  if (!off_main_context || !object_store_isolated || !owner_bound || !method_allowed ||
      target_status.status != VMObjectHandleResolveStatus::kCurrent) {
    append_owner_task_trace_threadsafe(task, "thread_lpc_canary_rejected");
    owner_thread_lpc_canary_rejected.fetch_add(1, std::memory_order_relaxed);
    return;
  }

  VMExecutionState execution;
  execution.current_object = target;
  execution.current_prog = target->prog;
  VMExecutionScope execution_scope(vm_context(), execution);
  auto saved_canary = vm_context().owner.lpc_canary_active;
  vm_context().owner.lpc_canary_active = true;
  owner_thread_lpc_canary_executed.fetch_add(1, std::memory_order_relaxed);
  auto* result = safe_apply(task.task_key.c_str(), target, 0, ORIGIN_DRIVER);
  vm_context().owner.lpc_canary_active = saved_canary;
  auto canary_succeeded = result && result->type == T_NUMBER && result->u.number == 1;
  clear_owner_apply_return();

  if (canary_succeeded) {
    append_owner_task_trace_threadsafe(task, "thread_lpc_canary_succeeded");
    owner_thread_lpc_canary_succeeded.fetch_add(1, std::memory_order_relaxed);
    return;
  }
  append_owner_task_trace_threadsafe(task, "thread_lpc_canary_failed");
  owner_thread_lpc_canary_failed.fetch_add(1, std::memory_order_relaxed);
}

void run_owner_lpc_task(const OwnerMailboxTask& task) {
  auto off_main_context = &vm_context() != &vm_main_context();
  auto object_store_isolated =
      !vm_context().object_store.main_thread_owned && vm_context().object_store.objects == nullptr;
  auto owner_bound = vm_context().owner.current_owner_id == task.owner_id &&
                     vm_context().owner.current_owner_epoch == task.owner_epoch;
  auto target_status = owner_worker_target_status(task);
  auto* target = target_status.object;

  if (!off_main_context || !object_store_isolated || !owner_bound ||
      !owner_lpc_task_allowed(task) ||
      target_status.status != VMObjectHandleResolveStatus::kCurrent) {
    append_owner_task_trace_threadsafe(task, "thread_lpc_task_rejected");
    owner_thread_lpc_task_rejected.fetch_add(1, std::memory_order_relaxed);
    complete_owner_future_for_task_threadsafe(task.task_id, "failed", "",
                                              "owner lpc task rejected");
    return;
  }

  VMExecutionState execution;
  execution.current_object = target;
  execution.current_prog = target->prog;
  VMExecutionScope execution_scope(vm_context(), execution);
  auto saved_controlled_lpc = vm_context().owner.controlled_lpc_active;
  vm_context().owner.controlled_lpc_active = true;
  owner_thread_lpc_task_executed.fetch_add(1, std::memory_order_relaxed);
  auto* result = safe_apply(task.task_key.c_str(), target, 0, ORIGIN_DRIVER);
  vm_context().owner.controlled_lpc_active = saved_controlled_lpc;

  if (!result) {
    clear_owner_apply_return();
    append_owner_task_trace_threadsafe(task, "thread_lpc_task_failed");
    owner_thread_lpc_task_failed.fetch_add(1, std::memory_order_relaxed);
    complete_owner_future_for_task_threadsafe(task.task_id, "failed", "", "lpc call failed");
    return;
  }
  auto lpc_task_succeeded = result->type == T_NUMBER && result->u.number == 1;
  auto frozen_result = vm_clone_frozen_value(result);
  clear_owner_apply_return();
  if (!frozen_result) {
    append_owner_task_trace_threadsafe(task, "thread_lpc_task_failed");
    owner_thread_lpc_task_failed.fetch_add(1, std::memory_order_relaxed);
    complete_owner_future_for_task_threadsafe(task.task_id, "failed", "",
                                              "owner lpc result must be frozen data");
    return;
  }
  if (lpc_task_succeeded) {
    append_owner_task_trace_threadsafe(task, "thread_lpc_task_succeeded");
    owner_thread_lpc_task_succeeded.fetch_add(1, std::memory_order_relaxed);
    complete_owner_future_for_task_threadsafe(task.task_id, "completed", task.task_key.c_str(), "",
                                              std::move(frozen_result));
    return;
  }
  append_owner_task_trace_threadsafe(task, "thread_lpc_task_failed");
  owner_thread_lpc_task_failed.fetch_add(1, std::memory_order_relaxed);
  complete_owner_future_for_task_threadsafe(task.task_id, "failed", "",
                                            "owner lpc task returned failure");
}

void run_owner_ordinary_lpc(const OwnerMailboxTask& task) {
  auto off_main_context = &vm_context() != &vm_main_context();
  auto object_store_isolated =
      !vm_context().object_store.main_thread_owned && vm_context().object_store.objects == nullptr;
  auto owner_bound = vm_context().owner.current_owner_id == task.owner_id &&
                     vm_context().owner.current_owner_epoch == task.owner_epoch;
  auto target_status = owner_worker_target_status(task);
  auto* target = target_status.object;

  if (!off_main_context || !object_store_isolated || !owner_bound ||
      !task.ordinary_lpc_explicit_open ||
      target_status.status != VMObjectHandleResolveStatus::kCurrent) {
    append_owner_task_trace_threadsafe(task, "thread_ordinary_lpc_rejected");
    owner_thread_ordinary_lpc_rejected.fetch_add(1, std::memory_order_relaxed);
    complete_owner_future_for_task_threadsafe(task.task_id, "failed", "",
                                              "ordinary lpc task rejected");
    return;
  }

  VMExecutionState execution;
  execution.current_object = target;
  execution.current_prog = target->prog;
  VMExecutionScope execution_scope(vm_context(), execution);
  auto saved_controlled_lpc = vm_context().owner.controlled_lpc_active;
  vm_context().owner.controlled_lpc_active = true;
  owner_thread_ordinary_lpc_executed.fetch_add(1, std::memory_order_relaxed);
  auto* result = safe_apply(task.task_key.c_str(), target, 0, ORIGIN_DRIVER);
  vm_context().owner.controlled_lpc_active = saved_controlled_lpc;

  if (!result) {
    clear_owner_apply_return();
    append_owner_task_trace_threadsafe(task, "thread_ordinary_lpc_failed");
    owner_thread_ordinary_lpc_failed.fetch_add(1, std::memory_order_relaxed);
    complete_owner_future_for_task_threadsafe(task.task_id, "failed", "",
                                              "ordinary lpc call failed");
    return;
  }
  auto frozen_result = vm_clone_frozen_value(result);
  clear_owner_apply_return();
  if (!frozen_result) {
    append_owner_task_trace_threadsafe(task, "thread_ordinary_lpc_failed");
    owner_thread_ordinary_lpc_failed.fetch_add(1, std::memory_order_relaxed);
    complete_owner_future_for_task_threadsafe(task.task_id, "failed", "",
                                              "ordinary lpc result must be frozen data");
    return;
  }
  append_owner_task_trace_threadsafe(task, "thread_ordinary_lpc_succeeded");
  owner_thread_ordinary_lpc_succeeded.fetch_add(1, std::memory_order_relaxed);
  complete_owner_future_for_task_threadsafe(task.task_id, "completed", task.task_key.c_str(), "",
                                            std::move(frozen_result));
}

void run_owner_command_frame_restore(const OwnerMailboxTask& task) {
  auto off_main_context = &vm_context() != &vm_main_context();
  auto object_store_isolated =
      !vm_context().object_store.main_thread_owned && vm_context().object_store.objects == nullptr;
  auto owner_bound = vm_context().owner.current_owner_id == task.owner_id &&
                     vm_context().owner.current_owner_epoch == task.owner_epoch;
  auto target_status = owner_worker_target_status(task);
  auto* target = target_status.object;

  if (!off_main_context || !object_store_isolated || !owner_bound ||
      target_status.status != VMObjectHandleResolveStatus::kCurrent) {
    append_owner_task_trace_threadsafe(task, "thread_command_frame_restore_rejected");
    return;
  }

  bool frame_restored = false;
  bool frame_restored_cleared = false;
  {
    VMExecutionState execution;
    execution.current_object = target;
    execution.current_prog = target->prog;
    execution.current_interactive = target;
    execution.command_giver = target;
    VMExecutionScope execution_scope(vm_context(), execution);
    const auto& current_execution = vm_context().execution;
    frame_restored = current_execution.current_object == target &&
                     current_execution.current_prog == target->prog &&
                     current_execution.current_interactive == target &&
                     current_execution.command_giver == target;
  }
  const auto& restored_execution = vm_context().execution;
  frame_restored_cleared = restored_execution.current_object == nullptr &&
                           restored_execution.current_prog == nullptr &&
                           restored_execution.current_interactive == nullptr &&
                           restored_execution.command_giver == nullptr;

  if (!frame_restored || !frame_restored_cleared) {
    append_owner_task_trace_threadsafe(task, "thread_command_frame_restore_rejected");
    return;
  }

  append_owner_task_trace_threadsafe(task, "thread_command_frame_restore_ready");
  owner_executor_command_frame_restore_entry_executed.fetch_add(1, std::memory_order_relaxed);
}

void record_owner_executor_callback_drop_class(const char* state,
                                               VMObjectHandleResolveStatus status) {
  owner_executor_admission_dropped.fetch_add(1, std::memory_order_relaxed);
  if (owner_handle_status_destructed(status) ||
      std::strcmp(normalize_task_text(state, ""), "thread_executor_callback_destructed") == 0) {
    owner_executor_destructed_drop.fetch_add(1, std::memory_order_relaxed);
    return;
  }
  if (owner_handle_status_epoch_mismatch(status)) {
    owner_executor_epoch_mismatch_drop.fetch_add(1, std::memory_order_relaxed);
    return;
  }
  if (std::strcmp(normalize_task_text(state, ""), "thread_executor_callback_guard_rejected") == 0) {
    owner_executor_admission_rejected.fetch_add(1, std::memory_order_relaxed);
    return;
  }
  owner_executor_stale_drop.fetch_add(1, std::memory_order_relaxed);
}

void drop_owner_executor_callback(
    OwnerMailboxTask& task, const char* state,
    VMObjectHandleResolveStatus status = VMObjectHandleResolveStatus::kInvalidHandle) {
  append_owner_task_trace_threadsafe(task, state);
  owner_executor_callback_dropped.fetch_add(1, std::memory_order_relaxed);
  record_owner_executor_callback_drop_class(state, status);
  if (task.future_target_task_id != 0) {
    complete_owner_future_for_task_threadsafe(task.future_target_task_id, "failed", "", state);
  }
  schedule_owner_executor_callback_cleanup_on_main(task);
}

void run_owner_executor_callback(OwnerMailboxTask& task) {
  if (task.future_target_task_id != 0 &&
      !owner_future_store.has_pending_for_task(task.future_target_task_id)) {
    append_owner_task_trace_threadsafe(task, "thread_executor_callback_future_terminal_drop");
    owner_executor_callback_dropped.fetch_add(1, std::memory_order_relaxed);
    schedule_owner_executor_callback_cleanup_on_main(task);
    return;
  }
  if (!task.callback || !task.has_target_handle || !task.target) {
    drop_owner_executor_callback(task, "thread_executor_callback_stale");
    return;
  }

  auto target_status = owner_worker_target_status(task);
  if (target_status.status != VMObjectHandleResolveStatus::kCurrent) {
    drop_owner_executor_callback(task,
                                 owner_handle_status_destructed(target_status.status)
                                     ? "thread_executor_callback_destructed"
                                     : "thread_executor_callback_stale",
                                 target_status.status);
    return;
  }

  auto* target = target_status.object;
  if (!target->prog) {
    drop_owner_executor_callback(task, "thread_executor_callback_stale",
                                 VMObjectHandleResolveStatus::kObjectNotFound);
    return;
  }

  auto owner_bound = vm_context().owner.current_owner_id == task.owner_id &&
                     vm_context().owner.current_owner_epoch == task.owner_epoch;
  if (vm_context_is_main_thread() || !owner_bound) {
    drop_owner_executor_callback(task, "thread_executor_callback_guard_rejected");
    return;
  }

  // Admission acquired task.target on the main VM thread and the worker keeps
  // that object reference until release_owner_task_target() defers the release
  // back to main. The object owns its program for that lifetime, so taking a
  // second program reference here would only mutate the non-atomic program
  // refcount concurrently with other owner workers.
  VMExecutionState execution;
  execution.current_object = target;
  execution.current_prog = target->prog;
  VMExecutionScope execution_scope(vm_context(), execution);
  append_owner_task_trace_threadsafe(task, "thread_executor_callback_dispatched");
  owner_executor_callback_dispatched.fetch_add(1, std::memory_order_relaxed);
  task.callback();
  append_owner_task_trace_threadsafe(task, "thread_executor_callback_completed");
}

class OwnerExecutorRuntimeImpl final : public OwnerExecutorRuntime {
 public:
  void bind_context() override {
    context_scope_.emplace(owner_context_);
    if (&vm_context() != &vm_main_context()) {
      owner_thread_context_bound.fetch_add(1, std::memory_order_relaxed);
    }
    if (!vm_context().object_store.main_thread_owned &&
        vm_context().object_store.objects == nullptr) {
      owner_thread_object_store_isolated.fetch_add(1, std::memory_order_relaxed);
    }
    reset_machine(1);
    vm_context_sync_eval_stack(vm_context());
    vm_context_sync_control_stack(vm_context());
    vm_context_sync_value_stack(vm_context());
    vm_context_clear_apply_return(vm_context());
    vm_context_sync_apply_return(vm_context());
  }

  std::string claim_next_owner() override {
    while (true) {
      std::unique_lock<std::mutex> lock(owner_runtime_mutex);
      owner_runtime_cv.wait(lock, [] {
        return owner_thread_stopping || !owner_scheduler_state.schedulable_empty();
      });
      if (owner_thread_stopping) {
        return "";
      }
      OwnerMailboxTask first_task;
      if (!pop_next_schedulable_task(&first_task, true)) {
        continue;
      }
      auto owner_id = first_task.owner_id;
      owner_scheduler_state.push_front_owner_task(owner_id, std::move(first_task));
      append_owner_executor_trace_locked(owner_id, "owner_claimed");
      // E3 P1: an active claim keeps the quiescence gate waiting. Caller
      // holds the runtime mutex, hence the _locked variant.
      owner_runtime_coordinator().claim_begin_locked();
      return owner_id;
    }
  }

  void run_claimed_owner(const std::string& owner_id) override {
    int budget_used = 0;
    while (budget_used < kOwnerExecutorTaskBudget) {
      OwnerMailboxTask task;
      if (!pop_executor_task(owner_id, &task)) {
        break;
      }
      run_task(task);
      budget_used++;
    }
    if (budget_used >= kOwnerExecutorTaskBudget) {
      record_budget_yield_if_needed(owner_id);
    }
  }

  void release_owner_after_task(const std::string& owner_id) noexcept override {
    // E3 P1: the claim is over; wake a possibly-waiting quiescence. This is
    // called by an RAII destructor at the thread boundary, so platform
    // synchronization failures must be contained instead of terminating the
    // process from a noexcept cleanup path.
    try {
      owner_runtime_coordinator().claim_end();
    } catch (const std::exception& error) {
      debug_message("OwnerExecutor: failed to end owner claim: %s\n", error.what());
    } catch (...) {
      debug_message("OwnerExecutor: failed to end owner claim: unknown exception\n");
    }
    try {
      finish_active_owner_task(owner_id);
    } catch (const std::exception& error) {
      debug_message("OwnerExecutor: failed to release owner '%s': %s\n", owner_id.c_str(),
                    error.what());
    } catch (...) {
      debug_message("OwnerExecutor: failed to release owner '%s': unknown exception\n",
                    owner_id.c_str());
    }
  }

  void record_owner_exception(const std::string& owner_id, const char* what) override {
    owner_executor_owner_exceptions.fetch_add(1, std::memory_order_relaxed);
    owner_runtime_coordinator().claim_end();
    {
      // append_owner_executor_trace_locked reads scheduler state and must
      // hold the runtime lock; never call the _locked helper unlocked.
      std::lock_guard<std::mutex> lock(owner_runtime_mutex);
      append_owner_executor_trace_locked(owner_id, "owner_exception");
    }
    debug_message("OwnerExecutor: exception escaped run_claimed_owner for owner '%s': %s\n",
                  owner_id.c_str(), what ? what : "<null>");
  }

 private:
  VMContext owner_context_;
  std::optional<VMContextThreadScope> context_scope_;

  bool pop_executor_task(const std::string& owner_id, OwnerMailboxTask* task) {
    std::lock_guard<std::mutex> lock(owner_runtime_mutex);
    return pop_next_executor_task_for_owner(owner_id, task);
  }

  void record_budget_yield_if_needed(const std::string& owner_id) {
    std::lock_guard<std::mutex> lock(owner_runtime_mutex);
    if (owner_scheduler_state.owner_has_thread_task(owner_id, owner_task_executor_runnable)) {
      record_owner_executor_budget_yield_locked(owner_id);
    }
  }

  void complete_owner_message_task(const OwnerMailboxTask& task) {
    if (task.has_target_handle) {
      dispatch_owner_message_in_current_context(task);
      return;
    }
    complete_owner_message_task_locked(task);
  }

  void complete_owner_compute_result_task(const OwnerMailboxTask& task) {
    complete_owner_compute_result_task_locked(task);
  }

  // Idempotent exception finalizer: terminalize the pending future for the
  // failed task (if any) with a stable error code. Normal completion paths
  // already terminalized the future, so complete_for_task is a no-op there.
  void terminalize_owner_task_after_exception(const OwnerMailboxTask& task,
                                              const char* error_code) {
    complete_owner_future_for_task_threadsafe(task.task_id, "failed", "", error_code);
  }

  void run_task(OwnerMailboxTask& task) {
    record_owner_mailbox_task_drained(task);
    {
      VMOwnerScope owner_scope(vm_context(), task.owner_id.c_str(), task.owner_epoch);
      if (vm_context().owner.current_owner_id == task.owner_id &&
          vm_context().owner.current_owner_epoch == task.owner_epoch) {
        owner_thread_owner_bound.fetch_add(1, std::memory_order_relaxed);
      }
      vm_context_sync_eval_stack(vm_context());
      if (vm_context().eval_stack.thread_local_storage && vm_context().eval_stack.context_bound &&
          vm_context().eval_stack.owner_id == task.owner_id &&
          vm_context().eval_stack.owner_epoch == task.owner_epoch) {
        owner_thread_eval_stack_owner_bound.fetch_add(1, std::memory_order_relaxed);
      }
      vm_context_sync_control_stack(vm_context());
      if (vm_context().control_stack.thread_local_storage &&
          vm_context().control_stack.context_bound &&
          vm_context().control_stack.owner_id == task.owner_id &&
          vm_context().control_stack.owner_epoch == task.owner_epoch) {
        owner_thread_control_stack_owner_bound.fetch_add(1, std::memory_order_relaxed);
      }
      vm_context_sync_value_stack(vm_context());
      if (vm_context().value_stack.thread_local_storage && vm_context().value_stack.context_bound &&
          vm_context().value_stack.owner_id == task.owner_id &&
          vm_context().value_stack.owner_epoch == task.owner_epoch) {
        owner_thread_value_stack_owner_bound.fetch_add(1, std::memory_order_relaxed);
      }
      vm_context_sync_apply_return(vm_context());
      if (vm_context().apply_return.thread_local_storage &&
          vm_context().apply_return.context_bound &&
          vm_context().apply_return.owner_id == task.owner_id &&
          vm_context().apply_return.owner_epoch == task.owner_epoch) {
        owner_thread_apply_return_owner_bound.fetch_add(1, std::memory_order_relaxed);
      }
      append_owner_task_trace_threadsafe(task, "thread_dispatched");
      owner_executor_runnable_task_dispatched.fetch_add(1, std::memory_order_relaxed);
      if (owner_task_executor_safe(task)) {
        owner_executor_safe_task_dispatched.fetch_add(1, std::memory_order_relaxed);
      }
      try {
        dispatch_task(task);
      } catch (const std::bad_alloc&) {
        // A task must never take the worker down mid-claim: classify, trace,
        // terminalize the pending future, and let the common cleanup path
        // release the target reference.
        owner_executor_task_bad_alloc.fetch_add(1, std::memory_order_relaxed);
        append_owner_task_trace_threadsafe(task, "task_exception_bad_alloc");
        terminalize_owner_task_after_exception(task, "executor_bad_alloc");
      } catch (const std::exception& e) {
        owner_executor_task_exceptions.fetch_add(1, std::memory_order_relaxed);
        append_owner_task_trace_threadsafe(task, "task_exception_std");
        terminalize_owner_task_after_exception(task, "executor_std_exception");
        debug_message(
            "OwnerExecutor: task %llu (%s) threw std::exception: %s\n",
            static_cast<unsigned long long>(task.task_id),
            owner_executor_dispatch_kind_name(owner_executor_task_descriptor(task).dispatch_kind),
            e.what());
      } catch (...) {
        owner_executor_task_unknown_exceptions.fetch_add(1, std::memory_order_relaxed);
        append_owner_task_trace_threadsafe(task, "task_exception_unknown");
        terminalize_owner_task_after_exception(task, "executor_unknown_exception");
        debug_message(
            "OwnerExecutor: task %llu (%s) threw unknown exception\n",
            static_cast<unsigned long long>(task.task_id),
            owner_executor_dispatch_kind_name(owner_executor_task_descriptor(task).dispatch_kind));
      }
      total_drained.fetch_add(1, std::memory_order_relaxed);
      owner_thread_dispatched.fetch_add(1, std::memory_order_relaxed);
    }

    record_owner_context_cleanup(task);
    release_owner_task_target(&task);
  }

  void dispatch_task(OwnerMailboxTask& task) {
    switch (owner_executor_task_descriptor(task).dispatch_kind) {
      case OwnerExecutorDispatchKind::ExecutorProbe:
        maybe_delay_owner_executor_probe();
        append_owner_task_trace_threadsafe(task, "executor_probe_completed");
        owner_executor_probe_executed.fetch_add(1, std::memory_order_relaxed);
        break;
      case OwnerExecutorDispatchKind::LpcProbe:
        run_owner_lpc_probe(task);
        break;
      case OwnerExecutorDispatchKind::LpcCanary:
        run_owner_lpc_canary(task);
        break;
      case OwnerExecutorDispatchKind::LpcTask:
        run_owner_lpc_task(task);
        break;
      case OwnerExecutorDispatchKind::OrdinaryLpc:
        run_owner_ordinary_lpc(task);
        break;
      case OwnerExecutorDispatchKind::RejectLpc:
        append_owner_task_trace_threadsafe(task, "thread_lpc_rejected");
        owner_thread_lpc_rejected.fetch_add(1, std::memory_order_relaxed);
        break;
      case OwnerExecutorDispatchKind::GuardOwnerState:
        append_owner_task_trace_threadsafe(task, "thread_owner_state_guarded");
        owner_thread_owner_state_guarded.fetch_add(1, std::memory_order_relaxed);
        break;
      case OwnerExecutorDispatchKind::OwnerMessage:
        append_owner_task_trace_threadsafe(task, "thread_message_dispatched");
        owner_thread_message_dispatched.fetch_add(1, std::memory_order_relaxed);
        complete_owner_message_task(task);
        break;
      case OwnerExecutorDispatchKind::CommandConsume:
        append_owner_task_trace_threadsafe(task, "thread_command_consume_entry_ready");
        owner_executor_command_consume_entry_executed.fetch_add(1, std::memory_order_relaxed);
        break;
      case OwnerExecutorDispatchKind::CommandFrameRestore:
        run_owner_command_frame_restore(task);
        break;
      case OwnerExecutorDispatchKind::GatewayCommand:
        append_owner_task_trace_threadsafe(task, "thread_gateway_command_executor_guarded");
        owner_thread_gateway_command_guarded.fetch_add(1, std::memory_order_relaxed);
        break;
      case OwnerExecutorDispatchKind::ExecutorCallback:
        run_owner_executor_callback(task);
        break;
      case OwnerExecutorDispatchKind::MainThread:
        append_owner_task_trace_threadsafe(task, "thread_main_required_guarded");
        owner_thread_gateway_command_guarded.fetch_add(1, std::memory_order_relaxed);
        break;
      case OwnerExecutorDispatchKind::ComputeResult:
        append_owner_task_trace_threadsafe(task, "thread_compute_result_completed");
        owner_thread_compute_result_completed.fetch_add(1, std::memory_order_relaxed);
        complete_owner_compute_result_task(task);
        break;
      case OwnerExecutorDispatchKind::Generic:
        break;
    }
  }
};

void owner_thread_loop() noexcept {
  try {
    OwnerExecutorRuntimeImpl runtime;
    OwnerExecutor executor(runtime);
    executor.run();
  } catch (const std::exception& error) {
    // A thread entry must not let a platform/runtime exception reach
    // std::terminate. In particular, some Windows libstdc++ builds can throw
    // from a condition-variable wait during shutdown; the owning stop path
    // still joins this finished thread and restores the scheduler state.
    debug_message("OwnerExecutor: worker thread stopped with exception: %s\n", error.what());
  } catch (...) {
    debug_message("OwnerExecutor: worker thread stopped with unknown exception\n");
  }
}
}  // namespace

// C++ regression hook: reset budget-yield observation fields under the
// runtime lock so tests can assert on a known baseline. Not part of the
// LPC/runtime API.
void vm_owner_test_support_reset_budget_yield_observations() {
  std::lock_guard<std::mutex> lock(owner_runtime_mutex);
  owner_executor_last_budget_yield_owner.clear();
  owner_executor_last_budget_yield_backlog = 0;
  owner_executor_last_budget_yield_safe_backlog = 0;
}

void vm_owner_set_future_terminal_notifier(VMOwnerFutureTerminalNotifier notifier) {
  owner_future_terminal_notifier.store(notifier, std::memory_order_release);
}

void vm_owner_add_future_terminal_notifier(VMOwnerFutureTerminalNotifier notifier) {
  if (notifier == nullptr) {
    return;
  }
  std::lock_guard<std::mutex> const lock(owner_future_notifier_mutex);
  if (std::find(owner_future_subscribers.begin(), owner_future_subscribers.end(), notifier) ==
      owner_future_subscribers.end()) {
    owner_future_subscribers.push_back(notifier);
  }
}

void vm_owner_remove_future_terminal_notifier(VMOwnerFutureTerminalNotifier notifier) {
  std::lock_guard<std::mutex> const lock(owner_future_notifier_mutex);
  owner_future_subscribers.erase(
      std::remove(owner_future_subscribers.begin(), owner_future_subscribers.end(), notifier),
      owner_future_subscribers.end());
}

const char* vm_owner_default_id() {
  return kDefaultOwnerId;
}

int vm_multicore_mode() {
  auto mode = CONFIG_INT(__RC_MULTICORE_MODE__);
  if (mode < VM_MULTICORE_MODE_OFF || mode > VM_MULTICORE_MODE_ENFORCED) {
    return VM_MULTICORE_MODE_AUDIT;
  }
  return mode;
}

const char* vm_multicore_mode_name(int mode) {
  switch (mode) {
    case VM_MULTICORE_MODE_OFF:
      return "off";
    case VM_MULTICORE_MODE_ENFORCED:
      return "enforced";
    case VM_MULTICORE_MODE_AUDIT:
    default:
      return "audit";
  }
}

bool vm_multicore_audit_enabled() {
  return vm_multicore_mode() != VM_MULTICORE_MODE_OFF;
}

bool vm_multicore_enforced() {
  return vm_multicore_mode() == VM_MULTICORE_MODE_ENFORCED;
}

const char* vm_owner_id(object_t* object) {
  if (!object || !valid_owner_id(object->vm_owner_id)) {
    return kDefaultOwnerId;
  }
  return object->vm_owner_id;
}

bool vm_owner_has_explicit_id(object_t* object) {
  return object && valid_owner_id(object->vm_owner_id);
}

uint64_t vm_owner_epoch(object_t* object) {
  return object ? object->vm_owner_epoch : 0;
}

void vm_owner_set_id(object_t* object, const char* owner_id) {
  if (!object) {
    return;
  }
  vm_recompile_reject_lifecycle(object, "owner transfer");
  if (!valid_owner_id(owner_id)) {
    owner_id = kDefaultOwnerId;
  }
  if (owner_id_is_default(owner_id)) {
    vm_owner_clear_id(object);
    return;
  }
  if (object->vm_owner_id && std::strcmp(object->vm_owner_id, owner_id) == 0) {
    return;
  }
  if (object->vm_owner_id) {
    free_string(object->vm_owner_id);
  }
  object->vm_owner_id = make_shared_string(owner_id);
  object->vm_owner_epoch++;
  vm_object_store_update_owner(object);
}

void vm_owner_clear_id(object_t* object) {
  if (object && object->vm_owner_id) {
    vm_recompile_reject_lifecycle(object, "owner transfer");
    free_string(object->vm_owner_id);
    object->vm_owner_id = nullptr;
    object->vm_owner_epoch++;
    vm_object_store_update_owner(object);
  }
}

bool vm_owner_matches(object_t* object, const char* expected_owner_id) {
  if (!valid_owner_id(expected_owner_id)) {
    expected_owner_id = kDefaultOwnerId;
  }
  return std::strcmp(vm_owner_id(object), expected_owner_id) == 0;
}

bool vm_owner_epoch_matches(object_t* object, const char* expected_owner_id,
                            uint64_t expected_epoch) {
  return vm_owner_matches(object, expected_owner_id) && vm_owner_epoch(object) == expected_epoch;
}

void vm_owner_record_check(object_t* object, const char* expected_owner_id, bool matched) {
  total_checks.fetch_add(1, std::memory_order_relaxed);
  if (!matched) {
    mismatch_checks.fetch_add(1, std::memory_order_relaxed);
  }
}

uint64_t vm_owner_total_checks() {
  return total_checks.load(std::memory_order_relaxed);
}

uint64_t vm_owner_mismatch_checks() {
  return mismatch_checks.load(std::memory_order_relaxed);
}

mapping_t* vm_owner_status(object_t* object) {
  auto* map = allocate_mapping(10);
  add_mapping_string(map, "owner_id", vm_owner_id(object));
  add_mapping_pair(map, "owner_epoch", static_cast<LPC_INT>(vm_owner_epoch(object)));
  add_mapping_string(map, "default_owner_id", kDefaultOwnerId);
  add_mapping_pair(map, "multicore_mode", vm_multicore_mode());
  add_mapping_string(map, "multicore_mode_name", vm_multicore_mode_name(vm_multicore_mode()));
  add_mapping_pair(map, "multicore_enforced", vm_multicore_enforced() ? 1 : 0);
  add_mapping_pair(map, "total_checks", static_cast<LPC_INT>(vm_owner_total_checks()));
  add_mapping_pair(map, "mismatch_checks", static_cast<LPC_INT>(vm_owner_mismatch_checks()));
  if (object && object->obname) {
    add_mapping_string(map, "object", object->obname);
  } else {
    add_mapping_string(map, "object", "");
  }
  add_mapping_pair(map, "has_explicit_owner", object && object->vm_owner_id ? 1 : 0);
  return map;
}

mapping_t* vm_owner_guard(object_t* object, const char* expected_owner_id) {
  const char* normalized_owner_id = normalize_owner_id(expected_owner_id);
  auto matched = vm_owner_matches(object, normalized_owner_id);
  vm_owner_record_check(object, normalized_owner_id, matched);
  if (!matched) {
    error("vm_owner_guard(): owner mismatch: object owner '%s', expected '%s'.\n",
          vm_owner_id(object), normalized_owner_id);
  }

  auto* map = allocate_mapping(5);
  add_mapping_pair(map, "success", 1);
  add_mapping_string(map, "owner_id", vm_owner_id(object));
  add_mapping_pair(map, "owner_epoch", static_cast<LPC_INT>(vm_owner_epoch(object)));
  add_mapping_string(map, "expected_owner_id", normalized_owner_id);
  if (object && object->obname) {
    add_mapping_string(map, "object", object->obname);
  } else {
    add_mapping_string(map, "object", "");
  }
  return map;
}

mapping_t* vm_owner_guard_epoch(object_t* object, const char* expected_owner_id,
                                uint64_t expected_epoch) {
  const char* normalized_owner_id = normalize_owner_id(expected_owner_id);
  auto matched = vm_owner_epoch_matches(object, normalized_owner_id, expected_epoch);
  vm_owner_record_check(object, normalized_owner_id, matched);
  if (!matched) {
    error(
        "vm_owner_guard_epoch(): owner epoch mismatch: object owner '%s' epoch %llu, expected '%s' epoch %llu.\n",
        vm_owner_id(object), static_cast<unsigned long long>(vm_owner_epoch(object)),
        normalized_owner_id, static_cast<unsigned long long>(expected_epoch));
  }

  auto* map = allocate_mapping(6);
  add_mapping_pair(map, "success", 1);
  add_mapping_string(map, "owner_id", vm_owner_id(object));
  add_mapping_pair(map, "owner_epoch", static_cast<LPC_INT>(vm_owner_epoch(object)));
  add_mapping_string(map, "expected_owner_id", normalized_owner_id);
  add_mapping_pair(map, "expected_owner_epoch", static_cast<LPC_INT>(expected_epoch));
  if (object && object->obname) {
    add_mapping_string(map, "object", object->obname);
  } else {
    add_mapping_string(map, "object", "");
  }
  return map;
}

uint64_t vm_owner_enqueue_task(const char* owner_id, const char* task_type, const char* task_key) {
  return vm_owner_enqueue_task_epoch(owner_id, task_type, task_key, 0);
}

uint64_t vm_owner_enqueue_task_epoch(const char* owner_id, const char* task_type,
                                     const char* task_key, uint64_t owner_epoch) {
  OwnerMailboxTask task;
  uint64_t task_id;
  bool notify_owner_thread = false;
  task_id = initialize_owner_task_identity(task, owner_id, owner_epoch, task_type, task_key);
  auto normalized_owner_id = task.owner_id;
  bool queued = false;

  {
    std::lock_guard<std::mutex> lock(owner_runtime_mutex);
    queued = enqueue_owner_task_locked(task, normalized_owner_id, &notify_owner_thread);
  }
  if (notify_owner_thread) {
    owner_runtime_cv.notify_one();
  }
  return queued ? task_id : 0;
}

// R2-F06: object-target submission entries may only run on the main VM
// thread. A worker-nested submission (allowlisted LPC on an owner worker
// calling an object-target efun) is stably rejected with
// main_thread_admission_required BEFORE any refcount or queue work, so the
// worker never mutates plain object_t refcounts. All object-target entry
// points share this single admission policy.
bool owner_object_target_admission_ok() {
  return vm_context_is_main_thread();
}

uint64_t vm_owner_enqueue_command_frame_restore(object_t* target) {
  if (!target) {
    return 0;
  }
  if (!owner_object_target_admission_ok()) {
    return 0;
  }

  OwnerMailboxTask task;
  uint64_t task_id;
  bool notify_owner_thread = false;

  task_id =
      initialize_owner_task_identity(task, vm_owner_id(target), vm_owner_epoch(target),
                                     "command_frame_restore", "gateway-command-frame-restore");
  task.target_object = owner_object_name(target);
  task.target = target;
  task.has_target_handle = true;
  task.target_handle = vm_object_handle(target);
  if (!task.target_handle.object_path.empty()) {
    task.target_object = task.target_handle.object_path;
  }
  owner_object_target_add_ref(task.target, "owner command frame restore task");
  task_id = task.task_id;
  auto normalized_owner_id = task.owner_id;
  bool queued = false;

  {
    std::lock_guard<std::mutex> lock(owner_runtime_mutex);
    queued = enqueue_owner_task_locked(task, normalized_owner_id, &notify_owner_thread);
  }
  if (!queued) {
    release_owner_task_target(&task);
    return 0;
  }
  if (notify_owner_thread) {
    owner_runtime_cv.notify_one();
  }
  return task_id;
}

bool vm_owner_executor_available() {
  if (!vm_multicore_audit_enabled()) {
    return false;
  }
  std::lock_guard<std::mutex> lock(owner_runtime_mutex);
  return !owner_threads.empty();
}

int64_t vm_owner_main_queue_total_depth() {
  std::lock_guard<std::mutex> lock(owner_runtime_mutex);
  return owner_main_queue_total_depth();
}

uint64_t vm_owner_enqueue_executor_task(object_t* target, const char* task_type,
                                        const char* task_key, std::function<void()> callback,
                                        std::function<void()> drop_callback) {
  if (!target || !callback || !vm_multicore_audit_enabled()) {
    return 0;
  }
  if (!owner_object_target_admission_ok()) {
    return 0;
  }

  auto normalized_task_type = std::string(normalize_task_text(task_type, ""));

  {
    std::lock_guard<std::mutex> lock(owner_runtime_mutex);
    if (owner_threads.empty()) {
      return 0;
    }
  }

  OwnerMailboxTask task;
  uint64_t task_id;
  bool notify_owner_thread = false;
  bool queued = false;

  task_id = initialize_owner_task_identity(task, vm_owner_id(target), vm_owner_epoch(target),
                                           normalized_task_type.c_str(), task_key);
  task.target_object = owner_object_name(target);
  task.target = target;
  task.has_target_handle = true;
  task.target_handle = vm_object_handle(target);
  if (!task.target_handle.object_path.empty()) {
    task.target_object = task.target_handle.object_path;
  }
  task.callback = std::move(callback);
  task.drop_callback = std::move(drop_callback);
  owner_object_target_add_ref(task.target, "owner executor callback task");
  task_id = task.task_id;
  auto normalized_owner_id = task.owner_id;

  {
    std::lock_guard<std::mutex> lock(owner_runtime_mutex);
    if (!owner_threads.empty()) {
      auto admission = admit_owner_executor_callback_task_locked(task);
      if (admission.accepted) {
        if (owner_executor_callback_main_adapter_required(task)) {
          queued = enqueue_owner_executor_callback_main_adapter_locked(task);
        } else {
          append_owner_task_trace(task, "executor_callback_queued");
          queued = enqueue_owner_task_locked(task, normalized_owner_id, &notify_owner_thread, true);
        }
        if (queued) {
          owner_executor_callback_queued.fetch_add(1, std::memory_order_relaxed);
        }
      }
    }
  }
  if (!queued) {
    release_owner_task_target(&task);
    return 0;
  }
  if (notify_owner_thread) {
    owner_runtime_cv.notify_one();
  }
  return task_id;
}

VMOwnerStringTaskSubmission vm_owner_submit_frozen_string_task(
    object_t* target, const char* task_type, const char* task_key,
    std::function<bool(std::string*)> projector) {
  VMOwnerStringTaskSubmission submission;
  if (!target || !projector || !vm_multicore_audit_enabled()) {
    return submission;
  }
  if (!owner_object_target_admission_ok()) {
    return submission;
  }

  const auto normalized_task_type = std::string(normalize_task_text(task_type, ""));
  const auto* descriptor = find_owner_executor_task_descriptor(normalized_task_type);
  if (!descriptor || descriptor->dispatch_kind != OwnerExecutorDispatchKind::ExecutorCallback ||
      descriptor->executor_runnable == 0 || descriptor->executor_safe == 0 ||
      descriptor->main_required != 0) {
    return submission;
  }

  OwnerMailboxTask task;
  const auto* string_task_key = normalize_task_text(task_key, "native_string");
  initialize_owner_task_identity(task, vm_owner_id(target), vm_owner_epoch(target),
                                 normalized_task_type.c_str(), string_task_key);
  task.future_target_task_id = task.task_id;
  task.target_object = owner_object_name(target);
  task.target = target;
  task.has_target_handle = true;
  task.target_handle = vm_object_handle(target);
  if (!task.target_handle.object_path.empty()) {
    task.target_object = task.target_handle.object_path;
  }
  owner_object_target_add_ref(task.target, "owner frozen string task");

  const auto task_id = task.task_id;
  const auto target_owner_epoch = task.owner_epoch;
  const auto future_id = owner_trace_store.next_message_id();
  task.callback = [task_id, projector = std::move(projector)]() mutable {
    std::string result;
    bool projected = false;
    try {
      projected = projector(&result);
    } catch (const std::exception&) {
      projected = false;
    } catch (...) {
      projected = false;
    }
    if (!projected || result.empty()) {
      complete_owner_future_for_task_threadsafe(task_id, "failed", "",
                                                "native string projection failed");
      return;
    }
    complete_owner_future_string_for_task_threadsafe(task_id, "native_string", std::move(result));
  };

  OwnerFutureRecord future;
  future.future_id = future_id;
  future.target_task_id = task_id;
  future.target_handle = task.target_handle;
  future.has_target_handle = true;
  future.source_owner_id = task.owner_id;
  future.target_owner_id = task.owner_id;
  future.message_type = normalized_task_type;
  future.payload_key = task.task_key;
  future.state = OwnerFutureState::kPending;
  future.created_at_ms = owner_now_ms();

  bool notify_owner_thread = false;
  bool queued = false;
  bool future_registered = false;
  const auto normalized_owner_id = task.owner_id;
  {
    std::lock_guard<std::mutex> lock(owner_runtime_mutex);
    if (!owner_threads.empty() && !owner_thread_stopping) {
      // Admission first (read-only w.r.t. queues); only a registered future
      // may proceed to enqueue. A future-store capacity rejection must not
      // leave an orphaned queued task behind.
      auto admission = admit_owner_executor_callback_task_locked(task);
      if (admission.accepted) {
        future_registered = owner_future_store.admit_pending(std::move(future));
        if (future_registered) {
          append_owner_task_trace(task, "executor_callback_queued");
          queued = enqueue_owner_task_locked(task, normalized_owner_id, &notify_owner_thread, true);
          if (queued) {
            owner_executor_callback_queued.fetch_add(1, std::memory_order_relaxed);
          }
        }
      }
    }
  }

  if (future_registered && !queued) {
    complete_owner_future_for_task_locked(task_id, "failed", "", "owner scheduler backpressure");
  }

  submission.queued = queued;
  submission.task_id = queued ? task_id : 0;
  submission.future_id = future_registered ? future_id : 0;
  submission.target_owner_epoch = queued ? target_owner_epoch : 0;
  if (!queued) {
    release_owner_task_target(&task);
    return submission;
  }
  if (notify_owner_thread) {
    owner_runtime_cv.notify_one();
  }
  return submission;
}

uint64_t vm_owner_enqueue_executor_callback_cleanup(VMOwnerCallbackCleanupRecord* record) {
  if (!record || !record->callback) {
    return 0;
  }

  record->task_id = next_mailbox_task_id.fetch_add(1, std::memory_order_relaxed);
  record->sequence = total_enqueued.fetch_add(1, std::memory_order_relaxed) + 1;
  owner_prepared_callback_cleanup_depth.fetch_add(1, std::memory_order_acq_rel);

  auto* head = owner_prepared_callback_cleanups.load(std::memory_order_relaxed);
  do {
    record->next = head;
  } while (!owner_prepared_callback_cleanups.compare_exchange_weak(
      head, record, std::memory_order_release, std::memory_order_relaxed));
  owner_executor_callback_main_cleanup_queued.fetch_add(1, std::memory_order_relaxed);
  return record->task_id;
}

uint64_t vm_owner_enqueue_test_main_required_message(const char* owner_id, const char* task_key) {
  OwnerMailboxTask task;
  uint64_t task_id;
  bool notify_owner_thread = false;

  task_id = initialize_owner_task_identity(task, owner_id, 0, "owner_message", task_key);
  if (task.task_key.empty()) {
    task.task_key = "test-main-required";
  }
  task.has_target_handle = true;
  auto normalized_owner_id = task.owner_id;
  bool queued = false;

  {
    std::lock_guard<std::mutex> lock(owner_runtime_mutex);
    queued = enqueue_owner_task_locked(task, normalized_owner_id, &notify_owner_thread);
  }
  if (notify_owner_thread) {
    owner_runtime_cv.notify_one();
  }
  return queued ? task_id : 0;
}

mapping_t* vm_owner_lpc_probe(object_t* target, const char* owner_id, const char* method) {
  OwnerMailboxTask task;
  uint64_t task_id;
  bool notify_owner_thread = false;

  task_id = initialize_owner_task_identity(task, owner_id, target ? vm_owner_epoch(target) : 0,
                                           "lpc_probe", method);
  if (task.task_key.empty()) {
    task.task_key = "owner_lpc_probe";
  }
  task.target_object = owner_object_name(target);
  auto normalized_owner_id = task.owner_id;
  auto target_name = task.target_object;
  bool queued = false;

  {
    std::lock_guard<std::mutex> lock(owner_runtime_mutex);
    queued = enqueue_owner_task_locked(task, normalized_owner_id, &notify_owner_thread);
  }
  if (notify_owner_thread) {
    owner_runtime_cv.notify_one();
  }

  auto* map = allocate_mapping(8);
  add_mapping_pair(map, "success", queued ? 1 : 0);
  add_mapping_pair(map, "task_id", queued ? static_cast<LPC_INT>(task_id) : 0);
  add_mapping_string(map, "owner_id", normalized_owner_id.c_str());
  add_mapping_string(map, "task_type", "lpc_probe");
  add_mapping_string(map, "method", normalize_task_text(method, "owner_lpc_probe"));
  add_mapping_string(map, "target_object", target_name.c_str());
  add_mapping_pair(map, "requires_owner_thread", 1);
  add_mapping_pair(map, "direct_cross_owner_write", 0);
  return map;
}

mapping_t* vm_owner_lpc_canary(object_t* target, const char* owner_id, const char* method) {
  if (!owner_object_target_admission_ok()) {
    auto* map = allocate_mapping(5);
    add_mapping_pair(map, "success", 0);
    add_mapping_pair(map, "task_id", 0);
    add_mapping_string(map, "task_type", "lpc_canary");
    add_mapping_string(map, "state", "rejected");
    add_mapping_string(map, "error", "main_thread_admission_required");
    return map;
  }
  OwnerMailboxTask task;
  uint64_t task_id;
  bool notify_owner_thread = false;

  task_id = initialize_owner_task_identity(task, owner_id, target ? vm_owner_epoch(target) : 0,
                                           "lpc_canary", method);
  if (task.task_key.empty()) {
    task.task_key = "owner_lpc_canary";
  }
  task.target_object = owner_object_name(target);
  task.target = target;
  if (task.target) {
    task.has_target_handle = true;
    task.target_handle = vm_object_handle(task.target);
    if (!task.target_handle.object_path.empty()) {
      task.target_object = task.target_handle.object_path;
    }
    owner_object_target_add_ref(task.target, "owner lpc canary task");
  }
  task_id = task.task_id;
  auto normalized_owner_id = task.owner_id;
  auto target_name = task.target_object;
  bool queued = false;

  {
    std::lock_guard<std::mutex> lock(owner_runtime_mutex);
    queued = enqueue_owner_task_locked(task, normalized_owner_id, &notify_owner_thread);
  }
  if (!queued) {
    release_owner_task_target(&task);
  }
  if (notify_owner_thread) {
    owner_runtime_cv.notify_one();
  }

  auto* map = allocate_mapping(9);
  add_mapping_pair(map, "success", queued ? 1 : 0);
  add_mapping_pair(map, "task_id", queued ? static_cast<LPC_INT>(task_id) : 0);
  add_mapping_string(map, "owner_id", normalized_owner_id.c_str());
  add_mapping_string(map, "task_type", "lpc_canary");
  add_mapping_string(map, "method", normalize_task_text(method, "owner_lpc_canary"));
  add_mapping_string(map, "target_object", target_name.c_str());
  add_mapping_pair(map, "owner_epoch", static_cast<LPC_INT>(target ? vm_owner_epoch(target) : 0));
  add_mapping_pair(map, "requires_owner_thread", 1);
  add_mapping_pair(map, "direct_cross_owner_write", 0);
  return map;
}

mapping_t* vm_owner_lpc_task(object_t* target, const char* owner_id, const char* method) {
  auto normalized_owner_id = std::string(normalize_owner_id(owner_id));
  auto method_name = std::string(normalize_task_text(method, ""));
  auto target_name = std::string(owner_object_name(target));
  auto target_owner_id = std::string(normalize_owner_id(target ? vm_owner_id(target) : nullptr));
  auto* descriptor = find_owner_lpc_task_descriptor(method_name);
  auto allowed = descriptor ? 1 : 0;

  if (!owner_object_target_admission_ok()) {
    auto* map = allocate_mapping(6);
    add_mapping_pair(map, "success", 0);
    add_mapping_pair(map, "future_id", 0);
    add_mapping_pair(map, "task_id", 0);
    add_mapping_string(map, "task_type", "lpc_task");
    add_mapping_string(map, "state", "rejected");
    add_mapping_string(map, "error", "main_thread_admission_required");
    return map;
  }

  if (target && normalized_owner_id != target_owner_id) {
    auto* map = allocate_mapping(27);
    add_mapping_pair(map, "success", 0);
    add_mapping_pair(map, "future_id", 0);
    add_mapping_pair(map, "task_id", 0);
    add_mapping_string(map, "owner_id", normalized_owner_id.c_str());
    add_mapping_string(map, "target_owner_id", target_owner_id.c_str());
    add_mapping_string(map, "task_type", "lpc_task");
    add_mapping_string(map, "method", method_name.c_str());
    add_mapping_string(map, "target_object", target_name.c_str());
    add_mapping_pair(map, "owner_epoch", static_cast<LPC_INT>(vm_owner_epoch(target)));
    add_mapping_string(map, "executor_mode", "rejected");
    add_mapping_string(map, "route", "owner_executor");
    add_mapping_string(map, "result_policy", "none");
    add_mapping_string(map, "contract_reason", "owner lpc task target owner mismatch");
    add_mapping_string(map, "state", "rejected");
    add_mapping_string(map, "error", "owner lpc task target owner mismatch");
    add_mapping_pair(map, "requires_owner_thread", 0);
    add_mapping_pair(map, "requires_owner_message_completion", 0);
    add_mapping_pair(map, "payload_frozen", 1);
    add_mapping_pair(map, "registered_task", 0);
    add_mapping_pair(map, "frozen_result_required", 0);
    add_mapping_pair(map, "ordinary_lpc_default_closed", 1);
    add_mapping_pair(map, "ordinary_lpc_activation_policy_ready", 1);
    add_mapping_string(map, "ordinary_lpc_activation_policy", "default_closed_explicit_open");
    add_mapping_string(map, "ordinary_lpc_next_blocker", "");
    add_mapping_pair(map, "direct_cross_owner_write", 0);
    add_mapping_owned_mapping(map, "task_contract",
                              owner_task_contract_entry("rejected", "owner_executor", 0, 0, 1,
                                                        "owner lpc task target owner mismatch"));
    return map;
  }

  OwnerMailboxTask task;
  uint64_t task_id;
  auto future_id = owner_trace_store.next_message_id();
  bool notify_owner_thread = false;
  bool queued = false;

  task_id = initialize_owner_task_identity(task, normalized_owner_id.c_str(),
                                           target ? vm_owner_epoch(target) : 0, "lpc_task",
                                           method_name.c_str());
  task.target_object = target_name;
  task.target = target;
  if (task.target) {
    task.has_target_handle = true;
    task.target_handle = vm_object_handle(task.target);
    if (!task.target_handle.object_path.empty()) {
      task.target_object = task.target_handle.object_path;
    }
    owner_object_target_add_ref(task.target, "owner lpc task");
  }
  task_id = task.task_id;

  OwnerFutureRecord future;
  future.future_id = future_id;
  future.target_task_id = task_id;
  future.source_owner_id = normalized_owner_id;
  future.target_owner_id = normalized_owner_id;
  future.message_type = "lpc_task";
  future.payload_key = method_name;
  future.has_target_handle = task.has_target_handle;
  if (task.has_target_handle) {
    future.target_handle = task.target_handle;
  }
  future.state = OwnerFutureState::kPending;
  future.created_at_ms = owner_now_ms();

  bool future_registered = false;
  std::string submission_reason;
  {
    std::lock_guard<std::mutex> lock(owner_runtime_mutex);
    future_registered = owner_future_store.admit_pending(std::move(future));
    if (future_registered) {
      queued = enqueue_owner_task_locked(task, normalized_owner_id, &notify_owner_thread);
    } else {
      submission_reason = "future_store_capacity";
    }
  }
  if (!queued) {
    // Registered-but-unqueued futures are terminalized; unregistered
    // submissions leave no orphaned task behind.
    if (future_registered) {
      complete_owner_future_for_task_locked(task_id, "failed", "", "owner scheduler backpressure");
    }
    release_owner_task_target(&task);
  }
  if (notify_owner_thread) {
    owner_runtime_cv.notify_one();
  }

  auto* map = allocate_mapping(23);
  add_mapping_pair(map, "success", queued ? 1 : 0);
  add_mapping_pair(map, "future_id", static_cast<LPC_INT>(future_registered ? future_id : 0));
  add_mapping_pair(map, "task_id", static_cast<LPC_INT>(queued ? task_id : 0));
  add_mapping_string(map, "owner_id", normalized_owner_id.c_str());
  add_mapping_string(map, "task_type", "lpc_task");
  add_mapping_string(map, "method", method_name.c_str());
  add_mapping_string(map, "target_object", target_name.c_str());
  add_mapping_pair(map, "owner_epoch", static_cast<LPC_INT>(target ? vm_owner_epoch(target) : 0));
  add_mapping_string(map, "executor_mode", descriptor ? descriptor->executor_mode : "rejected");
  add_mapping_string(map, "route", descriptor ? descriptor->route : "owner_executor");
  add_mapping_string(map, "result_policy", descriptor ? descriptor->result_policy : "none");
  add_mapping_string(map, "contract_reason",
                     descriptor ? descriptor->reason : "ordinary LPC remains default closed");
  add_mapping_string(map, "state",
                     queued ? "pending" : (future_registered ? "failed" : "rejected"));
  add_mapping_string(
      map, "error",
      queued ? ""
             : (future_registered ? "owner scheduler backpressure" : submission_reason.c_str()));
  add_mapping_pair(map, "requires_owner_thread", queued ? 1 : 0);
  add_mapping_pair(map, "requires_owner_message_completion", queued ? 1 : 0);
  add_mapping_pair(map, "payload_frozen", 1);
  add_mapping_pair(map, "registered_task", allowed);
  add_mapping_pair(map, "frozen_result_required",
                   descriptor ? descriptor->frozen_result_required : 0);
  add_mapping_pair(map, "ordinary_lpc_default_closed", 1);
  add_mapping_pair(map, "ordinary_lpc_activation_policy_ready", 1);
  add_mapping_string(map, "ordinary_lpc_activation_policy", "default_closed_explicit_open");
  add_mapping_string(map, "ordinary_lpc_next_blocker", "");
  add_mapping_pair(map, "direct_cross_owner_write",
                   descriptor ? descriptor->direct_cross_owner_write : 0);
  if (descriptor) {
    add_mapping_owned_mapping(map, "task_contract", owner_lpc_task_contract_entry(*descriptor));
  } else {
    add_mapping_owned_mapping(map, "task_contract",
                              owner_task_contract_entry("rejected", "owner_executor", 0, 0, 1,
                                                        "ordinary LPC remains default closed"));
  }
  return map;
}

mapping_t* vm_owner_ordinary_lpc_task(object_t* target, const char* owner_id, const char* method,
                                      int explicit_open) {
  auto normalized_owner_id = std::string(normalize_owner_id(owner_id));
  auto method_name = std::string(normalize_task_text(method, ""));
  auto target_name = std::string(owner_object_name(target));
  auto target_owner_id = std::string(normalize_owner_id(target ? vm_owner_id(target) : nullptr));
  const auto* descriptor = find_owner_executor_task_descriptor("ordinary_lpc");

  if (!owner_object_target_admission_ok()) {
    auto* map = allocate_mapping(6);
    add_mapping_pair(map, "success", 0);
    add_mapping_pair(map, "future_id", 0);
    add_mapping_pair(map, "task_id", 0);
    add_mapping_string(map, "task_type", "ordinary_lpc");
    add_mapping_string(map, "state", "rejected");
    add_mapping_string(map, "error", "main_thread_admission_required");
    return map;
  }

  if (!explicit_open || !target || normalized_owner_id != target_owner_id) {
    auto* map = allocate_mapping(29);
    auto* contract =
        owner_task_contract_entry("rejected", "owner_executor", 0, 0, 1,
                                  explicit_open ? "ordinary LPC target owner mismatch"
                                                : "ordinary LPC requires explicit open");
    add_mapping_pair(map, "success", 0);
    add_mapping_pair(map, "future_id", 0);
    add_mapping_pair(map, "task_id", 0);
    add_mapping_string(map, "owner_id", normalized_owner_id.c_str());
    add_mapping_string(map, "target_owner_id", target_owner_id.c_str());
    add_mapping_string(map, "task_type", "ordinary_lpc");
    add_mapping_string(map, "method", method_name.c_str());
    add_mapping_string(map, "target_object", target_name.c_str());
    add_mapping_pair(map, "owner_epoch", static_cast<LPC_INT>(target ? vm_owner_epoch(target) : 0));
    add_mapping_string(map, "executor_mode", "rejected");
    add_mapping_string(map, "route", "owner_executor");
    add_mapping_string(map, "result_policy", "none");
    add_mapping_string(map, "contract_reason",
                       explicit_open ? "ordinary LPC target owner mismatch"
                                     : "ordinary LPC requires explicit open");
    add_mapping_string(map, "state", "rejected");
    add_mapping_string(map, "error",
                       explicit_open ? "ordinary LPC target owner mismatch"
                                     : "ordinary LPC requires explicit open");
    add_mapping_pair(map, "requires_owner_thread", 0);
    add_mapping_pair(map, "requires_owner_message_completion", 0);
    add_mapping_pair(map, "payload_frozen", 1);
    add_mapping_pair(map, "ordinary_lpc_explicit_open", explicit_open ? 1 : 0);
    add_mapping_pair(map, "ordinary_lpc_default_closed", 1);
    add_mapping_pair(map, "ordinary_lpc_activation_policy_ready", 1);
    add_mapping_pair(map, "ordinary_lpc_dispatch_path_ready", 1);
    add_mapping_string(map, "ordinary_lpc_activation_policy", "default_closed_explicit_open");
    add_mapping_string(map, "ordinary_lpc_next_blocker", "");
    add_mapping_pair(map, "frozen_result_required", 0);
    add_mapping_pair(map, "direct_cross_owner_write", 0);
    add_mapping_owned_mapping(map, "task_contract", contract);
    return map;
  }

  OwnerMailboxTask task;
  uint64_t task_id;
  auto future_id = owner_trace_store.next_message_id();
  bool notify_owner_thread = false;
  bool queued = false;

  task_id =
      initialize_owner_task_identity(task, normalized_owner_id.c_str(), vm_owner_epoch(target),
                                     "ordinary_lpc", method_name.c_str());
  task.target_object = target_name;
  task.target = target;
  task.has_target_handle = true;
  task.target_handle = vm_object_handle(task.target);
  if (!task.target_handle.object_path.empty()) {
    task.target_object = task.target_handle.object_path;
  }
  task.ordinary_lpc_explicit_open = true;
  owner_object_target_add_ref(task.target, "owner ordinary lpc task");
  task_id = task.task_id;

  OwnerFutureRecord future;
  future.future_id = future_id;
  future.target_task_id = task_id;
  future.source_owner_id = normalized_owner_id;
  future.target_owner_id = normalized_owner_id;
  future.message_type = "ordinary_lpc";
  future.payload_key = method_name;
  future.has_target_handle = true;
  future.target_handle = task.target_handle;
  future.state = OwnerFutureState::kPending;
  future.created_at_ms = owner_now_ms();

  bool future_registered = false;
  std::string submission_reason;
  {
    std::lock_guard<std::mutex> lock(owner_runtime_mutex);
    future_registered = owner_future_store.admit_pending(std::move(future));
    if (future_registered) {
      queued = enqueue_owner_task_locked(task, normalized_owner_id, &notify_owner_thread);
    } else {
      submission_reason = "future_store_capacity";
    }
  }
  if (!queued) {
    // Registered-but-unqueued futures are terminalized; unregistered
    // submissions leave no orphaned task behind.
    if (future_registered) {
      complete_owner_future_for_task_locked(task_id, "failed", "", "owner scheduler backpressure");
    }
    release_owner_task_target(&task);
  }
  if (notify_owner_thread) {
    owner_runtime_cv.notify_one();
  }

  auto* map = allocate_mapping(29);
  add_mapping_pair(map, "success", queued ? 1 : 0);
  add_mapping_pair(map, "future_id", static_cast<LPC_INT>(future_registered ? future_id : 0));
  add_mapping_pair(map, "task_id", static_cast<LPC_INT>(queued ? task_id : 0));
  add_mapping_string(map, "owner_id", normalized_owner_id.c_str());
  add_mapping_string(map, "target_owner_id", target_owner_id.c_str());
  add_mapping_string(map, "task_type", "ordinary_lpc");
  add_mapping_string(map, "method", method_name.c_str());
  add_mapping_string(map, "target_object", target_name.c_str());
  add_mapping_pair(map, "owner_epoch", static_cast<LPC_INT>(vm_owner_epoch(target)));
  add_mapping_string(map, "executor_mode", descriptor->executor_mode);
  add_mapping_string(map, "route", descriptor->route);
  add_mapping_string(map, "result_policy", "frozen_result_required");
  add_mapping_string(map, "contract_reason", descriptor->reason);
  add_mapping_string(map, "state",
                     queued ? "pending" : (future_registered ? "failed" : "rejected"));
  add_mapping_string(
      map, "error",
      queued ? ""
             : (future_registered ? "owner scheduler backpressure" : submission_reason.c_str()));
  add_mapping_pair(map, "requires_owner_thread", queued ? 1 : 0);
  add_mapping_pair(map, "requires_owner_message_completion", queued ? 1 : 0);
  add_mapping_pair(map, "payload_frozen", 1);
  add_mapping_pair(map, "ordinary_lpc_explicit_open", 1);
  add_mapping_pair(map, "ordinary_lpc_default_closed", 1);
  add_mapping_pair(map, "ordinary_lpc_activation_policy_ready", 1);
  add_mapping_pair(map, "ordinary_lpc_dispatch_path_ready", 1);
  add_mapping_string(map, "ordinary_lpc_activation_policy", "default_closed_explicit_open");
  add_mapping_string(map, "ordinary_lpc_next_blocker", "");
  add_mapping_pair(map, "frozen_result_required", 1);
  add_mapping_pair(map, "direct_cross_owner_write", 0);
  add_mapping_owned_mapping(map, "task_contract", owner_ordinary_lpc_contract_entry(*descriptor));
  return map;
}

uint64_t vm_owner_record_task_trace(const char* owner_id, const char* task_type,
                                    const char* task_key, uint64_t owner_epoch, const char* state) {
  if (!vm_multicore_audit_enabled()) {
    return 0;
  }
  std::lock_guard<std::mutex> lock(owner_runtime_mutex);
  return append_owner_task_trace(0, 0, normalize_owner_id(owner_id), owner_epoch,
                                 normalize_task_text(task_type, "generic"),
                                 normalize_task_text(task_key, ""), state);
}

void record_owner_main_queue_fallback(const OwnerMainTask& task) {
  switch (task.main_task_policy) {
    case VM_OWNER_MAIN_TASK_NORMAL_PATH_FALLBACK:
      owner_normal_path_main_fallback_count.fetch_add(1, std::memory_order_relaxed);
      return;
    case VM_OWNER_MAIN_TASK_OFF_MODE_FALLBACK:
      owner_off_mode_main_fallback_count.fetch_add(1, std::memory_order_relaxed);
      return;
    case VM_OWNER_MAIN_TASK_IO_ADAPTER:
      owner_main_io_adapter_count.fetch_add(1, std::memory_order_relaxed);
      return;
    case VM_OWNER_MAIN_TASK_CLEANUP_ADAPTER:
      owner_main_cleanup_adapter_count.fetch_add(1, std::memory_order_relaxed);
      return;
    case VM_OWNER_MAIN_TASK_EXPLICIT_FALLBACK:
      owner_explicit_main_fallback_count.fetch_add(1, std::memory_order_relaxed);
      return;
  }
  owner_explicit_main_fallback_count.fetch_add(1, std::memory_order_relaxed);
}

uint64_t enqueue_owner_main_task(
    object_t* target, const char* task_type, const char* task_key, std::function<void()> callback,
    std::function<void()> drop_callback, const char* payload_key,
    std::shared_ptr<VMFrozenValue> payload, bool capture_target_handle,
    const char* command_consume_model, const char* command_consume_blocker,
    const char* execution_frame_model, const char* execution_frame_policy,
    bool execution_frame_requires_current_interactive, bool execution_frame_requires_command_giver,
    const char* execution_frame_restore_policy, const char* execution_frame_restore_blocker,
    const char* command_text_snapshot, size_t command_text_snapshot_length,
    VMOwnerMainTaskPolicy policy) {
  if (!target || !callback) {
    return 0;
  }
  if (!owner_object_target_admission_ok()) {
    return 0;
  }

  OwnerMainTask task;
  initialize_owner_task_identity(task, vm_owner_id(target), vm_owner_epoch(target),
                                 normalize_task_text(task_type, "main"), task_key);
  task.target_object = owner_object_name(target);
  task.payload_key = normalize_task_text(payload_key, "");
  task.command_text_snapshot_ready = command_text_snapshot != nullptr;
  if (command_text_snapshot != nullptr) {
    task.command_text_snapshot.assign(command_text_snapshot, command_text_snapshot_length);
  }
  task.command_consume_model = normalize_task_text(command_consume_model, "");
  task.command_consume_blocker = normalize_task_text(command_consume_blocker, "");
  task.command_consume_snapshot_ready = task.command_text_snapshot_ready;
  task.command_consume_executor_ready =
      policy != VM_OWNER_MAIN_TASK_IO_ADAPTER && !task.command_consume_model.empty() &&
      task.command_consume_snapshot_ready && task.command_consume_blocker.empty();
  task.execution_frame_model = normalize_task_text(execution_frame_model, "");
  task.execution_frame_policy = normalize_task_text(execution_frame_policy, "");
  task.execution_frame_restore_policy = normalize_task_text(execution_frame_restore_policy, "");
  task.execution_frame_restore_blocker = normalize_task_text(execution_frame_restore_blocker, "");
  task.execution_frame_requires_current_interactive = execution_frame_requires_current_interactive;
  task.execution_frame_requires_command_giver = execution_frame_requires_command_giver;
  task.execution_frame_restore_ready =
      !task.execution_frame_restore_policy.empty() && task.execution_frame_restore_blocker.empty();
  task.execution_frame_executor_ready =
      policy != VM_OWNER_MAIN_TASK_IO_ADAPTER && task.execution_frame_restore_ready;
  task.main_task_policy = policy;
  task.payload = std::move(payload);
  if (capture_target_handle) {
    task.has_target_handle = true;
    task.target_handle = vm_object_handle(target);
    if (!task.target_handle.object_path.empty()) {
      task.target_object = task.target_handle.object_path;
    }
  }
  task.target = target;
  task.callback = std::move(callback);
  task.drop_callback = std::move(drop_callback);
  owner_object_target_add_ref(target, "owner main task");

  auto task_id = task.task_id;
  record_owner_main_queue_fallback(task);
  {
    std::lock_guard<std::mutex> lock(owner_runtime_mutex);
    append_owner_task_trace(task, "main_queued");
    owner_scheduler_state.enqueue_main_task(std::move(task));
  }
  owner_main_queued.fetch_add(1, std::memory_order_relaxed);
  return task_id;
}

uint64_t vm_owner_enqueue_main_task(object_t* target, const char* task_type, const char* task_key,
                                    std::function<void()> callback,
                                    std::function<void()> drop_callback,
                                    VMOwnerMainTaskPolicy policy) {
  return enqueue_owner_main_task(target, task_type, task_key, std::move(callback),
                                 std::move(drop_callback), nullptr, nullptr, false, nullptr,
                                 nullptr, nullptr, nullptr, false, false, nullptr, nullptr, nullptr,
                                 0, policy);
}

uint64_t vm_owner_dispatch_or_main(object_t* target, const char* task_type, const char* task_key,
                                   VMOwnerDispatchCallbacks callbacks) {
  const bool executor_available = vm_owner_executor_available();
  if (executor_available && callbacks.executor_run) {
    auto task_id = vm_owner_enqueue_executor_task(target, task_type, task_key,
                                                  std::move(callbacks.executor_run),
                                                  std::move(callbacks.executor_drop));
    if (task_id != 0) {
      return task_id;
    }
  }

  auto task_id = vm_owner_enqueue_main_task(
      target, task_type, task_key, std::move(callbacks.main_run), std::move(callbacks.main_drop),
      executor_available ? VM_OWNER_MAIN_TASK_EXPLICIT_FALLBACK
                         : VM_OWNER_MAIN_TASK_OFF_MODE_FALLBACK);
  if (task_id == 0 && callbacks.inline_run) {
    callbacks.inline_run();
  }
  if (callbacks.drain_limit > 0) {
    vm_owner_drain_main_tasks(callbacks.drain_limit);
  }
  return task_id;
}

uint64_t vm_owner_enqueue_main_task_with_payload(
    object_t* target, const char* task_type, const char* task_key, const char* payload_key,
    svalue_t* payload, std::function<void()> callback, std::function<void()> drop_callback,
    const char* execution_frame_model, const char* execution_frame_policy,
    const char* command_consume_model, const char* command_consume_blocker,
    bool execution_frame_requires_current_interactive, bool execution_frame_requires_command_giver,
    const char* execution_frame_restore_policy, const char* execution_frame_restore_blocker,
    const char* command_text_snapshot, size_t command_text_snapshot_length,
    VMOwnerMainTaskPolicy policy) {
  auto frozen_payload = payload ? vm_clone_frozen_value(payload) : nullptr;
  if (payload && !frozen_payload) {
    return 0;
  }
  return enqueue_owner_main_task(
      target, task_type, task_key, std::move(callback), std::move(drop_callback), payload_key,
      std::move(frozen_payload), true, command_consume_model, command_consume_blocker,
      execution_frame_model, execution_frame_policy, execution_frame_requires_current_interactive,
      execution_frame_requires_command_giver, execution_frame_restore_policy,
      execution_frame_restore_blocker, command_text_snapshot, command_text_snapshot_length, policy);
}

uint64_t enqueue_owner_message_main_task_locked(const OwnerMailboxTask& mailbox_task,
                                                object_t* target) {
  if (!owner_object_target_admission_ok()) {
    return 0;
  }
  OwnerMainTask task;
  task.task_id = mailbox_task.task_id;
  task.sequence = mailbox_task.sequence;
  task.owner_id = mailbox_task.owner_id;
  task.owner_epoch = mailbox_task.owner_epoch;
  task.task_type = "owner_message";
  task.task_key = mailbox_task.task_key;
  task.target_object = mailbox_task.target_object;
  task.has_target_handle = mailbox_task.has_target_handle;
  task.target_handle = mailbox_task.target_handle;
  task.payload = mailbox_task.payload;
  task.target = target;
  owner_object_target_add_ref(target, "owner message main task");

  auto task_id = task.task_id;
  append_owner_task_trace(task, "main_queued");
  owner_scheduler_state.enqueue_main_task(std::move(task));
  owner_main_queued.fetch_add(1, std::memory_order_relaxed);
  return task_id;
}

VMOwnerMainDrainResult vm_owner_drain_main_tasks_with_budget(int limit, uint64_t wall_budget_ns) {
  VMOwnerMainDrainResult result;
  if (!vm_context_is_main_thread()) {
    return result;
  }

  {
    std::lock_guard<std::mutex> lock(owner_runtime_mutex);
    if (owner_main_draining) {
      result.remaining_main_tasks = owner_main_queue_total_depth();
      result.remaining_cleanup_tasks = static_cast<int64_t>(
          owner_executor_callback_main_cleanups.size() +
          owner_prepared_callback_cleanup_depth.load(std::memory_order_acquire));
      return result;
    }
    owner_main_draining = true;
  }
  // Engine callback errors unwind through C++ exceptions, so keep the drain
  // and per-task coordinator lifecycle balanced on both normal and error paths.
  struct OwnerMainDrainResetGuard {
    bool armed_{true};

    ~OwnerMainDrainResetGuard() {
      if (!armed_) {
        return;
      }
      std::lock_guard<std::mutex> lock(owner_runtime_mutex);
      owner_main_draining = false;
    }

    void finish_locked() {
      owner_main_draining = false;
      armed_ = false;
    }
  } drain_reset_guard;

  auto started_at_ns = owner_now_ns();
  auto budget = limit <= 0 ? kOwnerExecutorTaskBudget : limit;
  bool wall_budget_reached = false;
  int dispatched = drain_owner_executor_callback_cleanups(budget, started_at_ns, wall_budget_ns,
                                                          &wall_budget_reached);
  while (dispatched < budget) {
    if (wall_budget_reached) {
      break;
    }
    OwnerMainTask task;
    {
      std::lock_guard<std::mutex> lock(owner_runtime_mutex);
      if (!pop_next_main_task(&task, true)) {
        break;
      }
    }
    struct OwnerMainTaskReleaseGuard {
      explicit OwnerMainTaskReleaseGuard(OwnerMainTask* task) : task_(task) {}

      ~OwnerMainTaskReleaseGuard() {
        finish();
      }

      void finish() {
        if (active_owner_held_) {
          active_owner_held_ = false;
          finish_active_main_owner_task(task_->owner_id);
        }
        if (target_ref_held_) {
          target_ref_held_ = false;
          release_owner_main_task_target(task_);
        }
      }

      OwnerMainTask* task_;
      bool active_owner_held_{true};
      bool target_ref_held_{true};
    } task_release_guard(&task);
    auto task_started_at_ns = owner_now_ns();

    auto* target = task.target;
    bool stale = !target || (target->flags & O_DESTRUCTED) ||
                 task.owner_id != vm_owner_id(target) || task.owner_epoch != vm_owner_epoch(target);
    auto is_executor_callback = owner_executor_task_descriptor(task).dispatch_kind ==
                                OwnerExecutorDispatchKind::ExecutorCallback;
    if (stale) {
      const char* callback_stale_state = target && (target->flags & O_DESTRUCTED)
                                             ? "main_executor_callback_destructed"
                                             : "main_executor_callback_stale";
      append_owner_task_trace(
          task, target && (target->flags & O_DESTRUCTED) ? "main_destructed" : "main_stale");
      if (is_executor_callback) {
        append_owner_task_trace(task, callback_stale_state);
      }
      if (target && (target->flags & O_DESTRUCTED)) {
        owner_main_destructed.fetch_add(1, std::memory_order_relaxed);
      } else {
        owner_main_stale.fetch_add(1, std::memory_order_relaxed);
      }
      if (is_executor_callback) {
        auto target_status = task.has_target_handle
                                 ? vm_object_handle_resolve_status(task.target_handle).status
                                 : VMObjectHandleResolveStatus::kInvalidHandle;
        owner_executor_callback_dropped.fetch_add(1, std::memory_order_relaxed);
        record_owner_executor_callback_drop_class(callback_stale_state, target_status);
      }
      if (task.task_type == "owner_message" && task.has_target_handle) {
        auto target_status = vm_object_handle_resolve_status(task.target_handle);
        auto error = stale_target_error(target_status.status);
        complete_owner_main_message_task_threadsafe(task, "failed", "", error.c_str());
      } else if (task.drop_callback) {
        if (is_executor_callback) {
          std::lock_guard<std::mutex> lock(owner_runtime_mutex);
          enqueue_owner_executor_callback_cleanup_locked(task);
        } else {
          task.drop_callback();
        }
      }
    } else {
      append_owner_task_trace(task, "main_dispatched");
      VMOwnerScope owner_scope(vm_context(), task.owner_id.c_str(), task.owner_epoch);
      if (task.task_type == "owner_message" && task.has_target_handle) {
        dispatch_owner_main_message(task);
      } else if (is_executor_callback) {
        append_owner_task_trace(task, "main_executor_callback_dispatched");
        owner_executor_callback_dispatched.fetch_add(1, std::memory_order_relaxed);
        OwnerProgramPin program_pin(target->prog, "owner main callback adapter");
        VMExecutionState execution;
        execution.current_object = target;
        execution.current_prog = target->prog;
        VMExecutionScope execution_scope(vm_context(), execution);
        task.callback();
        append_owner_task_trace(task, "main_executor_callback_completed");
      } else {
        task.callback();
      }
      owner_main_dispatched.fetch_add(1, std::memory_order_relaxed);
    }

    dispatched++;
    task_release_guard.finish();
    auto task_elapsed_ns = owner_now_ns() - task_started_at_ns;
    result.max_main_task_elapsed_ns = std::max(result.max_main_task_elapsed_ns, task_elapsed_ns);
    if (wall_budget_ns > 0 && task_elapsed_ns >= wall_budget_ns) {
      result.main_tasks_exceeding_wall_budget++;
    }
    if (wall_budget_ns > 0 && owner_now_ns() - started_at_ns >= wall_budget_ns) {
      wall_budget_reached = true;
      break;
    }
  }

  result.dispatched = dispatched;
  result.elapsed_ns = owner_now_ns() - started_at_ns;
  {
    std::lock_guard<std::mutex> lock(owner_runtime_mutex);
    result.remaining_main_tasks = owner_main_queue_total_depth();
    result.remaining_cleanup_tasks =
        static_cast<int64_t>(owner_executor_callback_main_cleanups.size() +
                             owner_prepared_callback_cleanup_depth.load(std::memory_order_acquire));
    auto remaining = result.remaining_main_tasks + result.remaining_cleanup_tasks;
    result.task_budget_yielded = remaining > 0 && dispatched >= budget;
    result.wall_budget_yielded = remaining > 0 && wall_budget_reached && dispatched < budget;
    if (result.task_budget_yielded || result.wall_budget_yielded) {
      owner_main_budget_yields.fetch_add(1, std::memory_order_relaxed);
    }
    drain_reset_guard.finish_locked();
  }
  return result;
}

int vm_owner_drain_main_tasks(int limit) {
  return vm_owner_drain_main_tasks_with_budget(limit, 0).dispatched;
}

uint64_t vm_owner_record_access(object_t* source, object_t* target, const char* operation) {
  if (!vm_multicore_audit_enabled()) {
    return 0;
  }
  OwnerAccessTrace trace;
  uint64_t access_id;
  trace.source_owner_epoch = effective_source_owner_epoch(source, target);
  trace.target_owner_epoch = vm_owner_epoch(target);
  trace.source_owner_id = effective_source_owner_id(source, target);
  trace.target_owner_id = vm_owner_id(target);
  trace.source_object = owner_object_name(source);
  trace.target_object = owner_object_name(target);
  trace.operation = normalize_task_text(operation, "access");
  trace.cross_owner = trace.source_owner_id != trace.target_owner_id;
  if (trace.cross_owner) {
    total_cross_owner_accesses.fetch_add(1, std::memory_order_relaxed);
    record_owner_access_policy_counter(
        owner_access_policy_mode(trace.operation.c_str(), trace.cross_owner));
  }
  access_id = owner_trace_store.append_access(std::move(trace));
  return access_id;
}

bool vm_owner_access_fast_bypass(object_t* source, object_t* target) {
  if (!source || !target) {
    return true;
  }
  if (source == target) {
    return true;
  }
  if (!vm_multicore_audit_enabled() && !vm_multicore_enforced()) {
    return true;
  }
  return false;
}

uint64_t vm_owner_record_cross_owner_access(object_t* source, object_t* target,
                                            const char* operation) {
  if (vm_owner_access_fast_bypass(source, target)) {
    return 0;
  }
  if (!source || !target ||
      std::strcmp(effective_source_owner_id(source, target), vm_owner_id(target)) == 0) {
    return 0;
  }
  return vm_owner_record_access(source, target, operation);
}

bool vm_owner_cross_owner_access_blocked(object_t* source, object_t* target,
                                         const char* operation) {
  if (!source || !target || !vm_multicore_enforced()) {
    return false;
  }
  auto source_owner = effective_source_owner_id(source, target);
  auto target_owner = vm_owner_id(target);
  if (std::strcmp(source_owner, target_owner) == 0 || owner_id_is_default(source_owner) ||
      owner_id_is_default(target_owner)) {
    return false;
  }
  auto policy_mode = owner_access_policy_mode(normalize_task_text(operation, "access"), true);
  if (owner_policy_allows_direct_access(policy_mode)) {
    return false;
  }
  total_cross_owner_enforced_blocks.fetch_add(1, std::memory_order_relaxed);
  return true;
}

mapping_t* vm_owner_drain_mailbox(const char* owner_id, int limit) {
  std::string normalized_owner_id = normalize_owner_id(owner_id);
  std::vector<OwnerMailboxTask> drained_tasks;

  {
    std::lock_guard<std::mutex> lock(owner_runtime_mutex);
    auto requested_limit = limit <= 0 ? 0 : static_cast<size_t>(limit);
    drained_tasks = owner_scheduler_state.drain_owner_mailbox(normalized_owner_id, requested_limit);
  }
  for (auto& task : drained_tasks) {
    append_owner_task_trace(task, "drained");
    record_owner_mailbox_task_drained(task);
  }
  total_drained.fetch_add(drained_tasks.size(), std::memory_order_relaxed);

  auto requested = drained_tasks.size();
  auto* tasks = allocate_array(static_cast<int>(requested));

  for (size_t i = 0; i < requested; i++) {
    auto& task = drained_tasks[i];
    if (task.task_type == "owner_message") {
      if (task.has_target_handle) {
        complete_owner_message_task_threadsafe(
            task, "failed", "", "target-handle owner message requires owner executor");
      } else {
        dispatch_owner_message_in_current_context(task);
      }
    } else if (task.task_type == "compute_result") {
      complete_owner_compute_result_task_locked(task);
    } else if (task.task_type == "lpc_task") {
      complete_owner_future_for_task_threadsafe(task.task_id, "failed", "",
                                                "owner lpc task requires owner thread");
    } else if (task.task_type == "ordinary_lpc") {
      complete_owner_future_for_task_threadsafe(task.task_id, "failed", "",
                                                "ordinary lpc task requires owner thread");
    } else if (owner_executor_task_descriptor(task).dispatch_kind ==
               OwnerExecutorDispatchKind::ExecutorCallback) {
      owner_executor_callback_dropped.fetch_add(1, std::memory_order_relaxed);
      if (task.future_target_task_id != 0) {
        complete_owner_future_for_task_threadsafe(task.future_target_task_id, "failed", "",
                                                  "drained");
      }
      schedule_owner_executor_callback_cleanup_on_main(task);
    }
    auto* task_map = owner_mailbox_task_mapping(task);
    tasks->item[i].type = T_MAPPING;
    tasks->item[i].subtype = 0;
    tasks->item[i].u.map = task_map;
    release_owner_task_target(&task);
  }

  int64_t remaining;
  {
    std::lock_guard<std::mutex> lock(owner_runtime_mutex);
    remaining = owner_mailbox_depth(normalized_owner_id);
  }

  auto* map = allocate_mapping(7);
  add_mapping_pair(map, "success", 1);
  add_mapping_string(map, "owner_id", normalized_owner_id.c_str());
  add_mapping_pair(map, "drained", static_cast<LPC_INT>(requested));
  add_mapping_pair(map, "remaining", remaining);
  add_mapping_pair(map, "total_enqueued",
                   static_cast<LPC_INT>(total_enqueued.load(std::memory_order_relaxed)));
  add_mapping_pair(map, "total_drained",
                   static_cast<LPC_INT>(total_drained.load(std::memory_order_relaxed)));
  add_mapping_array(map, "tasks", tasks);
  free_array(tasks);
  return map;
}

mapping_t* vm_owner_purge_mailbox(const char* owner_id) {
  std::string normalized_owner_id = normalize_owner_id(owner_id);
  std::vector<OwnerMailboxTask> purged_tasks;
  int64_t remaining;
  int64_t queue_depth;
  {
    std::lock_guard<std::mutex> lock(owner_runtime_mutex);
    purged_tasks = owner_scheduler_state.remove_owner_mailbox(normalized_owner_id);
    remaining = owner_mailbox_depth(normalized_owner_id);
    queue_depth = owner_mailbox_total_depth();
  }
  auto purged = purged_tasks.size();
  for (const auto& task : purged_tasks) {
    append_owner_task_trace(task, "purged");
  }
  for (auto& task : purged_tasks) {
    if (task.task_type == "owner_message" || task.task_type == "compute_result") {
      auto target_task_id =
          task.future_target_task_id == 0 ? task.task_id : task.future_target_task_id;
      complete_owner_future_for_task_locked(target_task_id, "failed", "", "purged");
    } else if (task.task_type == "lpc_task" || task.task_type == "ordinary_lpc") {
      complete_owner_future_for_task_locked(task.task_id, "failed", "", "purged");
    } else if (owner_executor_task_descriptor(task).dispatch_kind ==
               OwnerExecutorDispatchKind::ExecutorCallback) {
      owner_executor_callback_dropped.fetch_add(1, std::memory_order_relaxed);
      if (task.future_target_task_id != 0) {
        complete_owner_future_for_task_locked(task.future_target_task_id, "failed", "", "purged");
      }
      schedule_owner_executor_callback_cleanup_on_main(task);
    }
    record_owner_mailbox_task_drained(task);
    release_owner_task_target(&task);
  }
  total_drained.fetch_add(purged, std::memory_order_relaxed);

  auto* map = allocate_mapping(7);
  add_mapping_pair(map, "success", 1);
  add_mapping_string(map, "owner_id", normalized_owner_id.c_str());
  add_mapping_pair(map, "purged", static_cast<LPC_INT>(purged));
  add_mapping_pair(map, "remaining", remaining);
  add_mapping_pair(map, "queue_depth", queue_depth);
  add_mapping_pair(map, "total_enqueued",
                   static_cast<LPC_INT>(total_enqueued.load(std::memory_order_relaxed)));
  add_mapping_pair(map, "total_drained",
                   static_cast<LPC_INT>(total_drained.load(std::memory_order_relaxed)));
  return map;
}

mapping_t* vm_owner_schedule(int limit) {
  std::vector<OwnerMailboxTask> scheduled_tasks;
  int64_t remaining;
  int64_t active_owners;
  {
    std::lock_guard<std::mutex> lock(owner_runtime_mutex);
    auto requested =
        limit <= 0 ? static_cast<size_t>(owner_mailbox_total_depth()) : static_cast<size_t>(limit);
    scheduled_tasks.reserve(requested);
    while (scheduled_tasks.size() < requested) {
      OwnerMailboxTask task;
      if (!pop_next_schedulable_task(&task, false)) {
        break;
      }
      scheduled_tasks.push_back(std::move(task));
    }
    remaining = owner_mailbox_total_depth();
    active_owners = owner_mailbox_active_owners();
  }

  auto dispatched = scheduled_tasks.size();
  auto* tasks = allocate_array(static_cast<int>(dispatched));
  size_t task_index = 0;
  for (auto& task : scheduled_tasks) {
    append_owner_task_trace(task, "dispatched");
    if (task.task_type == "owner_message") {
      if (task.has_target_handle) {
        complete_owner_future_for_task_locked(
            task.task_id, "failed", "", "target-handle owner message requires owner executor");
      } else {
        complete_owner_message_task_locked(task);
      }
    } else if (task.task_type == "compute_result") {
      complete_owner_compute_result_task_locked(task);
    } else if (task.task_type == "lpc_task") {
      complete_owner_future_for_task_locked(task.task_id, "failed", "",
                                            "owner lpc task requires owner thread");
    } else if (task.task_type == "ordinary_lpc") {
      complete_owner_future_for_task_locked(task.task_id, "failed", "",
                                            "ordinary lpc task requires owner thread");
    } else if (owner_executor_task_descriptor(task).dispatch_kind ==
               OwnerExecutorDispatchKind::ExecutorCallback) {
      owner_executor_callback_dropped.fetch_add(1, std::memory_order_relaxed);
      if (task.future_target_task_id != 0) {
        complete_owner_future_for_task_locked(task.future_target_task_id, "failed", "",
                                              "main schedule rejected");
      }
      schedule_owner_executor_callback_cleanup_on_main(task);
    }
    record_owner_mailbox_task_drained(task);
    auto* task_map = owner_mailbox_task_mapping(task);
    tasks->item[task_index].type = T_MAPPING;
    tasks->item[task_index].subtype = 0;
    tasks->item[task_index].u.map = task_map;
    release_owner_task_target(&task);
    task_index++;
  }

  tasks->size = static_cast<int>(dispatched);
  total_drained.fetch_add(dispatched, std::memory_order_relaxed);

  auto* map = allocate_mapping(7);
  add_mapping_pair(map, "success", 1);
  add_mapping_pair(map, "dispatched", static_cast<LPC_INT>(dispatched));
  add_mapping_pair(map, "remaining", remaining);
  add_mapping_pair(map, "active_owners", active_owners);
  add_mapping_pair(map, "total_enqueued",
                   static_cast<LPC_INT>(total_enqueued.load(std::memory_order_relaxed)));
  add_mapping_pair(map, "total_drained",
                   static_cast<LPC_INT>(total_drained.load(std::memory_order_relaxed)));
  add_mapping_array(map, "tasks", tasks);
  free_array(tasks);
  return map;
}

mapping_t* vm_owner_mailbox_status(const char* owner_id) {
  std::string normalized_owner_id = normalize_owner_id(owner_id);
  int64_t owner_queue_depth;
  int64_t owner_executor_runnable_depth;
  int64_t owner_executor_safe_depth;
  int64_t owner_main_required_depth;
  int64_t owner_main_queue_depth_value;
  int64_t queue_depth;
  int64_t executor_runnable_depth;
  int64_t executor_safe_depth;
  int64_t main_required_depth;
  int64_t main_queue_depth_value;
  int64_t active_owners;
  int64_t main_active_owners;
  {
    std::lock_guard<std::mutex> lock(owner_runtime_mutex);
    owner_queue_depth = owner_mailbox_depth(normalized_owner_id);
    owner_executor_runnable_depth = owner_executor_runnable_queue_depth(normalized_owner_id);
    owner_executor_safe_depth = owner_executor_safe_queue_depth(normalized_owner_id);
    owner_main_required_depth = owner_main_required_queue_depth(normalized_owner_id);
    owner_main_queue_depth_value = owner_main_queue_depth(normalized_owner_id);
    queue_depth = owner_mailbox_total_depth();
    executor_runnable_depth = owner_executor_runnable_queue_depth();
    executor_safe_depth = owner_executor_safe_queue_depth();
    main_required_depth = owner_main_required_queue_depth();
    main_queue_depth_value = owner_main_queue_total_depth();
    active_owners = owner_mailbox_active_owners();
    main_active_owners = owner_scheduler_state.active_main_owner_count();
  }

  auto* map = allocate_mapping(17);
  add_mapping_pair(map, "success", 1);
  add_mapping_string(map, "owner_id", normalized_owner_id.c_str());
  add_mapping_pair(map, "owner_queue_depth", owner_queue_depth);
  add_mapping_pair(map, "owner_executor_runnable_queue_depth", owner_executor_runnable_depth);
  add_mapping_pair(map, "owner_executor_safe_queue_depth", owner_executor_safe_depth);
  add_mapping_pair(map, "owner_main_required_queue_depth", owner_main_required_depth);
  add_mapping_pair(map, "owner_main_queue_depth", owner_main_queue_depth_value);
  add_mapping_pair(map, "queue_depth", queue_depth);
  add_mapping_pair(map, "executor_runnable_queue_depth", executor_runnable_depth);
  add_mapping_pair(map, "executor_safe_queue_depth", executor_safe_depth);
  add_mapping_pair(map, "main_required_queue_depth", main_required_depth);
  add_mapping_pair(map, "main_queue_depth", main_queue_depth_value);
  add_mapping_pair(map, "active_owners", active_owners);
  add_mapping_pair(map, "main_active_owners", main_active_owners);
  add_mapping_pair(map, "total_enqueued",
                   static_cast<LPC_INT>(total_enqueued.load(std::memory_order_relaxed)));
  add_mapping_pair(map, "total_drained",
                   static_cast<LPC_INT>(total_drained.load(std::memory_order_relaxed)));
  return map;
}

mapping_t* vm_owner_task_trace(int limit) {
  auto snapshot = owner_trace_store.task_snapshot(limit);
  auto requested = snapshot.events.size();
  auto* events = allocate_array(static_cast<int>(requested));

  for (size_t i = 0; i < requested; i++) {
    auto* event_map = owner_task_trace_mapping(snapshot.events[i]);
    events->item[i].type = T_MAPPING;
    events->item[i].subtype = 0;
    events->item[i].u.map = event_map;
  }

  auto* map = allocate_mapping(6);
  add_mapping_pair(map, "success", 1);
  add_mapping_string(map, "trace_kind", "owner_task_trace");
  add_mapping_string(map, "trace_model", "owner_task_lifecycle_trace");
  add_mapping_pair(map, "returned", static_cast<LPC_INT>(requested));
  add_mapping_pair(map, "total_traced", static_cast<LPC_INT>(snapshot.total_traced));
  add_mapping_array(map, "events", events);
  free_array(events);
  return map;
}

mapping_t* vm_owner_executor_trace(int limit) {
  auto snapshot = owner_trace_store.executor_snapshot(limit);
  auto requested = snapshot.events.size();
  auto* events = allocate_array(static_cast<int>(requested));

  for (size_t i = 0; i < requested; i++) {
    auto* event_map = owner_executor_trace_mapping(snapshot.events[i]);
    events->item[i].type = T_MAPPING;
    events->item[i].subtype = 0;
    events->item[i].u.map = event_map;
  }

  auto* map = allocate_mapping(11);
  add_mapping_pair(map, "success", 1);
  add_mapping_string(map, "trace_kind", "owner_executor_trace");
  add_mapping_string(map, "trace_model", "owner_executor_scheduler_trace");
  add_mapping_string(map, "trace_schema", kOwnerExecutorTraceSchemaV2);
  add_mapping_string(map, "owner_task_manifest_schema", kOwnerTaskManifestSchemaV2);
  add_mapping_string(map, "admission_policy", kOwnerTaskAdmissionPolicyV2);
  add_mapping_string(map, "executor_contract_version", kOwnerExecutorContractVersion);
  add_mapping_string(map, "executor_model", "owner_executor");
  add_mapping_pair(map, "returned", static_cast<LPC_INT>(requested));
  add_mapping_pair(map, "total_traced", static_cast<LPC_INT>(snapshot.total_traced));
  add_mapping_array(map, "events", events);
  free_array(events);
  return map;
}

mapping_t* vm_owner_access_trace(int limit) {
  auto snapshot = owner_trace_store.access_snapshot(limit);
  auto requested = snapshot.events.size();
  auto* events = allocate_array(static_cast<int>(requested));

  for (size_t i = 0; i < requested; i++) {
    auto* event_map = owner_access_trace_mapping(snapshot.events[i]);
    events->item[i].type = T_MAPPING;
    events->item[i].subtype = 0;
    events->item[i].u.map = event_map;
  }

  auto* map = allocate_mapping(14);
  add_mapping_pair(map, "success", 1);
  add_mapping_string(map, "trace_kind", "owner_access_trace");
  add_mapping_string(map, "trace_model", "cross_owner_access_policy_trace");
  add_mapping_pair(map, "multicore_mode", vm_multicore_mode());
  add_mapping_string(map, "multicore_mode_name", vm_multicore_mode_name(vm_multicore_mode()));
  add_mapping_pair(
      map, "enforced_blocks",
      static_cast<LPC_INT>(total_cross_owner_enforced_blocks.load(std::memory_order_relaxed)));
  add_mapping_pair(map, "returned", static_cast<LPC_INT>(requested));
  add_mapping_pair(map, "total_traced", static_cast<LPC_INT>(snapshot.total_traced));
  add_mapping_pair(
      map, "cross_owner",
      static_cast<LPC_INT>(total_cross_owner_accesses.load(std::memory_order_relaxed)));
  add_mapping_pair(
      map, "snapshot_required",
      static_cast<LPC_INT>(total_cross_owner_snapshot_accesses.load(std::memory_order_relaxed)));
  add_mapping_pair(
      map, "message_required",
      static_cast<LPC_INT>(total_cross_owner_message_accesses.load(std::memory_order_relaxed)));
  add_mapping_pair(
      map, "rejected_by_default",
      static_cast<LPC_INT>(total_cross_owner_rejected_accesses.load(std::memory_order_relaxed)));
  add_mapping_pair(map, "direct_cross_owner_write", 0);
  add_mapping_array(map, "events", events);
  free_array(events);
  return map;
}

mapping_t* submit_owner_message(const char* source_owner_id, const char* target_owner_id,
                                const char* message_type, const char* payload_key,
                                const VMObjectHandle* target_handle, svalue_t* payload) {
  std::string source_owner = normalize_owner_id(source_owner_id);
  std::string target_owner = target_handle && !target_handle->owner_id.empty()
                                 ? target_handle->owner_id
                                 : normalize_owner_id(target_owner_id);
  std::string normalized_type = normalize_task_text(message_type, "message");
  std::string normalized_payload = normalize_task_text(payload_key, "");
  auto frozen_payload = payload ? vm_clone_frozen_value(payload) : nullptr;
  if (payload && !frozen_payload) {
    auto* map = allocate_mapping(4);
    add_mapping_pair(map, "success", 0);
    add_mapping_pair(map, "frozen_payload", 0);
    add_mapping_string(map, "state", "rejected");
    add_mapping_string(map, "error", "owner payload must be frozen data");
    return map;
  }
  auto message_id = owner_trace_store.next_message_id();

  OwnerMailboxTask task;
  initialize_owner_task_identity(task, target_owner.c_str(),
                                 target_handle ? target_handle->owner_epoch : 0, "owner_message",
                                 normalized_type.c_str());
  task.has_target_handle = target_handle != nullptr;
  task.payload = std::move(frozen_payload);
  if (target_handle) {
    task.target_handle = *target_handle;
    task.target_object = target_handle->object_path;
    // Main-thread admission acquire: resolve + add_ref happen inside one
    // object-store lock domain (no TOCTOU), and the worker only consumes
    // this already-held reference. The worker never mutates plain refcounts:
    // a worker-nested submission is stably rejected here.
    auto admission = vm_object_handle_acquire_status(*target_handle);
    if (admission.status == VMObjectHandleResolveStatus::kMainThreadAdmissionRequired) {
      auto* map = allocate_mapping(6);
      add_mapping_pair(map, "success", 0);
      add_mapping_pair(map, "message_id", 0);
      add_mapping_pair(map, "future_id", 0);
      add_mapping_pair(map, "target_task_id", 0);
      add_mapping_string(map, "state", "rejected");
      add_mapping_string(map, "error", "main_thread_admission_required");
      return map;
    }
    task.target = admission.object;
#ifdef DEBUGMALLOC_EXTENSIONS
    if (task.target) {
      task.target->owner_runtime_refs++;
    }
#endif
  }
  auto target_task_id = task.task_id;
  auto target_status = target_handle ? vm_object_handle_resolve_status(*target_handle).status
                                     : VMObjectHandleResolveStatus::kCurrent;

  OwnerMessageTrace trace;
  trace.message_id = message_id;
  trace.target_task_id = target_task_id;
  trace.source_owner_id = source_owner;
  trace.target_owner_id = target_owner;
  trace.message_type = normalized_type;
  trace.payload_key = normalized_payload;
  trace.state = "message_submitted";
  trace.route = "owner_mailbox";
  trace.target_handle_status = vm_object_handle_resolve_status_name(target_status);
  trace.has_target_handle = target_handle != nullptr;
  trace.requires_owner_mailbox = true;
  trace.requires_owner_main_queue = false;

  OwnerFutureRecord future;
  future.future_id = message_id;
  future.target_task_id = target_task_id;
  future.has_target_handle = target_handle != nullptr;
  if (target_handle) {
    future.target_handle = *target_handle;
  }
  future.source_owner_id = source_owner;
  future.target_owner_id = target_owner;
  future.message_type = normalized_type;
  future.payload_key = normalized_payload;
  future.state = OwnerFutureState::kPending;
  future.created_at_ms = owner_now_ms();

  vm_object_store_record_message(target_owner.c_str(), target_task_id);
  VMObjectHandleResolveResult admission_target;
  if (target_handle) {
    admission_target = vm_object_handle_resolve_status(*target_handle);
  }

  bool notify_owner_thread = false;
  bool enqueued_owner_task = false;
  bool future_registered = false;
  std::string submission_error;
  {
    std::lock_guard<std::mutex> lock(owner_runtime_mutex);
    future_registered = owner_future_store.admit_pending(std::move(future));
    if (!future_registered) {
      // Future-store capacity rejection: no trace, no enqueue. The message
      // index registered above is revoked after the lock.
      submission_error = "future_store_capacity";
    } else {
      owner_trace_store.append_message(std::move(trace));
      if (target_handle) {
        // task.target was acquired on the main thread under the object-store
        // lock domain; it is the authoritative current-check (no TOCTOU).
        if (task.target) {
          enqueued_owner_task = enqueue_owner_task_locked(task, target_owner, &notify_owner_thread);
          if (enqueued_owner_task) {
            owner_trace_store.update_message_route_for_task(
                target_task_id, vm_object_handle_resolve_status_name(admission_target.status), true,
                false, false);
          } else {
            owner_trace_store.update_message_route_for_task(
                target_task_id, "owner_scheduler_backpressure", false, false, false);
            submission_error = "owner scheduler backpressure";
          }
        } else {
          owner_trace_store.update_message_route_for_task(
              target_task_id, vm_object_handle_resolve_status_name(admission_target.status), false,
              false, false);
          submission_error = stale_target_error(admission_target.status);
        }
      } else {
        enqueued_owner_task = enqueue_owner_task_locked(task, target_owner, &notify_owner_thread);
        if (!enqueued_owner_task) {
          owner_trace_store.update_message_route_for_task(
              target_task_id, "owner_scheduler_backpressure", false, false, false);
          submission_error = "owner scheduler backpressure";
        }
      }
    }
  }
  if (!enqueued_owner_task) {
    vm_object_store_remove_message(target_owner.c_str(), target_task_id);
    if (future_registered) {
      complete_owner_future_for_task_locked(target_task_id, "failed", "", submission_error.c_str());
    }
    release_owner_task_target(&task);
  }
  if (notify_owner_thread) {
    owner_runtime_cv.notify_one();
  }

  auto* map = allocate_mapping(20);
  add_mapping_pair(map, "success", future_registered ? 1 : 0);
  add_mapping_pair(map, "message_id", static_cast<LPC_INT>(future_registered ? message_id : 0));
  add_mapping_pair(map, "future_id", static_cast<LPC_INT>(future_registered ? message_id : 0));
  add_mapping_pair(map, "target_task_id",
                   static_cast<LPC_INT>(future_registered ? target_task_id : 0));
  add_mapping_string(map, "state",
                     future_registered ? (enqueued_owner_task ? "pending" : "failed") : "rejected");
  add_mapping_string(map, "error",
                     future_registered ? (enqueued_owner_task ? "" : submission_error.c_str())
                                       : submission_error.c_str());
  add_mapping_string(map, "source_owner_id", source_owner.c_str());
  add_mapping_string(map, "target_owner_id", target_owner.c_str());
  add_mapping_string(map, "message_type", normalized_type.c_str());
  add_mapping_string(map, "payload_key", normalized_payload.c_str());
  add_mapping_pair(map, "requires_owner_mailbox", enqueued_owner_task ? 1 : 0);
  add_mapping_pair(map, "requires_owner_main_queue", 0);
  add_mapping_pair(map, "main_required", 0);
  add_mapping_pair(map, "queued_on_main", 0);
  add_mapping_pair(map, "message_only_cross_owner", 1);
  add_mapping_pair(map, "direct_cross_owner_write", 0);
  add_mapping_pair(map, "payload_frozen", 1);
  add_mapping_pair(map, "has_target_handle", target_handle ? 1 : 0);
  add_mapping_pair(map, "target_handle_current",
                   target_status == VMObjectHandleResolveStatus::kCurrent ? 1 : 0);
  add_mapping_string(map, "target_handle_status",
                     vm_object_handle_resolve_status_name(target_status));
  add_mapping_pair(map, "target_object_id",
                   target_handle ? static_cast<LPC_INT>(target_handle->object_id) : 0);
  add_mapping_string(map, "target_object_path",
                     target_handle ? target_handle->object_path.c_str() : "");
  add_mapping_pair(map, "target_owner_epoch",
                   target_handle ? static_cast<LPC_INT>(target_handle->owner_epoch) : 0);
  return map;
}

mapping_t* vm_owner_submit_message(const char* source_owner_id, const char* target_owner_id,
                                   const char* message_type, const char* payload_key) {
  return submit_owner_message(source_owner_id, target_owner_id, message_type, payload_key, nullptr,
                              nullptr);
}

mapping_t* vm_owner_submit_object_message(const char* source_owner_id,
                                          const VMObjectHandle& target_handle,
                                          const char* message_type, const char* payload_key,
                                          svalue_t* payload) {
  return submit_owner_message(source_owner_id, target_handle.owner_id.c_str(), message_type,
                              payload_key, &target_handle, payload);
}

uint64_t vm_owner_register_compute_future(const char* owner_id, uint64_t worker_task_id,
                                          const char* task_type, const char* payload_key) {
  std::string normalized_owner = normalize_owner_id(owner_id);
  std::string normalized_type = normalize_task_text(task_type, "compute_result");
  std::string normalized_payload = normalize_task_text(payload_key, "");
  auto future_id = owner_trace_store.next_message_id();

  OwnerFutureRecord future;
  future.future_id = future_id;
  future.target_task_id = worker_task_id;
  future.source_owner_id = normalized_owner;
  future.target_owner_id = normalized_owner;
  future.message_type = normalized_type;
  future.payload_key = normalized_payload;
  future.state = OwnerFutureState::kPending;
  future.created_at_ms = owner_now_ms();

  if (!owner_future_store.admit_pending(std::move(future))) {
    return 0;
  }
  return future_id;
}

uint64_t vm_owner_enqueue_compute_result(const char* owner_id, uint64_t worker_task_id,
                                         const char* task_type, const char* state,
                                         const char* result_key, const char* error) {
  return vm_owner_enqueue_compute_result_fields(owner_id, worker_task_id, task_type, state,
                                                result_key, error, nullptr, 0);
}

uint64_t vm_owner_enqueue_compute_result_fields(const char* owner_id, uint64_t worker_task_id,
                                                const char* task_type, const char* state,
                                                const char* result_key, const char* error,
                                                const VMOwnerComputeResultField* fields,
                                                size_t field_count) {
  std::string normalized_owner = normalize_owner_id(owner_id);
  OwnerMailboxTask task;
  const auto* compute_task_key = normalize_task_text(result_key, task_type);
  initialize_owner_task_identity(task, normalized_owner.c_str(), 0, "compute_result",
                                 compute_task_key ? compute_task_key : "");
  task.future_target_task_id = worker_task_id;
  task.future_state = normalize_task_text(state, "completed");
  task.future_error = normalize_task_text(error, "");
  task.compute_result_fields.reserve(field_count);
  for (size_t i = 0; fields && i < field_count; i++) {
    if (!fields[i].key || fields[i].key[0] == '\0') {
      continue;
    }
    OwnerComputeResultField field;
    field.key = fields[i].key;
    field.is_string = fields[i].is_string;
    if (field.is_string) {
      field.string_value = fields[i].string_value ? fields[i].string_value : "";
    } else {
      field.number_value = fields[i].number_value;
    }
    task.compute_result_fields.push_back(std::move(field));
  }

  bool notify_owner_thread = false;
  auto task_id = task.task_id;
  bool queued = false;
  {
    std::lock_guard<std::mutex> lock(owner_runtime_mutex);
    queued = enqueue_owner_task_locked(task, normalized_owner, &notify_owner_thread);
  }
  if (!queued) {
    complete_owner_future_for_task_locked(worker_task_id, "failed", "",
                                          "owner scheduler backpressure");
  }
  if (notify_owner_thread) {
    owner_runtime_cv.notify_one();
  }
  return queued ? task_id : 0;
}

mapping_t* vm_owner_message_trace(int limit) {
  auto snapshot = owner_trace_store.message_snapshot(limit);
  auto requested = snapshot.events.size();
  auto* events = allocate_array(static_cast<int>(requested));

  for (size_t i = 0; i < requested; i++) {
    auto* event_map = owner_message_trace_mapping(snapshot.events[i]);
    events->item[i].type = T_MAPPING;
    events->item[i].subtype = 0;
    events->item[i].u.map = event_map;
  }

  auto* map = allocate_mapping(6);
  add_mapping_pair(map, "success", 1);
  add_mapping_string(map, "trace_kind", "owner_message_trace");
  add_mapping_string(map, "trace_model", "owner_message_lifecycle_trace");
  add_mapping_pair(map, "returned", static_cast<LPC_INT>(requested));
  add_mapping_pair(map, "total_traced", static_cast<LPC_INT>(snapshot.total_traced));
  add_mapping_array(map, "events", events);
  free_array(events);
  return map;
}

mapping_t* vm_owner_future_poll(uint64_t future_id) {
  auto record = owner_future_store.poll(future_id);
  if (!record) {
    auto* map = allocate_mapping(6);
    add_mapping_pair(map, "success", 0);
    add_mapping_pair(map, "future_id", static_cast<LPC_INT>(future_id));
    add_mapping_string(map, "state", "unknown");
    add_mapping_string(map, "error", "unknown future");
    add_mapping_pair(map, "requires_owner_message_completion", 0);
    add_mapping_pair(map, "direct_cross_owner_write", 0);
    return map;
  }
  return owner_future_mapping(*record);
}

VMOwnerFutureState vm_owner_future_state(uint64_t future_id) {
  switch (owner_future_store.state(future_id)) {
    case OwnerFutureState::kPending:
      return VM_OWNER_FUTURE_PENDING;
    case OwnerFutureState::kCompleted:
      return VM_OWNER_FUTURE_COMPLETED;
    case OwnerFutureState::kFailed:
      return VM_OWNER_FUTURE_FAILED;
    case OwnerFutureState::kUnknown:
      return VM_OWNER_FUTURE_UNKNOWN;
  }
  return VM_OWNER_FUTURE_UNKNOWN;
}

bool vm_owner_future_targets_object(uint64_t future_id, object_t* target) {
  if (!target || (target->flags & O_DESTRUCTED)) {
    return false;
  }
  auto record = owner_future_store.poll(future_id);
  if (!record || !record->has_target_handle) {
    return false;
  }
  auto resolved = vm_object_handle_resolve_status(record->target_handle);
  return resolved.status == VMObjectHandleResolveStatus::kCurrent && resolved.object == target;
}

mapping_t* vm_owner_future_take(uint64_t future_id) {
  return vm_owner_future_take(future_id, nullptr);
}

mapping_t* vm_owner_future_take(uint64_t future_id, uint64_t* terminal_at_ns) {
  if (terminal_at_ns) {
    *terminal_at_ns = 0;
  }
  auto result = owner_future_store.take(future_id);
  if (!result.found) {
    auto* map = allocate_mapping(7);
    add_mapping_pair(map, "success", 0);
    add_mapping_pair(map, "future_id", static_cast<LPC_INT>(future_id));
    add_mapping_string(map, "state", "unknown");
    add_mapping_string(map, "error", "unknown future");
    add_mapping_pair(map, "requires_owner_message_completion", 0);
    add_mapping_pair(map, "direct_cross_owner_write", 0);
    add_mapping_pair(map, "consumed", 0);
    return map;
  }

  if (terminal_at_ns) {
    *terminal_at_ns = result.record.terminal_at_ns;
  }
  auto* map = owner_future_mapping(result.record);
  add_mapping_pair(map, "consumed", result.consumed ? 1 : 0);
  return map;
}

VMOwnerFutureStringTakeResult vm_owner_future_take_string(uint64_t future_id) {
  VMOwnerFutureStringTakeResult output;
  if (!vm_context_is_main_thread()) {
    return output;
  }
  auto result = owner_future_store.take(future_id);
  output.found = result.found;
  output.consumed = result.consumed;
  if (!result.found) {
    return output;
  }

  output.terminal_at_ns = result.record.terminal_at_ns;
  if (result.record.state == OwnerFutureState::kPending) {
    output.state = VM_OWNER_FUTURE_PENDING;
  } else if (result.record.state == OwnerFutureState::kCompleted) {
    output.state = VM_OWNER_FUTURE_COMPLETED;
  } else {
    output.state = VM_OWNER_FUTURE_FAILED;
  }
  if (result.record.result && result.record.result->value.type == T_STRING &&
      result.record.result->value.u.string) {
    output.string_result = true;
    output.value.assign(result.record.result->value.u.string,
                        SVALUE_STRLEN(&result.record.result->value));
  } else if (result.record.native_string_result) {
    output.string_result = true;
    output.value = *result.record.native_string_result;
  }
  return output;
}

mapping_t* vm_owner_future_cancel(uint64_t future_id, const char* reason) {
  return mark_owner_future_failed_terminal(
      future_id, normalize_task_text(reason, "future cancelled"), true, false);
}

mapping_t* vm_owner_future_cancel_queued_task(uint64_t future_id, const char* reason) {
  const auto record = owner_future_store.poll(future_id);
  auto* result = mark_owner_future_failed_terminal(
      future_id, normalize_task_text(reason, "future cancelled"), true, false);
  OwnerMailboxTask removed;
  bool queued_task_removed = false;
  std::string queued_task_kind;
  if (record && record->target_task_id != 0) {
    {
      std::lock_guard<std::mutex> lock(owner_runtime_mutex);
      queued_task_removed =
          owner_scheduler_state.remove_owner_task(record->target_task_id, &removed);
    }
    if (queued_task_removed) {
      queued_task_kind = removed.task_kind;
      if (queued_task_kind == "executor_callback") {
        append_owner_task_trace(removed, "executor_callback_cancelled_before_dispatch");
        owner_executor_callback_cancelled_before_dispatch.fetch_add(1, std::memory_order_relaxed);
        owner_executor_callback_dropped.fetch_add(1, std::memory_order_relaxed);
        schedule_owner_executor_callback_cleanup_on_main(removed);
      } else if (queued_task_kind == "owner_message") {
        append_owner_task_trace(removed, "owner_message_cancelled_before_dispatch");
        owner_message_cancelled_before_dispatch.fetch_add(1, std::memory_order_relaxed);
      } else {
        append_owner_task_trace(removed, "queued_task_cancelled_before_dispatch");
        owner_other_task_cancelled_before_dispatch.fetch_add(1, std::memory_order_relaxed);
      }
      record_owner_mailbox_task_drained(removed);
      total_drained.fetch_add(1, std::memory_order_relaxed);
      release_owner_task_target(&removed);
    }
  }
  add_mapping_pair(result, "queued_task_removed", queued_task_removed ? 1 : 0);
  add_mapping_string(result, "queued_task_kind", queued_task_kind.c_str());
  return result;
}

mapping_t* vm_owner_future_timeout(uint64_t future_id, const char* reason) {
  return mark_owner_future_failed_terminal(
      future_id, normalize_task_text(reason, "future timed out"), false, true);
}

mapping_t* vm_owner_record_commit_boundary(const char* source_owner_id, const char* target_owner_id,
                                           const char* operation, uint64_t message_id,
                                           const char* state) {
  auto result = owner_trace_store.append_commit(
      build_owner_commit_trace(source_owner_id, target_owner_id, operation, message_id, state));
  auto* map = allocate_mapping(9);
  add_mapping_pair(map, "success", 1);
  add_mapping_pair(map, "commit_id", static_cast<LPC_INT>(result.commit_id));
  add_mapping_pair(map, "message_id", static_cast<LPC_INT>(result.message_id));
  add_mapping_pair(map, "direct_write", 0);
  add_mapping_string(map, "source_owner_id", result.source_owner_id.c_str());
  add_mapping_string(map, "target_owner_id", result.target_owner_id.c_str());
  add_mapping_string(map, "operation", result.operation.c_str());
  add_mapping_string(map, "state", result.state.c_str());
  add_mapping_pair(map, "commit_boundary_only", 1);
  return map;
}

uint64_t vm_owner_observe_commit_boundary(const char* source_owner_id, const char* target_owner_id,
                                          const char* operation, uint64_t message_id,
                                          const char* state) {
  return owner_trace_store.append_commit_observed(
      build_owner_commit_trace(source_owner_id, target_owner_id, operation, message_id, state));
}

mapping_t* vm_owner_commit_trace(int limit) {
  auto snapshot = owner_trace_store.commit_snapshot(limit);
  auto requested = snapshot.events.size();
  auto* events = allocate_array(static_cast<int>(requested));

  for (size_t i = 0; i < requested; i++) {
    auto* event_map = owner_commit_trace_mapping(snapshot.events[i]);
    events->item[i].type = T_MAPPING;
    events->item[i].subtype = 0;
    events->item[i].u.map = event_map;
  }

  auto* map = allocate_mapping(6);
  add_mapping_pair(map, "success", 1);
  add_mapping_string(map, "trace_kind", "owner_commit_trace");
  add_mapping_string(map, "trace_model", "owner_commit_boundary_trace");
  add_mapping_pair(map, "returned", static_cast<LPC_INT>(requested));
  add_mapping_pair(map, "total_traced", static_cast<LPC_INT>(snapshot.total_traced));
  add_mapping_array(map, "events", events);
  free_array(events);
  return map;
}

void vm_owner_thread_start(int requested_threads) {
  auto thread_count = requested_threads <= 0 ? 1 : requested_threads;
  if (thread_count > 4) {
    thread_count = 4;
  }

  {
    std::lock_guard<std::mutex> lock(owner_runtime_mutex);
    if (owner_thread_stopping || !owner_threads.empty()) {
      return;
    }
    owner_thread_stopping = false;
    owner_threads.reserve(static_cast<size_t>(thread_count));
    for (int i = 0; i < thread_count; i++) {
      owner_threads.emplace_back(owner_thread_loop);
    }
    owner_thread_starts.fetch_add(1, std::memory_order_relaxed);
  }
  owner_runtime_cv.notify_all();
}

void vm_owner_thread_stop() {
  std::vector<std::thread> threads;
  {
    std::lock_guard<std::mutex> lock(owner_runtime_mutex);
    if (owner_thread_stopping) {
      return;
    }
    if (owner_threads.empty()) {
      return;
    }
    owner_thread_stopping = true;
    threads.swap(owner_threads);
  }
  owner_runtime_cv.notify_all();
  for (auto& thread : threads) {
    if (thread.joinable()) {
      thread.join();
    }
  }
  release_deferred_owner_targets_on_main();
  drain_owner_executor_callback_cleanups(0);
  {
    std::lock_guard<std::mutex> lock(owner_runtime_mutex);
    const auto released =
        owner_scheduler_state.release_all_active_owners(owner_task_executor_runnable);
    if (released > 0) {
      owner_executor_owner_releases.fetch_add(static_cast<uint64_t>(released),
                                              std::memory_order_relaxed);
    }
    owner_thread_stopping = false;
    owner_thread_stops.fetch_add(1, std::memory_order_relaxed);
  }
}


#ifdef DEBUGMALLOC_EXTENSIONS
void vm_owner_mark_runtime_refs() {
  OwnerProgramPin::mark_debug_refs();
  std::unordered_set<const VMFrozenValue*> seen;
  {
    std::lock_guard<std::mutex> lock(owner_runtime_mutex);
    owner_scheduler_state.mark_debug_refs(seen);
  }
  owner_trace_store.mark_debug_refs(seen);
  owner_future_store.mark_debug_refs(seen);
}
#endif

// Query object snapshot for safe cross-owner read-only access
// Returns a mapping with basic properties that don't require synchronous call_other
mapping_t* vm_owner_query_object_snapshot(object_t* target, const char* requesting_owner_id) {
  if (!target) {
    return nullptr;
  }

  const char* target_owner_id = vm_owner_id(target);

  // Record this as a snapshot access
  vm_owner_record_cross_owner_access(current_object, target, "snapshot");

  // If same owner or target is default owner, allow direct access
  if (std::strcmp(target_owner_id, requesting_owner_id) == 0 ||
      std::strcmp(target_owner_id, kDefaultOwnerId) == 0) {
    return nullptr;  // Signal that direct access is safe
  }

  // Cross-owner access - return a safe snapshot
  total_cross_owner_snapshot_accesses.fetch_add(1, std::memory_order_relaxed);

  auto* snapshot = allocate_mapping(8);

  // Object identity
  add_mapping_string(snapshot, "object_name", target->obname);
  add_mapping_string(snapshot, "owner_id", target_owner_id);

  // Living status (check flags directly without calling methods)
  int living_flag = (target->flags & O_ENABLE_COMMANDS) ? 1 : 0;
  add_mapping_pair(snapshot, "living", living_flag);

  // Object type flags (check if methods exist without calling them)
  int has_is_npc = 0;
  int has_is_player = 0;
  int has_is_character = 0;

  // Check if methods exist (pass 0 as third argument for local function check)
  if (function_exists("is_npc", target, 0)) {
    has_is_npc = 1;
  }
  if (function_exists("is_player", target, 0)) {
    has_is_player = 1;
  }
  if (function_exists("is_character", target, 0)) {
    has_is_character = 1;
  }

  add_mapping_pair(snapshot, "has_is_npc", has_is_npc);
  add_mapping_pair(snapshot, "has_is_player", has_is_player);
  add_mapping_pair(snapshot, "has_is_character", has_is_character);
  add_mapping_pair(snapshot, "living_flag", living_flag);

  return snapshot;
}

/* ---------------------------------------------------------------------------
 * Helpers shared with owner_status.cc: the status and contract mappings are
 * built in a second translation unit, so the metric wrappers and the task
 * descriptor lookups they call keep external linkage here.
 * ------------------------------------------------------------------------- */

void add_mapping_svalue(mapping_t* map, const char* key, svalue_t* value) {
  svalue_t key_sv{T_STRING, STRING_SHARED, {0}};
  key_sv.u.string = make_shared_string(key ? key : "");
  auto* slot = find_for_insert(map, &key_sv, 1);
  free_svalue(&key_sv, "owner future result key");
  assign_svalue_no_free(slot, value);
}

const char* owner_object_name(object_t* object) {
  return object && object->obname ? object->obname : "";
}

int64_t owner_mailbox_total_depth() {
  return owner_scheduler_state.mailbox_total_depth();
}

int64_t owner_main_queue_total_depth() {
  return owner_scheduler_state.main_queue_total_depth();
}

int64_t owner_pending_future_count() {
  return owner_future_store.pending_count();
}

bool owner_task_executor_runnable(const OwnerMailboxTask& task) {
  if (task.task_type == "owner_message" && task.has_target_handle) {
    return owner_task_target_handle_contract().executor_safe != 0;
  }
  return owner_executor_task_descriptor(task).executor_runnable != 0;
}

bool owner_task_executor_safe(const OwnerMailboxTask& task) {
  if (task.task_type == "owner_message" && task.has_target_handle) {
    return owner_task_target_handle_contract().executor_safe != 0;
  }
  return owner_executor_task_descriptor(task).executor_safe != 0;
}

bool owner_task_requires_main_drain(const OwnerMailboxTask& task) {
  if (task.task_type == "owner_message" && task.has_target_handle) {
    return owner_task_target_handle_contract().main_required != 0;
  }
  return owner_executor_task_descriptor(task).main_required != 0;
}

const OwnerExecutorTaskDescriptor& owner_executor_task_descriptor(const OwnerMailboxTask& task) {
  if (const auto* descriptor = find_owner_executor_task_descriptor(task.task_type)) {
    return *descriptor;
  }
  return owner_generic_executor_task_descriptor();
}

const OwnerExecutorTaskDescriptor& owner_executor_task_descriptor(const OwnerMainTask& task) {
  if (const auto* descriptor = find_owner_executor_task_descriptor(task.task_type)) {
    return *descriptor;
  }
  return owner_generic_executor_task_descriptor();
}

mapping_t* owner_queue_fairness_mapping(const OwnerQueueFairnessSnapshot& snapshot) {
  auto* map = allocate_mapping(23);
  add_mapping_pair(map, "owner_mailbox_owner_count", snapshot.mailbox_owner_count);
  add_mapping_pair(map, "executor_ready_owner_count", snapshot.executor_ready_owner_count);
  add_mapping_pair(map, "executor_claim_blocked_owner_count",
                   snapshot.executor_claim_blocked_owner_count);
  add_mapping_pair(map, "executor_runnable_owner_count", snapshot.executor_runnable_owner_count);
  add_mapping_pair(map, "executor_runnable_claim_blocked_owner_count",
                   snapshot.executor_runnable_claim_blocked_owner_count);
  add_mapping_pair(map, "main_required_only_owner_count", snapshot.main_required_only_owner_count);
  add_mapping_pair(map, "mixed_backlog_owner_count", snapshot.mixed_backlog_owner_count);
  add_mapping_pair(map, "max_owner_backlog", snapshot.max_owner_backlog);
  add_mapping_pair(map, "max_executor_runnable_backlog", snapshot.max_executor_runnable_backlog);
  add_mapping_pair(map, "max_executor_safe_backlog", snapshot.max_executor_safe_backlog);
  add_mapping_pair(map, "max_main_required_backlog", snapshot.max_main_required_backlog);
  add_mapping_pair(map, "owner_main_queue_owner_count", snapshot.main_queue_owner_count);
  add_mapping_pair(map, "main_ready_owner_count", snapshot.main_ready_owner_count);
  add_mapping_pair(map, "main_claim_blocked_owner_count", snapshot.main_claim_blocked_owner_count);
  add_mapping_pair(map, "max_owner_main_queue_depth", snapshot.max_owner_main_queue_depth);
  add_owner_scheduler_backpressure_fields(map, snapshot);
  return map;
}

int64_t owner_executor_runnable_queue_depth() {
  return owner_scheduler_state.mailbox_total_depth_if(owner_task_executor_runnable);
}

int64_t owner_executor_safe_queue_depth() {
  return owner_scheduler_state.mailbox_total_depth_if(owner_task_executor_safe);
}

int64_t owner_main_required_queue_depth() {
  return owner_scheduler_state.mailbox_total_depth_if(owner_task_requires_main_drain);
}

int64_t owner_main_runnable_owner_count() {
  return owner_scheduler_state.main_runnable_owner_count();
}

int64_t owner_runnable_owner_count() {
  return owner_scheduler_state.runnable_owner_count(owner_task_executor_runnable);
}

/* The status mapping reports these queue lengths; the containers themselves are
 * private to this file. */
size_t owner_executor_callback_cleanup_backlog() {
  return owner_executor_callback_main_cleanups.size();
}

size_t owner_deferred_target_release_count() {
  return owner_deferred_target_releases.size();
}

/* State the status mapping reports on, owned here and read by
 * owner_status.cc. */
std::string owner_executor_last_budget_yield_owner;
int64_t owner_executor_last_budget_yield_backlog{0};
int64_t owner_executor_last_budget_yield_safe_backlog{0};
std::atomic<uint64_t> owner_prepared_callback_cleanup_depth{0};
