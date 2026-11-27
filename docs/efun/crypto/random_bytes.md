---
layout: doc
title: crypto / random_bytes
---
# random_bytes

### NAME

    random_bytes - cryptographically secure random bytes

### SYNOPSIS

    buffer random_bytes(int count);

### DESCRIPTION

    Returns a buffer of `count` bytes from the platform CSPRNG. `count` must be
    between 0 and the maximum buffer size. Unlike `random()`, the result is
    suitable for salts, tokens and keys.

### SEE ALSO

    random(3), pbkdf2(3)
