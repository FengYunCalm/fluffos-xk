---
layout: doc
title: internals / lpc_vm_profile_control
---
# lpc_vm_profile_control

### NAME

    lpc_vm_profile_control - arm the engine profiler and record a baseline

### SYNOPSIS

    void lpc_vm_profile_control(void | int enable, void | int reset);

### DESCRIPTION

    Without arguments it turns recording on and starts a new measurement
    window: the engine dispatch counters are reset and the current allocation
    counters are recorded as a baseline, so the next snapshot reports both
    absolute values and the deltas since this call.

    With arguments the two switches are independent:

    | call | effect |
    | --- | --- |
    | `lpc_vm_profile_control()` | recording on, new window |
    | `lpc_vm_profile_control(1, 1)` | same, explicitly |
    | `lpc_vm_profile_control(0)` | recording off, counters kept |
    | `lpc_vm_profile_control(1, 0)` | recording on again, same window |

    Recording is read when an execution starts, so a function that enables it
    is counted from the next call into LPC (a `call_other()`, a command, a
    call_out), not from its own remaining instructions.

    Gated by the master apply `valid_vm_profile(caller)`. The baseline and the
    counters are shared driver state, so the call is main-thread only.

### SEE ALSO

    lpc_vm_profile_snapshot(3)
