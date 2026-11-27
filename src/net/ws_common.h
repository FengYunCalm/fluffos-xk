#ifndef NET_WS_COMMON_H
#define NET_WS_COMMON_H

#include <libwebsockets.h>

#include "net/websocket.h"

// Shared plumbing for the websocket protocols (RFC 6455 ASCII and telnet).
//
// Each protocol keeps its own lws callback because the receive path and the
// transport setup differ, but the per-vhost bookkeeping, the writeable flush and
// the send queue are identical and live here.

// Per-vhost private data; lws owns the storage and frees it with the context.
struct ws_per_vhost_data {
  struct lws_context* context;
  struct lws_vhost* vhost;
  const struct lws_protocols* protocol;

  WebSocketSession* pss_list; /* linked-list of live pss */
};

// LWS_CALLBACK_PROTOCOL_INIT for one protocol.
void ws_common_protocol_init(struct lws* wsi);

// LWS_CALLBACK_SERVER_WRITEABLE: flush what the application buffer holds.
// `hold_partial_utf8` keeps a trailing incomplete UTF-8 sequence for the next
// write (the ASCII protocol never splits a codepoint across messages).
// Returns -1 when the connection must be closed.
int ws_common_flush_pending(struct lws* wsi, WebSocketSession* pss, bool hold_partial_utf8);

// Queue `len` bytes for the session and ask lws to flush them.
void ws_common_send(struct lws* wsi, const char* data, size_t len);

#endif /* NET_WS_COMMON_H */
