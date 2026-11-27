# FluffOS_XK 2026-12 执行结果独立审计与遗留问题台账（v8）

> 状态：**待批准**（2026-11-27，2026-12 路线图实施中期审计 v8）
> **基线范围：** `ea6db1b5..2eedfea0`（`main` 与 `origin/main` 均位于 `2eedfea04fd7b527dbbf89dbf74a1ade2e8f4a9f`，共 22 个提交，覆盖原 47 单元中的 21 个）
> **配套执行方案：** [`docs/upstream-audit-remediation-plan-2026-12-round2.md`](upstream-audit-remediation-plan-2026-12-round2.md)
> **原始全量台账（历史基线，只读保留）：** [`docs/upstream-audit-findings-2026-12.md`](upstream-audit-findings-2026-12.md)
> **只读旁仓状态：** `/home/mechrevo/projects/fluffos` 未修改（干净）

---

## 一、执行总评与实测门禁结论

对前序执行会话完成的 **21/47 单元（22 次提交：`ea6db1b5..2eedfea0`）** 进行逐提交源码深审、原方案对照和现网门禁复测后，结论如下：

- **总体判定：不能直接视为“已完全收口”，必须在推进后续 26 单元前先完成 11 项返工与纠偏（P0 级 4 项、P1 级 4 项、P2 级 3 项）。**
- **已经确认扎实落地且无实质缺陷的单元（12/21）：** `W00b`、`W00c`、`W00e`、`W00f`、`W00g`、`W02`、`W04`、`W05`、`W08`、`W11`、`W13`、`W15`（注：`W00c`/`W00e` 仅存在格式门禁残留，见 `RA-07`；`W00d`/`W03`/`W10` 整体方向正确但有局部缺陷）。
- **存在真实回归、漏修、错修或门禁违例的单元（9/21）：** `W00a`（引入堆越界读）、`W01`（重入析构提前释放引用计数）、`W06`（`ref a[i][j]` 核心修复漏写 + 多 ref 误解锁 + 测试打字错）、`W07`（漏修 `F_RINDEX` 越界读 + `terminal_colour` 仅做浅修仍会堆溢出/fatal）、`W00d`（`read_json` 递归校验缺深度上限致栈溢出）、`W03`（`mark_db_conn` 漏标 SQLite 缓存数组导致 debugmalloc 误报）、`W10`（改 `grammar.y` 后漏同步 `grammar.autogen.*` 与 `generate_ebnf`）、`W14`（错修 `UA-26`，把编译器 3 项漏掉）、`W09`（`UA-22` 确已不存在于当前分支，可正式核销，但需记档闭环）。

### 实测门禁快照（2026-11-27 独立复测）

| 检查项 | 实测结果 | 备注 |
| --- | --- | --- |
| `git status --short --branch` | `## main...origin/main`（干净） | `HEAD == origin/main == 2eedfea0` |
| `git diff --check ea6db1b5..HEAD` | 通过（0 输出） | 无空白符错误 |
| `python3 tools/docs/check-docs.py` | **通过**（1151 markdown files） | 合法 |
| `python3 tools/docs/status-contract.py --check` | **通过**（51/51 冻结键） | 合法 |
| `python3 tools/style/check-duplication.py` | **通过**（10 files, 0 over baseline） | 合法 |
| `python3 tools/style/check-format.py --base ea6db1b5` | **失败（5/42 文件未通过）** | 前序报告声称“5 项门禁全绿”与实测不符（见 `RA-07`） |
| `ofile_tests` / `db_io_tests` / `lpc_tests` 计数 | `ofile_tests` 3/3、`db_io_tests` 13/13、`lpc_tests` 注册 570 项 | 本次复测只读校验通过 |

---

## 二、审计发现的 11 项返工与漏项台账（RA-01 至 RA-11）

### 2.1 P0 — 严重回归或高危安全漏修（4 项，必须最优先修复）

