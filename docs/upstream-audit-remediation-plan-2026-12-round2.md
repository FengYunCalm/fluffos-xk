# FluffOS_XK 2026-12 第二轮全量闭环执行方案（v8：返工纠偏 + 剩余 26 单元一镜到底）

> 状态：**待批准**（2026-12 第二轮终审可执行版 v8，面向独立新会话一镜到底实施）
> **对应审计台账：** [`docs/upstream-audit-findings-2026-12-round2.md`](upstream-audit-findings-2026-12-round2.md)
> **历史总台账与首轮方案（只读参照）：** [`docs/upstream-audit-findings-2026-12.md`](upstream-audit-findings-2026-12.md)、[`docs/upstream-audit-remediation-plan-2026-12.md`](upstream-audit-remediation-plan-2026-12.md)
> **起点基线：** `main` / `origin/main` = `2eedfea04fd7b527dbbf89dbf74a1ade2e8f4a9f`（已含首轮 21/47 单元的 22 次提交 `ea6db1b5..2eedfea0`）
> **只读旁仓：** `/home/mechrevo/projects/fluffos`（上游参考源，严禁写入或改分支）
> **本轮范围：** 共 **31 个原子执行单元** = **Phase 0（5 个返工纠偏单元 `R0a–R0e`）** + **Phase 2 剩余（3 个 P2 单元 `W12`/`W16`/`W17`）** + **Phase 3 全部（12 个上游高价值功能与前置重构单元 `F01`/`R03`/`F02–F11`）** + **Phase 4 全部（11 个私有原创与架构重构单元 `X01–X08`/`R02`/`R04–R05`）**。

---

## 0. 执行铁律、构建与门禁标准手册

### 0.1 资源与安全红线（WSL2 环境硬约束）

1. **只读资源检查（每次构建前执行）：**
   ```bash
   df -h / && free -h
   ```
   可用内存 `< 2 GiB` 时必须先清理可重建旧产物再构建；发现 `build-*` 或 `*evidence*` 超过 3 个时先运行 `tools/prune-artifacts.sh`。
2. **严格有界并行：**
   - 普通构建（`dev-debug`、`portable-release`、`ubsan`、`tsan`）：`--parallel 4`（严禁 `-j$(nproc)`）；
   - `asan` 预设构建：固定 `--parallel 2`；
   - 同一时刻只构建一个目录；构建期间不并行跑全量 `-ftest` 或 benchmark。
3. **绝对禁区：**
   - 严禁终止或重启机器上既有的 `driver` 进程，严禁覆盖其对应构建目录（项目记忆 `#2422`）；
   - 严禁对 `/home/mechrevo/projects/fluffos` 做任何写操作；
   - 严禁创建 tag/release、部署、强推（`git push --force`）或改写 `2eedfea0` 及之前已推送提交；
   - 严禁通过删断言、降门禁、关闭 FORTIFY/Sanitizer、或用假测试跳过失败项来“凑绿”。
4. **单单元 7 步强制闭环：**
   1. 读本单元对应详规 + 相关源码 + 直接调用者 + 既有白盒/黑盒测试；
   2. 写/跑 **Fail-first** 最小复现，保存修复前失败证据到 `audit-evidence/2026-12-remediation-r2/<UNIT>/`；
   3. 实施最小精准修复或增量实现（不顺手重构无关代码）；
   4. 若改动 `grammar.y`、关键字表、词法或 `tools/lpc-syntax/*`，必须立即同步重建 `grammar.autogen.cc/.h` 并运行 `generate_ebnf` + `node tools/lpc-syntax/test.mjs` + `python3 tools/build/test_regenerate_grammar.py`（项目记忆 `#2657`、`#3396`）；
   5. 定向构建并运行对应 Debug / ASan / UBSan / TSan（TSan 强制加 `setarch x86_64 -R`，项目记忆 `#3869`）与 LPC 回归；
   6. 跑齐 **5 项强制门禁**（全部必须真实通过，严禁漏跑格式检查）：
      - `python3 tools/style/check-format.py --paths <本单元改动的全部 C/C++ 文件>`（并在每阶段收尾补跑 `--base 2eedfea0`）；
      - `python3 tools/style/check-duplication.py`；
      - `python3 tools/docs/check-docs.py`；
      - `python3 tools/docs/status-contract.py --check`（51/51 冻结键 0 缺失）；
      - `git diff --check`；
   7. 保存修复后验证摘要到 `audit-evidence/2026-12-remediation-r2/<UNIT>/`（证据目录不要提交进 git，检查 `git status` 确认不被误暂存），精确暂存本单元源码/测试/文档，做 **1 次原子提交**。每完成一个 Phase（Phase 0 / Phase 2 / Phase 3 / Phase 4）即 `git push origin main`。

