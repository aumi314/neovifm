# NeoVifm 当前状态

最后核对：2026-12-16

## 阶段

NeoVifm 当前处于 **Workbench Alpha 0 (unreleased)**。

它已经越过只读 Hybrid M0：C core session 使用 protocol v3 发布双 pane、tab、排序、搜索、预览、任务和资源事件，OpenTUI 客户端负责交互与渲染。四个平台已有可解压运行的 CI 预览包；它仍没有正式 release、安装器、自动更新或稳定兼容承诺。

经典 `vifm` 继续作为兼容入口和行为基准。当前阶段不进行品牌机械重命名，也不移除经典视图。

## 主线与验证状态

主线仓库是 `aumi314/neovifm`，`master` 是唯一日常集成分支。2026-10-30 起，Windows actions、Windows opener、跨平台 watcher、portable preview、rename 和 multi-select 六层工作已通过 [PR #7](https://github.com/aumi314/neovifm/pull/7) 合入该 `master`（`4b2cc1314061`），不再以堆叠分支作为交付形态。

`Rex-Diego/neovifm` 保留为评审与回馈通道：导师已于 2026-08-27 合并 Linux actions（PR #3，`5db377e4e`），Windows actions [PR #4](https://github.com/Rex-Diego/neovifm/pull/4) 自 2026-10-16 起等待评审，不再阻塞主线推进。

合入前的同一个树已有远端证据：`6c0d47416` 的 [CI](https://github.com/aumi314/neovifm/actions/runs/38840152651) 与 [Preview](https://github.com/aumi314/neovifm/actions/runs/38840152609) 全绿，Windows 包 merge source `f3f85f7461a5` 在源码目录外通过 checksums、CLI、11 个原生集成用例和真实终端 F10 退出；文档收尾提交 `b2a95ddb3` 的 [CI](https://github.com/aumi314/neovifm/actions/runs/38841150927) 与 [Preview](https://github.com/aumi314/neovifm/actions/runs/38841150720) 同样全绿。整合 PR 与合并后 `master` 的记录见 [`.planning/neovifm-alpha0-own-mainline/progress.md`](../.planning/neovifm-alpha0-own-mainline/progress.md)。

整合前全部 refs 已 bundle 备份到 `~/myproject/02_Projects/neovifm-project-review/2026-10-30/neovifm-before-own-mainline.bundle`，旧六层分支与 `refs/codex-backups/` 保留未删。预览 artifact 只保留 14 天，旧 artifact 不保证仍可下载。CI 与 Preview 通过是自动化证据，不等于人工试用体验，也不等于 release。

## 架构边界

- C 保留文件系统、Vifm 语义、undo、配置与 Lua 兼容基础。
- TypeScript/Bun/OpenTUI/SolidJS 负责新 TUI。
- 两端只通过版本化、不可变 JSONL DTO 通信。
- stdout 只传协议，stderr 只传诊断。
- OpenTUI 是建设中的产品主线，不代表已经达到经典 Vifm 的行为覆盖。

## Protocol v3 capability

`neovifm-core-session` 当前 hello 记录发布：

| Capability | macOS | Linux | Windows | 说明 |
|---|---:|---:|---:|---|
| `preview-session-v3` | 是 | 是 | 是 | 双 pane snapshot、命令确认、preview/task 事件 |
| `workspace-sort-v1` | 是 | 是 | 是 | core-owned 排序 |
| `pane-tabs-v1` | 是 | 是 | 是 | pane tab 新建、切换、关闭和顺序 |
| `open-v1` | 是 | 是 | 是 | 结构化 argv；Windows 通过内部 `neovifm-win-open.exe` 调用系统默认关联 |
| `resource-tasks-v1` | 是 | 是 | 是 | 协议入口存在；真实 mount 仍依赖平台 helper |
| `file-actions-v1` | 是 | 是 | 是（Windows 10+） | copy/move/mkdir/delete 与 copy/move/mkdir undo；Windows delete 依赖 Recycle Bin，不提供协议级 delete undo |
| `file-rename-v1` | 是 | 是 | 是（Windows 10+） | 单目标 rename（cw/cW），随 `file-actions-v1` 一同发布；同目录 no-overwrite 改名，可 undo |

不要把“capability 被发布”写成“所有 helper 和 E2E 都已经完成”。ZIP/SSH 的真实挂载、取消和恢复仍需要单独平台验收。

## 平台基线

### macOS

- 当前功能和导师验收的主要基线。
- 发布 `file-actions-v1`，使用 kqueue watcher。
- kqueue 同时监听活动 tab 的目录与当前预览文件；外部目录项变化和已选文件内容变化都会发布 `trigger: "watch"` 并刷新预览。
- developer 构建使用 Apple Clang 的单项 warning 兼容 flag。
- 文件操作、undo、watcher 和 session 行为仍需 CI 持续证明。

### Linux

- 是干净构建、focused C、完整 C 回归和 TUI integration 的 CI 基线。
- protocol v3、导航、tabs、搜索、排序、预览、结构化 open 和 `file-actions-v1` 可构建和测试。
- copy/move/mkdir/delete 使用 parent-FD-relative、no-follow、no-overwrite 规则；move 使用 `renameat2(RENAME_NOREPLACE)`，delete 默认调用 `/usr/bin/gio trash`。
- undo 会刷新来源和目标 pane/tab；Trash helper 失败时保留原对象并恢复隔离文件。
- session 复用 Vifm 的 filesystem watcher，以 50 ms 轮询窗口合并活动 tab 的外部变化；inactive tab 在切回活动状态后重新绑定并读取最新目录。

### Windows

- NeoVifm core/TUI 的最低运行基线是 Windows 10；经典 `vifm.exe` 的兼容范围没有随之改写。低于 Windows 10 时 core 不发布 `file-actions-v1`。
- MinGW64 能构建经典 `vifm`、两个 NeoVifm core 和内部 `neovifm-win-open.exe`，并真实运行现有 Windows C tests 和 NeoVifm focused suite。
- 真实 core/TUI integration 已验证 Unicode 目录与文件名、无输入时的初始 preview、导航、pane 切换、tabs、搜索、排序和 refresh。
- session state 路径优先级是 `NEOVIFM_SESSION_STATE`、`%LOCALAPPDATA%\neovifm\session.json`、`%USERPROFILE%\AppData\Local\neovifm\session.json`。
- 状态文件和目录使用 Unicode Win32 路径；正常退出能创建、替换并跨进程恢复双 pane、tabs、排序和光标现场。
- Windows 10+ 发布 `file-actions-v1`。路径在 Win32 边界使用 UTF-16 extended-length absolute path；copy/move/mkdir/delete 使用 handle identity、no-follow 和 no-overwrite 复核。
- move 只允许同卷 handle rename，跨卷返回 `EXDEV`，不做 copy-delete；delete 先进入同目录私有隔离目录，再强制交给 Recycle Bin，失败时无覆盖恢复。
- copy、move、mkdir 可以 undo；delete 依赖 Recycle Bin 自身恢复，不新增协议级 delete undo。
- `open-v1` 优先使用显式 Vifm association；没有匹配项时，core 发布相邻 `neovifm-win-open.exe` 的绝对 argv，由 helper 通过 Unicode `ShellExecuteExW` 调用系统默认关联。
- helper 是内部运行时依赖，不是稳定 CLI；缺失或系统关联失败时明确报错，不退化到 `explorer.exe` 或 shell。
- session 使用 overlapped `ReadDirectoryChangesW` directory handle 监听活动 tab；支持中文和 extended-length 路径，外部目录变化会自动刷新 workspace 与当前预览。

## 当前能做什么

- 双 pane 导航、tab、选择、排序、隐藏文件切换（`za`/`zm`/`zo`）、每 tab 目录历史（`Ctrl+O`/`H`/`L`）、`~` 返回主目录、当前目录文件名搜索、每 tab 文件名过滤（`=`、`:filter`/`:filter!`/`:unfilter`、`zf`）和 26 个命名目录书签（`m<a-z>`、`'<a-z>`、`:mark`/`:marks`/`:delmarks`）。
- `F1` 或 `:help`/`:h` 打开内置 Help & Keymap，按分类列出当前真实快捷键与命令；支持 `j`/`k`/方向键、`PageUp`/`PageDown`、`g`/`G` 滚动，`Esc`/`q`/`F1` 关闭，窄终端自动切换单列布局且不依赖 Nerd Font 或 truecolor。
- `:` 打开有界命令栏，支持 `cd`、`filter`、`filter!`、`unfilter`、`mark`、`marks`、`delmarks`、`mkdir`、`rename`、`sort`、tab、隐藏文件、`undo`、`refresh`、`help` 和 `quit` 内置命令，不执行 shell；`cd` 支持绝对、相对和 `~` 路径，由 core 校验后保留当前 tab 的隐藏文件与排序设置。
- `v`/`V` visual-line 扩展与收缩、`Ctrl+A` 全选、normal 模式 `Esc` 清选；退出 visual 保留选择集。
- `yy`/`p`/`P` 提供有限的客户端 yank、复制与移动；`cw`/`cW` 支持单项改名和选择集逐项改名，`Esc` 中止剩余队列，已成功项可逐次 undo。不是完整 Vifm registers 或模板批量改名。
- 不改变目标 pane 状态的快速预览。
- 文本、目录、图片、PDF、音频、视频和 archive 的有界预览或 metadata 降级；效果依赖可用 helper。
- 有界 Vifm `filetype`/`filextype`/`fileviewer` association 解析和结构化 open 结果。
- task center、action/resource task 事件、取消和历史展示。
- 正常退出时保存并恢复 workspace session（含 tab 的隐藏文件显示状态、文件名过滤和命名目录书签）；POSIX/macOS 和 Windows 均有自动化证据。
- 从 CI artifact 解压原生预览包直接启动，不要求目标机器安装 Bun 或保留源码目录。

## 便携预览包

| 包 | runner | 运行边界 |
|---|---|---|
| Windows x64 | `windows-2022` | Windows 10+；未签名 |
| Linux x64 | `ubuntu-22.04` | glibc；非 developer `-O2` core |
| macOS arm64 | `macos-14` | macOS 14+ Apple Silicon；未签名、未 notarize |
| macOS x64 | `macos-15-intel` | Intel x64；未签名、未 notarize |

TUI 由 Bun 1.3.10 编译成单文件 `neovifm[.exe]`，OpenTUI native runtime 一并嵌入。它按 `NEOVIFM_CORE_SESSION`、兼容变量 `NEOVIFM_CORE_PROBE`、standalone sibling、源码默认值的顺序查找 `neovifm-core-session[.exe]`。运行期 `.env` 和 `bunfig.toml` 自动加载在 standalone build 中关闭。

每个包附带 `BUILD-INFO.json`、`SHA256SUMS`、许可证、npm notices 和对应 source tarball；Windows 还包含内部 opener，并递归审计非系统 PE imports。`Preview / gate` 会在带空格和中文的目录重新解压，从包外 cwd 验证 help/version/check、缺失 core 的明确失败和恢复；Unix 额外经真实 PTY 等待界面并发送 F10 退出。

## 尚未完成

- 完整 Vifm 命令语言（表达式、外部命令与脚本）、完整 Vifm marks/registers 语义和搜索历史语义（当前已有有界 26 槽 `a`-`z` 目录 marks）；`:` 目前只支持上述有界内置命令，visual 目前仅支持上述有界 visual-line 行为。
- 文件操作与 Vifm `ops`/`background`/`undo` 的最终收口。
- ZIP/SSH 跨平台真实挂载 E2E。
- Kitty/Sixel 等原生图形协议、音频封面和完整媒体体验。
- 安装器、签名、公开 release、自动更新和稳定配置迁移。
- 插件 SDK 和 agent session。

## 验证入口

Unix developer baseline：

```bash
scripts/fix-timestamps
./configure --enable-developer --without-glib
make -C src neovifm-core-session
env -u VIFM -u MYVIFMRC make -C tests neovifm_snapshot

cd clients/tui
bun install --frozen-lockfile
bun run test:coverage
bun run typecheck
bun audit
bun run test:integration

cd ../..
env -u VIFM -u MYVIFMRC make check
git diff --check
```

macOS configure 时增加：

```bash
CFLAGS='-Wno-error=gnu-folding-constant' \
  ./configure --enable-developer --without-glib
```

Windows 本地基线在 MSYS2/MINGW64 中执行：

```bash
bash scripts/appveyor/win/build-deps
bash scripts/appveyor/win/build
bash scripts/appveyor/win/test
```

随后在 PowerShell 中执行真实 core integration：

```powershell
cd clients/tui
bun install --frozen-lockfile
$env:NEOVIFM_CORE_PROBE = (Resolve-Path '..\..\src\neovifm-core-probe.exe')
$env:NEOVIFM_CORE_SESSION = (Resolve-Path '..\..\src\neovifm-core-session.exe')
bun test ./integration/core-probe.test.tsx ./integration/windows-baseline.test.ts
bun test ./integration/windows-actions.test.ts
bun test ./integration/windows-opener.test.ts
bun test ./integration/cross-platform-watcher.test.ts
bun test ./integration/rename-session.test.tsx ./integration/visual-session.test.tsx
```

三平台最终门槛见 `.github/workflows/ci.yml` 的 `CI / gate`，四平台便携包门槛见 `.github/workflows/preview.yml` 的 `Preview / gate`。各阶段历史 run、测试数量和限制保留在各自 `.planning/`；本轮证据见上述当前整合计划。远端门槛通过不代表已做本机图形终端人工体验或已合并。

## 文档优先级

1. `AGENTS.md`：协作和架构约束。
2. 本文件：当前阶段、平台能力和已知问题。
3. `protocol/README.md` 与 schema：协议契约。
4. `.planning/`：实施历史与未完成任务，不作为当前能力声明。

功能变化如果让本文件失真，必须在同一提交中更新；历史 planning 不回写成“早就完成”。
