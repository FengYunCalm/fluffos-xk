---
layout: doc
title: crypto / base64_decode
---
# base64_decode

### NAME

    base64_decode - decode base64 into bytes

### SYNOPSIS

    buffer base64_decode(string data);

### DESCRIPTION

    Decodes a padded base64 string (RFC 4648). The result is a buffer because
    decoded bytes may include NUL, which an LPC string cannot hold.

    The input is validated before decoding: its length must be a multiple of
    four, every character before the padding must be in the base64 alphabet, and
    `=` may appear only as the last one or two characters. Whitespace, embedded
    `=` and any other character outside the alphabet raise an error instead of
    being skipped.

### SEE ALSO

    base64_encode(3)