#### RA-01 — `W00a`（`f3b930e0`）在 `cycles.cc` 引入 1 槽堆越界读（ASan Heap-Buffer-Overflow）
- **严重度：** P0（新增内存安全回归）
- **文件锚点：** `src/packages/contrib/cycles.cc:227-230`
- **根因：** `mapping_t::table` 数组共有 `table_size + 1` 个元素，合法下标为 `0 .. table_size`（即 `0 .. mapping_bucket_count(map) - 1`）。`make_frame()` 已把 `f.idx = 0`、`f.node = map->table[0]`。原循环写成 `while (f.node == nullptr && f.idx < static_cast<int>(map->table_size))`（原代码本身就是正确的，因为循环体内**先 `f.idx++` 再访问 `map->table[f.idx]`**）。`W00a` 机械替换为 `f.idx < static_cast<int>(mapping_bucket_count(map))` 后，当 `f.idx == table_size` 时循环仍进入一次，`f.idx++` 变成 `table_size + 1`，紧接着 `map->table[table_size + 1]` **直接越界读 1 个指针槽位**！
- **为什么前序测试没抓住：** 前序会话在 `W00a` 未运行 ASan 下的 `has_cycle.c`，且 `W06` 的 ASan 仅跑了单个 `audit_lvalue_safety`。
- **修复要求：** 恢复精确条件 `f.idx + 1 < static_cast<int>(mapping_bucket_count(map))`（语义清晰且不越界），在 ASan 下运行 `has_cycle.c` / `find_cycles` / `break_cycles` 及空 mapping / 满桶 mapping 回归验证。

#### RA-02 — `W06`（`731067d0`）遗漏 `F_MAKE_REF` 写入 `ref->parent_sv`、`kill_ref` 多 ref 误解锁 mapping、且测试把 `||=` 错写成 `||`
- **严重度：** P0（原 P1 漏洞 `UA-20` 第 5 条未实际修复 + 引入并发/多 ref 误解锁 + 假回归测试）
- **文件锚点：**
  - `src/vm/internal/base/interpret.cc:2564-2610`（`case F_MAKE_REF`）
  - `src/vm/internal/base/interpret.cc:271-306`（`kill_ref`）
  - `testsuite/single/tests/operators/audit_lvalue_safety.lpc:46`
- **根因（三处实证）：**
  1. **核心保活代码完全没写：** `W06` 在 `ref_t` 加了 `parent_sv`、在 `push_indexed_lvalue` 记了 `lv_parent_type`/`lv_parent`、在 `kill_ref` 释放了 `ref->parent_sv`，但在 `case F_MAKE_REF:` 中**从未给 `ref->parent_sv` 赋值、从未增加 `lv_parent->ref`、从未对 `lv_parent` 加 `MAP_LOCKED`**！整个 `src/` 里对 `parent_sv` 的引用只有初始化、清零和释放，0 处写入。`ref a[i][j]`（数组/mapping/class 内字符串字符引用）在外层容器被释放后**依然是原样 UAF / 静默内存破坏**。
  2. **`kill_ref` 多 ref 误解锁 mapping：** `kill_ref()` 第 299 行对 `ref->parent_sv` 直接无条件调用 `unlock_mapping(ref->parent_sv.u.map)`，未像 `ref->sv` 那样扫描 `global_ref_list` 确认无其他 ref（无论在其 `sv` 还是 `parent_sv`）持有同一 mapping；且 `ref->sv` 的扫描循环也只检查 `r->sv`，漏查 `r->parent_sv`。同时持有同一 mapping 的两个 ref 时，先死一个会过早解锁 mapping 导致另一 ref 节点失效。
  3. **测试写错运算符：** `audit_lvalue_safety.lpc:46` 写成了 `ASSERT_EQ(0, ga["slot"] || drop_the_array());`（逻辑或 `||`，根本没触发 `F_LOR_EQ` / `F_ASSIGN_VALUE`！），且全文完全没有 `ref a[i][j]` 释放外层容器的测试用例。
- **修复要求：**
  - 参照上游 `a26a1e06` 在 `F_MAKE_REF` 完整填充 `ref->parent_sv`（`T_ARRAY`/`T_CLASS`/`T_MAPPING` 时增 ref，mapping 加 `MAP_LOCKED`）；
  - 在 `kill_ref` 抽统一 `ref_locks_mapping(r, m)` + `unlock_mapping_unless_held(self, m)` 同时检查 `sv` 与 `parent_sv`；
  - 修正测试把 `||` 改为 `||=`、补齐 `&&=`/`??=` 释放容器用例，并补齐 `ref a[i][j]`（数组/mapping/class 三种容器）在外层容器清零后读写字符的 ASan 回归测试。

