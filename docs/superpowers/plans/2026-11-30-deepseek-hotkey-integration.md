# AltSnap × DeepSeek 集成 实施计划

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** 让 AltSnap 全权管理 Pake 打包的 DeepSeek 桌面端：启动即隐藏预加载、托盘菜单多一项直达快捷键设置、全局热键切换窗口（AltSnap 暂停也不受影响）、退出时结束它。

**Architecture:** 热键值仍存在 AltSnap 既有的 `[KBShortcuts]` 段（复用配置对话框键盘页的录制 UI），但 `DeepSeek` 不进 `ACTION_MAP`，hooks.dll 因此跳过它；注册与响应放在 AltSnap.exe 侧，用独立 id `0xC100` 并在窗口过程里按 id 精确拦截。pake 侧新增 `--start-hidden` 让窗口不可见建窗，并删除自带托盘、热键与自启开关。

**Tech Stack:** AltSnap = 纯 C（Win32、GCC/MinGW via `tools/w64devkit`、`make -fMakefileX64`）；pake = Tauri v2 + Rust（`cargo test` / `cargo build --release`）。

**Spec:** `docs/superpowers/specs/2026-11-30-deepseek-hotkey-design.md`

## Global Constraints

- 两个仓库，路径固定：AltSnap = `D:/Documents/Orca/workspaces/AltSnap/deepseek`；pake = `D:/Documents/Code/DeepSeek/pake-deepseek-clone`。任务里凡未注明仓库的路径都属于当前任务所属仓库。
- AltSnap 构建：`$env:PATH = "D:\Documents\Code\AltSnap\tools\w64devkit\bin;" + $env:PATH; make -fMakefileX64 -j2`（**不是** `make`）。
- pake 构建：`$env:PATH = "$env:USERPROFILE\.cargo\bin;" + $env:PATH; cargo test`（分别在 `src-tauri` 目录下执行）。
- AltSnap 侧**不新增 .c 文件**、**不改任何 Makefile**、**不加对话框模板**（新增逻辑放 `tray.c`，它已出现在全部 Makefile 的依赖里）。
- **不把 `DeepSeek` 加入 `hooks.h` 的 `ACTION_MAP`**，也不新增 `AC_*` 动作、不修改 `hooks.c` —— 这是 hooks.dll 自动跳过该键名的前提。
- 固定标识：命令 id `CMD_DEEPSEEK_SETSHORTCUT (433)`、热键 id `HOTKEY_DEEPSEEK (0xC100)`、默认热键值 `836`（`VK_D` 0x44 + Ctrl 512 + Alt 256）、参数名 `--start-hidden`、可执行文件名 `pake-deepseek.exe`、ini 键名 `DeepSeek`。
- 不修改 pake 的 `identifier`（`com.pake.a9a7d02`）、`invoke` 契约（导航/外链/缩放/下载/通知）、单实例插件必须第一个注册的约定。
- 文本文件编码：`Lang/*.ini` 与 `Lang/_en_US baseline.txt` 与 `AltSnap.dni` 是 UTF-16LE + BOM + CRLF；`languages.h` 是 UTF-8。用 PowerShell 的 `[IO.File]::ReadAllText/WriteAllText` + `[Text.Encoding]::Unicode` 读写，不要用默认编码重写。
- 提交信息风格沿用各仓库现状：`type: 中文描述`（AltSnap 常用 `feat:`/`fix:`/`i18n:`/`docs:`）。

## Review Focus

按「最可能咬到使用者」排序。AltSnap 是纯 C 且**没有测试框架**，下列行为无法自动化：
凡标『手工』的，由 Task 6 的真机清单覆盖；标『单测』的进对应任务的测试步骤。

