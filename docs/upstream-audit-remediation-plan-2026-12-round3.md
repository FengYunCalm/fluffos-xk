# FluffOS_XK 2026-12 第三轮最终收口执行方案（v9：全部 14 个原子单元一镜到底）

> 状态：**待批准**（2026-11-27，2026-12 路线最终收口执行方案 v9，面向独立新会话一镜到底实施）
> **对应审计台账与技术裁决：** [`docs/upstream-audit-findings-2026-12-round3.md`](upstream-audit-findings-2026-12-round3.md)
> **历史参照（只读）：** [`docs/upstream-audit-remediation-plan-2026-12.md`](upstream-audit-remediation-plan-2026-12.md)、[`docs/upstream-audit-remediation-plan-2026-12-round2.md`](upstream-audit-remediation-plan-2026-12-round2.md)
> **起点基线：** `main` / `origin/main` 含 `7493c17c`（已完成首轮 21/47 + 第二轮 23 次提交）及本轮两份文档提交
> **上游只读旁仓：** `/home/mechrevo/projects/fluffos`（仅允许 `git show` 只读参照，绝对禁止写操作）
> **收口总规模：** 共 **14 个原子执行单元（`S01–S14`）**，分 4 个阶段（Stage A/B/C/D），全部完成后 2026-12 全量路线 **100% 闭环，0 遗留、0 半成品**。

---

## 0. 已裁决的关键技术方案与执行硬纪律

### 0.1 已明确拍板的技术裁决（禁止再停下来向用户发问）

1. **`S03`（`F02` WebSocket TLS 热重载）：** **已彻底解决，不需要“空闲再切”或“断连”二选一。** 本地内置 libwebsockets 已有 `lws_create_vhost()`（`src/thirdparty/libwebsockets/include/libwebsockets/lws-context-vhost.h:1145`），直接采用上游 `6e56d4e9` 的无断连多 vhost 方案：
   - 预校验新证书 → 在同一 `lws_context` 下新建 `CONTEXT_PORT_NO_LISTEN_SERVER` vhost（名 `tls-1`、`tls-2`…）→ 更新 `port->lws_vhost_name`；
   - **既有连接继续在旧 vhost 正常通信、不断连；新建连接立刻由 `init_user_websocket()` 接入新 vhost 使用新证书。**
2. **`S05`（`F04` + `X02` 重收口）：** 在 `promise.h/.cc` 引入轻量的 C++ 侧内部 reaction（支持内部回调和取消处理器），一次性服务 `promise_all`/`any`/`race`/`all_settled`/`promise_cancel`、真可取消的 `async_sleep`/`promise_timeout`（返回新派生 Promise、支持 `body_owned` 协程 Promise）、以及 `S07` 的 `owner_await_promise`。
3. **`S12`（`X06` 数据库参数化与真事务）：** 本机通过 `build-db-sqlite`（SQLite3）跑全量动态 Fail-first 与回归验证（参数化防注入 + `db_commit`/`db_rollback` + `busy_timeout` + `mark_db_conn`）；MySQL/PostgreSQL 完成代码实现、参数绑定与编译/静态核验，并在最终报告中如实标为 `external-required`，**不得因缺少外部 MySQL/Postgres 服务而跳过 `S12`**。
4. **`S13` / `S14`（`R04` / `R05` 大文件拆分）：** 严格保持 51/51 冻结状态键（`status-contract.py --check` 0 缺失）与白盒测试 0 删断言，通过拼接读取新旧源码文件路径完成无缝迁移。

### 0.2 构建、Sanitizer、门禁与证据硬纪律

