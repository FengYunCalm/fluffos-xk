#include "base/std.h"

#include <event2/buffer.h>
#include <event2/event.h>
#include <event2/util.h>

#include <libwebsockets.h>

#include "net/ws_common.h"
#include "comm.h"
#include "interactive.h"

void ws_common_protocol_init(struct lws* wsi) {
  lwsl_info("LWS_CALLBACK_PROTOCOL_INIT\n");
  // freed automatically when the context is destroyed.
  auto* vhd = reinterpret_cast<ws_per_vhost_data*>(lws_protocol_vh_priv_zalloc(
      lws_get_vhost(wsi), lws_get_protocol(wsi), sizeof(struct ws_per_vhost_data)));
  vhd->context = lws_get_context(wsi);
  vhd->protocol = lws_get_protocol(wsi);
  vhd->vhost = lws_get_vhost(wsi);
}

int ws_common_flush_pending(struct lws* wsi, WebSocketSession* pss, bool hold_partial_utf8) {
  lwsl_info("LWS_CALLBACK_SERVER_WRITEABLE\n");

  static unsigned char buf[LWS_PRE + 2048];
  auto numbytes = evbuffer_copyout(pss->buffer, &buf[LWS_PRE], sizeof(buf) - LWS_PRE);
  if (numbytes > 0) {
    // Hold back a trailing incomplete UTF-8 sequence so a codepoint is never
    // split across ws messages. evbuffer_copyout() does not drain, so the
    // held-back bytes stay at the front of pss->buffer and go out with the next
    // write. During a close-after-flush drain the user is gone, so no future
    // bytes can complete a partial codepoint; send what remains.
    if (hold_partial_utf8 && pss->user) {
      auto truncated = static_cast<ev_ssize_t>(u8_truncate(&buf[LWS_PRE], numbytes));
      if (truncated == 0) {
        // Only an incomplete codepoint is buffered; keep a writeable callback
        // requested until the rest of it arrives.
        return 0;
      }
      numbytes = truncated;
    }
#ifdef DEBUG
    if (!u8_validate(&buf[LWS_PRE], numbytes)) {
      char buf1[sizeof(buf) + 1] = {};
      strncpy(buf1, reinterpret_cast<const char*>(&buf[LWS_PRE]), numbytes);
      debug_message("Illegal UTF8 Websocket output string: %s.", buf1);
    }
#endif
    // TODO: we could use LWS_WRITE_TEXT, however it is much safer to use binary
    // mode: let the client deal with any encoding question.
    auto written = lws_write(wsi, buf + LWS_PRE, numbytes, LWS_WRITE_BINARY);
    // A short return means the connection failed. On success lws consumed the
    // whole payload (partials are buffered and flushed internally), and the
    // return can EXCEED numbytes on TLS -- never use it as a drain count.
    if (written < static_cast<int>(numbytes)) {
      lwsl_warn("ERROR %d writing to ws socket.\n", written);
      return -1;
    }
    evbuffer_drain(pss->buffer, numbytes);
    if (pss->user) {
      comm_update_output_accounting(pss->user, pss->buffer);
    }
    // May have more text to write.
    if (evbuffer_get_length(pss->buffer) > 0) {
      lws_callback_on_writable(wsi);
    }
  }

  if (websocket_maybe_close_after_flush(wsi, pss)) {
    return -1;
  }
  return 0;
}

void ws_common_send(struct lws* wsi, const char* data, size_t len) {
  auto* pss = reinterpret_cast<WebSocketSession*>(lws_wsi_user(wsi));
  DEBUG_CHECK(pss == nullptr, "no session data!");
  auto* user = pss->user;
  comm_output_enter(user);

  if (user && comm_queue_output(user, pss->buffer, data, len)) {
    lws_callback_on_writable(wsi);
  }
  comm_output_leave(user);
}
