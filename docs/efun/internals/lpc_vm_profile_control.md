---
layout: doc
title: internals / lpc_vm_profile_control
---
# lpc_vm_profile_control

### NAME

    lpc_vm_profile_control - record a baseline for the engine counters

### SYNOPSIS

    void lpc_vm_profile_control();

### DESCRIPTION

    Records the current engine counters as a baseline. The next
    `lpc_vm_profile_snapshot()` then also reports the deltas since that point,
    which is what a monitoring object wants between reports.

    Gated by the master apply `valid_vm_profile(caller)`.

### SEE ALSO

    lpc_vm_profile_snapshot(3)
