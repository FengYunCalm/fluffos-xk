# FluffOS_XK 上游对照与 fork 深度审计：问题清单与功能价值台账

> 状态：**已完成全仓七轮审计与方案终审（待方案审批）**（2026-12）。本文经全仓 128 个手写 `.cc` 源文件逐目录遍历及第八轮只读自审修订：确认全仓模块无死角覆盖，所有结论均区分**静态源码确认**与**待实测/外部环境边界**。本台账共记录 **44 项缺陷（28 项 P1 + 16 项 P2）**、**11 项上游高价值功能（UF-01..UF-11）**、**8 项私有 fork 原创功能（XF-01..XF-08）**、**6 项高 ROI 架构重构（XR-01..XR-06）**。未获批前不改任何源码、测试或运行环境。

## 基线与边界

| 项目 | 已核验事实 |
| --- | --- |
| 本地 fork | `main`，`2bf391414ba59c128926f24f5fc640e788f92760`，工作区和暂存区仅含本次两份审计/方案文档，与 `origin/main` 同头 |
| 正式上游 | 远端默认分支 `master`（短 SHA `d80f049c`，存在于旁仓 `/home/mechrevo/projects/fluffos` 的 `refs/remotes/upstream/master`）。已取回提交与源码对象 |
| 旁仓保护 | `/home/mechrevo/projects/fluffos` 原 `main`（短 SHA `5f5a7750`），工作区干净；未切分支、未合并、未改 origin |
| 分叉 | merge-base `277d0b1cbc4350844d9aff07a604dfa519650d9e`；fork 独有 881 提交，上游独有 411 提交 |
| 权限 | 本轮只读审阅与方案修订；源码、测试、运行目录、既有 driver 进程、下游数据、发布和部署不动 |

“静态确认”表示直接核对当前源码即可证明问题存在，不表示已在运行时实测。本清单分四部分：
- **UA-01 至 UA-44**：经全仓 128 个手写 `.cc` 遍历核实的缺陷/隐患（P1 共 28 项；P2 共 16 项）。
- **UF-01 至 UF-11**：上游全部有实用价值的增强功能清单（逐项核对与本地 owner 多核/热重载/契约的兼容性后纳入执行方案）。
- **XF-01 至 XF-08**：面向 FluffOS_XK 私有 fork 独有架构（多核 owner + Promise + Gateway + 数据库 + 加密 + 高性能底座）的原创高价值功能新增。
- **XR-01 至 XR-06**：直接消除反复踩坑根因、削减巨型文件与重复代码的高 ROI 架构重构。

## 已读覆盖与续审位置

| 节点 | 已读范围 / 完成标准 | 状态 |
| --- | --- | --- |
| 分叉、仓库保护、既有决策 | 两仓状态、远端 HEAD、分叉计数、11 月报告与路线图的未决项 | 已读 |
| Parser | `parse_sentence` 共用入口、两个 LPC 入口、`get_the_error`、解析深度与异常清理边界；对照 `02b5f75a` | 已读（UA-01） |
| 编译、诊断、生成物 | 常量及控制流字节码、反汇编、`catch`/`acatch`/`__TREE__` 语义、局部槽分配、65536 行文件、return 类型强制、include 规范化 | 已读（UA-02、UA-14、UA-17、UA-22、UA-23、UA-24、UA-25、UA-26） |
| VM、对象、重编译 | 帧类型、对象销毁、lvalue/range/logical-assign/member/ref 内存安全、函数指针注册表、存档解析边界 | 已读（UA-12、UA-15、UA-20、UA-21） |
| owner、Promise、async、DB、外部进程 | 代际身份、回调释放/完成、锁对称、SQLite 执行返回码、Postgres 空密码、准入与关闭、owner 契约 | 已读（UA-03、UA-04、UA-05、UA-06、UA-27） |
| 驱动、网络、配置 | 启动和事件循环、clean_up 误触发 lazy reset、输入/输出与延迟清理、socket/gateway/TLS、locale 与运行配置 | 已读（UA-07、UA-08、UA-09、UA-10、UA-11、UA-28） |
| 其余包与平台底座 | 全仓 128 个手写 `.cc` 逐目录遍历完成（含 `src/` 顶层、`base/`、`net/`、`vm/`、`compiler/` 与 21 个 `packages/*` 全部源文件） | 已读（UA-13、UA-16、UA-21、UA-29..UA-44） |
| 工具、测试、兼容与 CI | 构建选项、生成、`generate_ebnf`、隔离 runner、`check-docs.py`、CI 与门禁实际入口 | 已读（UA-18、UA-19） |
| 上游 411 提交逐条反证与功能评估 | 核销已存在实现、剔除不适用项、筛选全部有价值功能增强（UF-01..UF-11） | 已读（完整台账见末节） |

---

## 一、已核实缺陷清单（UA-01 至 UA-44）

### 1.1 高优先级缺陷（P1：内存安全、崩溃、并发竞争、数据/状态破坏，共 28 项）

#### UA-03 — `async_db_exec()` 在数据库校验或句柄捕获失败时泄漏回调函数指针引用

- **P1，静态确认。** [`async.cc`](../src/packages/async/async.cc) 的 `f_async_db_exec()` 在 `valid_database("exec", info)` 和 `db_capture_generation()` 之前执行 `cb->f.fp->hdr.ref++`，只为 `bound_args` 注册了 `DEFER` 释放，未为 `cb->f.fp` 注册异常退出释放。当权限校验拒绝或句柄无效抛出 `error()` 时，函数指针引用永久泄漏 +1。
- **上游：** `2a7e23e3`。

#### UA-04 — `f_db_connect()` 与 `dbexecthread` 存在无锁写 `db_conn_list`/连接槽与跨 apply 悬空指针风险

- **P1，静态确认。** [`db.cc`](../src/packages/db/db.cc) 在 `PACKAGE_ASYNC` 启用时：`create_db_conn()` 分配槽位后即释放 `db_mutex`；随后 `f_db_connect()` 无锁持有裸指针 `db = find_db_slot(handle)`，并在无锁状态下写 `db->type`、`db->c`、`db->flags |= DB_FLAG_READY` 或在失败分支调用 `free_db_conn(db)` 修改全局 `db_conn_used`。同时 `SQLite3_connect()` 内部调用 `check_valid_path()` 触发 master apply，若回调重入 `db_connect()` 触发 `RESIZE(db_conn_list, ...)`，外层 `db` 指针即刻悬空（UAF）。

#### UA-05 — `SQLite3_connect()` 未拦截 `check_valid_path()` 返回 `nullptr`，失败时可能打开匿名临时库

- **P1，静态确认。** [`db.cc`](../src/packages/db/db.cc) 的 `SQLite3_connect()` 调用 `check_valid_path(database, master_ob, "sqlite3_connect", 1)` 后未判空，直接传给 `sqlite3_open(filename, &c->SQLite3.handle)`。SQLite3 收到 `nullptr` 会打开私有临时库并返回 `SQLITE_OK`，直接绕过路径权限拦截。

#### UA-07 — `socket_close(SC_DO_CALLBACK)` 关闭回调重入并复用槽位会误杀新 socket（含异步派发边界修正）

- **P1，静态确认（二审补充关键事实）。** [`socket_efuns.cc`](../src/packages/sockets/socket_efuns.cc) 的 `socket_close()` 在 `flags & SC_DO_CALLBACK` 时先调用 `call_callback(fd, S_CLOSE_FP, 1)`，无 `S_CLOSING` 防重入保护：
  1. 在主线程同步回退路径（`vm_owner_executor_available() == false`，本地默认模式），`dispatch_socket_queued_callback()` 会立刻 `vm_owner_drain_main_tasks(64)` 同步执行 close 回调；若回调里再 `socket_close(fd)` 并 `socket_create()` 复用同一 `fd` 槽位，返回外层后会直接误杀新 socket。
  2. **二审发现的本地独有差异：** 若在 owner executor 多核模式下运行，`dispatch_socket_queued_callback()` 把 close 回调异步入队后立即返回，此时若仅依赖 `DEFER` 清除 `S_CLOSING`，外层会直接关闭 socket，但 `close_callback` 参数里的 `fd` 在异步执行时可能已被新 socket 复用。必须在修复时明确：主线程同步路径用 `S_CLOSING` + `DEFER` 拦重入并按索引重读 `lpc_socks[fd]`，同时在异步 executor 模式下保持与既有 `socket_efuns` 契约一致并补充多核/单核双路径测试。
- **上游：** `dcd21c46`。

#### UA-08 — `on_user_logon()` 与 `add_message()` 在 LPC 回调移除交互会话后存在悬空访问与 `master` 引用泄漏

- **P1，静态确认（二审补充两处漏点）。**
  1. [`comm.cc`](../src/comm.cc) 的 `on_user_logon(interactive_t* user)`：`safe_apply_master_ob(APPLY_CONNECT, 1)` 若析构 `master_ob` 导致 `remove_interactive()` 立即 `FREE(user)`，随后失败分支仍解引用 `user->addr`/`user->addrlen`（UAF）。
  2. **二审新发现（同一函数）：** `on_user_logon()` 第 707 行执行 `add_ref(master_ob, "new_user")` 并在第 737 行才 `free_object(&master, "new_user")`，但第 715–722 行的 `connect()` 失败早退分支 **遗漏了 `free_object(&master, "new_user")`**，导致每次 `connect()` 失败/被拒都永久泄漏 1 次 `master_ob` 引用（以及 `remove_interactive(master_ob, 0)` 释放的是连接引用而非这份 `new_user` 保护引用）。
  3. [`comm.cc`](../src/comm.cc) 的 `add_message()` 在 `#ifdef SHADOW_CATCH_MESSAGE` 调用 `shadow_catch_message(who, data)` 后，未复核 `IP_VALID(ip, who)` 即调用 `handle_snoop(data, len, ip)`；非 shadow 分支与 `print_prompt()` 中 `if (ip->ob == nullptr || ...)` 也应统一改用 `IP_VALID(ip, ob)`（`print_prompt()` 先捕获 `object_t* ob = ip->ob`，因为 `apply_user_write_prompt_in_owner_frame` 若直接 `FREE(ip)`，再读 `ip->ob` 本身就是 UAF）。