1. **WSL2 资源红线：** 每次构建前检查 `df -h / && free -h`；普通构建 `--parallel 4`，ASan 固定 `--parallel 2`；TSan 构建和运行全程加 `setarch x86_64 -R`（项目记忆 `#3869`）；`build-*` 与 `*evidence*` 超过 3 个及时跑 `tools/prune-artifacts.sh`。
2. **绝对禁区：** 严禁终止/重启机器上既有 `driver` 进程或覆盖其构建目录（`#2422`）；严禁改 `/home/mechrevo/projects/fluffos`；严禁建 tag/release、部署、强推、改写历史；严禁删断言/降门禁/提交证据目录进 git。
3. **单单元 7 步强制闭环：**
   1. 读本单元详规 + 目标源码 + 上游对应补丁（只读 `git -C /home/mechrevo/projects/fluffos show <commit>`）+ 直接调用者与白盒测试；
   2. 写/跑 **Fail-first** 最小复现，证据存 `audit-evidence/2026-12-remediation-r3/<UNIT>/`；
   3. 最小精准实现 + 同步更新 `docs/efun/` 或 `docs/apply/master/`；
   4. 若改了 `grammar.y`、关键字表、词法或 `tools/lpc-syntax/*`，立即重建 `grammar.autogen.cc/.h` 并通过 `generate_ebnf` + `node tools/lpc-syntax/test.mjs` + `python3 tools/build/test_regenerate_grammar.py`；
   5. 运行单元对应的 Debug / ASan / UBSan / TSan / `db_io_tests` / `run-targeted.py` / `test-websocket.py` / `portable-release` 实测；
   6. 跑齐 **5 项强制门禁**（全部退出码 0）：
      - `python3 tools/style/check-format.py --paths <本单元全部 C/C++ 文件>`（每阶段收尾追加 `--base ea6db1b5`）
      - `python3 tools/style/check-duplication.py`
      - `python3 tools/docs/check-docs.py`
      - `python3 tools/docs/status-contract.py --check`（`0 missing (51 contracted)`）
      - `git diff --check`
   7. 核对 `git status` 不含证据或临时文件，做 **1 次原子提交**；每完成一个 Stage（A / B / C / D）跑全量 LPC testsuite 并 `git push origin main`。

---

## 1. Stage A — 安全加固、半成品补全与 WebSocket TLS 热重载（`S01–S04`）

### S01 — 多核安全与边界加固收口（`RB-01` `F01` + `RB-04` `X08` + `RB-06` `X07`）

- **改动文件：**
  - `src/packages/contrib/contrib.cc`（`RB-01`）：
    - `f_update_pluralize()` 入口增加 `if (!vm_context_is_main_thread()) error("update_pluralize() may only be called on the main thread.\n");`；
    - 为 `g_plural_table` / `g_plural_overrides` 增加 `std::shared_mutex g_plural_mutex;`（`pluralize()` 使用 `std::shared_lock`，`update_pluralize()` 在 `valid_pluralize` 之后持 `std::unique_lock`），并用 `std::call_once` 替代无锁 `if (!g_plural_table_built)` 延迟初始化。
  - `src/base/internal/stralloc.cc`（`RB-04`）：
    - 将 `shard_mutexes` 改为缓存行对齐 `struct alignas(64) StrallocShardLock { std::mutex mu; }; static std::array<StrallocShardLock, kStringShardCount> shard_locks;`；
    - `int_make_shared_string()` 一次性按 `CONFIG_INT(__MAX_STRING_LENGTH__)` 计算有界长度 `len` 与哈希 `h`，加锁后传入 `alloc_new_shared_string(str, len, h, desc)`，**彻底删除 `alloc_new_shared_string` 内的 `if (cut) h = StrHash(...)` 二次重算**。
  - `src/packages/crypto/crypto.spec` & `src/packages/crypto/crypto.cc`（`RB-06`）：
    - `f_pbkdf2()` 增加合理上限 `constexpr LPC_INT kMaxPbkdf2Iterations = 10000000;`（拦截 `iterations < 1 || iterations > kMaxPbkdf2Iterations` 防 DoS 与 `int` 截断）；
    - `hmac(string, string | buffer, string | buffer)`、`pbkdf2(string | buffer, string | buffer, int, int, string)`、`crypto_equal(string | buffer, string | buffer)` 均支持 `string` 与 `buffer`，统一按 `SVALUE_STRLEN` / `buf->size` 读取字节（支持含 `\0` 的二进制密钥/盐）；
    - `f_base64_decode()` 调用 `EVP_DecodeBlock` 前严格逐字节校验 RFC 4648 字母表与 `=` 只能出现在末尾 1–2 位，拒绝嵌入空白/换行/中间 `=`。
  - 同步更新 `docs/efun/contrib/update_pluralize.md`、`docs/efun/crypto/hmac.md`、`pbkdf2.md`、`crypto_equal.md`、`base64_decode.md`。
