# FluffOS_XK 2026-12 第二轮执行结果独立审计与最终收口台账（v9）

> 状态：**待批准**（2026-11-27，第二轮实施深度审计 + 技术裁决 v9）
> **审计基线范围：** `90bd65f4..7493c17c`（`main` 与 `origin/main` 均位于 `7493c17c605d9864cc5d16545c116df89005ef68`，共 23 次提交；关联会话 `01a218b2-87bf-70b8-ab90-eea1511461fc`）
> **配套最终收口执行方案：** [`docs/upstream-audit-remediation-plan-2026-12-round3.md`](upstream-audit-remediation-plan-2026-12-round3.md)
> **历史台账（只读保留）：** [`docs/upstream-audit-findings-2026-12.md`](upstream-audit-findings-2026-12.md)、[`docs/upstream-audit-findings-2026-12-round2.md`](upstream-audit-findings-2026-12-round2.md)
> **上游只读旁仓：** `/home/mechrevo/projects/fluffos`（干净，未做任何改动）

---

## 一、对 `01a218b2` 会话卡点的直接技术裁决

前序会话在完成 23 次提交后停在 `F02`（WebSocket TLS 热重载），称“本地 libwebsockets 无运行时替换 `SSL_CTX` 接口，只能在‘端口空闲再切’或‘立即切但断连’中二选一”，并以此为由停下了剩余 8 个单元。

**经实测核对本地 `src/thirdparty/libwebsockets` 与上游 `6e56d4e9`，该判断是错误的——不存在该二选一困境：**

1. **本地内置 libwebsockets 已完整提供 `lws_create_vhost()`（见 `src/thirdparty/libwebsockets/include/libwebsockets/lws-context-vhost.h:1136-1145`）**，且 `src/net/websocket.cc:149` 早已使用 `lws_get_vhost_by_name()` + `lws_adopt_socket_vhost()` 显式选择 vhost。
2. **上游 `6e56d4e9` 的成熟标准方案正是无断连热重载：**
   - 先用既有 `tls_server_init(port->tls_cert, port->tls_key)` 预校验磁盘新证书（失败直接报错、不动线上服务）；
   - 通过 `lws_create_vhost(port->lws_context, &info)` 在同一 `lws_context` 上以递增值名称（`tls-1`、`tls-2`…）新建一个 `CONTEXT_PORT_NO_LISTEN_SERVER` vhost（保留本地 `kTlsMinimumProtocolVersion` 等安全设置）；
   - 更新 `port->lws_vhost_name` 为新 vhost 名：
     - **所有既有 WebSocket 连接继续留在原 vhost 上正常收发，0 断连；**
     - **所有新建 WebSocket 连接立刻由 `init_user_websocket()` 接入新 vhost，立即使用新证书。**
   - 保留 `sys.cc` 现有的固定校验顺序（主线程校验 → `valid_sys_reload_tls` 主控鉴权 → 端口合法性校验），无需更改任何对外产品契约。
3. **对另外 7 个未完成单元的裁决：**
   - 全部属于本仓库可独立落地的常规工程，不需要用户做产品取舍；
   - `X06`（数据库参数化查询与真实事务）在本机用 **SQLite3（`build-db-sqlite`）** 做全量动态 Fail-first 与回归验收，MySQL/PostgreSQL 完成代码实现与静态核验、诚实标注 `external-required` 即可，不得作为跳过 `X06` 的理由。

---

## 二、对 `90bd65f4..7493c17c`（23 次提交）的逐项独立审计结论

### 2.1 门禁实测快照（2026-11-27 独立复测）

| 检查项 | 实测结果 |
| --- | --- |
| `git status --short --branch` | `## main...origin/main`（干净，`HEAD == origin/main == 7493c17c`） |
| `python3 tools/style/check-format.py --base ea6db1b5` | **通过（78/78 文件 0 错误）** |
| `python3 tools/style/check-duplication.py` | **通过（10 files, 0 over baseline）** |
| `python3 tools/docs/check-docs.py` | **通过（1170 markdown files）** |
| `python3 tools/docs/status-contract.py --check` | **通过（51/51 冻结键，0 缺失）** |
| `git diff --check 90bd65f4..HEAD` | **通过（0 输出）** |

