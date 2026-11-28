#include "base/package_api.h"

#include "base/internal/port.h"

#include "vm/context.h"
#include "vm/frozen_value.h"
#include "vm/object_handle.h"
#include "vm/owner.h"
#include "vm/vm.h"
#include "vm/internal/owner_executor.h"
#include "vm/internal/owner_future_store.h"
#include "vm/internal/owner_internal.h"
#include "vm/internal/owner_runtime_coordinator.h"
#include "vm/internal/owner_runtime_metrics.h"
#include "vm/internal/owner_scheduler_state.h"
#include "vm/internal/owner_service_registry.h"
#include "vm/internal/owner_task_manifest.h"
#include "vm/internal/owner_trace_store.h"
#include "vm/internal/lpc_vm_profile.h"
#include "compiler/internal/lpc_source_encoding.h"

#include <array>
#include <atomic>
#include <cstdint>
#include <cstring>
#include <string>
#include <vector>

/* The status and contract mappings describe the scheduler and the future store,
 * but they do not drive them. The singleton accessors are the only handle a
 * second translation unit has, so this file takes the same references owner.cc
 * holds. */
namespace {

OwnerRuntimeMetrics& owner_runtime_metrics = owner_runtime_metrics_instance();
OwnerFutureStore& owner_future_store = owner_future_store_instance();
OwnerSchedulerState& owner_scheduler_state = owner_scheduler_state_instance();
OwnerTraceStore& owner_trace_store = owner_trace_store_instance();
std::mutex& owner_runtime_mutex = owner_runtime_mutex_instance();
bool& owner_thread_stopping = owner_thread_stopping_flag();
std::vector<std::thread>& owner_threads = owner_threads_instance();

/* The status mapping reports every runtime counter by name; owner.cc builds the
 * same aliases from the same macro, so the two files read the metrics the same
 * way instead of spelling out owner_runtime_metrics.<field> a hundred times. */
#define OWNER_RUNTIME_METRIC_ALIAS(name, initial) auto& name = owner_runtime_metrics.name;
OWNER_RUNTIME_METRIC_FIELDS(OWNER_RUNTIME_METRIC_ALIAS)
#undef OWNER_RUNTIME_METRIC_ALIAS

}  // namespace

void add_owner_callback_diagnostic_contract_fields(mapping_t* map) {
  add_mapping_pair(map, "owner_callback_payload_strict_diagnostics_ready", 1);
  add_mapping_string(map, "owner_callback_payload_policy_schema",
                     kOwnerCallbackPayloadPolicySchemaV1);
  add_mapping_string(map, "owner_callback_payload_policy", kOwnerCallbackPayloadPolicyStrictV1);
  add_mapping_string(map, "owner_callback_failure_codes", kOwnerCallbackFailureCodesV1);
  add_mapping_string(map, "owner_callback_drop_reasons", kOwnerCallbackDropReasonsV1);
  add_mapping_pair(map, "owner_callback_human_reason_ready", 1);
  add_mapping_string(map, "owner_callback_failure_reason_schema",
                     kOwnerCallbackFailureReasonSchemaV1);
}
struct VMContextReadinessGate {
  const char* gate;
  const char* model;
  const char* blocker;
  const char* next_action;
  int satisfied;
};

struct GatewayCommandSideEffectReadinessGate {
  const char* gate;
  const char* model;
  const char* blocker;
  const char* next_action;
  const char* state_owner;
  const char* migration_boundary;
  const char* side_effect_class;
  const char* snapshot_policy;
  int snapshot_ready;
  int state_redacted;
  int blocks_activation;
  int satisfied;
};

struct FrozenPayloadContractEntry {
  const char* path;
  const char* input_policy;
  const char* result_policy;
  int uses_shared_validator;
  int top_level_mapping_required;
  int frozen_result_required;
};

struct GatewayOwnerTaskContractEntry {
  const char* task_type;
  const char* task_key;
  const char* executor_mode;
  const char* route;
  const char* owner_scope_model;
  const char* stale_policy;
  const char* payload_key;
  const char* input_payload_policy;
  const char* command_consume_model;
  int command_consume_snapshot_ready;
  int command_consume_executor_ready;
  const char* command_consume_blocker;
  const char* execution_frame_model;
  const char* execution_frame_policy;
  const char* execution_frame_restore_policy;
  const char* execution_frame_restore_blocker;
  int execution_frame_restore_ready;
  int execution_frame_executor_ready;
  int main_required;
  int executor_safe;
  int requires_owner_main_queue;
  int requires_owner_scope;
  int requires_current_interactive;
  int requires_command_giver;
  int ordinary_lpc_ready_required;
  int command_serial_per_owner;
  int requires_target_handle;
  int requires_frozen_payload;
};

constexpr std::array<FrozenPayloadContractEntry, 5> kFrozenPayloadContractEntries = {{
    {"owner_send", "owner_payload", "future_pending_no_result", 1, 1, 0},
    {"owner_call_async", "owner_payload", "frozen_result_required", 1, 1, 1},
    {"owner_publish_snapshot", "owner_payload", "snapshot_only", 1, 1, 0},
    {"worker_snapshot", "worker_value", "owner_future_frozen_result_required", 1, 0, 1},
    {"domain_task", "domain_task_payload", "owner_future_frozen_result_required", 1, 1, 1},
}};

constexpr std::array<const char*, 5> kFrozenPayloadAllowedTypes = {
    {"number", "real", "string", "array", "mapping"}};
constexpr std::array<const char*, 4> kFrozenPayloadRejectedTypes = {
    {"object", "function", "buffer", "class"}};

/* Logon and disconnect are the same event shape: a main-required gateway frame
 * whose only difference is the task key and the payload it carries. */
constexpr GatewayOwnerTaskContractEntry gateway_lifecycle_entry(const char* task_key,
                                                                const char* payload_key) {
  return {"gateway",
          task_key,
          "main_required",
          "direct_main_owner_scope",
          "owner_scope_and_current_interactive",
          "session_owner_resolve_after_exec",
          payload_key,
          "direct_lpc_payload",
          "",
          0,
          0,
          "",
          "gateway_session_lifecycle_frame_v1",
          "owner_scope_current_interactive_command_giver",
          "",
          "",
          0,
          0,
          1,
          0,
          0,
          1,
          1,
          1,
          0,
          1,
          0,
          0};
}

constexpr std::array<GatewayOwnerTaskContractEntry, 4> kGatewayOwnerTaskContracts = {{
    {"gateway",
     "gateway_receive",
     "main_required",
     "owner_main_queue",
     "owner_scope_and_current_interactive",
     "owner_epoch_target_guard",
     "gateway_receive_data",
     "direct_lpc_payload",
     "",
     0,
     0,
     "",
     "gateway_receive_execution_frame_v1",
     "owner_scope_current_interactive_command_giver",
     "",
     "",
     0,
     0,
     1,
     0,
     1,
     1,
     1,
     1,
     0,
     1,
     0,
     0},
    {"gateway",
     "process_user_command",
     "main_required",
     "owner_main_queue",
     "owner_scope_current_interactive_command_giver",
     "owner_epoch_target_guard",
     "gateway_command_input",
     "buffer_metadata_no_raw_command_text",
     "owner_owned_snapshot_main_thread_consume",
     1,
     0,
     kGatewayCommandExecutorActivationBlocker,
     "gateway_command_execution_frame_v1",
     "owner_scope_current_interactive_command_giver",
     "main_thread_vmcontext_scope",
     "",
     1,
     0,
     1,
     0,
     1,
     1,
     1,
     1,
     0,
     1,
     1,
     1},
    gateway_lifecycle_entry("gateway_logon", "gateway_logon_data"),
    gateway_lifecycle_entry("gateway_disconnected", "gateway_disconnect_reason"),
}};

constexpr std::array<VMContextReadinessGate, 7> kGatewayCommandExecutorReadinessGates = {{
    {"owner_epoch_target_handle_guard", "owner_epoch_target_handle_guard", "",
     "keep_stale_command_drop_before_dispatch", 1},
    {"owner_owned_command_snapshot", "gateway_command_text_snapshot", "",
     "keep_command_text_snapshot_private_and_redacted_from_trace", 1},
    {"owner_owned_command_consume", "gateway_command_consume_owner_transfer", "",
     "keep_owner_snapshot_command_consume_private_and_main_thread_bound", 1},
    {"owner_executor_command_consume_entry", "owner_executor_command_consumer", "",
     "keep_command_consume_entry_without_lpc_execution", 1},
    {"owner_executor_frame_restore", "gateway_command_execution_frame_v1", "",
     "keep_gateway_command_frame_restore_without_lpc_execution", 1},
    {"ordinary_lpc_ready", "ordinary_lpc_executor_dispatch", "",
     "keep_generic_lpc_dispatch_explicit_open_only", 1},
    {"gateway_command_executor_activation", "gateway_command_executor_rollout",
     kGatewayCommandExecutorActivationBlocker,
     "keep_guarded_executor_activation_before_production_rollout", 1},
}};

constexpr std::array<GatewayCommandSideEffectReadinessGate, 5>
    kGatewayCommandSideEffectReadinessGates = {{
        {"interactive_buffer_consume", "owner_snapshot_main_thread_consume", "",
         "keep_snapshot_consume_before_executor_activation", "owner_command_snapshot",
         "main_thread_consume_before_executor_activation", "input_buffer_consume",
         "owner_private_command_text_snapshot_v1", 1, 1, 0, 1},
        {"input_to_get_char_state", "interactive_input_callback_state", "",
         "keep_input_callback_state_in_owner_command_frame", "owner_command_frame",
         "owner_command_frame_input_callback_executor", "input_callback_state",
         "redacted_input_to_get_char_state_v1", 1, 1, 0, 1},
        {"process_input_add_action_parser", "interactive_command_parser_state", "",
         "keep_parser_state_in_owner_command_frame", "owner_command_frame",
         "owner_command_parser_context_executor", "parser_command_giver_state",
         "redacted_process_input_add_action_parser_state_v1", 1, 1, 0, 1},
        {"prompt_telnet_reschedule_io", "interactive_output_reschedule_state", "",
         "keep_prompt_telnet_reschedule_in_main_reply_queue_after_owner_command",
         "main_reply_queue_and_network_io", "main_reply_queue_after_owner_command",
         "prompt_telnet_reschedule_io", "redacted_prompt_telnet_reschedule_io_v1", 1, 1, 0, 1},
        {"interactive_mode_flags", "interactive_flags_echo_mxp_ed_state", "",
         "keep_echo_mxp_ed_mode_mutations_in_owner_command_frame", "owner_command_frame",
         "owner_command_frame_mode_delta_executor", "echo_mxp_ed_mode_flags",
         "redacted_interactive_mode_flags_v1", 1, 1, 0, 1},
    }};

constexpr std::array<VMContextReadinessGate, 13> kVMContextOrdinaryLpcReadinessGates = {{
    {"thread_local_vm_context", "thread_local_vm_context", "", "keep_thread_local_context_binding",
     1},
    {"execution_state_contextualized", "vm_context_execution_snapshot", "",
     "keep_execution_state_api_only", 1},
    {"owner_scope_contextualized", "vm_context_owner_scope", "", "keep_owner_scope_api_only", 1},
    {"error_state_contextualized", "vm_context_error_snapshot", "", "keep_error_state_api_only", 1},
    {"off_main_object_store_sync_rejected", "owner_local_object_store", "",
     "keep_sync_rejection_guard", 1},
    {"eval_stack_owner_local", "thread_local_owner_execution_stack", "",
     "keep_eval_stack_synced_to_owner_vm_context", 1},
    {"control_stack_owner_local", "thread_local_owner_control_stack", "",
     "keep_control_stack_synced_to_owner_vm_context", 1},
    {"value_stack_owner_local", "thread_local_owner_value_stack", "",
     "keep_value_stack_synced_to_owner_vm_context", 1},
    {"apply_return_owner_local", "thread_local_owner_apply_return", "",
     "keep_apply_return_synced_to_owner_vm_context", 1},
    {"object_refs_owner_local", "object_handle_boundary", "",
     "keep_cross_owner_object_refs_handle_or_frozen_payload_only", 1},
    {"object_store_owner_local_complete", "owner_local_object_store", "",
     "keep_owner_local_store_canonical_without_global_fallback", 1},
    {"ordinary_lpc_activation_policy", "default_closed_explicit_open_policy", "",
     "keep_default_closed_until_dispatch_path_ready", 1},
    {"ordinary_lpc_dispatch_path", "ordinary_lpc_executor_dispatch", "",
     "keep_generic_dispatch_explicit_open_and_frozen_result_guarded", 1},
}};
struct OwnerStatusSnapshot {
  bool threads_enabled{false};
  size_t thread_count{0};
  bool thread_stopping{false};
  int64_t queue_depth{0};
  int64_t executor_runnable_queue_depth{0};
  int64_t executor_safe_queue_depth{0};
  int64_t main_required_queue_depth{0};
  int64_t runnable_owner_count{0};
  int64_t main_queue_depth{0};
  int64_t main_runnable_owner_count{0};
  int64_t active_owner_count{0};
  int64_t active_main_owner_count{0};
  int64_t active_claim_count{0};
  size_t callback_main_cleanup_backlog{0};
  size_t deferred_target_release_count{0};
  std::string last_budget_yield_owner;
  int64_t last_budget_yield_backlog{0};
  int64_t last_budget_yield_safe_backlog{0};
  uint64_t executor_budget_yields{0};
  uint64_t quiesce_attempts{0};
  uint64_t quiesce_success{0};
  uint64_t quiesce_timeouts{0};
  uint64_t quiesce_admission_rejected{0};
  int64_t pending_futures{0};
  OwnerQueueFairnessSnapshot fairness;
};