- **Fail-first 与验收：**
  - TSan（`setarch x86_64 -R`）下新增 4 线程并发 `pluralize()` + 并发 `stralloc`（含超长截断串）测试 0 竞争；
  - `crypto_vectors.lpc` 补齐 `buffer` 密钥/盐、`pbkdf2` 超大迭代拒绝、`base64_decode("Zm9v\n\n\n\n")` / `"Zm=v"` 拒绝；
  - `portable-release` 重测 `X08` 8 线程字符串吞吐并记录实测数字。

### S02 — `X04` 接入真实 20 项引擎剖析器 + `X03` 统一 `json_codec` 收口 + `F09` 极值浮点与 `std/decimal`（`RB-05` + `RB-07` + `RB-09`）

- **改动文件：**
  - `src/packages/core/core.spec` & `src/packages/core/vm_profile.cc`（`RB-05`）：
    - `f_lpc_vm_profile_control()` 改为 `int lpc_vm_profile_control(void | int enable, void | int reset)`（向后兼容 0 参调用：0 参保持“开启并打基线”，1/2 参精确控制 `lpc_vm_profile_set_recording(enable != 0)` 与 `lpc_vm_profile_reset()`）；
    - `f_lpc_vm_profile_control()` 与 `f_lpc_vm_profile_snapshot()` 均增加 `vm_context_is_main_thread()` 主线程检查；
    - `f_lpc_vm_profile_snapshot()` 合并输出 `src/vm/internal/lpc_vm_profile.h` 的全部 20 项计数器（`opcode_dispatch_count`、`efun_dispatch_count`、`efun_dispatch_ns`、`call_other_dispatch_count`、`function_pointer_dispatch_count`、`mapping_lookup_count`、`string_push_count` 等）+ `recording_enabled`，同时保留既有内存统计键与 `delta_*` 键不破坏 `vm_profile.lpc`；同步更新文档与测试。
  - 在 `src/packages/core/` 新建 `json_codec.h` / `json_codec.cc`（并注册到 `src/packages/core/CMakeLists.txt`，`RB-07` + `RB-09`）：
    - 统一 `nlohmann::json <-> svalue_t` 转换与安全护栏（深度、容器上限、嵌入 NUL 拒绝、NaN/Inf → `null`、64 位整数），让 `src/packages/core/json.cc` 与 `src/packages/gateway/gateway.cc` 共同委托 `json_codec`（**保留 `gateway.cc` 既有入口函数名，满足白盒测试扫描**）；
    - 修复 `append_frozen_json_value()`（`json.cc:78-91`）浮点格式化：改用 `std::to_chars(buf, buf + sizeof(buf), val)` 最短往返格式（并同步 `testsuite/std/json.c` 使用 `%g` 最短往返，确保 `1e25`/`1e-12`/`1e200` 绝不截断且两者逐字节一致）。
  - 在 `testsuite/std/` 新增 `decimal.lpc`（移植上游 `a439c890`，按本地 `.c`/`.lpc` 约定挂入 `testsuite/single/simul_efun.c`），并在 `testsuite/single/tests/std/` 新增 `decimal.lpc`（验证 `0.1 + 0.2 == 0.3`、乘除、溢出拒绝、不污染全局 `classes()`）。
- **验收：** ASan 跑 `lpc_tests --gtest_filter='*Gateway*'`、`test_lpc_gateway_wire`、`vm_profile.lpc`、`json_native.lpc`、`json_encode_frozen.c`、`std/json.c`、`std/decimal.lpc`；`portable-release` 实测 `json_stringify`/`json_parse` vs `std/json.c` 耗时比并记录真实数据。

### S03 — `F02` WebSocket TLS 无断连热重载（直接落地已裁决的上游 `6e56d4e9` 多 vhost 方案）