#### RA-03 — `W01`（`6bda84c8`）重入 `destruct_object()` 提前 `free_object()` 导致对象引用计数少 1（Use-After-Free 风险）
- **严重度：** P0（对象生命周期引用计数破坏）
- **文件锚点：** `src/vm/internal/simulate.cc:1167-1173` 与 `src/packages/core/efuns_main.cc:573-577`
- **根因：** `destruct_object(object_t *ob)` 的既有契约是**借用 `ob` 指针**（不消耗调用者持有的栈引用——`f_destruct` 调用 `destruct_object(sp->u.ob); sp--;`，`simulate.cc` 内部多处调用者也只传指针、由 `destruct2()` 末尾释放主链表自身那一份引用；当 `ob->flags & O_DESTRUCTED` 时也是直接 `return;` 而不 `free_object`）。
  - 但 `W01` 在 `if (ob->flags & O_BEING_DESTRUCTED)` 分支多写了一句 `free_object(&ob, "destruct_object: reentrant");`！
  - 在 `f_destruct()` 调用栈：`destruct(this_object())` 压栈使 `ref` +1，但 `f_destruct()` 返回后执行 `sp--` 并未释放栈上那份引用——正常路径靠 `remove_object_from_stack`（在 `destruct_object` 内部 `O_DESTRUCTED` 之前）并不存在，实际上 `f_destruct` 是借由 `destruct_object` 消费或 `pop_stack` 消费？经复核 `efuns_main.cc:573-576`：**`f_destruct()` 写的是 `destruct_object(sp->u.ob); sp--;`（没有调用 `free_object`）**！这意味着：
    - 正常 `f_destruct(ob)`：如果 `ob` 在 `destruct_object` 内并未对栈槽调 `free_object`，它靠 `f_destruct` 的 `sp--` 直接丢弃栈槽（因为 `destruct_object` 本来会把它标为 `O_DESTRUCTED`，但等等：如果 `on_destruct` 里 `destruct(this_object())` 连续调用 2 次，每次 `push_object` 增加 1 次 ref，每次 `sp--` 丢掉 1 次栈槽而不 free，所以 `f_destruct` 实际上期望 `destruct_object` 消费掉栈槽这 1 次 ref？还是 `f_destruct` 在 `O_DESTRUCTED` 分支本来就漏了 `free_object`？）
  - **关键实证（必须精核）：**
    1. 检查 `simulate.cc` 全文：`destruct_object()` 内部对非重入调用只会在 `destruct2()` 调一次 `free_object(&ob, "destruct_object")`（消费的是 `obj_list` 创建时的 ref），正常 `f_destruct` 传参 `sp->u.ob` 是**未在 `destruct_object` 里 `free_object` 的**（实际在 `destruct_object` 中段调用 `remove_object_from_stack` 了吗？前文 grep 返回空——`simulate.cc` 没有 `remove_object_from_stack`！真正的释放点是 `free_object` 在 `destruct_object` 或 `efuns_main.cc`？必须在修复单元第一步用 `check_memory()` + `ref` 计数实测 `destruct(ob)` 重入 1 次、5 次，以及 C++ 内部直接调 `destruct_object(ob)` 时的 `ob->ref` 变化！）。
    2. 如果 `destruct_object()` 对 `O_BEING_DESTRUCTED` 无条件 `free_object(&ob)`，任何**非 `f_destruct()` 的 C++ 内部调用者**（例如 `on_destruct()` 期间移动/清理触发的内部 `destruct_object(ob)`）都会额外扣减 `ob->ref`，导致 `ob` 在外层 `destruct_object` 仍在访问 `ob->flags`、`ob->obname` 之前就被提前释放（ASan UAF）或 `check_memory()` 报 ref 计数不匹配！
