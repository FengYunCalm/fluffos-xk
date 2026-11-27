---
layout: doc
title: crypto / base64_encode
---
# base64_encode

### NAME

    base64_encode - encode bytes as base64

### SYNOPSIS

    string base64_encode(string | buffer data);

### DESCRIPTION

    Encodes the raw bytes of a string or a buffer with the standard base64
    alphabet (RFC 4648) including `=` padding. The result is ASCII and can be
    embedded in text protocols.

### SEE ALSO

    base64_decode(3)