- **改动文件：**
  - `src/base/internal/external_port.h`：为 `port_def_t` 增加 `std::string lws_vhost_name;` 与 `int lws_tls_generation = 0;`；
  - `src/net/websocket.h` & `src/net/websocket.cc`：
    - 抽取 `fill_ws_tls_info()`（**保留本地 `info->ssl_min_proto_version = kTlsMinimumProtocolVersion;`** 等全部安全选项）；
    - `init_websocket_context()` 初始化 `port->lws_vhost_name = "default"; port->lws_tls_generation = 0;`；
    - `init_user_websocket()` 改为按 `current_ws_vhost_name(port)` 查找并 `lws_adopt_socket_vhost()`；
    - `close_websocket_context()` 清理 `lws_vhost_name` 与 `lws_tls_generation` 后调用 `lws_context_destroy()`；
    - 新增 `int reload_websocket_tls(port_def_t *port)`：先用 `tls_server_init()` 预校验磁盘证书（失败返回错误码 2、不触碰旧 vhost），再用 `lws_create_vhost(port->lws_context, &info)` 新建 `CONTEXT_PORT_NO_LISTEN_SERVER` vhost（名 `tls-<gen+1>`），成功后更新 `port->lws_tls_generation++` 与 `port->lws_vhost_name = name`。
  - `src/packages/core/sys.cc`：在 `f_sys_reload_tls()` 中**严格保留既有固定安全顺序**（主线程检查 → `valid_sys_reload_tls` 主控鉴权 → 1-based 端口越界检查），将 `PORT_TYPE_WEBSOCKET` 分支接入 `reload_websocket_tls(port)`（非 TLS websocket 报未启用 TLS，坏证书报错且不断现有连接）。
  - 同步更新 `docs/efun/system/sys_reload_tls.md`（若路径在 `docs/efun/internals/` 或 `system/` 先以实际路径为准）。
- **Fail-first 与验收：**
  - 在 `tools/testsuite/test-websocket.py`（或新增独立回环用例）实测完整 TLS 热重载闭环：建立 `wss://` 连接 A → 磁盘替换新自签证书 → 调 `sys_reload_tls()` → 校验旧连接 A 仍可正常收发消息不断连 + 新连接 B 握手呈现新证书序列号 + 磁盘放损坏 PEM 调 `sys_reload_tls()` 报错且连接 A 与新连接 C 仍正常；
  - Debug & ASan 均通过全部 WebSocket 回环测试 + `lpc_tests`。

### S04 — `F06` 完整补齐：`efun`/`simul_efun` 驻留 + `recompile_object()` 具名函数指针热重载自动重绑（`RB-03`）

- **改动文件：**
  - `src/vm/internal/base/function.h` & `src/vm/internal/base/function.cc`：
    - `make_efun_funp()`、`make_simul_funp()` 同步接入 `intern_named_funp()`；
    - 参照上游 `795eb371` 记录解析前槽位信息并实现 `funptr_rebind_for_recompile()`：按“定义程序名 + 函数名 + 出现序号”在新程序上重新解析 `FP_LOCAL`（注意避开上游指出的 `FUNC_ALIAS` 陷阱：按 inherit `function_index_offset` 范围遍历，不把 alias 低位当 flags 读）；
    - 若新程序保留该函数，更新 `f.local.prog`/`f.local.index` 与 `prog_generation`，将 `func_ref` 从旧程序迁移到新程序并保持 `Live`；若新程序删除了该函数，保持 `Invalid`/stale 并在调用时安全报错；**匿名闭包（`FP_FUNCTIONAL`/`FP_ANONYMOUS`）保持热重载后失效不变**。
  - `src/vm/internal/recompile.cc`：在事务提交窗口（程序切换完成之后、`__INIT` 之前）刷新该对象注册表中的具名 `FP_LOCAL` 指针；若重编译准备/编译失败回滚，绝不修改旧指针。
  - 更新 `docs/recompile-object-v2-design-2026-08.md`、`docs/efun/general/recompile_object.md`；同步更新既有 `recompile_object` 测试（拆分 4 条断言：保留函数自动重绑调用新实现、删除函数仍报 stale、匿名闭包仍报 stale、失败回滚保旧实现）。
