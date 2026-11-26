# FluffOS_XK 全量整改、功能增强与架构重构方案（v7 — 2026-12 终审可执行版）

> 状态：**待批准**（2026-12，终审可执行版）。对应台账见 [`docs/upstream-audit-findings-2026-12.md`](upstream-audit-findings-2026-12.md)。
>
> **计划挂靠与边界说明：**
> 1. 既有 [`docs/archive/plans/project-modernization-plan-2026-10.md`](archive/plans/project-modernization-plan-2026-10.md) 与 [`docs/refactor-plan-2026-11.md`](refactor-plan-2026-11.md) 均为已收口历史周期计划；本方案作为 **2026-12 新周期统一执行主线**，不并行维护两套路线。
> 2. **已证实事实 vs 待实测边界：** 全部 44 项缺陷（UA-01..UA-44）当前为**静态源码确认**，尚未执行任何动态 Fail-first 复现或构建；文中涉及的性能增幅（F07、X03、X08）为上游参考值或预期目标，均待本机 `portable-release` 实测确认；Windows / OpenSSL 4.x（W16）与外部 MySQL / Postgres 实例（W03/X06）在本机 WSL2 环境下如无对应真实依赖，按“静态核验 + 本机 SQLite/桩测试 + 外部环境待验”明确记录，绝不以模拟替代真实环境证据。
> 3. **安全红线：** 未经明确批准不改任何源码/测试/构建产物；绝不触碰 `/home/mechrevo/projects/fluffos` 旁仓工作树，不终止/重启机器上既有的 driver 进程。
> 4. **范围承诺（与台账 100% 严格对齐）：**
>    - **Phase 1（17 单元，`W00a–W00g` + `W01–W10`）：** **严格清零全部 28 项 P1 高危缺陷**（含 UA-21 崩溃最小止血），不含任何 P2 混入；
>    - **Phase 2（7 单元，`W11–W17`）：** **严格清零全部 16 项 P2 边界、止血与构建加固**（含 UA-15 数组自别名修复）；
>    - **Phase 3（12 单元，`F01`、`R03`、`F02–F11`）：** **11 项上游高价值功能** + 前置 `R03`（先收敛 WebSocket 公共层再叠 `F02` TLS 热重载，避免重复返工）；
>    - **Phase 4（11 单元，`X01–X08`、`R02`、`R04–R05`）：** **8 项私有 fork 原创能力** + **3 项剩余架构重构**（另 3 项重构：`XR-01` 已并入 `W00a`、`XR-03` 前置为 `R03`、`XR-06` 已并入 `X03`）；
>    - **合计：47 个独立可验证、可原子回滚的执行单元**，覆盖 **44 项缺陷 + 19 项功能 + 6 项硬重构**，全仓 100% 闭环。

---

## 0. 执行前置纪律与标准化命令手册（每单元必守）

执行任何单元前，必须按本节精确命令模板操作，**严禁猜造构建目标名或脚本参数**。

### 0.1 资源检查与预设规范（WSL2 硬约束）

```bash
# 1. 构建前检查磁盘与内存（可用内存 < 2 GiB 时先停止无关进程并运行 tools/prune-artifacts.sh）
df -h / && free -h

# 2. 预设与并行上限（禁止 -j$(nproc)；同一时刻只运行一个构建目录）
#    - dev-debug        -> build-dev-debug/        (--parallel 4)
#    - portable-release -> build-portable-release/ (--parallel 4)
#    - asan             -> build-asan/             (--parallel 2，强制低并行)
#    - ubsan            -> build-ubsan/            (--parallel 4)
#    - tsan             -> build-tsan/             (--parallel 4；WSL2 下所有运行与测试枚举必须加 setarch x86_64 -R)
cmake --preset dev-debug
```

### 0.2 仓库真实存在的构建目标与运行命令对照表（已核实 `src/CMakeLists.txt` & `src/tests/CMakeLists.txt`）

> **注意：** 以下仅列仓库实际注册的 CMake 构建目标与 CTest 条目，**区分“可编译目标”与“仅 CTest 条目”**。

| 名称 | 类型 | 精确构建命令 | 精确运行命令 |
| --- | --- | --- | --- |
| `driver` / `lpcc` / `o2json` / `json2o` / `symbol` | 可编译二进制 | `cmake --build --preset dev-debug --target driver lpcc o2json json2o --parallel 4` | 位于 `build-dev-debug/bin/` |
| `lpc_tests` | 可编译 GTest 二进制 | `cmake --build --preset dev-debug --target lpc_tests --parallel 4` | `python3 tools/testsuite/run-targeted.py --build-dir build-dev-debug --gtest-filter 'DriverTest.<Case>' --evidence-root <ev>` |
| `ofile_tests` | 可编译 GTest 二进制 | `cmake --build --preset dev-debug --target ofile_tests --parallel 4` | `build-dev-debug/src/tests/ofile_tests --gtest_filter='*'`（TSan 须前置 `setarch x86_64 -R`） |
| `db_io_tests` | 可编译 GTest 二进制（含 `--wrap=sqlite3_finalize`） | `cmake --build --preset dev-debug --target db_io_tests --parallel 4` | `build-dev-debug/src/tests/db_io_tests --gtest_filter='*'` |
| `file_io_tests` | 可编译 GTest 二进制（含 `--wrap=gzopen/gzread/gzclose`） | `cmake --build --preset dev-debug --target file_io_tests --parallel 4` | `build-dev-debug/src/tests/file_io_tests --gtest_filter='*'` |
| `compile_arena_tests` | 可编译 GTest 二进制 | `cmake --build --preset dev-debug --target compile_arena_tests --parallel 4` | `build-dev-debug/src/tests/compile_arena_tests` |
| `object_store_tests` | 可编译 GTest 二进制 | `cmake --build --preset dev-debug --target object_store_tests --parallel 4` | `build-dev-debug/src/tests/object_store_tests` |
| `test_lpc_gateway_wire` | 可编译 GTest 二进制 | `cmake --build --preset dev-debug --target test_lpc_gateway_wire --parallel 4` | `build-dev-debug/src/tests/test_lpc_gateway_wire` |
| `owner_runtime_bench` | 可编译压测二进制 | `cmake --build --preset portable-release --target owner_runtime_bench --parallel 4` | `build-portable-release/src/tests/owner_runtime_bench` |
| `trace_io_probe` + `trace_io_tests` | `trace_io_probe`/`driver` 为可编译目标；`trace_io_tests` 为 **CTest 条目** | `cmake --build --preset dev-debug --target driver trace_io_probe --parallel 4` | `ctest --test-dir build-dev-debug -R '^trace_io_tests$' --output-on-failure` |
| `lpcc_io_tests` | `lpcc` 为可编译目标；`lpcc_io_tests` 为 **CTest 条目** | `cmake --build --preset dev-debug --target lpcc --parallel 4` | `ctest --test-dir build-dev-debug -R '^lpcc_io_tests$' --output-on-failure` |
| `generate_ebnf` | 可构建生成目标 | `cmake --build --preset dev-debug --target generate_ebnf --parallel 4` | 同步 `grammar.ebnf` / `lpc-grammar.json` / `lpc.tmLanguage.json`，并运行 `node tools/lpc-syntax/test.mjs` |
| 定向 LPC 测试 | Python 隔离监督运行器 | 先编 `driver` | `python3 tools/testsuite/run-targeted.py --build-dir build-dev-debug --lpc-path single/tests/<path> --evidence-root <ev>` |
| 完整 LPC 测试套 | 必须在 `testsuite/` 下运行 | 先编 `driver` | `(cd testsuite && ../build-dev-debug/bin/driver etc/config.test -ftest)` |
| WebSocket 协议测试 | Python 测试脚本 | 先编 `driver` | `python3 tools/testsuite/test-websocket.py --driver build-dev-debug/bin/driver --testsuite testsuite`（先 `--help` 核对可选 TLS 参数） |
| TSan 配置与运行 | 必须包裹 `setarch x86_64 -R` | `setarch x86_64 -R cmake --preset tsan && setarch x86_64 -R cmake --build --preset tsan --target <targets> --parallel 4` | `setarch x86_64 -R <binary> --gtest_filter='...'` 或 `setarch x86_64 -R ctest --test-dir build-tsan -R <pat> --output-on-failure` |

> **关于 `src/vm/internal/otable_test.cc`：** 经核实，`src/CMakeLists.txt` 仅将其加入未使用的 `TEST_SRC` 变量，**并未注册任何名为 `otable_test` 的可执行目标**。因此 W00g **不得**假设存在 `otable_test` 目标，必须改为在 `lpc_tests`（`DriverTest` 或新增 `OtableTest` 套件）中直接加入回归测试。

### 0.3 单单元标准闭环与强制门禁

每单元严格按以下 6 步串行执行；任何一步失败即暂停该单元、保留证据、查清根因，不跳步、不凑合：

1. **读调用者与契约：** 读目标文件、直接调用者及本方案标明的白盒测试锚点。
2. **Fail-first：** 先新增/运行能稳定暴露缺陷或旧契约缺失的最小测试，留存失败证据。
3. **最小实现：** 按设计边界修改代码；保留外部契约与必要安全边界，不顺手重构无关代码。
4. **验证：** 执行该单元规定的 Debug / ASan / UBSan / TSan / LPC / 工具测试。
5. **提交前 5 项门禁（全部必须通过）：**
   ```bash
   # 门禁 1：diff 格式（空白/换行）
   git diff --check
   # 门禁 2：C++ 格式化检查（必须传 --paths 或 --base，无参数会直接报错退出！）
   python3 tools/style/check-format.py --paths <本单元改动的所有 .cc/.h 文件>
   # 门禁 3：重复率基线检查
   python3 tools/style/check-duplication.py
   # 门禁 4：文档与测试行数/链接一致性检查
   python3 tools/docs/check-docs.py
   # 门禁 5：51 个冻结状态键契约检查（凡涉及 owner / object_store / gateway 状态键时必跑）
   python3 tools/docs/status-contract.py --check
   ```
6. **原子提交：** 每单元一次独立原子 commit，commit message 以单元编号开头（如 `W00a: fix off-by-one mapping bucket iteration across 6 modules`），不含构建产物与临时证据目录。

---

## 1. 总览执行顺序与严格对应关系（47 单元，4 阶段）

### Phase 1 — P1 高危缺陷清零（17 单元，严格覆盖全部 28 项 P1，0 遗漏、0 P2 混入）

