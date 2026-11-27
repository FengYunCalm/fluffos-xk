#include "base/std.h"

#include <event2/buffer.h>
#include <event2/event.h>
#include <event2/util.h>
#include <event2/listener.h>

#include <libwebsockets.h>
#include <cstdlib>

#include "net/ws_telnet.h"
#include "comm.h"
#include "interactive.h"
#include "net/telnet.h"
#include "net/ws_common.h"
#include "net/websocket.h"

void on_user_websocket_telnet_received(interactive_t* ip, const char* data, size_t len);

namespace {
void setup_telnet(interactive_t* ip) {
  ip->telnet = net_telnet_init(ip);
  send_initial_telnet_negotiations(ip);
}
}  // namespace

int ws_telnet_callback(struct lws* wsi, enum lws_callback_reasons reason, void* user, void* in,
                       size_t len) {
  auto* pss = reinterpret_cast<WebSocketSession*>(user);

  switch (reason) {
    case LWS_CALLBACK_PROTOCOL_INIT:
      ws_common_protocol_init(wsi);
      break;
    case LWS_CALLBACK_PROTOCOL_DESTROY:
      lwsl_info("LWS_CALLBACK_PROTOCOL_DESTROY\n");
      break;
    case LWS_CALLBACK_ESTABLISHED:
      if (!websocket_establish_session(wsi, pss, setup_telnet)) {
        return -1;
      }
      break;
    case LWS_CALLBACK_CLOSED: {
      lwsl_info("LWS_CALLBACK_CLOSED: wsi %p\n", wsi);
      websocket_session_teardown(wsi, &pss->user, &pss->buffer);
      break;
    }
    case LWS_CALLBACK_SERVER_WRITEABLE:
      // The telnet stream owns its byte framing, so incomplete UTF-8 is fine.
      return ws_common_flush_pending(wsi, pss, false);
    case LWS_CALLBACK_RECEIVE: {
      lwsl_info(
          "LWS_CALLBACK_RECEIVE: %4d (rpp %5d, first %d, "
          "last %d, bin %d, len %zd)\n",
          (int)len, (int)lws_remaining_packet_payload(wsi), lws_is_first_fragment(wsi),
          lws_is_final_fragment(wsi), lws_frame_is_binary(wsi), len);

      if (len <= 0) {
        break;
      }
      auto* ip = pss->user;
      if (!ip) {
        // A driver-initiated close is draining the application buffer; ignore
        // late input instead of aborting the drain.
        break;
      }
      on_user_websocket_telnet_received(ip, (const char*)in, len);
      break;
    }
    default:
      lwsl_info("Unknown callback: %d, \n", reason);
      break;
  }

  return 0;
}

void ws_telnet_send(struct lws* wsi, const char* data, size_t len) {
  DEBUG_CHECK(lws_get_protocol(wsi)->id != PROTOCOL_WS_TELNET, "wrong protocol!");
  ws_common_send(wsi, data, len);
}
