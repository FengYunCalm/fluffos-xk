---
layout: doc
title: internals / lpc_vm_profile_snapshot
---
# lpc_vm_profile_snapshot

### NAME

    lpc_vm_profile_snapshot - read the driver's engine counters

### SYNOPSIS

    mapping lpc_vm_profile_snapshot();

### DESCRIPTION

    Returns a mapping of the counters the driver already keeps. No per-opcode
    sampling is involved: this is the allocation, queue and dispatch
    bookkeeping, read at the moment of the call.

    | key | meaning |
    | --- | --- |
    | `objects_allocated`, `object_bytes` | live objects and their memory |
    | `dangling_objects` | objects waiting for their final cleanup |
    | `arrays`, `array_bytes` | live arrays |
    | `classes`, `class_bytes` | live classes |
    | `mappings`, `mapping_bytes`, `mapping_nodes` | live mappings |
    | `strings_live`, `string_bytes`, `distinct_strings` | string allocation and deduplication |
    | `apply_cache_lookups`, `apply_cache_hits`, `apply_cache_items` | apply cache traffic |
    | `owner_queue_depth` | tasks waiting on the main owner queue |
    | `gametick` | current game tick |

    The engine profiler's dispatch counters are always reported; a disabled
    profiler leaves them unchanged, and `recording_enabled` says whether it is
    recording:

    | key | meaning |
    | --- | --- |
    | `apply_cache_lookup_count`, `apply_cache_hit_count`, `apply_cache_miss_count` | apply cache lookups |
    | `apply_cache_table_build_count`, `apply_cache_table_item_count`, `apply_cache_table_build_ns` | apply cache rebuilds and their cost |
    | `apply_dispatch_cache_lookup_count`, `apply_dispatch_cache_hit_count`, `apply_dispatch_cache_epoch_invalidation_count` | dispatch cache lookups and invalidations |
    | `opcode_dispatch_count` | interpreted instructions |
    | `efun_dispatch_count`, `efun_dispatch_ns` | efun calls and their time |
    | `call_other_dispatch_count` | `call_other()` dispatches |
    | `function_pointer_dispatch_count`, `function_pointer_efun_dispatch_count` | function-pointer calls |
    | `parser_action_lookup_count`, `parser_action_match_count` | grammar rule lookups |
    | `mapping_lookup_count`, `mapping_insert_lookup_count` | mapping reads and writes |
    | `string_push_count` | strings pushed onto the stack |

    After `lpc_vm_profile_control()` the mapping also carries
    `baseline_armed` = 1 and the deltas `delta_arrays`, `delta_mappings`,
    `delta_strings`, `delta_apply_lookups` and `delta_objects` measured against
    that baseline.

    Gated by the master apply `valid_vm_profile(caller)` and main-thread only:
    a snapshot flushes the calling thread's pending dispatch batch and reads the
    shared baseline.

### SEE ALSO

    lpc_vm_profile_control(3), vm_owner_runtime(3)