| 单元 | 覆盖缺陷（全为 P1） | 依赖 | 核心目标与防踩坑要点 |
| --- | --- | --- | --- |
| **W00a** | **UA-29** + **XR-01** | 无 | 修复全仓 6 处核心 + `dwlib.cc` 2 处 `table_size` 漏桶/误用，引入 `mapping_bucket_count()` / `for_each_mapping_entry()` 安全助手 |
| **W00b** | **UA-30** | W00a | 修复 `json_encode_frozen()` 非有限浮点输出非法 `nan`/`inf`（**保持 `%g` 与 `std/json.c` 一致**，无损格式延后至 F09 联动切换） |
| **W00c** | **UA-31、UA-32** | 无 | 修复 `vm_worker` 异步结果表无界内存泄漏 + `port.cc` `random()`/`secure_random()` 多核静态引擎 Data Race |
| **W00d** | **UA-33、UA-35** | W00a | 修复 `json2o` buffer 还原 `value.size()` 恒为 `1` 堆溢出 + `read_json()` 补齐配置上限与嵌入 NUL 护栏 |
| **W00e** | **UA-36、UA-37** | 无 | 修复 `read_file()` 扩容堆溢出与多线程踩踏（**保留 `gzopen`/`gzread`/`gzclose` 以维持 `file_io_tests` 挂钩**）+ `log.cc` 多线程日志互斥与句柄泄漏 |
| **W00f** | **UA-38** | 无 | 修复 `sort_array`/`regexp`/`custom_crypt`/`uids`/`dumpstat` 5 模块多核静态状态 Data Race |
| **W00g** | **UA-39、UA-40、UA-41** | 无 | 修复空 class 负分配下溢 + `otable` `basename("")` 越界读 + `encoding.cc` 空 buffer 报错与超长上限校验 |
| **W01** | **UA-12** | 无 | 拆离 `O_HEART_BEAT`/`O_DESTRUCT_NOTIFY` 位冲突（分新空位 `0x20u`）+ 析构回调重入循环防护 |
| **W02** | **UA-03** | 无 | 修复 `async.cc` 异步数据库失败路径释放已持有的 `function_to_call_t` |
| **W03** | **UA-04、UA-05、UA-27、UA-34** | 无 | `db.cc` 锁保护 + SQLite 空路径拒入 + 单次 `prepare_v2` 消除双执行并正确返回错误 + Postgres 读行越界修复（含多语句策略与 `db_io_tests` 计数对齐） |
| **W04** | **UA-07** | 无 | `socket_efuns.cc` 关闭回调重入复用槽位防护（新空位 `S_CLOSING = 0x1000`，兼顾多核异步派发与主线程同步回退） |
| **W05** | **UA-08** | 无 | `comm.cc` 登录/shadow/prompt 回调销毁 `interactive_t` 后 UAF 修复 + 登录失败早退泄漏 `master_ob` 引用修复 |
| **W06** | **UA-20** | 无 | VM 解释器 5 处高危内存安全漏洞（临时 class UAF、逻辑赋值 UAF+字节 `0` 错判、切片扩容越界写、空上下文范围赋值泄漏、容器字符串字符引用未保活） |
| **W07** | **UA-13、UA-21（止血）** | W06 | `terminal_colour` 越界/宽字符/UTF-8 修复 + 4 处 `int`→`LPC_INT` 截断 + `pluralize` P1 崩溃最小止血（保证 Phase 1 结束后 0 残留 P1） |
| **W08** | **UA-14** | W06 | 比较运算右侧 `T_CLASS` 时 `1 << T_CLASS` 越界位移 UB 修复 |
| **W09** | **UA-22、UA-23** | 无 | 编译器 >65535 行行号溢出与错位修复 + 3 处编译器崩溃（栈下溢、清理空洞、空 class Debug 崩溃） |
| **W10** | **UA-24、UA-25** | W09 | 局部变量上限锁死单字节 255（保留 `__MAX_LOCAL_VARIABLES__` 编号防旧配置报错）+ `return` 补齐 `int`/`float` 声明类型强制转换 |

### Phase 2 — P2 边界、性能止血与构建加固（7 单元，严格覆盖全部 16 项 P2，0 遗漏）

| 单元 | 覆盖缺陷（全为 P2） | 依赖 | 核心目标与防踩坑要点 |
| --- | --- | --- | --- |
| **W11** | **UA-28** | W01 | `clean_up` 定时清理前屏蔽 `lazy_resets`，根治每 5 分钟全服延迟重置“假唤醒”卡顿 |
| **W12** | **UA-01、UA-15、UA-17** | W06 | `parse_my_rules` 残留状态清理 + `array.cc` 自交/自并引用泄漏修复 + `catch`/`acatch` 循环与函数指针错误捕获范围修复（`NO_EXIT_CONTEXT = 0x200`） |
| **W13** | **UA-09、UA-10、UA-16** | 无 | 配置行缓冲扩大至 4096 字节 + 启动固定 `LC_ALL=C`（**保留 `ScopedCLocale` 且已是 C 时零开销跳过，不破坏跨线程 locale 测试**） |
| **W14** | **UA-18、UA-26** | 无 | `master` 路径双斜杠规范化 + `format.sh` 空目录安全与字符串拼接修正 |
| **W15** | **UA-02** | 无 | 反汇编工具 `disassembler.cc` 修复 64 位循环常量步进（`sizeof(LPC_INT)`） |
| **W16** | **UA-06、UA-11（构建）、UA-19** | 无 | WebSocket `fd < 0` 防护 + Windows OpenSSL 4.x 与无 sockets 构建修复 + 文档小缺口补齐 |
| **W17** | **UA-42、UA-43、UA-44** | W00f、W10 | `set_config()` 主线程限制 + 合理边界校验（上限类 `minValue = 1` 兼容旧测试，锁死哈希表运行时不可篡改）+ MSSP `num[16]` + UID 旧串释放 + SHA1 64 位无符号位长 + `git rm src/svalue_json.cc` |

### Phase 3 — 上游高价值功能吸收（12 单元：`F01` + 前置重构 `R03` + `F02–F11`）

> **顺序优化决策：** 将架构重构 **`R03`（抽取 WebSocket 公共层 `ws_common.cc`）** 前置到 **`F02`（WebSocket TLS 热重载）** 之前执行，避免先在两份重复文件里写一遍热重载、到 Phase 4 再合并返工。

| 单元 | 覆盖项 | 依赖 | 核心目标 |
| --- | --- | --- | --- |
| **F01** | **UF-04**（并彻底收口 UA-21） | W07 | `pluralize` 词典完整重写 + 受 `valid_pluralize` 主控授权保护的 `update_pluralize()` |
| **R03** | **XR-03** | W16 | 抽取 `ws_common.h` / `ws_common.cc`（位于 `src/net/`）合并 `ws_ascii.cc` 与 `ws_telnet.cc` 公共缓冲/销毁逻辑（保留两文件关键入口以维持白盒测试） |
| **F02** | **UF-01** | R03 | 在 `ws_common` 单一路径上落地 WebSocket TLS 不停机热重载（接入 `sys_reload_tls()` 主线程与 `valid_sys_reload_tls` 授权门禁） |
| **F03** | **UF-02** | W01 | 增量式 `reclaim_objects` 微秒时间切片，消除全服 30–60 秒停顿（严格适配本地 `ReclaimQuiesceScope` 与 `promise_visit_reclaim_roots`） |
| **F04** | **UF-03a** | W02 | Promise 组合器 `promise_all`/`any`/`race`/`all_settled` + `promise_cancel` |
| **F05** | **UF-03b** | F04、W03 | `foreach` 内支持 `await` + `async_db_exec` 省略回调时返回 Promise（保留旧回调模式 100% 兼容） |
| **F06** | **UF-05** | W01 | 具名函数指针稳定身份（`==`/数组减法）+ 热重载自动重绑（**显式升级既有热重载契约与测试：命名指针按名重绑、匿名闭包仍失效**） |
| **F07** | **UF-07** | W06、W08 | 高频赋值与自增 VM 融合存储指令（目标提速 15%–20%，待 `portable-release` 前后实测确认） |
| **F08** | **UF-06、UF-09** | W09、W10 | 编译期 `int *= float` 截断告警与空 class 报错 + `inherit_program`/`include_file` 依赖追踪钩子 |
| **F09** | **UF-10** | W00b | `std/json.c` `null`/无损浮点升级并**同步切换 `json_encode_frozen()` 无损浮点格式** + 纯 LPC 定点数库 `std/decimal` |
| **F10** | **UF-08** | W09、W10、F07 | 现代 LPC 语法分两步（`&` 简写/科学计数法/`%g` → 模板字符串/映射点号/可选链 `?.`）+ 必跑 `generate_ebnf` 与 JS 语法工具链单测 |
| **F11** | **UF-11** | W09 | `lpcc` 顶层异常兜底与轻量诊断收口 |

### Phase 4 — 私有 Fork 原创功能与剩余硬重构（11 单元：`X01–X08`、`R02`、`R04–R05`）

| 单元 | 覆盖项 | 依赖 | 核心目标 |
| --- | --- | --- | --- |
| **X01** | **XF-01** | F04 | `owner_await_promise(future_id, timeout_ms?)` — 打通多核 Future 与 Promise 协程 `await`，100% 保留旧 `owner_await()` |
| **X02** | **XF-03** | F04 | `async_sleep(ms)` + `promise_timeout(p, ms)` — 原生可取消协程定时器 |
| **X03** | **XF-02 + XR-06** | W00a、W00d、F09 | 在 `src/packages/core/` 新建 `json_codec.h` / `json_codec.cc` 合并 `core/json.cc` 与 `gateway.cc` 两套 JSON 实现，并暴露高速通用 `json_parse()` / `json_stringify()` |
| **X04** | **XF-04** | 无 | `lpc_vm_profile_control()` / `lpc_vm_profile_snapshot()` — 主控门禁保护的线上零开销 20 项 VM 聚合指标开关 |
| **X05** | **XF-05** | F06 | `recompile_object(ob, RECOMPILE_DRY_RUN)` — 零副作用热更新预检报告 |
| **X06** | **XF-06** | W03、F05 | `db_exec(handle, sql, params?)` 参数化防注入 + SQLite3/MySQL/Postgres 真实 `db_commit`/`db_rollback` 事务 + SQLite `busy_timeout` |
| **X07** | **XF-07** | 无 | 复用现有 OpenSSL 实现 `hmac`/`pbkdf2`/`crypto_equal`/`random_bytes` + C++ 高速 `base64_encode`/`base64_decode`（零新依赖） |
| **X08** | **XF-08** | W00c、W00f | 共享字符串表 64 分片缓存行对齐锁（先截断再哈希选分片 + 原子化统计计数，TSan 零竞争 + `owner_runtime_bench` 实测） |
| **R02** | **XR-02** | W04 | 统一 `heart_beat`/`call_out`/`dns`/`async`/`socket` 5 处多核/主线程双路径派发助手（**严禁改动 `gateway`/`comm`/`ed` 白盒直派路径**） |
| **R04** | **XR-04** | X01、R02 | `owner.cc` 拆出单一 `owner_status.cc`（+ `owner_internal.h`，同步更新 `status-contract.py` 与白盒路径，51/51 冻结键 0 变化）+ 拆分 `owner_executor_contract.c` 至 ≤1000 行并清理 `check-docs.py` 豁免 |
| **R05** | **XR-05** | X03、R04 | 7,128 行 `gateway_session.cc` 按三大正交职责拆为 3 文件（同步更新 `test_lpc_gateway.cc` / `test_owner_gateway.cc` 白盒读取路径，0 删断言） |

