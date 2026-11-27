---
layout: doc
title: promises / promise_race
---
# promise_race

### NAME

    promise_race - settle like the first input to settle

### SYNOPSIS

    promise promise_race(promise *list);

### DESCRIPTION

    Returns a promise that follows the first input to settle: it fulfils with
    that value, or rejects with that reason. The other inputs keep running; their
    late settlements no longer affect the result.

    An empty list stays pending forever, which is what "nothing to race" means.

### SEE ALSO

    promise_any(3), promise_timeout(3), promise_all(3)