- **验收：** ASan 下通过 `lpc_tests --gtest_filter='*Recompile*:*Funptr*'`、`function_identity.lpc`、`recompile*` 全部测试 + **Stage A 全量 LPC testsuite + 5 项门禁 → 推送 `origin/main`**。

---

## 2. Stage B — Promise 组合器/取消、协程 `foreach`/`await`、多核桥与增量回收（`S05–S08`）

### S05 — `F04` Promise 组合器与取消 + `X02` 彻底重构收口（`RB-02`）

- **改动文件：**
  - `src/vm/internal/base/promise.h` & `src/vm/internal/base/promise.cc`：
    - 参照上游 `7c808c8b` 引入 C++ 侧内部 reaction（允许驱动 C++ 代码挂载 fulfilled/rejected 回调，无需构造 LPC 函数指针）与取消回调注册表（`cancel_handler`）；
    - 实现 `promise_cancel(mixed promise, mixed reason...)`（幂等取消 pending Promise，触发注册的 cancel handler，保留既有外部进程子进程终止语义 `#506`）；
    - 实现 `promise_all`、`promise_any`、`promise_race`、`promise_all_settled`（完整边界：空数组、非 Promise 标量直通、任一拒绝/全部拒绝聚合错误、重复落定幂等）；
    - **根治 `RB-02`（`X02`）：**
      1. `promise_cleanup()` 遍历并 settle-reject + 释放所有 `g_timer_roots`，杜绝驱动关闭时协程/Promise 循环引用泄漏；
      2. `f_async_sleep(ms)` 保存 `TickEvent*` 句柄并注册 `cancel_handler`：调用 `promise_cancel` 时立即取消底层 walltime event 并立刻释放 promise 与 root；
      3. `f_promise_timeout(p, ms, reason...)` 重构为**返回新派生竞态 Promise**（支持任何 Promise 含 `body_owned` 协程返回）：`p` 先落定时立刻结算新 Promise 并取消定时器释放事件；超时先到时拒绝新 Promise（若可取消可联动清理）。
  - `src/packages/core/core.spec`、`src/packages/core/promises.cc`；
  - 同步新增 5 份 `docs/efun/promises/` 文档（`promise_all.md`、`promise_any.md`、`promise_race.md`、`promise_all_settled.md`、`promise_cancel.md`）并更新 `async_sleep.md`、`promise_timeout.md`；
  - 修复 `testsuite/single/tests/efuns/async_sleep_timeout.lpc`（删死函数，把所有断言放入真实异步回调并新增 `body_owned` 协程超时与 `promise_cancel` 提前取消用例），新增 `promise_combinators.lpc` 与 `promise_cancel.lpc`。
- **验收：** ASan 下 `lpc_tests --gtest_filter='*Promise*'` + `async_sleep_timeout.lpc` + `promise_combinators.lpc` + `promise_cancel.lpc` + `check_memory()` 0 泄漏 0 误报。

### S06 — `F05` `foreach` 内支持 `await` + `async_db_exec` 省回调返回 Promise

- **改动文件：**
  - 参照上游 `7c808c8b`（`async_foreach`）与 `01397dff`（`async_db_exec`）：
  - `src/compiler/internal/generate.cc`、`src/vm/internal/base/promise.cc`、`src/vm/internal/base/interpret.cc`：支持 `async` 函数中 `foreach` 循环体挂起与恢复（迭代容器与游标严格归协程帧所有，遵守 `#1873`，含 `array`/`mapping`/`string`、`break`/`continue`/`return`/`acatch`）；
  - `src/packages/async/async.spec`、`src/packages/async/async.cc`：`async_db_exec(handle, sql)` 省略回调时返回 Promise（成功兑现结果、失败拒绝错误串；**100% 保留带回调旧重载**与 `async_db_exec_promise` 兼容，遵守 `#2978` completion barrier）；
  - 同步更新 `docs/efun/async/async_db_exec.md` 与 `docs/concepts/general/async.md`（若存在）。
- **验收：** ASan 运行 `lpc_tests` + `build-db-sqlite` `db_io_tests` + 新增 `async_foreach.lpc` 与 `async_db_exec_promise.lpc`。

### S07 — `X01` 多核 Future 协程桥 `owner_await_promise()`

