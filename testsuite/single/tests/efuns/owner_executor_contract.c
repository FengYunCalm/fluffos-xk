/* The owner executor contract as vm_owner_runtime_status() and
 * vm_owner_thread_status() report it: every dispatch entry, callback route,
 * message route and frozen-payload rule the scheduler promises. */

#include "/include/owner_contract_asserts.h"

void assert_owner_executor_contract(mapping status) {
  mapping contract = status["executor_task_contract"];
  mapping vm_context_contract = status["vm_context_contract"];
  mapping frozen_payload_contract = status["frozen_payload_contract"];
  mapping gateway_contract = status["gateway_owner_task_contract"];
  mapping boundary_contract = status["owner_executor_boundary_contract"];
  mapping fairness = status["executor_queue_fairness"];
  mixed *lpc_contracts = status["executor_lpc_task_contracts"];
  mixed *dispatch_contracts = status["executor_task_dispatch_contracts"];
  mapping dispatch_contract = ([]);
  mapping readonly_contract;
  mixed *nested_lpc_contracts;
  mixed *callback_task_contracts;
  mixed *nested_callback_contracts;
  int i;
  int found_player_domain;
  int found_economy_domain;

  ASSERT(mapp(contract));
  ASSERT(mapp(vm_context_contract));
  assert_vm_context_contract(vm_context_contract);
  ASSERT(mapp(frozen_payload_contract));
  assert_frozen_payload_contract(frozen_payload_contract);
  ASSERT(mapp(gateway_contract));
  assert_gateway_owner_task_contract(gateway_contract);
  ASSERT(mapp(boundary_contract));
  ASSERT_EQ(1, boundary_contract["contract_version"]);
  ASSERT_EQ("owner_executor_boundary_v1", boundary_contract["boundary_model"]);
  ASSERT_EQ("OwnerExecutor", boundary_contract["class_name"]);
  ASSERT_EQ(1, boundary_contract["class_extracted"]);
  ASSERT_EQ(1, boundary_contract["module_extracted"]);
  ASSERT_EQ(1, boundary_contract["compilation_unit_extracted"]);
  ASSERT_EQ(0, boundary_contract["depends_on_owner_cc_internal_state"]);
  ASSERT_EQ(1, boundary_contract["owner_runtime_split_ready"]);
  ASSERT_EQ(
    "runtime_v4_modules_with_owner_runtime_coordinator",
    boundary_contract["owner_runtime_split_model"]
  );
  ASSERT_EQ(1, boundary_contract["owner_runtime_v4_hardening_ready"]);
  ASSERT_EQ(1, boundary_contract["owner_runtime_benchmark_smoke_ready"]);
  ASSERT_EQ("owner_runtime_bench_v1", boundary_contract["owner_runtime_benchmark_schema"]);
  ASSERT_EQ(1, boundary_contract["owner_runtime_stress_profile_ready"]);
  ASSERT_EQ("tools/owner-runtime-v4-stress.sh", boundary_contract["owner_runtime_stress_entry"]);
  ASSERT_EQ(1, boundary_contract["lpc_modern_runtime_stress_ready"]);
  ASSERT_EQ(
    "tools/lpc-modern-runtime-stress.sh",
    boundary_contract["lpc_modern_runtime_stress_entry"]
  );
  ASSERT_EQ(1, boundary_contract["owner_runtime_layering_guard_ready"]);
  ASSERT_EQ(1, boundary_contract["owner_runtime_coordinator_module_ready"]);
  ASSERT_EQ("OwnerRuntimeCoordinator", boundary_contract["owner_runtime_store_owner"]);
  ASSERT_EQ(1, boundary_contract["lpc_modern_profile_ready"]);
  ASSERT_EQ("lpc_modern_profile_v1", boundary_contract["lpc_modern_profile_schema"]);
  ASSERT_EQ("opt_in_pragma", boundary_contract["lpc_modern_profile_mode"]);
  ASSERT_EQ(1, boundary_contract["lpc_vm_profile_ready"]);
  ASSERT_EQ("lpc_vm_profile_v1", boundary_contract["lpc_vm_profile_schema"]);
  ASSERT_EQ(1, boundary_contract["lpc_vm_benchmark_smoke_ready"]);
  ASSERT_EQ("lpc_vm_bench_v1", boundary_contract["lpc_vm_benchmark_schema"]);
  ASSERT_EQ(1, boundary_contract["lpc_vm_hot_path_profile_ready"]);
  ASSERT_EQ("opcode_efun_call_other_function_pointer_parser_mapping_string_v1",
    boundary_contract["lpc_vm_hot_path_profile_model"]);
  ASSERT_EQ(1, boundary_contract["object_store_benchmark_smoke_ready"]);
  ASSERT_EQ("object_store_bench_v1", boundary_contract["object_store_benchmark_schema"]);
  ASSERT_EQ(1, boundary_contract["lpc_apply_dispatch_cache_probe_ready"]);
  ASSERT_EQ(1, boundary_contract["lpc_opcode_dispatch_profile_ready"]);
  ASSERT_EQ(1, boundary_contract["lpc_efun_dispatch_profile_ready"]);
  ASSERT_EQ(1, boundary_contract["lpc_call_other_profile_ready"]);
  ASSERT_EQ(1, boundary_contract["lpc_function_pointer_profile_ready"]);
  ASSERT_EQ(1, boundary_contract["lpc_parser_action_profile_ready"]);
  ASSERT_EQ(1, boundary_contract["lpc_mapping_string_profile_ready"]);
  ASSERT_EQ(1, boundary_contract["lpc_dispatch_cache_ready"]);
  ASSERT_EQ(
    "apply_dispatch_thread_local_direct_cache_v1",
    boundary_contract["lpc_dispatch_cache_model"]
  );
  ASSERT_EQ(1, boundary_contract["lpc_jit_experiment_default_off"]);
  ASSERT_EQ(1, boundary_contract["modern_lpc_pragma_ready"]);
  ASSERT_EQ(1, boundary_contract["strict_owner_pragma_ready"]);
  ASSERT_EQ("strict_owner_owner_safe_payloads_v1", boundary_contract["strict_owner_policy"]);
  ASSERT_EQ(1, boundary_contract["lpc_source_encoding_ready"]);
  ASSERT_EQ("lpc_source_encoding_v1", boundary_contract["lpc_source_encoding_schema"]);
  ASSERT_EQ("utf-8", boundary_contract["vm_internal_string_encoding"]);
  ASSERT_EQ(1, boundary_contract["session_encoding_contract_ready"]);
  ASSERT_EQ(1, boundary_contract["gateway_encoding_boundary_ready"]);
  ASSERT_EQ(1, boundary_contract["encoding_audit_ready"]);
  ASSERT_EQ(1, boundary_contract["legacy_lpc_default_closed"]);
  ASSERT_EQ(1, boundary_contract["owner_safe_future_api_ready"]);
  ASSERT_EQ(1, boundary_contract["owner_safe_lpc_api_failure_schema_ready"]);
  ASSERT_EQ("owner_safe_lpc_api_failure_v1",
    boundary_contract["owner_safe_lpc_api_failure_schema"]);
  ASSERT_EQ("success,ok,code,error,reason,api,trace_id",
    boundary_contract["owner_safe_lpc_api_return_fields"]);
  ASSERT_EQ(1, boundary_contract["owner_async_api_ready"]);
  ASSERT_EQ(1, boundary_contract["owner_await_poll_adapter_ready"]);
  ASSERT_EQ(0, boundary_contract["owner_await_coroutine_runtime_ready"]);
  ASSERT_EQ(1, boundary_contract["freeze_snapshot_api_ready"]);
  ASSERT_EQ("validated_deep_copy", boundary_contract["freeze_snapshot_model"]);
  ASSERT_EQ(1, boundary_contract["lpc_value_object_profile_ready"]);
  ASSERT_EQ("frozen_snapshot_value_object_v1", boundary_contract["lpc_value_object_model"]);
  ASSERT_EQ(0, boundary_contract["lpc_value_object_live_lifecycle_member"]);
  ASSERT_EQ(1, boundary_contract["lpc_value_object_cross_owner_payload_safe"]);
  ASSERT_EQ(1, boundary_contract["owner_snapshot_persistence_ready"]);
  ASSERT_EQ("owner_snapshot_serialized_payload_v1",
    boundary_contract["owner_snapshot_persistence_model"]);
  ASSERT_EQ("main_thread_file_adapter", boundary_contract["owner_snapshot_persistence_adapter"]);
  ASSERT_EQ(1, boundary_contract["owner_snapshot_direct_save_hot_path_audit_ready"]);
  ASSERT_EQ(1, boundary_contract["owner_commit_api_ready"]);
  ASSERT_EQ("owner_commit_boundary_record", boundary_contract["owner_commit_model"]);
  ASSERT_EQ(1, boundary_contract["owner_task_manifest_module_ready"]);
  ASSERT_EQ(1, boundary_contract["owner_trace_store_ready"]);
  ASSERT_EQ(1, boundary_contract["owner_future_store_ready"]);
  ASSERT_EQ(1, boundary_contract["owner_scheduler_state_ready"]);
  ASSERT_EQ(1, boundary_contract["owner_metrics_store_ready"]);
  ASSERT_EQ(1, boundary_contract["object_store_owner_fast_path_ready"]);
  ASSERT_EQ(0, boundary_contract["object_store_global_fallback_on_owner_fast_path"]);
  ASSERT_EQ(1, boundary_contract["object_handle_capability_ready"]);
  ASSERT_EQ("object_handle_capability_v1", boundary_contract["object_handle_capability_model"]);
  ASSERT_EQ("owner_runtime", boundary_contract["object_handle_permission_intent_default"]);
  ASSERT_EQ(1, boundary_contract["owner_scheduler_backpressure_ready"]);
  ASSERT_EQ(
    "observe_then_reject_new_tasks",
    boundary_contract["owner_scheduler_backpressure_strategy"]
  );
  ASSERT_EQ(4096, boundary_contract["owner_scheduler_max_owner_queue_depth"]);
  ASSERT_EQ(1, boundary_contract["owner_scheduler_fairness_guard_ready"]);
  ASSERT_EQ(1, boundary_contract["owner_future_timeout_cancel_drop_cleanup_ready"]);
  ASSERT_EQ(1, boundary_contract["dependency_manifest_ready"]);
  ASSERT_EQ(1, boundary_contract["runtime_dependency_contract_version"]);
  ASSERT_EQ("owner_scheduler_state,owner_task_manifest,owner_trace_store,owner_future_store,"
    "owner_runtime_metrics,task_dispatch,vm_context",
    boundary_contract["dependency_domains"]);
  ASSERT_EQ(1, boundary_contract["future_completion_dependency"]);
  ASSERT_EQ(1, boundary_contract["owner_runtime_facade_required"]);
  ASSERT_EQ(1, boundary_contract["owner_runtime_facade_ready"]);
  ASSERT_EQ("owner_executor_runtime_facade_v1", boundary_contract["owner_runtime_facade_model"]);
  ASSERT_EQ(
    "scheduler_state,mailbox_state,future_completion",
    boundary_contract["owner_runtime_facade_domains"]
  );
  ASSERT_EQ(1, boundary_contract["owner_runtime_facade_scheduler_ready"]);
  ASSERT_EQ(1, boundary_contract["owner_runtime_facade_future_completion_ready"]);
  ASSERT_EQ("", boundary_contract["compilation_unit_blocker"]);
  ASSERT_EQ(1, boundary_contract["claim_release_boundary_ready"]);
  ASSERT_EQ(1, boundary_contract["budget_boundary_ready"]);
  ASSERT_EQ(1, boundary_contract["thread_context_boundary_ready"]);
  ASSERT_EQ(1, boundary_contract["dispatch_manifest_boundary_ready"]);
  ASSERT_EQ(1, boundary_contract["same_owner_serial_required"]);
  ASSERT_EQ(1, boundary_contract["main_required_tasks_excluded"]);
  ASSERT_EQ(0, boundary_contract["target_handle_messages_main_required"]);
  ASSERT_EQ(1, boundary_contract["target_handle_messages_executor_safe"]);
  ASSERT_EQ(1, boundary_contract["compute_result_executor_safe"]);
  ASSERT_EQ(1, boundary_contract["executor_callback_task_boundary_ready"]);
  ASSERT_EQ(1, boundary_contract["executor_callback_allowlist_ready"]);
  ASSERT_EQ(1, boundary_contract["owner_callback_admission_unified"]);
  ASSERT_EQ(1, boundary_contract["owner_callback_diagnostics_ready"]);
  ASSERT_EQ(
    "owner_callback_diagnostics_v1",
    boundary_contract["owner_callback_diagnostics_schema"]
  );
  ASSERT_EQ(
    "owner_callback_failure_code_v1",
    boundary_contract["owner_callback_failure_code_schema"]
  );
  ASSERT_EQ(
    "owner_callback_drop_reason_v1",
    boundary_contract["owner_callback_drop_reason_schema"]
  );
  ASSERT_EQ(1, boundary_contract["owner_callback_allowlist_complete"]);
  ASSERT_EQ("heartbeat,call_out,async_callback,dns_callback,socket_callback,gateway_command_execute,ed_callback",
    boundary_contract["owner_callback_supported_kinds"]);
  ASSERT_EQ(1, boundary_contract["owner_callback_payload_strict_diagnostics_ready"]);
  ASSERT_EQ(
    "owner_callback_payload_policy_v1",
    boundary_contract["owner_callback_payload_policy_schema"]
  );
  ASSERT_EQ(
    "frozen_payload_or_owner_handle_only",
    boundary_contract["owner_callback_payload_policy"]
  );
  ASSERT_EQ("owner_scheduler_backpressure,callback_not_allowlisted,callback_invalid_target,owner_epoch_mismatch,"
    "target_destructed,target_stale,admission_rejected,task_dropped",
    boundary_contract["owner_callback_failure_codes"]);
  ASSERT_EQ("none,owner_scheduler_backpressure,callback_not_allowlisted,callback_invalid_target,"
    "owner_epoch_mismatch,target_destructed,target_stale,admission_rejected,task_dropped",
    boundary_contract["owner_callback_drop_reasons"]);
  ASSERT_EQ(1, boundary_contract["owner_callback_human_reason_ready"]);
  ASSERT_EQ(
    "owner_callback_failure_reason_v1",
    boundary_contract["owner_callback_failure_reason_schema"]
  );
  ASSERT_EQ(1, boundary_contract["executor_callback_cleanup_main_required"]);
  ASSERT_EQ(1, boundary_contract["executor_callback_main_adapter_ready"]);
  ASSERT_EQ(6, boundary_contract["executor_callback_allowlist_count"]);
  ASSERT_EQ("heartbeat,call_out,async_callback,dns_callback,socket_callback,ed_callback",
    boundary_contract["executor_callback_allowlist"]);
  ASSERT_EQ(1, boundary_contract["heartbeat_owner_executor_ready"]);
  ASSERT_EQ("heartbeat", boundary_contract["heartbeat_owner_executor_task_type"]);
  ASSERT_EQ(
    "owner_main_queue_callback_adapter",
    boundary_contract["heartbeat_owner_executor_route"]
  );
  ASSERT_EQ("", boundary_contract["heartbeat_owner_executor_fallback_route"]);
  ASSERT_EQ(
    "main_thread_callback_adapter_after_owner_admission",
    boundary_contract["heartbeat_owner_executor_policy"]
  );
  ASSERT_EQ(1, boundary_contract["heartbeat_owner_executor_fallback_main_ready"]);
  ASSERT_EQ(0, boundary_contract["heartbeat_current_object_thread_local"]);
  ASSERT_EQ(1, boundary_contract["callout_owner_executor_ready"]);
  ASSERT_EQ("call_out", boundary_contract["callout_owner_executor_task_type"]);
  ASSERT_EQ("owner_main_queue_callback_adapter", boundary_contract["callout_owner_executor_route"]);
  ASSERT_EQ("", boundary_contract["callout_owner_executor_fallback_route"]);
  ASSERT_EQ(
    "main_thread_callback_adapter_after_owner_admission",
    boundary_contract["callout_owner_executor_policy"]
  );
  ASSERT_EQ(1, boundary_contract["callout_owner_executor_expired_handle_detach_ready"]);
  ASSERT_EQ(1, boundary_contract["callout_owner_executor_cleanup_main_ready"]);
  ASSERT_EQ(1, boundary_contract["callout_owner_executor_drop_cleanup_ready"]);
  ASSERT_EQ(1, boundary_contract["callout_owner_executor_fallback_main_ready"]);
  ASSERT_EQ(1, boundary_contract["async_owner_executor_ready"]);
  ASSERT_EQ("async_callback", boundary_contract["async_owner_executor_task_type"]);
  ASSERT_EQ("owner_main_queue_callback_adapter", boundary_contract["async_owner_executor_route"]);
  ASSERT_EQ("", boundary_contract["async_owner_executor_fallback_route"]);
  ASSERT_EQ(
    "main_thread_callback_adapter_after_owner_admission",
    boundary_contract["async_owner_executor_policy"]
  );
  ASSERT_EQ("frozen_deep_copy_result", boundary_contract["async_owner_executor_result_policy"]);
  ASSERT_EQ(1, boundary_contract["async_owner_executor_cleanup_main_ready"]);
  ASSERT_EQ(1, boundary_contract["async_owner_executor_drop_cleanup_ready"]);
  ASSERT_EQ(1, boundary_contract["dns_owner_executor_ready"]);
  ASSERT_EQ("dns_callback", boundary_contract["dns_owner_executor_task_type"]);
  ASSERT_EQ("owner_main_queue_callback_adapter", boundary_contract["dns_owner_executor_route"]);
  ASSERT_EQ("", boundary_contract["dns_owner_executor_fallback_route"]);
  ASSERT_EQ(
    "main_thread_callback_adapter_after_owner_admission",
    boundary_contract["dns_owner_executor_policy"]
  );
  ASSERT_EQ("frozen_deep_copy_result", boundary_contract["dns_owner_executor_result_policy"]);
  ASSERT_EQ(1, boundary_contract["dns_owner_executor_owner_epoch_capture_ready"]);
  ASSERT_EQ(1, boundary_contract["dns_owner_executor_cleanup_main_ready"]);
  ASSERT_EQ(1, boundary_contract["dns_owner_executor_drop_cleanup_ready"]);
  ASSERT_EQ(1, boundary_contract["socket_owner_executor_ready"]);
  ASSERT_EQ("socket_callback", boundary_contract["socket_owner_executor_task_type"]);
  ASSERT_EQ("owner_main_queue_callback_adapter", boundary_contract["socket_owner_executor_route"]);
  ASSERT_EQ("", boundary_contract["socket_owner_executor_fallback_route"]);
  ASSERT_EQ(
    "main_thread_callback_adapter_after_owner_admission",
    boundary_contract["socket_owner_executor_policy"]
  );
  ASSERT_EQ("frozen_deep_copy_args", boundary_contract["socket_owner_executor_result_policy"]);
  ASSERT_EQ(1, boundary_contract["socket_owner_executor_cleanup_main_ready"]);
  ASSERT_EQ(1, boundary_contract["socket_owner_executor_drop_cleanup_ready"]);
  ASSERT_EQ(0, boundary_contract["socket_release_main_required"]);
  ASSERT_EQ(1, boundary_contract["socket_release_owner_safe_handshake_ready"]);
  ASSERT_EQ("synchronous_release_acquire_owner_epoch_guard",
    boundary_contract["socket_release_owner_safe_handshake_policy"]);
  ASSERT_EQ(1, boundary_contract["socket_release_owner_epoch_guard_ready"]);
  ASSERT_EQ(0, boundary_contract["gateway_command_rejected"]);
  ASSERT_EQ(1, boundary_contract["gateway_command_executor_activation_ready"]);
  ASSERT_EQ(1, boundary_contract["gateway_command_execute_ready"]);
  ASSERT_EQ("gateway_command_execute", boundary_contract["gateway_command_execute_task_type"]);
  ASSERT_EQ("owner_main_queue_io_adapter", boundary_contract["gateway_command_execute_route"]);
  ASSERT_EQ("", boundary_contract["gateway_command_execute_fallback_route"]);
  ASSERT_EQ(
    "main_thread_io_adapter_until_interactive_detached",
    boundary_contract["gateway_command_execute_policy"]
  );
  ASSERT_EQ(
    "owner_private_command_snapshot",
    boundary_contract["gateway_command_execute_payload_policy"]
  );
  ASSERT_EQ(1, boundary_contract["gateway_command_execute_reply_queue_main_ready"]);
  ASSERT_EQ(1, boundary_contract["gateway_command_execute_stale_drop_ready"]);
  ASSERT_EQ(1, boundary_contract["gateway_command_execute_context_cleanup_ready"]);
  ASSERT_EQ(1, boundary_contract["gateway_command_execute_session_revalidate_ready"]);
  ASSERT_EQ(1, boundary_contract["ordinary_lpc_default_closed"]);
  ASSERT_EQ(1, boundary_contract["ordinary_lpc_explicit_open_required"]);
  ASSERT_EQ("explicit_open_same_owner_only", boundary_contract["ordinary_lpc_policy"]);
  ASSERT_EQ(0, boundary_contract["lpc_surface_expanded"]);
  ASSERT_EQ(1, boundary_contract["registered_owner_task_domains_ready"]);
  ASSERT_EQ(1, boundary_contract["owner_service_shard_registry_ready"]);
  ASSERT_EQ("owner_service_shard_registry_v1",
    boundary_contract["owner_service_shard_registry_schema"]);
  ASSERT_EQ(18, boundary_contract["owner_service_shard_domain_count"]);
  ASSERT_EQ("readonly,player,room,session,item,economy,combat,mail,reward,world,persistence,"
    "team,guild,sect,quest,rank,crafting,life_skill",
    boundary_contract["owner_service_shard_domains"]);
  ASSERT_EQ(1, boundary_contract["owner_service_registry_lpc_domain_alignment_ready"]);
  ASSERT_EQ(1, boundary_contract["owner_tick_group_scheduler_ready"]);
  ASSERT_EQ("owner_tick_group_scheduler_v1",
    boundary_contract["owner_tick_group_scheduler_schema"]);
  ASSERT_EQ(6, boundary_contract["owner_tick_group_count"]);
  ASSERT_EQ("gateway_command,heartbeat,callout,socket_async,service_tick,diagnostic",
    boundary_contract["owner_tick_groups"]);
  ASSERT_EQ(1, boundary_contract["owner_scheduler_tuning_config_ready"]);
  ASSERT_EQ("owner_scheduler_tuning_v1", boundary_contract["owner_scheduler_tuning_config_schema"]);
  ASSERT_EQ(
    "owner_service_registry",
    boundary_contract["owner_scheduler_tick_group_budget_source"]
  );
  ASSERT_EQ(1, boundary_contract["owner_scheduler_priority_groups_ready"]);
  ASSERT_EQ(1, boundary_contract["owner_scheduler_tick_group_backpressure_ready"]);
  ASSERT_EQ(1, boundary_contract["owner_scheduler_starvation_guard_ready"]);
  ASSERT_EQ(1, boundary_contract["target_owner_message_executor_ready"]);
  ASSERT_EQ(0, boundary_contract["normal_path_main_fallback_count"]);
  ASSERT_EQ(1, boundary_contract["normal_path_main_fallback_ready"]);
  ASSERT_EQ(1, boundary_contract["main_fallback_policy_ready"]);
  ASSERT_EQ("explicit_policy", boundary_contract["main_fallback_classification"]);
  ASSERT_EQ(1, boundary_contract["session_fifo_contract_ready"]);
  ASSERT_EQ(1, boundary_contract["gateway_io_adapter_only_ready"]);
  ASSERT_EQ("main_thread_io_adapter", boundary_contract["gateway_io_boundary"]);
  ASSERT_EQ(1, boundary_contract["callback_payload_strict_ready"]);
  ASSERT_EQ(1, boundary_contract["service_shard_executor_ready"]);
  ASSERT_EQ(1, boundary_contract["domain_task_registry_mudlib_aligned"]);
  ASSERT_EQ(1, boundary_contract["keyed_service_shard_ready"]);
  ASSERT_EQ(0, boundary_contract["hot_path_service_owner_single_point"]);
  ASSERT(boundary_contract["hot_path_service_shard_count"] > 0);
  ASSERT_EQ("keyed_service_shard_for_hot_paths",
    boundary_contract["owner_service_shard_policy_model"]);
  ASSERT_EQ(0, boundary_contract["target_owner_message_main_fallback"]);
  ASSERT_EQ(1, boundary_contract["production_perfect_contract_ready"]);
  ASSERT_EQ(0, boundary_contract["facade_only_runtime_claims"]);
  ASSERT(mapp(fairness));
  ASSERT_EQ("owner_executor_v2", status["executor_contract_version"]);
  ASSERT_EQ("owner_executor", status["executor_model"]);
  ASSERT_EQ("descriptor_manifest", status["executor_dispatch_model"]);
  ASSERT_EQ("default_closed_explicit_open", status["executor_lpc_model"]);
  ASSERT_EQ("default_closed_explicit_open", status["ordinary_lpc_default_policy"]);
  ASSERT_EQ(1, status["ordinary_lpc_default_closed"]);
  ASSERT_EQ(1, status["ordinary_lpc_activation_policy_ready"]);
  ASSERT_EQ(1, status["ordinary_lpc_dispatch_path_ready"]);
  ASSERT_EQ(1, status["ordinary_lpc_explicit_open_required"]);
  ASSERT_EQ("default_closed_explicit_open", status["ordinary_lpc_activation_policy"]);
  ASSERT_EQ("", status["ordinary_lpc_next_blocker"]);
  ASSERT_EQ(1, status["owner_runtime_split_ready"]);
  ASSERT_EQ(
    "runtime_v4_modules_with_owner_runtime_coordinator",
    status["owner_runtime_split_model"]
  );
  ASSERT_EQ(1, status["owner_runtime_v4_hardening_ready"]);
  ASSERT_EQ(1, status["owner_runtime_benchmark_smoke_ready"]);
  ASSERT_EQ("owner_runtime_bench_v1", status["owner_runtime_benchmark_schema"]);
  ASSERT_EQ(1, status["lpc_modern_runtime_stress_ready"]);
  ASSERT_EQ("tools/lpc-modern-runtime-stress.sh", status["lpc_modern_runtime_stress_entry"]);
  ASSERT_EQ(1, status["owner_runtime_stress_profile_ready"]);
  ASSERT_EQ("tools/owner-runtime-v4-stress.sh", status["owner_runtime_stress_entry"]);
  ASSERT_EQ(1, status["owner_runtime_layering_guard_ready"]);
  ASSERT_EQ(1, status["owner_runtime_coordinator_module_ready"]);
  ASSERT_EQ(1, status["lpc_modern_profile_ready"]);
  ASSERT_EQ("lpc_modern_profile_v1", status["lpc_modern_profile_schema"]);
  ASSERT_EQ("opt_in_pragma", status["lpc_modern_profile_mode"]);
  ASSERT_EQ(1, status["lpc_vm_profile_ready"]);
  ASSERT_EQ("lpc_vm_profile_v1", status["lpc_vm_profile_schema"]);
  ASSERT_EQ(1, status["lpc_vm_benchmark_smoke_ready"]);
  ASSERT_EQ("lpc_vm_bench_v1", status["lpc_vm_benchmark_schema"]);
  ASSERT_EQ(1, status["lpc_vm_hot_path_profile_ready"]);
  ASSERT_EQ("opcode_efun_call_other_function_pointer_parser_mapping_string_v1",
    status["lpc_vm_hot_path_profile_model"]);
  ASSERT_EQ(1, status["object_store_benchmark_smoke_ready"]);
  ASSERT_EQ("object_store_bench_v1", status["object_store_benchmark_schema"]);
  ASSERT_EQ(1, status["lpc_apply_dispatch_cache_probe_ready"]);
  ASSERT_EQ(1, status["lpc_opcode_dispatch_profile_ready"]);
  ASSERT_EQ(1, status["lpc_efun_dispatch_profile_ready"]);
  ASSERT_EQ(1, status["lpc_call_other_profile_ready"]);
  ASSERT_EQ(1, status["lpc_function_pointer_profile_ready"]);
  ASSERT_EQ(1, status["lpc_parser_action_profile_ready"]);
  ASSERT_EQ(1, status["lpc_mapping_string_profile_ready"]);
  ASSERT_EQ(1, status["lpc_dispatch_cache_ready"]);
  ASSERT_EQ("apply_dispatch_thread_local_direct_cache_v1", status["lpc_dispatch_cache_model"]);
  ASSERT_EQ(1, status["lpc_jit_experiment_default_off"]);
  ASSERT_EQ(1, status["modern_lpc_pragma_ready"]);
  ASSERT_EQ(1, status["strict_owner_pragma_ready"]);
  ASSERT_EQ("strict_owner_owner_safe_payloads_v1", status["strict_owner_policy"]);
  ASSERT_EQ(1, status["lpc_source_encoding_ready"]);
  ASSERT_EQ("lpc_source_encoding_v1", status["lpc_source_encoding_schema"]);
  ASSERT_EQ("utf-8", status["vm_internal_string_encoding"]);
  ASSERT_EQ(1, status["session_encoding_contract_ready"]);
  ASSERT_EQ(1, status["gateway_encoding_boundary_ready"]);
  ASSERT_EQ(1, status["encoding_audit_ready"]);
  ASSERT_EQ(1, status["legacy_lpc_default_closed"]);
  ASSERT_EQ(1, status["owner_safe_future_api_ready"]);
  ASSERT_EQ(1, status["owner_safe_lpc_api_failure_schema_ready"]);
  ASSERT_EQ("owner_safe_lpc_api_failure_v1",
    status["owner_safe_lpc_api_failure_schema"]);
  ASSERT_EQ("success,ok,code,error,reason,api,trace_id",
    status["owner_safe_lpc_api_return_fields"]);
  ASSERT_EQ(1, status["owner_async_api_ready"]);
  ASSERT_EQ(1, status["owner_await_poll_adapter_ready"]);
  ASSERT_EQ(0, status["owner_await_coroutine_runtime_ready"]);
  ASSERT_EQ(1, status["freeze_snapshot_api_ready"]);
  ASSERT_EQ("validated_deep_copy", status["freeze_snapshot_model"]);
  ASSERT_EQ(1, status["lpc_value_object_profile_ready"]);
  ASSERT_EQ("frozen_snapshot_value_object_v1", status["lpc_value_object_model"]);
  ASSERT_EQ(0, status["lpc_value_object_live_lifecycle_member"]);
  ASSERT_EQ(1, status["lpc_value_object_cross_owner_payload_safe"]);
  ASSERT_EQ(1, status["owner_snapshot_persistence_ready"]);
  ASSERT_EQ("owner_snapshot_serialized_payload_v1", status["owner_snapshot_persistence_model"]);
  ASSERT_EQ("main_thread_file_adapter", status["owner_snapshot_persistence_adapter"]);
  ASSERT_EQ(1, status["owner_snapshot_direct_save_hot_path_audit_ready"]);
  ASSERT_EQ(1, status["owner_commit_api_ready"]);
  ASSERT_EQ("owner_commit_boundary_record", status["owner_commit_model"]);
  ASSERT_EQ(1, status["owner_task_manifest_module_ready"]);
  ASSERT_EQ(1, status["owner_trace_store_ready"]);
  ASSERT_EQ(1, status["owner_future_store_ready"]);
  ASSERT_EQ(1, status["owner_scheduler_state_ready"]);
  ASSERT_EQ(1, status["owner_metrics_store_ready"]);
  ASSERT_EQ(1, status["object_store_owner_fast_path_ready"]);
  ASSERT_EQ(1, status["object_handle_capability_ready"]);
  ASSERT_EQ("object_handle_capability_v1", status["object_handle_capability_model"]);
  ASSERT_EQ(0, status["object_store_global_fallback_on_owner_fast_path"]);
  ASSERT_EQ(1, status["owner_scheduler_backpressure_ready"]);
  ASSERT_EQ("observe_then_reject_new_tasks", status["owner_scheduler_backpressure_strategy"]);
  ASSERT_EQ(4096, status["owner_scheduler_max_owner_queue_depth"]);
  ASSERT(intp(status["owner_scheduler_max_owner_backlog"]));
  ASSERT_EQ(0, status["owner_scheduler_backpressure_over_limit"]);
  ASSERT_EQ(1, status["owner_scheduler_fairness_guard_ready"]);
  ASSERT(intp(status["owner_executor_backpressure_rejected"]));
  ASSERT_EQ(1, status["owner_task_manifest_v2_ready"]);
  ASSERT_EQ("owner_task_manifest_v2", status["owner_task_manifest_schema"]);
  ASSERT_EQ(1, status["owner_executor_admission_gate_ready"]);
  ASSERT_EQ(1, status["owner_callback_admission_unified"]);
  ASSERT_EQ(
    "owner_epoch_payload_allowlist_deadline_guard",
    status["owner_executor_admission_policy"]
  );
  ASSERT(intp(status["owner_executor_admission_accepted"]));
  ASSERT(intp(status["owner_executor_admission_rejected"]));
  ASSERT(intp(status["owner_executor_admission_dropped"]));
  ASSERT_EQ(1, status["owner_executor_payload_policy_v2_ready"]);
  ASSERT_EQ(1, status["owner_executor_trace_schema_v2_ready"]);
  ASSERT_EQ("owner_executor_trace_v2", status["owner_executor_trace_schema"]);
  ASSERT_EQ(1, status["owner_executor_metrics_v2_ready"]);
  ASSERT_EQ(1, status["owner_executor_queue_depth_metrics_ready"]);
  ASSERT(intp(status["owner_executor_queue_depth"]));
  ASSERT(intp(status["owner_executor_runnable_queue_depth"]));
  ASSERT(intp(status["owner_executor_safe_queue_depth"]));
  ASSERT(intp(status["owner_executor_main_required_queue_depth"]));
  ASSERT_EQ(1, status["owner_executor_future_timeout_cancel_ready"]);
  ASSERT(intp(status["owner_executor_future_timeout"]));
  ASSERT(intp(status["owner_executor_future_cancelled"]));
  ASSERT(intp(status["owner_executor_stale_drop"]));
  ASSERT(intp(status["owner_executor_destructed_drop"]));
  ASSERT(intp(status["owner_executor_epoch_mismatch_drop"]));
  ASSERT(intp(status["owner_executor_context_cleanup_leaks"]));
  ASSERT(intp(status["owner_executor_future_pending_backlog"]));
  ASSERT_EQ(1, status["owner_executor_socket_release_trace_ready"]);
  ASSERT_EQ(1, status["executor_callback_task_boundary_ready"]);
  ASSERT_EQ(1, status["executor_callback_allowlist_ready"]);
  ASSERT_EQ(6, status["executor_callback_allowlist_count"]);
  ASSERT_EQ(1, status["owner_callback_diagnostics_ready"]);
  ASSERT_EQ("owner_callback_diagnostics_v1", status["owner_callback_diagnostics_schema"]);
  ASSERT_EQ("owner_callback_failure_code_v1", status["owner_callback_failure_code_schema"]);
  ASSERT_EQ("owner_callback_drop_reason_v1", status["owner_callback_drop_reason_schema"]);
  ASSERT_EQ(1, status["owner_callback_allowlist_complete"]);
  ASSERT_EQ("heartbeat,call_out,async_callback,dns_callback,socket_callback,gateway_command_execute,ed_callback",
    status["owner_callback_supported_kinds"]);
  ASSERT_EQ("frozen_payload_or_owner_handle_only", status["executor_callback_payload_policy"]);
  ASSERT_EQ(1, status["executor_callback_main_adapter_ready"]);
  ASSERT_EQ(1, status["heartbeat_owner_executor_ready"]);
  ASSERT_EQ("heartbeat", status["heartbeat_owner_executor_task_type"]);
  ASSERT_EQ("owner_main_queue_callback_adapter", status["heartbeat_owner_executor_route"]);
  ASSERT_EQ("", status["heartbeat_owner_executor_fallback_route"]);
  ASSERT_EQ(
    "main_thread_callback_adapter_after_owner_admission",
    status["heartbeat_owner_executor_policy"]
  );
  ASSERT_EQ(1, status["heartbeat_owner_executor_fallback_main_ready"]);
  ASSERT_EQ(0, status["heartbeat_current_object_thread_local"]);
  ASSERT_EQ(1, status["callout_owner_executor_ready"]);
  ASSERT_EQ("call_out", status["callout_owner_executor_task_type"]);
  ASSERT_EQ("owner_main_queue_callback_adapter", status["callout_owner_executor_route"]);
  ASSERT_EQ("", status["callout_owner_executor_fallback_route"]);
  ASSERT_EQ(
    "main_thread_callback_adapter_after_owner_admission",
    status["callout_owner_executor_policy"]
  );
  ASSERT_EQ(1, status["callout_owner_executor_expired_handle_detach_ready"]);
  ASSERT_EQ(1, status["callout_owner_executor_cleanup_main_ready"]);
  ASSERT_EQ(1, status["callout_owner_executor_drop_cleanup_ready"]);
  ASSERT_EQ(1, status["callout_owner_executor_fallback_main_ready"]);
  ASSERT_EQ(1, status["async_owner_executor_ready"]);
  ASSERT_EQ("async_callback", status["async_owner_executor_task_type"]);
  ASSERT_EQ("owner_main_queue_callback_adapter", status["async_owner_executor_route"]);
  ASSERT_EQ("", status["async_owner_executor_fallback_route"]);
  ASSERT_EQ(
    "main_thread_callback_adapter_after_owner_admission",
    status["async_owner_executor_policy"]
  );
  ASSERT_EQ("frozen_deep_copy_result", status["async_owner_executor_result_policy"]);
  ASSERT_EQ(1, status["async_owner_executor_cleanup_main_ready"]);
  ASSERT_EQ(1, status["async_owner_executor_drop_cleanup_ready"]);
  ASSERT_EQ(1, status["dns_owner_executor_ready"]);
  ASSERT_EQ("dns_callback", status["dns_owner_executor_task_type"]);
  ASSERT_EQ("owner_main_queue_callback_adapter", status["dns_owner_executor_route"]);
  ASSERT_EQ("", status["dns_owner_executor_fallback_route"]);
  ASSERT_EQ(
    "main_thread_callback_adapter_after_owner_admission",
    status["dns_owner_executor_policy"]
  );
  ASSERT_EQ("frozen_deep_copy_result", status["dns_owner_executor_result_policy"]);
  ASSERT_EQ(1, status["dns_owner_executor_owner_epoch_capture_ready"]);
  ASSERT_EQ(1, status["dns_owner_executor_cleanup_main_ready"]);
  ASSERT_EQ(1, status["dns_owner_executor_drop_cleanup_ready"]);
  ASSERT_EQ(1, status["socket_owner_executor_ready"]);
  ASSERT_EQ("socket_callback", status["socket_owner_executor_task_type"]);
  ASSERT_EQ("owner_main_queue_callback_adapter", status["socket_owner_executor_route"]);
  ASSERT_EQ("", status["socket_owner_executor_fallback_route"]);
  ASSERT_EQ(
    "main_thread_callback_adapter_after_owner_admission",
    status["socket_owner_executor_policy"]
  );
  ASSERT_EQ("frozen_deep_copy_args", status["socket_owner_executor_result_policy"]);
  ASSERT_EQ(1, status["socket_owner_executor_cleanup_main_ready"]);
  ASSERT_EQ(1, status["socket_owner_executor_drop_cleanup_ready"]);
  ASSERT_EQ(0, status["socket_release_main_required"]);
  ASSERT_EQ(1, status["socket_release_owner_safe_handshake_ready"]);
  ASSERT_EQ("synchronous_release_acquire_owner_epoch_guard",
    status["socket_release_owner_safe_handshake_policy"]);
  ASSERT_EQ(1, status["socket_release_owner_epoch_guard_ready"]);
  ASSERT_EQ(1, status["gateway_command_execute_ready"]);
  ASSERT_EQ("gateway_command_execute", status["gateway_command_execute_task_type"]);
  ASSERT_EQ("owner_main_queue_io_adapter", status["gateway_command_execute_route"]);
  ASSERT_EQ("", status["gateway_command_execute_fallback_route"]);
  ASSERT_EQ(
    "main_thread_io_adapter_until_interactive_detached",
    status["gateway_command_execute_policy"]
  );
  ASSERT_EQ("owner_private_command_snapshot", status["gateway_command_execute_payload_policy"]);
  ASSERT_EQ(1, status["gateway_command_execute_reply_queue_main_ready"]);
  ASSERT_EQ(1, status["gateway_command_execute_stale_drop_ready"]);
  ASSERT_EQ(1, status["gateway_command_execute_context_cleanup_ready"]);
  ASSERT_EQ(1, status["gateway_command_execute_session_revalidate_ready"]);
  ASSERT_EQ(1, status["registered_owner_task_domains_ready"]);
  ASSERT_EQ(18, status["registered_owner_task_domain_count"]);
  ASSERT_EQ(1, status["owner_service_shard_registry_ready"]);
  ASSERT_EQ("owner_service_shard_registry_v1", status["owner_service_shard_registry_schema"]);
  ASSERT_EQ(18, status["owner_service_shard_domain_count"]);
  ASSERT_EQ("readonly,player,room,session,item,economy,combat,mail,reward,world,persistence,"
    "team,guild,sect,quest,rank,crafting,life_skill",
    status["owner_service_shard_domains"]);
  ASSERT_EQ(1, status["owner_service_registry_lpc_domain_alignment_ready"]);
  ASSERT_EQ(1, status["owner_tick_group_scheduler_ready"]);
  ASSERT_EQ("owner_tick_group_scheduler_v1", status["owner_tick_group_scheduler_schema"]);
  ASSERT_EQ(6, status["owner_tick_group_count"]);
  ASSERT_EQ("gateway_command,heartbeat,callout,socket_async,service_tick,diagnostic",
    status["owner_tick_groups"]);
  ASSERT_EQ(1, status["owner_scheduler_tuning_config_ready"]);
  ASSERT_EQ("owner_scheduler_tuning_v1", status["owner_scheduler_tuning_config_schema"]);
  ASSERT_EQ("owner_service_registry", status["owner_scheduler_tick_group_budget_source"]);
  ASSERT_EQ(1, status["owner_scheduler_priority_groups_ready"]);
  ASSERT_EQ(1, status["owner_scheduler_tick_group_backpressure_ready"]);
  ASSERT_EQ(1, status["owner_scheduler_starvation_guard_ready"]);
  ASSERT_EQ(1, status["target_owner_message_executor_ready"]);
  ASSERT_EQ(0, status["normal_path_main_fallback_count"]);
  ASSERT_EQ(1, status["normal_path_main_fallback_ready"]);
  ASSERT_EQ(1, status["main_fallback_policy_ready"]);
  ASSERT_EQ("explicit_policy", status["main_fallback_classification"]);
  ASSERT_EQ(1, status["session_fifo_contract_ready"]);
  ASSERT(status["gateway_command_pending_sessions"] >= 0);
  ASSERT(status["gateway_command_tasks_enqueued"] >= 0);
  ASSERT(status["gateway_command_tasks_finished"] >= 0);
  ASSERT(status["gateway_output_fifo_enqueued"] >= 0);
  ASSERT(status["gateway_output_fifo_flushed"] >= 0);
  ASSERT(status["gateway_raw_writes_sent"] >= 0);
  ASSERT_EQ(1, status["gateway_io_adapter_only_ready"]);
  ASSERT_EQ("main_thread_io_adapter", status["gateway_io_boundary"]);
  ASSERT_EQ(1, status["callback_payload_strict_ready"]);
  ASSERT_EQ(1, status["owner_callback_payload_strict_diagnostics_ready"]);
  ASSERT_EQ("owner_callback_payload_policy_v1", status["owner_callback_payload_policy_schema"]);
  ASSERT_EQ("frozen_payload_or_owner_handle_only", status["owner_callback_payload_policy"]);
  ASSERT_EQ("owner_scheduler_backpressure,callback_not_allowlisted,callback_invalid_target,owner_epoch_mismatch,"
    "target_destructed,target_stale,admission_rejected,task_dropped",
    status["owner_callback_failure_codes"]);
  ASSERT_EQ("none,owner_scheduler_backpressure,callback_not_allowlisted,callback_invalid_target,"
    "owner_epoch_mismatch,target_destructed,target_stale,admission_rejected,task_dropped",
    status["owner_callback_drop_reasons"]);
  ASSERT_EQ(1, status["owner_callback_human_reason_ready"]);
  ASSERT_EQ("owner_callback_failure_reason_v1", status["owner_callback_failure_reason_schema"]);
  ASSERT_EQ(1, status["service_shard_executor_ready"]);
  ASSERT_EQ(1, status["domain_task_registry_mudlib_aligned"]);
  ASSERT_EQ(1, status["keyed_service_shard_ready"]);
  ASSERT_EQ(0, status["hot_path_service_owner_single_point"]);
  ASSERT(status["hot_path_service_shard_count"] > 0);
  ASSERT_EQ("keyed_service_shard_for_hot_paths", status["owner_service_shard_policy_model"]);
  ASSERT_EQ(0, status["target_owner_message_main_fallback"]);
  ASSERT_EQ(1, status["production_perfect_contract_ready"]);
  ASSERT_EQ(0, status["facade_only_runtime_claims"]);
  callback_task_contracts = status["executor_callback_task_contracts"];
  ASSERT(arrayp(callback_task_contracts));
  ASSERT_EQ(6, sizeof(callback_task_contracts));
  ASSERT(arrayp(lpc_contracts));
  ASSERT_EQ(18, sizeof(lpc_contracts));
  readonly_contract = lpc_contracts[0];
  ASSERT(mapp(readonly_contract));
  ASSERT_EQ("owner_task_readonly", readonly_contract["method"]);
  ASSERT_EQ("executor_safe_allowlist", readonly_contract["executor_mode"]);
  ASSERT_EQ("owner_executor", readonly_contract["route"]);
  ASSERT_EQ("frozen_result_required", readonly_contract["result_policy"]);
  ASSERT_EQ(1, readonly_contract["executor_safe"]);
  ASSERT_EQ(0, readonly_contract["main_required"]);
  ASSERT_EQ(0, readonly_contract["rejected"]);
  ASSERT_EQ(1, readonly_contract["requires_target"]);
  ASSERT_EQ(1, readonly_contract["requires_owner_thread"]);
  ASSERT_EQ(1, readonly_contract["requires_owner_message_completion"]);
  ASSERT_EQ(1, readonly_contract["frozen_result_required"]);
  ASSERT_EQ(0, readonly_contract["direct_cross_owner_write"]);
  ASSERT(stringp(readonly_contract["reason"]));
  found_player_domain = 0;
  found_economy_domain = 0;
  for (i = 0; i < sizeof(lpc_contracts); i++) {
    ASSERT(mapp(lpc_contracts[i]));
    found_player_domain = found_player_domain || lpc_contracts[i]["method"] == "owner_task_player";
    found_economy_domain = found_economy_domain || lpc_contracts[i]["method"] == "owner_task_economy";
  }
  ASSERT(found_player_domain);
  ASSERT(found_economy_domain);
  ASSERT(arrayp(dispatch_contracts));
  ASSERT_EQ(20, sizeof(dispatch_contracts));
  for (i = 0; i < sizeof(dispatch_contracts); i++) {
    mapping entry = dispatch_contracts[i];

    ASSERT(mapp(entry));
    ASSERT(stringp(entry["task_type"]));
    ASSERT(stringp(entry["reason"]));
    dispatch_contract[entry["task_type"]] = entry;
  }
  assert_dispatch_entry(dispatch_contract, "executor_probe", "executor_probe",
    "executor_probe", "executor_safe", 1, 1, 0);
  assert_dispatch_entry(dispatch_contract, "lpc_probe", "lpc_probe",
    "lpc_probe", "executor_safe", 1, 1, 0);
  assert_dispatch_entry(dispatch_contract, "lpc_canary", "lpc_canary",
    "lpc_canary", "executor_safe", 1, 1, 0);
  assert_dispatch_entry(dispatch_contract, "lpc_task", "lpc_task_allowlist",
    "lpc_task", "executor_safe_allowlist", 1, 1, 0);
  assert_dispatch_entry(dispatch_contract, "ordinary_lpc", "ordinary_lpc_dispatch",
    "ordinary_lpc", "executor_safe_explicit_open", 1, 1, 0);
  assert_dispatch_entry(dispatch_contract, "owner_message",
    "owner_message_mailbox", "owner_message",
    "executor_safe", 1, 1, 0);
  assert_dispatch_entry(dispatch_contract, "command_consume",
    "owner_executor_command_consumer", "command_consume",
    "executor_safe", 1, 1, 0);
  assert_dispatch_entry(dispatch_contract, "command_frame_restore",
    "owner_executor_command_frame_restore", "command_frame_restore",
    "executor_safe", 1, 1, 0);
  assert_dispatch_entry(dispatch_contract, "gateway_command",
    "gateway_command_executor_activation", "gateway_command",
    "executor_safe", 1, 1, 0);
  assert_dispatch_entry_ex(dispatch_contract, "heartbeat", "owner_executor_callback",
    "executor_callback", "main_required_callback", 0, 0, 0,
    "owner_main_queue_callback_adapter", 1, 0, 1);
  assert_dispatch_entry_ex(dispatch_contract, "call_out", "owner_executor_callback",
    "executor_callback", "main_required_callback", 0, 0, 0,
    "owner_main_queue_callback_adapter", 1, 0, 1);
  assert_dispatch_entry_ex(dispatch_contract, "async_callback", "owner_executor_callback",
    "executor_callback", "main_required_callback", 0, 0, 0,
    "owner_main_queue_callback_adapter", 1, 0, 1);
  assert_dispatch_entry_ex(dispatch_contract, "dns_callback", "owner_executor_callback",
    "executor_callback", "main_required_callback", 0, 0, 0,
    "owner_main_queue_callback_adapter", 1, 0, 1);
  assert_dispatch_entry_ex(dispatch_contract, "socket_callback", "owner_executor_callback",
    "executor_callback", "main_required_callback", 0, 0, 0,
    "owner_main_queue_callback_adapter", 1, 0, 1);
  assert_dispatch_entry_ex(dispatch_contract, "gateway_command_execute", "gateway_command_main_queue",
    "main_thread", "main_required", 1, 0, 0,
    "owner_main_queue", 1, 1, 1);
  assert_dispatch_entry_ex(dispatch_contract, "ed_callback", "owner_executor_callback",
    "executor_callback", "main_required_callback", 0, 0, 0,
    "owner_main_queue_callback_adapter", 1, 0, 1);
  assert_dispatch_entry(dispatch_contract, "room_output_projection", "room_output_projection",
    "executor_callback", "executor_safe", 1, 1, 0);
  assert_dispatch_entry(dispatch_contract, "compute_result", "compute_result",
    "compute_result", "executor_safe", 1, 1, 0);
  assert_dispatch_entry(dispatch_contract, "lpc", "lpc", "reject_lpc",
    "rejected", 1, 0, 1);
  assert_dispatch_entry(dispatch_contract, "owner_state", "owner_state",
    "guard_owner_state", "rejected", 1, 0, 1);
  ASSERT_EQ(1, status["ordinary_lpc_default_closed"]);
  ASSERT(stringp(status["executor_last_budget_yield_owner"]));
  ASSERT(intp(status["executor_last_budget_yield_backlog"]));
  ASSERT(intp(status["executor_last_budget_yield_safe_backlog"]));
  ASSERT(intp(status["executor_runnable_task_dispatched"]));
  ASSERT(intp(status["executor_safe_task_dispatched"]));
  ASSERT(intp(status["executor_command_consume_entry_executed"]));
  ASSERT(intp(status["executor_command_frame_restore_entry_executed"]));
  ASSERT(intp(status["executor_callback_queued"]));
  ASSERT(intp(status["executor_callback_dispatched"]));
  ASSERT(intp(status["executor_callback_dropped"]));
  ASSERT(intp(status["executor_callback_main_cleanup_backlog"]));
  ASSERT(intp(status["executor_callback_main_cleanup_queued"]));
  ASSERT(intp(status["executor_callback_main_cleanup_dispatched"]));
  ASSERT(intp(status["thread_gateway_command_guarded"]));
  ASSERT(intp(status["thread_gateway_command_rejected"]));
  ASSERT(intp(status["thread_ordinary_lpc_executed"]));
  ASSERT(intp(status["thread_ordinary_lpc_succeeded"]));
  ASSERT(intp(status["thread_ordinary_lpc_failed"]));
  ASSERT(intp(status["thread_ordinary_lpc_rejected"]));
  ASSERT(intp(status["thread_eval_stack_owner_bound"]));
  ASSERT(intp(status["thread_eval_stack_cleared"]));
  ASSERT(intp(status["thread_eval_stack_leak_detected"]));
  ASSERT(intp(status["thread_control_stack_owner_bound"]));
  ASSERT(intp(status["thread_control_stack_cleared"]));
  ASSERT(intp(status["thread_control_stack_leak_detected"]));
  ASSERT(intp(status["thread_value_stack_owner_bound"]));
  ASSERT(intp(status["thread_value_stack_cleared"]));
  ASSERT(intp(status["thread_value_stack_leak_detected"]));
  ASSERT(intp(status["thread_apply_return_owner_bound"]));
  ASSERT(intp(status["thread_apply_return_cleared"]));
  ASSERT(intp(status["thread_apply_return_leak_detected"]));
  ASSERT(intp(status["executor_runnable_queue_depth"]));
  ASSERT(intp(status["executor_safe_queue_depth"]));
  ASSERT(intp(fairness["owner_mailbox_owner_count"]));
  ASSERT(intp(fairness["executor_ready_owner_count"]));
  ASSERT(intp(fairness["executor_claim_blocked_owner_count"]));
  ASSERT(intp(fairness["executor_runnable_owner_count"]));
  ASSERT(intp(fairness["executor_runnable_claim_blocked_owner_count"]));
  ASSERT(intp(fairness["main_required_only_owner_count"]));
  ASSERT(intp(fairness["mixed_backlog_owner_count"]));
  ASSERT(intp(fairness["max_owner_backlog"]));
  ASSERT(intp(fairness["max_executor_runnable_backlog"]));
  ASSERT(intp(fairness["max_executor_safe_backlog"]));
  ASSERT(intp(fairness["max_main_required_backlog"]));
  ASSERT(intp(fairness["owner_main_queue_owner_count"]));
  ASSERT(intp(fairness["main_ready_owner_count"]));
  ASSERT(intp(fairness["main_claim_blocked_owner_count"]));
  ASSERT_EQ(1, fairness["owner_scheduler_backpressure_ready"]);
  ASSERT_EQ("observe_then_reject_new_tasks", fairness["owner_scheduler_backpressure_strategy"]);
  ASSERT_EQ(4096, fairness["owner_scheduler_max_owner_queue_depth"]);
  ASSERT_EQ(3276, fairness["owner_scheduler_backpressure_high_watermark"]);
  ASSERT(intp(fairness["owner_scheduler_max_owner_backlog"]));
  ASSERT(intp(fairness["owner_scheduler_backpressure_over_limit"]));
  ASSERT(intp(fairness["owner_scheduler_backpressure_high_watermark_exceeded"]));
  ASSERT_EQ(1, fairness["owner_scheduler_fairness_guard_ready"]);
  ASSERT(intp(fairness["max_owner_main_queue_depth"]));
  assert_contract_entry(contract, "executor_probe", "executor_safe",
    "owner_executor", 1, 0, 0);
  assert_contract_entry(contract, "compute_result", "executor_safe",
    "owner_executor", 1, 0, 0);
  assert_contract_entry(contract, "owner_executor_command_consumer", "executor_safe",
    "owner_executor", 1, 0, 0);
  assert_contract_entry(contract, "owner_executor_command_frame_restore", "executor_safe",
    "owner_executor", 1, 0, 0);
  assert_contract_entry(contract, "gateway_command_executor_activation", "executor_safe",
    "owner_executor", 1, 0, 0);
  ASSERT_EQ(5, contract["gateway_command_executor_activation"]["side_effect_snapshot_gate_count"]);
  ASSERT_EQ(5, contract["gateway_command_executor_activation"]["side_effect_snapshot_ready_count"]);
  ASSERT_EQ(1, contract["gateway_command_executor_activation"]["side_effect_observability_ready"]);
  ASSERT_EQ(1, contract["gateway_command_executor_activation"]["side_effect_activation_ready"]);
  ASSERT_EQ("interactive_command_requires_main_thread_io_adapter",
    contract["gateway_command_executor_activation"]["activation_blocker"]);
  assert_contract_entry(contract, "owner_executor_callback_allowlist", "main_required_callback",
    "owner_main_queue_callback_adapter", 0, 1, 0);
  nested_callback_contracts = contract["owner_executor_callback_allowlist"]["contracts"];
  ASSERT(arrayp(nested_callback_contracts));
  ASSERT_EQ(6, sizeof(nested_callback_contracts));
  assert_contract_entry(contract, "owner_message_mailbox", "executor_safe",
    "owner_executor", 1, 0, 0);
  assert_owner_message_route_contract(contract, "owner_message_mailbox", 1, 0);
  assert_contract_entry(contract, "owner_message_target_handle", "executor_safe",
    "owner_executor", 1, 0, 0);
  assert_owner_message_route_contract(contract, "owner_message_target_handle", 1, 0);
  assert_contract_entry(contract, "lpc_task_allowlist", "executor_safe_allowlist",
    "owner_executor", 1, 0, 0);
  nested_lpc_contracts = contract["lpc_task_allowlist"]["contracts"];
  ASSERT(arrayp(nested_lpc_contracts));
  ASSERT_EQ(18, sizeof(nested_lpc_contracts));
  ASSERT_EQ("owner_task_readonly", nested_lpc_contracts[0]["method"]);
  found_player_domain = 0;
  found_economy_domain = 0;
  for (i = 0; i < sizeof(nested_lpc_contracts); i++) {
    ASSERT(mapp(nested_lpc_contracts[i]));
    found_player_domain = found_player_domain || nested_lpc_contracts[i]["method"] == "owner_task_player";
    found_economy_domain = found_economy_domain || nested_lpc_contracts[i]["method"] == "owner_task_economy";
  }
  ASSERT(found_player_domain);
  ASSERT(found_economy_domain);
  assert_contract_entry(contract, "ordinary_lpc", "executor_safe_explicit_open",
    "owner_executor", 1, 0, 0);
  ASSERT_EQ("generic_owner_lpc_dispatch", contract["ordinary_lpc"]["dispatch_model"]);
  ASSERT_EQ("default_closed_explicit_open", contract["ordinary_lpc"]["activation_policy"]);
  ASSERT_EQ(1, contract["ordinary_lpc"]["default_closed"]);
  ASSERT_EQ(1, contract["ordinary_lpc"]["explicit_open_required"]);
  ASSERT_EQ(1, contract["ordinary_lpc"]["requires_target"]);
  ASSERT_EQ(1, contract["ordinary_lpc"]["requires_owner_thread"]);
  ASSERT_EQ(1, contract["ordinary_lpc"]["requires_owner_message_completion"]);
  ASSERT_EQ(1, contract["ordinary_lpc"]["frozen_result_required"]);
  ASSERT_EQ(0, contract["ordinary_lpc"]["direct_cross_owner_write"]);
  assert_contract_entry(contract, "lpc", "rejected", "owner_executor", 0, 0, 1);
}


void do_tests() {
  assert_owner_executor_contract(vm_owner_runtime_status());
  assert_owner_executor_contract(vm_owner_thread_status());
}