- **上游：** `7a66f8bf`。

#### UA-12 — `O_NOTIFY_DESTRUCT` 与 `O_HEART_BEAT` 共享同一 bit（`0x01u`），且 `on_destruct()` 缺少重入保护

- **P1，静态确认。** [`object.h`](../src/vm/internal/base/object.h) 将 `O_HEART_BEAT` 与 `O_NOTIFY_DESTRUCT` 同定义为 `0x01u`；关闭析构通知会悄悄关掉对象心跳，开启心跳的对象在析构时又会被误触发 `on_destruct()`。同时 [`simulate.cc`](../src/vm/internal/simulate.cc) 的 `destruct_object()` 未在 `APPLY_ON_DESTRUCT` 窗口加 `O_BEING_DESTRUCTED` 重入守卫，且 [`interpret.cc`](../src/vm/internal/base/interpret.cc) 的 `push_object()` 仍有历史死分支 `ob->flags & O_BEING_DESTRUCTED`（启用标志前必须移除）。
- **上游：** `be75303b`。

#### UA-13 — `terminal_colour()` 崩溃/越界写与 64 位参数窄化残余（共 6 处）

- **P1，静态确认（二审补齐第 6 处 `F_VOID_ASSIGN`）。**
  1. [`contrib.cc`](../src/packages/contrib/contrib.cc) 的 `f_terminal_colour()`：`int j`/`int endpad` 窄化、缺大 `wrap` 钳制、宽字符跨 wrap 与多字节 UTF-8 截断处理缺失，会触发 `fatal("Length miscalculated")` 或堆缓冲区越界写。
  2. [`contrib.cc`](../src/packages/contrib/contrib.cc) 的 `f_repeat_string()`：`int repeat` 32 位回绕。
  3. [`core/rc.cc`](../src/packages/core/rc.cc) 的 `get_config_item()`：`int num` 32 位回绕。
  4. [`contrib.cc`](../src/packages/contrib/contrib.cc) 的 `f_roll_MdN()`：硬编码 3 参读取栈，开启 `PACKAGE_DWLIB`（2 参 spec）时越界读调用方栈槽。
  5. [`interpret.cc`](../src/vm/internal/base/interpret.cc) 的 `F_RINDEX` `T_BUFFER` 分支：`i > sp->u.buf->size` 漏拦 `i == size`（`b[<0]` 越界读 1 字节）。
  6. **二审新发现：** [`interpret.cc`](../src/vm/internal/base/interpret.cc) 的 `F_VOID_ASSIGN` `T_LVALUE_CODEPOINT` 分支（第 3530 行）直接做 `UChar32 newc = sp->u.number;` 窄化为 32 位后再传入 `assign_lvalue_codepoint()`，使 `s[0] = 0x100000041` 静默截断为 `'A'` 写入，而同文件 `assign_value_to_lvalue()`（第 101 行）已保持 `LPC_INT` 完整宽度。
- **上游：** `ddabcc89`、`a26a1e06`（尾提交修复 `void_assign`）。

#### UA-14 — `compatible_types()` / `compatible_types2()` 对右侧 class 类型执行未定义位移（UB）

- **P1，静态确认。** [`compiler.cc`](../src/compiler/internal/compiler.cc) 仅检查 `t1 & TYPE_MOD_CLASS`，漏检 `t2 & TYPE_MOD_CLASS`，当 `t2` 为 class 时执行 `1 << t2`（位移量 ≥ 128，C++ UB）。
- **上游：** `ddabcc89`。

#### UA-20 — VM 5 处高危内存安全缺陷（成员/逻辑赋值/范围/字符串字符引用 UAF、堆越界写与异常泄漏）

- **P1，静态确认（二审深挖 `interpret.cc` 发现的重大遗漏）。** 逐行核对本地 [`interpret.cc`](../src/vm/internal/base/interpret.cc) 确认以下 5 处上游在 `a26a1e06` 审查与 fuzz 中发现的固有漏洞在本地 **全部存在**：
  1. **`F_MEMBER_LVALUE` 立即 `free_class(arr)` 导致 UAF（第 3882–3900 行）：** 对临时 class（如 `mk()->x = 5` 或死亡局部变量的 `F_TRANSFER_LOCAL`）取成员左值时，刚拿到 `arr->item + i` 就调用 `free_class(arr)` 把 `ref == 1` 的 class 当场释放，紧接着赋值直接读写已释放堆内存（ASan heap-use-after-free）。
  2. **`F_LOR_EQ` / `F_LAND_EQ` / `F_NULLISH_EQ` 跨 RHS 未保活容器导致 UAF（第 2750–2793 行）+ buffer byte 真值错判：** 逻辑赋值先压入容器内部左值，再执行任意 LPC 右侧表达式（可释放容器如 `ga[0] ||= drop()`），最后由 `F_ASSIGN_VALUE` 写入已释放内存（ASan heap-use-after-free）；同时 `F_LOR_EQ`/`F_LAND_EQ` 仅检查 `T_NUMBER`/`T_REAL`，未解包 `T_LVALUE_BYTE`，导致 `b[i] ||= v` 在字节为 `0` 时误判为真而永不赋值。
  3. **`store_range_lvalue()` 未复核容器类型与长度导致堆缓冲区溢出（第 1126–1286 行）：** `x[a..b] &&= rhs` 中 RHS 可把 `x` 替换为更短的数组/字符串/buffer 或完全不同类型，随后 `store_range_lvalue()` 仍沿用旧 `ind1`/`ind2`/`size` 复制，触发 ASan heap-buffer-overflow 或崩溃。
  4. **`F_VOID_ASSIGN` `T_LVALUE_RANGE` 先 `sp--` 导致 RHS 异常泄漏（第 3524 行）：** `copy_lvalue_range(lval, sp--)` 先把 `sp` 降到 RHS 下方，当 `copy_lvalue_range()` 抛出 `"Illegal rhs"` 时异常展开不再释放 RHS。
  5. **`ref a[i][j]`（容器内字符串字符引用）未保活外层容器 `parent_sv` 导致 UAF / 静默内存破坏（第 915–918、2482–2495 行）：** `push_indexed_lvalue` 的 `T_STRING` 分支直接覆盖 `lv_owner_type = T_STRING; lv_owner_str = lv->u.string;`，丢弃外层数组/映射/class 容器；被调函数释放外层容器后，通过 `ref` 读写 `cp->owner` 直接命中已释放槽位或被映射节点池复用的无关变量。
- **说明：** 这 5 处均可在**不改变任何现有公开接口**的前提下独立修补，也可与 UF-07（VM 融合存储优化）协同落地，先以独立 P1 安全修复闭环最稳妥。

#### UA-21 — `pluralize("a of b")` 负长度分配崩溃，及 `"lotus"` / 单字母末词复数错误

- **P1，静态确认（二审补漏）。** [`contrib.cc`](../src/packages/contrib/contrib.cc) 的 `pluralize()` 在 `str = "a of b"` 时，先截得 `" of b"` 使 `sz = 1`，再判断 `sz > 1` 虽不进入 `"a "` 分支，但对 `"a  of b"`（`sz == 2`，`str[1] == ' '`）得出 `plen = 0` 后 `rel = ""`；更关键的是对 `"a of"` 或形如 `"an of b"` / 剥除前缀后剩余长度为 0 或单字母词（如 `"the letter y"`）时：
  - `end - pre` 衡量整个短语而非最后一个词，把词前空格读成字母（`"the letter y"` -> `"the letter ies"`）；
  - `"lotus"` 命中 `case 'l'` 的 `found = PLURAL_SUFFIX;` 却未改默认 `suffix = "s"`，产出 `"lotuss"`；
  - 某些构造（如 `"a "` 开头配合极短前缀与 `PLURAL_CHOP`）可使 `plen` 变负传给 `new_string(sz)`/`strncpy(..., plen)` 触发 Debug fatal 或 ASan 崩溃。
- **上游：** `bd572ef7`（连同 `update_pluralize()` 一并重写为查表实现，已纳入 UF-04 同步闭环）。

#### UA-22 — `save_file_info()` 未对超过 65535 行的文件分块，触发运行时错误直接段错误（SIGSEGV）

- **P1，静态确认（二审深挖 `compiler.cc` 发现）。** 本地 [`interpret.cc`](../src/vm/internal/base/interpret.cc) 的 `translate_absolute_line()` 已经吸收了防越界 `end` 参数（防越界读），但 [`compiler.cc`](../src/compiler/internal/compiler.cc) 第 3093 行的 `save_file_info(int file_id, int lines)` 仍直接做 `fi[0] = lines;`（16 位 `unsigned short` 截断）！当单个源码文件达到 65536 行时 `fi[0]` 回绕为 `0`，首次报错调用 `translate_absolute_line()` 时 `while (line_tmp > *p1)` 因 `0` 永不推进而一路走到表尾，行号完全错乱甚至越界。
- **上游：** `a540f77d`。

#### UA-23 — `pop_n_locals()` / `clean_up_locals()` / `reorder_class_values()` 在语法错误恢复或空 class 实例化时越界崩溃