### 0.2 经过实测验证的标准命令（严禁编造目标名）

```bash
# 1. Debug 构建
cmake --preset dev-debug
cmake --build --preset dev-debug --target driver lpcc lpc_tests ofile_tests compile_arena_tests --parallel 4

# 2. ASan 构建（固定 --parallel 2）
cmake --preset asan
cmake --build --preset asan --target driver lpc_tests --parallel 2

# 3. UBSan 构建
cmake --preset ubsan
cmake --build --preset ubsan --target driver lpc_tests --parallel 4

# 4. TSan 构建与运行（WSL2 必须全程包 setarch x86_64 -R）
setarch x86_64 -R cmake --preset tsan
setarch x86_64 -R cmake --build --preset tsan --target driver lpc_tests --parallel 4
setarch x86_64 -R build-tsan/src/tests/lpc_tests --gtest_filter='...'

# 5. 定向 LPC 回归（必须经受管 runner，不裸跑）
python3 tools/testsuite/run-targeted.py \
  --driver build-dev-debug/bin/driver \
  --lpc-path single/tests/efuns/xxx.lpc \
  --artifact-dir audit-evidence/2026-12-remediation-r2/<UNIT>/after

# 6. 全量 LPC 套件（每阶段收尾必跑）
python3 tools/testsuite/run-targeted.py \
  --driver build-dev-debug/bin/driver \
  --artifact-dir audit-evidence/2026-12-remediation-r2/<PHASE>-full-lpc

# 7. 数据库专项（SQLite3）
cmake --build build-db-sqlite --target db_io_tests driver --parallel 4
build-db-sqlite/src/tests/db_io_tests --gtest_brief=1

# 8. trace / lpcc / file_io 专项（均为 CTest 条目名，不是编译目标名）
cmake --build --preset dev-debug --target driver trace_io_probe lpcc file_io_tests --parallel 4
ctest --test-dir build-dev-debug -R '^(trace_io_tests|lpcc_io_tests|file_io_tests)$' --output-on-failure

# 9. grammar / EBNF / JS 语法工具链同步
cmake --build --preset dev-debug --target generate_ebnf --parallel 4
node tools/lpc-syntax/test.mjs
python3 tools/build/test_regenerate_grammar.py
```

---

## 1. 全量 31 个执行单元总览表

### Phase 0 — 首轮审计返工纠偏（5 单元，`R0a–R0e`，最高优先级）

| 单元 | 对应问题 | 核心交付 | 必过验证 |
| --- | --- | --- | --- |
| **R0a** | `RA-01`、`RA-07` | 修复 `cycles.cc:227` 越界读（改 `f.idx + 1 < mapping_bucket_count(map)`）+ `clang-format` 修复 5 个违规 C++ 文件 | **ASan** 跑 `has_cycle.c` / `find_cycles` / `break_cycles` + `check-format.py --base ea6db1b5` 42/42 全绿 |
| **R0b** | `RA-02` | 补齐 `F_MAKE_REF` 写 `ref->parent_sv` + `kill_ref` 多 ref 安全解锁 + 修正 `audit_lvalue_safety.lpc`（`||`→`||=`、补 `&&=`/`??=` 及 `ref a[i][j]` 释放容器用例） | **ASan** 跑 `audit_lvalue_safety.lpc` + 全量 `operators/` + `check_memory` |
| **R0c** | `RA-03`、`RA-05`、`RA-06`、`RA-10(部分)` | 核实并修准 `destruct_object`/`f_destruct` 重入 ref 账目 + `json_value_is_lpc_safe` 深度护栏 + `mark_db_conn` 标记 SQLite 缓存数组 + `read_file` 防 `<=0` | **ASan** 跑 `audit_notify_destruct_flags.lpc`、`json_read_guards.lpc`、`db_io_tests` + `check_memory()` 零误报 |
| **R0d** | `RA-04` | 修复 `F_RINDEX` `T_BUFFER` `i >= size` 越界读 + 完整吸收上游 `ddabcc89` `f_terminal_colour()` 6 处根因修复 | **ASan** 跑 `buffer_rindex_zero` + `terminal_colour_fillout_wrap` + `terminal_colour_truncation` |
| **R0e** | `RA-08`、`RA-09`、`RA-10` | 落地真正的 `UA-26`（`L_TREE block` 作用域与 `current_type`、`CREATE_RETURN` 行号、`inc_open` 尾斜杠）+ 同步重建 `grammar.autogen.*` 与 `generate_ebnf` + `CompilerLocaleScope` `C` 快路径 + `UA-22` 65536+ 行回归测试 | `generate_ebnf` + `lpc-syntax/test.mjs` + `test_regenerate_grammar.py` + `lpc_tests` + 完整 LPC 套件全绿 |

