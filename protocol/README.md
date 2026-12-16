# NeoVifm Core Protocol

本目录定义 C core 与客户端之间的实验性本地协议。v0 是单目录 M0 probe；v1 是 M1a 的原子双 pane workspace；v2 是 M1b 的 TUI 持有 session；v3 是 M2 的可取消预览 session。

## Transport

- UTF-8 JSON Lines over stdout。
- 每行一个完整 envelope，以 `\n` 结束。
- stderr 只用于人类可读诊断。
- M0/v0 core probe 不读取 stdin；一个目标目录通过命令行参数传入，正常顺序为 `hello`，随后 `snapshot` 或 `error`，然后进程退出。
- M1a/v1 probe 也不读取 stdin；两个目标目录参数产生 `hello`，随后一个原子的 `workspace-snapshot` 或 `error`，然后进程退出。
- M1b/v2 `neovifm-core-session <left> <right>` 从 stdin 接收受限 JSONL command，stdout 持续发布完整 workspace；stdin EOF 正常结束 session。M2/v3 保留该进程模型，并额外发布异步 task 与 preview record；它始终是 TUI 的子进程，不是 daemon、socket 或网络服务。
- client 遇到 framing、字段、顺序或 reducer 校验失败时会立即终止 probe；该失败之后的 stderr 不保证被保留。

## Compatibility

- `protocol` 固定为 `neovifm-core`。
- `version` 目前支持 `0`、`1`、`2` 与 `3`，都属于实验协议。
- 客户端必须拒绝不支持的 version。
- 同一 version 内，接收方必须忽略未知字段。
- 已存在字段不能改变类型或语义；只能增加可选字段。

## M0 Limits

- 客户端拒绝超过 4 MiB 的单条 JSONL record 或超过 8 MiB 的整个 stream。
- snapshot 最多 4096 个 entries；超过上限的 C probe 返回结构化 `snapshot-too-large` error。
- display 文本最大 16 KiB，hex 原始字节字段最大 32 KiB，十进制数值字段最大 32 字符。
- `sequence` 必须位于 JavaScript safe integer 范围内（0 至 9007199254740991）。
- `maxLength` 是 schema 的字符边界；client 另外按 UTF-8 字节实施上述资源边界，并在替换不安全展示字符后再次检查 display 字节数。
- `snapshot.cursor` 的跨字段关系为：空 snapshot 时必须为 `-1`，否则必须满足 `0 <= cursor < entry_count`。标准 JSON Schema 无法表达这个动态数组索引关系，schema 以 `$comment` 声明，C producer 与 TypeScript validator 都强制执行。

## M1a 双 Pane Workspace v1

- `neovifm-core-probe <left> <right>` 发出 v1，hello capability 为 `workspace-v1`，随后一条 `workspace-snapshot`；`left`、`right` 与 `active_pane` 必须同时存在，客户端不得先渲染半个工作区。
- 每个 pane 复用 v0 snapshot 字段，但整个 workspace 合计最多 4096 entries，且整个 JSONL record 仍不得超过 4 MiB。任何一 pane 扫描失败或工作区超限都发出 v1 `error`，不发布部分 snapshot。
- v0 的一个目录调用和 `snapshot-v0` 语义保持不变；v0 client 必须拒绝 v1，v1-capable client 仍可为兼容测试解析 v0。

## M1b 交互 Session v2

- hello capability 为 `workspace-session-v2`，随后必须先发 `command_sequence: 0`、`trigger: "initial"` 的完整 `workspace-snapshot`。command 成功或可恢复错误都会确认其 command sequence；成功 command 的 workspace 使用 `trigger: "command"`。macOS kqueue 刷新使用 `trigger: "watch"`，保留最后确认的 command sequence；client 只接受这种同 sequence 的更新。
- stdin command 必须是 `{protocol,version:2,type:"command",sequence,payload}`，payload action 仅允许 `focus`（`pane` 为 left/right）、`move`（delta 为 -1/1）、`enter`、`parent`、`toggle-selection`、`refresh`；不接受任意 shell、路径或文件操作。
- 不可执行的 command 输出可恢复 `command-error`（含 command_sequence/code/message/retryable），客户端保留上一份 workspace。协议/核心不可恢复错误才输出 `error` 并退出。
- v2 每条 stdout record 仍受 4 MiB 与 4096 combined entries 限制；client 对单个 session 设置 64 MiB/1,000,000 record 的硬边界，并不会累积历史 workspace。
- M1b 首次实现的 watcher 仅覆盖 macOS；当前 v3 session 的跨平台行为见下一节。watch 刷新失败只停用对应 pane watcher 并写入 stderr，stdin command session 继续运行；后台不会接触 TUI 状态。