- **改动文件：**
  - `src/vm/owner.h`、`src/vm/internal/owner.cc`：将 `owner_future_terminal_notifier` 从单播回调扩展为多订阅（确保既有 gateway watch 100% 不受影响）；
  - `src/packages/core/core.spec`、`src/packages/core/vm_owner.cc`：新增 `mixed owner_await_promise(int future_id, void | int timeout_ms)`（**完全保留既有 `owner_await()` 不变**）：
    - 已终态 future 直接返回已落定 Promise；
    - pending future 注册终态监听，终态到达时经主线程/owner 调度安全 settle Promise（遵守 `#499`，绝不在 worker 线程直接操作普通 LPC 引用）；
    - 支持可选 `timeout_ms`（复用 `S05` 定时器与取消）及 `promise_cancel` 联动清理监听；等待宿主析构时自动安全清理。
  - 同步更新 `docs/owner-multicore-api.md` 并在 `docs/efun/system/` 下新增 `owner_await_promise.md`。
- **验收：** ASan + TSan（`setarch x86_64 -R`）跑 `lpc_tests --gtest_filter='*Owner*:*Promise*:*Gateway*'` + 新增 5 路径（正常兑现、对端拒绝、超时拒绝、提前取消、宿主析构）LPC 回归测试。

### S08 — `F03` 增量式自动 `reclaim_objects` 微秒切片预算

- **改动文件：**
  - 参照上游 `c609eaa7` 并深度适配本地私有 fork：
  - `src/include/runtime_config.h`、`src/base/internal/rc.cc`：新增配置项 `reclaim slice budget us`（默认 `0` 保持传统全量一次扫行为兼容）；
  - `src/packages/core/reclaim.h`、`src/packages/core/reclaim.cc`、`src/backend.cc`、`src/vm/internal/simulate.cc`：
    - 实现增量游标步进 `reclaim_pass_step()`，并在 `destruct_object()` 调用 `reclaim_object_unlinked(ob)` 防止游标悬空；
    - **私有 fork 关键约束：** 严格保留本地 `ReclaimQuiesceScope` 与 `promise_visit_reclaim_roots()`（`#2442`），确保多核 owner 静默安全与存活 Promise 不被误收。
  - 同步更新 `docs/efun/system/reclaim_objects.md`（先核实实际路径）与 `docs/driver/config.md`（若存在）。
- **验收：** ASan + TSan（`setarch x86_64 -R`）跑 `lpc_tests --gtest_filter='*Reclaim*:*Promise*:*Owner*'` + 新增 5000 对象切片间隙析构压测 + **Stage B 全量 LPC testsuite + 5 项门禁 → 推送 `origin/main`**。

---

## 3. Stage C — 编译器诊断、VM 融合指令、现代语法与数据库参数化事务（`S09–S12`）

### S09 — `F08` 补齐两项编译期防坑诊断（`RB-08(F08)`）

- **改动文件：**
  - 参照上游 `56964d9d`（`float -> int` 隐式截断告警）与 `3dcd9995`（`class Foo {} var;` 精准报错）：
  - `src/compiler/internal/compiler.h`、`compiler.cc`、`grammar.y`、`grammar_rules*.cc`、`lex.cc`：
    - 在赋值、局部/全局初始化、`op=`（如 `x *= 0.85`）、`return` 四条路径，对**静态类型为 `TYPE_REAL` 隐式窄化为 `TYPE_NUMBER`** 发出可被 `#pragma no_warnings` 抑制的编译期告警（整数值浮点字面量如 `2.0` 与显式 `(int)`/`to_int()` 不告警；遵守 `#549` 诊断文本作为数据传递）；
    - 对 `class Foo { int x; } bar;` 错写增加两步冷却态精准报错提示 `class Foo bar;`；
    - 若改 `grammar.y`，同步重建 `grammar.autogen.cc/.h` + `generate_ebnf` + `lpc-syntax/test.mjs` + `test_regenerate_grammar.py`。
  - 同步检查现有 `testsuite/` 中有意测试截断的用例（按需加 `#pragma no_warnings`），并在 `test_lpc_compiler.cc` 与 `testsuite/single/tests/compiler/` 补回归测试。