### Phase 2 剩余 — P2 缺陷清零（3 单元，`W12`、`W16`、`W17`）

| 单元 | 对应问题 | 核心交付 | 必过验证 |
| --- | --- | --- | --- |
| **W12** | `UA-01`、`UA-15`、`UA-17` | `parse_my_rules` 残留状态清理 + `array.cc` `intersect_array(a,a)` 自别名修复 + `catch`/`acatch` `NO_EXIT_CONTEXT=0x200`（含重建 `grammar.autogen.*`/`generate_ebnf`） | ASan `lpc_tests` + parser/array/compiler 定向 LPC + `generate_ebnf` |
| **W16** | `UA-06`、`UA-11(构)`、`UA-19` | `websocket.cc` `fd < 0` 防护 + `PACKAGE_SOCKETS=OFF` / `package_api.h` / OpenSSL 4.x 静态加固 + 文档/测试小修补 | `-DPACKAGE_SOCKETS=OFF` 编译验证 + `test-websocket.py` + `check-docs.py` |
| **W17** | `UA-42`、`UA-43`、`UA-44` | `set_config()` 主线程限制 + `INT_FLAGS` 边界校验（上限类 `minValue=1`、启动期哈希表只读）+ MSSP `num[20]` + `uids` 释旧串 + `sha1.cc` 64 位位长 + `git rm src/svalue_json.cc` | Debug + UBSan `lpc_tests` + 全部 `set_config` 用例 |

### Phase 3 — 上游高价值功能吸收与前置重构（12 单元，`F01` → `R03` → `F02–F11`）

| 顺序 | 单元 | 对应项 | 核心交付 |
| --- | --- | --- | --- |
| 1 | **F01** | `UF-04`（彻底收口 `UA-21`） | `pluralize` 词典完整查表重写 + 受 `valid_pluralize` 保护的 `update_pluralize()` + 文档 |
| 2 | **R03** | `XR-03`（前置重构） | 在 `src/net/` 新建 `ws_common.h` / `ws_common.cc`，收敛 `ws_ascii.cc` 与 `ws_telnet.cc`（遵守 `#535` 与白盒入口保留） |
| 3 | **F02** | `UF-01` | 扩展 `sys_reload_tls()` 支持 `PORT_TYPE_WEBSOCKET` 在线换证不断连 + `test-websocket.py` 热重载用例 |
| 4 | **F03** | `UF-02` | 增量式自动 `reclaim_objects` 微秒切片预算（严格适配 `ReclaimQuiesceScope` 与 `promise_visit_reclaim_roots` `#2442`） |
| 5 | **F04** | `UF-03a` | `promise_all`/`promise_any`/`promise_race`/`promise_all_settled`/`promise_cancel` + 文档与测试 |
| 6 | **F05** | `UF-03b` | `foreach` 内支持 `await`（帧所有权 `#1873`）+ `async_db_exec(h, sql)` 省回调返回 Promise（保留旧重载） |
| 7 | **F06** | `UF-05` | 具名 `FP_LOCAL` 函数指针稳定身份（`==`/数组移除）与热重载按名重绑（匿名闭包仍失效；更新相关单测与设计文档） |
| 8 | **F07** | `UF-07` | VM 融合存储指令 `local_op`/`global_op`/`index_*_op`/`member_*_op`（严守 `W06`+`R0b` 保活语义）+ `portable-release` 实测基准 |
| 9 | **F08** | `UF-06`、`UF-09` | 编译期 `float->int` 隐式截断告警与空 class 报错（`#549`）+ 可选 master apply `inherit_program`/`include_file`（`#2269`/`#2440`） |
| 10 | **F09** | `UF-10` | `std/json.c` 升级（`null`→`undefined`、无损浮点、NaN/Inf→`null`）**联动** `core/json.cc` `json_encode_frozen` 无损浮点 + 新增 `std/decimal.c` |
| 11 | **F10** | `UF-08` | 现代 LPC 语法分两步（10a：`&` ref 糖/科学计数法/`%g`；10b：反引号模板串/映射点号/可选链 `?.`）+ 必跑 `grammar.autogen.*`、`generate_ebnf` 与 `lpc-syntax/test.mjs` |
| 12 | **F11** | `UF-11` | `lpcc` 顶层异常兜底安全退出 + 轻量诊断收口 + `lpcc_io_tests` |

### Phase 4 — 私有 Fork 原创能力与剩余架构重构（11 单元，`X01–X08`、`R02`、`R04–R05`）

