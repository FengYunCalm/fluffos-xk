---
layout: doc
title: promises / promise_any
---
# promise_any

### NAME

    promise_any - settle with the first fulfilment

### SYNOPSIS

    promise promise_any(promise *list);

### DESCRIPTION

    Returns a promise that fulfils with the value of the first input to fulfil.
    When every input has been rejected, the result rejects with an array holding
    the rejection reasons in input order.

    An empty list rejects immediately with an empty array.

### SEE ALSO

    promise_race(3), promise_all(3), promise_all_settled(3)
