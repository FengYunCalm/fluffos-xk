---
layout: doc
title: master / inherit_program
---
# inherit_program

### NAME

    inherit_program - observe or refuse an inheritance edge

### SYNOPSIS

    int inherit_program(string file, string inherited);

### DESCRIPTION

    Called by the compiler for every `inherit` statement, after the inherited
    program has been loaded and before its variables and functions are copied
    into the inheriting program.

    `file` is the file that contains the `inherit` statement; `inherited` is the
    path spelled there, before any normalization.

    Return 0 to refuse the edge: the compile fails with
    `inherit_program() rejected inheriting <path>`, and no partial program is
    created. Any other return value allows it.

    The apply is optional. When the master does not define it the compiler skips
    it silently, so existing mudlibs behave exactly as before.

    This is a tracking and vetoing hook, not a permission check: file access is
    still decided by `valid_read()` / `valid_write()`, and the path keeps its
    source spelling here for the same reason.

### EXAMPLE

```c
private mapping allowed = ([ "/std/room": 1, "/std/object": 1 ]);

int inherit_program(string file, string inherited) {
  // Only a whitelisted base may be inherited by files under /secure/.
  if (strsrch(file, "/secure/") == 0 && !allowed[inherited]) {
    return 0;
  }
  return 1;
}
```

### SEE ALSO

    include_file(4), valid_read(4)