---

## 2. 逐单元可执行详规（Phase 1 — P1 高危清零，W00a–W10）

### W00a — 全仓 Mapping `table_size` 漏桶修复 + 统一遍历助手（UA-29 + XR-01）

- **改动文件：**
  - `src/vm/internal/base/mapping.h`（约 L48）：将误导注释改为 `/* mask = num_buckets - 1; valid indices are 0..table_size inclusive */`，新增 `inline size_t mapping_bucket_count(const mapping_t *m)` 与 `template <typename Fn> void for_each_mapping_entry(const mapping_t *m, Fn &&fn)`。
  - 修复 6 处核心模块循环，统一改用 `for_each_mapping_entry` 或 `i <= map->table_size`：
    1. `src/packages/core/json.cc:139`（`svalue_to_plain_json`）
    2. `src/packages/gateway/gateway.cc:717`（`gateway_svalue_to_json_impl`）
    3. `src/packages/core/vm_worker.cc:101`（`append_snapshot_value`）
    4. `src/ofile.cc:182`（`svalue_to_json_recurse`）
    5. `src/packages/parser/parser.cc:1297`（`add_nicknames`）
    6. `src/vm/internal/base/svalue.cc:345`（`svalue_to_json_summary`）
  - 同根因清理（默认关闭包 `PACKAGE_DWLIB`）：`src/packages/dwlib/dwlib.cc:696` 改为 `if (!MAP_COUNT(m))`、`:795` 改为 `allocate_mapping(MAP_COUNT(thing->u.map))`。
  - 静态防复发：检查 `grep -rn "< *[^=].*table_size" src/` 归零。
- **Fail-first：** 构造含 64 个不同键的 mapping（覆盖全部 0..table_size 桶，包括最后一个桶）：验证 `write_json()` 写盘丢字段、`o2json` 丢字段、`worker` 快照丢字段、`gateway` JSON 编码丢字段。
- **验收目标：**
  - 编译：`cmake --build --preset dev-debug --target driver o2json json2o lpc_tests ofile_tests test_lpc_gateway_wire --parallel 4`
  - 运行：`ofile_tests`、`test_lpc_gateway_wire`、新增 `lpc_tests` 用例及 `run-targeted.py --lpc-path single/tests/efuns/json_encode_frozen.c`。
  - 如环境允许，单跑一次 `cmake -B build-dwlib-check -DPACKAGE_DWLIB=ON` 编译检查 `dwlib.cc`（完成后清理临时目录）。
- **回滚：** 单 commit `git revert`。

### W00b — `json_encode_frozen()` 非有限浮点修复（UA-30）

- **改动文件：** `src/packages/core/json.cc:198-206`（`append_frozen_json_value` 的 `T_REAL` 分支）。
- **实现边界（防踩坑铁律）：**
  - 先检查 `if (!std::isfinite(sv->u.real)) { out.append("null", 4); return; }`。
  - **严格保留现有 `snprintf(buf, sizeof(buf), "%g", sv->u.real)` 格式，本单元绝不提前改成 `%.17g`！** 原因：`testsuite/single/tests/efuns/json_encode_frozen.c:38` 断言 `json_encode_frozen(data) == json_encode(data)`，无损精度切换延后到 F09 与 `std/json.c` 同步完成。
- **Fail-first：** 在 `json_encode_frozen.c` 补用例：传入 `0.0/0.0`（NaN）和 `1.0/0.0`（Inf），修复前输出非法 `nan`/`inf`，修复后输出合法 JSON `null`。
- **验收目标：** `driver` + `run-targeted.py --lpc-path single/tests/efuns/json_encode_frozen.c`。

### W00c — Worker 结果表有界驱逐 + `random()`/`secure_random()` 多核线程安全（UA-31、UA-32）

- **改动文件：**
  - `src/vm/internal/worker.cc`（结果映射表 `results_` / `result_order_`）：新增常量 `kMaxRetainedWorkerResults = 4096` 与 `kResultTtlMs = 300000`；在写入结果及定期维护入口中按 FIFO 驱逐超时或超量条目（避免仅在命中 `poll` 时才清理）。
  - `src/base/internal/port.cc:1-70`：`random_number()` 内的 `std::mt19937_64` 与 `secure_random_number()` 的 RNG 实例改为 `thread_local`（首次按线程使用 `std::random_device` + 线程 ID + 高精度时钟混熵播种）。
- **Fail-first：**
  - 连续派发 5000 个只走邮箱回调或取消、不调用 `worker_poll` 的任务，修复前结果表无界增长；
  - TSan 下多线程并行调用 `random_number(1000)` / `secure_random_number(1000)`，修复前 TSan 必报 data race。
- **验收目标：** Debug `lpc_tests`（`--gtest-filter='*Worker*:*Random*'`）+ TSan（`setarch x86_64 -R` 编译并运行新增并发随机测试与 worker 测试）。

### W00d — `json2o` buffer 还原堆溢出修复 + `read_json()` 护栏补齐（UA-33、UA-35）

- **改动文件：**
  - `src/ofile.cc:220-290`（`T_BUFFER` JSON 还原分支）：禁止用 `value.size()`（nlohmann 字符串节点恒返回 `1`）；改为先取 `const std::string &b64 = value.get_ref<const std::string&>()`，按实际 base64 解码后的 `decoded.size()` 调用 `allocate_buffer(decoded.size())` 并拷贝。
  - `src/packages/core/json.cc`（`json_to_plain_svalue` / `read_json`）：对齐 `gateway.cc` 的安全护栏——校验数组长度 ≤ `CONFIG_INT(__MAX_ARRAY_SIZE__)`、mapping 大小 ≤ `CONFIG_INT(__MAX_MAPPING_SIZE__)`、字符串长度 ≤ `CONFIG_INT(__MAX_STRING_LENGTH__)`，并拒绝包含嵌入 `'\0'` 的 JSON 字符串。
- **Fail-first：**
  - ASan 下用 `ofile_tests` 构造含 64 字节 `T_BUFFER` 的 JSON 还原用例，修复前必触发 heap-buffer-overflow；
  - 构造含嵌入 `\u0000` 与超长数组的 JSON 文件调 `read_json()`，修复前静默截断或越限。
- **验收目标：** ASan 编译并运行 `ofile_tests` + Debug 运行 `o2json`/`json2o` 往返测试与 `read_json` 新增边界测试。

### W00e — `read_file()` 扩容堆溢出修复 + `log.cc` 多线程日志互斥（UA-36、UA-37）

- **改动文件：**
  - `src/packages/core/file.cc:443-588`（`read_file`）：移除共享 `static char *the_buff`，改为按当前 `CONFIG_INT(__MAX_READ_FILE_SIZE__)` 分配局部 `std::vector<char>`（或 RAII 局部缓冲）。**强制约束：严禁改动 `gzopen`/`gzread`/`gzclose` 调用接口，确保 `file_io_tests` 的 `--wrap=gz*` 注入测试 100% 持续生效！**
  - `src/base/internal/log.cc`：引入文件级 `std::mutex g_debug_log_mutex` 保护 `debug_message_fp`、`pending_messages` 与日志轮转/重开流程；重开前先安全 `fclose` 旧句柄防泄漏，且持锁区间只做最小写入/队列操作。
- **Fail-first：**
  - ASan 下在运行期用 `set_config(__MAX_READ_FILE_SIZE__, larger)` 后调用 `read_file` 读取超过初始缓存的大文件，修复前触发 heap-buffer-overflow；
  - TSan 下多线程并发调用 `debug_message()` 与日志刷新，修复前报 data race。
- **验收目标：**
  - Debug & ASan 编译运行 `file_io_tests`（注意 FORTIFY 语义遵循项目已知约束 `#2877`/`#3868`）；
  - 编译 `driver`、`trace_io_probe` 并通过 `ctest --test-dir build-dev-debug -R '^trace_io_tests$' --output-on-failure`；
  - TSan 运行新增多线程 `debug_message` 单元测试。

### W00f — 5 模块多核静态状态 Data Race 清理（UA-38）

- **改动文件（逐模块精确收口）：**
  1. `src/vm/internal/base/array.cc:1100-1245`：`sort_array_ftc` 改为 `thread_local`（保存/恢复栈上快照，兼顾同线程嵌套排序重入）；`valid_hide_flag` 确认改为局部参数或 `thread_local`。
  2. `src/packages/core/regexp.cc`：10 个文件级静态正则编译/匹配全局状态封装为 `struct RegexpState` 实例（栈上局部变量或 `thread_local`，推荐封装成局部状态对象直接消除跨调用污染）。
  3. `src/packages/core/custom_crypt.cc:195-330`：MD5 计算缓冲与返回缓冲改为栈上局部/调用方传入缓冲（若必须返回 `char *`，用 `thread_local char passwd[...]`）。
  4. `src/packages/uids/uids.cc`：移除 `static object_t *ob` 全局临时变量，改局部变量；全局 UID 集合加 `std::mutex` 保护。
  5. `src/packages/core/dumpstat.cc`：`save_svalue_depth` 等递归深度变量改为函数局部参数传递或 `thread_local`。
