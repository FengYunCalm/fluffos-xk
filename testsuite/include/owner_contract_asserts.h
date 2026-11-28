/* Shared assertions for the owner_executor_contract* tests.
 *
 * These helpers read one mapping produced by the owner status/executor surface
 * and compare every field it promises. They are split out of the test files so
 * each test stays a readable scenario rather than one 1600-line file. */
void assert_contract_entry(mapping contract, string key, string executor_mode,
  string route, int executor_safe, int main_required,
  int rejected) {
  mapping entry = contract[key];

  ASSERT(mapp(entry));
  ASSERT_EQ(executor_mode, entry["executor_mode"]);
  ASSERT_EQ(route, entry["route"]);
  ASSERT_EQ(executor_safe, entry["executor_safe"]);
  ASSERT_EQ(main_required, entry["main_required"]);
  ASSERT_EQ(rejected, entry["rejected"]);
  ASSERT(stringp(entry["reason"]));
}

void assert_dispatch_entry_ex(mapping dispatch_contract, string task_type,
  string contract_key, string dispatch_kind,
  string executor_mode, int executor_runnable,
  int executor_safe, int rejected,
  string expected_route, int expected_main_required,
  int expected_requires_mailbox,
  int expected_requires_main_queue);

void assert_owner_message_route_contract(mapping contract, string key,
  int requires_mailbox,
  int requires_main_queue) {
  mapping entry = contract[key];

  ASSERT(mapp(entry));
  ASSERT_EQ(requires_mailbox, entry["requires_owner_mailbox"]);
  ASSERT_EQ(requires_main_queue, entry["requires_owner_main_queue"]);
}

void assert_dispatch_entry(mapping dispatch_contract, string task_type,
  string contract_key, string dispatch_kind,
  string executor_mode, int executor_runnable,
  int executor_safe, int rejected) {
  assert_dispatch_entry_ex(dispatch_contract, task_type, contract_key, dispatch_kind,
    executor_mode, executor_runnable, executor_safe, rejected,
    "owner_executor", 0, 1, 0);
}

void assert_dispatch_entry_ex(mapping dispatch_contract, string task_type,
  string contract_key, string dispatch_kind,
  string executor_mode, int executor_runnable,
  int executor_safe, int rejected,
  string expected_route, int expected_main_required,
  int expected_requires_mailbox,
  int expected_requires_main_queue) {
  mapping entry = dispatch_contract[task_type];

  ASSERT(mapp(entry));
  ASSERT_EQ(contract_key, entry["contract_key"]);
  ASSERT_EQ(dispatch_kind, entry["dispatch_kind"]);
  ASSERT_EQ(executor_mode, entry["executor_mode"]);
  ASSERT_EQ(expected_route, entry["route"]);
  ASSERT_EQ(executor_runnable, entry["executor_runnable"]);
  ASSERT_EQ(executor_safe, entry["executor_safe"]);
  ASSERT_EQ(expected_main_required, entry["main_required"]);
  ASSERT_EQ(rejected, entry["rejected"]);
  ASSERT_EQ(expected_requires_mailbox, entry["requires_owner_mailbox"]);
  ASSERT_EQ(expected_requires_main_queue, entry["requires_owner_main_queue"]);
  ASSERT_EQ(2, entry["manifest_version"]);
  ASSERT_EQ("owner_task_manifest_v2", entry["manifest_schema"]);
  ASSERT_EQ(dispatch_kind, entry["task_kind"]);
  ASSERT_EQ("owner_epoch_payload_allowlist_deadline_guard", entry["admission_policy"]);
  ASSERT_EQ("owner_executor_trace_v2", entry["trace_schema"]);
  ASSERT_EQ(0, entry["deadline_required"]);
  ASSERT_EQ(1, entry["ordinary_lpc_default_closed"]);
  ASSERT(stringp(entry["payload_policy"]));
  ASSERT(stringp(entry["cleanup_policy"]));
  ASSERT(stringp(entry["reply_future_policy"]));
  ASSERT(stringp(entry["tick_group"]));
  ASSERT(entry["scheduler_priority"] > 0);
  ASSERT(entry["scheduler_budget"] > 0);
  ASSERT(entry["scheduler_max_queue_depth"] > 0);
  ASSERT_EQ("observe_then_reject_new_tasks", entry["backpressure_policy"]);
}