1. AltSnap 处于「禁用」状态时按热键 —— 必须仍然切换窗口（本功能唯一的存在理由）。手工 #7。
2. AltSnap 重启而 pake 已在后台隐藏 —— 不得把窗口弹出来。单测（Task 1）+ 手工 #9 + Task 5 的「已有窗口就不启动」。
3. `[KBShortcuts] DeepSeek` 缺失 / 值为空 / 值为 0 / 被配置页 Clear 删除 —— 不得注册、不得崩、托盘项能把默认值写回。手工 #3/#13 + Task 4 的 `GetPrivateProfileString` 判断。
4. `pake-deepseek.exe` 不在 `AltSnap.exe` 同目录 —— 启动 AltSnap 只写日志不弹错，按热键弹一次提示且不崩。手工 #11。
5. 组合键已被别的程序占用 —— `RegisterHotKey` 失败只写日志，AltSnap 其它热键与功能照常。手工 #10。
6. pake 窗口处于「最小化 / 被 pake 自己隐藏 / AltSnap 隐藏过」时连续按热键 —— 三次状态迁移都要正确。手工 #6。

---

## File Structure

AltSnap（C）

| 文件 | 责任 |
| --- | --- |
| `hooks.h` | 新增 2 个常量（托盘命令 id、exe 侧热键 id） |
| `tray.c` | DeepSeek 集成的全部逻辑：找窗口、启动、切换、预加载、退出清理、热键注册、托盘菜单项、打开设置 |
| `altsnap.c` | 只做挂接：`WM_HOTKEY` 拦截、`WM_COMMAND` 分支、`WM_DESTROY`、`tWinMain` 两行、`UpdateSettings`/`ToggleState` 各一行、`g_preselect_shortcut` 定义 |
| `config.c` | 键盘页预选（把 `edit_shortcut_idx` 提到文件作用域 + 消费 `g_preselect_shortcut`） |
| `languages.h` | 2 条英文原文 |
| `Lang/zh_CN.ini`、`Lang/_en_US baseline.txt` | 2 条中文/英文副本（追加到文件末尾） |
| `AltSnap.dni` | `[KBShortcuts]` 段的 3 行注释 |

pake（Rust）

| 文件 | 责任 |
| --- | --- |
| `src-tauri/src/lib.rs` | `--start-hidden` 解析与建窗可见性、单实例回调判断、移除热键/托盘接线、清理旧自启项 |
| `src-tauri/src/autostart.rs` | 只剩 `APP_IDENTIFIER` / `RUN_KEY` / `remove_legacy()` |
| `src-tauri/tests/hidden_start_test.rs` | `is_hidden_launch` 的行为 |
| 其余 | 删除（见 Task 2） |

---

### Task 1: pake — `--start-hidden` 隐藏启动

**Files:**
- Modify: `src-tauri/src/lib.rs`
- Test: `src-tauri/tests/hidden_start_test.rs`（新建）

**Interfaces:**
- Produces: `pub const START_HIDDEN_ARG: &str = "--start-hidden"`；`pub fn is_hidden_launch<I, S>(args: I) -> bool where I: IntoIterator<Item = S>, S: AsRef<str>`（位于 crate 根，可被集成测试 import）。

- [ ] **Step 1: 写失败的测试**

```rust
use pake_deepseek_clone::is_hidden_launch;

#[test]
fn start_hidden_flag_is_recognized() {
    assert!(is_hidden_launch(["--start-hidden"]));
    assert!(is_hidden_launch(["--other", "--start-hidden"]));
}

#[test]
fn normal_launch_is_not_hidden() {
    assert!(!is_hidden_launch(["--other"]));
    assert!(!is_hidden_launch(Vec::<String>::new()));
}
```

- [ ] **Step 2: 跑测试确认失败**

Run: `cd src-tauri; cargo test --test hidden_start_test`
Expected: 编译失败，`cannot find function `is_hidden_launch` in crate `pake_deepseek_clone``

- [ ] **Step 3: 在 `lib.rs` 顶层（`show_main_window` 附近）加常量与判定函数**

```rust
/// AltSnap 预加载 pake 时传的参数：窗口以不可见状态创建。
pub const START_HIDDEN_ARG: &str = "--start-hidden";

/// 参数表里是否带隐藏启动标记。AltSnap 预加载与单实例回调都靠它判断。
pub fn is_hidden_launch<I, S>(args: I) -> bool
where
    I: IntoIterator<Item = S>,
    S: AsRef<str>,
{
    args.into_iter().any(|arg| arg.as_ref() == START_HIDDEN_ARG)
}
```

- [ ] **Step 4: 让 `build_window` 按参数决定建窗可见性**

