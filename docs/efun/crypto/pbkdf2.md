---
layout: doc
title: crypto / pbkdf2
---
# pbkdf2

### NAME

    pbkdf2 - derive a key from a password

### SYNOPSIS

    string pbkdf2(string | buffer password, string | buffer salt, int iterations,
                  int key_length, string algorithm);

### DESCRIPTION

    Derives `key_length` bytes (1..1024) from `password` and `salt` with
    PBKDF2-HMAC using `algorithm` (e.g. `"sha256"`) and returns them as a
    lowercase hexadecimal string.

    `password` and `salt` accept a string or a buffer, so a salt from
    `random_bytes()` can be passed straight through.

    `iterations` must be between 1 and 10000000. The whole range is allowed
    because the cost is linear: the upper bound stops a single call from
    freezing the driver for an unbounded time. Store the salt and the iteration
    count with the derived key, and compare derived keys with `crypto_equal()`.

### EXAMPLE

```c
buffer salt = random_bytes(16);
string stored = pbkdf2(password, salt, 600000, 32, "sha256");
```

### SEE ALSO

    hmac(3), crypto_equal(3), random_bytes(3)