- **P1，静态确认（二审对照 `bf8861c9` 发现）。** 本地 [`compiler.cc`](../src/compiler/internal/compiler.cc) 仅吸收了 `grammar.y` 中 `block` 的 `if ($$.num < 0) $$.num = 0;`，但遗漏了以下 3 处编译器崩溃漏洞：
  1. `pop_n_locals(int num)`（第 288 行）：`for`/`foreach`/`switch` 等固定计数调用方在 Bison 错误恢复丢弃了嵌套匿名函数作用域后，仍会令 `current_number_of_locals -= num` 变负，直接下溢读写 `locals_ptr[-1]`（ASan heap-buffer-overflow / SIGSEGV）。
  2. `clean_up_locals()`（第 274 行）：从 `locals` 基址一路清到 `locals_ptr + current_number_of_locals`，当 `locals_ptr` 前进后中间存在未初始化空洞，解引用空指针 `locals[offset].ihe->sem_value--` 崩溃。
  3. `reorder_class_values()`（第 539 行）：对空 class 写 `new(class Empty, x: 1)` 时调用 `DCALLOC(0, ...)`，在 Debug 构建触发 `debugmalloc` 的 `assert(size > 0)` 直接 SIGABRT 杀掉整个 driver。
- **上游：** `bf8861c9`。

#### UA-24 — `CFG_INT(__MAX_LOCAL_VARIABLES__)` 双重偏移导致配置项彻底失效且可突破单字节字节码上限（255）

- **P1，静态确认（二审对照 `ed328800` 发现）。** [`runtime_config.h`](../src/include/runtime_config.h) 定义 `#define __MAX_LOCAL_VARIABLES__ CFG_INT(9)`（已加上 `RC_BASE_CONFIG_INT = 256`，值为 `265`），但 [`compiler.cc`](../src/compiler/internal/compiler.cc)（3 处）与 [`grammar.y`](../src/compiler/internal/grammar.y)（2 处）全部写成 `CFG_INT(__MAX_LOCAL_VARIABLES__)`（即再次加 256 变成 `521`！），而非 `CONFIG_INT(__MAX_LOCAL_VARIABLES__)`：
  - 不仅配置文件里的 `maximum local variables` 从未生效；
  - 更严重的是 `max_local_variables` 恒为 `521`，超过单字节局部变量索引最大寻址 `255`（`ins_byte` 截断回绕），若一个函数累计声明超过 255 个局部变量槽位，生成的字节码会静默把槽位 256 编成槽位 0，导致运行期读写错误变量！
- **上游：** `ed328800`（将上限固定为字节码真实硬上限 `kMaxLocalVariables = 255`，同时保留配置兼容忽略不破坏旧配置文件）。

#### UA-25 — `return <expr>;` 未按函数声明返回类型执行 `int`/`float` 强制转换

- **P1，静态确认（二审对照 `88224998` 发现）。** 本地 [`grammar.y`](../src/compiler/internal/grammar.y) 已对赋值与 `op=` 实现了 `int`/`float` 强制转换（含 `#1384` 动态索引 RHS），但第 2256 行的 `L_RETURN comma_expr ';'` 规则只做了 `compatible_types()` 检查，**没有**对标量 `TYPE_NUMBER` / `TYPE_REAL` 返回值做 `promote_to_int` / `promote_to_float`。导致声明 `int f() { return sqrt(x); }` 实际返回 `T_REAL` 浮点数，进一步让调用方的 `int_var += f()` 污染为浮点数，破坏类型契约。
- **上游：** `88224998`。

#### UA-27 — `SQLite3_execute()` 在 SQL 编译/执行失败时返回 `0` 而非 `-1`，且 `Postgres_connect()` 未兜底空密码

- **P1，静态确认（二审对照 `01397dff` 发现）。** [`db.cc`](../src/packages/db/db.cc) 第 1123 行的 `SQLite3_execute()` 在 `sqlite3_prepare()` 失败时返回 `0`（而 `f_db_exec()` / `dbexecthread()` 约定 `< 0` 才是错误、`>= 0` 是受影响行数），导致 SQLite 语法错误、表不存在、约束冲突被静默上报为“执行成功、影响 0 行”，彻底吞掉错误字符串。同时需一并确认 `Postgres_connect()` 在 `password == nullptr` 时的 `PQconnectdbParams` 行为（本地已用 `PQconnectdbParams`，需确认 `values` 含 `nullptr` 会提前截断参数列表的问题——实际上 `PQconnectdbParams` 遇到 `values[i] == nullptr` 在 libpq 中表示忽略该项而非终止，但若改为传空串或按上游验证边界更安全）。
- **上游：** `01397dff`。

#### UA-29 — 全仓 6 处核心 Mapping 哈希桶遍历写成 `< table_size` 漏扫最后一桶（含 `dwlib.cc` 2 处同根因误用）

- **P1，静态确认（三审深挖私有 fork 发现，八审补齐 `dwlib.cc` 同根因排查）。** 在 FluffOS 中，[`mapping.h`](../src/vm/internal/base/mapping.h) 第 48 行的 `mapping_t::table_size` 实际存的是 **`num_buckets - 1`（位掩码）**，合法桶下标为 **`0 .. table_size` 闭区间**（[`mapping.cc`](../src/vm/internal/base/mapping.cc) 第 299 行注释明确写着 `/* The size is actually 1 higher */`）。但 `mapping.h` 注释误写成了 `# of buckets`，诱使全仓 **6 处核心模块** 写成了 `for (i = 0; i < map->table_size; i++)`，**永久跳过最后一个哈希桶（约 1/16 即 6.25% 的 mapping 键值被静默丢弃！）**：
  1. [`src/packages/core/json.cc`](../src/packages/core/json.cc) 第 139 行 `svalue_to_plain_json()`：**`write_json()` 写盘丢字段！**
  2. [`src/packages/gateway/gateway.cc`](../src/packages/gateway/gateway.cc) 第 717 行 `gateway_svalue_to_json_impl()`：**网关下发/状态扩展 JSON 静默丢字段！**
  3. [`src/packages/core/vm_worker.cc`](../src/packages/core/vm_worker.cc) 第 101 行 `append_snapshot_value()`：**Worker 快照哈希与计算输入丢字段！**
  4. [`src/ofile.cc`](../src/ofile.cc) 第 182 行 `svalue_to_json_recurse()`：**`o2json` 存档转换工具丢 mapping 键值！**
  5. [`src/packages/parser/parser.cc`](../src/packages/parser/parser.cc) 第 1297 行 `add_nicknames()`：**Parser 约 6.25% 昵称彻底失效！**
  6. [`src/vm/internal/base/svalue.cc`](../src/vm/internal/base/svalue.cc) 第 345 行 `svalue_to_json_summary()`：调试/诊断摘要漏桶。
  - **同根因附带排查（可选包 `PACKAGE_DWLIB`，默认关闭）：** [`src/packages/dwlib/dwlib.cc`](../src/packages/dwlib/dwlib.cc) 第 696 行 `if (!j || !MAP_COUNT(m))`（把 `table_size == 0` 当成空映射）与第 795 行 `allocate_mapping(thing->u.map->table_size)`（把掩码当初始容量而非 `MAP_COUNT`），一并随 W00a 修正（并在 `-DPACKAGE_DWLIB=ON` 下验证）。
- **机械防复发根治：** 不仅全部修成 `<= table_size`，同时在 `mapping.h` 修正误导性注释、提供统一的 `mapping_bucket_count(const mapping_t*)` 与 `for_each_mapping_entry(map, fn)` 安全遍历工具（见 XR-01），彻底杜绝以后再有人写错。

#### UA-30 — `json_encode_frozen()` 对 `NaN` / `Inf` 输出非法 JSON，且 `%f` 截断高精浮点

- **P1，静态确认（三审私有 fork 独有模块发现）。** [`src/packages/core/json.cc`](../src/packages/core/json.cc) 第 70–72 行 `append_frozen_json_value()` 直接 `std::snprintf(buffer, sizeof(buffer), "%f", value->u.real)`：
  1. 当 `T_REAL` 为 `NaN` 或 `±Inf` 时，直接拼出字面 `nan` / `inf` / `-inf`，产出 **违反 RFC 8259 的非法 JSON**，任何下游网关或 JSON 解析器都会直接报错拒收；
  2. `%f` 仅保留 6 位小数且对极小浮点（如 `1e-9`）直接变 `0.000000`，精度严重丢失（若保持现有兼容或改 `%.17g` 需核对 `testsuite/single/tests/efuns/json_encode_frozen.c` 与 `std/json.c` 一致性——正好随 F09 `std/json.c` 升级 `%g` 一起统一！）。

#### UA-31 — `VMWorkerRuntime::async_results_` 缺少定期/容量驱逐，长期运行存在无界内存泄漏

- **P1，静态确认（三审私有 fork 独有模块发现）。** [`src/vm/internal/worker.cc`](../src/vm/internal/worker.cc) 第 606/644/691/718 行每次异步提交 worker 计算任务都写入 `async_results_[id]`，但全文件**只有在显式调用 `poll(task_id)` 且命中该 `task_id` 时**才检查 `is_expired_locked()` 并擦除！
  - 凡是只走 owner mailbox 回调消费结果（或中途取消/遗忘、对象析构不再 poll）的异步 worker 任务，其 `AsyncRecord` 及其结果载荷会 **永久驻留在 `async_results_` 哈希表中直到进程 OOM**；
  - `stop()` 也没有清理已终止的旧结果，缺乏像 `OwnerFutureStore` 那样成熟的容量封顶与按过期时间惰性回收机制。

#### UA-32 — `random_number()` / `secure_random_number()` 在多核 owner 线程下存在严重数据竞争（Data Race / UB）

- **P1，静态确认（五审多核专项审计发现）。** [`src/base/internal/port.cc`](../src/base/internal/port.cc) 第 19–56 行：
  - `random_number()` 使用函数内无锁共享的 `static bool called` + `static std::mt19937_64 engine`，并发调用既存在初始化竞争，又在多线程下并发突变 624 个状态字（C++ UB，会直接破坏 PRNG 状态，且被 TSan 必报数据竞争）；
  - `secure_random_number()` 使用无锁共享的 `static std::random_device rd("/dev/urandom")`，`std::random_device::operator()` 非线程安全；
  - 而 `f_random()` / `f_secure_random()` 是游戏战斗/掉落/抽卡在 owner worker 线程中最高频调用的基础 efun，没有任何主线程限制。改为 `thread_local` 引擎（每次每线程独立安全播种，或 `secure_random` 使用线程独立 OS 熵源 / OpenSSL `RAND_bytes`）即可零锁根治且彻底消除争用。