在 `build_window` 开头取 `let hidden = is_hidden_launch(std::env::args());`，
并在 `WebviewWindowBuilder` 的链式调用里、`.build()?` 之前加 `.visible(!hidden)`。

- [ ] **Step 5: 单实例回调不得在隐藏启动时弹窗**

把 `lib.rs` 里 `tauri_plugin_single_instance::init(|app, _args, _cwd| { show_main_window(app); })`
改为对 `args` 判定：`if !is_hidden_launch(&args) { show_main_window(app); }`（`args` 是 `Vec<String>`，形参名从 `_args` 改成 `args`）。

- [ ] **Step 6: 跑测试确认通过**

Run: `cd src-tauri; cargo test`
Expected: `hidden_start_test` 两条 PASS，其余既有测试全绿

- [ ] **Step 7: 构建 release 产物**

Run: `cd src-tauri; cargo build --release`
Expected: `Finished release profile`，产物 `src-tauri/target/release/pake-deepseek.exe`

- [ ] **Step 8: 提交**

```bash
git add src-tauri/src/lib.rs src-tauri/tests/hidden_start_test.rs
git commit -m "feat: 新增 --start-hidden 隐藏启动参数（供 AltSnap 预加载）"
```

---

### Task 2: pake — 删除托盘、自带热键、自启开关

**Files:**
- Modify: `pake.json`、`src-tauri/src/lib.rs`、`src-tauri/src/commands.rs`、`src-tauri/src/autostart.rs`（重写）、`src-tauri/build.rs`、`src-tauri/Cargo.toml`、`src-tauri/capabilities/default.json`、`src/inject/pake-inject.js`、`handoff.md`
- Delete: `src-tauri/src/tray.rs`、`src-tauri/src/shortcut.rs`、`src-tauri/permissions/autogenerated/get_activation_shortcut.toml`、`src-tauri/permissions/autogenerated/set_activation_shortcut.toml`、`src-tauri/tests/tray_test.rs`、`src-tauri/tests/window_test.rs`、`src-tauri/tests/shortcut_test.rs`、`src-tauri/tests/autostart_test.rs`

**Interfaces:**
- Produces: `autostart::APP_IDENTIFIER: &str`、`autostart::RUN_KEY: &str`、`autostart::remove_legacy(identifier: &str) -> Result<(), String>`。
- Consumes: Task 1 的 `is_hidden_launch`。

- [ ] **Step 1: `pake.json` 关掉托盘**

`system_tray` 三个平台全改 `false`（`macos`/`linux`/`windows`）。其余字段一律不动，`hide_on_close` 保持 `true`。

- [ ] **Step 2: 重写 `autostart.rs`，只保留「清理旧自启项」**

```rust
use winreg::enums::HKEY_CURRENT_USER;
use winreg::RegKey;

/// 原 tray.rs 里的应用标识，改由本模块持有（注册表值名与旧自启项名都用它）。
pub const APP_IDENTIFIER: &str = "com.pake.a9a7d02";
pub const RUN_KEY: &str = r"Software\Microsoft\Windows\CurrentVersion\Run";

/// 清掉旧版本由托盘菜单写入的开机自启项。开机自启现在由 AltSnap 负责。
pub fn remove_legacy(identifier: &str) -> Result<(), String> { /* open_subkey(RUN_KEY)，delete_value(identifier)，
    NotFound 视为成功，其余错误转 String */ }
```

- [ ] **Step 3: 删模块与接线**

- 删除文件 `tray.rs`、`shortcut.rs`；
- `lib.rs`：删 `pub mod tray;`、`pub mod shortcut;`，删 `use config::PakeConfig;` 之外与它们相关的引用；
- `lib.rs`：删 `tauri_plugin_global_shortcut` 的 `.plugin(...)`（含 `with_handler`/`toggle_main_window` 调用）；
- `lib.rs`：删 `setup` 里的 `app.manage(shortcut::ActivationShortcut::default())` 与 `load_shortcut/apply` 代码块；
- `lib.rs`：删 `setup_tray` 函数与 `setup` 里的 `setup_tray(app, &config)?;`；
- `lib.rs`：删 `toggle_main_window`、`decide_window_action`、`WindowAction`（`show_main_window` 保留，单实例仍用）；
- `lib.rs` 的 `setup` 末尾加 `let _ = autostart::remove_legacy(autostart::APP_IDENTIFIER);`。