- **验收：** Debug `lpc_tests` + `lpcc_io_tests` + 新增编译期诊断测试全绿。

### S10 — `F07` VM 高频融合存储指令（`UF-07`）

- **改动文件：**
  - 参照上游 `a26a1e06`（`local_op`/`global_op`/`index_*_op`/`member_*_op`）：
  - `src/compiler/internal/icode.cc`、`generate.cc`、`disassembler.cc`、`src/vm/internal/base/interpret.cc`、`src/packages/ops/ops.spec`（或 opcode 定义表）；
  - **核心安全红线：** 融合指令必须 100% 保持 `W06` + `R0b` 建立的临时容器保活、范围校验与 64 位整数/码点检查语义，并同步支持反汇编 `dump_prog`。
- **验收：**
  - Debug + **ASan** + **UBSan** 跑全量 `lpc_tests` 与完整 `testsuite/single/tests/operators/`、`compiler/`；
  - `portable-release` 下前后对比运行 `owner_runtime_bench` 与高频赋值/循环微基准，如实记录前后实测数据。

### S11 — `F10` 现代 LPC 语法完整落地（`RB-08(F10)`）

- **改动文件（分两小步验证后单原子提交或拆 `S11a`/`S11b` 两次原子提交均可）：**
  - **Step A（`&` 作为 `ref` 糖，上游 `1ba6584d`）：** `grammar.y` `ref` 规则接受 `L_REF` 或 `'&'`（无二义性），在 `docs/lpc/constructs/` 新增 `ref.md` 并在 `testsuite/single/tests/operators/` 新增 `ref.lpc`。
  - **Step B（反引号模板字符串 + 映射点号访问 `m.key` + 安全可选链 `?.`，上游 `f79c309b`，适配本地手写 `lex.cc`，严禁引入 Flex）：**
    - `src/compiler/internal/lex.cc`、`grammar.y`、`generate.cc`、`icode.cc`、`disassembler.cc`、`src/vm/internal/base/interpret.cc`；
    - 同步更新 `tools/lpc-syntax/*`（`grammar_lexical.ebnf.in`、`tokenizer.mjs` 等）；
  - **强制生成物同步（`#2657`、`#3396`）：** 重建 `grammar.autogen.cc/.h`，运行 `cmake --build --preset dev-debug --target generate_ebnf --parallel 4` + `node tools/lpc-syntax/test.mjs` + `python3 tools/build/test_regenerate_grammar.py`。
- **验收：** Debug + ASan 跑 `lpc_tests`、`compile_arena_tests`、`lpcc_io_tests`、`node tools/lpc-syntax/test.mjs` + 完整 `testsuite/single/tests/compiler/`（含模板串、点号访问、可选链、非法可选链左值编译报错）。

### S12 — `X06` 数据库参数化查询 + 三后端真实事务 + SQLite `busy_timeout`

- **改动文件：**
  - `src/packages/db/db.spec`、`src/packages/db/db.h`、`src/packages/db/db.cc`、`src/packages/async/async.spec`、`src/packages/async/async.cc`：
    - `db_exec(int handle, string sql, void | mixed *params)`：支持可选第 3 参参数数组（SQLite3 用 `sqlite3_bind_*` 绑定 int/float/string/buffer/null；MySQL 用 `MYSQL_STMT`；Postgres 用 `PQexecParams`）；省略第 3 参时 100% 兼容旧行为；
    - 落地 `SQLite3_commit`/`SQLite3_rollback`、`MySQL_commit`/`MySQL_rollback`、`Postgres_commit`/`Postgres_rollback` 并填入 `db_defn_t`（消灭 `db_commit`/`db_rollback` 空回调）；
    - `SQLite3_connect` 默认设置 `sqlite3_busy_timeout(c->SQLite3.handle, 5000)`；
    - 确认 `mark_db_conn()` 与 `test_db_io.cc` 全部断言保持一致。
  - 同步更新 `docs/efun/db/db_exec.md`、`db_commit.md`、`db_rollback.md`。
