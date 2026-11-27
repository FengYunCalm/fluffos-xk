---
layout: doc
title: system / owner_await_promise
---
# owner_await_promise

### NAME

    owner_await_promise - await an owner future

### SYNOPSIS

    promise owner_await_promise(int future_id);
    promise owner_await_promise(int future_id, int timeout_ms);

### DESCRIPTION

    Returns a promise over the owner future `future_id`. It is the awaitable
    companion of `owner_await()`, which stays a polling adapter.

    The promise fulfils with the future's frozen result, or with `1` when the
    future completed without a payload. It rejects with the future's error
    string, with the cancellation reason when the future was cancelled, with
    `"owner future timed out"` when `timeout_ms` elapsed first, or with
    `"unknown future"`.

    A future that has already reached a terminal state settles the promise
    immediately. A pending one is woken by the driver's terminal notification,
    so no polling loop is needed:

```c
mixed result = await owner_await_promise(future_id, 2000);
```

    The wait holds no ownership of the future: timing out leaves it untouched,
    and cancelling the promise (`promise_cancel()`) releases the listener.

    Must be called from the main thread.

### SEE ALSO

    owner_await(3), promise_cancel(3), owner_async(3)
