---
layout: doc
title: promises / async_sleep
---
# async_sleep

### NAME

    async_sleep - a promise that settles after a delay

### SYNOPSIS

    promise async_sleep(int milliseconds);

### DESCRIPTION

    Returns a promise that fulfils with 1 after `milliseconds` milliseconds.
    Inside an async function it is the yield point that lets other work run.

    The delay must be between 0 and one day. The timer keeps its own reference to
    the promise, so an object may drop its own copy while the sleep is pending.

### EXAMPLE

```c
async void retry_loop() {
  for (int attempt = 0; attempt < 5; attempt++) {
    await async_sleep(250);
    if (try_connect()) return;
  }
}
```

### SEE ALSO

    promise_timeout(3), promise_create(3), call_out(3)