- [ ] **Step 4: 删两个 invoke 命令**

`commands.rs` 删 `get_activation_shortcut` / `set_activation_shortcut`；
`lib.rs` 的 `generate_handler![...]` 删这两行；`build.rs` 的 `commands(&[...])` 删这两个字符串；
`capabilities/default.json` 删 `allow-get-activation-shortcut`、`allow-set-activation-shortcut`；
删除 `src-tauri/permissions/autogenerated/` 下这两个 `.toml`。

- [ ] **Step 5: 删注入脚本里的快捷键面板**

`src/inject/pake-inject.js`：删掉 `#pake-shortcut-panel` 相关 CSS 块、`// 全局激活快捷键面板…` 那一段、
`window.__PAKE_OPEN_SHORTCUT_PANEL__` 赋值，以及其中对 `get_activation_shortcut` / `set_activation_shortcut` 的 `invoke`。
**保留** 被其它功能共用的 `pakeToast` 等工具函数（删前 `rg -n "pakeToast" src/inject/` 确认还有别的调用点）。

- [ ] **Step 6: 依赖与测试文件收尾**

`src-tauri/Cargo.toml`：删 `tauri-plugin-global-shortcut = "2"`；`tauri` 的 features 从 `["tray-icon"]` 改为 `[]`（默认特性仍开启）；`winreg` **保留**。
删除 `src-tauri/tests/{tray,window,shortcut,autostart}_test.rs`。

- [ ] **Step 7: 验证**

Run: `cd src-tauri; cargo test`
Expected: 全部 PASS（被删的 4 个测试文件之外的原测试仍在）
Run: `cd src-tauri; cargo build --release`
Expected: `Finished release profile`
Run: `rg -n "activation_shortcut|__PAKE_OPEN_SHORTCUT_PANEL__|toggle_main_window|decide_window_action|tray::|shortcut::|tauri_plugin_global_shortcut" src-tauri/src src-tauri/build.rs src/inject src-tauri/capabilities`
Expected: 无输出（`autostart::APP_IDENTIFIER` 除外）

- [ ] **Step 8: 更新 handoff.md**

在「已完成修改」表追加一行（本次改动摘要）、在「不能动的边界」里补一条「`--start-hidden` 是 AltSnap 预加载契约，改名要同步 `tray.c`」、
「下一步计划」里删掉已完成的快捷键运行时验证项。

- [ ] **Step 9: 提交**

```bash
git add -A
git commit -m "refactor: 移除托盘、自带全局热键与开机自启开关（改由 AltSnap 统一管理）"
```

---

### Task 3: AltSnap — 热键注册与窗口切换

**Files:**
- Modify: `hooks.h`、`tray.c`、`altsnap.c`、`languages.h`、`Lang/zh_CN.ini`、`Lang/_en_US baseline.txt`

**Interfaces:**
- Produces（均 `static`，定义在 `tray.c`）：`int DeepSeekExePath(TCHAR *path, size_t len)`（返回文件是否存在）、
  `HWND DeepSeekFindWindow(void)`、`void DeepSeekLaunch(int hidden)`、`void DeepSeekToggle(void)`、
  `void DeepSeekRefreshHotkey(void)`。
- Consumes: `g_hwnd`、`inipath`、`l10n`、`GetWindowProgName()`（`unfuck.h:1423`）、`PathRemoveFileSpecL()`。

- [ ] **Step 1: `hooks.h` 加 2 个常量**（紧跟 `CMD_AWAKE_TOGGLE (432)` 之后）

```c
#define CMD_DEEPSEEK_SETSHORTCUT (433)    // 托盘菜单项：打开该动作的快捷键设置
#define HOTKEY_DEEPSEEK          (0xC100) // exe 侧热键 id，避开 hooks 的 0xC001+idx
```

- [ ] **Step 2: `languages.h` 加英文原文**（放在 `LNGVALUE(MenuExit, ...)` 之后，带 `/* DeepSeek */` 注释）

```c
LNGVALUE(DeepSeekAppNotFound, TEXT("pake-deepseek.exe not found next to AltSnap.exe: "), NULL) \
```