OwnerStatusSnapshot owner_status_snapshot_locked() {
  OwnerStatusSnapshot status;
  status.threads_enabled = !owner_threads.empty();
  status.thread_count = owner_threads.size();
  status.thread_stopping = owner_thread_stopping;
  status.queue_depth = owner_mailbox_total_depth();
  status.executor_runnable_queue_depth = owner_executor_runnable_queue_depth();
  status.executor_safe_queue_depth = owner_executor_safe_queue_depth();
  status.main_required_queue_depth = owner_main_required_queue_depth();
  status.runnable_owner_count = owner_runnable_owner_count();
  status.main_queue_depth = owner_main_queue_total_depth();
  status.main_runnable_owner_count = owner_main_runnable_owner_count();
  status.active_owner_count = owner_scheduler_state.active_owner_count();
  status.active_main_owner_count = owner_scheduler_state.active_main_owner_count();
  status.active_claim_count = owner_scheduler_state.active_claim_count();
  status.callback_main_cleanup_backlog =
      owner_executor_callback_cleanup_backlog() +
      owner_prepared_callback_cleanup_depth.load(std::memory_order_acquire);
  status.deferred_target_release_count = owner_deferred_target_release_count();
  status.last_budget_yield_owner = owner_executor_last_budget_yield_owner;
  status.last_budget_yield_backlog = owner_executor_last_budget_yield_backlog;
  status.last_budget_yield_safe_backlog = owner_executor_last_budget_yield_safe_backlog;
  // Read the yield counter under the same lock so callers that need the
  // counter and the recorded owner/backlog observe one consistent snapshot.
  status.executor_budget_yields = owner_executor_budget_yields.load(std::memory_order_relaxed);
  // E3 P1 quiescence counters: take one snapshot under the same lock so
  // related values cannot straddle a worker claim/release.
  const auto coordinator_snapshot = owner_runtime_coordinator().snapshot_locked();
  status.quiesce_attempts = coordinator_snapshot.quiesce_attempts;
  status.quiesce_success = coordinator_snapshot.quiesce_success;
  status.quiesce_timeouts = coordinator_snapshot.quiesce_timeouts;
  status.quiesce_admission_rejected = coordinator_snapshot.admission_rejected;
  status.fairness = owner_scheduler_state.fairness_snapshot(
      owner_task_executor_runnable, owner_task_executor_safe, owner_task_requires_main_drain);
  return status;
}
void add_owner_runtime_v2_status_fields(mapping_t* map, const OwnerStatusSnapshot& status) {
  auto metrics = owner_runtime_metrics.snapshot();
  auto normal_path_main_fallbacks =
      static_cast<LPC_INT>(metrics.owner_normal_path_main_fallback_count);
  add_mapping_pair(map, "owner_runtime_split_ready", 1);
  add_mapping_string(map, "owner_runtime_split_model",
                     "runtime_v4_modules_with_owner_runtime_coordinator");
  add_mapping_pair(map, "owner_runtime_v4_hardening_ready", 1);
  add_mapping_pair(map, "owner_runtime_benchmark_smoke_ready", 1);
  add_mapping_string(map, "owner_runtime_benchmark_schema", kOwnerRuntimeBenchmarkSchemaV1);
  add_mapping_pair(map, "owner_runtime_stress_profile_ready", 1);
  add_mapping_string(map, "owner_runtime_stress_entry", kOwnerRuntimeStressEntry);
  add_mapping_pair(map, "lpc_modern_runtime_stress_ready", 1);
  add_mapping_string(map, "lpc_modern_runtime_stress_entry", kLpcModernRuntimeStressEntry);
  add_mapping_pair(map, "owner_runtime_layering_guard_ready", 1);
  add_mapping_pair(map, "owner_runtime_coordinator_module_ready", 1);
  add_mapping_pair(map, "lpc_modern_profile_ready", 1);
  add_mapping_string(map, "lpc_modern_profile_schema", kLpcModernProfileSchemaV1);
  add_mapping_string(map, "lpc_modern_profile_mode", kLpcModernProfileModeOptIn);
  add_mapping_pair(map, "lpc_vm_profile_ready", 1);
  add_mapping_string(map, "lpc_vm_profile_schema", kLpcVmProfileSchemaV1);
  add_mapping_pair(map, "lpc_vm_profile_default_recording", 0);
  add_mapping_string(map, "lpc_vm_profile_recording_policy", "explicit_current_thread_only");
  add_mapping_pair(map, "lpc_vm_benchmark_smoke_ready", 1);
  add_mapping_string(map, "lpc_vm_benchmark_schema", kLpcVmBenchSchemaV1);
  add_mapping_pair(map, "lpc_vm_hot_path_profile_ready", 1);
  add_mapping_string(map, "lpc_vm_hot_path_profile_model",
                     "opcode_efun_call_other_function_pointer_parser_mapping_string_v1");
  add_mapping_pair(map, "object_store_benchmark_smoke_ready", 1);
  add_mapping_string(map, "object_store_benchmark_schema", kObjectStoreBenchmarkSchemaV1);
  add_mapping_pair(map, "lpc_apply_dispatch_cache_probe_ready", 1);
  add_mapping_pair(map, "lpc_opcode_dispatch_profile_ready", 1);
  add_mapping_pair(map, "lpc_efun_dispatch_profile_ready", 1);
  add_mapping_pair(map, "lpc_call_other_profile_ready", 1);
  add_mapping_pair(map, "lpc_function_pointer_profile_ready", 1);
  add_mapping_pair(map, "lpc_parser_action_profile_ready", 1);
  add_mapping_pair(map, "lpc_mapping_string_profile_ready", 1);
  add_mapping_pair(map, "lpc_dispatch_cache_ready", 1);
  add_mapping_string(map, "lpc_dispatch_cache_model",
                     "apply_dispatch_thread_local_direct_cache_v1");
  add_mapping_pair(map, "lpc_jit_experiment_default_off", 1);
  add_mapping_pair(map, "modern_lpc_pragma_ready", 1);
  add_mapping_pair(map, "strict_owner_pragma_ready", 1);
  add_mapping_string(map, "strict_owner_policy", kLpcStrictOwnerPolicyV1);
  add_mapping_pair(map, "lpc_source_encoding_ready", 1);
  add_mapping_string(map, "lpc_source_encoding_schema", kLpcSourceEncodingSchemaV1);
  add_mapping_string(map, "vm_internal_string_encoding", kLpcInternalStringEncoding);
  add_mapping_pair(map, "session_encoding_contract_ready", 1);
  add_mapping_pair(map, "gateway_encoding_boundary_ready", 1);
  add_mapping_pair(map, "encoding_audit_ready", 1);
  add_mapping_pair(map, "legacy_lpc_default_closed", 1);
  add_mapping_pair(map, "owner_safe_future_api_ready", 1);
  add_mapping_pair(map, "owner_safe_lpc_api_failure_schema_ready", 1);
  add_mapping_string(map, "owner_safe_lpc_api_failure_schema", "owner_safe_lpc_api_failure_v1");
  add_mapping_string(map, "owner_safe_lpc_api_return_fields",
                     "success,ok,code,error,reason,api,trace_id");
  add_mapping_pair(map, "owner_async_api_ready", 1);
  add_mapping_pair(map, "owner_await_poll_adapter_ready", 1);
  add_mapping_pair(map, "owner_await_coroutine_runtime_ready", 0);
  add_mapping_pair(map, "freeze_snapshot_api_ready", 1);
  add_mapping_string(map, "freeze_snapshot_model", "validated_deep_copy");
  add_mapping_pair(map, "lpc_value_object_profile_ready", 1);
  add_mapping_string(map, "lpc_value_object_model", "frozen_snapshot_value_object_v1");
  add_mapping_pair(map, "lpc_value_object_live_lifecycle_member", 0);
  add_mapping_pair(map, "lpc_value_object_cross_owner_payload_safe", 1);
  add_mapping_pair(map, "owner_snapshot_persistence_ready", 1);
  add_mapping_string(map, "owner_snapshot_persistence_model",
                     "owner_snapshot_serialized_payload_v1");
  add_mapping_string(map, "owner_snapshot_persistence_adapter", "main_thread_file_adapter");
  add_mapping_pair(map, "owner_snapshot_direct_save_hot_path_audit_ready", 1);
  add_mapping_pair(map, "owner_commit_api_ready", 1);
  add_mapping_string(map, "owner_commit_model", "owner_commit_boundary_record");
  add_mapping_pair(map, "owner_task_manifest_module_ready", 1);
  add_mapping_pair(map, "owner_trace_store_ready", 1);
  add_mapping_pair(map, "owner_future_store_ready", 1);
  add_mapping_pair(map, "owner_scheduler_state_ready", 1);
  add_mapping_pair(map, "owner_metrics_store_ready", 1);
  add_mapping_pair(map, "object_store_owner_fast_path_ready", 1);
  add_mapping_pair(map, "object_store_global_fallback_on_owner_fast_path", 0);
  add_mapping_pair(map, "object_handle_capability_ready", 1);
  add_mapping_string(map, "object_handle_capability_model", kVMObjectHandleCapabilityModelV1);
  add_mapping_pair(map, "owner_task_manifest_v2_ready", 1);
  add_mapping_string(map, "owner_task_manifest_schema", kOwnerTaskManifestSchemaV2);
  add_mapping_pair(map, "owner_executor_admission_gate_ready", 1);
  add_mapping_pair(map, "owner_callback_admission_unified", 1);
  add_mapping_pair(map, "owner_callback_diagnostics_ready", 1);
  add_mapping_string(map, "owner_callback_diagnostics_schema", kOwnerCallbackDiagnosticsSchemaV1);
  add_mapping_string(map, "owner_callback_failure_code_schema", kOwnerCallbackFailureCodeSchemaV1);
  add_mapping_string(map, "owner_callback_drop_reason_schema", kOwnerCallbackDropReasonSchemaV1);
  add_mapping_pair(map, "owner_callback_allowlist_complete", 1);
  add_mapping_string(map, "owner_callback_supported_kinds", kOwnerCallbackSupportedKinds);
  add_owner_callback_diagnostic_contract_fields(map);
  add_mapping_pair(map, "executor_callback_allowlist_count",
                   owner_executor_callback_allowlist_count());
  add_mapping_string(map, "owner_executor_admission_policy", kOwnerTaskAdmissionPolicyV2);
  add_mapping_pair(map, "owner_executor_admission_accepted",
                   static_cast<LPC_INT>(metrics.owner_executor_admission_accepted));
  add_mapping_pair(map, "owner_executor_admission_rejected",
                   static_cast<LPC_INT>(metrics.owner_executor_admission_rejected));
  add_mapping_pair(map, "owner_executor_admission_dropped",
                   static_cast<LPC_INT>(metrics.owner_executor_admission_dropped));
  // E3 P1 quiescence counters (F1): observable alongside admission stats so
  // "recompile blocked by owner load" is diagnosable. Values come from the
  // lock-held snapshot (owner_status_snapshot_locked), never read unlocked.
  add_mapping_pair(map, "owner_quiesce_attempts", static_cast<LPC_INT>(status.quiesce_attempts));
  add_mapping_pair(map, "owner_quiesce_success", static_cast<LPC_INT>(status.quiesce_success));
  add_mapping_pair(map, "owner_quiesce_timeouts", static_cast<LPC_INT>(status.quiesce_timeouts));
  add_mapping_pair(map, "owner_quiesce_admission_rejected",
                   static_cast<LPC_INT>(status.quiesce_admission_rejected));
  add_mapping_pair(map, "owner_executor_payload_policy_v2_ready", 1);
  add_mapping_pair(map, "owner_executor_trace_schema_v2_ready", 1);
  add_mapping_string(map, "owner_executor_trace_schema", kOwnerExecutorTraceSchemaV2);
  add_mapping_pair(map, "owner_executor_metrics_v2_ready", 1);
  add_mapping_pair(map, "owner_async_stage_timing_ready", 1);
  add_mapping_pair(map, "owner_async_queue_wait_samples",
                   static_cast<LPC_INT>(metrics.owner_async_queue_wait_samples));
  add_mapping_pair(map, "owner_async_queue_wait_total_us",
                   static_cast<LPC_INT>(metrics.owner_async_queue_wait_ns_total / 1000));
  add_mapping_pair(map, "owner_async_queue_wait_max_us",
                   static_cast<LPC_INT>(metrics.owner_async_queue_wait_ns_max / 1000));
  add_mapping_pair(map, "owner_async_lpc_execute_samples",
                   static_cast<LPC_INT>(metrics.owner_async_lpc_execute_samples));
  add_mapping_pair(map, "owner_async_lpc_execute_total_us",
                   static_cast<LPC_INT>(metrics.owner_async_lpc_execute_ns_total / 1000));
  add_mapping_pair(map, "owner_async_lpc_execute_max_us",
                   static_cast<LPC_INT>(metrics.owner_async_lpc_execute_ns_max / 1000));
  add_mapping_pair(
      map, "owner_async_lpc_execute_thread_cpu_total_us",
      static_cast<LPC_INT>(metrics.owner_async_lpc_execute_thread_cpu_ns_total / 1000));
  add_mapping_pair(map, "owner_async_lpc_execute_thread_cpu_unavailable",
                   static_cast<LPC_INT>(metrics.owner_async_lpc_execute_thread_cpu_unavailable));
  add_mapping_pair(map, "owner_async_result_completion_samples",
                   static_cast<LPC_INT>(metrics.owner_async_result_completion_samples));
  add_mapping_pair(map, "owner_async_result_completion_total_us",
                   static_cast<LPC_INT>(metrics.owner_async_result_completion_ns_total / 1000));
  add_mapping_pair(map, "owner_async_result_completion_max_us",
                   static_cast<LPC_INT>(metrics.owner_async_result_completion_ns_max / 1000));
  add_mapping_pair(
      map, "owner_async_result_completion_thread_cpu_total_us",
      static_cast<LPC_INT>(metrics.owner_async_result_completion_thread_cpu_ns_total / 1000));
  add_mapping_pair(
      map, "owner_async_result_completion_thread_cpu_unavailable",
      static_cast<LPC_INT>(metrics.owner_async_result_completion_thread_cpu_unavailable));
  add_mapping_pair(map, "owner_executor_queue_depth_metrics_ready", 1);
  add_mapping_pair(map, "owner_executor_queue_depth", status.queue_depth);
  add_mapping_pair(map, "owner_executor_runnable_queue_depth",
                   status.executor_runnable_queue_depth);
  add_mapping_pair(map, "owner_executor_safe_queue_depth", status.executor_safe_queue_depth);
  add_mapping_pair(map, "owner_executor_main_required_queue_depth",
                   status.main_required_queue_depth);
  add_mapping_pair(map, "owner_executor_future_timeout_cancel_ready", 1);
  add_mapping_pair(map, "owner_executor_future_terminal_take_ready", 1);
  add_mapping_pair(map, "owner_executor_future_timeout",
                   static_cast<LPC_INT>(metrics.owner_executor_future_timeout));
  add_mapping_pair(map, "owner_executor_future_cancelled",
                   static_cast<LPC_INT>(metrics.owner_executor_future_cancelled));
  add_mapping_pair(map, "executor_callback_cancelled_before_dispatch",
                   static_cast<LPC_INT>(metrics.owner_executor_callback_cancelled_before_dispatch));
  add_mapping_pair(map, "owner_message_cancelled_before_dispatch",
                   static_cast<LPC_INT>(metrics.owner_message_cancelled_before_dispatch));
  add_mapping_pair(map, "owner_other_task_cancelled_before_dispatch",
                   static_cast<LPC_INT>(metrics.owner_other_task_cancelled_before_dispatch));
  add_mapping_pair(map, "owner_executor_backpressure_rejected",
                   static_cast<LPC_INT>(metrics.owner_executor_backpressure_rejected));
  add_owner_scheduler_backpressure_fields(map, status.fairness);
  add_mapping_pair(map, "owner_executor_stale_drop",
                   static_cast<LPC_INT>(metrics.owner_executor_stale_drop));
  add_mapping_pair(map, "owner_executor_destructed_drop",
                   static_cast<LPC_INT>(metrics.owner_executor_destructed_drop));
  add_mapping_pair(map, "owner_executor_epoch_mismatch_drop",
                   static_cast<LPC_INT>(metrics.owner_executor_epoch_mismatch_drop));
  add_mapping_pair(map, "owner_executor_context_cleanup_leaks",
                   static_cast<LPC_INT>(metrics.owner_thread_context_leak_detected));
  add_mapping_pair(map, "owner_executor_future_pending_backlog", status.pending_futures);
  add_mapping_pair(map, "owner_future_terminal_records",
                   static_cast<LPC_INT>(owner_future_store.terminal_record_count()));
  add_mapping_pair(map, "owner_future_oldest_terminal_age_ns",
                   static_cast<LPC_INT>(owner_future_store.oldest_terminal_age_ns()));
  add_mapping_pair(map, "owner_future_reaped_terminal",
                   static_cast<LPC_INT>(owner_future_store.reaped_terminal_count()));
  add_mapping_pair(map, "owner_future_capacity_rejects",
                   static_cast<LPC_INT>(owner_future_store.capacity_reject_count()));
  add_mapping_pair(map, "owner_future_byte_rejects",
                   static_cast<LPC_INT>(owner_future_store.byte_reject_count()));
  add_mapping_pair(map, "owner_future_terminal_payload_bytes",
                   static_cast<LPC_INT>(owner_future_store.terminal_payload_bytes()));
  add_mapping_pair(map, "owner_future_peak_terminal_payload_bytes",
                   static_cast<LPC_INT>(owner_future_store.peak_terminal_payload_bytes()));
  add_mapping_pair(map, "owner_future_max_terminal_records",
                   static_cast<LPC_INT>(OwnerFutureStore::kMaxTerminalRecords));
  add_mapping_pair(map, "owner_future_max_pending_records",
                   static_cast<LPC_INT>(OwnerFutureStore::kMaxPendingRecords));
  add_mapping_pair(map, "owner_future_max_single_payload_bytes",
                   static_cast<LPC_INT>(OwnerFutureStore::kMaxSinglePayloadBytes));
  add_mapping_pair(map, "owner_future_max_total_payload_bytes",
                   static_cast<LPC_INT>(OwnerFutureStore::kMaxTotalPayloadBytes));
  add_mapping_pair(map, "owner_executor_socket_release_trace_ready", 1);
  add_mapping_pair(map, "registered_owner_task_domains_ready", 1);
  add_mapping_pair(map, "registered_owner_task_domain_count",
                   static_cast<LPC_INT>(owner_lpc_task_descriptors().size()));
  add_mapping_pair(map, "owner_service_shard_registry_ready", 1);
  add_mapping_string(map, "owner_service_shard_registry_schema",
                     kOwnerServiceShardRegistrySchemaV1);
  add_mapping_pair(map, "owner_service_shard_domain_count",
                   static_cast<LPC_INT>(owner_service_shard_descriptors().size()));
  add_mapping_string(map, "owner_service_shard_domains", owner_service_shard_domain_list().c_str());
  add_mapping_pair(map, "owner_service_registry_lpc_domain_alignment_ready",
                   owner_service_registry_matches_lpc_domains() ? 1 : 0);
  add_mapping_pair(map, "owner_tick_group_scheduler_ready", 1);
  add_mapping_string(map, "owner_tick_group_scheduler_schema", kOwnerTickGroupSchedulerSchemaV1);
  add_mapping_pair(map, "owner_tick_group_count",
                   static_cast<LPC_INT>(owner_tick_group_descriptors().size()));
  add_mapping_string(map, "owner_tick_groups", owner_tick_group_name_list().c_str());
  add_mapping_pair(map, "owner_scheduler_tuning_config_ready", 1);
  add_mapping_string(map, "owner_scheduler_tuning_config_schema",
                     kOwnerSchedulerTuningConfigSchemaV1);
  add_mapping_string(map, "owner_scheduler_tick_group_budget_source", "owner_service_registry");
  add_mapping_pair(map, "owner_scheduler_priority_groups_ready", 1);
  add_mapping_pair(map, "owner_scheduler_tick_group_backpressure_ready", 1);
  add_mapping_pair(map, "owner_scheduler_starvation_guard_ready", 1);
  add_mapping_pair(map, "target_owner_message_executor_ready", 1);
  add_mapping_pair(map, "normal_path_main_fallback_count", normal_path_main_fallbacks);
  add_mapping_pair(map, "normal_path_main_fallback_ready", normal_path_main_fallbacks == 0 ? 1 : 0);
  add_mapping_pair(map, "main_fallback_policy_ready", 1);
  add_mapping_string(map, "main_fallback_classification", "explicit_policy");
  add_mapping_pair(map, "explicit_fallback_count",
                   static_cast<LPC_INT>(metrics.owner_explicit_main_fallback_count));
  add_mapping_pair(map, "off_mode_main_fallback_count",
                   static_cast<LPC_INT>(metrics.owner_off_mode_main_fallback_count));
  add_mapping_pair(map, "main_io_adapter_count",
                   static_cast<LPC_INT>(metrics.owner_main_io_adapter_count));
  add_mapping_pair(map, "main_cleanup_adapter_count",
                   static_cast<LPC_INT>(metrics.owner_main_cleanup_adapter_count));
  add_mapping_pair(map, "session_fifo_contract_ready", 1);
  add_mapping_pair(map, "gateway_io_adapter_only_ready", 1);
  add_mapping_string(map, "gateway_io_boundary", "main_thread_io_adapter");
  add_mapping_pair(map, "gateway_low_overhead_latency_probe_ready", 1);
  add_mapping_string(map, "gateway_latency_probe_source", "gateway_status_internal");
  add_mapping_string(
      map, "gateway_latency_probe_fields",
      "receive_decode,receive_payload_copy,receive_enqueue_to_dispatch,receive_apply,"
      "command_enqueue_to_dispatch,command_execute,"
      "receive_main_queue_depth,deferred_main_drain_wait,"
      "reply_enqueue_to_dispatch,reply_execute,output_enqueue_to_dispatch,output_execute,main_drain");
  add_mapping_pair(map, "callback_payload_strict_ready", 1);
  add_mapping_pair(map, "service_shard_executor_ready", 1);
  add_mapping_pair(map, "domain_task_registry_mudlib_aligned", 1);
  add_mapping_pair(map, "keyed_service_shard_ready", 1);
  add_mapping_pair(map, "hot_path_service_owner_single_point",
                   owner_service_hot_path_service_owner_count());
  add_mapping_pair(map, "hot_path_service_shard_count",
                   owner_service_hot_path_service_shard_count());
  add_mapping_string(map, "owner_service_shard_policy_model", "keyed_service_shard_for_hot_paths");
  add_mapping_pair(map, "target_owner_message_main_fallback", 0);
  add_mapping_pair(map, "production_perfect_contract_ready",
                   normal_path_main_fallbacks == 0 ? 1 : 0);
  add_mapping_pair(map, "facade_only_runtime_claims", 0);
}
array_t* owner_lpc_task_allowlist_array() {
  auto* methods = allocate_array(static_cast<int>(owner_lpc_task_descriptors().size()));
  for (size_t i = 0; i < owner_lpc_task_descriptors().size(); i++) {
    methods->item[i].type = T_STRING;
    methods->item[i].subtype = STRING_SHARED;
    methods->item[i].u.string = make_shared_string(owner_lpc_task_descriptors()[i].method);
  }
  return methods;
}