- **验收：**
  - Debug & ASan 下编译运行 `build-db-sqlite/src/tests/db_io_tests` + 新增 SQLite3 参数化防注入（如 `"' OR 1=1 --"` 绑定为字面量）、`BEGIN`/`COMMIT`/`ROLLBACK` 真实持久化与回滚、`check_memory()` 测试；
  - MySQL/PostgreSQL 诚实标为 `external-required`；
  - **Stage C 全量 LPC testsuite + 5 项门禁 → 推送 `origin/main`**。

---

## 4. Stage D — 两个超长核心文件架构拆分（`S13–S14`）

### S13 — `R04` `owner.cc` 拆离 `owner_status.cc` + 拆分 `owner_executor_contract.c`

- **改动文件：**
  - 在 `src/vm/internal/` 新建 `owner_internal.h` 与单一 `owner_status.cc`（注册至 `src/CMakeLists.txt`），将 `owner.cc` 中状态与契约 mapping 序列化函数（~2,000 行）迁至 `owner_status.cc`（**严禁额外拆 `owner_dispatch.cc`**，控制白盒联动面）；
  - **强制联动更新（0 删断言）：**
    1. `tools/docs/status-contract.py` 的 `SCOPED_FILES` 加入新建的 `owner_status.cc`（位于 `src/vm/internal/`）；
    2. 逐个核对 `src/tests/test_owner_gateway.cc` / `test_lpc_owner.cc` / `test_owner_executor.cc` 中读取 `owner.cc` 的白盒测试，凡检查状态序列化函数的改为拼接读取 `owner.cc` + `owner_status.cc`（0 删断言，保留分层护栏测试 `TestOwnerRuntimeLayeringGuardKeepsStoresOutOfOwnerCc`）；
  - 将 `testsuite/single/tests/efuns/owner_executor_contract.c`（1,666 行）按测试场景拆为多个 ≤1000 行测试文件，同步从 `tools/docs/check-docs.py` 的 `_LPC_TEST_SIZE_BASELINE` 移除其豁免条目。
- **验收：** `status-contract.py --check` **51/51 冻结键 0 缺失** + `check-docs.py` 通过且豁免减少 + Debug & ASan `lpc_tests --gtest_filter='*Owner*:*Gateway*'` + 拆分后的全部 `owner_executor_contract*` LPC 用例全绿。

### S14 — `R05` 拆分 7,111 行 `gateway_session.cc` 为 3 个正交模块

- **改动文件：**
  - 在 `src/packages/gateway/` 新建 `gateway_session_internal.h`，将 `gateway_session.cc` 拆分为 3 个正交模块（注册至 `src/packages/gateway/CMakeLists.txt`）：
    1. `gateway_session.cc`（会话生命周期、连接状态与输出背压队列）
    2. `gateway_future_watch.cc`（Future 监听调度与超时清理）
    3. `gateway_room_batch.cc`（房间预编码消息批与模板缓存）
  - **强制联动更新（0 删断言）：** 更新 `tools/docs/status-contract.py`（若扫描 `gateway_session.cc` 则同步加入新文件）与 `src/tests/test_lpc_owner.cc`、`test_owner_gateway.cc`、`test_lpc_gateway.cc` 中所有读取 `gateway_session.cc` 的白盒测试（拼接读取对应新文件，0 删断言）。
- **最终收尾全量验收（Stage D 收尾 + 2026-12 全线终验）：**
  1. `lpc_tests` 全量、`ofile_tests`、`compile_arena_tests`、`test_lpc_gateway_wire`、`build-db-sqlite/src/tests/db_io_tests`、`ctest -R '^(trace_io_tests|lpcc_io_tests|file_io_tests)$'` 全绿；
  2. ASan + TSan（`setarch x86_64 -R`）核心回归全绿；
  3. **全量 LPC testsuite（`run-targeted.py`）0 失败 0 跳过**；
  4. **5 项门禁全绿：** `check-format.py --base ea6db1b5`、`check-duplication.py`、`check-docs.py`、`status-contract.py --check`（51/51 冻结键 0 缺失）、`git diff --check`；
  5. `git push origin main`，核对工作区干净、旁仓干净、既有 `driver` 进程零干扰。