void assert_vm_context_contract(mapping contract) {
  mixed *gates = contract["ordinary_lpc_readiness_gates"];
  mapping gate_by_name = ([]);
  int i;

  ASSERT(mapp(contract));
  ASSERT_EQ(1, contract["contract_version"]);
  ASSERT_EQ("thread_local_vm_context", contract["context_model"]);
  ASSERT_EQ("vm_context_execution_snapshot", contract["execution_state_model"]);
  ASSERT_EQ("vm_context_owner_scope", contract["owner_state_model"]);
  ASSERT_EQ("vm_context_error_snapshot", contract["error_state_model"]);
  ASSERT_EQ("owner_local_object_store", contract["object_store_model"]);
  ASSERT_EQ("owner_local_lookup_only", contract["object_store_off_main_policy"]);
  ASSERT_EQ(1, contract["ordinary_lpc_ready"]);
  ASSERT_EQ("", contract["ordinary_lpc_blocker"]);
  ASSERT_EQ(1, contract["controlled_lpc_ready"]);
  ASSERT_EQ("descriptor_manifest_only", contract["controlled_lpc_policy"]);
  ASSERT_EQ("thread_local_owner_execution_stack", contract["eval_stack_model"]);
  ASSERT_EQ(1, contract["eval_stack_thread_local"]);
  ASSERT_EQ(1, contract["eval_stack_owner_bound_on_executor"]);
  ASSERT_EQ(1, contract["eval_stack_cleared_after_task"]);
  ASSERT_EQ(1, contract["eval_stack_owner_local"]);
  ASSERT_EQ("thread_local_owner_control_stack", contract["control_stack_model"]);
  ASSERT_EQ(1, contract["control_stack_thread_local"]);
  ASSERT_EQ(1, contract["control_stack_owner_bound_on_executor"]);
  ASSERT_EQ(1, contract["control_stack_cleared_after_task"]);
  ASSERT_EQ(1, contract["control_stack_owner_local"]);
  ASSERT_EQ("thread_local_owner_value_stack", contract["value_stack_model"]);
  ASSERT_EQ(1, contract["value_stack_thread_local"]);
  ASSERT_EQ(1, contract["value_stack_lvalue_refs_cleared_after_task"]);
  ASSERT_EQ(1, contract["value_stack_owner_bound_on_executor"]);
  ASSERT_EQ(1, contract["value_stack_cleared_after_task"]);
  ASSERT_EQ(1, contract["value_stack_owner_local"]);
  ASSERT_EQ("thread_local_owner_apply_return", contract["apply_return_model"]);
  ASSERT_EQ(1, contract["apply_return_thread_local"]);
  ASSERT_EQ(1, contract["apply_return_owner_bound_on_executor"]);
  ASSERT_EQ(1, contract["apply_return_cleared_after_task"]);
  ASSERT_EQ(1, contract["apply_return_owner_local"]);
  ASSERT_EQ("object_handle_boundary", contract["object_refs_model"]);
  ASSERT_EQ(1, contract["object_refs_owner_local"]);
  ASSERT_EQ("object_handle_or_frozen_payload_only",
    contract["cross_owner_object_refs_policy"]);
  ASSERT_EQ(1, contract["cross_owner_payload_rejects_objects"]);
  ASSERT_EQ(1, contract["cross_owner_result_rejects_objects"]);
  ASSERT_EQ(1, contract["owner_message_target_handle_guard"]);
  ASSERT_EQ(1, contract["owner_executor_same_owner_object_refs_only"]);
  ASSERT_EQ(1, contract["ordinary_lpc_object_store_gate_required"]);
  ASSERT_EQ(1, contract["object_store_owner_local_complete"]);
  ASSERT_EQ(1, contract["ordinary_lpc_activation_required"]);
  ASSERT_EQ(1, contract["ordinary_lpc_activation_policy_ready"]);
  ASSERT_EQ(1, contract["ordinary_lpc_dispatch_path_ready"]);
  ASSERT_EQ(1, contract["ordinary_lpc_default_closed"]);
  ASSERT_EQ(1, contract["ordinary_lpc_explicit_open_required"]);
  ASSERT_EQ("generic_owner_lpc_dispatch",
    contract["ordinary_lpc_dispatch_model"]);
  ASSERT_EQ("default_closed_explicit_open",
    contract["ordinary_lpc_activation_policy"]);
  ASSERT_EQ("explicit_open_only_until_gateway_migration",
    contract["ordinary_lpc_activation_rollout"]);
  ASSERT_EQ("disable_explicit_open_submission",
    contract["ordinary_lpc_activation_rollback"]);
  ASSERT_EQ(1, contract["error_state_contextualized"]);
  ASSERT_EQ(1, contract["execution_state_contextualized"]);
  ASSERT_EQ(1, contract["owner_scope_contextualized"]);
  ASSERT_EQ(0, contract["object_store_main_thread_only"]);
  ASSERT(intp(contract["object_store_sync_rejections"]));
  ASSERT_EQ(0, contract["off_main_object_store_sync_allowed"]);
  ASSERT_EQ("all_gates_required_before_open",
    contract["ordinary_lpc_readiness_gate_model"]);
  ASSERT_EQ("", contract["ordinary_lpc_next_blocker"]);
  ASSERT_EQ(13, contract["ordinary_lpc_readiness_gate_count"]);
  ASSERT_EQ(13, contract["ordinary_lpc_satisfied_gate_count"]);
  ASSERT_EQ(0, contract["ordinary_lpc_blocked_gate_count"]);
  ASSERT(arrayp(gates));
  ASSERT_EQ(13, sizeof(gates));
  for (i = 0; i < sizeof(gates); i++) {
    mapping gate = gates[i];

    ASSERT(mapp(gate));
    ASSERT(stringp(gate["gate"]));
    ASSERT(stringp(gate["model"]));
    ASSERT(intp(gate["satisfied"]));
    ASSERT(stringp(gate["blocker"]));
    ASSERT(stringp(gate["next_action"]));
    gate_by_name[gate["gate"]] = gate;
  }
  ASSERT_EQ(1, gate_by_name["thread_local_vm_context"]["satisfied"]);
  ASSERT_EQ(1, gate_by_name["execution_state_contextualized"]["satisfied"]);
  ASSERT_EQ(1, gate_by_name["error_state_contextualized"]["satisfied"]);
  ASSERT_EQ(1, gate_by_name["eval_stack_owner_local"]["satisfied"]);
  ASSERT_EQ("thread_local_owner_execution_stack",
    gate_by_name["eval_stack_owner_local"]["model"]);
  ASSERT_EQ("",
    gate_by_name["eval_stack_owner_local"]["blocker"]);
  ASSERT_EQ(1, gate_by_name["control_stack_owner_local"]["satisfied"]);
  ASSERT_EQ("thread_local_owner_control_stack",
    gate_by_name["control_stack_owner_local"]["model"]);
  ASSERT_EQ("",
    gate_by_name["control_stack_owner_local"]["blocker"]);
  ASSERT_EQ(1, gate_by_name["value_stack_owner_local"]["satisfied"]);
  ASSERT_EQ("thread_local_owner_value_stack",
    gate_by_name["value_stack_owner_local"]["model"]);
  ASSERT_EQ("",
    gate_by_name["value_stack_owner_local"]["blocker"]);
  ASSERT_EQ(1, gate_by_name["apply_return_owner_local"]["satisfied"]);
  ASSERT_EQ("thread_local_owner_apply_return",
    gate_by_name["apply_return_owner_local"]["model"]);
  ASSERT_EQ("",
    gate_by_name["apply_return_owner_local"]["blocker"]);
  ASSERT_EQ(1, gate_by_name["object_refs_owner_local"]["satisfied"]);
  ASSERT_EQ("", gate_by_name["object_refs_owner_local"]["blocker"]);
  ASSERT_EQ("keep_cross_owner_object_refs_handle_or_frozen_payload_only",
    gate_by_name["object_refs_owner_local"]["next_action"]);
  ASSERT_EQ(1, gate_by_name["object_store_owner_local_complete"]["satisfied"]);
  ASSERT_EQ("", gate_by_name["object_store_owner_local_complete"]["blocker"]);
  ASSERT_EQ("keep_owner_local_store_canonical_without_global_fallback",
    gate_by_name["object_store_owner_local_complete"]["next_action"]);
  ASSERT_EQ(1, gate_by_name["ordinary_lpc_activation_policy"]["satisfied"]);
  ASSERT_EQ("", gate_by_name["ordinary_lpc_activation_policy"]["blocker"]);
  ASSERT_EQ("keep_default_closed_until_dispatch_path_ready",
    gate_by_name["ordinary_lpc_activation_policy"]["next_action"]);
  ASSERT_EQ(1, gate_by_name["ordinary_lpc_dispatch_path"]["satisfied"]);
  ASSERT_EQ("", gate_by_name["ordinary_lpc_dispatch_path"]["blocker"]);
  ASSERT_EQ("keep_generic_dispatch_explicit_open_and_frozen_result_guarded",
    gate_by_name["ordinary_lpc_dispatch_path"]["next_action"]);
}

