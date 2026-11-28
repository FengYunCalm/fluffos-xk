#pragma once

#include <gtest/gtest.h>
#include <gtest/gtest-spi.h>
#include <event2/buffer.h>
#include <event2/bufferevent.h>
#include <event2/bufferevent_ssl.h>
#include <event2/event.h>
#include <unicode/ucnv.h>
#include <algorithm>
#include <atomic>
#include "packages/async/async.h"                 // for check_reqs (backend wakeup drain)
#include "compiler/internal/diagnostic.h"         // T3.2 structured compile diagnostics
#include "compiler/internal/diagnostic_render.h"  // T3.3 rendering
#include <cerrno>
#include <chrono>
#include <cstdlib>
#include <cstring>
#include <cctype>
#include <exception>
#include <fstream>
#include <initializer_list>
#include <limits>
#include <memory>
#include <nlohmann/json.hpp>
#include <sstream>
#include <stdexcept>
#include <string>
#include <string_view>
#include <thread>
#include <unordered_map>
#include <unordered_set>
#include <vector>
#include <filesystem>
#ifndef _WIN32
#include <fcntl.h>
#include <poll.h>
#include <sys/socket.h>
#ifdef __APPLE__
#include <mach-o/dyld.h>
#endif
#endif
#include "base/package_api.h"
#include "base/internal/rc.h"
#include "base/internal/external_port.h"
#include "base/internal/stats.h"
#include "base/internal/stralloc.h"
#include "base/internal/strutils.h"
#include "net/tls.h"
#include "net/websocket.h"

#include "backend.h"
#include "comm.h"
#include "interactive.h"
#include "net/sys_telnet.h"
#include "net/telnet.h"
#include "thirdparty/libtelnet/libtelnet.h"
#include "mainlib.h"
#include "user.h"

#include "compiler/internal/compiler.h"
#include "compiler/internal/lex.h"
#include "compiler/internal/lpc_source_encoding.h"
#include "vm/internal/owner_executor.h"
#include "vm/internal/base/scoped_current_object_as_master.h"
#include "packages/core/call_out.h"
#include "packages/core/dns.h"
#include "packages/core/file.h"
#include "packages/core/heartbeat.h"
#include "packages/core/replace_program.h"
#include "packages/gateway/gateway.h"
#include "packages/sockets/socket_efuns.h"
#include "vm/context.h"
#include "vm/frozen_value.h"
#include "vm/internal/apply.h"
#include "vm/internal/base/apply_cache.h"
#include "vm/internal/base/array.h"
#include "vm/internal/base/mapping.h"
#include "vm/internal/base/object.h"
#include "vm/internal/base/promise.h"
#include "vm/internal/eval_limit.h"
#include "vm/internal/lpc_vm_profile.h"
#include "vm/internal/owner_future_store.h"
#include "vm/internal/owner_scheduler_state.h"
#include "vm/internal/owner_runtime_coordinator.h"
#include "vm/internal/owner_service_registry.h"
#include "vm/internal/otable.h"
#include "vm/internal/simulate.h"
#include "vm/internal/simul_efun.h"
#include "vm/internal/recompile.h"
#include "vm/internal/recompile_layout.h"
#include "vm/object_handle.h"
#include "vm/owner.h"
#include "vm/vm.h"
#include "vm/worker.h"
#include "test_mudlib.h"

extern uint64_t vm_owner_enqueue_test_main_required_message(const char* owner_id,
                                                            const char* task_key);
extern void vm_owner_test_support_reset_budget_yield_observations();
extern uint64_t vm_owner_enqueue_command_frame_restore(object_t* target);
extern bool vm_object_store_test_support_remove_live_object_ref_for_bridge_readiness(
    const char* owner_id, uint64_t object_id);
extern bool vm_call_out_test_support_run_handle(LPC_INT handle);
extern int vm_call_out_test_support_priority(LPC_INT handle);
extern bool vm_async_test_support_dispatch_read_callback(object_t* owner, const char* method,
                                                         const char* payload);

#ifdef PACKAGE_SOCKETS
extern void f_socket_get_option();
#endif

