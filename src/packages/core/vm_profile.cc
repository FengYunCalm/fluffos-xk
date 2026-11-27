/*
 * vm_profile: read-only engine counters for operators.
 *
 * There is no per-instruction sampling here: the numbers are the counters the
 * driver already keeps (allocation totals, apply-cache traffic, owner queue
 * depth, promise bookkeeping) plus the dispatch counters of the opt-in engine
 * profiler in vm/internal/lpc_vm_profile.h. A control call records a baseline,
 * so a snapshot can report both absolute values and the delta since that
 * baseline without adding anything to the interpreter's hot path.
 */
#include "base/package_api.h"

#include "base/internal/stats.h"
#include "vm/internal/lpc_vm_profile.h"
#include "vm/owner.h"

#include <atomic>

namespace {
struct ProfileBaseline {
  uint64_t arrays = 0;
  uint64_t array_bytes = 0;
  uint64_t classes = 0;
  uint64_t class_bytes = 0;
  uint64_t mappings = 0;
  uint64_t mapping_bytes = 0;
  uint64_t mapping_nodes = 0;
  uint64_t apply_lookups = 0;
  uint64_t apply_hits = 0;
  uint64_t strings_allocated = 0;
  uint64_t string_bytes = 0;
  uint64_t objects_allocated = 0;
  uint64_t object_bytes = 0;
  bool armed = false;
};

ProfileBaseline g_profile_baseline;
}  // namespace

#ifdef F_LPC_VM_PROFILE_CONTROL
void f_lpc_vm_profile_control() {
  const int num_arg = st_num_arg;
  svalue_t* args = sp - num_arg + 1;

  /* The baseline is one unlocked struct that every snapshot compares against,
   * and the profiler counters it arms are shared, so a worker caller could
   * rewrite the window another report is reading. */
  if (!vm_context_is_main_thread()) {
    error("lpc_vm_profile_control() may only be called on the main thread.\n");
  }

  // Gated like the other operational hooks: the mudlib decides whether an
  // object may take measurements.
  push_object(current_object);
  svalue_t* approval = apply_master_ob(APPLY_VALID_VM_PROFILE, 1);
  if (!MASTER_APPROVED(approval)) {
    error("Master object denied permission to lpc_vm_profile_control().\n");
  }

  // No argument keeps the original contract: turn recording on and start a new
  // measurement window. With arguments the two switches are independent, so a
  // caller can stop recording without losing the counters it already has.
  const bool enable = num_arg > 0 ? args[0].u.number != 0 : true;
  const bool start_window = num_arg == 0 || (num_arg > 1 && args[1].u.number != 0);

  lpc_vm_profile_set_recording(enable);
  if (!start_window) {
    pop_n_elems(num_arg);
    return;
  }
  lpc_vm_profile_reset();

  g_profile_baseline.arrays = num_arrays;
  g_profile_baseline.array_bytes = total_array_size;
  g_profile_baseline.classes = num_classes;
  g_profile_baseline.class_bytes = total_class_size;
  g_profile_baseline.mappings = num_mappings.load(std::memory_order_relaxed);
  g_profile_baseline.mapping_bytes = total_mapping_size.load(std::memory_order_relaxed);
  g_profile_baseline.mapping_nodes = total_mapping_nodes.load(std::memory_order_relaxed);
  g_profile_baseline.apply_lookups = apply_cache_lookups;
  g_profile_baseline.apply_hits = apply_cache_hits;
  g_profile_baseline.strings_allocated = allocd_strings.load(std::memory_order_relaxed);
  g_profile_baseline.string_bytes = allocd_bytes.load(std::memory_order_relaxed);
  g_profile_baseline.objects_allocated = tot_alloc_object;
  g_profile_baseline.object_bytes = tot_alloc_object_size;
  g_profile_baseline.armed = true;
  pop_n_elems(num_arg);
}
#endif