#### UA-33 — `ofile.cc` `json2o` 反序列化 `T_BUFFER` 尺寸严重错误且无视 `nlohmann::json::size()` 语义（破坏存档！）

- **P1，静态确认（五审存档工具链发现）。** [`src/ofile.cc`](../src/ofile.cc) 第 274–276 行：
  ```cpp
  sv.u.buf = allocate_buffer(value.size());
  auto decoded = base64_decode(value);
  memcpy(sv.u.buf->item, decoded.data(), decoded.size());
  ```
  1. `value` 是 `nlohmann::json` 字符串节点，**`nlohmann::json::size()` 对字符串永远返回 `1`**（不是字符串长度，也不是解码字节数！）。只要原始 buffer 超过 1 字节，`allocate_buffer(1)` 就只分配 1 字节，紧接着 `memcpy(..., decoded.size())` **直接堆缓冲区溢出崩溃（Heap Buffer Overflow）**！
  2. 此外同文件第 235 行对 `T_STRING` 使用 `string_copy(value.get<std::string>().data(), ...)` 未检查嵌入 NUL，第 182 行还有 UA-29 的 `< table_size` 漏桶。`allocate_buffer(decoded.size())`（先解码再按 `decoded.size()` 分配）才正确。

#### UA-34 — `SQLite3_execute()` 失败分支仍返回 `0` + 重复执行 SQL 性能/副作用陷阱 + `Postgres_fetch()` 越界与单次归零偏移隐患

- **P1，静态确认（五审数据库子系统深挖发现）。**
  1. [`src/packages/db/db.cc`](../src/packages/db/db.cc) 第 1137–1145 行：`SQLite3_execute()` 在 `sqlite3_get_table()` 失败时也 `return 0;`（同 UA-27 一样把执行期错误如 `UNIQUE constraint failed` / `SQLITE_BUSY` 静默报成成功影响 0 行！）；而且先 `sqlite3_prepare()` 再 `sqlite3_get_table()` 会把整张查询结果集在内存里全量拉一遍再扔掉、等到 `db_fetch()` 时再重新执行一遍 SQL（不仅 SELECT 跑两遍，对 `INSERT ... RETURNING` 或带副作用语句甚至可能重复执行！）。
  2. 同文件 [`db.cc`](../src/packages/db/db.cc) 第 1372–1396 行 `Postgres_fetch()`：边界检查 `if (row < -1 || row > PQntuples(c->postgres.res))` 允许 `row == PQntuples(...)`，紧接着 `PQgetvalue(res, row, i)` 传入 0-based 越界行号（合法行号为 `0 .. PQntuples-1`），触发 libpq 越界访问/返回空串或崩溃。

#### UA-35 — `read_json()` 缺少 `MAX_ARRAY_SIZE` / `MAX_MAPPING_SIZE` / `MAX_STRING_LENGTH` 与嵌入 NUL 校验（可触发未受控 OOM 或截断）

- **P1，静态确认（五审 JSON 安全边界对照发现）。** 对比 [`src/packages/gateway/gateway.cc`](../src/packages/gateway/gateway.cc) 第 192–240 行与 [`src/packages/core/json.cc`](../src/packages/core/json.cc) 第 162–265 行：
  - `gateway.cc` 在把 `nlohmann::json` 转为 `svalue_t` 前严格校验了 `MAX_ARRAY_SIZE`、`MAX_MAPPING_SIZE`、`MAX_STRING_LENGTH`、禁止嵌入 `\0` 与 `int` 溢出；
  - 而 `core/json.cc` 的 `json_to_svalue_plain()`（供 `read_json()` 使用）**完全未校验上述四项**：大数组/大对象直接 `static_cast<int>(value.size())` 传入 `allocate_array()` 可能触发整数截断或突破配置上限；含 `\u0000` 的 JSON 字符串被 `c_str()` 静默截断，与网关侧安全口径严重不一致。应随 XR-06 抽成共享安全转换核心统一防护。

#### UA-36 — `read_file()` 使用永不扩容的 `static char* the_buff`，调用 `set_config(__MAX_READ_FILE_SIZE__)` 调大后直接堆缓冲区溢出（Heap Buffer Overflow）+ 多线程数据竞争

- **P1，静态确认（六审全仓遍历发现）。** [`src/packages/core/file.cc`](../src/packages/core/file.cc) 第 487–492 行：
  ```cpp
  static char* the_buff = nullptr;
  if (!the_buff) {
    the_buff = reinterpret_cast<char*>(
        DMALLOC(2 * read_file_max_size + 1, TAG_PERMANENT, "read_file: theBuff"));
  }
  int const total_bytes_read = gzread(f, (void*)the_buff, 2 * read_file_max_size);
  ```
  - 首次调用按初始 `read_file_max_size` 分配 `the_buff` 后永不检查容量；运行期只要通过 `set_config(__MAX_READ_FILE_SIZE__, 更大值)` 调大上限，下一次 `gzread()` 就会直接越界写进原分配块之后的堆内存！
  - 同时若多核线程并发读文件，共享 `static the_buff` 还会直接相互踩踏。改为局部 `std::vector<char>`（或 `thread_local` 按当前 `read_file_max_size` 动态匹配并封顶校验）即可一次性消除堆溢出与并发踩踏。

#### UA-37 — `debug_message()` 与 `reset_debug_message_fp()` 缺少互斥锁，多核 worker 线程并发打日志触发 Data Race / 崩溃与 `FILE*` 泄漏

- **P1，静态确认（六审全仓遍历发现）。** [`src/base/internal/log.cc`](../src/base/internal/log.cc) 第 23–89 行：
  - `debug_message_fp` 与 `pending_messages`（`std::deque`）没有任何互斥保护，但 [`owner.cc`](../src/vm/internal/owner.cc) worker 线程及多处后台路径均会直接调用 `debug_message()`，在 `pending_messages.emplace_back(...)` 与 `reset_debug_message_fp()` 清空/切换文件期间构成严重 Data Race（可能导致堆破坏或崩溃）；
  - `reset_debug_message_fp()` 重复调用时覆盖 `debug_message_fp = new_location` 前未关闭旧 `FILE*`，泄漏文件描述符；
  - `vsnprintf()` 若返回负值（编码/格式错误），`length + 1` 可能为 `0` 或负数导致 `std::vector<char>` 异常。

#### UA-38 — 全仓 5 处非线程安全 `static` 可变全局状态（`sort_array`、`regexp`、`custom_crypt`、`uids`、`dumpstat`）

- **P1，静态确认（六审全仓遍历发现，多核 owner 并发必雷）。** 以下纯计算/基础 efun 可在多个 owner worker 线程并行执行，但内部仍依赖无锁共享 `static` 可变状态：
  1. [`src/vm/internal/base/array.cc`](../src/vm/internal/base/array.cc) 第 1105 行：`static function_to_call_t* sort_array_ftc;`（多线程并行 `sort_array()` 互相覆盖比较回调函数，直接跳错函数或崩溃！且回调抛 `error()` 时未恢复 `old_ptr`）。
  2. [`src/packages/core/regexp.cc`](../src/packages/core/regexp.cc) 第 213–220、822–825 行：`regexp_user`/`regexp_error`/`regparse`/`regnpar`/`regcode`/`regsize`/`reginput`/`regbol`/`regstartp`/`regendp` 共 10 个静态全局变量（多线程并行 `regexp()`/`reg_assoc()` 互相踩踏内部编译/匹配指针，直接段错误！）。
  3. [`src/packages/core/custom_crypt.cc`](../src/packages/core/custom_crypt.cc) 第 95 行：`static uint32_t Block[16];`（多线程并发 `crypt()` 互相覆写 MD5 计算块，导致合法玩家密码随机验证失败！）。
  4. [`src/packages/uids/uids.cc`](../src/packages/uids/uids.cc) 第 16、125 行：`static object_t* ob;` 共享静态局部（应直接改为函数内局部变量）与无锁 `static std::set<userid_t*> uids`（并发 `add_uid()` 写红黑树导致崩溃）。
  5. [`src/packages/core/dumpstat.cc`](../src/packages/core/dumpstat.cc) 第 19 行：全局 `int depth = 0;`（应改为递归参数，且异常提前返回时当前会泄漏 `depth`）。

#### UA-39 — `allocate_class_by_size(0)` 存在无符号减法计算错位，空 class `deep_copy`/`assemble_class` 触发 Debug 崩溃或越界统计

- **P1，静态确认（六审全仓遍历发现）。** [`src/vm/internal/base/class.cc`](../src/vm/internal/base/class.cc) 第 52–74 行：
  - `allocate_class()`（第 26 行）正确处理了 `if (!n) n++;`，避免 `size == 0` 时 `sizeof(array_t) + sizeof(svalue_t) * (0 - 1)` 变小；
  - 但同文件 `allocate_class_by_size(int size)` 与 `dealloc_class()` **没有** `if (!n) n++;`！调用 `assemble_class(({}))` 或 `copy(new(class Empty))` 时：
    - `sizeof(array_t) + sizeof(svalue_t) * (0 - 1)` 因 `sizeof` 为无符号 `size_t` 运算变成 `sizeof(array_t) - sizeof(svalue_t)`（正常情况约 24 - 16 = 8 字节，分配内存**小于 `sizeof(array_t)`**！）；
    - 更致命的是第 10 行 `dealloc_class()` 也对 `p->size == 0` 减去 `sizeof(array_t) - sizeof(svalue_t)`，与 `allocate_class()` 分配的 `sizeof(array_t)` 不对称导致 `total_class_size` 永久漂移/下溢，而 `allocate_class_by_size(0)` 本身直接少分 16 字节，紧接着若访问结构体尾部字段立即越界！