namespace {
#ifdef PACKAGE_SOCKETS
struct SocketPairGuard {
  int first = -1;
  int second = -1;
  ~SocketPairGuard() {
    if (first >= 0) {
      socket_close(first, 0);
    }
    if (second >= 0) {
      socket_close(second, 0);
    }
  }
};
#endif

// 文件清理守卫：析构时删除测试文件（原 4 份逐字节相同局部 FixtureGuard
// 收敛为单一定义）
struct PathCleanupGuard {
  const char* path;
  ~PathCleanupGuard() {
    std::remove(path);
  }
};
// 外部命令恢复守卫：析构时恢复 external_cmd[0]（原 2 份逐字节相同局部
// FixtureGuard 收敛为单一定义）
struct ExternalCommandGuard {
  char* saved_command;
  ~ExternalCommandGuard() {
    external_cmd[0] = saved_command;
  }
};
object_t* load_object_for_test(const char* path);
object_t* clone_object_for_test(const char* path);
void destruct_object_for_test(object_t* object);

[[noreturn]] void throw_recompile_non_lpc_exception_for_test() {
  vm_context_set_current_object(vm_context(), nullptr);
  vm_context_set_current_program(vm_context(), nullptr);
  throw std::runtime_error("injected recompile create exception");
}
}  // namespace
extern bool vm_dns_test_support_dispatch_callback(object_t* owner, const char* method, LPC_INT key);
extern bool vm_socket_test_support_dispatch_callback(object_t* owner, const char* method,
                                                     LPC_INT fd);
extern int external_start(int which, svalue_t* args, svalue_t* arg1, svalue_t* arg2,
                          svalue_t* arg3);
extern bool decode_mud_port_payload_length_for_test(const char* header, size_t header_size,
                                                    size_t* payload_length);
extern int comm_reserve_input_space_for_test(interactive_t* ip, size_t reserve);
extern int comm_append_input_for_test(interactive_t* ip, const unsigned char* data, int len);
extern int replace_interactive(object_t* ob, object_t* obfrom);
extern bool gateway_dispatch_message_for_test(int fd, const char* payload);
extern int gateway_dispatch_buffered_frames_for_test(GatewayMaster* master, int budget);
extern void gateway_set_read_dispatch_pending_for_test(GatewayMaster* master, bool pending);
extern void gateway_service_admitted_receive_tasks_for_test();
extern bool gateway_master_has_buffered_input_for_test(const GatewayMaster* master);

namespace {
struct StringStatsSnapshot {
  uint64_t num_distinct_strings_value;
  uint64_t bytes_distinct_strings_value;
  uint64_t overhead_bytes_value;
  uint64_t allocd_strings_value;
  uint64_t allocd_bytes_value;

  StringStatsSnapshot()
      : num_distinct_strings_value(num_distinct_strings.load(std::memory_order_relaxed)),
        bytes_distinct_strings_value(bytes_distinct_strings.load(std::memory_order_relaxed)),
        overhead_bytes_value(overhead_bytes.load(std::memory_order_relaxed)),
        allocd_strings_value(allocd_strings.load(std::memory_order_relaxed)),
        allocd_bytes_value(allocd_bytes.load(std::memory_order_relaxed)) {}

  ~StringStatsSnapshot() {
    num_distinct_strings.store(num_distinct_strings_value, std::memory_order_relaxed);
    bytes_distinct_strings.store(bytes_distinct_strings_value, std::memory_order_relaxed);
    overhead_bytes.store(overhead_bytes_value, std::memory_order_relaxed);
    allocd_strings.store(allocd_strings_value, std::memory_order_relaxed);
    allocd_bytes.store(allocd_bytes_value, std::memory_order_relaxed);
  }
};

OwnerFutureRecord owner_future_store_test_record(uint64_t future_id, uint64_t target_task_id) {
  OwnerFutureRecord record;
  record.future_id = future_id;
  record.target_task_id = target_task_id;
  record.state = OwnerFutureState::kPending;
  return record;
}
}  // namespace