- **Fail-first：** TSan 下新建多线程 C++ 单测，并行触发 `sort_array`、正则匹配、`custom_crypt`、`dumpstat` 与 UID 查询，修复前 TSan 必报 race。
- **验收目标：** TSan（`setarch x86_64 -R`）编译并运行 `lpc_tests` 新增并发用例；Debug 跑 `run-targeted.py --lpc-path single/tests/efuns/sort_array.c`、`regexp`、`crypt` 相关 LPC 测试。

### W00g — 空 class 负分配下溢 + `otable` `basename("")` 越界 + `encoding.cc` 边界修复（UA-39、UA-40、UA-41）

- **改动文件：**
  - `src/vm/internal/base/class.cc`：`allocate_class_by_size(int size)` 当 `size == 0` 时，按 `sizeof(array_t)`（或 `offsetof(array_t, item)` 且确保 `>= sizeof(array_t)`，并与 `dealloc_class` 内存统计加减法严格对称），禁止 `sizeof(array_t) - sizeof(svalue_t)` 导致分配小于结构体尺寸；`size < 0` 显式报 `error()`。
  - `src/vm/internal/otable.cc`：`basename(const char *name)` 循环增加 `*name` 判空（`while (*name == '/') name++;`），对空串/全斜杠返回 `""` 且不越界读。
  - `src/packages/core/encoding.cc`：`f_buffer_transcode` 输入 `len == 0` 时直接返回空 buffer（不报 ICU 非 overflow 错误）；`f_string_decode` 校验输出长度 ≤ `CONFIG_INT(__MAX_STRING_LENGTH__)`，对 `len == 1 && data[0] == '\0'` 正确处理为空串而非保留非法 NUL。
- **Fail-first：**
  - ASan + UBSan 下执行 `copy()` / `assemble_class(({}))` 空 class、`children("")` / `children("///")`、`buffer_transcode(allocate_buffer(0), "utf-8", "gbk")`、超长 `string_decode`。
- **验收目标：**
  - **注意：仓库不存在 `otable_test` 构建目标**，必须把 `basename("")`/`basename("///")` 与空 class 用例加进 `lpc_tests`（`src/tests/test_lpc.cc` 或新建测试文件并注册进 `lpc_tests`）；
  - ASan + UBSan 编译并运行 `lpc_tests` 与 `encoding` 定向 LPC 测试。

### W01 — 对象位冲突修复 + 析构回调重入防护（UA-12）

- **改动文件：**
  - `src/vm/internal/base/object.h:35-75`：已核实 `0x20u` 为空位。保留 `O_HEART_BEAT = 0x01u`，将 `O_DESTRUCT_NOTIFY` 迁移到 `0x20u`（新增静态断言确保所有 `O_*` 位两两无重叠）。
  - `src/vm/internal/simulate.cc`（`destruct_object`）：在触发析构通知/清理回调前设置防重入标志并在重入时安全返回，避免递归死循环或二次释放。
- **Fail-first：** 给带心跳的对象注册析构观察，验证旧代码把 `O_HEART_BEAT` 与 `O_DESTRUCT_NOTIFY` 混用触发误判；在析构回调内再次 `destruct(ob)` 验证不会无限递归或崩溃。
- **验收目标：** ASan 下运行 `lpc_tests`（对象/心跳/析构用例）与 `run-targeted.py --lpc-path single/tests/efuns/destruct.c`。

### W02 — 异步数据库失败路径释放回调引用（UA-03）

- **改动文件：** `src/packages/async/async.cc`（`f_async_db_exec` 参数校验失败、无效句柄、排队失败等早退路径）：在调用 `error()` 或早退前释放已 `push`/捕获的 `function_to_call_t` 及绑定参数（采用 RAII guard 确保所有失败路径 0 泄漏）。
- **Fail-first：** ASan/LSan 下循环传入非法 DB handle 调用 `async_db_exec`（含闭包/绑定参数），修复前退出时 LSan 报内存与对象引用泄漏。
- **验收目标：** ASan 编译并运行 `lpc_tests`（异步用例）与 `run-targeted.py --lpc-path single/tests/efuns/async*`。

### W03 — 数据库锁完整保护 + SQLite 消除双执行与吞错 + Postgres 读行越界（UA-04、UA-05、UA-27、UA-34）

- **改动文件：**
  - `src/packages/db/db.cc`：
    1. **槽位读写锁保护（UA-04）：** 所有对 `dbconns[]` 槽位的查找、创建、关闭、清理均纳入 `db_lock_mutex` 保护（或短锁取句柄/快照后在锁外执行网络 IO，避免持锁回调 LPC）。
    2. **SQLite 空路径校验（UA-05）：** `SQLite3_connect` 拒绝空字符串路径（避免隐式打开 `:memory:` 或异常路径）。
    3. **SQLite 单次 `prepare_v2` 改造（UA-27、UA-34）：** 移除 `sqlite3_get_table` 二次执行，改用 `sqlite3_prepare_v2` + 缓存结果集（或逐行 `sqlite3_step` 缓存行数组以支持 `db_fetch(handle, row)` 随机行号访问），执行失败（含语法错、唯一约束冲突等）保存 `sqlite3_errmsg` 并返回 `-1` 而非 `0`。
    4. **SQLite 多语句策略（八审新增强制决策）：** 检查 `pzTail`：跳过尾随空白与注释后，若仍有下一条非空语句，**循环执行直至结束并保留最后一条语句的结果集（遇到任何一条出错即终止返回 `-1`）**，以保持与旧 `sqlite3_get_table` 多语句脚本 100% 行为兼容，同时在测试中覆盖多语句与单语句路径。
    5. **`sqlite3_finalize` 计数与 `test_db_io.cc` 对齐（八审新增强制决策）：** `SQLite3_cleanup` 负责释放上次遗留的 `stmt`；单条 `prepare_v2` 成功后在结果拉取完毕后由 `SQLite3_execute` 在内部立即 `finalize` 或留至 `cleanup` 释放——**必须明确二选一并同步对齐 `src/tests/test_db_io.cc:515-550` 里的 `sqlite_finalize_calls` 断言**（推荐：每条语句执行结束即通过 RAII 立刻 `sqlite3_finalize`，这样无论 `step` 成功还是失败都不留悬挂 `stmt`，再把 `test_db_io.cc` 的预期从“延迟至复用才释放”同步更新为“执行完成即释放”，并补测失败后复用和关闭无泄漏）。
    6. **同步修正旧错误断言：** `testsuite/single/tests/efuns/audit_db_cleanup.lpc` 中原先写死“SQLite 语法错返回 `0`”的断言改为验证返回非空错误字符串。
    7. **Postgres 越界修复（UA-34）：** `Postgres_fetch` 将行号上界检查 `row > PQntuples(res)` 修为 `row >= PQntuples(res)`（针对 0-based 下标；若是 1-based 则对照源码实测行号偏移精确收口）。
- **外部环境边界声明：** 本机若未安装真实 MySQL/Postgres 服务端，MySQL/Postgres 部分执行静态源码核验 + 编译验证（若装有开发头），并标注“真实 MySQL/Postgres 运行时待外部环境验证”，不以 SQLite 通过代替。
- **Fail-first：** SQLite 执行 `INSERT` 违反 `UNIQUE` 约束及非法 SQL，修复前返回 `0` 且无错；执行 `INSERT ...` 检查受影响行数不被双倍写入。
- **验收目标：** Debug & ASan 编译并运行 `db_io_tests` + `run-targeted.py --lpc-path single/tests/efuns/audit_db_cleanup.lpc`（以及所有 `db*` LPC 测试）。

### W04 — Socket 关闭回调重入复用槽位防护（UA-07）

- **改动文件：** `src/packages/sockets/socket_efuns.h`（已核实 `0x1000` 为空位，新增 `S_CLOSING = 0x1000`）、`src/packages/sockets/socket_efuns.cc`。
- **实现边界：**
  - 关闭前若已设 `S_CLOSING` 直接返回；进入关闭流程设置 `S_CLOSING` 并记录当前槽位代际（generation）；
  - 区分**主线程同步回退路径**与**多核 owner 异步队列派发路径**：若关闭回调在同步回退中重入并 `socket_create` 复用了同一槽位，检查代际/标志已变更后外层不再覆盖清理新槽位；异步派发路径按代际校验丢弃陈旧关闭尾清理。
- **Fail-first：** LPC 回归测试在 `close_callback` 内立刻 `socket_create()` 复用刚释放的 fd 槽位，修复前外层清理误把新 socket 置为 `STATE_CLOSED`。
- **验收目标：** ASan 下运行 `lpc_tests`（socket 相关）+ `run-targeted.py --lpc-path single/tests/efuns/socket*`。

### W05 — 登录/Shadow/Prompt 销毁会话后 UAF 与 `master_ob` 泄漏修复（UA-08）

- **改动文件：** `src/comm.cc`（`on_user_logon`、prompt 回调、snoop/log 分发路径）。
- **实现边界：**
  - `on_user_logon` 拒连、返回非对象或早退路径确保与 `add_ref(master_ob)` 严格配对 `free_object(master_ob)`；
  - 调用可能触发 LPC 回调（`connect()`、`logon()`、shadow 拦截、prompt 回调）后，**严禁继续解引用先前缓存的 `interactive_t *ip` 裸指针**，必须先按 `ob->interactive` 或有效会话句柄重新校验会话是否仍存活且仍为同一 `interactive_t` 实例（遵守既有架构约束 `#3395`）。
- **Fail-first：** ASan 下构造登录 `connect()` 返回 0 拒连、以及在 `logon()`/prompt 回调内 `destruct(this_object())` 的场景，验证修复前触发 UAF / 引用泄漏，修复后 ASan 零报错。
- **验收目标：** ASan 下运行 `lpc_tests`（interactive/login 用例）+ `test-websocket.py`。

### W06 — VM 解释器 5 处高危内存安全漏洞修复（UA-20）

- **改动文件：** `src/vm/internal/base/interpret.cc`（及必要的辅助头文件）。
- **逐项精确修复边界：**
  1. **临时 class 成员赋值 UAF：** 赋值前对左值所属临时 class 对象增加保活引用，待赋值写入并释放旧值后再释放保活。
  2. **`||=` / `&&=` / `??=` 逻辑赋值 UAF + 字节 `0` 错判：** 右侧表达式求值期间保活左值容器（或重算 lvalue 目标），且对 `T_LVALUE_BYTE` 正确按整数值判断真假而非误判指针。
  3. **切片范围赋值中途改变容器长度堆越界写：** 写入前再次校验当前 `array`/`string`/`buffer` 实际长度，若右侧求值期间容器被修改导致范围失配则按安全重算或报运行时错误，严禁越界写。
  4. **空上下文（`F_VOID_ASSIGN`）范围赋值错类型泄漏：** 补齐与带值上下文一致的类型校验与失败释放路径。
  5. **容器内字符串字符引用未保活外层容器：** 对 `arr[i][j]` / `map[k][j]` 的字节 lvalue，确保修改前正确做 copy-on-write 并持有外层容器引用直至写回完成。
