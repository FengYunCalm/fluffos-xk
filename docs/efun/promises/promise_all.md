---
layout: doc
title: promises / promise_all
---
# promise_all

### NAME

    promise_all - wait for every promise to fulfil

### SYNOPSIS

    promise promise_all(promise *list);

### DESCRIPTION

    Returns a promise that fulfils with an array of results, in the same order as
    `list`, once every promise in it has fulfilled. The first rejection rejects
    the result promise with that reason; the remaining inputs are ignored from
    then on.

```c
mixed *rows = await promise_all(({ load_a(), load_b() }));
```

    An empty list fulfils immediately with an empty array. Every element must be a
    promise.

### SEE ALSO

    promise_all_settled(3), promise_any(3), promise_race(3)