namespace {
void test_set_env(const char* name, const char* value) {
#ifdef _WIN32
  (void)_putenv_s(name, value);
#else
  (void)setenv(name, value, 1);
#endif
}

void test_unset_env(const char* name) {
#ifdef _WIN32
  (void)_putenv_s(name, "");
#else
  (void)unsetenv(name);
#endif
}

}  // namespace

// Test fixture class
namespace {
/* LPC mappings returned by the owner/gateway introspection helpers are
 * refcounted allocations the caller owns. A test that holds one across
 * assertions leaks it as soon as one fails and returns early (LSan sees it at
 * exit), so tests wrap them in this guard instead of a trailing
 * free_mapping(). */
class ScopedLpcMapping {
 public:
  explicit ScopedLpcMapping(mapping_t* map) : map_(map) {}
  ~ScopedLpcMapping() {
    if (map_) {
      free_mapping(map_);
    }
  }
  ScopedLpcMapping(const ScopedLpcMapping&) = delete;
  ScopedLpcMapping& operator=(const ScopedLpcMapping&) = delete;
  mapping_t* get() const {
    return map_;
  }

 private:
  mapping_t* map_;
};
}  // namespace

namespace {
// Status and contract assertions read one number or one string out of a
// mapping. These live here so a test file does not carry its own copy; the
// tests call them by name, exactly as they called their local lambdas.
inline long mapping_number(mapping_t* map, const char* key) {
  auto* value = find_string_in_mapping(map, key);
  EXPECT_NE(value, nullptr) << key;
  EXPECT_EQ(value ? value->type : T_INVALID, T_NUMBER) << key;
  return value && value->type == T_NUMBER ? value->u.number : 0;
}

inline const char* mapping_string(mapping_t* map, const char* key) {
  auto* value = find_string_in_mapping(map, key);
  EXPECT_NE(value, nullptr) << key;
  EXPECT_EQ(value ? value->type : T_INVALID, T_STRING) << key;
  return value && value->type == T_STRING ? value->u.string : "";
}
}  // namespace

class DriverTest : public ::testing::Test {
 public:
#ifdef PACKAGE_ASYNC
  static void TearDownTestSuite() {
    complete_all_asyncio();
    stop_async_workers();
  }
#endif

  static void SetUpTestSuite() {
    std::string mudlib;
    try {
      mudlib = fluffos_test_mudlib::root_string();
    } catch (const std::exception& error) {
      FAIL() << "invalid FLUFFOS_TEST_MUDLIB: " << error.what();
      return;
    }
    ASSERT_EQ(0, fluffos_test_mudlib::change_directory(mudlib))
        << "failed to chdir to " << mudlib << ": " << strerror(errno);
    // Initialize libevent, This should be done before executing LPC.
    auto* base = init_main("etc/config.test");
    vm_start();
  }

 protected:
  void SetUp() override {
    clear_state();
  }

  void TearDown() override {
    vm_worker_stop();
    vm_owner_thread_stop();
    clear_state();
  }
};

namespace {
class SourceText {
 public:
  explicit SourceText(std::string text) : text_(normalize(std::move(text))) {}

  bool empty() const {
    return text_.empty();
  }
  size_t size() const {
    return text_.size();
  }
  char operator[](size_t position) const {
    return text_[position];
  }

  size_t find(std::string_view needle, size_t position = 0) const {
    return text_.find(normalize(std::string(needle)), position);
  }

  size_t find(char needle, size_t position = 0) const {
    return text_.find(needle == '\n' ? kSeparator : needle, position);
  }

  size_t rfind(std::string_view needle, size_t position = std::string::npos) const {
    return text_.rfind(normalize(std::string(needle)), position);
  }

  size_t rfind(char needle, size_t position = std::string::npos) const {
    return text_.rfind(needle == '\n' ? kSeparator : needle, position);
  }

  SourceText substr(size_t position = 0, size_t count = std::string::npos) const {
    return SourceText(text_.substr(position, count), NormalizedText{});
  }

 private:
  struct NormalizedText {};
  static constexpr char kSeparator = '\x1f';

