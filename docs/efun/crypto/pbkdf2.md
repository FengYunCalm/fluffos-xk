---
layout: doc
title: crypto / pbkdf2
---
# pbkdf2

### NAME

    pbkdf2 - derive a key from a password

### SYNOPSIS

    string pbkdf2(string password, string salt, int iterations, int key_length,
                  string algorithm);

### DESCRIPTION

    Derives `key_length` bytes (1..1024) from `password` and `salt` with
    PBKDF2-HMAC using `algorithm` (e.g. `"sha256"`) and returns them as a
    lowercase hexadecimal string.

    `iterations` must be positive. Store the salt and the iteration count with
    the derived key, and compare derived keys with `crypto_equal()`.

### EXAMPLE

```c
string salt = sprintf("%@64x", random_bytes(16));
string stored = pbkdf2(password, salt, 600000, 32, "sha256");
```

### SEE ALSO

    hmac(3), crypto_equal(3), random_bytes(3)