| 顺序 | 单元 | 对应项 | 核心交付 |
| --- | --- | --- | --- |
| 1 | **X01** | `XF-01` | 多核 Future 协程桥 `owner_await_promise(future_id, timeout_ms...)`（保留旧 `owner_await()`，`#499`） |
| 2 | **X02** | `XF-03` | 可取消协程定时器 `async_sleep(ms)` / `promise_timeout(p, ms, reason...)`（`#529` self-pipe） |
| 3 | **X03** | `XF-02`+`XR-06` | 在 `src/packages/core/` 新建统一 `json_codec.h` / `json_codec.cc` 收口 `core/json.cc` 与 `gateway.cc` + 新增高速 `json_parse()` / `json_stringify()` + `portable-release` 实测对比 |
| 4 | **X04** | `XF-04` | 线上零开销 VM 聚合指标剖析 `lpc_vm_profile_control()` / `lpc_vm_profile_snapshot()`（20 项引擎指标 + `valid_vm_profile` 主线程鉴权） |
| 5 | **X05** | `XF-05` | 热更新只读预检 `recompile_object(ob, RECOMPILE_DRY_RUN)`（零替换零副作用 + 结构化报告） |
| 6 | **X06** | `XF-06` | `db_exec(h, sql, params...)` 参数化查询 + SQLite/MySQL/Postgres 真实 `db_commit`/`db_rollback` + SQLite `busy_timeout(5000)` |
| 7 | **X07** | `XF-07` | 现代密码学与编码 efun：`hmac`/`pbkdf2`/`crypto_equal`/`random_bytes`/`base64_encode`/`base64_decode`（复用 OpenSSL + RFC 标准向量测试） |
| 8 | **X08** | `XF-08` | 共享字符串表 64 分片锁（先截断再算哈希选分片 + `search_len`/`num_str_searches` 等计数全原子化 + 0..63 升序加锁）+ TSan 零竞争 + `portable-release` 实测对比 |
| 9 | **R02** | `XR-02` | 抽取统一 `vm_owner_dispatch_or_main()` 重构 strictly 限定的 5 处调用者（`heartbeat`/`call_out`/`dns`/`async`/`socket_efuns`，**禁碰 `gateway`/`comm`/`ed`**） |
| 10 | **R04** | `XR-04` | 在 `src/vm/internal/` 新建并拆离 `owner_status.cc` + `owner_internal.h`（联动更新 `status-contract.py` 与 `test_owner_gateway.cc`，51/51 冻结键 0 删断言）+ 拆 `owner_executor_contract.c` ≤1000 行并删 `check-docs.py` 豁免 |
| 11 | **R05** | `XR-05` | 拆分 7,111 行 `gateway_session.cc` 为 `gateway_session.cc` + `gateway_future_watch.cc` + `gateway_room_batch.cc` + `gateway_session_internal.h`（同步白盒测试路径，51/51 冻结键 0 删断言） |

---

## 2. Phase 0 逐单元精确执行规程（`R0a–R0e`）

### R0a — 修复 `cycles.cc` 堆越界读（`RA-01`）+ 5 文件格式门禁归零（`RA-07`）

- **改动文件：**
  - `src/packages/contrib/cycles.cc:227`：
    将 `while (f.node == nullptr && f.idx < static_cast<int>(mapping_bucket_count(map)))`
    改为 `while (f.node == nullptr && f.idx + 1 < static_cast<int>(mapping_bucket_count(map)))`
    （原因：`make_frame` 已加载 `bucket 0`，循环体先 `f.idx++` 再解引用 `map->table[f.idx]`，最后合法下标是 `mapping_bucket_count(map) - 1`）。
  - 格式化清零 5 个文件受影响行：`src/base/internal/log.cc`、`src/ofile.cc`、`src/vm/internal/base/interpret.cc`、`src/vm/internal/base/object.h`、`src/vm/internal/worker.cc`。
- **Fail-first：** 用现有 `build-asan/bin/driver` 运行 `single/tests/efuns/has_cycle.c`，确认修复前 ASan 报 `heap-buffer-overflow`（读 `map->table[table_size + 1]`）；同步运行 `python3 tools/style/check-format.py --base ea6db1b5` 记录 5 处失败。
- **验收：**
  - 重新编译 `build-asan`（`--parallel 2`）与 `build-dev-debug`，在 **ASan** 下跑通 `has_cycle.c`（增补空 mapping、多桶满分布 mapping、末桶自环 mapping 用例）、`find_cycles`、`break_cycles`；
  - `python3 tools/style/check-format.py --base ea6db1b5` 输出 42/42 通过、退出码 0。

### R0b — 补齐 `W06` 遗漏的 `F_MAKE_REF` `parent_sv` 保活、安全解锁与真回归测试（`RA-02`）

