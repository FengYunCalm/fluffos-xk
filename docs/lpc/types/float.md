---
layout: doc
title: types / float
---
# float

MudOS LPC now provides support for the floating point type. Declare
variables like this:

    float pi;

In general the same operations are supported for floats as are for integers.
Floating point constants may contain decimal points e.g.

    pi = 3.14159265;

The LPC float type is based on the single precision floating point type
provided by C. On most machines this will give about seven (7) digits
of precision (in base 10).

## Truncation into an int

A value the compiler knows is a float is truncated -- fractional part
discarded -- when it lands in an `int` slot: an assignment, an
initializer, an `op=` such as `x *= 0.85`, or a `return` from an `int`
function. The coercion is deliberate; the compiler warns about it because
it is easy to write by accident:

```c
int b = 2.75;          // warning: Float value truncated to int
int x = 1000;
x *= 0.85;             // warning -- x becomes 0, not 850
int ok = to_int(2.75); // explicit conversion: no warning
int i = 2.0;           // nothing is lost: no warning
```

The warning only fires when the value is statically a float, so a `mixed`
value, a `call_other()` result or a mapping/array element stays quiet.
`#pragma no_warnings` silences it.