mapping_t* owner_lpc_task_contract_entry(const OwnerLpcTaskDescriptor& descriptor) {
  auto* map = allocate_mapping(13);
  add_mapping_string(map, "method", descriptor.method);
  add_mapping_string(map, "executor_mode", descriptor.executor_mode);
  add_mapping_string(map, "route", descriptor.route);
  add_mapping_string(map, "result_policy", descriptor.result_policy);
  add_mapping_pair(map, "executor_safe", descriptor.executor_safe);
  add_mapping_pair(map, "main_required", descriptor.main_required);
  add_mapping_pair(map, "rejected", descriptor.rejected);
  add_mapping_pair(map, "requires_target", descriptor.requires_target);
  add_mapping_pair(map, "requires_owner_thread", descriptor.requires_owner_thread);
  add_mapping_pair(map, "requires_owner_message_completion",
                   descriptor.requires_owner_message_completion);
  add_mapping_pair(map, "frozen_result_required", descriptor.frozen_result_required);
  add_mapping_pair(map, "direct_cross_owner_write", descriptor.direct_cross_owner_write);
  add_mapping_string(map, "reason", descriptor.reason);
  return map;
}

mapping_t* owner_task_contract_entry(const char* executor_mode, const char* route,
                                     int executor_safe, int main_required, int rejected,
                                     const char* reason) {
  auto* map = allocate_mapping(6);
  add_mapping_string(map, "executor_mode", executor_mode);
  add_mapping_string(map, "route", route);
  add_mapping_pair(map, "executor_safe", executor_safe);
  add_mapping_pair(map, "main_required", main_required);
  add_mapping_pair(map, "rejected", rejected);
  add_mapping_string(map, "reason", reason);
  return map;
}

mapping_t* owner_ordinary_lpc_contract_entry(const OwnerExecutorTaskDescriptor& descriptor) {
  auto* map = allocate_mapping(15);
  add_mapping_string(map, "executor_mode", descriptor.executor_mode);
  add_mapping_string(map, "route", descriptor.route);
  add_mapping_pair(map, "executor_safe", descriptor.executor_safe);
  add_mapping_pair(map, "main_required", descriptor.main_required);
  add_mapping_pair(map, "rejected", descriptor.rejected);
  add_mapping_string(map, "reason", descriptor.reason);
  add_mapping_string(map, "dispatch_model", "generic_owner_lpc_dispatch");
  add_mapping_string(map, "activation_policy", "default_closed_explicit_open");
  add_mapping_pair(map, "default_closed", 1);
  add_mapping_pair(map, "explicit_open_required", 1);
  add_mapping_pair(map, "requires_target", 1);
  add_mapping_pair(map, "requires_owner_thread", 1);
  add_mapping_pair(map, "requires_owner_message_completion", 1);
  add_mapping_pair(map, "frozen_result_required", 1);
  add_mapping_pair(map, "direct_cross_owner_write", 0);
  return map;
}

mapping_t* owner_executor_task_contract_entry(const OwnerExecutorTaskDescriptor& descriptor) {
  auto* map = allocate_mapping(28);
  const auto& tick_group = owner_tick_group_for_executor_task(descriptor.task_type);
  add_mapping_string(map, "task_type", descriptor.task_type);
  add_mapping_string(map, "contract_key", descriptor.contract_key);
  add_mapping_string(map, "dispatch_kind",
                     owner_executor_dispatch_kind_name(descriptor.dispatch_kind));
  add_mapping_string(map, "executor_mode", descriptor.executor_mode);
  add_mapping_string(map, "route", descriptor.route);
  add_mapping_pair(map, "executor_runnable", descriptor.executor_runnable);
  add_mapping_pair(map, "executor_safe", descriptor.executor_safe);
  add_mapping_pair(map, "main_required", descriptor.main_required);
  add_mapping_pair(map, "rejected", descriptor.rejected);
  add_mapping_pair(map, "requires_owner_mailbox", descriptor.requires_owner_mailbox);
  add_mapping_pair(map, "requires_owner_main_queue", descriptor.requires_owner_main_queue);
  add_mapping_pair(map, "manifest_version", 2);
  add_mapping_string(map, "manifest_schema", kOwnerTaskManifestSchemaV2);
  add_mapping_string(map, "task_kind", owner_executor_dispatch_kind_name(descriptor.dispatch_kind));
  add_mapping_string(map, "admission_policy", kOwnerTaskAdmissionPolicyV2);
  add_mapping_string(map, "payload_policy",
                     owner_manifest_payload_policy(descriptor.dispatch_kind, false, false));
  add_mapping_string(map, "cleanup_policy",
                     owner_manifest_cleanup_policy(descriptor.dispatch_kind, false));
  add_mapping_string(map, "reply_future_policy",
                     owner_manifest_reply_future_policy(descriptor.dispatch_kind));
  add_mapping_string(map, "trace_schema", kOwnerExecutorTraceSchemaV2);
  add_mapping_string(map, "tick_group", tick_group.name);
  add_mapping_pair(map, "scheduler_priority", tick_group.priority);
  add_mapping_pair(map, "scheduler_budget", tick_group.budget);
  add_mapping_pair(map, "scheduler_max_queue_depth", tick_group.max_queue_depth);
  add_mapping_string(map, "backpressure_policy", tick_group.backpressure_policy);
  add_mapping_pair(map, "deadline_required", 0);
  add_mapping_pair(map, "ordinary_lpc_default_closed", 1);
  add_mapping_string(map, "reason", descriptor.reason);
  return map;
}

mapping_t* owner_task_route_contract_entry(const OwnerTaskRouteContract& contract) {
  auto* map = allocate_mapping(8);
  add_mapping_string(map, "executor_mode", contract.executor_mode);
  add_mapping_string(map, "route", contract.route);
  add_mapping_pair(map, "executor_safe", contract.executor_safe);
  add_mapping_pair(map, "main_required", contract.main_required);
  add_mapping_pair(map, "rejected", contract.rejected);
  add_mapping_pair(map, "requires_owner_mailbox", contract.requires_owner_mailbox);
  add_mapping_pair(map, "requires_owner_main_queue", contract.requires_owner_main_queue);
  add_mapping_string(map, "reason", contract.reason);
  return map;
}

array_t* owner_lpc_task_contracts_array() {
  auto* contracts = allocate_array(static_cast<int>(owner_lpc_task_descriptors().size()));
  for (size_t i = 0; i < owner_lpc_task_descriptors().size(); i++) {
    contracts->item[i].type = T_MAPPING;
    contracts->item[i].subtype = 0;
    contracts->item[i].u.map = owner_lpc_task_contract_entry(owner_lpc_task_descriptors()[i]);
  }
  return contracts;
}

array_t* owner_executor_task_contracts_array() {
  auto* contracts = allocate_array(static_cast<int>(owner_executor_task_descriptors().size()));
  for (size_t i = 0; i < owner_executor_task_descriptors().size(); i++) {
    contracts->item[i].type = T_MAPPING;
    contracts->item[i].subtype = 0;
    contracts->item[i].u.map =
        owner_executor_task_contract_entry(owner_executor_task_descriptors()[i]);
  }
  return contracts;
}

bool owner_main_callback_descriptor(const OwnerExecutorTaskDescriptor& descriptor) {
  return descriptor.dispatch_kind == OwnerExecutorDispatchKind::ExecutorCallback &&
         descriptor.main_required != 0 && descriptor.requires_owner_main_queue != 0;
}

array_t* owner_executor_callback_contracts_array() {
  size_t callback_count = 0;
  for (const auto& descriptor : owner_executor_task_descriptors()) {
    if (owner_main_callback_descriptor(descriptor)) {
      callback_count++;
    }
  }

  auto* contracts = allocate_array(static_cast<int>(callback_count));
  size_t index = 0;
  for (const auto& descriptor : owner_executor_task_descriptors()) {
    if (!owner_main_callback_descriptor(descriptor)) {
      continue;
    }
    contracts->item[index].type = T_MAPPING;
    contracts->item[index].subtype = 0;
    contracts->item[index].u.map = owner_executor_task_contract_entry(descriptor);
    index++;
  }
  return contracts;
}

long owner_executor_callback_allowlist_count() {
  long callback_count = 0;
  for (const auto& descriptor : owner_executor_task_descriptors()) {
    if (owner_main_callback_descriptor(descriptor)) {
      callback_count++;
    }
  }
  return callback_count;
}

// One row per failure kind: the code and the human reason live together, so a
// new kind cannot be added with one of the two. Classification reads the trace
// event label and the admission state; the first matching rule wins.
struct OwnerTaskFailureRule {
  const char* code;
  const char* reason;
};

constexpr OwnerTaskFailureRule kOwnerTaskBackpressure{
    "owner_scheduler_backpressure", "owner queue depth reached the scheduler backpressure limit"};
constexpr OwnerTaskFailureRule kOwnerTaskCallbackNotAllowlisted{
    "callback_not_allowlisted",
    "callback task kind is not registered in the owner executor allowlist"};
constexpr OwnerTaskFailureRule kOwnerTaskCallbackInvalidTarget{
    "callback_invalid_target",
    "callback target handle could not be resolved before executor admission"};
constexpr OwnerTaskFailureRule kOwnerTaskEpochMismatch{
    "owner_epoch_mismatch", "target owner epoch no longer matches the captured callback handle"};
constexpr OwnerTaskFailureRule kOwnerTaskTargetDestructed{
    "target_destructed", "target object was destructed before callback dispatch"};
constexpr OwnerTaskFailureRule kOwnerTaskTargetStale{
    "target_stale", "target handle became stale before callback dispatch"};
constexpr OwnerTaskFailureRule kOwnerTaskAdmissionRejected{
    "admission_rejected", "owner executor admission rejected the task"};
constexpr OwnerTaskFailureRule kOwnerTaskDropped{
    "task_dropped", "owner executor dropped the task before callback dispatch"};

const OwnerTaskFailureRule* owner_task_failure_rule(const std::string& state,
                                                    OwnerAdmissionState admission_state) {
  switch (admission_state) {
    case OwnerAdmissionState::kRejectedBackpressure:
      return &kOwnerTaskBackpressure;
    case OwnerAdmissionState::kRejectedCallbackNotAllowlisted:
      return &kOwnerTaskCallbackNotAllowlisted;
    case OwnerAdmissionState::kDroppedCallbackInvalidTarget:
      return &kOwnerTaskCallbackInvalidTarget;
    case OwnerAdmissionState::kUnset:
    case OwnerAdmissionState::kAccepted:
    case OwnerAdmissionState::kAcceptedDispatchRejected:
      break;
  }
  // The trace label is caller-supplied text, so the remaining reason keywords are
  // matched in precedence order instead of by an exhaustive table.
  if (state == "backpressure_rejected") {
    return &kOwnerTaskBackpressure;
  }
  if (state.find("epoch_mismatch") != std::string::npos) {
    return &kOwnerTaskEpochMismatch;
  }
  if (state.find("destructed") != std::string::npos) {
    return &kOwnerTaskTargetDestructed;
  }
  if (state.find("stale") != std::string::npos) {
    return &kOwnerTaskTargetStale;
  }
  if (state.find("rejected") != std::string::npos) {
    return &kOwnerTaskAdmissionRejected;
  }
  if (state.find("dropped") != std::string::npos) {
    return &kOwnerTaskDropped;
  }
  return nullptr;
}

const char* owner_task_failure_code(const std::string& state, OwnerAdmissionState admission_state) {
  const auto* rule = owner_task_failure_rule(state, admission_state);
  return rule ? rule->code : "";
}

const char* owner_task_failure_reason(const std::string& state,
                                      OwnerAdmissionState admission_state) {
  const auto* rule = owner_task_failure_rule(state, admission_state);
  return rule ? rule->reason : "";
}

const char* owner_task_drop_reason(const std::string& state, OwnerAdmissionState admission_state) {
  const auto* rule = owner_task_failure_rule(state, admission_state);
  return rule ? rule->code : "none";
}

void add_mapping_owned_mapping(mapping_t* map, const char* key, mapping_t* value) {
  svalue_t value_sv{T_MAPPING, 0, {0}};
  value_sv.u.map = value;
  add_mapping_svalue(map, key, &value_sv);
  free_mapping(value);
}

mapping_t* vm_context_readiness_gate_mapping(const VMContextReadinessGate& gate) {
  auto* map = allocate_mapping(5);
  add_mapping_string(map, "gate", gate.gate);
  add_mapping_string(map, "model", gate.model);
  add_mapping_pair(map, "satisfied", gate.satisfied);
  add_mapping_string(map, "blocker", gate.blocker);
  add_mapping_string(map, "next_action", gate.next_action);
  return map;
}

mapping_t* gateway_command_side_effect_readiness_gate_mapping(
    const GatewayCommandSideEffectReadinessGate& gate) {
  auto* map = allocate_mapping(12);
  add_mapping_string(map, "gate", gate.gate);
  add_mapping_string(map, "model", gate.model);
  add_mapping_pair(map, "satisfied", gate.satisfied);
  add_mapping_string(map, "blocker", gate.blocker);
  add_mapping_string(map, "next_action", gate.next_action);
  add_mapping_string(map, "state_owner", gate.state_owner);
  add_mapping_string(map, "migration_boundary", gate.migration_boundary);
  add_mapping_string(map, "side_effect_class", gate.side_effect_class);
  add_mapping_string(map, "snapshot_policy", gate.snapshot_policy);
  add_mapping_pair(map, "snapshot_ready", gate.snapshot_ready);
  add_mapping_pair(map, "state_redacted", gate.state_redacted);
  add_mapping_pair(map, "blocks_activation", gate.blocks_activation);
  return map;
}

array_t* vm_context_readiness_gates_array() {
  auto* gates = allocate_array(static_cast<int>(kVMContextOrdinaryLpcReadinessGates.size()));
  for (size_t i = 0; i < kVMContextOrdinaryLpcReadinessGates.size(); i++) {
    gates->item[i].type = T_MAPPING;
    gates->item[i].subtype = 0;
    gates->item[i].u.map =
        vm_context_readiness_gate_mapping(kVMContextOrdinaryLpcReadinessGates[i]);
  }
  return gates;
}

array_t* gateway_command_executor_readiness_gates_array() {
  auto* gates = allocate_array(static_cast<int>(kGatewayCommandExecutorReadinessGates.size()));
  for (size_t i = 0; i < kGatewayCommandExecutorReadinessGates.size(); i++) {
    gates->item[i].type = T_MAPPING;
    gates->item[i].subtype = 0;
    gates->item[i].u.map =
        vm_context_readiness_gate_mapping(kGatewayCommandExecutorReadinessGates[i]);
  }
  return gates;
}

long gateway_command_executor_satisfied_readiness_gate_count() {
  long count = 0;
  for (const auto& gate : kGatewayCommandExecutorReadinessGates) {
    if (gate.satisfied) {
      count++;
    }
  }
  return count;
}

array_t* gateway_command_side_effect_readiness_gates_array() {
  auto* gates = allocate_array(static_cast<int>(kGatewayCommandSideEffectReadinessGates.size()));
  for (size_t i = 0; i < kGatewayCommandSideEffectReadinessGates.size(); i++) {
    gates->item[i].type = T_MAPPING;
    gates->item[i].subtype = 0;
    gates->item[i].u.map = gateway_command_side_effect_readiness_gate_mapping(
        kGatewayCommandSideEffectReadinessGates[i]);
  }
  return gates;
}

long gateway_command_side_effect_satisfied_readiness_gate_count() {
  long count = 0;
  for (const auto& gate : kGatewayCommandSideEffectReadinessGates) {
    if (gate.satisfied) {
      count++;
    }
  }
  return count;
}

long gateway_command_side_effect_snapshot_ready_gate_count() {
  long count = 0;
  for (const auto& gate : kGatewayCommandSideEffectReadinessGates) {
    if (gate.snapshot_ready) {
      count++;
    }
  }
  return count;
}