- **改动文件：**
  - `src/vm/internal/base/interpret.cc`：
    1. 在 `kill_ref()` 上方抽取上游 `a26a1e06` 的 `ref_locks_mapping(ref_t *r, mapping_t *m)` 与 `unlock_mapping_unless_held(ref_t *self, mapping_t *m)`：同时检查 `r->sv` 与 `r->parent_sv`，确认 `global_ref_list` 中没有其他存活 ref 锁定同一 mapping 时才 `unlock_mapping(m)`，且同一 ref 的 `sv`/`parent_sv` 指向同一 mapping 时只解锁一次；
    2. 在 `case F_MAKE_REF:`（`sp->type == T_LVALUE_BYTE || sp->type == T_LVALUE_CODEPOINT` 分支内部）：当 `ref->index_sv.type == T_LVALUE_CODEPOINT` 且 `lv_parent_type` 为 `T_ARRAY`/`T_CLASS`/`T_MAPPING` 且 `lv_parent != nullptr` 时，写入 `ref->parent_sv`（`type = lv_parent_type`, `subtype = 0`, `u.refed = lv_parent`），执行 `lv_parent->ref++`，若 `lv_parent_type == T_MAPPING` 则置位 `MAP_LOCKED`；
    3. 检查 `F_MAKE_REF` 在 `op != F_GLOBAL_LVALUE && op != F_LOCAL_LVALUE && op != F_REF_LVALUE` 时若 `lv_owner_type == 0`（如嵌套 `ref` 传参）不得解引用空 `lv_owner`。
  - `testsuite/single/tests/operators/audit_lvalue_safety.lpc`：
    1. 将第 46 行 `ga["slot"] || drop_the_array()` 修正为真正的 `ga["slot"] ||= drop_the_array()`，同时增加 `&&=`、`??=` 在 RHS 释放数组/mapping/class 容器的用例；
    2. 增加 `ref a[0][0]`、`ref m["k"][0]`、`ref c->s[0]` 传入子函数，子函数清空外层全局数组/mapping/class 并分配新映射复用节点池后，再读写 `ref` 字符的完整用例（参照上游 `crasher/ref_string_char_owner_freed.lpc`）；
    3. 增加同一 mapping 同时被两个 `ref` 锁定，先释放一个后另一个仍安全写而不破坏 mapping 节点的用例。
- **Fail-first：** 先加测试不改源码，在 **ASan** 下运行 `audit_lvalue_safety.lpc`，确认 `ref a[0][0]` 与 `ga["slot"] ||= drop()` 在修复前真实触发 ASan UAF 或断言失败。
- **验收：** Debug + **ASan** 均通过 `audit_lvalue_safety.lpc`、`testsuite/single/tests/operators/` 全量及 `check_memory()` 零泄漏零 ref 错报。

### R0c — 修正 `destruct_object` 重入引用账目（`RA-03`）+ `read_json` 深度护栏（`RA-05`）+ `mark_db_conn` 标记（`RA-06`）+ `read_file` 防护

- **改动文件：**
  - `src/vm/internal/simulate.cc:1164-1174` & `src/packages/core/efuns_main.cc:573-577`：
    - 先通读 `f_destruct()`、`destruct_object()` 及所有 C++ 内部调用点，核对“正常销毁 / 已销毁重调 `destruct(ob)` / `on_destruct()` 内重调 1 次与 5 次 `destruct(this_object())` / C++ 内部重入 `destruct_object(ob)`”时的 `ob->ref` 变化；
    - 确保 **`destruct_object(ob)` 自身不消费调用者栈引用**（`O_BEING_DESTRUCTED` 直接 `return;`，与 `O_DESTRUCTED` 一致，避免 C++ 内部重入少 1 次 ref 触发 UAF），而 `f_destruct()` 用 `pop_stack()` 或 `free_object` 正确平衡压栈的那 1 次引用（同时验证正常销毁路径是否会在 `destruct_object` 内减栈 ref，避免双重释放——以 `check_memory()` 与 ASan 实测为准，零猜测）。
  - `src/packages/core/json.cc:175-208`：`json_value_is_lpc_safe(const nlohmann::json &value, int depth = 0)` 增加 `if (depth > k_max_json_depth) return false;` 并在递归调用时传 `depth + 1`。
  - `src/packages/db/db.cc:741-748`：在 `mark_db_conn()` 中遍历 `db_conn_list[0..db_conn_alloc-1]`，对非 `DB_FLAG_EMPTY` 的 SQLite3 连接：若 `columns` 非空则 `columns->extra_ref++`；若 `rows` 非空则 `DO_MARK(rows, TAG_DB)` 且对 `0..nrows-1` 执行 `rows[i]->extra_ref++`（同时注意对 `rows[i]` 中元素是否需要递归由 `checkmemory.cc` 的 array mark 统一完成，按 `checkmemory.cc` 既有规则核对确认）。
  - `src/packages/core/file.cc:437`：`read_file()` 入口若 `read_file_max_size <= 0` 直接返回 `nullptr`，防止后续 `2 * static_cast<size_t>(read_file_max_size)` 下溢成超大 `std::vector` 分配。