### 2.2 扎实完成、完全合格的单元（12 项）

- **Phase 0 全部 5 项返工全部扎实闭环：** `R0a`（`0d48c2a3`）、`R0b`（`ae4fe751`，还顺手抓并修了 `push_indexed_lvalue` 两处 mapping 指针先被覆写/临时 mapping 早释放的隐藏 bug）、`R0c`（`dd296ea1`）、`R0d`（`fcc9f5e2`）、`R0e`（`1f23e986` + `8225b69e`）。
- **Phase 2 全部 3 项剩余 P2 全部扎实闭环：** `W17`（`5bb2adfd`）、`W16`（`8117e324`）、`W12`（`eec4b67f`）。
- **Phase 3/4 中完整合格的单元（4 项）：** `R02`（`37350a3d`）、`R03`（`8cb8aa21`）、`X05`（`55884f50`）、`F11`（核验 `src/main_lpcc.cc:154-175` 已具完整顶层 `try/catch` 安全退出与 stdout 刷盘错误检测）。

### 2.3 审计发现的 10 项真实缺陷与未完成半成品（`RB-01` 至 `RB-10`）

> 下面 10 项全部经源码逐行实证，主要集中在前序会话后期为了赶进度对 `F01`/`X02`/`X03`/`X04`/`X07`/`X08`/`F06`/`F08`/`F09`/`F10` 做了“简化版实现”或漏掉并发/关闭/契约边界。

#### P0 — 多核安全、关闭泄漏与接口严重缺失（4 项，必须优先补齐）

##### RB-01 — `F01`（`0efc8598`）`g_plural_table` 无锁且未限主线程，多核 owner worker 并发读/写触发数据竞争与崩溃
- **文件锚点：** `src/packages/contrib/contrib.cc:1227-1279` 与 `src/packages/contrib/contrib.cc:1561-1642`
- **实证：** `g_plural_overrides` 与 `g_plural_table`（`std::map`）完全无互斥锁/读写锁，且 `f_update_pluralize()` 未检查 `vm_context_is_main_thread()`。一旦主线程或某 worker 调用 `update_pluralize()`（改写/重建 `std::map`）而另一 owner worker 并发调用 `pluralize()`（遍历/查找同一 `std::map`），即直接触发 C++ UB / TSan 数据竞争 / 红黑树崩溃。同时首次延迟初始化 `if (!g_plural_table_built) rebuild_plural_table();` 在多线程首次同时调用 `pluralize()` 时也会直接竞争崩溃。
- **修复要求：** `f_update_pluralize()` 强制主线程校验；对 `g_plural_table` 加 `std::shared_mutex`（读路径 `shared_lock`、写路径 `unique_lock`）并在启动或 `std::call_once` 下安全初始化，补 TSan 并发回归测试。

##### RB-02 — `X02`（`adf63260`）三大缺陷：关闭泄漏循环引用、`promise_timeout()` 语义错且无法取消、测试断言函数从未被调用
- **文件锚点：** `src/vm/internal/base/promise.cc:2218-2275`、`src/packages/core/promises.cc:238-323`、`testsuite/single/tests/efuns/async_sleep_timeout.lpc:41-45`
- **实证：**
  1. **关闭路径漏清 `g_timer_roots`：** `promise_cleanup()` 只结算并释放了 `g_pending_yields`，**完全没处理 `g_timer_roots`**！如果驱动关闭时存在未到期的 `async_sleep` / `promise_timeout`，被 `await` 挂起的协程与 Promise 构成引用计数环，触发 LSan 内存泄漏。
  2. **定时器不可取消 + `promise_timeout()` 契约漂移：** `f_async_sleep` / `f_promise_timeout` 丢弃了 `add_walltime_event` 返回的句柄，且未接入取消回调，长定时（如 1 小时）被 `promise_cancel` 或原 Promise 提前落定后仍死占内存与事件槽；此外 `f_promise_timeout` 直接篡改原 Promise 并拒绝 `body_owned` 协程 Promise（而真正业务最常见用法正是 `await promise_timeout(my_async_fn(), 500)`！），必须改为返回**新的派生竞态 Promise**（原 Promise 先落定则立刻兑现/拒绝新 Promise 并清理定时器；超时先到则拒绝新 Promise，完美支持 `body_owned` Promise）。
  3. **测试断言是死代码：** `async_sleep_timeout.lpc` 定义了 `void complete_sleep_tests()`，但 `testsuite/` 全局 grep 确认**没有任何地方调用它**！里面的 `ASSERT_EQ(1, sleep_result)` 与 `ASSERT(strsrch(timeout_error, "too slow") != -1)` 从未执行过！