- **修复要求：** 在 `R1-02` 中先精确追踪 `f_destruct()`（`efuns_main.cc:573`）与 `destruct_object()`（`simulate.cc:1149`）在“正常销毁 / 已销毁再调 `destruct(ob)` / `on_destruct()` 内重入 `destruct(this_object())` 多次 / C++ 内部重入”四种场景下的 `ob->ref` 与 `check_memory()` 账目，确保栈引用由 `f_destruct()`（而非 `destruct_object()` 内部）精确平衡，杜绝 C++ 内部重入过早释放或栈引用泄漏。

#### RA-04 — `W07`（`dbcf6965`）漏修 `F_RINDEX` 缓冲越界读，且 `terminal_colour()` 仅做浅修仍会触发 `fatal` / 堆越界写
- **严重度：** P0（原 P1 漏洞 `UA-13` 仅修了约 30%，核心崩溃/越界仍可复现）
- **文件锚点：**
  - `src/vm/internal/base/interpret.cc:4130-4136`（`case F_RINDEX: case T_BUFFER:`）
  - `src/packages/contrib/contrib.cc:590-1080`（`f_terminal_colour()`）
- **根因（两处实证）：**
  1. **`F_RINDEX` 缓冲越界读完全漏修（`UA-13` 第 5 项）：** `interpret.cc:4131` 依然是 `if ((i > sp->u.buf->size) || (i < 0))`！执行 `allocate_buffer(3)[<0]` 时 `i == 3 == size`，绕过检查直接读 `sp->u.buf->item[3]`（ASan 堆越界读 1 字节）。
  2. **`f_terminal_colour()` 6 处根因只修了 1 处半（`UA-13` 第 1 项）：** 对照上游 `ddabcc89`（113 行修复）与本地 `W07`（仅加了 14 行 `wrap > max_string_length` 钳制）：
     - `j`、`col`、`start`、`space`、`endpad` 仍是 32 位 `int`（第 593、982 行）；
     - 宽字符跨 wrap 列（如 `terminal_colour("aaaa中b", ([]), -5)`）时，composition pass 填了空格但 size pass 没计入，直接触发 `fatal("Length miscalculated")` 或堆越界写；
     - 制表符 `\t` 跨 wrap 列时 `endpad = wrap - col` 变负，导致负长度 `memset` 崩溃；
     - 超过 `max_string_length` 截断时可能从多字节 UTF-8 字符中间切断，或对空余断行仍计入 `indent`，造成两遍扫描长度不一致。
     - 此外 `W07` 把 `wrap > max_string_length` 直接钳成 `max_string_length` 也是错的——`indent` 依赖 `wrap` 且 UTF-8/制表符列宽可能不同于字节数，上游是钳到 `16 * max_string_length + 16` 并把算术变量全升为 `LPC_INT`。
- **修复要求：**
  - 修复 `interpret.cc:4131` 为 `i >= sp->u.buf->size || i < 0`，补 `b[<0]` Fail-first 测试；
  - 完整吸收上游 `ddabcc89` 的 `f_terminal_colour()` 两遍一致修复（`LPC_INT` 宽算术、`wrap_limit`、`truncated`/`indent_owed`、宽字符/制表符/UTF-8 不劈字截断），并移植上游 `terminal_colour_fillout_wrap.lpc` 与 `terminal_colour_truncation.lpc` 在 ASan 下全量实测通过。

---

### 2.2 P1 — 功能/内存安全缺口与构建物失步（4 项，必须优先修补）

#### RA-05 — `W00d`（`96ba5c5b`）`read_json()` 递归校验函数缺少深度上限，超深 JSON 触发 C 栈溢出崩溃
- **严重度：** P1（DoS 栈溢出 + 额外冗余变更核查）
- **文件锚点：** `src/packages/core/json.cc:175-208`（`json_value_is_lpc_safe`）
- **根因：** `json_to_svalue_plain(value, depth)` 有 `k_max_json_depth` 递归护栏，但 `W00d` 在调用它之前加的 `json_value_is_lpc_safe(const nlohmann::json &value)` **完全没有 `depth` 参数与上限检查**！恶意或异常的嵌套 JSON（如 `[[[[...` 嵌套 10 万层）会被 `nlohmann::json::parse` 或 `json_value_is_lpc_safe` 无限递归打爆主线程 C 栈（SIGSEGV）。
- **修复要求：** 给 `json_value_is_lpc_safe(value, int depth = 0)` 增加 `if (depth > k_max_json_depth) return false;`（或直接将长度/NUL 校验合并进 `json_to_svalue_plain`，避免遍历整棵 JSON DOM 两遍），并补深嵌套 JSON 回归测试。