- **Fail-first：**
  - 写 5 次重入 `destruct(this_object())` + `check_memory()` 测试与 C++ 内部重入测试；
  - 写嵌套 200 层 JSON（超过 `k_max_json_depth`）喂给 `read_json()` 测试；
  - 写 SQLite `db_exec("SELECT 1")` 后不关闭连接直接调 `check_memory()` 的 Debug 测试（修复前报 `Bad ref count for array`）。
- **验收：** Debug + ASan 运行 `audit_notify_destruct_flags.lpc`、`json_read_guards.lpc`、`db_io_tests`（`build-db-sqlite`）+ `check_memory()` 全绿。

### R0d — 补齐 `W07` 漏修的 `F_RINDEX` 缓冲越界读与完整 `terminal_colour()` 修复（`RA-04`）

- **改动文件：**
  - `src/vm/internal/base/interpret.cc:4131`：将 `if ((i > sp->u.buf->size) || (i < 0))` 改为 `if ((i >= sp->u.buf->size) || (i < 0))`。
  - `src/packages/contrib/contrib.cc:585-1080`：完整对照只读旁仓 `/home/mechrevo/projects/fluffos` 提交 `ddabcc89` 的 `f_terminal_colour()` 修复：
    1. `j`、`col`、`start`、`space`、`endpad` 全部升级为 `LPC_INT`；
    2. `wrap` 钳制改为 `wrap_limit = 16 * static_cast<LPC_INT>(max_string_length) + 16`（同时兼容正负 `wrap` 与 `-wrap` 防溢出）；
    3. 补齐 `truncated`、`indent_owed`、宽字符跨 wrap 列在 size pass 与 composition pass 一致计入 fill-out padding、制表符 `\t` 负 `endpad` 钳零（`tc_fill_out`）、截断时不劈开多字节 UTF-8 序列、空余断行不计无用 `indent`；
    4. 同时核查 `f_roll_MdN()`、`f_repeat_string()`、`get_config_item()` 已修部分无退化。
- **Fail-first：**
  - 运行 `allocate_buffer(3)[<0]` 确认修复前不报错且 ASan 报越界读；
  - 移植上游 `terminal_colour_fillout_wrap.lpc` 与 `terminal_colour_truncation.lpc`（含 `terminal_colour("aaaa中b", ([]), -5)`、制表符超 wrap、超 `max_string_length` UTF-8 逐字节截断扫描），确认修复前触发 `Length miscalculated` / ASan 堆越界写。
- **验收：** Debug + **ASan** 均通过新增测试与全部 `contrib` / `operators` 测试。

### R0e — 补齐真 `UA-26`、`grammar.autogen.*` + `generate_ebnf` 同步、`CompilerLocaleScope` 快路径与 `UA-22` 核销回归（`RA-08`/`RA-09`/`RA-10`）

- **改动文件：**
  - `src/compiler/internal/grammar.y`：
    1. `L_TREE block`（第 3104 行）：参照上游 `1a0b118d`，保存/恢复 `current_type` 并对 `$2.num` 执行 `pop_n_locals($2.num)`；
    2. 显式 `L_RETURN` 规则（第 2255-2285 行）与函数包装节点：参照上游 `06d23cfb`，给显式 `return;` / `return <expr>;` 盖真实行号（保留 `CREATE_RETURN` 自身对隐式返回的默认行为），修复头文件首函数纯常量返回行号归属到 line 0 的问题；
  - `src/compiler/internal/lex.cc:1122-1165`（`inc_open`）：参照上游 `e92b5cf2`，拼接 `inc_path[i]` 与 `name` 时若目录已有尾斜杠不追加重复 `/`，仅在文件成功打开后规范化返回给 `include_list()` 的名字，**严格保留传入 `valid_read` 的原始拼写**（遵守项目记忆 `#2440`）；
  - `src/compiler/internal/compiler.cc:65-145`（`CompilerLocaleScope`）：构造时检查当前 locale 是否已为 `"C"` 或 `"POSIX"`，若已是则跳过 `newlocale`/`uselocale`（析构时同步跳过），保持 `TestAuditCompilerLocaleIsolation` 100% 通过；
  - 重建并同步 `src/compiler/internal/grammar.autogen.cc`、`src/compiler/internal/grammar.autogen.h`（覆盖 `W10` 与本单元全部 `grammar.y` 变更），运行 `generate_ebnf` 同步 `grammar.ebnf` / `lpc-grammar.json` / `lpc.tmLanguage.json`；
  - 在 `src/tests/test_lpc_compiler.cc` 补齐：(1) `UA-26` 三项测试（`__TREE__ {}` 作用域/类型、头文件首函数 `return 1;` 行号、尾斜杠 include 目录）；(2) `UA-22` 核销防退化测试（编译 >65536 行源码并在第 65600 行取 `get_explicit_line_number_info` 验证行号精确无回绕）。
