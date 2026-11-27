---
layout: doc
title: promises / promise_cancel
---
# promise_cancel

### NAME

    promise_cancel - abandon a pending promise

### SYNOPSIS

    int promise_cancel(promise p, string reason);

### DESCRIPTION

    Rejects a still-pending promise with `reason` (default "cancelled") and
    returns 1. When the promise has already settled nothing happens and 0 is
    returned.

    A driver-owned operation releases its resources first: cancelling an
    `async_sleep()` destroys the pending timer instead of leaving it to fire
    later.

    The promise of a running async function cannot be cancelled from outside --
    only the body may settle it -- and raises an error.

### SEE ALSO

    promise_timeout(3), async_sleep(3), promise_reject(3)