mapping_t* gateway_command_activation_contract_entry(
    const OwnerExecutorTaskDescriptor& descriptor) {
  auto* map = owner_task_contract_entry(descriptor.executor_mode, descriptor.route,
                                        descriptor.executor_safe, descriptor.main_required,
                                        descriptor.rejected, descriptor.reason);
  const auto gate_count = static_cast<long>(kGatewayCommandSideEffectReadinessGates.size());
  const auto satisfied_gates = gateway_command_side_effect_satisfied_readiness_gate_count();
  const auto snapshot_ready_gates = gateway_command_side_effect_snapshot_ready_gate_count();
  add_mapping_pair(map, "side_effect_snapshot_gate_count", gate_count);
  add_mapping_pair(map, "side_effect_snapshot_ready_count", snapshot_ready_gates);
  add_mapping_pair(map, "side_effect_observability_ready",
                   snapshot_ready_gates == gate_count ? 1 : 0);
  add_mapping_pair(map, "side_effect_activation_ready", satisfied_gates == gate_count ? 1 : 0);
  add_mapping_string(map, "activation_blocker", kGatewayCommandExecutorActivationBlocker);
  return map;
}

array_t* string_array_from_contract(const std::array<const char*, 5>& values) {
  auto* array = allocate_array(static_cast<int>(values.size()));
  for (size_t i = 0; i < values.size(); i++) {
    array->item[i].type = T_STRING;
    array->item[i].subtype = STRING_SHARED;
    array->item[i].u.string = make_shared_string(values[i]);
  }
  return array;
}

array_t* string_array_from_contract(const std::array<const char*, 4>& values) {
  auto* array = allocate_array(static_cast<int>(values.size()));
  for (size_t i = 0; i < values.size(); i++) {
    array->item[i].type = T_STRING;
    array->item[i].subtype = STRING_SHARED;
    array->item[i].u.string = make_shared_string(values[i]);
  }
  return array;
}

mapping_t* frozen_payload_contract_entry(const FrozenPayloadContractEntry& entry) {
  auto* map = allocate_mapping(6);
  add_mapping_string(map, "path", entry.path);
  add_mapping_string(map, "input_policy", entry.input_policy);
  add_mapping_string(map, "result_policy", entry.result_policy);
  add_mapping_pair(map, "uses_shared_validator", entry.uses_shared_validator);
  add_mapping_pair(map, "top_level_mapping_required", entry.top_level_mapping_required);
  add_mapping_pair(map, "frozen_result_required", entry.frozen_result_required);
  return map;
}

array_t* frozen_payload_contract_entries_array() {
  auto* entries = allocate_array(static_cast<int>(kFrozenPayloadContractEntries.size()));
  for (size_t i = 0; i < kFrozenPayloadContractEntries.size(); i++) {
    entries->item[i].type = T_MAPPING;
    entries->item[i].subtype = 0;
    entries->item[i].u.map = frozen_payload_contract_entry(kFrozenPayloadContractEntries[i]);
  }
  return entries;
}

mapping_t* frozen_payload_contract_mapping() {
  auto* map = allocate_mapping(15);
  add_mapping_pair(map, "contract_version", 1);
  add_mapping_string(map, "validator", "vm_frozen_value_safe");
  add_mapping_pair(map, "deep_copy", 1);
  add_mapping_pair(map, "max_depth", 8);
  add_mapping_pair(map, "mapping_keys_must_be_strings", 1);
  add_mapping_pair(map, "top_level_owner_payload_must_be_mapping", 1);
  add_mapping_pair(map, "arrays_allowed", 1);
  add_mapping_pair(map, "mappings_allowed", 1);
  add_mapping_pair(map, "object_allowed", 0);
  add_mapping_pair(map, "function_allowed", 0);
  add_mapping_pair(map, "buffer_allowed", 0);
  add_mapping_pair(map, "class_allowed", 0);
  auto* allowed = string_array_from_contract(kFrozenPayloadAllowedTypes);
  add_mapping_array(map, "allowed_types", allowed);
  free_array(allowed);
  auto* rejected = string_array_from_contract(kFrozenPayloadRejectedTypes);
  add_mapping_array(map, "rejected_types", rejected);
  free_array(rejected);
  auto* paths = frozen_payload_contract_entries_array();
  add_mapping_array(map, "paths", paths);
  free_array(paths);
  return map;
}

mapping_t* gateway_owner_task_contract_entry(const GatewayOwnerTaskContractEntry& entry) {
  auto* map = allocate_mapping(28);
  add_mapping_string(map, "task_type", entry.task_type);
  add_mapping_string(map, "task_key", entry.task_key);
  add_mapping_string(map, "executor_mode", entry.executor_mode);
  add_mapping_string(map, "route", entry.route);
  add_mapping_string(map, "owner_scope_model", entry.owner_scope_model);
  add_mapping_string(map, "stale_policy", entry.stale_policy);
  add_mapping_string(map, "payload_key", entry.payload_key);
  add_mapping_string(map, "input_payload_policy", entry.input_payload_policy);
  add_mapping_string(map, "command_consume_model", entry.command_consume_model);
  add_mapping_pair(map, "command_consume_snapshot_ready", entry.command_consume_snapshot_ready);
  add_mapping_pair(map, "command_consume_executor_ready", entry.command_consume_executor_ready);
  add_mapping_string(map, "command_consume_blocker", entry.command_consume_blocker);
  add_mapping_string(map, "execution_frame_model", entry.execution_frame_model);
  add_mapping_string(map, "execution_frame_policy", entry.execution_frame_policy);
  add_mapping_string(map, "execution_frame_restore_policy", entry.execution_frame_restore_policy);
  add_mapping_pair(map, "execution_frame_restore_ready", entry.execution_frame_restore_ready);
  add_mapping_string(map, "execution_frame_restore_blocker", entry.execution_frame_restore_blocker);
  add_mapping_pair(map, "execution_frame_executor_ready", entry.execution_frame_executor_ready);
  add_mapping_pair(map, "main_required", entry.main_required);
  add_mapping_pair(map, "executor_safe", entry.executor_safe);
  add_mapping_pair(map, "requires_owner_main_queue", entry.requires_owner_main_queue);
  add_mapping_pair(map, "requires_owner_scope", entry.requires_owner_scope);
  add_mapping_pair(map, "requires_current_interactive", entry.requires_current_interactive);
  add_mapping_pair(map, "requires_command_giver", entry.requires_command_giver);
  add_mapping_pair(map, "ordinary_lpc_ready_required", entry.ordinary_lpc_ready_required);
  add_mapping_pair(map, "command_serial_per_owner", entry.command_serial_per_owner);
  add_mapping_pair(map, "requires_target_handle", entry.requires_target_handle);
  add_mapping_pair(map, "requires_frozen_payload", entry.requires_frozen_payload);
  return map;
}

array_t* gateway_owner_task_contract_entries_array() {
  auto* entries = allocate_array(static_cast<int>(kGatewayOwnerTaskContracts.size()));
  for (size_t i = 0; i < kGatewayOwnerTaskContracts.size(); i++) {
    entries->item[i].type = T_MAPPING;
    entries->item[i].subtype = 0;
    entries->item[i].u.map = gateway_owner_task_contract_entry(kGatewayOwnerTaskContracts[i]);
  }
  return entries;
}

mapping_t* gateway_owner_task_contract_mapping() {
  auto* map = allocate_mapping(136);
  add_mapping_pair(map, "contract_version", 1);
  add_mapping_string(map, "input_model", "owner_executor_with_main_fallback");
  add_mapping_string(map, "command_payload_model", "gateway_command_buffer_metadata_v1");
  add_mapping_string(map, "command_input_source", "interactive_text_buffer");
  add_mapping_string(map, "command_text_snapshot_policy", "owner_private_redacted_from_trace");
  add_mapping_pair(map, "command_text_snapshot_ready", 1);
  add_mapping_string(map, "command_input_callback_state_policy",
                     "redacted_input_to_get_char_state_v1");
  add_mapping_pair(map, "command_input_callback_snapshot_ready", 1);
  add_mapping_string(map, "command_input_callback_frame_model",
                     "owner_command_frame_input_callback_detach_v1");
  add_mapping_pair(map, "command_input_callback_frame_detach_ready", 1);
  add_mapping_pair(map, "command_input_callback_frame_executor_ready", 1);
  add_mapping_string(map, "command_input_callback_apply_frame_model",
                     "owner_command_frame_input_callback_apply");
  add_mapping_string(map, "command_input_callback_apply_frame_task_type",
                     "interactive_input_callback");
  add_mapping_pair(map, "command_input_callback_apply_frame_ready", 1);
  add_mapping_pair(map, "command_input_callback_apply_frame_executor_ready", 1);
  add_mapping_string(map, "command_input_callback_mode_delta_model",
                     "owner_command_frame_input_callback_mode_delta");
  add_mapping_pair(map, "command_input_callback_mode_delta_ready", 1);
  add_mapping_pair(map, "command_input_callback_mode_delta_executor_ready", 1);
  add_mapping_string(map, "command_input_callback_blocker", "");
  add_mapping_string(map, "process_input_apply_frame_model",
                     "owner_command_frame_process_input_apply");
  add_mapping_string(map, "process_input_apply_frame_task_type", "interactive_command_parser");
  add_mapping_pair(map, "process_input_apply_frame_ready", 1);
  add_mapping_pair(map, "process_input_apply_frame_executor_ready", 1);
  add_mapping_string(map, "process_input_add_action_parser_frame_model",
                     "owner_command_parser_context_v1");
  add_mapping_pair(map, "process_input_add_action_parser_frame_ready", 1);
  add_mapping_pair(map, "process_input_add_action_parser_frame_executor_ready", 1);
  add_mapping_string(map, "process_input_add_action_parser_blocker", "");
  add_mapping_string(map, "command_executor_blocker", kGatewayCommandExecutorActivationBlocker);
  add_mapping_pair(map, "gateway_command_execute_ready", 1);
  add_mapping_string(map, "gateway_command_execute_task_type", "gateway_command_execute");
  add_mapping_string(map, "gateway_command_execute_route", "owner_main_queue_io_adapter");
  add_mapping_string(map, "gateway_command_execute_fallback_route", "");
  add_mapping_string(map, "gateway_command_execute_policy",
                     "main_thread_io_adapter_until_interactive_detached");
  add_mapping_string(map, "command_consume_model", "owner_owned_snapshot_main_thread_consume");
  add_mapping_pair(map, "command_consume_snapshot_ready", 1);
  add_mapping_pair(map, "command_consume_executor_ready", 0);
  add_mapping_string(map, "command_consume_blocker", kGatewayCommandExecutorActivationBlocker);
  add_mapping_string(map, "command_reply_queue_model", "main_reply_queue_after_owner_command");
  add_mapping_string(map, "command_reply_queue_task_type", "command_reply");
  add_mapping_string(map, "command_reply_queue_task_key", "prompt_telnet_reschedule_io");
  add_mapping_string(map, "command_reply_queue_side_effects", "prompt_telnet_reschedule_io");
  add_mapping_pair(map, "command_reply_queue_ready", 1);
  add_mapping_pair(map, "command_reply_queue_main_required", 1);
  add_mapping_string(map, "command_reply_write_prompt_apply_frame_model",
                     "owner_command_frame_write_prompt_apply");
  add_mapping_string(map, "command_reply_write_prompt_apply_frame_task_type", "command_reply");
  add_mapping_pair(map, "command_reply_write_prompt_apply_frame_ready", 1);
  add_mapping_pair(map, "command_reply_write_prompt_apply_frame_executor_ready", 0);
  add_mapping_string(map, "command_mode_delta_model", "owner_command_frame_mode_delta");
  add_mapping_string(map, "command_mode_delta_localecho_restore_boundary",
                     "main_reply_queue_after_command_consume");
  add_mapping_pair(map, "command_mode_delta_localecho_restore_ready", 1);
  add_mapping_string(map, "interactive_mode_localecho_restore_model",
                     "owner_command_frame_localecho_restore");
  add_mapping_string(map, "interactive_mode_localecho_restore_task_type", "interactive_mode_flags");
  add_mapping_pair(map, "interactive_mode_localecho_restore_ready", 1);
  add_mapping_pair(map, "interactive_mode_localecho_restore_executor_ready", 1);
  add_mapping_string(map, "command_mode_delta_terminal_mode_task_type", "command_mode_delta");
  add_mapping_string(
      map, "command_mode_delta_terminal_mode_task_keys",
      "get_char_linemode_restore,single_char_escape_linemode,single_char_escape_charmode_restore");
  add_mapping_string(map, "command_mode_delta_terminal_mode_boundary",
                     "main_mode_delta_queue_after_command_consume");
  add_mapping_pair(map, "command_mode_delta_terminal_mode_ready", 1);
  add_mapping_pair(map, "command_mode_delta_ready", 1);
  add_mapping_string(map, "interactive_mode_mxp_tag_filter_model",
                     "owner_command_frame_mxp_tag_filter");
  add_mapping_string(map, "interactive_mode_mxp_tag_filter_task_type", "interactive_mode_flags");
  add_mapping_pair(map, "interactive_mode_mxp_tag_filter_ready", 1);
  add_mapping_pair(map, "interactive_mode_mxp_tag_filter_executor_ready", 1);
  add_mapping_string(map, "interactive_mode_ed_command_model", "owner_command_frame_ed_command");
  add_mapping_string(map, "interactive_mode_ed_command_task_type", "interactive_mode_flags");
  add_mapping_pair(map, "interactive_mode_ed_command_ready", 1);
  add_mapping_pair(map, "interactive_mode_ed_command_executor_ready", 1);
  add_mapping_string(map, "raw_input_trace_policy", "no_raw_command_text_in_trace");
  add_mapping_string(map, "command_execution_frame_model", "gateway_command_execution_frame_v1");
  add_mapping_string(map, "command_execution_frame_policy",
                     "owner_scope_current_interactive_command_giver");
  add_mapping_string(map, "command_execution_frame_restore_policy", "main_thread_vmcontext_scope");
  add_mapping_pair(map, "command_execution_frame_restore_ready", 1);
  add_mapping_string(map, "command_execution_frame_restore_blocker", "");
  add_mapping_pair(map, "command_execution_frame_executor_ready", 0);
  add_mapping_string(map, "command_stale_guard", "owner_epoch_target_handle_guard");
  add_mapping_string(map, "command_stale_trace_state", "main_stale");
  add_mapping_string(map, "command_stale_target_status", "owner_epoch_mismatch");
  add_mapping_pair(map, "gateway_command_execute_stale_drop_ready", 1);
  add_mapping_pair(map, "gateway_command_execute_context_cleanup_ready", 1);
  add_mapping_pair(map, "gateway_command_execute_session_revalidate_ready", 1);
  add_mapping_pair(map, "gateway_command_execute_reply_queue_main_ready", 1);
  add_mapping_string(map, "command_executor_readiness_gate_model",
                     "all_gates_required_before_owner_executor");
  add_mapping_string(map, "command_executor_next_gate", "");
  add_mapping_string(map, "command_executor_next_blocker", "");
  add_mapping_pair(map, "command_executor_readiness_gate_count",
                   static_cast<long>(kGatewayCommandExecutorReadinessGates.size()));
  const auto command_executor_satisfied_gates =
      gateway_command_executor_satisfied_readiness_gate_count();
  add_mapping_pair(map, "command_executor_satisfied_gate_count", command_executor_satisfied_gates);
  add_mapping_pair(map, "command_executor_blocked_gate_count",
                   static_cast<long>(kGatewayCommandExecutorReadinessGates.size()) -
                       command_executor_satisfied_gates);
  auto* command_executor_gates = gateway_command_executor_readiness_gates_array();
  add_mapping_array(map, "command_executor_readiness_gates", command_executor_gates);
  free_array(command_executor_gates);
  add_mapping_string(map, "command_side_effect_readiness_gate_model",
                     "all_side_effect_gates_required_before_activation");
  const auto command_side_effect_gate_count =
      static_cast<long>(kGatewayCommandSideEffectReadinessGates.size());
  add_mapping_pair(map, "command_side_effect_readiness_gate_count", command_side_effect_gate_count);
  const auto command_side_effect_satisfied_gates =
      gateway_command_side_effect_satisfied_readiness_gate_count();
  const auto command_side_effect_snapshot_ready_gates =
      gateway_command_side_effect_snapshot_ready_gate_count();
  add_mapping_pair(map, "command_side_effect_satisfied_gate_count",
                   command_side_effect_satisfied_gates);
  add_mapping_pair(map, "command_side_effect_blocked_gate_count",
                   command_side_effect_gate_count - command_side_effect_satisfied_gates);
  add_mapping_pair(map, "command_side_effect_snapshot_gate_count", command_side_effect_gate_count);
  add_mapping_pair(map, "command_side_effect_snapshot_ready_count",
                   command_side_effect_snapshot_ready_gates);
  add_mapping_pair(
      map, "command_side_effect_observability_ready",
      command_side_effect_snapshot_ready_gates == command_side_effect_gate_count ? 1 : 0);
  add_mapping_pair(map, "command_side_effect_activation_ready",
                   command_side_effect_satisfied_gates == command_side_effect_gate_count ? 1 : 0);
  auto* command_side_effect_gates = gateway_command_side_effect_readiness_gates_array();
  add_mapping_array(map, "command_side_effect_readiness_gates", command_side_effect_gates);
  free_array(command_side_effect_gates);
  add_mapping_pair(map, "ordinary_lpc_ready_required", 0);
  add_mapping_pair(map, "main_required", 0);
  add_mapping_pair(map, "fallback_main_required", 1);
  add_mapping_pair(map, "task_count", static_cast<long>(kGatewayOwnerTaskContracts.size()));
  auto* tasks = gateway_owner_task_contract_entries_array();
  add_mapping_array(map, "tasks", tasks);
  free_array(tasks);
  add_mapping_string(map, "next_blocker", kProductionGateBlocker);
  add_mapping_string(map, "next_blocker_chain", "production_gate_evidence_required");
  return map;
}