  SourceText(std::string normalized, NormalizedText) : text_(std::move(normalized)) {}

  static std::string normalize(std::string input) {
    std::string output;
    output.reserve(input.size());
    bool have_token = false;
    for (size_t i = 0; i < input.size();) {
      const unsigned char current = static_cast<unsigned char>(input[i]);
      if (std::isspace(current)) {
        i++;
        continue;
      }
      if (input[i] == '/' && i + 1 < input.size() && input[i + 1] == '/') {
        if (have_token) {
          output.push_back(kSeparator);
        }
        have_token = true;
        const size_t token_start = i;
        i += 2;
        while (i < input.size() && input[i] != '\n') {
          i++;
        }
        output.append(input, token_start, i - token_start);
        continue;
      }
      if (input[i] == '/' && i + 1 < input.size() && input[i + 1] == '*') {
        if (have_token) {
          output.push_back(kSeparator);
        }
        have_token = true;
        const size_t token_start = i;
        i += 2;
        while (i + 1 < input.size() && !(input[i] == '*' && input[i + 1] == '/')) {
          i++;
        }
        i = std::min(i + 2, input.size());
        output.append(input, token_start, i - token_start);
        continue;
      }

      if (have_token) {
        output.push_back(kSeparator);
      }
      have_token = true;
      const size_t token_start = i;
      if (input[i] == '"' || input[i] == '\'') {
        const char quote = input[i++];
        while (i < input.size()) {
          if (input[i] == '\\') {
            i = std::min(i + 2, input.size());
          } else if (input[i++] == quote) {
            break;
          }
        }
      } else if ((std::isalpha(current) || input[i] == '_')) {
        i++;
        while (i < input.size()) {
          const unsigned char character = static_cast<unsigned char>(input[i]);
          if (!std::isalnum(character) && input[i] != '_') {
            break;
          }
          i++;
        }
      } else if (std::isdigit(current)) {
        i++;
        while (i < input.size()) {
          const unsigned char character = static_cast<unsigned char>(input[i]);
          if (!std::isalnum(character) && input[i] != '\'' && input[i] != '.') {
            break;
          }
          i++;
        }
      } else {
        i++;
      }
      output.append(input, token_start, i - token_start);
    }
    return output;
  }

  std::string text_;
};

SourceText read_source_file_for_test(const char* path) {
  std::ifstream file(path);
  EXPECT_TRUE(file.is_open()) << "failed to open source file: " << path;
  std::ostringstream contents;
  contents << file.rdbuf();
  return SourceText(contents.str());
}

/* The status and contract mappings live in owner_status.cc; a white-box test
 * that scans for them reads both files as one text. owner_status.cc comes first
 * so the boundary markers these tests use to bound a function body keep their
 * original order: several tests end a body at a marker that still lives in
 * owner.cc. */
SourceText read_owner_source_with_status_for_test() {
  std::ifstream owner("../src/vm/internal/owner.cc");
  std::ifstream status("../src/vm/internal/owner_status.cc");
  EXPECT_TRUE(owner.is_open()) << "failed to open ../src/vm/internal/owner.cc";
  EXPECT_TRUE(status.is_open()) << "failed to open ../src/vm/internal/owner_status.cc";
  std::ostringstream contents;
  contents << status.rdbuf() << owner.rdbuf();
  return SourceText(contents.str());
}

/* The gateway session source is split across three translation units; a
 * white-box test that scans for a session, watch or room-batch body reads all
 * three as one text, followed by the shared header that carries the tuning
 * constants. The source files come first so a marker that bounds a body matches
 * the definition rather than the header's declaration of it. */
SourceText read_gateway_source_for_test() {
  std::ifstream header("../src/packages/gateway/gateway_session_internal.h");
  std::ifstream session("../src/packages/gateway/gateway_session.cc");
  std::ifstream watch("../src/packages/gateway/gateway_future_watch.cc");
  std::ifstream room("../src/packages/gateway/gateway_room_batch.cc");
  EXPECT_TRUE(header.is_open()) << "failed to open gateway_session_internal.h";
  EXPECT_TRUE(session.is_open()) << "failed to open gateway_session.cc";
  EXPECT_TRUE(watch.is_open()) << "failed to open gateway_future_watch.cc";
  EXPECT_TRUE(room.is_open()) << "failed to open gateway_room_batch.cc";
  std::ostringstream contents;
  contents << session.rdbuf() << watch.rdbuf() << room.rdbuf() << header.rdbuf();
  return SourceText(contents.str());
}

object_t* load_object_for_test(const char* path) {
  error_context_t econ{};
  object_t* object = nullptr;
  ScopedCurrentObjectAsMaster master_scope(ScopedCurrentObjectAsMaster::conditional_t{});
  save_context(&econ);
  try {
    object = load_object(path, 1);
    pop_context(&econ);
  } catch (...) {
    restore_context(&econ);
    ADD_FAILURE() << "load_object failed for " << path;
  }
  return object;
}

object_t* clone_object_for_test(const char* path) {
  error_context_t econ{};
  object_t* object = nullptr;
  ScopedCurrentObjectAsMaster master_scope(ScopedCurrentObjectAsMaster::conditional_t{});
  save_context(&econ);
  try {
    object = clone_object(path, 0);
    pop_context(&econ);
  } catch (...) {
    restore_context(&econ);
    ADD_FAILURE() << "clone_object failed for " << path;
  }
  return object;
}

void destruct_object_for_test(object_t* object) {
  if (object == nullptr || (object->flags & O_DESTRUCTED)) {
    return;
  }
  error_context_t econ{};
  ScopedCurrentObjectAsMaster master_scope(ScopedCurrentObjectAsMaster::conditional_t{});
  save_context(&econ);
  try {
    destruct_object(object);
    pop_context(&econ);
  } catch (...) {
    restore_context(&econ);
    ADD_FAILURE() << "destruct_object failed for " << object->obname;
  }
}
}  // namespace