#### UA-40 — `otable.cc` `basename("")` 对空字符串或全斜杠串解引用 `s.end()` 触发越界读（UB / ASan 崩溃）

- **P1，静态确认（六审全仓遍历发现）。** [`src/vm/internal/otable.cc`](../src/vm/internal/otable.cc) 第 115–121 行：
  ```cpp
  auto it1 = s.begin();
  for (; *it1 == '/'; ++it1)
    ;
  ```
  循环条件缺少 `it1 != s.end()`！输入 `""` 或 `"///"`（例如 LPC 调用 `children("")` 或 `children("///")`）会直接解引用 `s.end()`，在 libstdc++ debug/ASan 下越界读崩溃。

#### UA-41 — `encoding.cc` `f_buffer_transcode()` 空 buffer 必报错、`f_string_decode()` 缺少 `MAX_STRING_LENGTH` 检查且单字节 `"\0"` 处理错误

- **P1，静态确认（六审全仓遍历发现）。** [`src/packages/core/encoding.cc`](../src/packages/core/encoding.cc)：
  1. 第 207–210 行 `f_buffer_transcode()`：`if (error_code != U_BUFFER_OVERFLOW_ERROR)` 直接 `error()`。当输入是空 buffer（`len == 0`）时，ICU 正常返回 `required = 0` 且 `error_code = U_ZERO_ERROR`，导致 `buffer_transcode(allocate_buffer(0), "utf-8", "gbk")` 莫名报错失败！（同文件 `f_string_encode`/`f_string_decode` 写的都是 `U_FAILURE(error_code) && error_code != U_BUFFER_OVERFLOW_ERROR`）。
  2. 第 180 行 `f_string_decode()`：`required` 直接传入 `new_string(required, ...)`，完全未校验 `required > CONFIG_INT(__MAX_STRING_LENGTH__)`，可绕过字符串长度上限分配超大字符串（或当 `required < 0` 时下溢）。
  3. 第 163 行 `while (len > 1 && data[len - 1] == '\0') len--;` 刻意留住 `len == 1` 的尾部 `'\0'`，导致 `allocate_buffer(1)`（全 0）解码出带嵌入 NUL 的 1 字节脏串，而不是 `""`。

---

### 1.2 中优先级缺陷与加固项（P2，共 16 项）

#### UA-01 — `parse_my_rules()` 的返回受上一次解析影响
- **P2，静态确认。** [`parser.cc`](../src/packages/parser/parser.cc) 仅在 `f_parse_sentence()` 清零 `found_level`，`f_parse_my_rules()` 复用同一内部入口但未清零。上游：`02b5f75a`。

#### UA-02 — `disassembler.cc` 反汇编 `F_LOOP_COND_NUMBER` 步进 4 字节而非 `sizeof(LPC_INT)`（8 字节）
- **P2，静态确认（二审彻底查清根因！）。** 二审直接核对全链路源码后结论完全明确，无需再“待定”：
  - `icode.cc` 第 486 行写：`ins_int(expr->r.number)` -> `STORE_INT` -> `STORE8`（写 **8 字节**）。
  - `interpret.cc` 第 2081 行 `do_loop_cond_number()` 读：`LOAD_INT(i, pc)` -> `LOAD8`（读 **8 字节**，VM 运行期完全正确，无 32 位截断！）。
  - **真正缺陷在 [`disassembler.cc`](../src/compiler/internal/disassembler.cc) 第 530–531 行：** `COPY_INT(&iarg, pc)` 读了 8 字节，但紧接着硬编码 `pc += 4;`（而非 `pc += sizeof(LPC_INT);`），导致 `dump_prog()` / `lpcc` 反汇编包含 `for (i = 0; i < N; i++)` 的任何程序时，后半段偏移与指令流直接错位乱码！

#### UA-06 — `promises.cc` 双重转义换行、`external.cc` stdin 事件缺代际校验、`interpret.cc` `frame_kind()` 位测试加固
- **P2，静态确认。** [`promises.cc`](../src/packages/core/promises.cc) 两处 `"\\n"`；[`external.cc`](../src/packages/external/external.cc) `on_handle_stdin_writable()` 未校验 `gen`；[`interpret.cc`](../src/vm/internal/base/interpret.cc) 5 处 `csp->framekind & FRAME_CATCH` 统一改为 `frame_kind(csp->framekind) == FRAME_CATCH`（上游 `d80f049c`）。

#### UA-09 — `rc.cc` 单行配置长度上限锁死在 120 字节
- **P2，静态确认。** [`rc.cc`](../src/base/internal/rc.cc) 保留本地逐字符安全解析，将 `K_MAX_CONFIG_LINE_LENGTH` 从 `120` 提升到 `1024`。上游：`774d1783`。

#### UA-10 — `init_locale()` 未固定为 `"C"` locale（二审发现与既有测试协同约束）
- **P2，静态确认（二审修正关键实施约束）。** [`mainlib.cc`](../src/mainlib.cc) 的 `init_locale()` 仍调用 `setlocale(LC_ALL, "")`，与上游 `92c5ea1f`（启动固定 `"C"` locale）不一致。
- **二审发现的关键约束：** 本地 [`test_lpc_compiler.cc`](../src/tests/test_lpc_compiler.cc) 存在专门测试 `DriverTest.TestAuditCompilerLocaleIsolation`，它特意切到 `C.UTF-8` 并断言编译期间另一线程观察不到 `"C"` locale。若删除 `CompilerLocaleScope` 会直接破坏该测试。因此正确做法是：**把 `init_locale()` 固定为 `setlocale(LC_ALL, "C")`，同时保留 `CompilerLocaleScope`（当已是 `"C"` 时快速跳过切换）**，既保证驱动运行期 100% 稳定在 C locale、又完全兼容既有线程隔离测试与回归守卫。

#### UA-11 — `websocket_get_client_address()` 未校验 `LWS_SOCK_INVALID`（`sys_reload_tls` WebSocket 热重载归入 UF-01）
- **P2，静态确认。** [`websocket.cc`](../src/net/websocket.cc) 获取 `fd` 后未检查 `fd == LWS_SOCK_INVALID` 即调用 `getpeername()`。上游：`91de2eaf`。

#### UA-15 — `intersect_array()` / `union_array()` 自别名（`a &= a` / `a |= a`）导致数组元素引用计数泄漏
- **P2，静态确认。** [`array.cc`](../src/vm/internal/base/array.cc) 在 `a1 == a2` 且 `ref == 2` 时两次 `alist_sort` 都复制新引用，随后两次 `free_empty_array` 释放外壳却未释放原数组元素。上游：`ddabcc89`、`7a66f8bf`。

#### UA-16 — Coverity 轻微稳健性项汇总（`promise.cc`、`pcre.cc`、`apply.cc`、`tracing.cc`）
- **P2，静态确认（二审扩展核对）。**
  - [`promise.cc`](../src/vm/internal/base/promise.cc) 第 338/348 行 `schedule_drain()` 对 `cb` 使用拷贝而非 `std::move(cb)`（`de945701`）；
  - [`pcre.cc`](../src/packages/pcre/pcre.cc) 的 `f_pcre_version()` / `pcre_assoc()` / `pcre_match_all()` 资源可见性与 `std::move`（`03354159`）；
  - [`apply.cc`](../src/vm/internal/apply.cc) 第 285 行死判空 `ob ? ob->obname : "null"`（`24e1cc64`）。

#### UA-17 — `catch` / `acatch` / `time_expression` 内循环、switch 与 `(: :)` 函数指针的错误保留上下文位混用
- **P2，静态确认。** 引入独立 `KEEP_ERRORS_CONTEXT` 位，修改 `grammar.y` 后同步 `generate_ebnf`。上游：`a2902952`。

#### UA-18 — `master.cc` 探测 `author_file()` 传入 `add_slash(CONFIG_STR(__MASTER_FILE__))` 产生双斜杠 `//`
- **P2，静态确认。** 改为 `add_slash(master_ob->obname)`。上游：`79548f86`。

#### UA-19 — 构建与文档小缺口（Windows 静态 OpenSSL `bcrypt`、`-DPACKAGE_SOCKETS=OFF` 守卫、`query_shadowing.md`、testsuite SM3 适配）
- **P2，静态确认（二审补充 `hash.c` SM3 适配）。**
  1. [`src/CMakeLists.txt`](../src/CMakeLists.txt) `WIN32` 下为静态 OpenSSL 4.x 追加 `ws2_32 crypt32 bcrypt`（`998e75cf`）；
  2. [`src/base/package_api.h`](../src/base/package_api.h) `#ifdef PACKAGE_SOCKETS` 改为 `#if defined(PACKAGE_SOCKETS) || defined(PACKAGE_EXTERNAL)`（`2c93fd86`）；
  3. [`docs/efun/calls/query_shadowing.md`](../docs/efun/calls/query_shadowing.md) 修正过时的 `shadowp()`（`d487020d`）；
  4. [`testsuite/single/tests/efuns/hash.c`](../testsuite/single/tests/efuns/hash.c) 在无 SM3 的 OpenSSL 环境优雅跳过 SM3 检查（`e794499f`）。

