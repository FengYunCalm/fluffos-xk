---
layout: doc
title: crypto / hmac
---
# hmac

### NAME

    hmac - keyed-hash message authentication code

### SYNOPSIS

    string hmac(string algorithm, string | buffer key, string | buffer data);

### DESCRIPTION

    Returns the HMAC of `data` under `key` with `algorithm` (any digest name
    `hash()` accepts, e.g. `"sha256"`), as a lowercase hexadecimal string.

    `key` and `data` accept a string or a buffer. A buffer carries the raw bytes
    exactly, including embedded NUL, which a string cannot hold; use one when the
    key comes from `random_bytes()`.

    A message that does not authenticate must not be acted on: compare the
    result with `crypto_equal()` rather than `==` when the value is secret.

### EXAMPLE

```c
string mac = hmac("sha256", shared_secret, body);
if (!crypto_equal(mac, received_mac)) {
  error("bad signature\n");
}
```

### SEE ALSO

    hash(3), pbkdf2(3), crypto_equal(3)
