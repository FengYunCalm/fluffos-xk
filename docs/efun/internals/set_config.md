---
layout: doc
title: internals / set_config
---
# set_config

### NAME

    set_config() - set various driver config settings during runtime

### SYNOPSIS

    void set_config( int option, mixed value );

### DESCRIPTION

    This efun is used to set the driver's various config settings during
    runtime. Please refer to the "runtime_config.h" include file for a list of
    currently recognized options.

    The call is validated:

    - it may only run on the main thread;
    - string slots and unknown slots are rejected;
    - the value must fall in the slot's configured range (size limits accept
      1 and above, and reject 0 and negative values);
    - startup-only settings are refused at runtime -- the shared string, object
      and living hash table sizes, the local-variable slot limit, and the
      async worker/request/pending-byte limits are fixed at boot.

    Note that this only modifies the currently running options and will not
    persist across driver restarts.

### EXAMPLE

```c
// set the driver's heartbeat to 1000 milliseconds
set_config(__RC_HEARTBEAT_INTERVAL_MSEC__, 1000)

// adjust the driver's limit for call_out(0)
set_config(__RC_CALL_OUT_ZERO_NEST_LEVEL__, 250)
```

### SEE ALSO

    get_config(), /include/runtime_config.h