#ifdef F_LPC_VM_PROFILE_SNAPSHOT
void f_lpc_vm_profile_snapshot() {
  /* A snapshot flushes the calling thread's dispatch batch and reads the
   * baseline; both are main-thread state. */
  if (!vm_context_is_main_thread()) {
    error("lpc_vm_profile_snapshot() may only be called on the main thread.\n");
  }

  push_object(current_object);
  svalue_t* approval = apply_master_ob(APPLY_VALID_VM_PROFILE, 1);
  if (!MASTER_APPROVED(approval)) {
    error("Master object denied permission to lpc_vm_profile_snapshot().\n");
  }

  const LpcVmProfileSnapshot counters = lpc_vm_profile_snapshot();
  mapping_t* map = allocate_mapping(72);
  const auto put = [map](const char* key, uint64_t value) {
    add_mapping_pair(map, key, static_cast<LPC_INT>(value));
  };

  put("recording_enabled", lpc_vm_profile_recording_enabled() ? 1 : 0);
  put("apply_cache_lookup_count", counters.apply_cache_lookup_count);
  put("apply_cache_hit_count", counters.apply_cache_hit_count);
  put("apply_cache_miss_count", counters.apply_cache_miss_count);
  put("apply_cache_table_build_count", counters.apply_cache_table_build_count);
  put("apply_cache_table_item_count", counters.apply_cache_table_item_count);
  put("apply_cache_table_build_ns", counters.apply_cache_table_build_ns);
  put("apply_dispatch_cache_lookup_count", counters.apply_dispatch_cache_lookup_count);
  put("apply_dispatch_cache_hit_count", counters.apply_dispatch_cache_hit_count);
  put("apply_dispatch_cache_epoch_invalidation_count",
      counters.apply_dispatch_cache_epoch_invalidation_count);
  put("opcode_dispatch_count", counters.opcode_dispatch_count);
  put("efun_dispatch_count", counters.efun_dispatch_count);
  put("efun_dispatch_ns", counters.efun_dispatch_ns);
  put("call_other_dispatch_count", counters.call_other_dispatch_count);
  put("function_pointer_dispatch_count", counters.function_pointer_dispatch_count);
  put("function_pointer_efun_dispatch_count", counters.function_pointer_efun_dispatch_count);
  put("parser_action_lookup_count", counters.parser_action_lookup_count);
  put("parser_action_match_count", counters.parser_action_match_count);
  put("mapping_lookup_count", counters.mapping_lookup_count);
  put("mapping_insert_lookup_count", counters.mapping_insert_lookup_count);
  put("string_push_count", counters.string_push_count);

  put("objects_allocated", tot_alloc_object);
  put("object_bytes", tot_alloc_object_size);
  put("dangling_objects", tot_dangling_object);
  put("arrays", num_arrays);
  put("array_bytes", total_array_size);
  put("classes", num_classes);
  put("class_bytes", total_class_size);
  put("mappings", num_mappings.load(std::memory_order_relaxed));
  put("mapping_bytes", total_mapping_size.load(std::memory_order_relaxed));
  put("mapping_nodes", total_mapping_nodes.load(std::memory_order_relaxed));
  put("strings_live", allocd_strings.load(std::memory_order_relaxed));
  put("string_bytes", allocd_bytes.load(std::memory_order_relaxed));
  put("distinct_strings", num_distinct_strings.load(std::memory_order_relaxed));
  put("apply_cache_lookups", apply_cache_lookups);
  put("apply_cache_hits", apply_cache_hits);
  put("apply_cache_items", apply_cache_items);
  put("owner_queue_depth", static_cast<uint64_t>(vm_owner_main_queue_total_depth()));
  add_mapping_pair(map, "gametick", static_cast<LPC_INT>(current_gametick()));

  add_mapping_pair(map, "baseline_armed", g_profile_baseline.armed ? 1 : 0);
  if (g_profile_baseline.armed) {
    add_mapping_pair(map, "delta_arrays",
                     static_cast<LPC_INT>(num_arrays - g_profile_baseline.arrays));
    add_mapping_pair(map, "delta_mappings",
                     static_cast<LPC_INT>(num_mappings.load(std::memory_order_relaxed) -
                                          g_profile_baseline.mappings));
    add_mapping_pair(map, "delta_strings",
                     static_cast<LPC_INT>(allocd_strings.load(std::memory_order_relaxed) -
                                          g_profile_baseline.strings_allocated));
    add_mapping_pair(map, "delta_apply_lookups",
                     static_cast<LPC_INT>(apply_cache_lookups - g_profile_baseline.apply_lookups));
    add_mapping_pair(map, "delta_objects",
                     static_cast<LPC_INT>(tot_alloc_object - g_profile_baseline.objects_allocated));
  }

  push_refed_mapping(map);
}
#endif
