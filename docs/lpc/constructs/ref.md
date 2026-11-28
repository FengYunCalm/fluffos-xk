---
layout: doc
title: constructs / ref
---
# ref (pass by reference)

LPC passes arguments by value: changing a parameter inside a function does not
touch the caller's variable. A `ref` parameter is bound to the caller's variable
instead, so the callee writes through it. `&` is accepted everywhere `ref` is,
and both spellings behave identically.

Declare the parameter with `ref` (or `&`) after its type:

```c
void increment(int ref value) {
  value++;
}

void append_item(mixed ref *arr, mixed item) {
  arr += ({ item });
}
```

Mark the argument at the call site. Passing by reference is explicit on both
sides on purpose:

```c
int x = 10;
increment(ref x);   // x is now 11
increment(& x);     // x is now 12

mixed *items = ({ "a", "b" });
append_item(& items, "c");   // items is now ({ "a", "b", "c" })
```

`ref` and `&` also work in a `foreach` declaration, which lets a loop write into
the container it walks:

```c
int *nums = ({ 1, 2, 3 });
foreach (int & n in nums) {
  n *= 2;
}
// nums is now ({ 2, 4, 6 })
```

Restrictions:

- `ref` and `&` are only valid in a parameter declaration, a call argument and a
  `foreach` declaration.
- The argument must be an lvalue, so `increment(& x + 1)` is an error.
- A range lvalue cannot be passed by reference.
- A string element cannot be passed by reference for writing: strings are
  immutable, and the driver rewrites them through the variable instead.

## See also

`function` — declarations, prototypes and function pointers
