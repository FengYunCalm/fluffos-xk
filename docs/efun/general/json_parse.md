---
layout: doc
title: general / json_parse
---
# json_parse

### NAME

    json_parse - decode a JSON document in the driver

### SYNOPSIS

    mixed json_parse(string text);

### DESCRIPTION

    Decodes `text` with the driver's native JSON parser. This is the fast path
    for large documents; the effect is the same as reading the text with
    `read_json()`, including its limits:

    - nesting deeper than the driver's JSON depth limit is rejected;
    - containers larger than `__MAX_ARRAY_SIZE__` / `__MAX_MAPPING_SIZE__` are
      rejected;
    - a string with an embedded NUL is rejected (an LPC string cannot hold one).

    Scalars map the way the native decoder has always mapped them: a JSON number
    without a fraction is an int, one with a fraction is a float, `true` is 1,
    `false` and `null` are 0. `std/json.c` is the layer that additionally
    distinguishes `null` as `undefined`.

### SEE ALSO

    json_stringify(3), read_json(3), write_json(3)