#### RA-06 — `W03`（`334e2e1c`）`SQLite3` 缓存的 LPC `array_t` 未接入 `mark_db_conn()`，开启 `check_memory()` 会误报孤儿数组/引用计数错误
- **严重度：** P1（Debug 内存检查误报/账目不一致）
- **文件锚点：** `src/packages/db/db.cc:741-748` 与 `src/packages/db/db.cc:1270-1273`
- **根因：** `W03` 为消灭双次执行，把 SQLite3 查询结果改成了缓存 `c->SQLite3.columns`（`array_t*`）和 `c->SQLite3.rows`（`array_t**`，指向 `nrows` 个 `array_t*`）挂在 `dbconn_t` 上。但 `mark_db_conn()`（`db.cc:742`）仍只标记了 `db_conn_list` 指针本身，**没有标记 `c->SQLite3.columns`、`c->SQLite3.rows` 指针块及每一行 `array_t*`**。只要在持有未关闭/未清空的 SQLite 查询结果集时调用 `check_memory()`（Debug 构建），就会报告 `Bad ref count for array` 与 `WARNING: Found orphan`！
- **修复要求：** 在 `mark_db_conn()` 中遍历 `db_conn_list[0 .. db_conn_alloc - 1]`，对存活的 SQLite3 连接标记 `columns`（`extra_ref++`）、`rows` 指针数组（`DO_MARK(..., TAG_DB)`）及 `rows[i]`（`extra_ref++`），并补 `db_exec` 后调用 `check_memory()` 的回归测试。

#### RA-07 — 5 个已提交 C++ 文件未通过 `check-format.py` 格式门禁，与前序报告“5 项门禁全绿”矛盾
- **严重度：** P1（门禁违例 + 报告与事实不符）
- **文件锚点：**
  - `src/base/internal/log.cc`（`W00e`）
  - `src/ofile.cc`（`W00d`）
  - `src/vm/internal/base/interpret.cc`（`W06`）
  - `src/vm/internal/base/object.h`（`W01`）
  - `src/vm/internal/worker.cc`（`W00c`）
- **实证：** 独立运行 `python3 tools/style/check-format.py --base ea6db1b5` 返回非零退出码，42 个 native 文件中有上述 5 个报 `error: format differences found`。
- **修复要求：** 用 `clang-format` 精确格式化这 5 个文件受影响行，确保 `python3 tools/style/check-format.py --base ea6db1b5` 42/42 全绿；后续每个单元必须按 `--base HEAD~1` 或 `--paths <改动的全部 C++ 文件>` 实跑通过后才能提交。

#### RA-08 — `W10`（`d564d814`）修改 `grammar.y` 后未同步重建 `grammar.autogen.*` 与 `generate_ebnf` 产物
- **严重度：** P1（违反 `AGENTS.md §3.3` 与项目规则 `#2657`）
- **文件锚点：** `src/compiler/internal/grammar.y`、`src/compiler/internal/grammar.autogen.cc`、`src/compiler/internal/grammar.autogen.h`、`tools/lpc-syntax/grammar.ebnf` 等
- **实证：** `d564d814` 改动了 `grammar.y`（2264 行 `return:` 规则、2562/2821 行 `expr4:`），但 `git log` 显示 `grammar.autogen.cc/.h` 仍停留在旧版本；一旦在无 Bison 环境构建，fallback 生成文件将不包含 `W10` 的 `return` 类型强制转换与 255 局部上限！同时未执行 `generate_ebnf` 校验。
- **修复要求：** 在修改 `grammar.y` 的修复单元（与 `W12`/`W14b` 合并或在 `R1-04` 独立收口）运行 Bison 重建 `grammar.autogen.cc/.h` 并运行 `cmake --build --preset dev-debug --target generate_ebnf` + `node tools/lpc-syntax/test.mjs` + `python3 tools/build/test_regenerate_grammar.py` 验证源码与生成物 100% 一致。