- **验收：**
  - `cmake --build --preset dev-debug --target generate_ebnf --parallel 4`；
  - `node tools/lpc-syntax/test.mjs` 通过；
  - `python3 tools/build/test_regenerate_grammar.py` 通过；
  - **Phase 0 收尾全量验收：** `lpc_tests` 全绿 + **全量 LPC testsuite（`run-targeted.py`）0 失败 0 跳过** + `check-format.py --base ea6db1b5` 全绿 → 推送 `origin/main`。

---

## 3. Phase 2 剩余（`W12`、`W16`、`W17`）、Phase 3（12 单元）与 Phase 4（11 单元）执行要点

> **详细接口签名、文件清单、白盒防撞锚点、同步文档要求与验收口径直接继承 [`docs/upstream-audit-remediation-plan-2026-12.md`](upstream-audit-remediation-plan-2026-12.md) 第 3、4、5 节，并在以下关键点执行 v8 强化约束：**

### 3.1 Phase 2 剩余（3 单元，完成后全量推送 `origin/main`）

1. **`W12`（`UA-01`、`UA-15`、`UA-17`）：**
   - `src/packages/parser/parser.cc:3492`：`f_parse_my_rules()` 入口清零 `found_level` 等残留状态（参照上游 `02b5f75a`）；
   - `src/vm/internal/base/array.cc`：`intersect_array(a, a)` 与 `union_array(a, a)` 自别名防引用计数归零泄漏（参照上游 `ddabcc89`）；
   - `src/compiler/internal/compiler.h`（空位 `NO_EXIT_CONTEXT = 0x200`）、`grammar.y`、`generate.cc`：禁止在 `catch`/`acatch` 内部用 `break`/`continue` 逃逸错误捕获上下文而不误伤内部函数指针；
   - **因改动 `grammar.y`，本单元内必须同步重建 `grammar.autogen.*` + `generate_ebnf` + `node tools/lpc-syntax/test.mjs` + `test_regenerate_grammar.py`！**
2. **`W16`（`UA-06`、`UA-11`、`UA-19`）：**
   - `src/net/websocket.cc` 注册 libevent/读写前校验 `fd < 0`；
   - `src/base/package_api.h` 改为 `#if defined(PACKAGE_SOCKETS) || defined(PACKAGE_EXTERNAL)`、`src/CMakeLists.txt` WIN32 静态 OpenSSL 4.x 补 `ws2_32 crypt32 bcrypt`、`docs/efun/calls/query_shadowing.md` 修正、`testsuite/single/tests/efuns/hash.c` 无 SM3 优雅跳过；
   - 本机额外验证 `-DPACKAGE_SOCKETS=OFF` 可配置并编通 `driver`（完事清理临时目录）；Windows OpenSSL 4.x 明确标为 `external-required`。
3. **`W17`（`UA-42`、`UA-43`、`UA-44`）：**
   - `src/base/internal/rc.cc` & `src/packages/core/rc.cc`：`f_set_config()` 强制主线程校验 + 按 `INT_FLAGS` 范围校验（尺寸/上限类 `minValue = 1` 兼容 `error_handler_mapping_size.lpc` 的 `set_config(269, 1)`，启动期哈希表项 `__SHARED_STRING_HASH_TABLE_SIZE__`/`__OBJECT_HASH_TABLE_SIZE__`/`__LIVING_HASH_TABLE_SIZE__` 及 `__MAX_LOCAL_VARIABLES__` 运行时只读拒绝修改）；
   - `src/packages/core/mssp.cc:71`：`char num[5]` 改为 `char num[20]`；
   - `src/packages/uids/uids.cc:154,166`：`set_root_uid`/`set_backbone_uid` 重设前先 `free_string()` 旧名称；
   - `src/packages/sha1/sha1.cc:65-86`：`uint64_t bit_len = static_cast<uint64_t>(input_length) * 8` 写完整 8 字节大端位长；
   - `git rm src/svalue_json.cc`；
   - **Phase 2 收尾全量验收：** Debug + UBSan `lpc_tests` + 全量 LPC testsuite + 5 项门禁全绿 → 推送 `origin/main`。

### 3.2 Phase 3（12 单元：`F01` → `R03` → `F02` → `F03` → `F04` → `F05` → `F06` → `F07` → `F08` → `F09` → `F10` → `F11`）

