---
layout: doc
title: promises / promise_timeout
---
# promise_timeout

### NAME

    promise_timeout - race a promise against a deadline

### SYNOPSIS

    promise promise_timeout(promise p, int milliseconds, string reason);

### DESCRIPTION

    Returns a NEW promise that follows `p` until it settles, and rejects with
    `reason` when `milliseconds` milliseconds pass first. `p` itself is never
    touched: a call that finishes late still settles its own promise, it just no
    longer decides this race.

    Because the caller gets its own promise, a timeout also works on the result
    of an async function, whose body is the only party allowed to settle it:

```c
mixed timed = promise_timeout(some_request(), 2000, "request timed out");
value = await timed;        // throws "request timed out" after 2s
```

    The timer is destroyed as soon as the race is decided, so a fast call leaves
    no pending timer behind.

### SEE ALSO

    async_sleep(3), promise_race(3), promise_cancel(3), promise_create(3)