void assert_frozen_payload_contract(mapping contract) {
  mixed *allowed_types = contract["allowed_types"];
  mixed *rejected_types = contract["rejected_types"];
  mixed *paths = contract["paths"];
  mapping path_by_name = ([]);
  int i;

  ASSERT(mapp(contract));
  ASSERT_EQ(1, contract["contract_version"]);
  ASSERT_EQ("vm_frozen_value_safe", contract["validator"]);
  ASSERT_EQ(1, contract["deep_copy"]);
  ASSERT_EQ(8, contract["max_depth"]);
  ASSERT_EQ(1, contract["mapping_keys_must_be_strings"]);
  ASSERT_EQ(1, contract["top_level_owner_payload_must_be_mapping"]);
  ASSERT_EQ(0, contract["object_allowed"]);
  ASSERT_EQ(0, contract["function_allowed"]);
  ASSERT_EQ(0, contract["buffer_allowed"]);
  ASSERT_EQ(0, contract["class_allowed"]);
  ASSERT(arrayp(allowed_types));
  ASSERT_EQ(5, sizeof(allowed_types));
  ASSERT(arrayp(rejected_types));
  ASSERT_EQ(4, sizeof(rejected_types));
  ASSERT(member_array("object", rejected_types) >= 0);
  ASSERT(member_array("function", rejected_types) >= 0);
  ASSERT(member_array("buffer", rejected_types) >= 0);
  ASSERT(member_array("class", rejected_types) >= 0);
  ASSERT(arrayp(paths));
  ASSERT_EQ(5, sizeof(paths));
  for (i = 0; i < sizeof(paths); i++) {
    mapping entry = paths[i];

    ASSERT(mapp(entry));
    ASSERT(stringp(entry["path"]));
    ASSERT(stringp(entry["input_policy"]));
    ASSERT(stringp(entry["result_policy"]));
    ASSERT_EQ(1, entry["uses_shared_validator"]);
    path_by_name[entry["path"]] = entry;
  }
  ASSERT_EQ(1, path_by_name["owner_send"]["top_level_mapping_required"]);
  ASSERT_EQ(0, path_by_name["owner_send"]["frozen_result_required"]);
  ASSERT_EQ("frozen_result_required",
    path_by_name["owner_call_async"]["result_policy"]);
  ASSERT_EQ(1, path_by_name["owner_call_async"]["frozen_result_required"]);
  ASSERT_EQ("snapshot_only",
    path_by_name["owner_publish_snapshot"]["result_policy"]);
  ASSERT_EQ(0, path_by_name["worker_snapshot"]["top_level_mapping_required"]);
  ASSERT_EQ("owner_future_frozen_result_required",
    path_by_name["worker_snapshot"]["result_policy"]);
  ASSERT_EQ(1, path_by_name["domain_task"]["top_level_mapping_required"]);
  ASSERT_EQ("domain_task_payload", path_by_name["domain_task"]["input_policy"]);
  ASSERT_EQ("owner_future_frozen_result_required",
    path_by_name["domain_task"]["result_policy"]);
  ASSERT_EQ(1, path_by_name["domain_task"]["frozen_result_required"]);
}

