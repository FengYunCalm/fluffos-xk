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
    decoded bytes may include NUL, which an LPC string cannot hold. Input whose
    length is not a multiple of four, or that contains characters outside the
    alphabet, raises an error.

### SEE ALSO

    base64_encode(3)