#### UA-26 — `__TREE__ {}`（Debug 调试块）泄漏局部变量作用域与 `current_type`，以及 `CREATE_RETURN` 无行号归属错误
- **P2，静态确认（二审发现）。**
  1. [`grammar.y`](../src/compiler/internal/grammar.y) 第 3095 行 `L_TREE block` 丢弃了 `$2.num`（块内局部未出作用域）且未保存 `current_type`（外层声明被篡改类型）；对应上游 `1a0b118d` / `ed328800`。
  2. [`trees.h`](../src/compiler/internal/trees.h) 第 114 行 `CREATE_RETURN` 使用 `new_node_no_line()`，[`grammar.y`](../src/compiler/internal/grammar.y) 的 `L_RETURN` 规则未给显式 `return <常量>;` 盖行号，导致头文件首函数纯常量返回时报错/堆栈行号归属到 line 0 或上一个函数；对应上游 `06d23cfb`。
  3. [`lex.cc`](../src/compiler/internal/lex.cc) 第 1144 行 `inc_open()` 拼接 `inc_path[i]` 与 `name` 时未跳过尾部重复 `/`，若 `master::get_include_path()` 目录带尾斜杠会生成双斜杠（`e92b5cf2` 剩余半步；注意保留本地 `handle_include` 已有的权限路径保护，符合项目记忆 #2440）。

#### UA-28 — `look_for_objects_to_swap()` 在开启 `LAZY_RESETS` 时，定时 `clean_up()` 扫描会误触发所有闲置对象的 `reset()`
- **P2，静态确认（二审对照 `b040aae3` 发现，实际性能影响大）。** [`backend.cc`](../src/backend.cc) 第 821–853 行在调用 `safe_apply(APPLY_CLEAN_UP, ob, 1, ORIGIN_DRIVER)` 前只保存了 `save_reset_state = ob->flags & O_RESET_STATE`，但**未临时置位 `ob->flags |= O_RESET_STATE`**！导致开启 `lazy resets` 时，`apply_low()` 看见闲置房间过期，会在即将调用 `clean_up()` 销毁它们的前一微秒，批量触发 `reset()` 把整批怪物和物品重新 clone 出来，立刻又被 `clean_up()` 毁掉，每 5 分钟造成一次全服卡顿。
- **上游：** `b040aae3`（仅 8 行改动，收益极高）。

#### UA-42 — `f_set_config()` 缺少 `INT_FLAGS` 上下界/负值与主线程校验，且未拦截 `hash table size` 等启动期只读项
- **P2，静态确认（六审全仓遍历发现）。** [`src/packages/core/rc.cc`](../src/packages/core/rc.cc) 第 35–60 行：`f_set_config()` 只拦截了 3 个 async 启动项，其余所有整型配置项都直接 `CONFIG_INT(num) = value->u.number;`：
  - 传入负值（如 `set_config(__MAX_STRING_LENGTH__, -1)`、`set_config(__MAX_ARRAY_SIZE__, -5)`）会绕过 `INT_FLAGS` 中的 `minValue`/`maxValue`，直接导致 `std::vector<char> buf(max_string_length)` 抛出 `bad_alloc` 杀掉整个 driver 或触发 `DMALLOC` 负值崩溃；
  - 放任修改 `__SHARED_STRING_HASH_TABLE_SIZE__`、`__LIVING_HASH_TABLE_SIZE__`、`__RC_MAX_PENDING_OUTPUT_BYTES__` > `__RC_MAX_TOTAL_PENDING_OUTPUT_BYTES__` 等启动期结构不变式。
  - 修复：强制 `set_config()` 校验主线程，并按 `rc.cc` `INT_FLAGS` 表的 `minValue`/`maxValue` 校验范围，拒绝修改启动期哈希表大小等只读项。

#### UA-43 — `mssp.cc` 在线人数缓冲仅 `char num[5]`（万人服截断）与 `uids.cc` 重设 root/backbone UID 泄漏旧共享字符串
- **P2，静态确认（六审全仓遍历发现）。**
  - [`src/packages/core/mssp.cc`](../src/packages/core/mssp.cc) 第 71 行 `char num[5]` 最多存 4 位数字（9999），≥10000 在线时 MSSP 上报被静默截断，改为 `char num[20]`；
  - [`src/packages/uids/uids.cc`](../src/packages/uids/uids.cc) 第 151/162 行 `set_root_uid()`/`set_backbone_uid()` 重设时覆盖 `->name = make_shared_string(name)` 前未 `free_string()` 旧字符串，产生内存泄漏。

#### UA-44 — `sha1.cc` 大于 256MB 输入时 32 位 `int` 左移溢出（UB）+ 清理 0 字节死文件 `svalue_json.cc`（已删除）
- **P2，静态确认（六审全仓遍历发现）。**
  - [`src/packages/sha1/sha1.cc`](../src/packages/sha1/sha1.cc) 第 65/82–86 行使用有符号 32 位 `int input_length` 做 `input_length << 3` 与 `>> 29`，输入 ≥ 256MB（2^28 字节）时触发有符号左移 UB 并算出错误 SHA1 摘要，改用 `uint64_t bit_len = static_cast<uint64_t>(input_length) * 8` 写完整 8 字节大端长度；
  - `svalue_json.cc`（原位于 `src/` 根）为 0 字节完全无引用的遗留空文件，已在 W17 删除。

---

## 二、全部有价值的上游可选功能增强清单（UF-01 至 UF-11）

按用户要求，对 merge-base 以来上游全部功能增量做完整筛选：剔除与本地架构冲突/无意义项（Typed efun 重构、Flex 迁移、FFI 包、WASM 移植、Docusaurus、高侵入 hooks 子系统），**保留全部 11 项高价值实用功能**，按价值与风险分成清晰批次：

| 编号 | 功能名称 | 上游提交 | 核心产品/工程价值 | 与本地 fork 兼容性评估 |
| --- | --- | --- | --- | --- |
| **UF-01** | **WebSocket TLS 不停机热重载** | `6e56d4e9` | `sys_reload_tls()` 支持 `wss://` 端口无缝轮换证书，旧连接不掉线、新连接用新证书，免重启驱动 | 需保留本地主线程校验与 `valid_sys_reload_tls` master 授权门禁 |
| **UF-02** | **增量式自动 `reclaim_objects` 切片预算（`reclaim slice budget`）** | `c609eaa7` | 大服（数万对象）每 30–60 秒全量清理不再卡服 0.5–1 秒；按微秒预算分片让出事件循环，默认 0 保持旧行为 | **关键适配：** 必须把本地 `ReclaimQuiesceScope` 与 `promise_visit_reclaim_roots()` 融入切片模型（单切片内 quiesce 或按对象遍历后终结阶段清理 promise），且 `destruct_object()` 调 `reclaim_object_unlinked()` 防游标悬空 |
| **UF-03** | **Promise 完整能力（组合器、`promise_cancel`、`foreach` 内 `await`、`async_db_exec` 省回调返回 Promise）** | `7c808c8b`、`01397dff` | 新增 `promise_all`/`promise_any`/`promise_race`/`promise_all_settled`/`promise_cancel`、支持 `foreach` 内 `await`、`async_db_exec(h, sql)` 直接返回 Promise；现代异步 LPC 真正好用 | 需保留本地 `async_db_exec_promise` 已有别名与 owner 派发/关闭契约，复用本地 `g_live_coroutines` 与 `checkmemory` 标记 |
| **UF-04** | **`update_pluralize()` 动态复数词典（含 `pluralize()` 重写与崩溃修复）** | `bd572ef7` | 允许 mudlib 运行时通过 `update_pluralize()` 增删改复数例外（受 `valid_pluralize` 门禁保护），同时彻底根治 UA-21 崩溃与错误 | 完全独立于多核/owner，低风险高收益 |
| **UF-05** | **命名函数指针稳定身份与热重载自动存活（`recompile_object`）** | `795eb371` | `cb == cb` 成立、`arr -= ({ cb })` 可移除回调；`recompile_object()` 热更新后已注册的命名函数指针自动重新绑定到新程序，不再批量报 stale 失效 | **关键适配：** 需与本地 `recompile.cc` 事务提交/回滚（`StagedBorn`/`Invalid`、`funptr_registry_head`）精密整合，回滚时不得破坏旧程序指针 |
| **UF-06** | **编译期 `float -> int` 静默截断告警 + `class Foo {} var;` 精准报错** | `56964d9d`、`3dcd9995` | 立即捕获 `x *= 0.85` 静默归零、`int b = 2.75` 丢小数以及 C 风格 `class Foo {} var;` 误写，大幅减少线上隐蔽数值 bug | 仅增编译器诊断，不改运行语义；`#pragma no_warnings` 可按需抑制 |
| **UF-07** | **VM 融合存储优化（`local_op`/`global_op`/`index_*_op`/`member_*_op`）** | `a26a1e06` | `x += y`、`x++`、`a[i] = v`、`m[k]++`、`c->x += i` 等高频热路径（上游实测目标提速 15%–20%，本机待 `portable-release` 前后实测确认），并统一所有复合赋值实现消除重复逻辑 | 仅改字节码生成与解释器执行，不改任何 LPC 语义或外部契约；前提是先完成 UA-20 内存安全修复 |
| **UF-08** | **现代 LPC 语法增强（`&` 作为 `ref` 语法糖、浮点科学计数法 `1e3`/`2.5e-2`、`sprintf` `%g`、模板字符串与映射点访问/可选链 `?.`）** | `1ba6584d`、`55e47edc`、`f79c309b` | 分两小步：(a) `&` ref 糖 + 浮点指数 + `%g`（改动小、零冲突、还直接赋能 JSON 精确编码）；(b) 模板字符串 `` `hi ${x}` `` 与映射点访问/可选链 `m.a?.b`（需同步手写 `lex.cc`、`grammar.y` 与 `tools/lpc-syntax`） | 注意本地是手写 `lex.cc`（非 Flex），需手工在 `lex.cc` 实现词法并同步 `generate_ebnf` 与 JS formatter/tokenizer |
| **UF-09** | **编译期依赖追踪与自动热重载 apply（`inherit_program` / `include_file`）** | `55956a24` | master 可拦截/记录每个 `inherit` 与 `#include` 依赖（支持重定向与内存源码），支撑游戏热更新守护进程精准重载受影响对象 | 需保留本地 `source_spelling` 与 `include` 权限路径规范化规则（项目记忆 #2269、#2440），并确保不破坏 `recompile_object` 事务边界 |
| **UF-10** | **标准库增强：`testsuite/std/json.c` 精确化 + `std/decimal` 定点数库** | `c9112c8e`、`a439c890` | `json_decode("null")` 返回 `undefined` 区分 `0`、`json_encode` 用 `%g` 精确无损编码浮点并把 NaN/Inf 编码为 `null`；新增纯 LPC 64 位定点小数库 `std/decimal`（`0.1 + 0.2 == 0.3`，适合游戏经济/货币精确计算） | 需先具备 UF-08(a) 的 `%g`；评估 `json_decode("null")` 对本地现有 testsuite 用例的兼容（确认无既有测试依赖 `null == 0` 精确等于而非 `undefinedp`） |
| **UF-11** | **结构化诊断与 `lpcc` 批量/分阶段检查增强（按需轻量化）** | `1099b482`（已部分具备）、`389d9f76` | 确认本地 `lpcc` 与 `lpcshell` 已有 `--batch` 和 clang 风格渲染，仅按需补齐 `lpcc` 异常兜底与未覆盖的小诊断项（`0f91897c`） | 低风险，不碰手写 `lex.cc` 核心 |

