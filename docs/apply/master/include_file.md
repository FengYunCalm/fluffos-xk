---
layout: doc
title: master / include_file
---
# include_file

### NAME

    include_file - observe every included file

### SYNOPSIS

    void include_file(string file, string included);

### DESCRIPTION

    Called by the compiler whenever a `#include` resolves to a file, before the
    included text is read. `file` is the file that contains the `#include`;
    `included` is the resolved path, spelled as the include wrote it.

    The apply is for dependency tracking (build graphs, hot-reload sets, release
    manifests). Its return value is ignored: includes cannot be refused here.
    File access stays with `valid_read()`.

    The apply is optional. When the master does not define it the compiler skips
    it silently, so existing mudlibs behave exactly as before.

### EXAMPLE

```c
private mapping deps = ([:0]);
private string current;

void include_file(string file, string included) {
  deps[included] = 1;
  // Record which file pulled it in, for a rebuild graph.
  if (file != current) {
    current = file;
  }
}
```

### SEE ALSO

    inherit_program(4), valid_read(4)