- [ ] **Step 3: 两个语言文件追加同一键**（PowerShell，保持 UTF-16LE+BOM+CRLF）

```powershell
$pairs = @{ 'Lang\zh_CN.ini' = '未在 AltSnap.exe 同目录找到 pake-deepseek.exe：';
            'Lang\_en_US baseline.txt' = 'pake-deepseek.exe not found next to AltSnap.exe: ' }
foreach ($p in $pairs.Keys) {
  $t = [IO.File]::ReadAllText($p, [Text.Encoding]::Unicode)
  $t += "; DeepSeek`r`nDeepSeekAppNotFound=$($pairs[$p])`r`n"
  [IO.File]::WriteAllText($p, $t, [Text.Encoding]::Unicode)
}
```

- [ ] **Step 4: `tray.c` 写入下列函数**（放在 `ShowContextMenu` 之前，带 `// ---- DeepSeek ----` 分区注释）

```c
#define DEEPSEEK_EXE        TEXT("pake-deepseek.exe")
#define DEEPSEEK_HIDDEN_ARG TEXT("--start-hidden")
#define DEEPSEEK_SECTION    TEXT("KBShortcuts")
#define DEEPSEEK_KEY        TEXT("DeepSeek")

static HWND g_deepseek_hwnd;

// 顶层窗口 + 无 owner + 有标题栏 + 进程名等于 pake-deepseek.exe。用 GetWindowProgName 取进程名，
// 不跨进程取窗口标题。命中即停。
static BOOL CALLBACK DeepSeekEnumProc(HWND hwnd, LPARAM lp) { ... }

static HWND DeepSeekFindWindow(void) { /* 清 g_deepseek_hwnd → EnumWindows(DeepSeekEnumProc, 0) → 返回它 */ }

static int DeepSeekExePath(TCHAR *path, size_t len)
{ /* GetModuleFileName(NULL) → PathRemoveFileSpecL → 追加 "\\" + DEEPSEEK_EXE
     → 返回 GetFileAttributes(path) != INVALID_FILE_ATTRIBUTES */ }

static void DeepSeekLaunch(int hidden)
{ /* DeepSeekExePath 取路径（找不到也用同一表达式算出期望路径用于提示）：
     文件不存在 → LOG("DeepSeek: %S not found", path)；hidden 为 0 时 MessageBox(g_hwnd, l10n->DeepSeekAppNotFound
                   后面接 " " 再接 path, TEXT(APP_NAMEA), MB_ICONINFORMATION|MB_OK)；然后 return
     存在 → ShellExecute(g_hwnd, TEXT("open"), path, hidden? DEEPSEEK_HIDDEN_ARG: NULL, 目录,
                        hidden? SW_HIDE: SW_SHOWNORMAL) */ }

static void DeepSeekToggle(void)
{ /* HWND h = DeepSeekFindWindow();
     !h                                → DeepSeekLaunch(0)
     IsWindowVisible(h) && !IsIconic(h) → ShowWindow(h, SW_HIDE)
     否则                               → ShowWindow(h, SW_RESTORE) + SetForegroundWindow(h) */ }

static void DeepSeekRefreshHotkey(void)
{ /* UnregisterHotKey(g_hwnd, HOTKEY_DEEPSEEK)；
     WORD hk = (WORD)GetPrivateProfileInt(DEEPSEEK_SECTION, DEEPSEEK_KEY, 0, inipath)；
     LOBYTE(hk) && HIBYTE(hk) 时 RegisterHotKey(g_hwnd, HOTKEY_DEEPSEEK, HIBYTE(hk), LOBYTE(hk))，
     失败仅 LOG("DeepSeek: RegisterHotKey(%u) failed", (unsigned)hk) */ }
```

- [ ] **Step 5: `altsnap.c` 挂接热键**

窗口过程里，在**现有** `} else if (msg == WM_HOTKEY || msg == WM_STACKLIST ...)` 分支之前插入：

```c
} else if (msg == WM_HOTKEY && wParam == HOTKEY_DEEPSEEK) {
    DeepSeekToggle();
    return 0;
}
```

- [ ] **Step 6: `altsnap.c` 三处刷新**