## M2 可取消预览与文件任务 Session v3

- hello capability 包含 `preview-session-v3`、`workspace-sort-v1`、`pane-tabs-v1`、`open-v1` 和 `resource-tasks-v1`。`file-rename-v1` 随 `file-actions-v1` 一同发布：客户端可发送 `rename` 命令（source identity + 恰好一个 target + `name` 新 basename），core 在同目录内 no-overwrite 改名并记录 move 语义的 undo；新名与旧名相同、多 target 或非法名字在 prepare 阶段以可恢复错误拒绝。`file-actions-v1` 在 macOS、Linux 和 Windows 10+ headless session 发布；低于 Windows 10 和尚未具备同等原子文件操作的平台不会发布。Linux delete 默认调用 `/usr/bin/gio trash`，macOS 使用 `/usr/bin/trash`，Windows 使用 Recycle Bin；测试可用 `NEOVIFM_TRASH_EXECUTABLE` 注入绝对路径 helper。capability 表示协议入口存在，不代表外部 helper 或平台 E2E 已完成。v3 保留 v2 完整 `workspace-snapshot` 与 command acknowledgement 语义；preview、action 和 resource task 使用各自的生命周期 record。
- task 与 preview 都必须携带 task id、generation、pane、preview kind、cwd/path 原始 hex identity、状态和（适用时）结构化 error。完成 preview 额外携带至多 64 KiB 的文本；过时 generation 的 preview 不得覆盖新 generation。请求在 deadline 前未开始或在受限读取循环中超时，会以 `failed` / `preview-timeout` 终态发布。
- v3 session 在主线程从当前不可变 pane snapshot 构造 preview request（pane、generation、cwd/path 原始 hex 与 kind），每次 cursor/focus 工作区更新都会替换同 pane 的旧请求。stdin 不接受 shell command；所有交互都必须匹配 schema 中的有限 action。
- v3 session 在 macOS、Linux 和 Windows 监听两个 pane 的活动 tab，并以既有 `trigger: "watch"` 发布合并后的完整 workspace；不新增 capability 或 DTO。macOS 使用 kqueue 监听目录和当前预览文件，Linux 复用 filesystem watcher，Windows 使用 overlapped Unicode directory handle。watch refresh 会重新提交活动预览；inactive tab 不保持 watcher，激活后按最新 snapshot 重新绑定。文件 action queue 忙碌时 watcher 不刷新，避免和 action 终态刷新竞争。
- v3 导航 command 在 v2 基础上增加 `focus-next`、`move-to`、`sort-cycle` 与 `sort-by`。`focus-next` 由 core 基于当前 workspace 原子切换 pane；`move-to` 的 `target` 仅允许 `first`/`last`；排序也由 core 重排不可变 snapshot 并保留 cursor identity。
- v3 增加隐藏文件与目录历史 command。`toggle-hidden` 的 `mode` 可选 `toggle`（默认）、`show` 或 `hide`，可用 `pane` 指定 pane；每个 tab 独立保存 `show_hidden`，默认 `true`。隐藏时 snapshot 省略 `entry.hidden` 条目、将省略数量累加到 `filtered_count`、按需设置 `filter_active`，并保留仍可见的 cursor identity 或干净地 clamp 到剩余条目。`history-back`、`history-forward` 和 `go-home` 同样接受可选 `pane`；每个 tab 维护最多 64 条的目录历史，`enter`、`parent` 与 `go-home` 会截断 forward 记录并去重连续相同路径。历史起点/终点是无错误 no-op；历史目录无法打开时返回可恢复 `command-error` 且不改变当前 workspace。`go-home` 在 POSIX 读取 `HOME`，在 Windows 读取 `USERPROFILE` 或 `HOMEDRIVE` + `HOMEPATH`。tab 的 `show_hidden` 与排序设置会保存到 session state 并在恢复时应用。
- v3 增加 `change-dir` command：`path` 是必填 UTF-8 字符串，最多 4096 字节且不得包含 NUL；可选 `pane` 默认为活动 pane。core 不调用 shell：`~` 或 `~/...` 使用 session 主目录展开，相对路径相对于目标 pane 活动 tab 的当前目录解析。目标必须是已存在目录；成功后按该 tab 当前的 `show_hidden` 与排序设置重新扫描，写入目录历史并按 tab 恢复 cursor history。空路径、非法或过长路径、主目录不可用、目录不存在或目标不是目录时返回可恢复 `command-error`，当前 workspace 保持不变。
- v3 增加文件名过滤 command。`set-filter` 的 `pattern` 必填，是 UTF-8 字符串，最多 255 字节且不得包含 NUL；空字符串清除过滤。`invert` 可选，默认 `false`；为 `true` 时排除匹配名称。`pane` 可选，默认活动 pane。每个 tab 独立保存 `filter_pattern` 与 `filter_invert`。pattern 不包含 `*`、`?`、`[` 时执行不区分 ASCII 大小写的字节子串匹配；包含其中任一字符时使用 `*`、`?`、`[...]`（支持 `!`/`^` 取反和范围）的迭代式 glob，非 ASCII 字节按原样比较，不调用 shell、正则或递归回溯。
- 文件名过滤与 `show_hidden` 联合作用于 pane 条目：被隐藏设置和过滤条件排除的条目在 `filtered_count` 中只计数一次；`filter_active` 在 `show_hidden` 为 `false` 或 `filter_pattern` 非空时为 `true`。仍可见的 cursor 保持原条目 identity，否则 clamp 到剩余条目，空结果时为 `-1`。过滤状态随 tab 写入 session state 并在恢复时应用。
- v3 增加 26 槽 `a`-`z` 目录书签 command。`set-mark` 与 `jump-mark` 的 `mark` 必填，只能是单个小写 ASCII 字母；`pane` 可选，默认活动 pane。`set-mark` 将目标 pane 活动 tab 的当前目录记入书签，并覆盖同一字母的旧值；`jump-mark` 让目标 pane 活动 tab 跳转到书签目录，写入目录历史、恢复 cursor history，并保留当前的 `show_hidden` 与排序设置。未设置的书签返回可恢复 `command-error`（`mark-not-set`）；目录缺失时返回可恢复错误（`open-directory`）且不改变当前 workspace。`delete-mark` 删除指定书签，未设置时是不报错的 no-op。
- 书签表随 workspace session 保存和恢复。workspace snapshot 通过可选 `marks` 数组发布已设置的书签，按字母顺序排列，每项为 `{ "mark": "a", "path_display": "/path" }`，最多 26 项且 `mark` 唯一。
- v3 选择 command 在 `toggle-selection`/`select-entry` 基础上增加 `select-all` 与 `clear-selection`。两者默认作用于活动 pane，也可用可选 `pane` 字段指定其他 pane（不改变焦点）；空 pane 上是不报错 no-op，非法 pane 字符串在解析处拒绝。core 作为 selection 的事实源原地更新 `selected`/`selection_count` 并照常发布 workspace，客户端不得用逐条 toggle 模拟；目录 refresh 后 selection 仍按既有 name 保留语义维持，新出现的 entry 不会因为之前的 select-all 被 auto 选中。
- 只有 hello 发布 `file-actions-v1` 时，client 才可发送 `copy`、`move-files`、`mkdir` 与 `delete`。命令必须携带点击/按键当时的 pane、cwd hex、snapshot revision、cwd 的 device/inode/ctime identity；每个 target 必须携带 path hex、device/inode/ctime 和 kind。copy/move 还必须携带目标 pane 的同一组 identity。core 只接受仍属于对应不可变 snapshot 的 target；worker 在 POSIX 使用 pinned parent FD、在 Windows 使用 pinned directory/entry handle 重新校验真实目录和 entry identity，不执行 display path 或任意外部路径。
- 文件动作由单 worker action queue 执行，主循环仍可处理 `hjkl`、Tab、watcher 与 F10。提交后立即以不变 workspace 的 `trigger: "command"` 确认；queue 依次发 `action-task` 的 queued/running/terminal record。terminal 前主线程刷新双 pane 并发 `trigger: "action"`，随后 event 给出 completed_count、failed_index、partial、error_code 和 os_error。队列只接受一个未完成动作，额外请求以可恢复 `action-queue-full` 拒绝；EOF/F10 会取消未完成动作。
- 文件动作默认 no-overwrite，并以 no-follow 方式处理符号链接/reparse point；目录不得复制到自身子树。move 只允许原子同文件系统 rename（Linux 为 `renameat2(RENAME_NOREPLACE)`；Windows 为 source handle `FileRenameInfo`），不进行 copy-then-delete fallback。delete 先原子移动到同目录的私有隔离目录、保留原 basename，再交给平台 Trash/Recycle Bin backend；post-check 或 backend 失败只会无覆盖地恢复，绝不删除并发替换的对象。copy 中断或失败可能留下已复制部分，`partial` 会显式标记，主线程总会刷新 pane。Windows 的 copy/move/mkdir undo 使用现有 undo command；delete 依赖 Recycle Bin，不新增协议级 delete undo。
- `open` command 是 core-owned 的打开意图边界：客户端发送 `intent: "open"`、source pane/cwd/snapshot identity、entry device/inode/ctime 和目标 `path_bytes_hex`，可选的结构化 `association_argv` 前缀；core 先拒绝 stale target，再解析，不接受 shell 字符串。显式 association 优先，否则 macOS 使用绝对路径 `/usr/bin/open`，Linux/BSD 等平台使用 `xdg-open`，Windows 使用与 core 同目录的内部 `neovifm-win-open.exe`，由它通过 Unicode `ShellExecuteExW` 调用系统默认关联。core 只发布带 `source`、原始路径 hex 和最终 `argv` 的 `open` resolved record；实际外部进程启动由客户端按平台策略执行。Windows helper 缺失或系统关联失败时明确返回非零，不退化到 `explorer.exe` 或 shell。
- preview worker 执行受限文本/目录 I/O，并为图片、PDF、音频、视频和 archive 提供有界 metadata、文本或 `chafa` block-symbol 降级；缺少 helper 时返回结构化错误。原生 Kitty/Sixel 图形、音频封面、完整 archive mount 和 Git metadata 仍未完成。stdout 由 session 主循环批量发布，stderr 只留诊断。