long vm_context_satisfied_readiness_gate_count() {
  long count = 0;
  for (const auto& gate : kVMContextOrdinaryLpcReadinessGates) {
    if (gate.satisfied) {
      count++;
    }
  }
  return count;
}

mapping_t* vm_context_contract_mapping() {
  auto* contract = allocate_mapping(71);
  const int owner_thread_vm_enabled = FLUFFOS_OWNER_THREAD_VM != 0;
  add_mapping_pair(contract, "contract_version", 1);
  add_mapping_string(
      contract, "context_model",
      owner_thread_vm_enabled ? "thread_local_vm_context" : "single_thread_vm_context");
  add_mapping_string(contract, "execution_state_model", "vm_context_execution_snapshot");
  add_mapping_string(contract, "owner_state_model", "vm_context_owner_scope");
  add_mapping_string(contract, "error_state_model", "vm_context_error_snapshot");
  add_mapping_string(contract, "object_store_model", "owner_local_object_store");
  add_mapping_string(contract, "object_store_off_main_policy", "owner_local_lookup_only");
  add_mapping_pair(contract, "ordinary_lpc_ready", 1);
  add_mapping_string(contract, "ordinary_lpc_blocker", "");
  add_mapping_pair(contract, "controlled_lpc_ready", 1);
  add_mapping_string(contract, "controlled_lpc_policy", "descriptor_manifest_only");
  add_mapping_string(contract, "eval_stack_model",
                     owner_thread_vm_enabled ? "thread_local_owner_execution_stack"
                                             : "single_thread_execution_stack");
  add_mapping_pair(contract, "eval_stack_thread_local", owner_thread_vm_enabled);
  add_mapping_pair(contract, "eval_stack_owner_bound_on_executor", 1);
  add_mapping_pair(contract, "eval_stack_cleared_after_task", 1);
  add_mapping_pair(contract, "eval_stack_owner_local", 1);
  add_mapping_string(
      contract, "control_stack_model",
      owner_thread_vm_enabled ? "thread_local_owner_control_stack" : "single_thread_control_stack");
  add_mapping_pair(contract, "control_stack_thread_local", owner_thread_vm_enabled);
  add_mapping_pair(contract, "control_stack_owner_bound_on_executor", 1);
  add_mapping_pair(contract, "control_stack_cleared_after_task", 1);
  add_mapping_pair(contract, "control_stack_owner_local", 1);
  add_mapping_string(
      contract, "value_stack_model",
      owner_thread_vm_enabled ? "thread_local_owner_value_stack" : "single_thread_value_stack");
  add_mapping_pair(contract, "value_stack_thread_local", owner_thread_vm_enabled);
  add_mapping_pair(contract, "value_stack_lvalue_refs_cleared_after_task", 1);
  add_mapping_pair(contract, "value_stack_owner_bound_on_executor", 1);
  add_mapping_pair(contract, "value_stack_cleared_after_task", 1);
  add_mapping_pair(contract, "value_stack_owner_local", 1);
  add_mapping_string(
      contract, "apply_return_model",
      owner_thread_vm_enabled ? "thread_local_owner_apply_return" : "single_thread_apply_return");
  add_mapping_pair(contract, "apply_return_thread_local", owner_thread_vm_enabled);
  add_mapping_pair(contract, "apply_return_owner_bound_on_executor", 1);
  add_mapping_pair(contract, "apply_return_cleared_after_task", 1);
  add_mapping_pair(contract, "apply_return_owner_local", 1);
  add_mapping_pair(contract, "sprintf_state_thread_local", owner_thread_vm_enabled);
  add_mapping_pair(contract, "sprintf_format_buffers_static_free", 1);
  add_mapping_string(contract, "object_refs_model", "object_handle_boundary");
  add_mapping_pair(contract, "object_refs_owner_local", 1);
  add_mapping_string(contract, "cross_owner_object_refs_policy",
                     "object_handle_or_frozen_payload_only");
  add_mapping_pair(contract, "cross_owner_payload_rejects_objects", 1);
  add_mapping_pair(contract, "cross_owner_result_rejects_objects", 1);
  add_mapping_pair(contract, "owner_message_target_handle_guard", 1);
  add_mapping_pair(contract, "owner_executor_same_owner_object_refs_only", 1);
  add_mapping_pair(contract, "ordinary_lpc_object_store_gate_required", 1);
  add_mapping_pair(contract, "object_store_owner_local_complete", 1);
  add_mapping_pair(contract, "ordinary_lpc_activation_required", 1);
  add_mapping_pair(contract, "ordinary_lpc_activation_policy_ready", 1);
  add_mapping_pair(contract, "ordinary_lpc_dispatch_path_ready", 1);
  add_mapping_pair(contract, "ordinary_lpc_default_closed", 1);
  add_mapping_pair(contract, "ordinary_lpc_explicit_open_required", 1);
  add_mapping_string(contract, "ordinary_lpc_dispatch_model", "generic_owner_lpc_dispatch");
  add_mapping_string(contract, "ordinary_lpc_activation_policy", "default_closed_explicit_open");
  add_mapping_string(contract, "ordinary_lpc_activation_rollout",
                     "explicit_open_only_until_gateway_migration");
  add_mapping_string(contract, "ordinary_lpc_activation_rollback",
                     "disable_explicit_open_submission");
  add_mapping_pair(contract, "error_state_contextualized", 1);
  add_mapping_pair(contract, "execution_state_contextualized", 1);
  add_mapping_pair(contract, "owner_scope_contextualized", 1);
  add_mapping_pair(contract, "object_store_main_thread_only", 0);
  add_mapping_pair(contract, "object_store_sync_rejections",
                   static_cast<LPC_INT>(vm_context_object_store_sync_rejections()));
  add_mapping_pair(contract, "off_main_object_store_sync_allowed", 0);
  add_mapping_string(contract, "ordinary_lpc_readiness_gate_model",
                     "all_gates_required_before_open");
  add_mapping_string(contract, "ordinary_lpc_next_blocker", "");
  add_mapping_pair(contract, "ordinary_lpc_readiness_gate_count",
                   static_cast<long>(kVMContextOrdinaryLpcReadinessGates.size()));
  const auto satisfied_gates = vm_context_satisfied_readiness_gate_count();
  add_mapping_pair(contract, "ordinary_lpc_satisfied_gate_count", satisfied_gates);
  add_mapping_pair(contract, "ordinary_lpc_blocked_gate_count",
                   static_cast<long>(kVMContextOrdinaryLpcReadinessGates.size()) - satisfied_gates);
  auto* readiness_gates = vm_context_readiness_gates_array();
  add_mapping_array(contract, "ordinary_lpc_readiness_gates", readiness_gates);
  free_array(readiness_gates);
  return contract;
}

mapping_t* owner_executor_boundary_contract_mapping() {
  auto* contract = allocate_mapping(156);
  add_mapping_pair(contract, "contract_version", 1);
  add_mapping_string(contract, "boundary_model", "owner_executor_boundary_v1");
  add_mapping_string(contract, "class_name", "OwnerExecutor");
  add_mapping_pair(contract, "class_extracted", 1);
  add_mapping_pair(contract, "module_extracted", 1);
  add_mapping_pair(contract, "compilation_unit_extracted", 1);
  add_mapping_pair(contract, "depends_on_owner_cc_internal_state", 0);
  add_mapping_pair(contract, "owner_runtime_split_ready", 1);
  add_mapping_string(contract, "owner_runtime_split_model",
                     "runtime_v4_modules_with_owner_runtime_coordinator");
  add_mapping_pair(contract, "owner_runtime_v4_hardening_ready", 1);
  add_mapping_pair(contract, "owner_runtime_benchmark_smoke_ready", 1);
  add_mapping_string(contract, "owner_runtime_benchmark_schema", kOwnerRuntimeBenchmarkSchemaV1);
  add_mapping_pair(contract, "owner_runtime_stress_profile_ready", 1);
  add_mapping_string(contract, "owner_runtime_stress_entry", kOwnerRuntimeStressEntry);
  add_mapping_pair(contract, "lpc_modern_runtime_stress_ready", 1);
  add_mapping_string(contract, "lpc_modern_runtime_stress_entry", kLpcModernRuntimeStressEntry);
  add_mapping_pair(contract, "owner_runtime_layering_guard_ready", 1);
  add_mapping_pair(contract, "owner_runtime_coordinator_module_ready", 1);
  add_mapping_string(contract, "owner_runtime_store_owner", "OwnerRuntimeCoordinator");
  add_mapping_pair(contract, "lpc_modern_profile_ready", 1);
  add_mapping_string(contract, "lpc_modern_profile_schema", kLpcModernProfileSchemaV1);
  add_mapping_string(contract, "lpc_modern_profile_mode", kLpcModernProfileModeOptIn);
  add_mapping_pair(contract, "lpc_vm_profile_ready", 1);
  add_mapping_string(contract, "lpc_vm_profile_schema", kLpcVmProfileSchemaV1);
  add_mapping_pair(contract, "lpc_vm_profile_default_recording", 0);
  add_mapping_string(contract, "lpc_vm_profile_recording_policy", "explicit_current_thread_only");
  add_mapping_pair(contract, "lpc_vm_benchmark_smoke_ready", 1);
  add_mapping_string(contract, "lpc_vm_benchmark_schema", kLpcVmBenchSchemaV1);
  add_mapping_pair(contract, "lpc_vm_hot_path_profile_ready", 1);
  add_mapping_string(contract, "lpc_vm_hot_path_profile_model",
                     "opcode_efun_call_other_function_pointer_parser_mapping_string_v1");
  add_mapping_pair(contract, "object_store_benchmark_smoke_ready", 1);
  add_mapping_string(contract, "object_store_benchmark_schema", kObjectStoreBenchmarkSchemaV1);
  add_mapping_pair(contract, "lpc_apply_dispatch_cache_probe_ready", 1);
  add_mapping_pair(contract, "lpc_opcode_dispatch_profile_ready", 1);
  add_mapping_pair(contract, "lpc_efun_dispatch_profile_ready", 1);
  add_mapping_pair(contract, "lpc_call_other_profile_ready", 1);
  add_mapping_pair(contract, "lpc_function_pointer_profile_ready", 1);
  add_mapping_pair(contract, "lpc_parser_action_profile_ready", 1);
  add_mapping_pair(contract, "lpc_mapping_string_profile_ready", 1);
  add_mapping_pair(contract, "lpc_dispatch_cache_ready", 1);
  add_mapping_string(contract, "lpc_dispatch_cache_model",
                     "apply_dispatch_thread_local_direct_cache_v1");
  add_mapping_pair(contract, "lpc_jit_experiment_default_off", 1);
  add_mapping_pair(contract, "modern_lpc_pragma_ready", 1);
  add_mapping_pair(contract, "strict_owner_pragma_ready", 1);
  add_mapping_string(contract, "strict_owner_policy", kLpcStrictOwnerPolicyV1);
  add_mapping_pair(contract, "lpc_source_encoding_ready", 1);
  add_mapping_string(contract, "lpc_source_encoding_schema", kLpcSourceEncodingSchemaV1);
  add_mapping_string(contract, "vm_internal_string_encoding", kLpcInternalStringEncoding);
  add_mapping_pair(contract, "session_encoding_contract_ready", 1);
  add_mapping_pair(contract, "gateway_encoding_boundary_ready", 1);
  add_mapping_pair(contract, "encoding_audit_ready", 1);
  add_mapping_pair(contract, "legacy_lpc_default_closed", 1);
  add_mapping_pair(contract, "owner_safe_future_api_ready", 1);
  add_mapping_pair(contract, "owner_safe_lpc_api_failure_schema_ready", 1);
  add_mapping_string(contract, "owner_safe_lpc_api_failure_schema",
                     "owner_safe_lpc_api_failure_v1");
  add_mapping_string(contract, "owner_safe_lpc_api_return_fields",
                     "success,ok,code,error,reason,api,trace_id");
  add_mapping_pair(contract, "owner_async_api_ready", 1);
  add_mapping_pair(contract, "owner_await_poll_adapter_ready", 1);
  add_mapping_pair(contract, "owner_await_coroutine_runtime_ready", 0);
  add_mapping_pair(contract, "freeze_snapshot_api_ready", 1);
  add_mapping_string(contract, "freeze_snapshot_model", "validated_deep_copy");
  add_mapping_pair(contract, "lpc_value_object_profile_ready", 1);
  add_mapping_string(contract, "lpc_value_object_model", "frozen_snapshot_value_object_v1");
  add_mapping_pair(contract, "lpc_value_object_live_lifecycle_member", 0);
  add_mapping_pair(contract, "lpc_value_object_cross_owner_payload_safe", 1);
  add_mapping_pair(contract, "owner_snapshot_persistence_ready", 1);
  add_mapping_string(contract, "owner_snapshot_persistence_model",
                     "owner_snapshot_serialized_payload_v1");
  add_mapping_string(contract, "owner_snapshot_persistence_adapter", "main_thread_file_adapter");
  add_mapping_pair(contract, "owner_snapshot_direct_save_hot_path_audit_ready", 1);
  add_mapping_pair(contract, "owner_commit_api_ready", 1);
  add_mapping_string(contract, "owner_commit_model", "owner_commit_boundary_record");
  add_mapping_pair(contract, "owner_task_manifest_module_ready", 1);
  add_mapping_pair(contract, "owner_trace_store_ready", 1);
  add_mapping_pair(contract, "owner_future_store_ready", 1);
  add_mapping_pair(contract, "owner_scheduler_state_ready", 1);
  add_mapping_pair(contract, "owner_metrics_store_ready", 1);
  add_mapping_pair(contract, "object_store_owner_fast_path_ready", 1);
  add_mapping_pair(contract, "object_store_global_fallback_on_owner_fast_path", 0);
  add_mapping_pair(contract, "object_handle_capability_ready", 1);
  add_mapping_string(contract, "object_handle_capability_model", kVMObjectHandleCapabilityModelV1);
  add_mapping_string(contract, "object_handle_permission_intent_default",
                     kVMObjectHandleDefaultPermissionIntent);
  add_mapping_pair(contract, "owner_scheduler_backpressure_ready", 1);
  add_mapping_string(contract, "owner_scheduler_backpressure_strategy",
                     "observe_then_reject_new_tasks");
  add_mapping_pair(contract, "owner_scheduler_max_owner_queue_depth",
                   kOwnerSchedulerMaxOwnerQueueDepth);
  add_mapping_pair(contract, "owner_scheduler_fairness_guard_ready", 1);
  add_mapping_pair(contract, "owner_future_timeout_cancel_drop_cleanup_ready", 1);
  add_mapping_pair(contract, "dependency_manifest_ready", 1);
  add_mapping_pair(contract, "runtime_dependency_contract_version", 1);
  add_mapping_string(
      contract, "dependency_domains",
      "owner_scheduler_state,owner_task_manifest,owner_trace_store,owner_future_store,"
      "owner_runtime_metrics,task_dispatch,vm_context");
  add_mapping_pair(contract, "future_completion_dependency", 1);
  add_mapping_pair(contract, "owner_runtime_facade_required", 1);
  add_mapping_pair(contract, "owner_runtime_facade_ready", 1);
  add_mapping_string(contract, "owner_runtime_facade_model", "owner_executor_runtime_facade_v1");
  add_mapping_string(contract, "owner_runtime_facade_domains",
                     "scheduler_state,mailbox_state,future_completion");
  add_mapping_pair(contract, "owner_runtime_facade_scheduler_ready", 1);
  add_mapping_pair(contract, "owner_runtime_facade_future_completion_ready", 1);
  add_mapping_string(contract, "compilation_unit_blocker", "");
  add_mapping_pair(contract, "claim_release_boundary_ready", 1);
  add_mapping_pair(contract, "budget_boundary_ready", 1);
  add_mapping_pair(contract, "thread_context_boundary_ready", 1);
  add_mapping_pair(contract, "dispatch_manifest_boundary_ready", 1);
  add_mapping_pair(contract, "same_owner_serial_required", 1);
  add_mapping_pair(contract, "main_required_tasks_excluded", 1);
  add_mapping_pair(contract, "target_handle_messages_main_required", 0);
  add_mapping_pair(contract, "target_handle_messages_executor_safe", 1);
  add_mapping_pair(contract, "compute_result_executor_safe", 1);
  add_mapping_pair(contract, "executor_callback_task_boundary_ready", 1);
  add_mapping_pair(contract, "executor_callback_allowlist_ready", 1);
  add_mapping_pair(contract, "executor_callback_main_adapter_ready", 1);
  add_mapping_pair(contract, "owner_callback_admission_unified", 1);
  add_mapping_pair(contract, "owner_callback_diagnostics_ready", 1);
  add_mapping_string(contract, "owner_callback_diagnostics_schema",
                     kOwnerCallbackDiagnosticsSchemaV1);
  add_mapping_string(contract, "owner_callback_failure_code_schema",
                     kOwnerCallbackFailureCodeSchemaV1);
  add_mapping_string(contract, "owner_callback_drop_reason_schema",
                     kOwnerCallbackDropReasonSchemaV1);
  add_mapping_pair(contract, "owner_callback_allowlist_complete", 1);
  add_mapping_string(contract, "owner_callback_supported_kinds", kOwnerCallbackSupportedKinds);
  add_owner_callback_diagnostic_contract_fields(contract);
  add_mapping_pair(contract, "executor_callback_cleanup_main_required", 1);
  add_mapping_pair(contract, "executor_callback_allowlist_count",
                   owner_executor_callback_allowlist_count());
  add_mapping_string(contract, "executor_callback_allowlist", kOwnerExecutorCallbackAllowlistKinds);
  add_mapping_pair(contract, "heartbeat_owner_executor_ready", 1);
  add_mapping_string(contract, "heartbeat_owner_executor_task_type", "heartbeat");
  add_mapping_string(contract, "heartbeat_owner_executor_route",
                     "owner_main_queue_callback_adapter");
  add_mapping_string(contract, "heartbeat_owner_executor_fallback_route", "");
  add_mapping_string(contract, "heartbeat_owner_executor_policy",
                     "main_thread_callback_adapter_after_owner_admission");
  add_mapping_pair(contract, "heartbeat_owner_executor_fallback_main_ready", 1);
  add_mapping_pair(contract, "heartbeat_current_object_thread_local", 0);
  add_mapping_pair(contract, "callout_owner_executor_ready", 1);
  add_mapping_string(contract, "callout_owner_executor_task_type", "call_out");
  add_mapping_string(contract, "callout_owner_executor_route", "owner_main_queue_callback_adapter");
  add_mapping_string(contract, "callout_owner_executor_fallback_route", "");
  add_mapping_string(contract, "callout_owner_executor_policy",
                     "main_thread_callback_adapter_after_owner_admission");
  add_mapping_pair(contract, "callout_owner_executor_expired_handle_detach_ready", 1);
  add_mapping_pair(contract, "callout_owner_executor_cleanup_main_ready", 1);
  add_mapping_pair(contract, "callout_owner_executor_drop_cleanup_ready", 1);
  add_mapping_pair(contract, "callout_owner_executor_fallback_main_ready", 1);
  add_mapping_pair(contract, "async_owner_executor_ready", 1);
  add_mapping_string(contract, "async_owner_executor_task_type", "async_callback");
  add_mapping_string(contract, "async_owner_executor_route", "owner_main_queue_callback_adapter");
  add_mapping_string(contract, "async_owner_executor_fallback_route", "");
  add_mapping_string(contract, "async_owner_executor_policy",
                     "main_thread_callback_adapter_after_owner_admission");
  add_mapping_string(contract, "async_owner_executor_result_policy", "frozen_deep_copy_result");
  add_mapping_pair(contract, "async_owner_executor_cleanup_main_ready", 1);
  add_mapping_pair(contract, "async_owner_executor_drop_cleanup_ready", 1);
  add_mapping_pair(contract, "dns_owner_executor_ready", 1);
  add_mapping_string(contract, "dns_owner_executor_task_type", "dns_callback");
  add_mapping_string(contract, "dns_owner_executor_route", "owner_main_queue_callback_adapter");
  add_mapping_string(contract, "dns_owner_executor_fallback_route", "");
  add_mapping_string(contract, "dns_owner_executor_policy",
                     "main_thread_callback_adapter_after_owner_admission");
  add_mapping_string(contract, "dns_owner_executor_result_policy", "frozen_deep_copy_result");
  add_mapping_pair(contract, "dns_owner_executor_owner_epoch_capture_ready", 1);
  add_mapping_pair(contract, "dns_owner_executor_cleanup_main_ready", 1);
  add_mapping_pair(contract, "dns_owner_executor_drop_cleanup_ready", 1);
  add_mapping_pair(contract, "socket_owner_executor_ready", 1);
  add_mapping_string(contract, "socket_owner_executor_task_type", "socket_callback");
  add_mapping_string(contract, "socket_owner_executor_route", "owner_main_queue_callback_adapter");
  add_mapping_string(contract, "socket_owner_executor_fallback_route", "");
  add_mapping_string(contract, "socket_owner_executor_policy",
                     "main_thread_callback_adapter_after_owner_admission");
  add_mapping_string(contract, "socket_owner_executor_result_policy", "frozen_deep_copy_args");
  add_mapping_pair(contract, "socket_owner_executor_cleanup_main_ready", 1);
  add_mapping_pair(contract, "socket_owner_executor_drop_cleanup_ready", 1);
  add_mapping_pair(contract, "socket_release_main_required", 0);
  add_mapping_pair(contract, "socket_release_owner_safe_handshake_ready", 1);
  add_mapping_string(contract, "socket_release_owner_safe_handshake_policy",
                     "synchronous_release_acquire_owner_epoch_guard");
  add_mapping_pair(contract, "socket_release_owner_epoch_guard_ready", 1);
  add_mapping_pair(contract, "gateway_command_rejected", 0);
  add_mapping_pair(contract, "gateway_command_executor_activation_ready", 1);
  add_mapping_pair(contract, "gateway_command_execute_ready", 1);
  add_mapping_string(contract, "gateway_command_execute_task_type", "gateway_command_execute");
  add_mapping_string(contract, "gateway_command_execute_route", "owner_main_queue_io_adapter");
  add_mapping_string(contract, "gateway_command_execute_fallback_route", "");
  add_mapping_string(contract, "gateway_command_execute_policy",
                     "main_thread_io_adapter_until_interactive_detached");
  add_mapping_string(contract, "gateway_command_execute_payload_policy",
                     "owner_private_command_snapshot");
  add_mapping_pair(contract, "gateway_command_execute_reply_queue_main_ready", 1);
  add_mapping_pair(contract, "gateway_command_execute_stale_drop_ready", 1);
  add_mapping_pair(contract, "gateway_command_execute_context_cleanup_ready", 1);
  add_mapping_pair(contract, "gateway_command_execute_session_revalidate_ready", 1);
  add_mapping_pair(contract, "ordinary_lpc_default_closed", 1);
  add_mapping_pair(contract, "ordinary_lpc_explicit_open_required", 1);
  add_mapping_string(contract, "ordinary_lpc_policy", "explicit_open_same_owner_only");
  add_mapping_pair(contract, "lpc_surface_expanded", 0);
  add_mapping_pair(contract, "registered_owner_task_domains_ready", 1);
  add_mapping_pair(contract, "owner_service_shard_registry_ready", 1);
  add_mapping_string(contract, "owner_service_shard_registry_schema",
                     kOwnerServiceShardRegistrySchemaV1);
  add_mapping_pair(contract, "owner_service_shard_domain_count",
                   static_cast<long>(owner_service_shard_descriptors().size()));
  add_mapping_string(contract, "owner_service_shard_domains",
                     owner_service_shard_domain_list().c_str());
  add_mapping_pair(contract, "owner_service_registry_lpc_domain_alignment_ready",
                   owner_service_registry_matches_lpc_domains() ? 1 : 0);
  add_mapping_pair(contract, "owner_tick_group_scheduler_ready", 1);
  add_mapping_string(contract, "owner_tick_group_scheduler_schema",
                     kOwnerTickGroupSchedulerSchemaV1);
  add_mapping_pair(contract, "owner_tick_group_count",
                   static_cast<long>(owner_tick_group_descriptors().size()));
  add_mapping_string(contract, "owner_tick_groups", owner_tick_group_name_list().c_str());
  add_mapping_pair(contract, "owner_scheduler_tuning_config_ready", 1);
  add_mapping_string(contract, "owner_scheduler_tuning_config_schema",
                     kOwnerSchedulerTuningConfigSchemaV1);
  add_mapping_string(contract, "owner_scheduler_tick_group_budget_source",
                     "owner_service_registry");
  add_mapping_pair(contract, "owner_scheduler_priority_groups_ready", 1);
  add_mapping_pair(contract, "owner_scheduler_tick_group_backpressure_ready", 1);
  add_mapping_pair(contract, "owner_scheduler_starvation_guard_ready", 1);
  add_mapping_pair(contract, "target_owner_message_executor_ready", 1);
  add_mapping_pair(contract, "normal_path_main_fallback_count", 0);
  add_mapping_pair(contract, "normal_path_main_fallback_ready", 1);
  add_mapping_pair(contract, "main_fallback_policy_ready", 1);
  add_mapping_string(contract, "main_fallback_classification", "explicit_policy");
  add_mapping_pair(contract, "session_fifo_contract_ready", 1);
  add_mapping_pair(contract, "gateway_io_adapter_only_ready", 1);
  add_mapping_string(contract, "gateway_io_boundary", "main_thread_io_adapter");
  add_mapping_pair(contract, "gateway_low_overhead_latency_probe_ready", 1);
  add_mapping_string(contract, "gateway_latency_probe_source", "gateway_status_internal");
  add_mapping_string(
      contract, "gateway_latency_probe_fields",
      "receive_decode,receive_payload_copy,receive_enqueue_to_dispatch,receive_apply,"
      "command_enqueue_to_dispatch,command_execute,"
      "receive_main_queue_depth,deferred_main_drain_wait,"
      "reply_enqueue_to_dispatch,reply_execute,output_enqueue_to_dispatch,output_execute,main_drain");
  add_mapping_pair(contract, "callback_payload_strict_ready", 1);
  add_mapping_pair(contract, "service_shard_executor_ready", 1);
  add_mapping_pair(contract, "domain_task_registry_mudlib_aligned", 1);
  add_mapping_pair(contract, "keyed_service_shard_ready", 1);
  add_mapping_pair(contract, "hot_path_service_owner_single_point",
                   owner_service_hot_path_service_owner_count());
  add_mapping_pair(contract, "hot_path_service_shard_count",
                   owner_service_hot_path_service_shard_count());
  add_mapping_string(contract, "owner_service_shard_policy_model",
                     "keyed_service_shard_for_hot_paths");
  add_mapping_pair(contract, "target_owner_message_main_fallback", 0);
  add_mapping_pair(contract, "production_perfect_contract_ready", 1);
  add_mapping_pair(contract, "facade_only_runtime_claims", 0);
  return contract;
}

