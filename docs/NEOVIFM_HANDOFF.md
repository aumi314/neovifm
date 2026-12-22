# NeoVifm 交接说明

## 当前基线

NeoVifm 当前阶段是 **Workbench Alpha 0 (unreleased)**。C core 负责文件系统、Vifm 语义、任务和 protocol v3；`clients/tui` 使用 TypeScript/Bun/OpenTUI/SolidJS 负责交互与渲染。经典 Vifm 继续作为兼容入口。

平台事实、capability 和已知问题统一见 [`CURRENT_STATE.md`](CURRENT_STATE.md)，不要从旧 planning 的阶段名称推断当前能力。

Git 远端约定：

- `fork`：`aumi314/neovifm`，主线仓库。日常提交、PR、CI 和预览包都在这里。
- `origin`：`Rex-Diego/neovifm`，导师仓库，只作为评审与回馈通道。
- `upstream`：只读 `vifm/vifm`，push URL 必须为 `DISABLED`。
- 上游同步使用独立 merge commit，不与 NeoVifm 功能提交混合。
- 新功能走短期分支 + PR + `CI / gate`，合并进 `master` 后不再叠加下一层。

2026-10-30 主线切换后，个人仓库 `aumi314/neovifm` 的 `master` 成为唯一日常集成分支；2026-12-16 通过 PR #8 将官方 Vifm 上游同步至 `f9eea0038`，随后通过 PR #9–#12 合入了隐藏文件切换、目录历史、回主目录、`:` 命令行模式、`F1`/`:help` 帮助面板、文件名过滤与 26 槽命名书签。导师侧 PR #4 保持开放等待评审，不重开重复 PR。

## 启动与验证

macOS：

```bash
scripts/fix-timestamps
CFLAGS='-Wno-error=gnu-folding-constant' \
  ./configure --enable-developer --without-glib
make -C src neovifm-core-session

cd clients/tui
bun install --frozen-lockfile
bun run dev
```

Linux 使用同一流程，但 configure 不需要 Apple Clang flag。完整验证命令见 `docs/CURRENT_STATE.md`。

Windows 使用 `scripts/appveyor/win/` 构建和运行 C tests；真实 core integration 命令见 `docs/CURRENT_STATE.md`。Windows 10+ 已能运行 Alpha 0 会话、安全文件操作、系统默认 opener 和活动 tab watcher，但仍没有安装器。

四平台便携预览由 `.github/workflows/preview.yml` 在原生 runner 构建。下载 workflow artifact 后解压，先运行 `neovifm[.exe] --check`，再用 `neovifm[.exe] [LEFT [RIGHT]]` 启动。目标机器不需要 Bun；媒体预览和资源挂载 helper 仍是外部依赖。

## 当前功能

- 双 pane、pane tabs、排序、选择、当前目录文件名搜索、隐藏文件切换（`za`/`zm`/`zo`）、每 tab 64 条目录历史（`Ctrl+O`/`H`/`L`）与 `~` 返回主目录。
- 每 tab 文件名过滤（`=`、`:filter`/`:filter!`/`:unfilter`、`zf`）与 26 槽命名目录书签（`m<a-z>`、`'<a-z>`、`:mark`/`:marks`/`:delmarks`）。
- `:` 有界命令行模式（支持 `cd`、`filter`、`mark`/`marks`/`delmarks`、`mkdir`、`rename`、`sort`、tab、隐藏文件、`undo`、`refresh`、`help`、`quit`，含 Tab 补全与 64 条历史，不执行 shell）与 `F1`/`:help` 内置帮助面板。
- 有界 visual-line、多选、全选/清选；有限 yank/put、单项与选择集逐项改名和逐项 undo。
- protocol v3 preview/task/resource event。
- 快速对面 pane 预览、task center 和结构化 open。
- POSIX/macOS 和 Windows 正常退出 session 保存和恢复（含 `show_hidden`、过滤与书签）。
- macOS、Linux 和 Windows 10+ 的 `file-actions-v1` 文件任务和 undo bridge。
- Windows 通过内部 `neovifm-win-open.exe` 和 Unicode `ShellExecuteExW` 使用系统默认文件关联。
- macOS、Linux 和 Windows session 都会自动刷新活动 tab 的目录与当前预览；inactive tab 在激活时重新绑定。

## 已知边界

- Windows 10+ 使用 Win32 handle identity 和 extended-length Unicode path；move 不跨卷 copy-delete，delete 必须经过同目录隔离和 Recycle Bin。
- Linux move 使用 `renameat2(RENAME_NOREPLACE)`，delete 默认通过 `/usr/bin/gio trash`，测试可注入 `NEOVIFM_TRASH_EXECUTABLE`。
- watcher 只保持两个 pane 当前活动 tab 的系统资源，不常驻监听所有 inactive tab；文件 action worker 忙碌时暂缓 watcher refresh，动作终态刷新后恢复。
- `neovifm-win-open.exe` 必须与 core 位于同一目录，且不是稳定用户 CLI。
- ZIP/SSH 真实挂载依赖 helper，跨平台 E2E 未完成。
- 完整 Vifm 命令语言（表达式、外部命令与脚本）、完整 registers/visual/搜索历史、模板批量改名、compare/sync 和完整 background facade 未完成；当前已有有界 26 槽 `a`-`z` 目录书签、64 条目录历史、有界 `:` 内置命令与逐项改名队列。
- 当前 archive 未签名，不是 release；安装器、自动更新、插件 SDK、agent session 和全仓品牌重命名不属于 Alpha 0 基线。
- 便携 TUI 必须与 `neovifm-core-session[.exe]` 同目录。Windows 还必须保留 sibling `neovifm-win-open.exe` 和构建审计列出的 `runtime/*.dll`。

接手顺序：`AGENTS.md` → `docs/CURRENT_STATE.md` → `docs/NEOVIFM_ARCHITECTURE.md` → `protocol/README.md` → 当前 `.planning/` 计划。
