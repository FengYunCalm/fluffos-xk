---
layout: doc
title: promises / promise_timeout
---
# promise_timeout

### NAME

    promise_timeout - reject a promise that takes too long

### SYNOPSIS

    promise promise_timeout(promise p, int milliseconds, string reason);

### DESCRIPTION

    Arranges for `p` to be rejected with `reason` when it is still pending after
    `milliseconds` milliseconds, and returns `p` for chaining.

    The rejection is what an `await` sees as an error, so a timeout is handled
    like any other failure:

```c
mixed pending = some_request();
promise_timeout(pending, 2000, "request timed out");
value = await pending;   // throws "request timed out" when it fires late
```

    The promise must be pending and must not belong to a running async function
    (only that function can settle its own promise). Once the timeout has
    rejected the promise, a later attempt to fulfil it raises "already settled";
    drop that path or check the state before settling.

### SEE ALSO

    async_sleep(3), promise_create(3), promise_resolve(3)
