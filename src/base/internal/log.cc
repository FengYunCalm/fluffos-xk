#include "log.h"

#include <cstdarg>
#include <cstdio>
#include <cstring>
#include <cerrno>
#include <deque>
#include <memory>
#include <mutex>
#include <string>
#include <vector>

#include "rc.h"  // for CONFIG_*

#include "fmt/format.h"

#define E(x) {#x, DBG_##x}

const debug_t levels[] = {E(call_out), E(d_flag),        E(connections),   E(mapping),
                          E(sockets),  E(comp_func_tab), E(LPC),           E(LPC_line),
                          E(event),    E(dns),           E(file),          E(add_action),
                          E(telnet),   E(websocket),     E(external_start)};

const int sizeof_levels = (sizeof(levels) / sizeof(levels[0]));

namespace {
// Owner workers log concurrently with the main thread, so the log file handle
// and the pre-open backlog need one lock.
std::mutex debug_log_mutex;
FILE* debug_message_fp = nullptr;
std::deque<std::unique_ptr<std::vector<char>>> pending_messages;

// Caller holds debug_log_mutex.
void write_debug_message_locked(const char* text) {
  fputs(text, stdout);
  fflush(stdout);

  if (debug_message_fp) {
    fputs(text, debug_message_fp);
    fflush(debug_message_fp);
  } else {
    auto buffered = std::make_unique<std::vector<char>>(strlen(text) + 1);
    memcpy(buffered->data(), text, buffered->size());
    pending_messages.emplace_back(std::move(buffered));
  }
}
}  // namespace

void reset_debug_message_fp() {
  static char deb_buf[1024];
  char* deb = deb_buf;

  if (CONFIG_STR(__LOG_DIR__) == nullptr) {
    return;
  }

  auto* dlf = CONFIG_STR(__DEBUG_LOG_FILE__);
  if (dlf && strlen(dlf)) {
    snprintf(deb, 1023, "%s/%s", CONFIG_STR(__LOG_DIR__), dlf);
  } else {
    snprintf(deb, 1023, "%s/debug.log", CONFIG_STR(__LOG_DIR__));
  }
  deb[1023] = 0;
  while (*deb == '/') {
    deb++;
  }

  std::string notice;
  {
    std::lock_guard<std::mutex> lock(debug_log_mutex);
    auto* new_location = fopen(deb, "w");
    if (!new_location) {
      notice = fmt::format("Unable to open log file: \"{}\", error: \"{}\"\n", deb,
                           strerror(errno));
    } else {
      if (debug_message_fp) {
        fclose(debug_message_fp);
      }
      debug_message_fp = new_location;
      notice = fmt::format("New Debug log location: \"{}\"\n", deb);
      write_debug_message_locked(notice.c_str());
      for (auto& msg : pending_messages) {
        fputs(msg->data(), debug_message_fp);
      }
      pending_messages.clear();
      pending_messages.shrink_to_fit();
      return;
    }
  }

  debug_message("%s", notice.c_str());
}

void debug_message(const char* fmt, ...) {
  va_list args1, args2;
  va_start(args1, fmt);
  va_copy(args2, args1);

  auto length = vsnprintf(nullptr, 0, fmt, args1);
  va_end(args1);
  if (length < 0) {
    length = 0;
  }

  std::vector<char> result(static_cast<size_t>(length) + 1);
  vsnprintf(result.data(), result.size(), fmt, args2);
  va_end(args2);

  std::lock_guard<std::mutex> lock(debug_log_mutex);
  write_debug_message_locked(result.data());
}

unsigned int debug_level = 0;

#define NELEM(x) (sizeof(x) / sizeof((x)[0]))

void debug_level_set(const char* level) {
  unsigned int i;

  for (i = 0; i < NELEM(levels); i++) {
    if (strcmp(level, levels[i].name) == 0) {
      debug_level |= levels[i].bit;
      return;
    }
  }
}

void debug_level_clear(const char* level) {
  unsigned int i;

  for (i = 0; i < NELEM(levels); i++) {
    if (strcmp(level, levels[i].name) == 0) {
      debug_level &= ~levels[i].bit;
      return;
    }
  }
}