---

## 三、FluffOS_XK 私有 Fork 原创高价值功能新增（XF-01 至 XF-08）

基于本仓库独有的 **多核 owner + Promise/协程 + Gateway + 数据库 + OpenSSL + 原生 C++ JSON/Worker** 基础设施，以下 8 项原创能力投入小、复用度高，直接把引擎从“经典 MUD 驱动 + 多核底座”提升为现代化生产级游戏后端：

| 编号 | 原创功能 | 解决的核心痛点 | 实现与复用基础 |
| --- | --- | --- | --- |
| **XF-01** | **`owner_await_promise(int future_id, int timeout_ms)` — 打通多核 Owner Future 与 `async`/`await` 协程** | 当前 [`vm_owner.cc`](../src/packages/core/vm_owner.cc) 第 665 行 `owner_await()` 明确标注 `"poll_adapter_until_coroutine_runtime"`（`coroutine_runtime_ready = 0`），只能非阻塞轮询，无法在 `async` 函数里真正 `await` 跨 owner 异步结果！游戏业务被迫手写回调/定时轮询状态机 | 仓库**已经同时具备**完整 Promise 协程引擎与 `OwnerFutureStore` 终态通知，只缺 1 座桥：把 `owner_future_terminal_notifier` 从单播指针升级为轻量子订阅（兼容 gateway watch + promise bridge），在 `owner_await_promise(future_id, timeout_ms)` 中挂接 Promise，终态到达立即唤醒协程结算（带超时自动 reject 和 `promise_cancel` 联动取消 future），保留旧 `owner_await()` 零破坏兼容 |
| **XF-02** | **原生 C++ `json_parse(string)` / `json_stringify(mixed)`（C++ 高速通用 JSON efun）** | 仓库已自带 `nlohmann::json` 和高速手写 `append_frozen_json_value`，但通用 `json_encode`/`json_decode` 仍在 `testsuite/std/json.c` 里用纯 LPC 逐字符跑（预期 C++ 实现较纯 LPC 有显著吞吐优势，实际倍速待 `portable-release` 实测确认） | 复用 [`src/packages/core/json.cc`](../src/packages/core/json.cc) 现有深度限制、64 位整数溢出检查与 NaN/Inf 安全处理，暴露通用 C++ efun（不覆盖已有 simul_efun `json_encode`/`json_decode`，下游 mudlib 可按需平滑切换） |
| **XF-03** | **原生协程定时器：`async_sleep(int ms)` 与 `promise_timeout(promise, int ms, mixed reason)`** | 现有 Promise 只有 `async_yield()`（下一帧让出），没有毫秒级休眠和超时竞态原语；业务写 `await` 等待数据库/跨 owner/外部进程/技能读条时，要么靠手写 `call_out` 拼装易泄漏，要么永远挂死 | 复用 [`promise.cc`](../src/vm/internal/base/promise.cc) 的 `add_walltime_event()` + `g_live_coroutines` + F05 的 `promise_cancel()`：支持取消（`promise_cancel` 立刻取消底层 walltime event 释放内存，防止长定时泄漏），`promise_timeout(p, ms)` 自动竞争并在原 Promise 先结束时清理定时器 |
| **XF-04** | **`lpc_vm_profile_control()` / `lpc_vm_profile_snapshot()` — 线上轻量级 VM 性能剖析 efun（基于现有 20 项计数器）** | 仓库已内建零成本可控的 [`lpc_vm_profile.cc`](../src/vm/internal/lpc_vm_profile.cc) VM 剖析基础设施（覆盖 apply 缓存命中/重建、opcode 派发、efun 次数与纳秒耗时、call_other、函数指针、parser 匹配、mapping 查询与字符串压栈共 20 项指标），但目前只在 C++ benchmark 可用，线上排障无法热开关读取 | 暴露受主控权限（`valid_profile`）与主线程保护的开关与快照读取 efun（默认完全关闭、零热路径开销；注：这是 VM 级 20 项聚合指标而非单函数 Top-N 火焰图，单函数统计由既有 `function_profile()` 提供，两者互补） |
| **XF-05** | **热重载安全预检：`recompile_object(ob, flags)` dry-run 只读预检** | 现有 `recompile_object()` 虽有事务回滚，但线上运维热更关键蓝图（如角色基类/战斗核心）前，往往希望先“预编译+检查受影响对象数量/变量迁移差异/是否触发阻断”再决定是否落盘切换 | 复用 [`recompile.cc`](../src/vm/internal/recompile.cc) 已有的两阶段 `prepare` 链路，在 `f_recompile_object()` 阶段 8 的 `start_recompile_transaction()` + `prepare_variable_migrations()` 之后直接导出预检摘要并退出（不进入 `commit_swap()`）；须明确 `RECOMPILE_DRY_RUN` 仍做短时 owner 静默以获取真实一致的目标快照 |
| **XF-06** | **数据库参数化查询 + 真实事务支持（`db_exec(h, sql, params*)`、`db_commit`/`db_rollback` 落地 SQLite3/MySQL/Postgres）** | 当前 `db_exec(h, sql)` 只能手拼 SQL 字符串（存在高危 SQL 注入风险，玩家输入稍不慎即可拖库），且 `db_commit`/`db_rollback` 的驱动钩子在三种数据库后端全为 `nullptr`（文档写着支持事务，实则空操作返回 0！）；同时 SQLite3 每次查询跑两遍 SQL | 在保持旧 `db_exec(int, string)` 100% 兼容的前提下，增加可选第 3 参 `mixed *params`（`SQLite3` 用 `sqlite3_bind_*` 一次执行缓存行集彻底消灭双执行、`Postgres` 用 `PQexecParams`、`MySQL` 用 `MYSQL_STMT`）；并为三大后端补齐 `commit`/`rollback` 真实回调（SQLite3/Postgres/MySQL 对应执行 `COMMIT`/`ROLLBACK`）与 SQLite3 `busy_timeout` |
| **XF-07** | **现代密码学与编码原生 efun：`hmac()`、`pbkdf2()`、`crypto_equal()`、`random_bytes()`、`base64_encode()`/`base64_decode()`** | 游戏登录令牌签名（JWT/HMAC-SHA256）、WebHook 验签、玩家密码加盐派生、常时间防时序攻击比对、高并发 Base64 编解码，目前要么缺失、要么靠纯 LPC 慢实现（`testsuite/std/base64.c` 逐字符循环），而仓库早已强制链接 `OpenSSL::Crypto` | 在 [`src/packages/crypto/crypto.cc`](../src/packages/crypto/crypto.cc) 直接复用已链接的 OpenSSL `HMAC()` / `PKCS5_PBKDF2_HMAC()` / `CRYPTO_memcmp()` / `RAND_bytes()` 与 `EVP_EncodeBlock`/`EVP_DecodeBlock`（采用全新不冲突命名，不覆盖现有 `base64encode`/`base64decode` simul_efun），总计仅约 200 行 C++，零新增第三方依赖 |
| **XF-08** | **共享字符串表分片锁（Striped Lock）优化 — 消除多核 owner 线程全局 `stralloc_mutex` 热路径争用** | [`src/base/internal/stralloc.cc`](../src/base/internal/stralloc.cc) 用 **1 把全局 `std::mutex stralloc_mutex`** 锁住所有 `findstring`/`int_make_shared_string`/`int_ref_string`/`int_free_string`；在多核 owner 并发执行期间，每一次共享字符串操作都要抢同一把全局锁，成为多核扩展的明显争用点（实际加速比待 `owner_runtime_bench` 实测确认） | `htable_size` 启动初始化后永不扩容（2 的幂），按哈希桶做 **64 分片 `std::mutex`（缓存行对齐防伪共享）**；**关键并发约束：** (1) 必须先按 `MAX_STRING_LENGTH` 截断后再算哈希选分片，杜绝截断改桶导致无锁写跨分片链表；(2) 全局 `search_len` / `num_str_searches` 必须改 `std::atomic<uint64_t>`，消除 TSan 数据竞争；仅 `init_strings()`/`dump_stralloc()` 按 0..63 升序锁全部分片 |

---

## 四、高 ROI 私有 Fork 架构重构清单（XR-01 至 XR-06）

结合 `docs/refactor-plan-2026-11.md` 的实测遗留项与五轮代码健康度扫描，筛选出 6 项**收益确定、风险可控、拒绝形式主义**的结构性重构：

