---
layout: doc
title: promises / promise_all_settled
---
# promise_all_settled

### NAME

    promise_all_settled - wait for every promise, whatever its outcome

### SYNOPSIS

    promise promise_all_settled(promise *list);

### DESCRIPTION

    Returns a promise that fulfils once every promise in `list` has settled,
    with one entry per input in input order:

    ({ 1, value })   the input fulfilled with value
    ({ 0, reason })  the input was rejected with reason

    The result promise never rejects because of an input, which makes it the
    right form for "run these and report each outcome".

```c
mixed *report = await promise_all_settled(({ a(), b() }));
foreach (mixed *entry in report) {
  if (entry[0]) write("ok: " + sprintf("%O", entry[1]) + "\n");
  else write("failed: " + sprintf("%O", entry[1]) + "\n");
}
```

### SEE ALSO

    promise_all(3), async_info(3)