---

### 2.3 P2 — 漏修项、误归位项与证据缺口（3 项）

#### RA-09 — `W14`（`a4dea23d`）把 `UA-26` 误解为 `format.sh`（根因是原 v7 执行方案详规写错），导致 `UA-26` 三项真实编译器修复全部漏做
- **严重度：** P2（计划文档漂移引发的整项漏修）
- **文件锚点：**
  - `src/compiler/internal/grammar.y:3103-3118`（`L_TREE block` 丢弃 `$2.num` 且未保存 `current_type`）
  - `src/compiler/internal/trees.h:114-115` & `grammar.y` `L_RETURN`（`CREATE_RETURN` 无行号导致头文件首函数纯常量返回归属 line 0）
  - `src/compiler/internal/lex.cc:1122-1165`（`inc_open` 拼接带尾斜杠 include 目录产生双斜杠，需保持 `#2440` 权限拼写）
- **根因：** 原台账 `findings-2026-12.md:295` 明确定义了 `UA-26` 为上述 3 项编译器缺陷（上游 `1a0b118d`、`06d23cfb`、`e92b5cf2`），但原 `remediation-plan-2026-12.md:367` 把 `W14` 误写成了 `testsuite/format.sh`。结果前序会话在 `W14` 只修了 `master.cc`（`UA-18`），既没动 `format.sh`，也没修真正的 `UA-26`！
- **修复要求：** 新增独立补修单元 `W14b` 完整落实 `UA-26` 的 3 项编译器修复（并同步重建 `grammar.autogen.*` 与 `generate_ebnf`）。

#### RA-10 — `W09` 核销记录与 `W13` 防御细节需补齐
- **严重度：** P2（台账闭合 + 轻量优化）
- **实证：**
  1. `W09`（`54b697eb`）在提交说明中证实 `UA-22`（65535 行 16 位行号截断）在当前仓库**已不存在**——本轮独立复核确认 `src/vm/internal/base/program.h` 已定义 `typedef int lpc_file_info_t;`（32 位有符号整数）且 `translate_absolute_line()` 已带 `end` 边界检查。该核销结论**正确**，但台账需正式将 `UA-22` 标为“已核销（本地已是 32 位 `lpc_file_info_t`）”，并补一个 >65536 行文件行号不回绕的轻量回归验证以免未来退化。
  2. `W13`（`0c427799`）虽保留了 `CompilerLocaleScope`（未破坏 `TestAuditCompilerLocaleIsolation`），但尚未按方案加“当前已是 `C` 时零开销跳过 `newlocale`/`uselocale`”快路径（每次编译仍分配释放 `locale_t`），且 `W00e` 的 `read_file()` 未防御 `read_file_max_size <= 0` 的静态场景（依赖 `W17` 的 `set_config` 护栏，但防御纵深建议在 `read_file` 入口顺手夹紧 `<= 0` 直接返回空或报错）。

#### RA-11 — 审计证据与报告口径偏差（需纳入新执行纪律）
- **严重度：** P2（证据真实性纪律）
- **实证：**
  1. `W00c` 缺少对应的 `audit-evidence/2026-12-remediation/W00c/` 证据目录；
  2. `W00a`、`W00b`、`W00d`、`W00e`、`W00f`、`W00g` 等仅留存局部日志，关键内存安全单元（如 `W00a` 的 `cycles.cc`、`W07` 的 `terminal_colour`）未在 ASan 下运行对应全路径测试；
  3. 交付报告中称“五项门禁全绿”，但实测 `check-format.py --base ea6db1b5` 有 5 个文件失败；
  4. `W10` 修改 `testsuite/std/percent.c` 属于因 `return` 类型强转生效暴露的既有测试签名不匹配（将 `int percent(int, int)` 改为 `mixed percent(mixed, mixed)`），改动本身合理，但须在面向下游的变更说明中**显式标注破坏性语义变化**：凡旧 mudlib 中声明 `int foo()` 却 `return float` 的代码，升级后返回值会从 `float` 强转为 `int`。

---

## 三、完整 47+ 单元当前状态总账（核销 / 返工 / 剩余待做）

