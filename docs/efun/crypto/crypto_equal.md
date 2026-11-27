---
layout: doc
title: crypto / crypto_equal
---
# crypto_equal

### NAME

    crypto_equal - compare two strings in constant time

### SYNOPSIS

    int crypto_equal(string a, string b);

### DESCRIPTION

    Returns 1 when the strings are equal and 0 otherwise. The comparison takes
    the same time for equal-length inputs regardless of where they differ, so it
    is safe for secrets (password hashes, MACs, tokens). A length mismatch is
    reported as 0 without comparing the contents.

### SEE ALSO

    hmac(3), pbkdf2(3)