void assert_gateway_contract_entry(mapping contract, string task_key,
  string executor_mode, string route,
  int main_required, int executor_safe,
  int requires_main_queue,
  string owner_scope_model,
  string stale_policy) {
  mapping entry = contract[task_key];

  ASSERT(mapp(entry));
  ASSERT_EQ("gateway", entry["task_type"]);
  ASSERT_EQ(executor_mode, entry["executor_mode"]);
  ASSERT_EQ(route, entry["route"]);
  ASSERT_EQ(main_required, entry["main_required"]);
  ASSERT_EQ(executor_safe, entry["executor_safe"]);
  ASSERT_EQ(requires_main_queue, entry["requires_owner_main_queue"]);
  ASSERT_EQ(1, entry["requires_owner_scope"]);
  ASSERT_EQ(1, entry["requires_current_interactive"]);
  ASSERT_EQ(1, entry["requires_command_giver"]);
  ASSERT_EQ(0, entry["ordinary_lpc_ready_required"]);
  ASSERT_EQ(1, entry["command_serial_per_owner"]);
  ASSERT(stringp(entry["payload_key"]));
  ASSERT(stringp(entry["input_payload_policy"]));
  ASSERT(stringp(entry["command_consume_model"]));
  ASSERT(entry["command_consume_snapshot_ready"] == 0 ||
    entry["command_consume_snapshot_ready"] == 1);
  ASSERT(entry["command_consume_executor_ready"] == 0 ||
    entry["command_consume_executor_ready"] == 1);
  ASSERT(stringp(entry["command_consume_blocker"]));
  ASSERT(stringp(entry["execution_frame_model"]));
  ASSERT(stringp(entry["execution_frame_policy"]));
  ASSERT(stringp(entry["execution_frame_restore_policy"]));
  ASSERT(entry["execution_frame_restore_ready"] == 0 ||
    entry["execution_frame_restore_ready"] == 1);
  ASSERT(stringp(entry["execution_frame_restore_blocker"]));
  ASSERT(entry["execution_frame_executor_ready"] == 0 ||
    entry["execution_frame_executor_ready"] == 1);
  ASSERT(intp(entry["requires_target_handle"]));
  ASSERT(intp(entry["requires_frozen_payload"]));
  ASSERT_EQ(owner_scope_model, entry["owner_scope_model"]);
  ASSERT_EQ(stale_policy, entry["stale_policy"]);
}