- **Fail-first：** 为上述 5 种场景分别编写最小 LPC 触发脚本，在 ASan 下确认复现崩溃或泄漏。
- **验收目标：** ASan + UBSan 下全量通过新增 5 项回归测试 + `run-targeted.py --lpc-path single/tests/compiler/` + `lpc_tests`。

### W07 — `terminal_colour` 越界与 32 位截断修复 + `pluralize` P1 崩溃最小止血（UA-13、UA-21 止血）

- **改动文件：**
  - `src/packages/contrib/contrib.cc`（`f_terminal_colour`）：校验超大 `wrap`/`indent`（防整数溢出与负剩余宽度）、按 UTF-8/EGC 字符边界安全折行不切半个多字节字符、将 `repeat_string`/`roll_MdN` 等 4 处 `int` 改为 `LPC_INT` 并检查溢出。
  - `src/packages/contrib/contrib.cc`（`pluralize`）：**先在本单元落地最小崩溃止血**（空串、单字符、纯空白、超长前缀/尾缀边界检查，防越界读写与空指针解引用，确保 Phase 1 结束时 0 项 P1 遗留）；完整动态词典重写与 `update_pluralize()` 留在 F01。
- **Fail-first：** ASan + UBSan 下输入 `terminal_colour` 超大宽度 `0x7fffffff`、中文宽字符折行、`pluralize("")` / `pluralize(" ")` / 畸形词尾。
- **验收目标：** ASan + UBSan 下运行 `run-targeted.py --lpc-path single/tests/efuns/terminal_colour*` 及新增 `pluralize` 边界回归测试。

### W08 — 比较运算右侧 `T_CLASS` 越界位移 UB 修复（UA-14）

- **改动文件：** `src/vm/internal/base/interpret.cc`（`f_lt`/`f_gt`/`f_le`/`f_ge` 等比较分派中的位掩码判断）：改用 `uint32_t` / 显式类型判断替代对 `T_CLASS` 可能溢出有符号 `int` 移位的表达式。
- **Fail-first：** UBSan 下在 LPC 中执行 `1 < new(class foo)` 与 `new(class foo) < 1`，修复前 UBSan 报 shift exponent out of range。
- **验收目标：** UBSan 下运行新增比较测试与 `lpc_tests`。

### W09 — 编译器 >65535 行溢出与 3 处崩溃修复（UA-22、UA-23）

- **改动文件：** `src/compiler/internal/compiler.cc`、`src/compiler/internal/generate.cc`、`src/compiler/internal/grammar.y`（如涉及语法规则须同步 `generate_ebnf`）。
- **实现边界：**
  1. 写行号表时按 65535 分块刷新，禁止 16 位无符号计数回绕为 0；
  2. 语法错误恢复时检查局部变量块栈深度 > 0 再弹栈；
  3. 清理局部变量表遍历时跳过未初始化槽位；
  4. `new(class empty)` 空 class 实例化在 Debug/Release 下均走合法处理（或按 F08 报错前置保持不 abort 进程）。
- **Fail-first：** 自动生成 70,000 行测试文件触发末行编译错误验证行号不回绕；构造 3 个畸形/空 class 脚本在 Debug+ASan 下复现崩溃。
- **验收目标：** Debug & ASan 编译运行 `compile_arena_tests`、`lpc_tests` 与 `lpcc_io_tests`（`ctest -R '^lpcc_io_tests$'`）。

### W10 — 局部变量 255 单字节安全硬上限 + `return` 声明类型强制转换（UA-24、UA-25）

- **改动文件：**
  - `src/compiler/internal/compiler.cc`、`src/base/internal/rc.cc`、`src/packages/core/rc.cc`：
    - 编译器内部将单函数局部变量硬上限锁死为 `255`（匹配 1 字节字节码寻址，超出明确报编译错误，绝不静默回绕）；
    - **旧配置兼容铁律：** 保留 `runtime_config.h` 中 `__MAX_LOCAL_VARIABLES__` 的原有枚举编号不变；`get_config(__MAX_LOCAL_VARIABLES__)` 恒返回 `255`；旧配置文件出现 `maximum local variables` 时打弃用警告（不阻塞启动）。
  - `src/compiler/internal/compiler.cc` / `icode.cc`：`return expr;` 若函数声明返回 `int` 而表达式静态/动态类型为 `float`（或反之），自动插入 `F_TO_INT` / `F_TO_FLOAT` 转换指令（严格遵守混合/无类型函数不强转的原有语义）。
- **Fail-first：** 编译含 260 个局部变量的函数（修复前静默编译成功并读写错变量）；声明 `int f() { return 1.5 + 2.0; }` 验证调用方收到真 `T_REAL` 而非整数 `3`。
- **验收目标：** Debug `lpc_tests` + 新增编译器 LPC 测试 + 完整 `testsuite/single/tests/compiler/`。

---

## 3. 逐单元可执行详规（Phase 2 — P2 加固与止血，W11–W17）

### W11 — `clean_up` 屏蔽延迟重置止血（UA-28）

- **改动文件：** `src/vm/internal/simulate.cc`（`clean_up_objects` 或对象清理循环）：进入 `clean_up` 前保存并临时禁用 `lazy_resets` 触发，清理结束后恢复，防止每 5 分钟把即将销毁的空闲房间先全量 `reset()` 刷怪再销毁。
- **Fail-first：** 构造启用 `lazy_resets` 且长时间未访问的房间对象，等待/触发 `clean_up`，记录 `reset()` 被多余调用的次数（修复前 ≥ 1，修复后 = 0）。
- **验收目标：** Debug `lpc_tests` + 新增 `clean_up` LPC 回归测试。

### W12 — `parse_my_rules` 残留清理 + 数组自别名修复 + `catch`/`acatch` 范围修复（UA-01、UA-15、UA-17）

- **改动文件：**
  - `src/packages/parser/parser.cc`：`parse_my_rules` 入口清理上次解析遗留全局/上下文状态；
  - `src/vm/internal/base/array.cc`：`intersect_array(a, a)` / `union_array(a, a)` 正确处理左右为同一 `array_t*` 的自别名情况，消除引用泄漏；
  - `src/compiler/internal/compiler.h`（已核实 `0x200` 为空位，新增 `NO_EXIT_CONTEXT = 0x200`）、`grammar.y`、`generate.cc`：禁止在 `catch`/`acatch` 内部用 `break`/`continue` 逃逸错误捕获上下文，同时不误伤内部函数指针。
- **Fail-first：** 连续两次不同动词 `parse_my_rules` 验证状态隔离；ASan/LSan 下执行 `a & a` / `a | a`；编译 `while (1) catch { break; }` 验证编译期正确拦截或安全捕获。
- **验收目标：** 若改动 `grammar.y` 必须执行 `cmake --build --preset dev-debug --target generate_ebnf` + `node tools/lpc-syntax/test.mjs`；ASan 运行 `lpc_tests` 与 parser/array/compiler 定向 LPC 测试。

### W13 — 配置行长 4096 扩展 + 启动固定 `LC_ALL=C`（UA-09、UA-10、UA-16）

- **改动文件：** `src/base/internal/rc.cc`（单行缓冲从 120 字节扩至 4096 字节，超长明确报错而非截断）；`src/mainlib.cc`（启动入口设置 `setlocale(LC_ALL, "C")`）。
- **防踩坑铁律：** **严禁删除仓库现有的 `ScopedCLocale` 保护类！** 改为在 `ScopedCLocale` 构造时检测当前已为 `"C"` 则零开销跳过切换，确保现有“编译期切换 locale 不影响其他线程”的回归测试 100% 保持通过。
- **Fail-first：** 读取含 500 字符路径的配置文件（修复前截断失败）；在 `LC_ALL=zh_CN.UTF-8` 或 `de_DE.UTF-8` 环境变量下启动验证浮点格式与编译期 locale 测试均通过。
- **验收目标：** Debug `lpc_tests`（含 locale 相关用例）+ 新增超长配置行测试。

### W14 — `master` 路径双斜杠规范化 + `format.sh` 修复（UA-18、UA-26）

- **改动文件：** `src/vm/internal/master.cc`（拼接/归一化 master 路径去除前导冗余斜杠，保持与 `source_spelling` 约束 `#2269` 一致）；`testsuite/format.sh`（空目录防报错、字符串拼接修复）。
- **Fail-first：** 配置含前导斜杠的 master 路径验证不生成 `//single/master`；在无匹配文件目录运行 `bash -n testsuite/format.sh` 与安全干跑测试。
- **验收目标：** `lpc_tests` + `bash -n testsuite/format.sh` + `run-targeted.py --lpc-path single/tests/efuns/master*`。

### W15 — 反汇编工具 64 位循环常量步进修复（UA-02）

- **改动文件：** `src/compiler/internal/disassembler.cc`：将 `F_LOOP_INCR` / 64 位循环偏移/常量反汇编步进由硬编码 `4` 改为 `sizeof(LPC_INT)`（与运行时字节码布局严格对齐）。
- **Fail-first：** 对含 `for (int i = 0; i < 10; i++)` 的测试对象执行 `dump_prog(ob, 1)`，验证修复前反汇编错位/出现非法 opcode，修复后指令流完整对齐。
- **验收目标：** Debug `lpc_tests` + 新增 `dump_prog` 反汇编回归测试。

### W16 — WebSocket `fd < 0` 防护 + Windows/无 Sockets 构建加固 + 文档修补（UA-06、UA-11 构建、UA-19）

- **改动文件：** `src/net/websocket.cc`（注册事件与读写前检查 `fd < 0`）；对应 `#ifdef PACKAGE_SOCKETS` / OpenSSL 4.x 兼容宏；缺失的少量文档拼写/说明修补。
- **外部环境边界：** Windows OpenSSL 4.x 仅做静态源码与预处理宏核验，实际编译验证标注“需 Windows CI 实测”。
- **验收目标：** 本机额外跑一次 `-DPACKAGE_SOCKETS=OFF` 配置+编译验证无编错（验证后清理临时构建目录）；跑 `test-websocket.py` + `check-docs.py`。