## Pane 元数据

- 每个 snapshot 可携带由 core 计算的 `selection_count`、`filtered_count`、`sort_key`、`sort_descending` 与 `filter_active`；v3 另增加可选布尔字段 `show_hidden`，表示当前 tab 是否包含隐藏条目，并可发布非空 `filter_pattern`（最多 255 字节）与布尔 `filter_invert`。这些字段描述本次不可变条目集的来源状态；`selection_count` 必须等于 `entries[].selected` 的数量。
- headless core 的默认值是按名称升序、无过滤；classic bridge 在 classic UI 线程从已加载 `view_t` 深拷贝 selection、可见过滤数量和主排序键。它不调用目录加载、不改变 cwd，也不把 `view_t` 指针传给 session/TUI。

## Numeric Values

可能超过 JavaScript 安全整数的值使用十进制字符串：

- `size_bytes`
- `inode`
- `device`
- `ctime_unix_ns`
- `snapshot_revision`
- `mtime_unix_ms`
- `generated_at_unix_ms`

## Paths

- `*_display` 是供 UI 使用的 UTF-8 字符串。
- POSIX 上，`*_bytes_hex` 是原始路径字节的十六进制表示，是 M0 的无损标识。
- Windows 的 `*_bytes_hex` 使用 core 内部 UTF-8 路径字节；Win32 边界转换为 UTF-16 extended-length absolute path，不能把该字段解释成 Win32 原始字节。
- Windows probe 通过 `FindFirstFileW()` 和 no-follow handle 保留 reparse point 身份；junction 和其他 reparse point 不会被递归跟随。文件操作 identity 仍通过既有 `device`、`inode`、`ctime_unix_ns` 字段发布，内部来源依次为 volume serial、64 位 file index 和 creation `FILETIME`。
- 若 probe 接收相对目录参数，`cwd_*` 与 entry `path_*` 均相对于启动 probe 时的工作目录；客户端在 M0 中只渲染这些值，不得把它们脱离该 spawn context 用于操作。
- 客户端不得用 display 字符串执行文件操作。

## Example

```json
{"protocol":"neovifm-core","version":0,"type":"hello","sequence":0,"payload":{"implementation":"neovifm-core-probe","capabilities":["snapshot-v0"]}}
{"protocol":"neovifm-core","version":0,"type":"snapshot","sequence":1,"payload":{"cwd_display":"/tmp","cwd_bytes_hex":"2f746d70","generated_at_unix_ms":"0","cursor":0,"entry_count":1,"entries":[{"name_display":"file.txt","name_bytes_hex":"66696c652e747874","path_display":"/tmp/file.txt","path_bytes_hex":"2f746d702f66696c652e747874","kind":"file","size_bytes":"12","mtime_unix_ms":"0","selected":false,"hidden":false}]}}
```

正式 schema 见 `neovifm-core-v0.schema.json`、`neovifm-core-v1.schema.json`、`neovifm-core-v2.schema.json` 和 `neovifm-core-v3.schema.json`。