- **修复要求：** `promise_cleanup()` 必须结算并清空 `g_timer_roots`；在 `F04` 落地 `promise_cancel` 与 C++ 内部 reaction 后，重构 `async_sleep` 与 `promise_timeout` 支持立即取消/释放定时器，支持任意 Promise（含 `body_owned` 协程返回），并把断言移入真实的异步回调完成路径中执行。

##### RB-03 — `F06`（`73efa636`）只做了一半：漏掉 `recompile_object()` 热重载自动重绑与 `efun`/`simul_efun` 驻留
- **文件锚点：** `src/vm/internal/base/function.cc:213-330`、`src/vm/internal/recompile.cc`
- **实证：**
  1. `recompile.cc` **一行未改**！热重载对象后，先前保存的具名 `FP_LOCAL` 函数指针依然全部变 stale 报错，完全未实现方案要求的“按函数名自动重绑到新程序、删除函数则报错、匿名闭包仍失效、失败回滚恢复旧绑定”（原计划 `UF-05` 的核心价值）；
  2. `intern_named_funp()` 仅在 `make_lfun_funp()` 调用，**漏掉了 `make_efun_funp()` 与 `make_simul_funp()`**，导致 `(: write :) == (: write :)` 在 mapping 键或 `member_array` 场景仍每次分配新对象而非同一驻留指针。
- **修复要求：** 参照上游 `795eb371` 完整补齐 `make_efun_funp`/`make_simul_funp` 驻留，并在 `recompile.cc` 提交窗口（`commit_swap` 之后、`__INIT` 之前）刷新具名 `FP_LOCAL` 指针绑定（保留事务回滚安全与匿名闭包 stale 契约），同步更新 `recompile_object` 既有测试与文档。

##### RB-04 — `X08`（`c4ba67f4`）保留死回算分支且 `shard_mutexes` 缺少 64 字节缓存行对齐
- **文件锚点：** `src/base/internal/stralloc.cc:103` 与 `src/base/internal/stralloc.cc:217-237`
- **实证：**
  1. `alloc_new_shared_string()` 第 225-227 行仍保留着 `if (cut) { h = StrHash(STRING(b)); }`——若高并发下某线程在 `CONFIG_INT(__MAX_STRING_LENGTH__)` 与 `str_hash_bounded` 之间发生差值，该分支会算出不同于持锁分片的 `h`，无锁写另一分片链表！必须彻底删除该二次哈希重算，直接把有效长度和已锁定的 `h` 传入 `alloc_new_shared_string(str, len, h, why)`；
  2. `static std::array<std::mutex, kStringShardCount> shard_mutexes;` 未加 `alignas(64)` 填充，相邻 mutex 落在同一 64B 缓存行上导致多核伪共享（这也是前序实测 300 次仅从 1.24s 降到 1.21s 的直接原因之一）。
- **修复要求：** 改为 `struct alignas(64) StrallocShardLock { std::mutex mu; };`，并在 `int_make_shared_string()` 一次性按上限算定 `len` 与 `h`，彻底删除 `alloc_new_shared_string()` 内的 `if (cut) h = StrHash(...)`，重新在 `portable-release` 实测并 TSan 验证。