| 编号 | 重构主题 | 根治的长期痛点 | 预期净收益 |
| --- | --- | --- | --- |
| **XR-01** | **统一 `for_each_mapping_entry()` 安全遍历助手 + 修正 `mapping.h` 注释（根治 UA-29 类缺陷）** | `mapping_t::table_size` 实为掩码却注释成桶数，导致 6 个模块同时踩坑静默丢 6.25% 数据 | 机械消除整类 off-by-one 漏洞；把 6 处重复手写双层循环收口为单一安全模板，配合静态检查防止复发 |
| **XR-02** | **抽取 `vm_owner_dispatch_or_main()` 统一派发助手（消除 5 处重复 owner/main 调度样板）** | `heartbeat.cc`、`call_out.cc`、`dns.cc`、`async.cc`、`socket_efuns.cc` 均各自复制了一份“检查 `vm_owner_executor_available()` -> `enqueue_executor_task()` -> 失败回退 `enqueue_main_task()` + 双重 cleanup 回调”的 30–50 行样板代码，行为细微漂移且排错困难 | 统一为一处清晰入口，保持各自 task_type 与 main-required 清理语义不变，净减少约 150–200 行重复胶水代码，新加异步回调不再手写错漏 |
| **XR-03** | **抽取 `ws_common` 共享层，合并 `ws_ascii.cc` 与 `ws_telnet.cc` 公共发送/生命周期逻辑** | 两个文件共 365 行，大部分 lws 回调分发、TLS/写缓冲排队与错误关闭逻辑高度重复，每次修 WebSocket 缺陷（如 UA-11/UF-01）都要改两遍易遗漏 | 收口单一权威实现，净减约 100+ 行重复代码，降低 WebSocket TLS 热重载与后续维护出错面 |
| **XR-04** | **`owner.cc` 模块职责拆分（拆离 `owner_status.cc` 状态序列化）+ `owner_executor_contract.c` 超长断言拆分** | [`owner.cc`](../src/vm/internal/owner.cc) 膨胀至 **6,708 行**，把核心调度、任务执行、追踪逻辑与近 2,000 行大段状态/契约 mapping 序列化代码全部揉在一处；同时 `testsuite/single/tests/efuns/owner_executor_contract.c` 达 1,666 行（含单个 790 行断言函数，超 1000 行规范基线） | 不改任何对外状态键（51/51 冻结键 100% 保持原样），按物理职责将 `owner.cc` 拆出单一 `owner_status.cc`（+ 内部头 `owner_internal.h`）以控制白盒测试联动范围；同步更新 `status-contract.py` `SCOPED_FILES` 与 `test_owner_gateway.cc` 白盒读取路径，并把 `owner_executor_contract.c` 拆成 ≤1000 行模块，彻底闭环 11 月遗留 U9d 目标 |
| **XR-05** | **`gateway_session.cc`（7,128 行，全仓第 1 大私有手写文件）按三大正交职责物理拆分** | [`gateway_session.cc`](../src/packages/gateway/gateway_session.cc) 达 **7,128 行**（超过 `owner.cc`！），把 (1) 会话生命周期与输出 FIFO 预算、(2) Future Watch 监听调度、(3) 房间预编码消息批（MessageEventWave/Projection）与模板缓存、(4) LPC efun 胶水 全部堆在一个编译单元，修改任意局部都触发 7,000 行全量重编且极难审计 | 纯物理拆分为 3–4 个内聚源文件（`gateway_session.cc`、`gateway_future_watch.cc`、`gateway_message_wave.cc` + 内部头 `gateway_session_internal.h`），零对外契约改动、零触碰 `gateway.cc` 白盒断言，显著提升可读性与增量编译速度 |
| **XR-06** | **合并 `core/json.cc` 与 `gateway.cc` 双份 `nlohmann::json <-> svalue_t` 转换实现（同步根治 UA-35）** | 两处各自手写了一套递归 `nlohmann::json <-> svalue_t` 转换，结果 `gateway.cc` 有完整的 `MAX_ARRAY`/`MAX_MAPPING`/`MAX_STRING`/嵌 NUL 校验却漏了 `<= table_size`，`core/json.cc` 漏了全部长度与嵌 NUL 校验又漏了 `<= table_size`，两份代码持续漂移 | 统一收口到共享转换助手（带可配 `JsonConvertOptions` 控制 null 语义/深度/错误模式），一次服务 `read_json`/`write_json`/`gateway`/`json_parse`/`json_stringify` 五个入口，彻底消除双重维护与安全口径分裂 |

> **显式暂缓项说明（不盲目碰）：** 11 月方案中已识别的 `SM-03`（三处对象生命周期状态合并）、`SM-04`（funptr 生命周期与重编译深度耦合）、`SM-08`（parser 14 个全局静态量改造）以及 U5 的 865 个非契约状态键清理（受下游实测数据状态影响）依然维持独立高风险评估边界，不混入本轮常规重构。

---

## 五、上游 411 提交完整收敛台账（去重核销与明确排除）

| 分类 | 来源与代表提交 | 本地判定与落点 |
| --- | --- | --- |
| **已核实缺陷 — P1 清零（28 项：UA-03..05、07、08、12..14、20..25、27、29..41）** | 上游 `be75303b`、`dcd21c46`、`2a7e23e3`、`7a66f8bf`、`ddabcc89`、`a26a1e06`（5 处内存安全）、`bd572ef7`（`pluralize` 崩溃止血）、`a540f77d`、`bf8861c9`、`ed328800`、`88224998`、`01397dff` + 全仓审计发现的私有 fork / 固有高危项（UA-04/05/29..41） | 方案第一阶段（Phase 1：全部 28 项 P1 严格清零，`W00a–W00g`、`W01–W10`；其中 UA-21 先在 W07 最小止血，F01 再完成完整词典重写） |
| **已核实缺陷 — P2 加固（16 项：UA-01、02、06、09..11、15..19、26、28、42..44）** | 上游 `02b5f75a`、`d80f049c`、`774d1783`、`92c5ea1f`、`91de2eaf`、`ddabcc89`/`7a66f8bf`（数组自别名 UA-15）、`a2902952`、`79548f86`、`998e75cf`、`2c93fd86`、`d487020d`、`e794499f`、`b040aae3`、`06d23cfb`、`1a0b118d`、`e92b5cf2`、`de945701`、`03354159`、`24e1cc64` + 本地 `disassembler.cc` 与 UA-42..44 | 方案第二阶段（Phase 2：全部 16 项 P2 边界、止血与构建加固，`W11–W17`；其中 UA-15 严格归位到 W12，不与 Phase 1 混算） |
| **全部有价值上游功能增强（11 项：UF-01..UF-11）** | `6e56d4e9`、`c609eaa7`、`7c808c8b`、`01397dff`、`bd572ef7`、`795eb371`、`56964d9d`、`3dcd9995`、`a26a1e06`、`1ba6584d`、`55e47edc`、`f79c309b`、`55956a24`、`c9112c8e`、`a439c890`、`0f91897c` | 方案第三阶段（Phase 3：高价值功能增强，`F01–F11`，其中 `R03` 在 `F02` 前先收敛 WebSocket 公共层减少返工） |
| **私有 Fork 原创功能（8 项：XF-01..XF-08）+ 架构重构（6 项：XR-01..XR-06）** | FluffOS_XK 私有路线（基于本地多核 owner / Promise / Gateway / DB / OpenSSL 底座） | 方案第四阶段（Phase 4：`X01–X08`、`R02`、`R04–R05`；其中 `XR-01` 并入 `W00a`、`XR-03` 前置为 `R03` 位于 `F02` 之前、`XR-06` 并入 `X03`） |
| **已核销（本地已有等价或更强实现，38+ 提交）** | `c17871a8`、`a4fc80c5`、`3085be00`、`4d5345f5`、`8b0aee8a`、`553232a2`、`f3b8030e`、`1b921bb3`、`923cdbc0`、`328aaf10`、`3b505bef`、`7af5c3ff`、`1426d890`、`d140ec28`、`4dd319f0`、`3ec802f6`（含 `lpcc --batch`）、`3f457bb1`、`de11656d`、`ffbd54a6`、`c51f482b`、`65f6a8b8`、`2c272875`、`591a0d7c`、`5270e7d6`、`faccd243`（`include_list`）、`a136a45c`（`set_clean_up`）、`64eabf81`（`request_clean_up`）、`75091675`（`member_array` flag 4）、`733f9b69`（`remove_action` funptr）、`990f7b12`（local-index guards）、`97ef8d3d`（block decl type + `__INIT` locals）、`153ebe09`（`release_local_names` + `reallocate_locals`）、`63e8a0cb`（`DECL_NOSAVE`）、`932e9309`（index `op=` 强转）、`16c57df8`/`0da9f26b`/`1797eaaf`（ws drain/h2-pmd）、`5894e7e1`（Windows backward-cpp）、`0098c3ec`（`dump_trace` 重入）、`0172da2a`（`move_object` destruct 复核）、`98f09f3d`（`present`）、`ec9b6a4a`（str+ob）、`1e4d4145`（ASCII string O(1)）、`3e341817`（hot-path svalue）、`d41f000f`（CLOEXEC） | 无需重复吸收 |
| **明确排除（架构路线冲突/无该模块/投入产出比负）** | `0b09e62f`/`38a718f4`（Typed efun 大规模签名重构）、`3b4bc500`/`cb5b47e9`/`4eebb64c`（高侵入 hooks 切面子系统，与 owner 多核执行栈及安全边界高度耦合且多次暴露 UAF/栈破坏）、`9be761aa`/`517d5bfd`/`9526b49e`（`package_ffi` 外部原生库调用风险大且本地无该包）、`bf21cb1e` 及 Flex 系列 8 提交（本地手写词法器无回归风险）、`e6f0c377`/`6a25f5fe`（WASM 浏览器移植）、Docusaurus/npm 站点依赖 | 明确排除，不引入 |