- `UpdateSettings()` 函数体第一行加 `DeepSeekRefreshHotkey();`（要在 `if (ENABLED())` 之外，
  这样 AltSnap 暂停时配置 Apply 也能刷新）；
- `ToggleState()` 末尾（两个分支之后）加 `DeepSeekRefreshHotkey();`；
- `tWinMain` 里 `InitTray();`（当前 614 行）与 `HookSystem();`（619 行）之后加 `DeepSeekRefreshHotkey();`。

- [ ] **Step 7: 编译**

Run: `$env:PATH = "D:\Documents\Code\AltSnap\tools\w64devkit\bin;" + $env:PATH; make -fMakefileX64 -j2`
Expected: 退出码 0；新增代码零警告（允许 `nanolibc.h` 既有警告）

- [ ] **Step 8: 静态核对**

Run: `rg -n "HOTKEY_DEEPSEEK|CMD_DEEPSEEK" hooks.h altsnap.c tray.c`
Expected: `hooks.h` 2 条定义；`altsnap.c` 1 条拦截 + 0 处转发；`tray.c` 内注册/注销各 1 处
Run: `rg -n "DeepSeek" hooks.h`
Expected: 只有 `CMD_DEEPSEEK_SETSHORTCUT`/`HOTKEY_DEEPSEEK` 两行，`ACTION_MAP` 里没有任何 `DeepSeek` 条目

- [ ] **Step 9: 提交**

```bash
git add hooks.h tray.c altsnap.c languages.h "Lang/zh_CN.ini" "Lang/_en_US baseline.txt"
git commit -m "feat: DeepSeek 全局热键（exe 侧注册，不受 AltSnap 启停影响）"
```

---

### Task 4: AltSnap — 托盘菜单项与「打开快捷键设置」

**Files:**
- Modify: `tray.c`、`altsnap.c`、`config.c`、`languages.h`、`Lang/zh_CN.ini`、`Lang/_en_US baseline.txt`、`AltSnap.dni`

**Interfaces:**
- Produces: `void DeepSeekSetShortcut(HWND hwnd)`（`tray.c`）；`g_preselect_shortcut`（`altsnap.c` 的 static 全局，被 `tray.c` 写、被 `config.c` 消费）。
- Consumes: Task 3 的 `DeepSeekRefreshHotkey`、`GetPrivateProfileString/WritePrivateProfileString`、`WM_OPENCONFIG`。

- [ ] **Step 1: `altsnap.c` 定义预选全局**（放在 `static TCHAR inipath[MAX_PATH];` 附近）

```c
// config.c 键盘页要预选的动作快捷键名；tray.c 设置后配置页激活时消费一次。
static const TCHAR *g_preselect_shortcut = NULL;
```

- [ ] **Step 2: `tray.c` 加打开设置的函数**

```c
static void DeepSeekSetShortcut(HWND hwnd)
{ /* TCHAR txt[16];
     若 GetPrivateProfileString(DEEPSEEK_SECTION, DEEPSEEK_KEY, TEXT(""), txt, ARR_SZ(txt), inipath) == 0：
         WritePrivateProfileString(DEEPSEEK_SECTION, DEEPSEEK_KEY, TEXT("836"), inipath);
         DeepSeekRefreshHotkey();
     g_preselect_shortcut = DEEPSEEK_KEY;
     SendMessage(hwnd, WM_OPENCONFIG, 2, 0);   // 2 = 键盘页 */ }
```

- [ ] **Step 3: `tray.c` 菜单加一项**

`ShowContextMenu` 里，在 `AppendMenu(menu, MF_SEPARATOR, 0, NULL); AppendMenu(menu, MF_STRING, CMD_CONFIG, ...)` 这一组**之前**：

```c
AppendMenu(menu, MF_SEPARATOR, 0, NULL);
AppendMenu(menu, MF_STRING, CMD_DEEPSEEK_SETSHORTCUT, l10n->MenuDeepSeek);
```

- [ ] **Step 4: `altsnap.c` 的 `WM_COMMAND` 加分支**（`else if (wmId == CMD_CONFIG)` 之前或之后皆可）

```c
} else if (wmId == CMD_DEEPSEEK_SETSHORTCUT) {
    DeepSeekSetShortcut(hwnd);
}
```