---

#### P1 — 方案核心需求缩水、未完成子项与安全边界漏洞（4 项）

##### RB-05 — `X04`（`211717a0`）未对接既有 `lpc_vm_profile.h` 20 项引擎剖析器，且漏主线程保护
- **文件锚点：** `src/packages/core/vm_profile.cc` vs `src/vm/internal/lpc_vm_profile.h`
- **实证：** 仓库早已内置完整的 20 项引擎剖析器（`lpc_vm_profile_set_recording(bool)`、`lpc_vm_profile_reset()`、`lpc_vm_profile_snapshot()`，覆盖 opcode 派发、efun 次数/纳秒耗时、call_other、函数指针、parser、mapping、字符串压栈等），但 `X04` 新写的 `vm_profile.cc` **根本没调用 `lpc_vm_profile.h`**，只读了 18 个静态内存计数且没做 `lpc_vm_profile_control(int enable, int reset...)` 开关，也没有主线程校验（`g_profile_baseline` 是无锁全局 struct，owner worker 调用直接数据竞争）。
- **修复要求：** 在 `vm_profile.cc` 中强制主线程校验，将 `lpc_vm_profile_control(int enable, void | int reset)` 接入 `lpc_vm_profile_set_recording()` / `lpc_vm_profile_reset()`，在 `lpc_vm_profile_snapshot()` 中合并输出 `lpc_vm_profile.h` 的全部 20 项剖析指标（保留已有内存计数键不破坏新增测试），同步更新文档。

##### RB-06 — `X07`（`683be930`）4 处安全/能力缺口：`pbkdf2` 无迭代上限 DoS、`hmac`/`pbkdf2`/`crypto_equal` 不支持 `buffer`、`base64_decode` 宽松接受非法字符
- **文件锚点：** `src/packages/crypto/crypto.cc:226-389`、`src/packages/crypto/crypto.spec`
- **实证：**
  1. `f_pbkdf2()` 仅检查 `iterations < 1`，**无上限检查**且直接 `static_cast<int>(iterations)`：传 `iterations = 100000000` 可单次冻结整个主线程数十秒（DoS），传 `> INT_MAX` 会截断绕过 `< 1` 校验变成负数；
  2. `f_hmac()`、`f_pbkdf2()`、`f_crypto_equal()` 只接受 `string`、不支持 `buffer`（而 `random_bytes()` 与 `base64_decode()` 返回的就是 `buffer`，导致生成的随机密钥/盐无法直接传给 `hmac`/`pbkdf2`/`crypto_equal`！），且 `f_hmac`/`f_pbkdf2` 用 `strlen()` 而非 `SVALUE_STRLEN()`；
  3. `EVP_DecodeBlock()` 会**静默忽略输入中的空白字符**且不对非末尾 `=` 报错，导致诸如 `"Zm9v\n\n\n\n"` 算出错误的 `actual` 甚至下溢。
- **修复要求：** 给 `pbkdf2` 设合理迭代上限（如 `kMaxPbkdf2Iterations = 10000000`）防截断与 DoS；扩展 `hmac`/`pbkdf2`/`crypto_equal` 支持 `string | buffer` 并按长度取字节；`base64_decode` 在调用 `EVP_DecodeBlock` 前显式逐字节校验 RFC 4648 字符集与 `=` 位置合法性。

##### RB-07 — `X03`（`3bf5b66a`）未合并 `gateway.cc` 双份 JSON 转换（`XR-06` 漏做）且缺少性能实测
- **文件锚点：** `src/packages/core/json.cc`、`src/packages/gateway/gateway.cc:679-755`
- **实证：** `X03` 只给 `json.cc` 加了 24 行薄包装，**没有创建统一的 `json_codec`，也没有让 `gateway.cc` 复用**，全仓仍并存两套独立的 `nlohmann::json <-> svalue_t` 转换与安全校验逻辑；同时未按方案在 `portable-release` 下实测对比 `json_parse`/`json_stringify` 与纯 LPC `std/json.c` 的耗时比。
- **修复要求：** 抽离共享 `json_codec.h/.cc` 收口 `core/json.cc` 与 `gateway.cc`（保留 `gateway.cc` 全部白盒扫描入口名），并补 `portable-release` 实测数据。