void assert_gateway_owner_task_contract(mapping contract) {
  mixed *tasks = contract["tasks"];
  mixed *command_executor_gates = contract["command_executor_readiness_gates"];
  mixed *command_side_effect_gates = contract["command_side_effect_readiness_gates"];
  mapping task_by_key = ([]);
  mapping command_executor_gate_by_name = ([]);
  mapping command_side_effect_gate_by_name = ([]);
  int i;

  ASSERT(mapp(contract));
  ASSERT_EQ(1, contract["contract_version"]);
  ASSERT_EQ("owner_executor_with_main_fallback", contract["input_model"]);
  ASSERT_EQ("gateway_command_buffer_metadata_v1",
    contract["command_payload_model"]);
  ASSERT_EQ("interactive_text_buffer", contract["command_input_source"]);
  ASSERT_EQ("owner_private_redacted_from_trace",
    contract["command_text_snapshot_policy"]);
  ASSERT_EQ(1, contract["command_text_snapshot_ready"]);
  ASSERT_EQ("redacted_input_to_get_char_state_v1",
    contract["command_input_callback_state_policy"]);
  ASSERT_EQ(1, contract["command_input_callback_snapshot_ready"]);
  ASSERT_EQ("owner_command_frame_input_callback_detach_v1",
    contract["command_input_callback_frame_model"]);
  ASSERT_EQ(1, contract["command_input_callback_frame_detach_ready"]);
  ASSERT_EQ(1, contract["command_input_callback_frame_executor_ready"]);
  ASSERT_EQ("owner_command_frame_input_callback_apply",
    contract["command_input_callback_apply_frame_model"]);
  ASSERT_EQ("interactive_input_callback",
    contract["command_input_callback_apply_frame_task_type"]);
  ASSERT_EQ(1, contract["command_input_callback_apply_frame_ready"]);
  ASSERT_EQ(1, contract["command_input_callback_apply_frame_executor_ready"]);
  ASSERT_EQ("owner_command_frame_input_callback_mode_delta",
    contract["command_input_callback_mode_delta_model"]);
  ASSERT_EQ(1, contract["command_input_callback_mode_delta_ready"]);
  ASSERT_EQ(1, contract["command_input_callback_mode_delta_executor_ready"]);
  ASSERT_EQ("", contract["command_input_callback_blocker"]);
  ASSERT_EQ("owner_command_frame_process_input_apply",
    contract["process_input_apply_frame_model"]);
  ASSERT_EQ("interactive_command_parser",
    contract["process_input_apply_frame_task_type"]);
  ASSERT_EQ(1, contract["process_input_apply_frame_ready"]);
  ASSERT_EQ(1, contract["process_input_apply_frame_executor_ready"]);
  ASSERT_EQ("owner_command_parser_context_v1",
    contract["process_input_add_action_parser_frame_model"]);
  ASSERT_EQ(1, contract["process_input_add_action_parser_frame_ready"]);
  ASSERT_EQ(1, contract["process_input_add_action_parser_frame_executor_ready"]);
  ASSERT_EQ("", contract["process_input_add_action_parser_blocker"]);
  ASSERT_EQ(
    "interactive_command_requires_main_thread_io_adapter",
    contract["command_executor_blocker"]
  );
  ASSERT_EQ(1, contract["gateway_command_execute_ready"]);
  ASSERT_EQ("gateway_command_execute", contract["gateway_command_execute_task_type"]);
  ASSERT_EQ("owner_main_queue_io_adapter", contract["gateway_command_execute_route"]);
  ASSERT_EQ("", contract["gateway_command_execute_fallback_route"]);
  ASSERT_EQ(
    "main_thread_io_adapter_until_interactive_detached",
    contract["gateway_command_execute_policy"]
  );
  ASSERT_EQ("owner_owned_snapshot_main_thread_consume",
    contract["command_consume_model"]);
  ASSERT_EQ(1, contract["command_consume_snapshot_ready"]);
  ASSERT_EQ(0, contract["command_consume_executor_ready"]);
  ASSERT_EQ(
    "interactive_command_requires_main_thread_io_adapter",
    contract["command_consume_blocker"]
  );
  ASSERT_EQ("main_reply_queue_after_owner_command",
    contract["command_reply_queue_model"]);
  ASSERT_EQ("command_reply", contract["command_reply_queue_task_type"]);
  ASSERT_EQ("prompt_telnet_reschedule_io",
    contract["command_reply_queue_task_key"]);
  ASSERT_EQ("prompt_telnet_reschedule_io",
    contract["command_reply_queue_side_effects"]);
  ASSERT_EQ(1, contract["command_reply_queue_ready"]);
  ASSERT_EQ(1, contract["command_reply_queue_main_required"]);
  ASSERT_EQ("owner_command_frame_write_prompt_apply",
    contract["command_reply_write_prompt_apply_frame_model"]);
  ASSERT_EQ("command_reply",
    contract["command_reply_write_prompt_apply_frame_task_type"]);
  ASSERT_EQ(1, contract["command_reply_write_prompt_apply_frame_ready"]);
  ASSERT_EQ(0, contract["command_reply_write_prompt_apply_frame_executor_ready"]);
  ASSERT_EQ("owner_command_frame_mode_delta",
    contract["command_mode_delta_model"]);
  ASSERT_EQ("main_reply_queue_after_command_consume",
    contract["command_mode_delta_localecho_restore_boundary"]);
  ASSERT_EQ(1, contract["command_mode_delta_localecho_restore_ready"]);
  ASSERT_EQ("owner_command_frame_localecho_restore",
    contract["interactive_mode_localecho_restore_model"]);
  ASSERT_EQ("interactive_mode_flags",
    contract["interactive_mode_localecho_restore_task_type"]);
  ASSERT_EQ(1, contract["interactive_mode_localecho_restore_ready"]);
  ASSERT_EQ(1, contract["interactive_mode_localecho_restore_executor_ready"]);
  ASSERT_EQ("command_mode_delta",
    contract["command_mode_delta_terminal_mode_task_type"]);
  ASSERT_EQ("get_char_linemode_restore,single_char_escape_linemode,single_char_escape_charmode_restore",
    contract["command_mode_delta_terminal_mode_task_keys"]);
  ASSERT_EQ("main_mode_delta_queue_after_command_consume",
    contract["command_mode_delta_terminal_mode_boundary"]);
  ASSERT_EQ(1, contract["command_mode_delta_terminal_mode_ready"]);
  ASSERT_EQ(1, contract["command_mode_delta_ready"]);
  ASSERT_EQ("owner_command_frame_mxp_tag_filter",
    contract["interactive_mode_mxp_tag_filter_model"]);
  ASSERT_EQ("interactive_mode_flags",
    contract["interactive_mode_mxp_tag_filter_task_type"]);
  ASSERT_EQ(1, contract["interactive_mode_mxp_tag_filter_ready"]);
  ASSERT_EQ(1, contract["interactive_mode_mxp_tag_filter_executor_ready"]);
  ASSERT_EQ("owner_command_frame_ed_command",
    contract["interactive_mode_ed_command_model"]);
  ASSERT_EQ("interactive_mode_flags",
    contract["interactive_mode_ed_command_task_type"]);
  ASSERT_EQ(1, contract["interactive_mode_ed_command_ready"]);
  ASSERT_EQ(1, contract["interactive_mode_ed_command_executor_ready"]);
  ASSERT_EQ("no_raw_command_text_in_trace",
    contract["raw_input_trace_policy"]);
  ASSERT_EQ("gateway_command_execution_frame_v1",
    contract["command_execution_frame_model"]);
  ASSERT_EQ("owner_scope_current_interactive_command_giver",
    contract["command_execution_frame_policy"]);
  ASSERT_EQ("main_thread_vmcontext_scope",
    contract["command_execution_frame_restore_policy"]);
  ASSERT_EQ(1, contract["command_execution_frame_restore_ready"]);
  ASSERT_EQ("", contract["command_execution_frame_restore_blocker"]);
  ASSERT_EQ(0, contract["command_execution_frame_executor_ready"]);
  ASSERT_EQ("owner_epoch_target_handle_guard", contract["command_stale_guard"]);
  ASSERT_EQ("main_stale", contract["command_stale_trace_state"]);
  ASSERT_EQ("owner_epoch_mismatch", contract["command_stale_target_status"]);
  ASSERT_EQ(1, contract["gateway_command_execute_stale_drop_ready"]);
  ASSERT_EQ(1, contract["gateway_command_execute_context_cleanup_ready"]);
  ASSERT_EQ(1, contract["gateway_command_execute_session_revalidate_ready"]);
  ASSERT_EQ(1, contract["gateway_command_execute_reply_queue_main_ready"]);
  ASSERT_EQ("all_gates_required_before_owner_executor",
    contract["command_executor_readiness_gate_model"]);
  ASSERT_EQ("", contract["command_executor_next_gate"]);
  ASSERT_EQ("", contract["command_executor_next_blocker"]);
  ASSERT_EQ(7, contract["command_executor_readiness_gate_count"]);
  ASSERT_EQ(7, contract["command_executor_satisfied_gate_count"]);
  ASSERT_EQ(0, contract["command_executor_blocked_gate_count"]);
  ASSERT_EQ("all_side_effect_gates_required_before_activation",
    contract["command_side_effect_readiness_gate_model"]);
  ASSERT_EQ(5, contract["command_side_effect_readiness_gate_count"]);
  ASSERT_EQ(5, contract["command_side_effect_satisfied_gate_count"]);
  ASSERT_EQ(0, contract["command_side_effect_blocked_gate_count"]);
  ASSERT_EQ(5, contract["command_side_effect_snapshot_gate_count"]);
  ASSERT_EQ(5, contract["command_side_effect_snapshot_ready_count"]);
  ASSERT_EQ(1, contract["command_side_effect_observability_ready"]);
  ASSERT_EQ(1, contract["command_side_effect_activation_ready"]);
  ASSERT(arrayp(command_executor_gates));
  ASSERT_EQ(7, sizeof(command_executor_gates));
  for (i = 0; i < sizeof(command_executor_gates); i++) {
    mapping gate = command_executor_gates[i];

    ASSERT(mapp(gate));
    ASSERT(stringp(gate["gate"]));
    ASSERT(stringp(gate["model"]));
    ASSERT(intp(gate["satisfied"]));
    ASSERT(stringp(gate["blocker"]));
    ASSERT(stringp(gate["next_action"]));
    command_executor_gate_by_name[gate["gate"]] = gate;
  }
  ASSERT_EQ(1, command_executor_gate_by_name["owner_epoch_target_handle_guard"]["satisfied"]);
  ASSERT_EQ(1, command_executor_gate_by_name["owner_owned_command_snapshot"]["satisfied"]);
  ASSERT_EQ("", command_executor_gate_by_name["owner_owned_command_snapshot"]["blocker"]);
  ASSERT_EQ(1, command_executor_gate_by_name["owner_owned_command_consume"]["satisfied"]);
  ASSERT_EQ("", command_executor_gate_by_name["owner_owned_command_consume"]["blocker"]);
  ASSERT_EQ(1, command_executor_gate_by_name["owner_executor_command_consume_entry"]["satisfied"]);
  ASSERT_EQ("",
    command_executor_gate_by_name["owner_executor_command_consume_entry"]["blocker"]);
  ASSERT_EQ(1, command_executor_gate_by_name["owner_executor_frame_restore"]["satisfied"]);
  ASSERT_EQ("", command_executor_gate_by_name["owner_executor_frame_restore"]["blocker"]);
  ASSERT_EQ(1, command_executor_gate_by_name["ordinary_lpc_ready"]["satisfied"]);
  ASSERT_EQ("", command_executor_gate_by_name["ordinary_lpc_ready"]["blocker"]);
  ASSERT_EQ(1, command_executor_gate_by_name["gateway_command_executor_activation"]["satisfied"]);
  ASSERT_EQ("interactive_command_requires_main_thread_io_adapter",
    command_executor_gate_by_name["gateway_command_executor_activation"]["blocker"]);
  ASSERT(arrayp(command_side_effect_gates));
  ASSERT_EQ(5, sizeof(command_side_effect_gates));
  for (i = 0; i < sizeof(command_side_effect_gates); i++) {
    mapping gate = command_side_effect_gates[i];

    ASSERT(mapp(gate));
    ASSERT(stringp(gate["gate"]));
    ASSERT(stringp(gate["model"]));
    ASSERT(intp(gate["satisfied"]));
    ASSERT(stringp(gate["blocker"]));
    ASSERT(stringp(gate["next_action"]));
    ASSERT(stringp(gate["state_owner"]));
    ASSERT(stringp(gate["migration_boundary"]));
    ASSERT(stringp(gate["side_effect_class"]));
    ASSERT(stringp(gate["snapshot_policy"]));
    ASSERT_EQ(1, gate["snapshot_ready"]);
    ASSERT_EQ(1, gate["state_redacted"]);
    ASSERT(intp(gate["blocks_activation"]));
    command_side_effect_gate_by_name[gate["gate"]] = gate;
  }
  ASSERT_EQ(1, command_side_effect_gate_by_name["interactive_buffer_consume"]["satisfied"]);
  ASSERT_EQ(0, command_side_effect_gate_by_name["interactive_buffer_consume"]["blocks_activation"]);
  ASSERT_EQ("", command_side_effect_gate_by_name["interactive_buffer_consume"]["blocker"]);
  ASSERT_EQ(
    "owner_command_snapshot",
    command_side_effect_gate_by_name["interactive_buffer_consume"]["state_owner"]
  );
  ASSERT_EQ("main_thread_consume_before_executor_activation",
    command_side_effect_gate_by_name["interactive_buffer_consume"]["migration_boundary"]);
  ASSERT_EQ(
    "input_buffer_consume",
    command_side_effect_gate_by_name["interactive_buffer_consume"]["side_effect_class"]
  );
  ASSERT_EQ("owner_private_command_text_snapshot_v1",
    command_side_effect_gate_by_name["interactive_buffer_consume"]["snapshot_policy"]);
  ASSERT_EQ(1, command_side_effect_gate_by_name["input_to_get_char_state"]["satisfied"]);
  ASSERT_EQ(0, command_side_effect_gate_by_name["input_to_get_char_state"]["blocks_activation"]);
  ASSERT_EQ("", command_side_effect_gate_by_name["input_to_get_char_state"]["blocker"]);
  ASSERT_EQ(
    "owner_command_frame",
    command_side_effect_gate_by_name["input_to_get_char_state"]["state_owner"]
  );
  ASSERT_EQ("owner_command_frame_input_callback_executor",
    command_side_effect_gate_by_name["input_to_get_char_state"]["migration_boundary"]);
  ASSERT_EQ(
    "input_callback_state",
    command_side_effect_gate_by_name["input_to_get_char_state"]["side_effect_class"]
  );
  ASSERT_EQ("redacted_input_to_get_char_state_v1",
    command_side_effect_gate_by_name["input_to_get_char_state"]["snapshot_policy"]);
  ASSERT_EQ(1, command_side_effect_gate_by_name["process_input_add_action_parser"]["satisfied"]);
  ASSERT_EQ(
    0,
    command_side_effect_gate_by_name["process_input_add_action_parser"]["blocks_activation"]
  );
  ASSERT_EQ("", command_side_effect_gate_by_name["process_input_add_action_parser"]["blocker"]);
  ASSERT_EQ("owner_command_frame",
    command_side_effect_gate_by_name["process_input_add_action_parser"]["state_owner"]);
  ASSERT_EQ("owner_command_parser_context_executor",
    command_side_effect_gate_by_name["process_input_add_action_parser"]["migration_boundary"]);
  ASSERT_EQ("parser_command_giver_state",
    command_side_effect_gate_by_name["process_input_add_action_parser"]["side_effect_class"]);
  ASSERT_EQ("redacted_process_input_add_action_parser_state_v1",
    command_side_effect_gate_by_name["process_input_add_action_parser"]["snapshot_policy"]);
  ASSERT_EQ(1, command_side_effect_gate_by_name["prompt_telnet_reschedule_io"]["satisfied"]);
  ASSERT_EQ(
    0,
    command_side_effect_gate_by_name["prompt_telnet_reschedule_io"]["blocks_activation"]
  );
  ASSERT_EQ("", command_side_effect_gate_by_name["prompt_telnet_reschedule_io"]["blocker"]);
  ASSERT_EQ("main_reply_queue_and_network_io",
    command_side_effect_gate_by_name["prompt_telnet_reschedule_io"]["state_owner"]);
  ASSERT_EQ("main_reply_queue_after_owner_command",
    command_side_effect_gate_by_name["prompt_telnet_reschedule_io"]["migration_boundary"]);
  ASSERT_EQ("prompt_telnet_reschedule_io",
    command_side_effect_gate_by_name["prompt_telnet_reschedule_io"]["side_effect_class"]);
  ASSERT_EQ("redacted_prompt_telnet_reschedule_io_v1",
    command_side_effect_gate_by_name["prompt_telnet_reschedule_io"]["snapshot_policy"]);
  ASSERT_EQ(1, command_side_effect_gate_by_name["interactive_mode_flags"]["satisfied"]);
  ASSERT_EQ(0, command_side_effect_gate_by_name["interactive_mode_flags"]["blocks_activation"]);
  ASSERT_EQ("", command_side_effect_gate_by_name["interactive_mode_flags"]["blocker"]);
  ASSERT_EQ(
    "owner_command_frame",
    command_side_effect_gate_by_name["interactive_mode_flags"]["state_owner"]
  );
  ASSERT_EQ("owner_command_frame_mode_delta_executor",
    command_side_effect_gate_by_name["interactive_mode_flags"]["migration_boundary"]);
  ASSERT_EQ(
    "echo_mxp_ed_mode_flags",
    command_side_effect_gate_by_name["interactive_mode_flags"]["side_effect_class"]
  );
  ASSERT_EQ("redacted_interactive_mode_flags_v1",
    command_side_effect_gate_by_name["interactive_mode_flags"]["snapshot_policy"]);
  ASSERT_EQ(0, contract["ordinary_lpc_ready_required"]);
  ASSERT_EQ(0, contract["main_required"]);
  ASSERT_EQ(1, contract["fallback_main_required"]);
  ASSERT_EQ("current_evidence_not_bound_to_this_binary", contract["next_blocker"]);
  ASSERT_EQ("production_gate_evidence_required",
    contract["next_blocker_chain"]);
  ASSERT(arrayp(tasks));
  ASSERT_EQ(4, sizeof(tasks));
  for (i = 0; i < sizeof(tasks); i++) {
    mapping task = tasks[i];

    ASSERT(mapp(task));
    ASSERT(stringp(task["task_key"]));
    task_by_key[task["task_key"]] = task;
  }
  assert_gateway_contract_entry(task_by_key, "gateway_receive",
    "main_required", "owner_main_queue", 1, 0, 1,
    "owner_scope_and_current_interactive",
    "owner_epoch_target_guard");
  assert_gateway_contract_entry(task_by_key, "process_user_command",
    "main_required", "owner_main_queue", 1, 0, 1,
    "owner_scope_current_interactive_command_giver",
    "owner_epoch_target_guard");
  ASSERT_EQ("gateway_command_input",
    task_by_key["process_user_command"]["payload_key"]);
  ASSERT_EQ("buffer_metadata_no_raw_command_text",
    task_by_key["process_user_command"]["input_payload_policy"]);
  ASSERT_EQ("owner_owned_snapshot_main_thread_consume",
    task_by_key["process_user_command"]["command_consume_model"]);
  ASSERT_EQ(1, task_by_key["process_user_command"]["command_consume_snapshot_ready"]);
  ASSERT_EQ(0, task_by_key["process_user_command"]["command_consume_executor_ready"]);
  ASSERT_EQ("interactive_command_requires_main_thread_io_adapter",
    task_by_key["process_user_command"]["command_consume_blocker"]);
  ASSERT_EQ("gateway_command_execution_frame_v1",
    task_by_key["process_user_command"]["execution_frame_model"]);
  ASSERT_EQ("owner_scope_current_interactive_command_giver",
    task_by_key["process_user_command"]["execution_frame_policy"]);
  ASSERT_EQ("main_thread_vmcontext_scope",
    task_by_key["process_user_command"]["execution_frame_restore_policy"]);
  ASSERT_EQ(1, task_by_key["process_user_command"]["execution_frame_restore_ready"]);
  ASSERT_EQ("", task_by_key["process_user_command"]["execution_frame_restore_blocker"]);
  ASSERT_EQ(0, task_by_key["process_user_command"]["execution_frame_executor_ready"]);
  ASSERT_EQ(1, task_by_key["process_user_command"]["requires_target_handle"]);
  ASSERT_EQ(1, task_by_key["process_user_command"]["requires_frozen_payload"]);
  assert_gateway_contract_entry(task_by_key, "gateway_logon",
    "main_required", "direct_main_owner_scope", 1, 0, 0,
    "owner_scope_and_current_interactive",
    "session_owner_resolve_after_exec");
  assert_gateway_contract_entry(task_by_key, "gateway_disconnected",
    "main_required", "direct_main_owner_scope", 1, 0, 0,
    "owner_scope_and_current_interactive",
    "session_owner_resolve_after_exec");
}
