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
    sampling is involved: this is the allocation and queue bookkeeping, read at
    the moment of the call.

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

    After `lpc_vm_profile_control()` the mapping also carries
    `baseline_armed` = 1 and the deltas `delta_arrays`, `delta_mappings`,
    `delta_strings`, `delta_apply_lookups` and `delta_objects` measured against
    that baseline.

    Gated by the master apply `valid_vm_profile(caller)`.

### SEE ALSO

    lpc_vm_profile_control(3), vm_owner_runtime(3)