##### RB-08 — `F08`、`F09`、`F10` 各自只交付了一部分，剩余核心子项未完成
- **实证明细：**
  1. **`F08` 缺编译期诊断（`UF-06`）：** 仅交付了 `inherit_program` / `include_file` 钩子；`float -> int` 静默截断编译期告警（上游 `56964d9d`：`x *= 0.85`、`int b = 2.75`、`return 2.75`）和 `class Foo {} var;` 精准报错（上游 `3dcd9995`）均未交付。
  2. **`F09` 缺 `std/decimal` 定点数库（`UF-10` 后半）：** 仅更新了 `std/json.c` 与 `core/json.cc`；在 `testsuite/std/` 下新增 `decimal.lpc` 与对应测试（上游 `a439c890`，`0.1 + 0.2 == 0.3`）未交付。
  3. **`F10` 缺现代 LPC 语法主体（`UF-08`）：** 仅交付了科学计数法 `1e3` 与 `sprintf("%g")`；未交付 `&var` 作为 `ref var` 语法糖（上游 `1ba6584d`，1 行语法规则）、反引号模板字符串 `` `hi ${x}` ``、映射点号访问 `m.key` 与安全可选链 `a?.b` / `a?.["k"]` / `a?.[0]`（上游 `f79c309b`，需适配本地手写 `lex.cc` + 同步 `grammar.autogen.*` 与 `generate_ebnf`）。

---

#### P2 — 细节边界与文档/测试完整度（2 项）

##### RB-09 — `F09` `json_encode_frozen` 浮点编码对极值（如 `1e25` / `1e-10`）用 `%.17f` 可能超 128 字节缓冲或输出冗长
- **文件锚点：** `src/packages/core/json.cc:78-91`
- **实证：** `append_frozen_json_value` 循环使用 `std::snprintf(buffer, sizeof(buffer), "%.*f", digits, value->u.real)`，当浮点值极大（如 `1e200`）时 `%f` 需要 300+ 字节，128 字节 `buffer` 会**截断输出非法/错误数字**！而改用 `std::to_chars`（C++17 shortest round-trip）或 `%.17g`（配合 `std/json.c` 刚在 `F10b` 落地的 `sprintf("%g")`！）既最短无损、又永不截断。
- **修复要求：** 改为 `std::to_chars` 最短往返格式（或 `%.1..17g` 与 `std/json.c` 统一），并补 `1e25`、`1e-12`、`1e200` 边界用例。

##### RB-10 — `W12` 缺 `catch`/`acatch` 内嵌套匿名函数或 `NO_EXIT_CONTEXT` 边界的显式核验
- **文件锚点：** `src/compiler/internal/grammar.y`、`testsuite/single/tests/compiler/catch_break_inner.lpc`
- **说明：** `W12`（`eec4b67f`）已通过新用例确认直接 `while (1) { catch { break; } }` 在当前分支被拒且内部循环 `break` 正常；但在补齐 `F05`（`foreach` 内 `await`）与 `F10`（现代语法）修改 `grammar.y` 时，须顺手核验 `acatch { break; }` 与 `catch { (: ... :) }` 边界不被破坏。

---

## 三、第三轮（最终收口）全量 14 单元总账

合并 **10 项审计补齐/返工** 与 **8 个前序未完成单元**，整理为清晰、无返工依赖冲突的 **14 个原子收口单元**（全部完成后，原始 47 单元 + 第二轮 5 返工 + 本轮全部补齐 = **100% 完整收口，0 遗留、0 半成品**）：