- [ ] **Step 5: `config.c` 支持预选**

- 把 `KeyboardPageDialogProc` 内的 `static int edit_shortcut_idx = 0;`（当前 1339 行）移到该函数**之前**的文件作用域；
- 在 `PSN_SETACTIVE` 里 `CB_SetCurSel(GetDlgItem(hwnd, IDC_SHORTCUTS_AC), edit_shortcut_idx);`
  **之前**插入：

```c
if (g_preselect_shortcut) {
    int idx = CB_FindStringExact(GetDlgItem(hwnd, IDC_SHORTCUTS_AC), -1, g_preselect_shortcut);
    if (idx >= 0) edit_shortcut_idx = idx;
    g_preselect_shortcut = NULL;
}
```

- [ ] **Step 6: `MenuDeepSeek` 文案三处**

```c
LNGVALUE(MenuDeepSeek,     TEXT("&DeepSeek"), NULL) \
```

`Lang/zh_CN.ini` 追加 `MenuDeepSeek=DeepSeek(&D)`，`Lang/_en_US baseline.txt` 追加 `MenuDeepSeek=&DeepSeek`
（PowerShell 写法同 Task 3 Step 3，一次追加）。

- [ ] **Step 7: `AltSnap.dni` 补注释**

`[KBShortcuts]` 段末尾追加（UTF-16LE，保持 CRLF）：

```
; DeepSeek= 由托盘菜单的「DeepSeek」项写入，值为十进制 VK+修饰键。
; 836 = Ctrl+Alt+D（D=68, +256 Alt, +512 Ctrl）。此键由 AltSnap.exe 注册，
; 与 AltSnap 的启用/禁用无关。
```

- [ ] **Step 8: 编译**

Run: `$env:PATH = "D:\Documents\Code\AltSnap\tools\w64devkit\bin;" + $env:PATH; make -fMakefileX64 -j2`
Expected: 退出码 0，无新增警告

- [ ] **Step 9: 静态核对**

Run: `rg -n "g_preselect_shortcut" altsnap.c tray.c config.c`
Expected: 定义 1 处（altsnap.c）、写 1 处（tray.c）、消费 1 处（config.c）
Run: `rg -n "DeepSeekAppNotFound|MenuDeepSeek" languages.h "Lang/zh_CN.ini" "Lang/_en_US baseline.txt"`
Expected: 4 个文件各命中对应键（终端对 UTF-16 文件的显示可能不完整，以命中行数为准）

- [ ] **Step 10: 提交**

```bash
git add tray.c altsnap.c config.c languages.h "Lang/zh_CN.ini" "Lang/_en_US baseline.txt" AltSnap.dni
git commit -m "feat: 托盘菜单新增 DeepSeek 项，直达快捷键设置（默认 Ctrl+Alt+D）"
```

---

### Task 5: AltSnap — 启动预加载与退出清理

**Files:**
- Modify: `tray.c`、`altsnap.c`

**Interfaces:**
- Produces: `void DeepSeekPreload(void)`、`void DeepSeekShutdown(void)`（`tray.c`）。
- Consumes: Task 3 的 `DeepSeekFindWindow`/`DeepSeekLaunch`。

- [ ] **Step 1: `tray.c` 加两个函数**

```c
// AltSnap 启动时把 pake 隐藏拉起（已存在则不重复启动）。
static void DeepSeekPreload(void)
{ /* if (DeepSeekFindWindow()) return;  DeepSeekLaunch(1); */ }

// AltSnap 退出时结束 pake：没有 AltSnap 就没有热键、也没有托盘，留着只是不可控的孤儿进程。
static void DeepSeekShutdown(void)
{ /* h = DeepSeekFindWindow(); 无则 return；
     GetWindowThreadProcessId(h, &pid)；pid 为 0 则 return；
     HANDLE p = OpenProcess(PROCESS_TERMINATE, FALSE, pid)；
     !p → LOG；否则 TerminateProcess(p, 0) 失败则 LOG，最后 CloseHandle(p) */ }
```

- [ ] **Step 2: `altsnap.c` 挂接**