### W17 — `set_config()` 安全范围与主线程限制 + MSSP/UID/SHA1/死文件清理（UA-42、UA-43、UA-44）

- **改动文件：**
  - `src/base/internal/rc.cc` & `src/packages/core/rc.cc`：
    - `f_set_config()` 强制仅主线程允许调用（owner worker 线程调用报错拒绝）；
    - 为 `INT_FLAGS` 增加运行时可写标志与上下界：哈希表类启动期配置（`__HTABLE_SIZE__`、`__OTABLE_SIZE__` 等）运行时**只读禁止修改**；尺寸/上限类配置（`__MAX_ARRAY_SIZE__`、`__MAX_MAPPING_SIZE__`、`__MAX_READ_FILE_SIZE__` 等）下界钉死 `minValue = 1`（**兼容现有测试把 `__MAX_MAPPING_SIZE__` 临时设为 `1` 的用例**），拒绝 `<= 0` 或溢出的非法值。
  - `src/packages/core/mssp.cc:60-95`：`char num[5]` 扩为 `char num[16]` 并用 `snprintf`。
  - `src/packages/uids/uids.cc`：`set_root_uid`/`set_backbone_uid` 重设前先 `free_string` 旧共享字符串。
  - `src/packages/sha1/sha1.cc`：位长累加改用 `uint64_t`（避免 >256MB 输入有符号 32 位左移 UB）。
  - 清理 0 字节死文件：`git rm src/svalue_json.cc`（已核实未被任何 CMake 或源码引用）。
- **Fail-first：** 调用 `set_config(__MAX_ARRAY_SIZE__, -1)`、`set_config(__HTABLE_SIZE__, 16)` 验证修复前被静默接受，修复后报错拒绝；UBSan 下跑 SHA1 大长度边界单测。
- **验收目标：** Debug + UBSan 运行 `lpc_tests` + 完整 `testsuite/single/tests/efuns/` 中所有 `set_config` 相关测试 + `git status` 确认 `svalue_json.cc` 已清理。

---

## 4. 逐单元可执行详规（Phase 3 — 上游高价值功能吸收，`F01` + `R03` + `F02–F11`）

> **统一文档要求：** 凡本阶段与 Phase 4 新增或改变签名的 efun / master apply，必须在同一单元内同步新增或更新 `docs/efun/<category>/<name>.md` 或 `docs/apply/master/<name>.md`，并保证 `python3 tools/docs/check-docs.py` 通过。

### F01 — 动态复数词典 `update_pluralize()` 与词典完整重写（UF-04，彻底收口 UA-21）

- **接口契约：**
  - `int update_pluralize(mapping rules)`（在 `src/packages/contrib/contrib.spec` 注册）：调用前经主控 apply `valid_pluralize(object ob, mapping rules)` 鉴权，拒绝非法键/值类型与非主线程调用；更新线程安全（或仅主线程写、读路径受保护）。
  - 重写 `pluralize()` 规则表，彻底解决上游历史不规则名词/复数前缀缺陷。
- **Fail-first：** 无主控授权调用 `update_pluralize` 被拒；授权后新增自定义复数规则即时生效；异常输入零崩溃。
- **同步文档：** 更新 `docs/efun/contrib/pluralize.md`，并在 `docs/efun/contrib/` 新增 `update_pluralize.md`、在 `docs/apply/master/` 新增 `valid_pluralize.md`。
- **验收目标：** ASan 运行新增 LPC 回归测试 + `lpc_tests`。

### R03（前置重构）— 抽取 WebSocket 公共层 `ws_common`（XR-03）

- **改动文件：** 在 `src/net/` 新建 `ws_common.h` 与 `ws_common.cc`（同步注册至 `src/CMakeLists.txt`）；重构 `src/net/ws_ascii.cc`、`src/net/ws_telnet.cc` 复用公共写队列、分帧发送（严格遵守既有约束 `#535`：按请求载荷长度排空而非 `lws_write` 返回的 TLS 扩展字节数）与连接关闭逻辑。
- **白盒防撞铁律：** `src/tests/test_owner_gateway.cc:2590-2620` 直接扫描 `ws_ascii.cc` 与 `ws_telnet.cc` 源码文本；重构时**必须在两文件保留白盒断言依赖的入口符号与调用点**，不得因抽离导致白盒测试失效。
- **验收目标：** `driver` + `lpc_tests --gtest-filter='*Gateway*:*Owner*'` + `test-websocket.py` + `check-duplication.py`。

### F02 — WebSocket TLS 不停机热重载（UF-01）

- **接口契约：** 扩展 `src/packages/core/sys.cc` 中已有 `f_sys_reload_tls()`，支持 `PORT_TYPE_WEBSOCKET` 端口（保留原有主线程要求与 `valid_sys_reload_tls` 主控鉴权）；通过 `ws_common` / `websocket.cc` 更新 libwebsockets SSL 上下文，**不中断现有已建立的 WebSocket 连接**，新连接即刻使用新证书。
- **Fail-first：** 启动启用 TLS 的 WebSocket 端口，替换磁盘证书后调 `sys_reload_tls()`：验证旧连接保持收发不断、新连接握手返回新证书序列号、证书损坏时热重载失败且不影响旧连接。
- **同步文档：** `docs/efun/system/sys_reload_tls.md`（若无则核对现有路径同步更新）。
- **验收目标：** Debug & ASan 下运行扩展后的 `test-websocket.py` TLS 热重载用例 + `lpc_tests`。

### F03 — 增量式自动对象回收切片（UF-02）

- **改动文件：** `src/packages/core/reclaim.cc`、`src/backend.cc`（调度入口）。
- **核心约束（私有 fork 适配关键点）：**
  - 按微秒预算（如单切片 2000µs，可通过配置/常量调整）渐进遍历对象链表；
  - 对象在切片间隙被析构时，使用安全游标推进（删除对象时同步前移游标，严禁悬空指针）；
  - **严格保留本地 `ReclaimQuiesceScope` 与 `promise_visit_reclaim_roots` 标记路径**，确保多核 owner 线程静默同步与 Promise 引用标记（`#2442`）零退化。
- **Fail-first：** 构造 5,000+ 对象并在切片间隙批量析构对象，验证全量回收完成、无悬挂指针、单次切片耗时受预算控制、不误收存活 Promise 引用。
- **验收目标：** ASan + TSan 运行 `lpc_tests`（`*Reclaim*:*Promise*:*Owner*`）+ 新增 LPC 压力回归测试。

### F04 — Promise 组合器与取消机制（UF-03a）

- **接口契约（在 `src/packages/core/core.spec` 的 Promise 区段注册）：**
  - `mixed promise_all(mixed *promises)`（全部兑现按序返回结果数组；任一拒绝立即拒绝；空数组立即兑现 `({})`）
  - `mixed promise_any(mixed *promises)`（首个兑现即兑现；全部拒绝或空数组返回聚合错误）
  - `mixed promise_race(mixed *promises)`（首个落定——无论兑现还是拒绝——决定结果）
  - `mixed promise_all_settled(mixed *promises)`（等待全部落定，返回 `({ (["status": "fulfilled", "value": ...]), (["status": "rejected", "reason": ...]) })`）
  - `int promise_cancel(mixed promise, mixed reason...)`（幂等取消未落定 Promise 并触发注册的 cancel handler，保留既有外部进程取消语义 `#506`）
- **Fail-first：** 覆盖空数组、混合非 Promise 值、部分拒绝、重复取消、取消回调中析构宿主对象等边界。
- **同步文档：** 在 `docs/efun/promises/` 新增 5 份 efun 文档。
- **验收目标：** ASan 下运行 `lpc_tests`（`*Promise*`）+ 在 `testsuite/single/tests/efuns/` 新增 `promise_combinators.c` 并运行。

### F05 — `foreach` 内支持 `await` + `async_db_exec` 返回 Promise（UF-03b）

- **改动文件：** `src/compiler/internal/generate.cc`、`src/vm/internal/base/promise.cc`、`src/packages/async/async.cc`、`src/packages/async/async.spec`。
- **实现边界：**
  - `foreach` 循环体含 `await` 时，将迭代游标与容器安全存入协程帧（遵循 `#1873` 帧所有权，不依赖易失 VM 栈指针）；
  - `async_db_exec(handle, sql)` 省略回调参数时返回 Promise，查询完成兑现结果数组、出错拒绝错误串；**保留原有带回调的重载 100% 兼容**。
- **Fail-first：** 编写 `async void f() { foreach (mixed x in arr) { await ...; } }` 与 `await async_db_exec(db, "SELECT 1")` 测试用例。
- **验收目标：** ASan 下运行 `lpc_tests` + `db_io_tests` + 新增 LPC 协程回归测试。

### F06 — 具名函数指针稳定身份与热重载自动重绑（UF-05）

- **契约变更声明（需在提交信息与文档中显式记录）：**
  - **新契约：** 具名 `FP_LOCAL` 函数指针保留稳定身份（`(: foo :) == (: foo :)` 为真，支持数组减法移除）；`recompile_object()` 成功后，按函数名自动重绑到新程序对应函数入口；若新程序删除了该函数，则该指针标记为 stale 并在调用时安全报错；**匿名闭包（`FP_ANONYMOUS`）保持原有热重载后失效契约不变**；热重载失败回滚时恢复旧绑定。
- **改动文件：** `src/vm/internal/base/function.h`、`src/vm/internal/base/function.cc`、`src/vm/internal/recompile.cc`、`docs/recompile-object-v2-design-2026-08.md`。
- **必须同步更新的既有测试：** `src/tests/` 与 `testsuite/` 中先前断言“热重载后 `FP_LOCAL` 必报错”的用例，拆分为：
  1. 具名函数保留签名 → 自动重绑并调用新实现；
  2. 具名函数在新版被删除 → 依然报 stale 错误；
  3. 匿名闭包 → 依然报 stale 错误；
  4. 编译失败/事务回滚 → 原具名指针继续指向旧实现。
- **验收目标：** ASan 运行 `lpc_tests --gtest-filter='*Recompile*:*Funptr*'` + `run-targeted.py --lpc-path single/tests/efuns/recompile*`。

### F07 — VM 高频赋值与自增融合存储指令（UF-07）

