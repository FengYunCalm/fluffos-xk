#ifndef VM_INTERNAL_OWNER_INTERNAL_H
#define VM_INTERNAL_OWNER_INTERNAL_H

#include <atomic>
#include <cstdint>
#include <deque>
#include <string>
#include <vector>

#include "vm/owner.h"
#include "vm/internal/owner_scheduler_state.h"
#include "vm/internal/owner_task_manifest.h"
#include "vm/internal/owner_trace_store.h"

/* Values shared by owner.cc (scheduler and runtime) and owner_status.cc (the
 * status and contract mappings). They are reported to LPC verbatim, so the
 * schema strings and the queue limits live in one place rather than being
 * spelled out on both sides. */

inline constexpr const char* kDefaultOwnerId = "legacy/main";
inline constexpr int kOwnerExecutorTaskBudget = 32;
inline constexpr int64_t kOwnerSchedulerMaxOwnerQueueDepth = 4096;
inline constexpr int64_t kOwnerSchedulerBackpressureHighWatermark =
    kOwnerSchedulerMaxOwnerQueueDepth * 8 / 10;
inline constexpr const char* kOwnerExecutorContractVersion = "owner_executor_v2";
inline constexpr const char* kOwnerRuntimeBenchmarkSchemaV1 = "owner_runtime_bench_v1";
inline constexpr const char* kOwnerRuntimeStressEntry = "tools/owner-runtime-v4-stress.sh";
inline constexpr const char* kObjectStoreBenchmarkSchemaV1 = "object_store_bench_v1";
inline constexpr const char* kLpcModernRuntimeStressEntry = "tools/lpc-modern-runtime-stress.sh";
inline constexpr const char* kOwnerCallbackDiagnosticsSchemaV1 = "owner_callback_diagnostics_v1";
inline constexpr const char* kOwnerCallbackFailureCodeSchemaV1 = "owner_callback_failure_code_v1";
// Reported by vm_owner_runtime_status() until the observability cleanup (plan
// U5b) retires these keys; they describe the opt-in LPC profile, not the audit
// tool that used to live next to them.
inline constexpr const char* kLpcModernProfileSchemaV1 = "lpc_modern_profile_v1";
inline constexpr const char* kLpcModernProfileModeOptIn = "opt_in_pragma";
inline constexpr const char* kLpcStrictOwnerPolicyV1 = "strict_owner_owner_safe_payloads_v1";
inline constexpr const char* kOwnerCallbackDropReasonSchemaV1 = "owner_callback_drop_reason_v1";
inline constexpr const char* kOwnerCallbackPayloadPolicySchemaV1 =
    "owner_callback_payload_policy_v1";
inline constexpr const char* kOwnerCallbackFailureReasonSchemaV1 =
    "owner_callback_failure_reason_v1";
inline constexpr const char* kOwnerCallbackPayloadPolicyStrictV1 =
    "frozen_payload_or_owner_handle_only";
inline constexpr const char* kOwnerCallbackFailureCodesV1 =
    "owner_scheduler_backpressure,callback_not_allowlisted,callback_invalid_target,owner_epoch_mismatch,"
    "target_destructed,target_stale,admission_rejected,task_dropped";
inline constexpr const char* kOwnerCallbackDropReasonsV1 =
    "none,owner_scheduler_backpressure,callback_not_allowlisted,callback_invalid_target,owner_epoch_mismatch,"
    "target_destructed,target_stale,admission_rejected,task_dropped";
inline constexpr const char* kOwnerCallbackSupportedKinds =
    "heartbeat,call_out,async_callback,dns_callback,socket_callback,gateway_command_execute,ed_callback";
inline constexpr const char* kOwnerExecutorCallbackAllowlistKinds =
    "heartbeat,call_out,async_callback,dns_callback,socket_callback,ed_callback";

inline constexpr const char* kGatewayCommandExecutorActivationBlocker =
    "interactive_command_requires_main_thread_io_adapter";
inline constexpr const char* kProductionGateStatus = "unverified";
inline constexpr const char* kProductionGateBlocker = "current_evidence_not_bound_to_this_binary";

/* State defined in owner.cc that the status mapping reports on. */
extern std::string owner_executor_last_budget_yield_owner;
extern int64_t owner_executor_last_budget_yield_backlog;
extern int64_t owner_executor_last_budget_yield_safe_backlog;
extern std::atomic<uint64_t> owner_prepared_callback_cleanup_depth;
size_t owner_executor_callback_cleanup_backlog();
size_t owner_deferred_target_release_count();

/* Scheduler and metric helpers defined in owner.cc. */
void add_mapping_svalue(mapping_t* map, const char* key, svalue_t* value);
const char* owner_object_name(object_t* object);
int64_t owner_mailbox_total_depth();
int64_t owner_main_queue_total_depth();
int64_t owner_pending_future_count();
bool owner_task_executor_runnable(const OwnerMailboxTask& task);
bool owner_task_executor_safe(const OwnerMailboxTask& task);
bool owner_task_requires_main_drain(const OwnerMailboxTask& task);
const OwnerExecutorTaskDescriptor& owner_executor_task_descriptor(const OwnerMailboxTask& task);
const OwnerExecutorTaskDescriptor& owner_executor_task_descriptor(const OwnerMainTask& task);
mapping_t* owner_queue_fairness_mapping(const OwnerQueueFairnessSnapshot& snapshot);
int64_t owner_executor_runnable_queue_depth();
int64_t owner_executor_safe_queue_depth();
int64_t owner_main_required_queue_depth();
int64_t owner_runnable_owner_count();
int64_t owner_main_runnable_owner_count();

/* Status and contract serialization defined in owner_status.cc. */
void add_mapping_owned_mapping(mapping_t* map, const char* key, mapping_t* value);
mapping_t* owner_task_contract_entry(const char* executor_mode, const char* route,
                                     int executor_safe, int main_required, int rejected,
                                     const char* reason);
mapping_t* owner_lpc_task_contract_entry(const OwnerLpcTaskDescriptor& descriptor);
mapping_t* owner_ordinary_lpc_contract_entry(const OwnerExecutorTaskDescriptor& descriptor);
mapping_t* owner_mailbox_task_mapping(const OwnerMailboxTask& task);
mapping_t* owner_task_trace_mapping(const OwnerTaskTrace& trace);
void add_owner_scheduler_backpressure_fields(mapping_t* map,
                                             const OwnerQueueFairnessSnapshot& snapshot);
long owner_executor_callback_allowlist_count();

#endif /* VM_INTERNAL_OWNER_INTERNAL_H */
