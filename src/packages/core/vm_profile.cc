/*
 * vm_profile: read-only engine counters for operators.
 *
 * There is no per-instruction sampling here: the numbers are the counters the
 * driver already keeps (allocation totals, apply-cache traffic, owner queue
 * depth, promise bookkeeping). A control call records a baseline, so a snapshot
 * can report both absolute values and the delta since that baseline without
 * adding anything to the interpreter's hot path.
 */
#include "base/package_api.h"

#include "base/internal/stats.h"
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
  // Gated like the other operational hooks: the mudlib decides whether an
  // object may take measurements.
  push_object(current_object);
  svalue_t* approval = apply_master_ob(APPLY_VALID_VM_PROFILE, 1);
  if (!MASTER_APPROVED(approval)) {
    error("Master object denied permission to lpc_vm_profile_control().\n");
  }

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
}
#endif

#ifdef F_LPC_VM_PROFILE_SNAPSHOT
void f_lpc_vm_profile_snapshot() {
  push_object(current_object);
  svalue_t* approval = apply_master_ob(APPLY_VALID_VM_PROFILE, 1);
  if (!MASTER_APPROVED(approval)) {
    error("Master object denied permission to lpc_vm_profile_snapshot().\n");
  }

  mapping_t* map = allocate_mapping(48);
  const auto put = [map](const char* key, uint64_t value) {
    add_mapping_pair(map, key, static_cast<LPC_INT>(value));
  };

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