mapping_t* owner_task_contract_mapping() {
  auto* contract = allocate_mapping(13);
  const auto* executor_probe = find_owner_executor_task_descriptor("executor_probe");
  const auto* compute_result = find_owner_executor_task_descriptor("compute_result");
  const auto* command_consume = find_owner_executor_task_descriptor("command_consume");
  const auto* command_frame_restore = find_owner_executor_task_descriptor("command_frame_restore");
  const auto* gateway_command = find_owner_executor_task_descriptor("gateway_command");
  const auto* ordinary_lpc = find_owner_executor_task_descriptor("ordinary_lpc");
  const auto* lpc = find_owner_executor_task_descriptor("lpc");
  add_mapping_owned_mapping(
      contract, "executor_probe",
      owner_task_contract_entry(executor_probe->executor_mode, executor_probe->route,
                                executor_probe->executor_safe, executor_probe->main_required,
                                executor_probe->rejected, executor_probe->reason));
  add_mapping_owned_mapping(
      contract, "compute_result",
      owner_task_contract_entry(compute_result->executor_mode, compute_result->route,
                                compute_result->executor_safe, compute_result->main_required,
                                compute_result->rejected, compute_result->reason));
  add_mapping_owned_mapping(
      contract, "owner_executor_command_consumer",
      owner_task_contract_entry(command_consume->executor_mode, command_consume->route,
                                command_consume->executor_safe, command_consume->main_required,
                                command_consume->rejected, command_consume->reason));
  add_mapping_owned_mapping(
      contract, "owner_executor_command_frame_restore",
      owner_task_contract_entry(command_frame_restore->executor_mode, command_frame_restore->route,
                                command_frame_restore->executor_safe,
                                command_frame_restore->main_required,
                                command_frame_restore->rejected, command_frame_restore->reason));
  add_mapping_owned_mapping(contract, "gateway_command_executor_activation",
                            gateway_command_activation_contract_entry(*gateway_command));
  auto* executor_callback_allowlist = owner_task_contract_entry(
      "main_required_callback", "owner_main_queue_callback_adapter", 0, 1, 0,
      "driver callback closures require owner admission and run on the main callback adapter");
  auto* executor_callback_contracts = owner_executor_callback_contracts_array();
  add_mapping_array(executor_callback_allowlist, "contracts", executor_callback_contracts);
  free_array(executor_callback_contracts);
  add_mapping_owned_mapping(contract, "owner_executor_callback_allowlist",
                            executor_callback_allowlist);
  add_mapping_owned_mapping(contract, "owner_message_mailbox",
                            owner_task_route_contract_entry(owner_task_executor_safe_contract()));
  add_mapping_owned_mapping(contract, "owner_message_target_handle",
                            owner_task_route_contract_entry(owner_task_target_handle_contract()));
  const auto* lpc_task = find_owner_executor_task_descriptor("lpc_task");
  auto* lpc_task_allowlist =
      owner_task_contract_entry(lpc_task->executor_mode, lpc_task->route, lpc_task->executor_safe,
                                lpc_task->main_required, lpc_task->rejected, lpc_task->reason);
  auto* lpc_contracts = owner_lpc_task_contracts_array();
  add_mapping_array(lpc_task_allowlist, "contracts", lpc_contracts);
  free_array(lpc_contracts);
  add_mapping_owned_mapping(contract, "lpc_task_allowlist", lpc_task_allowlist);
  add_mapping_owned_mapping(contract, "ordinary_lpc",
                            owner_ordinary_lpc_contract_entry(*ordinary_lpc));
  add_mapping_owned_mapping(
      contract, "lpc",
      owner_task_contract_entry(lpc->executor_mode, lpc->route, lpc->executor_safe,
                                lpc->main_required, lpc->rejected, lpc->reason));
  return contract;
}

const OwnerTaskRouteContract& owner_task_route_contract(const OwnerMailboxTask& task) {
  if (task.task_type == "owner_message" && task.has_target_handle) {
    return owner_task_target_handle_contract();
  }
  return owner_task_executor_safe_contract();
}

mapping_t* owner_mailbox_task_mapping(const OwnerMailboxTask& task) {
  auto* map = allocate_mapping(48);
  const auto& descriptor = owner_executor_task_descriptor(task);
  const auto target_message = task.task_type == "owner_message" && task.has_target_handle;
  const auto& message_route_contract = owner_task_route_contract(task);
  const auto& route_contract =
      target_message ? message_route_contract : owner_task_executor_safe_contract();
  const auto* task_executor_mode =
      target_message ? message_route_contract.executor_mode : descriptor.executor_mode;
  const auto* executor_mode = route_contract.executor_mode;
  const auto* route = target_message ? message_route_contract.route : descriptor.route;
  const auto* contract_key =
      target_message ? "owner_message_target_handle" : descriptor.contract_key;
  const auto executor_runnable = target_message ? 1 : descriptor.executor_runnable;
  const auto executor_safe =
      target_message ? message_route_contract.executor_safe : descriptor.executor_safe;
  const auto main_required =
      target_message ? message_route_contract.main_required : descriptor.main_required;
  const auto rejected = target_message ? message_route_contract.rejected : descriptor.rejected;
  const auto requires_owner_mailbox = target_message ? message_route_contract.requires_owner_mailbox
                                                     : descriptor.requires_owner_mailbox;
  const auto requires_owner_main_queue = target_message
                                             ? message_route_contract.requires_owner_main_queue
                                             : descriptor.requires_owner_main_queue;
  add_mapping_pair(map, "task_id", static_cast<LPC_INT>(task.task_id));
  add_mapping_pair(map, "future_target_task_id", static_cast<LPC_INT>(task.future_target_task_id));
  add_mapping_pair(map, "sequence", static_cast<LPC_INT>(task.sequence));
  add_mapping_pair(map, "owner_epoch", static_cast<LPC_INT>(task.owner_epoch));
  add_mapping_string(map, "owner_id", task.owner_id.c_str());
  add_mapping_string(map, "task_type", task.task_type.c_str());
  add_mapping_string(map, "task_key", task.task_key.c_str());
  add_mapping_string(map, "future_state", task.future_state.c_str());
  add_mapping_string(map, "future_error", task.future_error.c_str());
  add_mapping_string(
      map, "target_object",
      task.target_object.empty() ? owner_object_name(task.target) : task.target_object.c_str());
  add_mapping_pair(map, "manifest_version", task.manifest_version);
  add_mapping_string(map, "manifest_schema", task.manifest_schema.c_str());
  add_mapping_string(map, "task_kind", task.task_kind.c_str());
  add_mapping_string(map, "payload_policy", task.payload_policy.c_str());
  add_mapping_string(map, "cleanup_policy", task.cleanup_policy.c_str());
  add_mapping_string(map, "reply_future_policy", task.reply_future_policy.c_str());
  add_mapping_string(map, "admission_policy", task.admission_policy.c_str());
  add_mapping_string(map, "admission_state", owner_admission_state_name(task.admission_state));
  add_mapping_string(map, "trace_schema", task.trace_schema.c_str());
  add_mapping_string(map, "tick_group", task.tick_group.c_str());
  add_mapping_pair(map, "scheduler_priority", task.scheduler_priority);
  add_mapping_pair(map, "scheduler_budget", task.scheduler_budget);
  add_mapping_pair(map, "scheduler_max_queue_depth", task.scheduler_max_queue_depth);
  add_mapping_string(map, "backpressure_policy", task.backpressure_policy.c_str());
  add_mapping_pair(map, "trace_schema_version", 2);
  add_mapping_string(map, "diagnostic_schema", kOwnerCallbackDiagnosticsSchemaV1);
  add_mapping_string(map, "failure_code_schema", kOwnerCallbackFailureCodeSchemaV1);
  add_mapping_string(map, "drop_reason_schema", kOwnerCallbackDropReasonSchemaV1);
  add_mapping_string(map, "failure_code", owner_task_failure_code("", task.admission_state));
  add_mapping_string(map, "failure_reason", owner_task_failure_reason("", task.admission_state));
  add_mapping_string(map, "drop_reason", owner_task_drop_reason("", task.admission_state));
  add_mapping_string(map, "payload_policy_code", task.payload_policy.c_str());
  add_mapping_pair(map, "callback_payload_strict_required",
                   descriptor.dispatch_kind == OwnerExecutorDispatchKind::ExecutorCallback ? 1 : 0);
  add_mapping_pair(map, "deadline_ms", static_cast<LPC_INT>(task.deadline_ms));
  add_mapping_string(map, "task_contract_key", contract_key);
  add_mapping_string(map, "dispatch_kind",
                     owner_executor_dispatch_kind_name(descriptor.dispatch_kind));
  add_mapping_string(map, "task_executor_mode", task_executor_mode);
  add_mapping_string(map, "executor_mode", executor_mode);
  add_mapping_string(map, "route", route);
  add_mapping_pair(map, "executor_runnable", executor_runnable);
  add_mapping_pair(map, "executor_safe", executor_safe);
  add_mapping_pair(map, "main_required", main_required);
  add_mapping_pair(map, "rejected", rejected);
  add_mapping_pair(map, "ordinary_lpc_explicit_open", task.ordinary_lpc_explicit_open ? 1 : 0);
  add_mapping_pair(map, "requires_owner_mailbox", requires_owner_mailbox);
  add_mapping_pair(map, "requires_owner_main_queue", requires_owner_main_queue);
  return map;
}