- `tWinMain` 里 Task 3 加的那行 `DeepSeekRefreshHotkey();` 之后加 `DeepSeekPreload();`；
- `WM_DESTROY` 分支（当前 `AwakeShutdown(); UnhookSystem(); RemoveTray(); CollectShutdown();`）
  在 `CollectShutdown();` 之后加 `DeepSeekShutdown();`。

- [ ] **Step 3: 编译**

Run: `$env:PATH = "D:\Documents\Code\AltSnap\tools\w64devkit\bin;" + $env:PATH; make -fMakefileX64 -j2`
Expected: 退出码 0，无新增警告

- [ ] **Step 4: 静态核对**

Run: `rg -n "DeepSeekPreload|DeepSeekShutdown|DeepSeekRefreshHotkey" altsnap.c`
Expected: 每处各 1 次调用（tWinMain 里有 `DeepSeekRefreshHotkey` + `DeepSeekPreload`，WM_DESTROY 里有 `DeepSeekShutdown`）
Run: `rg -n "start-hidden" tray.c D:/Documents/Code/DeepSeek/pake-deepseek-clone/src-tauri/src/lib.rs`
Expected: 两边都在，且字符串完全相同（`--start-hidden`）

- [ ] **Step 5: 提交**

```bash
git add tray.c altsnap.c
git commit -m "feat: AltSnap 启动隐藏预加载 DeepSeek，退出时一并结束"
```

---

### Task 6: 部署与真机验收

**Files:**
- Create: `docs/superpowers/plans/2026-11-30-deepseek-hotkey-verification.md`

**Interfaces:**
- Consumes: Task 1–5 的产物（`AltSnap.exe`、`hooks.dll`、`pake-deepseek.exe`）。

- [ ] **Step 1: 准备部署目录**

把 `AltSnap.exe`、`hooks.dll` 与 `src-tauri/target/release/pake-deepseek.exe` 放到同一目录
（例如 `D:\操作系统\AltSnap-bin-x64`，沿用既有验收环境）。

- [ ] **Step 2: 建验收记录文件**，逐条跑并按实测结果填「结果 / 现象」

| # | 用例 | 期望 |
| --- | --- | --- |
| 1 | 启动 AltSnap | 托盘只有 AltSnap 图标；任务管理器有 `pake-deepseek.exe`，但无可见窗口 |
| 2 | 托盘右键 | 菜单多一项「DeepSeek(&D)」 |
| 3 | 点「DeepSeek」 | 配置框停在「键盘」页，动作下拉已选中 `DeepSeek` |
| 4 | 直接关掉配置框，按 `Ctrl+Alt+D` | 窗口唤起并置前（默认值已生效） |
| 5 | 再按两次热键 | 第三次为「收起」→「唤起」交替正确（Review Focus 3） |
| 6 | 点窗口 X，再按热键 | 隐藏 → 唤起正常（Review Focus 6） |
| 7 | 托盘「禁用」AltSnap 后按热键 | **仍然切换**（核心承诺） |
| 8 | 禁用状态下再点「DeepSeek」改组合键 | 配置框可开、改完立即可用 |
| 9 | 退出 AltSnap 再启动（pake 一直在后台） | 启动时**不弹窗**，热键仍唤起（Review Focus 2） |
| 10 | 把组合键设成别的程序已占用的组合 | AltSnap 其它热键正常，无弹窗（Review Focus 5） |
| 11 | 把 `pake-deepseek.exe` 改名后启动 AltSnap / 按热键 | 启动不弹错；按热键弹「未找到」提示（Review Focus 4） |
| 12 | 托盘退出 AltSnap | `pake-deepseek.exe` 进程随之消失 |
| 13 | 在配置页把 `DeepSeek` 的快捷键「清除」后「保存」，再按旧组合键 | 不再触发（未注册）；再点托盘「DeepSeek」并把值重新设为组合键 → 恢复可用（Review Focus 3） |

- [ ] **Step 3: 把结果写回记录文件**，任何一项未通过都记下现象与判断（不要为了「全绿」改记录）。

- [ ] **Step 4: 提交**

```bash
git add docs/superpowers/plans/2026-11-30-deepseek-hotkey-verification.md
git commit -m "docs: DeepSeek 集成真机验收记录"
```