#ifdef PACKAGE_ASYNC
namespace {
// Drains every pending async callback for one mudlib helper object and checks
// that the callback bookkeeping returns to its starting state.
void verify_async_callback_drain(const char* method, LPC_INT expected_callbacks) {
  auto* object = load_object_for_test("single/tests/efuns/async_nested_callbacks");
  ASSERT_NE(object, nullptr);
  struct DrainGuard {
    object_t* object;
    ~DrainGuard() {
      complete_all_asyncio();
      destruct_object_for_test(object);
    }
  } guard{object};
  const auto refs_before = object->ref;
  auto* stack_before = sp;
  ASSERT_NE(safe_apply(method, object, 0, ORIGIN_DRIVER), nullptr);
  vm_apply_return_clear();

  // This is the shutdown drain, not a single callback pass: callbacks enqueue
  // more real file work, including after an earlier callback throws.
  complete_all_asyncio();
  EXPECT_EQ(sp, stack_before);
  EXPECT_EQ(object->ref, refs_before);
#ifdef DEBUGMALLOC_EXTENSIONS
  EXPECT_EQ(object->owner_runtime_refs, 0u);
#endif
  EXPECT_EQ(vm_owner_main_queue_total_depth(), 0u);
  auto* result = safe_apply("query_result", object, 0, ORIGIN_DRIVER);
  ASSERT_NE(result, nullptr);
  ASSERT_EQ(result->type, T_ARRAY);
  ASSERT_EQ(result->u.arr->size, 3);
  EXPECT_EQ(result->u.arr->item[0].u.number, expected_callbacks);
  EXPECT_EQ(result->u.arr->item[1].u.number, 1);
#if defined(DEBUGMALLOC) && defined(DEBUGMALLOC_EXTENSIONS)
  EXPECT_EQ(result->u.arr->item[2].u.number, expected_callbacks);
#endif
  vm_apply_return_clear();
  result = safe_apply("verify_cleanup", object, 0, ORIGIN_DRIVER);
  ASSERT_NE(result, nullptr);
  ASSERT_EQ(result->type, T_NUMBER);
  EXPECT_EQ(result->u.number, 1);
  vm_apply_return_clear();
}
}  // namespace
#endif