mapping_t* owner_task_trace_mapping(const OwnerTaskTrace& trace) {
  auto target_status = trace.has_target_handle
                           ? vm_object_handle_resolve_status(trace.target_handle).status
                           : VMObjectHandleResolveStatus::kInvalidHandle;
  auto* map = allocate_mapping(61);
  add_mapping_pair(map, "trace_id", static_cast<LPC_INT>(trace.trace_id));
  add_mapping_string(map, "trace_model", "owner_task_lifecycle_event");
  add_mapping_pair(map, "task_id", static_cast<LPC_INT>(trace.task_id));
  add_mapping_pair(map, "sequence", static_cast<LPC_INT>(trace.sequence));
  add_mapping_pair(map, "owner_epoch", static_cast<LPC_INT>(trace.owner_epoch));
  add_mapping_pair(map, "manifest_version", trace.manifest_version);
  add_mapping_pair(map, "deadline_ms", static_cast<LPC_INT>(trace.deadline_ms));
  add_mapping_string(map, "owner_id", trace.owner_id.c_str());
  add_mapping_string(map, "task_type", trace.task_type.c_str());
  add_mapping_string(map, "task_key", trace.task_key.c_str());
  add_mapping_string(map, "state", trace.state.c_str());
  add_mapping_string(map, "target_object", trace.target_object.c_str());
  add_mapping_string(map, "manifest_schema", trace.manifest_schema.c_str());
  add_mapping_string(map, "task_kind", trace.task_kind.c_str());
  add_mapping_string(map, "payload_policy", trace.payload_policy.c_str());
  add_mapping_string(map, "cleanup_policy", trace.cleanup_policy.c_str());
  add_mapping_string(map, "reply_future_policy", trace.reply_future_policy.c_str());
  add_mapping_string(map, "admission_policy", trace.admission_policy.c_str());
  add_mapping_string(map, "admission_state", owner_admission_state_name(trace.admission_state));
  add_mapping_string(map, "trace_schema", trace.trace_schema.c_str());
  add_mapping_string(map, "tick_group", trace.tick_group.c_str());
  add_mapping_pair(map, "scheduler_priority", trace.scheduler_priority);
  add_mapping_pair(map, "scheduler_budget", trace.scheduler_budget);
  add_mapping_pair(map, "scheduler_max_queue_depth", trace.scheduler_max_queue_depth);
  add_mapping_string(map, "backpressure_policy", trace.backpressure_policy.c_str());
  add_mapping_pair(map, "trace_schema_version", 2);
  add_mapping_string(map, "diagnostic_schema", kOwnerCallbackDiagnosticsSchemaV1);
  add_mapping_string(map, "failure_code_schema", kOwnerCallbackFailureCodeSchemaV1);
  add_mapping_string(map, "drop_reason_schema", kOwnerCallbackDropReasonSchemaV1);
  add_mapping_string(map, "failure_code",
                     owner_task_failure_code(trace.state, trace.admission_state));
  add_mapping_string(map, "failure_reason",
                     owner_task_failure_reason(trace.state, trace.admission_state));
  add_mapping_string(map, "drop_reason",
                     owner_task_drop_reason(trace.state, trace.admission_state));
  add_mapping_string(map, "payload_policy_code", trace.payload_policy.c_str());
  add_mapping_pair(map, "callback_payload_strict_required",
                   trace.task_kind == owner_executor_dispatch_kind_name(
                                          OwnerExecutorDispatchKind::ExecutorCallback)
                       ? 1
                       : 0);
  add_mapping_pair(map, "has_target_handle", trace.has_target_handle ? 1 : 0);
  add_mapping_pair(map, "target_handle_current",
                   target_status == VMObjectHandleResolveStatus::kCurrent ? 1 : 0);
  add_mapping_string(
      map, "target_handle_status",
      trace.has_target_handle ? vm_object_handle_resolve_status_name(target_status) : "none");
  add_mapping_pair(
      map, "target_object_id",
      trace.has_target_handle ? static_cast<LPC_INT>(trace.target_handle.object_id) : 0);
  add_mapping_string(map, "target_object_path",
                     trace.has_target_handle ? trace.target_handle.object_path.c_str() : "");
  add_mapping_pair(
      map, "target_owner_epoch",
      trace.has_target_handle ? static_cast<LPC_INT>(trace.target_handle.owner_epoch) : 0);
  add_mapping_string(map, "payload_key", trace.payload_key.c_str());
  add_mapping_string(map, "command_text_snapshot_policy", "owner_private_redacted_from_trace");
  add_mapping_pair(map, "command_text_snapshot_ready", trace.command_text_snapshot_ready ? 1 : 0);
  add_mapping_pair(map, "command_text_snapshot_bytes",
                   static_cast<long>(trace.command_text_snapshot.size()));
  add_mapping_pair(map, "command_text_snapshot_redacted",
                   trace.command_text_snapshot_ready ? 1 : 0);
  add_mapping_string(
      map, "command_text_snapshot_blocker",
      trace.command_text_snapshot_ready ? "" : "interactive_command_buffer_not_snapshotted");
  add_mapping_string(map, "command_consume_model", trace.command_consume_model.c_str());
  add_mapping_pair(map, "command_consume_snapshot_ready",
                   trace.command_consume_snapshot_ready ? 1 : 0);
  add_mapping_pair(map, "command_consume_executor_ready",
                   trace.command_consume_executor_ready ? 1 : 0);
  add_mapping_string(map, "command_consume_blocker", trace.command_consume_blocker.c_str());
  add_mapping_string(map, "execution_frame_model", trace.execution_frame_model.c_str());
  add_mapping_string(map, "execution_frame_policy", trace.execution_frame_policy.c_str());
  add_mapping_string(map, "execution_frame_restore_policy",
                     trace.execution_frame_restore_policy.c_str());
  add_mapping_pair(map, "execution_frame_restore_ready",
                   trace.execution_frame_restore_ready ? 1 : 0);
  add_mapping_string(map, "execution_frame_restore_blocker",
                     trace.execution_frame_restore_blocker.c_str());
  add_mapping_pair(map, "execution_frame_requires_current_interactive",
                   trace.execution_frame_requires_current_interactive ? 1 : 0);
  add_mapping_pair(map, "execution_frame_requires_command_giver",
                   trace.execution_frame_requires_command_giver ? 1 : 0);
  add_mapping_pair(map, "execution_frame_executor_ready",
                   trace.execution_frame_executor_ready ? 1 : 0);
  add_mapping_string(map, "main_task_policy", trace.main_task_policy.c_str());
  add_mapping_pair(map, "payload_frozen", trace.payload ? 1 : 0);
  if (trace.payload) {
    add_mapping_svalue(map, "payload", &trace.payload->value);
  }
  return map;
}
void add_owner_scheduler_backpressure_fields(mapping_t* map,
                                             const OwnerQueueFairnessSnapshot& snapshot) {
  add_mapping_pair(map, "owner_scheduler_backpressure_ready", 1);
  add_mapping_string(map, "owner_scheduler_backpressure_strategy", "observe_then_reject_new_tasks");
  add_mapping_pair(map, "owner_scheduler_max_owner_queue_depth", kOwnerSchedulerMaxOwnerQueueDepth);
  add_mapping_pair(map, "owner_scheduler_backpressure_high_watermark",
                   kOwnerSchedulerBackpressureHighWatermark);
  add_mapping_pair(map, "owner_scheduler_max_owner_backlog", snapshot.max_owner_backlog);
  add_mapping_pair(map, "owner_scheduler_backpressure_over_limit",
                   snapshot.max_owner_backlog > kOwnerSchedulerMaxOwnerQueueDepth ? 1 : 0);
  add_mapping_pair(map, "owner_scheduler_backpressure_high_watermark_exceeded",
                   snapshot.max_owner_backlog >= kOwnerSchedulerBackpressureHighWatermark ? 1 : 0);
  add_mapping_pair(map, "owner_scheduler_fairness_guard_ready", 1);
}
void add_owner_runtime_status_fields(mapping_t* map, const OwnerStatusSnapshot& status) {
  add_mapping_pair(map, "success", 1);
  add_mapping_pair(
      map, "thread_eval_stack_owner_bound",
      static_cast<LPC_INT>(owner_thread_eval_stack_owner_bound.load(std::memory_order_relaxed)));
  add_mapping_pair(
      map, "thread_eval_stack_cleared",
      static_cast<LPC_INT>(owner_thread_eval_stack_cleared.load(std::memory_order_relaxed)));
  add_mapping_pair(
      map, "thread_eval_stack_leak_detected",
      static_cast<LPC_INT>(owner_thread_eval_stack_leak_detected.load(std::memory_order_relaxed)));
  add_mapping_pair(
      map, "thread_control_stack_owner_bound",
      static_cast<LPC_INT>(owner_thread_control_stack_owner_bound.load(std::memory_order_relaxed)));
  add_mapping_pair(
      map, "thread_control_stack_cleared",
      static_cast<LPC_INT>(owner_thread_control_stack_cleared.load(std::memory_order_relaxed)));
  add_mapping_pair(map, "thread_control_stack_leak_detected",
                   static_cast<LPC_INT>(
                       owner_thread_control_stack_leak_detected.load(std::memory_order_relaxed)));
  add_mapping_pair(
      map, "thread_value_stack_owner_bound",
      static_cast<LPC_INT>(owner_thread_value_stack_owner_bound.load(std::memory_order_relaxed)));
  add_mapping_pair(
      map, "thread_value_stack_cleared",
      static_cast<LPC_INT>(owner_thread_value_stack_cleared.load(std::memory_order_relaxed)));
  add_mapping_pair(
      map, "thread_value_stack_leak_detected",
      static_cast<LPC_INT>(owner_thread_value_stack_leak_detected.load(std::memory_order_relaxed)));
  add_mapping_pair(
      map, "thread_apply_return_owner_bound",
      static_cast<LPC_INT>(owner_thread_apply_return_owner_bound.load(std::memory_order_relaxed)));
  add_mapping_pair(
      map, "thread_apply_return_cleared",
      static_cast<LPC_INT>(owner_thread_apply_return_cleared.load(std::memory_order_relaxed)));
  add_mapping_pair(map, "thread_apply_return_leak_detected",
                   static_cast<LPC_INT>(
                       owner_thread_apply_return_leak_detected.load(std::memory_order_relaxed)));
  add_mapping_pair(map, "executor_command_consume_entry_executed",
                   static_cast<LPC_INT>(owner_executor_command_consume_entry_executed.load(
                       std::memory_order_relaxed)));
  add_mapping_pair(map, "executor_command_frame_restore_entry_executed",
                   static_cast<LPC_INT>(owner_executor_command_frame_restore_entry_executed.load(
                       std::memory_order_relaxed)));
  add_mapping_pair(
      map, "thread_gateway_command_guarded",
      static_cast<LPC_INT>(owner_thread_gateway_command_guarded.load(std::memory_order_relaxed)));
  add_mapping_pair(
      map, "thread_gateway_command_rejected",
      static_cast<LPC_INT>(owner_thread_gateway_command_rejected.load(std::memory_order_relaxed)));
  add_mapping_pair(
      map, "thread_ordinary_lpc_executed",
      static_cast<LPC_INT>(owner_thread_ordinary_lpc_executed.load(std::memory_order_relaxed)));
  add_mapping_pair(
      map, "thread_ordinary_lpc_succeeded",
      static_cast<LPC_INT>(owner_thread_ordinary_lpc_succeeded.load(std::memory_order_relaxed)));
  add_mapping_pair(
      map, "thread_ordinary_lpc_failed",
      static_cast<LPC_INT>(owner_thread_ordinary_lpc_failed.load(std::memory_order_relaxed)));
  add_mapping_pair(
      map, "thread_ordinary_lpc_rejected",
      static_cast<LPC_INT>(owner_thread_ordinary_lpc_rejected.load(std::memory_order_relaxed)));
  add_mapping_pair(
      map, "thread_compute_result_completed",
      static_cast<LPC_INT>(owner_thread_compute_result_completed.load(std::memory_order_relaxed)));
  add_mapping_pair(map, "executor_callback_task_boundary_ready", 1);
  add_mapping_pair(map, "executor_callback_allowlist_ready", 1);
  add_mapping_pair(map, "executor_callback_main_adapter_ready", 1);
  add_mapping_pair(map, "executor_callback_allowlist_count",
                   owner_executor_callback_allowlist_count());
  add_mapping_string(map, "executor_callback_allowlist", kOwnerExecutorCallbackAllowlistKinds);
  add_mapping_pair(map, "owner_callback_diagnostics_ready", 1);
  add_mapping_string(map, "owner_callback_diagnostics_schema", kOwnerCallbackDiagnosticsSchemaV1);
  add_mapping_string(map, "owner_callback_failure_code_schema", kOwnerCallbackFailureCodeSchemaV1);
  add_mapping_string(map, "owner_callback_drop_reason_schema", kOwnerCallbackDropReasonSchemaV1);
  add_mapping_pair(map, "owner_callback_allowlist_complete", 1);
  add_mapping_string(map, "owner_callback_supported_kinds", kOwnerCallbackSupportedKinds);
  add_owner_callback_diagnostic_contract_fields(map);
  add_mapping_string(map, "executor_callback_payload_policy",
                     "frozen_payload_or_owner_handle_only");
  add_mapping_pair(map, "heartbeat_owner_executor_ready", 1);
  add_mapping_string(map, "heartbeat_owner_executor_task_type", "heartbeat");
  add_mapping_string(map, "heartbeat_owner_executor_route", "owner_main_queue_callback_adapter");
  add_mapping_string(map, "heartbeat_owner_executor_fallback_route", "");
  add_mapping_string(map, "heartbeat_owner_executor_policy",
                     "main_thread_callback_adapter_after_owner_admission");
  add_mapping_pair(map, "heartbeat_owner_executor_fallback_main_ready", 1);
  add_mapping_pair(map, "heartbeat_current_object_thread_local", 0);
  add_mapping_pair(map, "callout_owner_executor_ready", 1);
  add_mapping_string(map, "callout_owner_executor_task_type", "call_out");
  add_mapping_string(map, "callout_owner_executor_route", "owner_main_queue_callback_adapter");
  add_mapping_string(map, "callout_owner_executor_fallback_route", "");
  add_mapping_string(map, "callout_owner_executor_policy",
                     "main_thread_callback_adapter_after_owner_admission");
  add_mapping_pair(map, "callout_owner_executor_expired_handle_detach_ready", 1);
  add_mapping_pair(map, "callout_owner_executor_cleanup_main_ready", 1);
  add_mapping_pair(map, "callout_owner_executor_drop_cleanup_ready", 1);
  add_mapping_pair(map, "callout_owner_executor_fallback_main_ready", 1);
  add_mapping_pair(map, "async_owner_executor_ready", 1);
  add_mapping_string(map, "async_owner_executor_task_type", "async_callback");
  add_mapping_string(map, "async_owner_executor_route", "owner_main_queue_callback_adapter");
  add_mapping_string(map, "async_owner_executor_fallback_route", "");
  add_mapping_string(map, "async_owner_executor_policy",
                     "main_thread_callback_adapter_after_owner_admission");
  add_mapping_string(map, "async_owner_executor_result_policy", "frozen_deep_copy_result");
  add_mapping_pair(map, "async_owner_executor_cleanup_main_ready", 1);
  add_mapping_pair(map, "async_owner_executor_drop_cleanup_ready", 1);
  add_mapping_pair(map, "dns_owner_executor_ready", 1);
  add_mapping_string(map, "dns_owner_executor_task_type", "dns_callback");
  add_mapping_string(map, "dns_owner_executor_route", "owner_main_queue_callback_adapter");
  add_mapping_string(map, "dns_owner_executor_fallback_route", "");
  add_mapping_string(map, "dns_owner_executor_policy",
                     "main_thread_callback_adapter_after_owner_admission");
  add_mapping_string(map, "dns_owner_executor_result_policy", "frozen_deep_copy_result");
  add_mapping_pair(map, "dns_owner_executor_owner_epoch_capture_ready", 1);
  add_mapping_pair(map, "dns_owner_executor_cleanup_main_ready", 1);
  add_mapping_pair(map, "dns_owner_executor_drop_cleanup_ready", 1);
  add_mapping_pair(map, "socket_owner_executor_ready", 1);
  add_mapping_string(map, "socket_owner_executor_task_type", "socket_callback");
  add_mapping_string(map, "socket_owner_executor_route", "owner_main_queue_callback_adapter");
  add_mapping_string(map, "socket_owner_executor_fallback_route", "");
  add_mapping_string(map, "socket_owner_executor_policy",
                     "main_thread_callback_adapter_after_owner_admission");
  add_mapping_string(map, "socket_owner_executor_result_policy", "frozen_deep_copy_args");
  add_mapping_pair(map, "socket_owner_executor_cleanup_main_ready", 1);
  add_mapping_pair(map, "socket_owner_executor_drop_cleanup_ready", 1);
  add_mapping_pair(map, "socket_release_main_required", 0);
  add_mapping_pair(map, "socket_release_owner_safe_handshake_ready", 1);
  add_mapping_string(map, "socket_release_owner_safe_handshake_policy",
                     "synchronous_release_acquire_owner_epoch_guard");
  add_mapping_pair(map, "socket_release_owner_epoch_guard_ready", 1);
  add_mapping_pair(map, "gateway_command_execute_ready", 1);
  add_mapping_string(map, "gateway_command_execute_task_type", "gateway_command_execute");
  add_mapping_string(map, "gateway_command_execute_route", "owner_main_queue_io_adapter");
  add_mapping_string(map, "gateway_command_execute_fallback_route", "");
  add_mapping_string(map, "gateway_command_execute_policy",
                     "main_thread_io_adapter_until_interactive_detached");
  add_mapping_string(map, "gateway_command_execute_payload_policy",
                     "owner_private_command_snapshot");
  add_mapping_pair(map, "gateway_command_execute_reply_queue_main_ready", 1);
  add_mapping_pair(map, "gateway_command_execute_stale_drop_ready", 1);
  add_mapping_pair(map, "gateway_command_execute_context_cleanup_ready", 1);
  add_mapping_pair(map, "gateway_command_execute_session_revalidate_ready", 1);
  add_mapping_pair(
      map, "executor_callback_queued",
      static_cast<LPC_INT>(owner_executor_callback_queued.load(std::memory_order_relaxed)));
  add_mapping_pair(
      map, "executor_callback_dispatched",
      static_cast<LPC_INT>(owner_executor_callback_dispatched.load(std::memory_order_relaxed)));
  add_mapping_pair(
      map, "executor_callback_dropped",
      static_cast<LPC_INT>(owner_executor_callback_dropped.load(std::memory_order_relaxed)));
  add_mapping_pair(map, "executor_callback_main_cleanup_backlog",
                   static_cast<LPC_INT>(status.callback_main_cleanup_backlog));
  add_mapping_pair(map, "executor_callback_main_cleanup_queued",
                   static_cast<LPC_INT>(owner_executor_callback_main_cleanup_queued.load(
                       std::memory_order_relaxed)));
  add_mapping_pair(map, "executor_callback_main_cleanup_dispatched",
                   static_cast<LPC_INT>(owner_executor_callback_main_cleanup_dispatched.load(
                       std::memory_order_relaxed)));
  auto* callback_contracts = owner_executor_callback_contracts_array();
  add_mapping_array(map, "executor_callback_task_contracts", callback_contracts);
  free_array(callback_contracts);

  add_mapping_pair(map, "active_owners", status.active_owner_count);
  add_mapping_pair(map, "claimed_owners", status.active_owner_count);
  add_mapping_pair(map, "claimed_main_owners", status.active_main_owner_count);
  add_mapping_pair(map, "executor_budget_yields",
                   static_cast<LPC_INT>(status.executor_budget_yields));
  add_mapping_string(map, "executor_last_budget_yield_owner",
                     status.last_budget_yield_owner.c_str());
  add_mapping_pair(map, "executor_last_budget_yield_backlog", status.last_budget_yield_backlog);
  add_mapping_pair(map, "executor_last_budget_yield_safe_backlog",
                   status.last_budget_yield_safe_backlog);
  add_mapping_pair(
      map, "executor_owner_claims",
      static_cast<LPC_INT>(owner_executor_owner_claims.load(std::memory_order_relaxed)));
  add_mapping_pair(
      map, "executor_owner_releases",
      static_cast<LPC_INT>(owner_executor_owner_releases.load(std::memory_order_relaxed)));
  add_mapping_pair(map, "executor_runnable_task_dispatched",
                   static_cast<LPC_INT>(
                       owner_executor_runnable_task_dispatched.load(std::memory_order_relaxed)));
  add_mapping_pair(
      map, "executor_safe_task_dispatched",
      static_cast<LPC_INT>(owner_executor_safe_task_dispatched.load(std::memory_order_relaxed)));
  add_mapping_pair(
      map, "executor_probe_executed",
      static_cast<LPC_INT>(owner_executor_probe_executed.load(std::memory_order_relaxed)));
  add_mapping_pair(
      map, "executor_main_required_skipped",
      static_cast<LPC_INT>(owner_executor_main_required_skipped.load(std::memory_order_relaxed)));
  add_mapping_pair(
      map, "executor_max_parallel_owners",
      static_cast<LPC_INT>(owner_executor_max_parallel_owners.load(std::memory_order_relaxed)));
  add_mapping_pair(
      map, "executor_max_owner_parallel",
      static_cast<LPC_INT>(owner_executor_max_owner_parallel.load(std::memory_order_relaxed)));
  add_mapping_pair(map, "executor_same_owner_claim_conflicts",
                   static_cast<LPC_INT>(
                       owner_executor_same_owner_claim_conflicts.load(std::memory_order_relaxed)));
  add_mapping_pair(
      map, "executor_owner_exceptions",
      static_cast<LPC_INT>(owner_executor_owner_exceptions.load(std::memory_order_relaxed)));
  add_mapping_pair(
      map, "executor_task_exceptions",
      static_cast<LPC_INT>(owner_executor_task_exceptions.load(std::memory_order_relaxed)));
  add_mapping_pair(
      map, "executor_task_bad_alloc",
      static_cast<LPC_INT>(owner_executor_task_bad_alloc.load(std::memory_order_relaxed)));
  add_mapping_pair(
      map, "executor_task_unknown_exceptions",
      static_cast<LPC_INT>(owner_executor_task_unknown_exceptions.load(std::memory_order_relaxed)));
  add_mapping_pair(map, "executor_active_claims", status.active_claim_count);
  add_mapping_pair(map, "ordinary_lpc_default_closed", 1);
  add_mapping_pair(map, "ordinary_lpc_activation_policy_ready", 1);
  add_mapping_pair(map, "ordinary_lpc_dispatch_path_ready", 1);
  add_mapping_pair(map, "ordinary_lpc_explicit_open_required", 1);
  add_mapping_string(map, "ordinary_lpc_activation_policy", "default_closed_explicit_open");
  add_mapping_string(map, "ordinary_lpc_next_blocker", "");
  add_mapping_string(map, "executor_contract_version", kOwnerExecutorContractVersion);
  add_mapping_string(map, "executor_model", "owner_executor");
  add_mapping_string(map, "executor_dispatch_model", "descriptor_manifest");
  add_mapping_string(map, "executor_lpc_model", "default_closed_explicit_open");
  add_mapping_string(map, "ordinary_lpc_default_policy", "default_closed_explicit_open");
  auto* allowlist = owner_lpc_task_allowlist_array();
  add_mapping_pair(map, "lpc_task_allowlist_count",
                   static_cast<LPC_INT>(owner_lpc_task_descriptors().size()));
  add_mapping_array(map, "lpc_task_allowlist", allowlist);
  free_array(allowlist);

  auto* lpc_contracts = owner_lpc_task_contracts_array();
  add_mapping_array(map, "executor_lpc_task_contracts", lpc_contracts);
  free_array(lpc_contracts);

  auto* task_contracts = owner_executor_task_contracts_array();
  add_mapping_array(map, "executor_task_dispatch_contracts", task_contracts);
  free_array(task_contracts);

  add_mapping_owned_mapping(map, "executor_task_contract", owner_task_contract_mapping());
  add_mapping_owned_mapping(map, "vm_context_contract", vm_context_contract_mapping());
  add_mapping_owned_mapping(map, "frozen_payload_contract", frozen_payload_contract_mapping());
  add_mapping_owned_mapping(map, "gateway_owner_task_contract",
                            gateway_owner_task_contract_mapping());
  add_mapping_owned_mapping(map, "owner_executor_boundary_contract",
                            owner_executor_boundary_contract_mapping());
  add_mapping_owned_mapping(map, "executor_queue_fairness",
                            owner_queue_fairness_mapping(status.fairness));
  add_mapping_pair(map, "queue_depth", status.queue_depth);
  add_mapping_pair(map, "executor_runnable_queue_depth", status.executor_runnable_queue_depth);
  add_mapping_pair(map, "executor_safe_queue_depth", status.executor_safe_queue_depth);
  add_mapping_pair(map, "main_required_queue_depth", status.main_required_queue_depth);
  add_mapping_pair(map, "runnable_owner_count", status.runnable_owner_count);
  add_mapping_pair(map, "main_queue_depth", status.main_queue_depth);
  add_mapping_pair(map, "main_runnable_owner_count", status.main_runnable_owner_count);
  add_mapping_pair(map, "pending_futures", status.pending_futures);
  add_owner_runtime_v2_status_fields(map, status);
  add_mapping_pair(map, "main_active_owners", status.active_main_owner_count);
  add_mapping_pair(map, "main_queued",
                   static_cast<LPC_INT>(owner_main_queued.load(std::memory_order_relaxed)));
  add_mapping_pair(map, "main_dispatched",
                   static_cast<LPC_INT>(owner_main_dispatched.load(std::memory_order_relaxed)));
  add_mapping_pair(map, "main_stale",
                   static_cast<LPC_INT>(owner_main_stale.load(std::memory_order_relaxed)));
  add_mapping_pair(map, "main_destructed",
                   static_cast<LPC_INT>(owner_main_destructed.load(std::memory_order_relaxed)));
  add_mapping_pair(map, "main_budget_yields",
                   static_cast<LPC_INT>(owner_main_budget_yields.load(std::memory_order_relaxed)));
  add_mapping_pair(map, "main_owner_claims",
                   static_cast<LPC_INT>(owner_main_owner_claims.load(std::memory_order_relaxed)));
  add_mapping_pair(map, "main_owner_releases",
                   static_cast<LPC_INT>(owner_main_owner_releases.load(std::memory_order_relaxed)));
}