| 阶段 | 单元 | 覆盖范围 | 说明 |
| --- | --- | --- | --- |
| **Stage A（安全与返工收口，4 单元）** | `S01` | `RB-01` + `RB-04` + `RB-06` | `F01` 多核读写锁+主线程限制、`X08` 64B 对齐+去死哈希重算、`X07` `pbkdf2` 上限+`buffer` 支持+严格 Base64 |
| | `S02` | `RB-05` + `RB-07` + `RB-09` | `X04` 接入真实 20 项 `lpc_vm_profile.h` 开关+主线程保护、`X03` 统一 `json_codec` 收口 `gateway.cc` + 实测、`F09` 极值浮点防截断 + `std/decimal.lpc` |
| | `S03` | `F02`（解卡） | WebSocket TLS **无断连热重载**（采用上游 `6e56d4e9` 新建 `lws_create_vhost()` 方案，旧连接不断、新连接即用新证书，保留主线程与主控鉴权） |
| | `S04` | `RB-03`（补完 `F06`） | 补齐 `efun`/`simul_efun` 驻留 + `recompile.cc` 具名 `FP_LOCAL` 热重载按名自动重绑（匿名闭包仍失效，回滚保旧绑定） |
| **Stage B（Promise/协程/回收/多核核心，4 单元）** | `S05` | `F04` + `RB-02`（重收口 `X02`） | 落地 C++ 内部 reaction + `promise_all`/`any`/`race`/`all_settled`/`promise_cancel`；同步根治 `X02` 关闭泄漏、真可取消定时器、支持 `body_owned` Promise 及修复死断言测试 |
| | `S06` | `F05` | `foreach` 内支持 `await`（协程帧所有权 `#1873`）+ `async_db_exec(h, sql)` 省回调返回 Promise（保留旧回调重载） |
| | `S07` | `X01` | 多核 Future 协程桥 `owner_await_promise(future_id, timeout_ms...)`（复用 `S05` 取消/定时器与 `owner_future_terminal_notifier`，保留旧 `owner_await()`，`#499`） |
| | `S08` | `F03` | 增量式自动 `reclaim_objects` 微秒切片预算（适配 `ReclaimQuiesceScope` 与 `promise_visit_reclaim_roots` `#2442`、`reclaim_object_unlinked`） |
| **Stage C（编译器/VM/数据库，4 单元）** | `S09` | `RB-08(F08)` | 补齐 `F08` 缺失的两项编译期诊断：`float -> int` 隐式截断告警（上游 `56964d9d`）+ `class Foo {} var;` 精准报错（上游 `3dcd9995`） |
| | `S10` | `F07` | VM 高频融合存储指令 `local_op`/`global_op`/`index_*_op`/`member_*_op`（严守 `W06`+`R0b` 保活与范围校验 + `portable-release` 前后实测基准） |
| | `S11` | `RB-08(F10)` | 补齐 `F10` 现代 LPC 语法：`&` 作为 `ref` 糖 + 反引号模板字符串 + 映射点号 `m.key` + 安全可选链 `?.`（手写 `lex.cc` + 重建 `grammar.autogen.*` + `generate_ebnf` + `lpc-syntax/test.mjs`） |
| | `S12` | `X06` | 数据库参数化查询 `db_exec(h, sql, params...)` + SQLite3/MySQL/Postgres 真实 `db_commit`/`db_rollback` + SQLite `busy_timeout(5000)`（本机 SQLite3 全量动态验证，MySQL/Postgres 标 `external-required`） |
| **Stage D（两个大文件架构拆分，2 单元）** | `S13` | `R04` | `owner.cc` 拆出 `owner_status.cc` + `owner_internal.h`（联动更新 `status-contract.py` 与白盒测试 0 删断言，51/51 冻结键）+ 拆 `owner_executor_contract.c` ≤1000 行并删 `check-docs.py` 豁免 |
| | `S14` | `R05` | 拆分 7,111 行 `gateway_session.cc` 为 `gateway_session.cc` + `gateway_future_watch.cc` + `gateway_room_batch.cc` + `gateway_session_internal.h`（同步白盒测试路径 0 删断言，51/51 冻结键） |