- **改动文件：** `src/compiler/internal/icode.cc`、`generate.cc`、`src/vm/internal/base/interpret.cc`、`src/compiler/internal/disassembler.cc`。
- **实现边界：** 仅在 W06/W08 内存安全边界全部落地后实施；融合 `local_op`/`global_op`/`index_*_op`/`member_*_op` 同时严格保持 W06 建立的容器保活与范围校验；同步更新反汇编器支持新 opcode。
- **验收目标：**
  - 正确性：ASan + UBSan 全量跑 `lpc_tests` + 完整 `testsuite` 编译器与语言语义测试；
  - 性能实测（验证参考值）：`portable-release` 下前后对比运行 `owner_runtime_bench` 及循环微基准，实测记录真实提升比例。

### F08 — 编译期防坑诊断 + 依赖追踪钩子（UF-06、UF-09）

- **接口契约：**
  - `int x; x *= 0.85;` 等隐式浮点截断复合赋值输出编译期告警；空 class 变量声明或误用给出清晰诊断（遵守 `#549` 诊断文本仅作数据参数传递）；
  - 新增可选 master apply：`inherit_program(string file, string inherited)`、`include_file(string file, string included)`（若 master 未定义则静默跳过，零影响旧 mudlib；保留 `#2440` 源码拼写鉴权边界）。
- **同步文档：** 在 `docs/apply/master/` 新增 `inherit_program.md` 与 `include_file.md`。
- **验收目标：** Debug `lpc_tests` + `lpcc_io_tests`（`ctest -R '^lpcc_io_tests$'`）+ 新增 LPC 测试。

### F09 — `std/json.c` 升级与 `json_encode_frozen()` 无损浮点联动 + `std/decimal`（UF-10）

- **改动文件：**
  - `testsuite/std/json.c`：区分 JSON `null` 与 `0`，浮点改为无损输出，NaN/Inf 输出 `null`；
  - `src/packages/core/json.cc`：**与本单元同步将 `append_frozen_json_value` 的 `%g` 升级为无损浮点格式（`%.17g` / `std::to_chars` shortest round-trip）**，确保 `json_encode_frozen.c` 中 `json_encode_frozen(data) == json_encode(data)` 断言全程常绿；
  - 在 `testsuite/std/` 新增纯 LPC 64 位定点小数库 `decimal.c` 与对应测试。
- **验收目标：** `run-targeted.py --lpc-path single/tests/efuns/json_encode_frozen.c` + 新增 `json` / `decimal` 测试。

### F10 — 现代 LPC 语法增强（分两步）+ 语法工具链同步（UF-08）

- **改动文件：** `src/compiler/internal/lex.cc`、`grammar.y`、`generate.cc`、`src/packages/core/sprintf.cc`、`tools/lpc-syntax/*`。
- **分步落地（可在同一单元内分两步验证，避免一次爆改难以定位）：**
  - **Step 10a：** `&var` 作为 `ref var` 简写；科学计数法浮点字面量 `1e3`/`2.5e-2`；`sprintf` 支持 `%g`。
  - **Step 10b：** 反引号模板字符串（适配本地手写 `lex.cc`，不引入 Flex）；映射点号访问 `m.key`；安全可选链 `a?.b` / `a?.["k"]` / `a?.[0]`。
- **强制生成物同步（项目硬规则 `#2657`、`#3396`）：**
  ```bash
  cmake --build --preset dev-debug --target generate_ebnf --parallel 4
  node tools/lpc-syntax/test.mjs
  ```
- **验收目标：** Debug & ASan 运行 `lpc_tests`、`compile_arena_tests`、`lpcc_io_tests`、`node tools/lpc-syntax/test.mjs` 及完整 `testsuite/single/tests/compiler/`。

### F11 — `lpcc` 顶层异常兜底与轻量诊断收口（UF-11）

- **改动文件：** `src/main_lpcc.cc`（或 `lpcc` 入口文件）。
- **实现边界：** 顶层包裹 `try { ... } catch (const std::exception &e)` 与 `catch (...)`，异常时向 `stderr` 输出清晰错误并以非零码安全退出，杜绝未捕获异常触发 `std::terminate` core dump。
- **验收目标：** 编译 `lpcc` 并运行 `ctest --test-dir build-dev-debug -R '^lpcc_io_tests$' --output-on-failure` + 新增异常退出码用例。

---

## 5. 逐单元可执行详规（Phase 4 — 私有 Fork 原创能力与剩余硬重构，`X01–X08`、`R02`、`R04–R05`）

### X01 — 多核 Future 协程桥 `owner_await_promise()`（XF-01）

- **接口契约（在 `src/packages/core/core.spec` 的 owner efun 区段注册）：**
  - `mixed owner_await_promise(int future_id, int timeout_ms...)`
  - **100% 保留既有 `owner_await()` 不改动行为。**
  - 接入 `owner.cc` 既有 `owner_future_terminal_notifier`（核实已存在于 `src/vm/owner.h`），当目标 future 落定时通过 owner 调度器安全 settle 返回的 Promise（遵守 `#499`：不在 worker 线程直接改写普通 LPC 引用）；支持可选 `timeout_ms` 超时拒绝与 `promise_cancel` 联动取消挂起监听。
- **Fail-first：** 编写多核跨 owner 调用 + `await owner_await_promise(fid, 500)`：覆盖正常兑现、对端报错拒绝、超时拒绝、提前取消、等待对象在完成前被析构 5 条路径。
- **同步文档：** 更新 `docs/owner-multicore-api.md`，并在 `docs/efun/system/` 新增 `owner_await_promise.md`。
- **验收目标：** ASan + TSan（`setarch x86_64 -R`）编译运行 `lpc_tests --gtest-filter='*Owner*:*Promise*'` + 新增 LPC 回归测试。

### X02 — 原生可取消协程定时器 `async_sleep()` / `promise_timeout()`（XF-03）

- **接口契约（在 `src/packages/core/core.spec` 的 Promise 区段注册）：**
  - `mixed async_sleep(int ms)`：`ms < 0` 报参数错；通过 `add_walltime_event()`（遵守 `#529` worker 线程经 self-pipe 物化）到期兑现 `1`；`promise_cancel` 时立刻删除底层事件防定时器泄漏。
  - `mixed promise_timeout(mixed p, int ms)`：竞态等待 `p` 与 `ms` 毫秒定时器，先到先决；若 `p` 先落定，立刻取消并清理定时器。
- **Fail-first：** 验证正常延时兑现、取消后不泄漏 timer、超时触发拒绝、宿主对象析构后安全清理。
- **同步文档：** 在 `docs/efun/promises/` 新增 `async_sleep.md`、`promise_timeout.md`。
- **验收目标：** ASan + TSan 运行 `lpc_tests --gtest-filter='*Promise*'` + 新增 LPC 测试。

### X03 — 统一 JSON 编解码核心 + 高速通用 `json_parse()` / `json_stringify()`（XF-02 + XR-06）

- **改动文件：**
  - 在 `src/packages/core/` 新建 `json_codec.h` / `json_codec.cc`（注册至 `src/packages/core/CMakeLists.txt`），作为全仓唯一安全 JSON 编解码核心（整合 W00a 正确桶遍历、W00d 长度/深度/嵌入 NUL 护栏、F09 无损浮点与 `null` 语义）。
  - 让 `src/packages/core/json.cc` 与 `src/packages/gateway/gateway.cc` 共同委托 `json_codec`，删除两处重复遍历代码。
  - 新增通用 efun（在 `src/packages/core/core.spec` 注册，不覆盖已有 `json_encode`/`json_decode`）：`mixed json_parse(string text)`、`string json_stringify(mixed val)`。
- **白盒防撞铁律：** 检查 `src/tests/test_lpc_gateway.cc` 与 `test_owner_gateway.cc` 对 `gateway.cc` 的源码扫描锚点，保留公共入口名不变。
- **同步文档：** 在 `docs/efun/contrib/`（或 `docs/efun/system/`）新增 `json_parse.md` 与 `json_stringify.md`。
- **验收目标：** ASan 运行 `lpc_tests`、`test_lpc_gateway_wire`、`json_encode_frozen.c` + 新增往返/超深度/嵌入 NUL/非法 JSON 测试；`portable-release` 实测对比 `json_stringify`/`json_parse` 与纯 LPC `std/json.c` 的耗时比并记录实测值。

### X04 — 线上零开销 VM 聚合指标剖析开关（XF-04）

- **接口契约（在 `src/packages/core/core.spec` 注册；实事求是边界：暴露 `src/vm/internal/lpc_vm_profile.h` 既有 20 项引擎级全局聚合指标，不虚标为单函数火焰图）：**
  - `int lpc_vm_profile_control(int enable, int reset...)`：仅主线程可调用，调用前经 `valid_vm_profile(object ob, int enable)` 主控鉴权；默认关闭、关闭态走单原子布尔快路径零额外采样开销。
  - `mapping lpc_vm_profile_snapshot()`：仅主线程可读，返回 20 项聚合指标快照 mapping（明确键名清单，写进文档）。
- **同步文档：** 在 `docs/efun/system/` 新增 `lpc_vm_profile_control.md`、`lpc_vm_profile_snapshot.md`，在 `docs/apply/master/` 新增 `valid_vm_profile.md`。
- **验收目标：** Debug & TSan 运行新增鉴权、开关、重置、快照一致性测试。

### X05 — 热更新只读预检 `recompile_object(ob, RECOMPILE_DRY_RUN)`（XF-05）

- **接口契约：**
  - 在 `src/vm/internal/recompile.h` 新增标志位 `RECOMPILE_DRY_RUN`（导出对应宏给 LPC）；
  - 执行完整编译与 `prepare_variable_migrations()` 依赖分析，但在 `commit_swap` 前**强制中止并回滚临时程序，保证 0 对象被替换、0 变量值被修改、0 函数指针被改写**；
  - 返回结构化预检报告 mapping（`ok`、`affected_objects`、`added_vars`、`removed_vars`、`preserved_vars`、`rebound_funptrs`、`stale_funptrs`、`errors`）。
- **同步文档：** 更新 `docs/recompile-object-v2-design-2026-08.md` 与 `recompile_object` 文档。
- **验收目标：** ASan 下运行 `lpc_tests --gtest-filter='*Recompile*'` + 新增预检零副作用断言（预检前后对象变量、程序指针与函数指针完全一致）。

### X06 — 数据库参数化查询 + 真实事务落地 + SQLite `busy_timeout`（XF-06）