mapping_t* vm_owner_thread_status() {
  OwnerStatusSnapshot status;
  {
    std::lock_guard<std::mutex> lock(owner_runtime_mutex);
    status = owner_status_snapshot_locked();
  }
  status.pending_futures = owner_pending_future_count();
  auto* map = allocate_mapping(192);
  add_owner_runtime_status_fields(map, status);
  add_mapping_pair(map, "enabled", status.threads_enabled ? 1 : 0);
  add_mapping_pair(map, "thread_count", static_cast<LPC_INT>(status.thread_count));
  add_mapping_pair(map, "stopping", status.thread_stopping ? 1 : 0);
  add_mapping_pair(map, "thread_dispatched",
                   static_cast<LPC_INT>(owner_thread_dispatched.load(std::memory_order_relaxed)));
  add_mapping_pair(
      map, "thread_context_bound",
      static_cast<LPC_INT>(owner_thread_context_bound.load(std::memory_order_relaxed)));
  add_mapping_pair(
      map, "thread_object_store_isolated",
      static_cast<LPC_INT>(owner_thread_object_store_isolated.load(std::memory_order_relaxed)));
  add_mapping_pair(map, "thread_owner_bound",
                   static_cast<LPC_INT>(owner_thread_owner_bound.load(std::memory_order_relaxed)));
  add_mapping_pair(
      map, "thread_owner_cleared",
      static_cast<LPC_INT>(owner_thread_owner_cleared.load(std::memory_order_relaxed)));
  add_mapping_pair(
      map, "thread_execution_cleared",
      static_cast<LPC_INT>(owner_thread_execution_cleared.load(std::memory_order_relaxed)));
  add_mapping_pair(
      map, "thread_lpc_canary_flag_cleared",
      static_cast<LPC_INT>(owner_thread_lpc_canary_flag_cleared.load(std::memory_order_relaxed)));
  add_mapping_pair(
      map, "thread_context_leak_detected",
      static_cast<LPC_INT>(owner_thread_context_leak_detected.load(std::memory_order_relaxed)));
  add_mapping_pair(map, "thread_lpc_rejected",
                   static_cast<LPC_INT>(owner_thread_lpc_rejected.load(std::memory_order_relaxed)));
  add_mapping_pair(
      map, "thread_owner_state_guarded",
      static_cast<LPC_INT>(owner_thread_owner_state_guarded.load(std::memory_order_relaxed)));
  add_mapping_pair(
      map, "thread_message_dispatched",
      static_cast<LPC_INT>(owner_thread_message_dispatched.load(std::memory_order_relaxed)));
  add_mapping_pair(
      map, "thread_lpc_probe_executed",
      static_cast<LPC_INT>(owner_thread_lpc_probe_executed.load(std::memory_order_relaxed)));
  add_mapping_pair(
      map, "thread_lpc_probe_failed",
      static_cast<LPC_INT>(owner_thread_lpc_probe_failed.load(std::memory_order_relaxed)));
  add_mapping_pair(
      map, "thread_lpc_probe_guarded",
      static_cast<LPC_INT>(owner_thread_lpc_probe_guarded.load(std::memory_order_relaxed)));
  add_mapping_pair(
      map, "thread_lpc_canary_executed",
      static_cast<LPC_INT>(owner_thread_lpc_canary_executed.load(std::memory_order_relaxed)));
  add_mapping_pair(
      map, "thread_lpc_canary_succeeded",
      static_cast<LPC_INT>(owner_thread_lpc_canary_succeeded.load(std::memory_order_relaxed)));
  add_mapping_pair(
      map, "thread_lpc_canary_failed",
      static_cast<LPC_INT>(owner_thread_lpc_canary_failed.load(std::memory_order_relaxed)));
  add_mapping_pair(
      map, "thread_lpc_canary_rejected",
      static_cast<LPC_INT>(owner_thread_lpc_canary_rejected.load(std::memory_order_relaxed)));
  add_mapping_pair(
      map, "thread_lpc_task_executed",
      static_cast<LPC_INT>(owner_thread_lpc_task_executed.load(std::memory_order_relaxed)));
  add_mapping_pair(
      map, "thread_lpc_task_succeeded",
      static_cast<LPC_INT>(owner_thread_lpc_task_succeeded.load(std::memory_order_relaxed)));
  add_mapping_pair(
      map, "thread_lpc_task_failed",
      static_cast<LPC_INT>(owner_thread_lpc_task_failed.load(std::memory_order_relaxed)));
  add_mapping_pair(
      map, "thread_lpc_task_rejected",
      static_cast<LPC_INT>(owner_thread_lpc_task_rejected.load(std::memory_order_relaxed)));
  add_mapping_pair(map, "max_owner_threads", 4);
  add_mapping_pair(map, "executor_task_budget", kOwnerExecutorTaskBudget);
  add_mapping_pair(map, "deferred_target_releases",
                   static_cast<LPC_INT>(status.deferred_target_release_count));
  add_mapping_pair(map, "thread_starts",
                   static_cast<LPC_INT>(owner_thread_starts.load(std::memory_order_relaxed)));
  add_mapping_pair(map, "thread_stops",
                   static_cast<LPC_INT>(owner_thread_stops.load(std::memory_order_relaxed)));
  return map;
}

mapping_t* vm_owner_runtime_status() {
  OwnerStatusSnapshot status;
  {
    std::lock_guard<std::mutex> lock(owner_runtime_mutex);
    status = owner_status_snapshot_locked();
  }
  status.pending_futures = owner_pending_future_count();
  auto* map = allocate_mapping(192);
  add_owner_runtime_status_fields(map, status);
  add_mapping_pair(map, "multicore_mode", vm_multicore_mode());
  add_mapping_string(map, "multicore_mode_name", vm_multicore_mode_name(vm_multicore_mode()));
  add_mapping_pair(map, "audit_enabled", vm_multicore_audit_enabled() ? 1 : 0);
  add_mapping_pair(map, "enforced", vm_multicore_enforced() ? 1 : 0);
  add_mapping_string(map, "default_owner_id", kDefaultOwnerId);
  add_mapping_pair(map, "destructed_object_backlog",
                   static_cast<LPC_INT>(vm_destructed_object_backlog_size()));
  add_mapping_pair(map, "destructed_object_cleanup_total",
                   static_cast<LPC_INT>(vm_destructed_object_cleanup_total()));
  add_mapping_pair(map, "destructed_object_cleanup_batches",
                   static_cast<LPC_INT>(vm_destructed_object_cleanup_batches()));
  add_mapping_pair(map, "destructed_object_cleanup_last_removed",
                   static_cast<LPC_INT>(vm_destructed_object_cleanup_last_removed()));
  add_mapping_pair(map, "destructed_object_incremental_cleanup_ready", 1);
  add_mapping_pair(map, "owner_threads", static_cast<LPC_INT>(status.thread_count));
  add_mapping_pair(map, "total_enqueued",
                   static_cast<LPC_INT>(total_enqueued.load(std::memory_order_relaxed)));
  add_mapping_pair(map, "total_drained",
                   static_cast<LPC_INT>(total_drained.load(std::memory_order_relaxed)));
  add_mapping_pair(map, "future_count", owner_future_store.size());
  add_mapping_pair(map, "future_terminal_take_ready", 1);
  add_mapping_pair(map, "futures_completed",
                   static_cast<LPC_INT>(owner_future_store.completed_count()));
  add_mapping_pair(map, "futures_failed", static_cast<LPC_INT>(owner_future_store.failed_count()));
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
  add_mapping_pair(
      map, "enforced_blocks",
      static_cast<LPC_INT>(total_cross_owner_enforced_blocks.load(std::memory_order_relaxed)));
  add_mapping_pair(map, "object_store_sync_rejections",
                   static_cast<LPC_INT>(vm_context_object_store_sync_rejections()));
  return map;
}