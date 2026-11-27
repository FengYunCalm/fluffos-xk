---
layout: doc
title: general / json_stringify
---
# json_stringify

### NAME

    json_stringify - encode a value as JSON in the driver

### SYNOPSIS

    string json_stringify(mixed value);

### DESCRIPTION

    Encodes `value` with the driver's native JSON writer, the same encoder
    `json_encode_frozen()` uses: floats are written as the shortest decimal that
    parses back to the same value, non-finite floats become `null`, and strings
    are escaped.

    A value the encoder cannot represent -- an object, a function pointer, or a
    value nested deeper than the JSON depth limit -- raises an error instead of
    being written as something else.

### SEE ALSO

    json_parse(3), json_encode_frozen(3), read_json(3)