- **接口契约（兼容旧签名）：**
  - `mixed db_exec(int handle, string sql, mixed *params...)`：新增可选第 3 参数 `params`，按占位符类型安全绑定整数/浮点/字符串/buffer/null（彻底根治 SQL 注入），省略时 100% 保持旧行为；同步扩展 `async_db_exec(handle, sql, params, cb)` 或安全重载。
  - 落地 `SQLite3_commit`/`SQLite3_rollback`、`MySQL_commit`/`MySQL_rollback`、`Postgres_commit`/`Postgres_rollback` 真实事务语句执行，并修复 `db_defn_t` 空回调指针（此前调用 `db_commit`/`db_rollback` 静默返回 0）。
  - SQLite 连接默认启用 `sqlite3_busy_timeout(db, 5000)`，缓解并发写 `SQLITE_BUSY`。
- **外部环境边界：** 本机运行 SQLite3 完整参数化防注入 + 提交/回滚 + 事务失败回滚测试；MySQL/Postgres 事务与参数化绑定若本机无真实实例，明确记录为静态+编译核验，外部真实数据库联调列为外部验证项。
- **同步文档：** 更新 `docs/efun/db/db_exec.md`、`db_commit.md`、`db_rollback.md`。
- **验收目标：** Debug & ASan 运行 `db_io_tests` + 新增参数化防注入与事务回滚 LPC 测试。

### X07 — 现代密码学原语与 C++ 高速 Base64（XF-07）

- **接口契约（零新依赖，直接复用已强制链接的 OpenSSL，注册于 `src/packages/crypto/crypto.spec`）：**
  - `string hmac(string algo, string|buffer key, string|buffer data)`（返回小写 hex，校验算法白名单防空指针）
  - `string pbkdf2(string algo, string password, string|buffer salt, int iterations, int key_len)`（限制合理 `iterations >= 1` 与 `key_len` 上限防 DoS）
  - `int crypto_equal(string|buffer a, string|buffer b)`（调用 `CRYPTO_memcmp` 防时序攻击，长度不等同样常时间返回 `0`）
  - `buffer random_bytes(int len)`（调用 `RAND_bytes`，限制 `0 <= len <= MAX_BUFFER_SIZE`）
  - `string base64_encode(string|buffer data)` / `buffer base64_decode(string b64)`（不覆盖旧名，校验非法字符与长度上限）
- **同步文档：** 在 `docs/efun/crypto/` 新增对应文档。
- **验收目标：** ASan + UBSan 下使用 RFC 4231（HMAC-SHA256）、RFC 6070（PBKDF2）、RFC 4648（Base64）标准测试向量逐条比对，覆盖空输入/畸形输入/超长输入。

### X08 — 共享字符串表 64 分片锁优化（XF-08）

- **改动文件：** `src/base/internal/stralloc.cc`、`src/base/internal/stralloc.h`。
- **关键并发设计（八审堵死的 2 处必踩漏洞，强制按此实现）：**
  1. 定义 64 个缓存行对齐分片锁：`struct alignas(64) StrallocShardLock { std::mutex mu; }; static StrallocShardLock g_shard_locks[64];`。
  2. **先截断再哈希选分片：** 在 `alloc_new_shared_string()` / `int_make_shared_string()` / `findstring()` 中，**必须先按 `MAX_STRING_LENGTH` 计算有效长度并截断，再用最终字节序列计算哈希 `h` 与分片索引 `shard = h & 63`**，严禁加锁后再截断重算哈希导致无锁写入另一个分片的哈希链表！
  3. **统计计数原子化：** 将 `search_len`、`num_str_searches` 及 `ADD_STRING`/`SUB_STRING`/`ADD_NEW_STRING` 关联的全局统计计数器全部改为 `std::atomic`（`memory_order_relaxed`），确保 64 分片并发更新时 TSan 零数据竞争。
  4. **全表操作固定加锁序：** `init_strings()`、`dump_stralloc()`、全表审计/清理必须严格按 `shard = 0 .. 63` 升序逐一锁定，杜绝 AB-BA 死锁。
- **Fail-first：** TSan 下 8 线程高频并发 `make_shared_string`（含超长被截断字符串）/`findstring`/`ref_string`/`free_string` + 同步调 `dump_stralloc`。
- **验收目标：**
  - TSan（`setarch x86_64 -R`）零数据竞争、ASan 零泄漏；
  - `portable-release` 下前后运行 `owner_runtime_bench` 与多线程共享字符串微基准，实测吞吐对比并记录真实数据。

### R02 — 统一 5 处多核/主线程双路径任务派发助手（XR-02）

- **改动文件：** 新建统一助手（置于 `src/vm/owner.h` / `src/vm/internal/owner.cc`），重构以下 **严格限定的 5 处调用者**：
  1. `src/packages/core/heartbeat.cc`
  2. `src/packages/core/call_out.cc`
  3. `src/packages/core/dns.cc`
  4. `src/packages/async/async.cc`
  5. `src/packages/sockets/socket_efuns.cc`
- **白盒防撞铁律：** **严禁修改 `gateway_session.cc`、`comm.cc`、`ed.cc` 的纯主线程直派路径**（`test_owner_gateway.cc` 含源码文本白盒断言）。
- **验收目标：** Debug & TSan 运行 `lpc_tests --gtest-filter='*Owner*:*Gateway*'` + `check-duplication.py`。

### R04 — `owner.cc` 拆离 `owner_status.cc` + 拆分 `owner_executor_contract.c`（XR-04）

- **改动文件：**
  - 在 `src/vm/internal/` 新建 `owner_internal.h` 与单一 `owner_status.cc`（注册至 `src/CMakeLists.txt`），把 `owner.cc` 中 ~2,000 行状态与契约 mapping 序列化函数迁移至 `owner_status.cc`（**不额外拆 `owner_dispatch.cc`，将白盒联动面压至最小**）。
  - **强制联动更新（零删断言）：**
    1. `tools/docs/status-contract.py` 的 `SCOPED_FILES` 新增 `owner_status.cc`（位于 `src/vm/internal/`）；
    2. 核对 `src/tests/test_owner_gateway.cc` 中所有 `read_source_file_for_test("src/vm/internal/owner.cc")` 白盒测试，凡检查状态序列化函数的，改为同时读取 `owner.cc` + `owner_status.cc`（保持全部断言 100% 不减）。
  - 将 `testsuite/single/tests/efuns/owner_executor_contract.c`（1,666 行）按场景拆分为多个 ≤1000 行的测试文件，同步从 `tools/docs/check-docs.py` 中移除其超长行豁免条目。
- **验收目标：**
  - `python3 tools/docs/status-contract.py --check`：**51/51 冻结键 0 缺失**；
  - `python3 tools/docs/check-docs.py`：通过且豁免减少；
  - Debug `lpc_tests --gtest-filter='*Owner*:*Gateway*'` + 完整运行拆分后的 `owner_executor_contract*` LPC 测试。

### R05 — 7,128 行 `gateway_session.cc` 按三大正交职责拆分（XR-05）

- **改动文件：** 在 `src/packages/gateway/` 新建内部头 `gateway_session_internal.h`，将 `gateway_session.cc` 拆分为 3 个正交模块（同步更新 `src/packages/gateway/CMakeLists.txt`）：
  1. `gateway_session.cc`（会话生命周期、连接状态与背压队列）
  2. `gateway_future_watch.cc`（Future 监听调度与超时清理）
  3. `gateway_room_batch.cc`（房间预编码消息批与模板缓存）
- **强制联动更新（零删断言）：** 核对 `src/tests/test_lpc_gateway.cc` 与 `src/tests/test_owner_gateway.cc` 中所有读取 `gateway_session.cc` 的白盒测试，按新文件归属拼接读取（0 删断言，0 改外部契约）。
- **验收目标：**
  - `python3 tools/docs/status-contract.py --check`：**51/51 冻结键 0 缺失**；
  - Debug & ASan 运行 `lpc_tests --gtest-filter='*Gateway*'` + `test_lpc_gateway_wire` + `check-duplication.py`。

---

## 6. 全量交叉覆盖自查表（确认 0 遗漏、0 重复）

- **P1 缺陷（28 项，全在 Phase 1 清零）：**
  `UA-03`(W02)、`UA-04`(W03)、`UA-05`(W03)、`UA-07`(W04)、`UA-08`(W05)、`UA-12`(W01)、`UA-13`(W07)、`UA-14`(W08)、`UA-20`(W06)、`UA-21`(W07 止血 → F01 重写)、`UA-22`(W09)、`UA-23`(W09)、`UA-24`(W10)、`UA-25`(W10)、`UA-27`(W03)、`UA-29`(W00a)、`UA-30`(W00b)、`UA-31`(W00c)、`UA-32`(W00c)、`UA-33`(W00d)、`UA-34`(W03)、`UA-35`(W00d)、`UA-36`(W00e)、`UA-37`(W00e)、`UA-38`(W00f)、`UA-39`(W00g)、`UA-40`(W00g)、`UA-41`(W00g) → **28/28**。
- **P2 缺陷（16 项，全在 Phase 2 清零）：**
  `UA-01`(W12)、`UA-02`(W15)、`UA-06`(W16)、`UA-09`(W13)、`UA-10`(W13)、`UA-11`(W16)、`UA-15`(W12)、`UA-16`(W13)、`UA-17`(W12)、`UA-18`(W14)、`UA-19`(W16)、`UA-26`(W14)、`UA-28`(W11)、`UA-42`(W17)、`UA-43`(W17)、`UA-44`(W17) → **16/16**。
- **上游功能（11 项，全在 Phase 3 落地）：**
  `UF-01`(F02)、`UF-02`(F03)、`UF-03`(F04+F05)、`UF-04`(F01)、`UF-05`(F06)、`UF-06`(F08)、`UF-07`(F07)、`UF-08`(F10)、`UF-09`(F08)、`UF-10`(F09)、`UF-11`(F11) → **11/11**。
- **私有原创功能（8 项，全在 Phase 4 落地）：**
  `XF-01`(X01)、`XF-02`(X03)、`XF-03`(X02)、`XF-04`(X04)、`XF-05`(X05)、`XF-06`(X06)、`XF-07`(X07)、`XF-08`(X08) → **8/8**。
- **硬重构（6 项，全量闭环）：**
  `XR-01`(并入 W00a)、`XR-02`(R02)、`XR-03`(前置为 Phase 3 的 R03)、`XR-04`(R04)、`XR-05`(R05)、`XR-06`(并入 X03) → **6/6**。