- 严格按此顺序执行（`R03` 必须在 `F02` 前、`F01` 彻底重写 `pluralize` 并加 `update_pluralize`、`F07` 严守 `W06`+`R0b` 保活与范围校验、`F09` 同步 `std/json.c` 与 `core/json.cc` 无损浮点格式、`F10` 改动 `lex.cc`/`grammar.y` 后必重建 `grammar.autogen.*` + `generate_ebnf` + `lpc-syntax/test.mjs`）；
- 每个新增或改签名的 efun / master apply 必须在同一单元同步写齐 `docs/efun/` 或 `docs/apply/master/` 下对应文档并过 `check-docs.py`；
- `F07` 必须在 `portable-release` 下跑前后对比基准并记录真实数字；
- **Phase 3 收尾全量验收：** Debug + ASan `lpc_tests` + 全量 LPC testsuite + `test-websocket.py` + `lpcc_io_tests` + 5 项门禁全绿 → 推送 `origin/main`。

### 3.3 Phase 4（11 单元：`X01` → `X02` → `X03` → `X04` → `X05` → `X06` → `X07` → `X08` → `R02` → `R04` → `R05`）

- **`X01` / `X02`：** 严格遵守 `#499`（worker 不改普通 LPC 引用）与 `#529`（worker 定时器走 self-pipe 物化），TSan（`setarch x86_64 -R`）零数据竞争；
- **`X03`：** 统一 `json_codec.h/.cc`（整合 `W00a` 桶遍历、`W00d`+`R0c` 深度/长度/NUL 护栏、`F09` 无损浮点），保留 `gateway.cc` 白盒锚点，`portable-release` 实测 `json_parse`/`json_stringify` vs `std/json.c` 加速比；
- **`X04`：** 暴露既有 20 项 VM 聚合指标，不虚标单函数火焰图，主线程+`valid_vm_profile` 鉴权；
- **`X05`：** `RECOMPILE_DRY_RUN` 零替换、零变量修改、零函数指针改写；
- **`X06`：** 参数化绑定 + 三后端 `commit`/`rollback` + SQLite `busy_timeout(5000)`；同步维护 `mark_db_conn`（见 `R0c`）与 `db_io_tests`；无真实 MySQL/Postgres 实例时标 `external-required`；
- **`X07`：** 复用 OpenSSL，RFC 4231/6070/4648 标准向量逐条断言，不覆盖既有 `base64encode`/`base64decode`；
- **`X08`：** 64 分片锁强制执行“先截断再算哈希选分片 + 全部全局计数原子化 + 0..63 升序锁全表”，TSan（`setarch x86_64 -R`）8 线程压测零竞争 + `portable-release` 前后实测吞吐；
- **`R02`：** 严限 5 个调用者，严禁触碰 `gateway`/`comm`/`ed` 白盒直派路径；
- **`R04` / `R05`：** 拆 `owner_status.cc`（仅拆此一文件）与拆 `gateway_session.cc` 为 3 模块；强制同步更新 `tools/docs/status-contract.py` `SCOPED_FILES` 及 `src/tests/test_owner_gateway.cc`/`test_lpc_owner.cc` 白盒源码读取列表，**0 删断言**，`status-contract.py --check` 保持 51/51 冻结键 0 缺失；`R04` 同步拆分 `owner_executor_contract.c` ≤1000 行并从 `tools/docs/check-docs.py` 删除其 `_LPC_TEST_SIZE_BASELINE` 豁免；
- **Phase 4 最终收尾全量验收：** Debug + ASan + TSan（`setarch x86_64 -R`）核心测试 + `db_io_tests` + `ofile_tests` + `file_io_tests` + `lpcc_io_tests` + `trace_io_tests` + 全量 LPC testsuite（0 失败 0 跳过）+ `check-format.py --base ea6db1b5` + `check-duplication.py` + `check-docs.py` + `status-contract.py --check`（51/51）+ `git diff --check` 全绿 → 推送 `origin/main`。

---

## 4. 全量交叉闭环核对（确认 0 遗漏、0 重复）

- **审计新发现 11 项返工（`RA-01..RA-11`）：**
  `RA-01`(`R0a`)、`RA-02`(`R0b`)、`RA-03`(`R0c`)、`RA-04`(`R0d`)、`RA-05`(`R0c`)、`RA-06`(`R0c`)、`RA-07`(`R0a`)、`RA-08`(`R0e`)、`RA-09`(`R0e`)、`RA-10`(`R0e`)、`RA-11`(0.1 节强制门禁与证据纪律) → **11/11**。
- **首轮剩余 26 单元：**
  Phase 2 剩余 3 单元（`W12`、`W16`、`W17`）+ Phase 3 全部 12 单元（`F01`、`R03`、`F02..F11`）+ Phase 4 全部 11 单元（`X01..X08`、`R02`、`R04`、`R05`）→ **26/26**。
- **本轮总计：** `5 + 3 + 12 + 11 = 31` 个原子执行单元；全部完成后，原始 47 单元 + 本轮 5 返工单元全部闭环（含 `UA-22` 正式核销与回归护栏）。
