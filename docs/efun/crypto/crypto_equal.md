---
layout: doc
title: crypto / crypto_equal
---
# crypto_equal

### NAME

    crypto_equal - compare two byte sequences in constant time

### SYNOPSIS

    int crypto_equal(string | buffer a, string | buffer b);

### DESCRIPTION

    Returns 1 when the inputs are equal and 0 otherwise. The comparison takes
    the same time for equal-length inputs regardless of where they differ, so it
    is safe for secrets (password hashes, MACs, tokens). A length mismatch is
    reported as 0 without comparing the contents.

    Either argument may be a string or a buffer; the bytes are compared, so a
    buffer holding an embedded NUL compares against the same bytes in a buffer.

### SEE ALSO

    hmac(3), pbkdf2(3)