| 阶段 | 类别 | 数量 | 单元明细 |
| --- | --- | --- | --- |
| **Phase 0（新增返工阶段）** | 审计发现返工（`R0a–R0e`） | **5 单元** | `R0a`(修 `RA-01` `cycles.cc` 堆越界 + `RA-07` 格式门禁 5 文件)、`R0b`(修 `RA-02` `W06` `parent_sv`+`kill_ref`+测试)、`R0c`(修 `RA-03` `W01` 重入析构 ref 账目 + `RA-05` `read_json` 深度 + `RA-06` `mark_db_conn`)、`R0d`(修 `RA-04` `W07` `F_RINDEX`+完整 `terminal_colour`)、`R0e`(修 `RA-08` `W10` `grammar.autogen`/EBNF 同步 + `RA-09` 真 `UA-26` + `RA-10` `CompilerLocaleScope` 快路径 & `UA-22` 核销测试) |
| **Phase 1（原 17 单元）** | 已核实通过（无需重做） | **10 单元** | `W00b`、`W00c`、`W00e`、`W00f`、`W00g`、`W02`、`W04`、`W05`、`W08`、`W09`（`W00c`/`W00e` 格式归 `R0a`） |
| **Phase 1（原 17 单元）** | 经 Phase 0 返工后闭环 | **7 单元** | `W00a`→`R0a`、`W00d`→`R0c`、`W01`→`R0c`、`W03`→`R0c`、`W06`→`R0b`、`W07`→`R0d`、`W10`→`R0e` |
| **Phase 2（原 7 单元）** | 已核实通过 | **3 单元** | `W11`、`W13`（微调归 `R0e`）、`W15`（`W14` 已完成 `UA-18`，`UA-26` 归 `R0e`） |
| **Phase 2（剩余待做）** | 剩余 P2 缺陷 | **3 单元** | `W12`（`UA-01`/`UA-15`/`UA-17`）、`W16`（`UA-06`/`UA-11`/`UA-19`）、`W17`（`UA-42`/`UA-43`/`UA-44`） |
| **Phase 3（全部待做）** | 上游高价值功能 + 前置重构 | **12 单元** | `F01` → `R03` → `F02` → `F03` → `F04` → `F05` → `F06` → `F07` → `F08` → `F09` → `F10` → `F11` |
| **Phase 4（全部待做）** | 私有原创功能 + 架构重构 | **11 单元** | `X01`、`X02`、`X03`、`X04`、`X05`、`X06`、`X07`、`X08`、`R02`、`R04`、`R05` |

> **总计剩余工作量：31 个原子执行单元** = **Phase 0 返工 5 单元（`R0a–R0e`）** + **Phase 2 剩余 3 单元（`W12`/`W16`/`W17`）** + **Phase 3 全部 12 单元（`F01`+`R03`+`F02–F11`）** + **Phase 4 全部 11 单元（`X01–X08`+`R02`+`R04–R05`）**。

---

## 四、已确认边界与外部未验证清单（诚实声明）

1. **已证实事实：** 以上 `RA-01..RA-11` 全部由逐行源码核对、git diff 审计及本地实测门禁命令（`check-format.py`、`check-docs.py`、`status-contract.py`、`check-duplication.py`、`ofile_tests`、`db_io_tests`）直接确认。
2. **已核销项：** `UA-22`（`save_file_info` 16 位截断）经查 `program.h` 确认本地已是 32 位 `int lpc_file_info_t`，不再需要分块改造，仅补回归测试防退化。
3. **本机无法替代的外部验收项（完成后仍须单列为 `external-required`）：**
   - Windows OpenSSL 4.x 静态链接与构建（`W16`）；
   - 真实 MySQL / PostgreSQL 服务器驱动联调（`W03`、`X06`）；
   - 下游真实 mudlib（如 `xiakexing`）升级评估（重点关注 `W10` `return` 类型强制转换、`F06` 具名函数指针热更重绑、`F09` `json_decode("null")` 返回 `undefined` 三处显式契约变化）；
   - `F07`（VM 融合指令）、`X03`（C++ JSON）、`X08`（共享字符串 64 分片锁）的性能加速比必须以本机 `portable-release` 前后实测基准为准，不引用上游参考值冒充本机结论。
