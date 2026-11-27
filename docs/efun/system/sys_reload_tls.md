---
layout: doc
title: system / sys_reload_tls
---
# sys_reload_tls

### NAME

    sys_reload_tls() - Reload the TLS certificate and key for given port.

### SYNOPSIS

    void sys_reload_tls ( int port_index );

### DESCRIPTION

    Reload the TLS certificate and key for given port index, as specified in config file.

    For example, if you defined external_port_1_tls in the config then you can calling sys_reload_tls(1) to reload
    it. This allows you to update the certificate and key without restarting the server.

    Websocket TLS ports are supported. The renewed pair is loaded and verified before anything live is
    touched, so a broken or mismatched PEM fails the call and the running listener keeps serving the
    previous certificate. After a successful reload, sessions that are already connected stay connected
    on the certificate they handshook with, and every new connection presents the renewed one.

    Note:
      - you have to overwrite the previous cert/key file on disk before calling this function.
      - the caller must run on the main thread and the master object's valid_sys_reload_tls() must allow it.
