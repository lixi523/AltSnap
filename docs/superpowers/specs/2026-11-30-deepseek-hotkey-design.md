# AltSnap 集成 DeepSeek（预加载 + 与 AltSnap 启停无关的全局热键）— 设计 v4

日期：2026-11-30
状态：待批准
范围：AltSnap 本仓库（`lixi523/deepseek` 分支）+ pake-deepseek 仓库（去托盘 + 去自带热键/自启 + 隐藏启动）。

## 1. 意图与理由

已有 Pake 打包的 DeepSeek 桌面端（`pake-deepseek.exe`，Tauri v2 + WebView2）。把它交给 AltSnap 全权管理：

- AltSnap 启动时把 pake **隐藏**拉起（后台预热 WebView2，首次唤出几乎瞬时）；
- AltSnap 托盘菜单多一项「DeepSeek」，点它进该动作的快捷键设置；
- 按热键切换窗口：可见→收起，隐藏/最小化→唤起，没进程→可见启动；
- AltSnap 退出时一并结束 pake，不留孤儿进程；
- pake 侧去掉自己的托盘图标、自带全局热键、自带开机自启；
- **AltSnap 的「启用/禁用」（暂停钩子）不影响这个热键和 DeepSeek 的功能**。

## 2. 目标与非目标

目标

- 托盘菜单新增「DeepSeek」，点击直达该动作的快捷键录制界面。
- 热键由 **AltSnap.exe 侧**注册，AltSnap 暂停（hooks.dll 卸载）后依然有效。
- 首次使用即有默认组合 `Shift+D`。
- 全程只有一个托盘图标（AltSnap 自己）；pake 常驻后台但不显示。
- pake 的旧开机自启项被清除，开机自启统一由 AltSnap 负责。

非目标

- 不做多程序 / 多路径的可配置启动器；不做浏览器兜底。
- 不把动作放进鼠标/键盘手势的动作列表。
- 不改 pake 的网页功能、`identifier`、导航/外链/缩放/下载/通知的 `invoke` 契约。

## 3. 现状（决定方案的事实）

- `[KBShortcuts]` 是全局热键表，键名即动作名，值 `VK | mod<<8`（十进制；Alt=256、Ctrl=512、Shift=1024、Win=2048）。
  `hooks.c:6688 registerAllHotkeys()` 逐条 `MapActionW`，**映射不到 `AC_NONE` 就 `continue`**（`hooks.c:6707`），
  所以「ini 里有、但不在 `ACTION_MAP` 里」的键名天然是一个不会被 hooks.dll 注册的槽位。
- hooks.dll 由 AltSnap.exe 加载，代码跑在 exe 进程里；`g_mainhwnd` 是 exe 的隐藏窗口。
  exe 与 hooks.dll 的 `RegisterHotKey(g_hwnd, id, ...)` 是同一线程同一窗口，只是 **id 命名空间不同**（hooks 用 `0xC001+idx`）。
- exe 的窗口过程把 `WM_HOTKEY` **原样转发**给 hooks.dll（`altsnap.c:428`），hooks.dll 按 `wParam-0xC001` 取动作下标
  （`hooks.c:6269`，带 assert）。exe 侧热键**必须按 id 精确拦截**。
- 暂停 AltSnap 只是 `UnhookSystem()`（卸载 hooks.dll、注销 `0xC001..` 那批 id），exe 的消息循环与窗口一直活着。
- 配置对话框第 3 页 `IDD_KBPAGE`（`config.c:131` pages[2]）已有完整录制 UI：
  `IDC_SHORTCUTS_AC` 动作下拉（内容来自 `[KBShortcuts]` 键名）、`IDC_SHORTCUTS_PICK` 录制、`IDC_SHORTCUTS_SET` 写盘。
- 配置变更的刷新点只有两处：`UpdateSettings()`（`altsnap.c:119`，配置 Apply）、`ToggleState()`（`altsnap.c:109`，
  托盘「禁用/启用」，ini 头部注释明确说这是刷新配置的既有用法）。
- exe 退出路径是 `WM_DESTROY`（`altsnap.c:405`：`AwakeShutdown(); UnhookSystem(); RemoveTray(); CollectShutdown();`）。
- pake 再启动一次会走 `tauri_plugin_single_instance` → `show_main_window()`（`lib.rs:20`）。
- pake 的自启项在 `HKCU\Software\Microsoft\Windows\CurrentVersion\Run`，值名 = `com.pake.a9a7d02`，值 = exe 全路径
  （`autostart.rs`）。
- 构建：`tools/w64devkit`（gcc 16.2）在 `D:\Documents\Code\AltSnap`，本工作区 `make -fMakefileX64 -j2` 已跑通基线。

## 4. 备选方案

| 方案 | 内容 | 取舍 |
| --- | --- | --- |
| A（选定）复用配置页 + exe 侧注册 + pake 隐藏启动参数 | 热键值存 `[KBShortcuts] DeepSeek`，录制走配置页；注册与响应在 exe 侧；pake 增加 `--start-hidden` | 一套存储、一套 UI、与 AltSnap 启停解耦、预加载无闪烁；代价是 exe 侧要自己管注册/刷新，pake 侧加一个参数 |
| B 放 hooks.dll（`AC_DEEPSEEK`） | 与上游 `RevealExe` 同款 | 最省代码，但 AltSnap 一暂停热键就死 —— 违反要求 |
| C 独立录制对话框 + 独立 ini 键 | 托盘项弹小框，值写 `[DeepSeek] Hotkey=` | 与配置页解耦，但多一套 UI/资源/翻译，用户要在两处看两套快捷键 |
| D 靠 `SW_HIDE` 实现「启动即隐藏」 | AltSnap 拉起后立刻 `ShowWindow(SW_HIDE)` | Tauri 建窗时会自己 `ShowWindow`，外部隐藏必然闪一下，且时序脆弱；否决 |

## 5. AltSnap 侧设计

### 5.1 标识符（hooks.h）

```c
#define CMD_DEEPSEEK_SETSHORTCUT (433)    // 托盘菜单项：打开该动作的快捷键设置
#define HOTKEY_DEEPSEEK          (0xC100) // exe 侧热键 id，避开 hooks 的 0xC001+idx
```

**不加** `ACTION_MAP` 条目、不加 `AC_*` 动作、不改 hooks.c —— 这是「hooks.dll 自动跳过」的前提。

### 5.2 tray.c 里的实现（约 130 行，全部 static）

```c
#define DEEPSEEK_EXE         TEXT("pake-deepseek.exe")
#define DEEPSEEK_HIDDEN_ARG  TEXT("--start-hidden")

static int  DeepSeekExePath(TCHAR *path, size_t len);  // 拼 AltSnap.exe 同目录，返回文件是否存在
static HWND DeepSeekFindWindow(void);                  // EnumWindows 找 pake 顶层窗口
static void DeepSeekLaunch(int hidden);                // ShellExecute，hidden 时带 --start-hidden + SW_HIDE
static void DeepSeekToggle(void);                      // 热键语义（见下表）
static void DeepSeekPreload(void);                     // 启动预加载：无窗口则隐藏启动
static void DeepSeekShutdown(void);                    // AltSnap 退出：结束 pake 进程
static void DeepSeekRefreshHotkey(void);                // 注册/注销/重注册
static void DeepSeekSetShortcut(HWND hwnd);            // 托盘点：默认值 + 预选 + 打开配置页
```

**找窗口**：`EnumWindows`，条件 = 无 `GW_OWNER`、有 `WS_CAPTION`、
`GetWindowProgName(hwnd, exe, ...)` 等于 `pake-deepseek.exe`（复用 `unfuck.h` 既有 helper，不跨进程取标题）。

**切换语义**：

| 状态 | 动作 |
| --- | --- |
| 找到窗口，`IsWindowVisible` 且 `!IsIconic` | `ShowWindow(SW_HIDE)` |
| 找到窗口，隐藏或最小化 | `ShowWindow(SW_RESTORE)` + `SetForegroundWindow` |
| 没找到窗口 | `DeepSeekLaunch(0)`（可见启动） |

**启动**：`GetModuleFileName(NULL)` → `PathRemoveFileSpecL` → `\pake-deepseek.exe`（与 `LoadHooksDLL()` 同款写法）。
- 预加载：`ShellExecute(NULL, "open", path, DEEPSEEK_HIDDEN_ARG, exe目录, SW_HIDE)`；
- 热键启动：`ShellExecute(NULL, "open", path, NULL, exe目录, SW_SHOWNORMAL)`；
- 热键路径下 exe 缺失时弹 `l10n->DeepSeekAppNotFound` + 完整路径；**预加载路径下缺失只 `LOG`**，不打扰启动。

**预加载**：`tWinMain` 里 `InitTray()` 之后调用。先 `DeepSeekFindWindow()`，已存在（例如 AltSnap 重启而 pake 还在）
就不重复启动。

**退出**：`WM_DESTROY` 分支加 `DeepSeekShutdown();`——找窗口 → `GetWindowThreadProcessId` →
`OpenProcess(PROCESS_TERMINATE)` → `TerminateProcess`；另把 pake 放进一个
`JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE` 的 Job 对象，AltSnap 以任何方式结束（含崩溃/被强杀）都由系统连带结束它，
不依赖权限（pake 可能由提权实例拉起）。

**托盘项**：`ShowContextMenu`（当前 `tray.c:273` 那一组之前）

```c
AppendMenu(menu, MF_SEPARATOR, 0, NULL);
AppendMenu(menu, MF_STRING, CMD_DEEPSEEK_SETSHORTCUT, l10n->MenuDeepSeek);
```

**打开设置**：ini 若无 `DeepSeek` 键则写默认值 `1092`（`VK_D` 0x44 + Shift 1024）→
`DeepSeekRefreshHotkey()`（装好即可用）→ 置 `g_preselect_shortcut = TEXT("DeepSeek")` →
`SendMessage(hwnd, WM_OPENCONFIG, 2, 0)`。

### 5.3 热键注册与刷新（altsnap.c 调用）

- 实现：`UnregisterHotKey(g_hwnd, HOTKEY_DEEPSEEK)` → 读 `GetPrivateProfileInt(TEXT("KBShortcuts"), TEXT("DeepSeek"), 0, inipath)`
  → `LOBYTE(hk) && HIBYTE(hk)` 时 `RegisterHotKey(g_hwnd, HOTKEY_DEEPSEEK, HIBYTE(hk), LOBYTE(hk))`；失败只 `LOG`。
- 三个调用点：`tWinMain`（`InitTray()` 之后，与预加载同处）、`UpdateSettings()` 开头、`ToggleState()` 末尾。

### 5.4 热键响应（altsnap.c 窗口过程）

在既有 `else if (msg == WM_HOTKEY || msg == WM_STACKLIST ...)` 分支**之前**插入：

```c
} else if (msg == WM_HOTKEY && wParam == HOTKEY_DEEPSEEK) {
    DeepSeekToggle();
    return 0;
}
```

顺序是硬约束：漏了这条，`0xC100` 会被当成动作下标 `0x0FF` 转发给 hooks.dll。

`WM_COMMAND` 加 `CMD_DEEPSEEK_SETSHORTCUT → DeepSeekSetShortcut(hwnd)`，`WM_DESTROY` 加 `DeepSeekShutdown()`。

### 5.5 config.c 预选（约 8 行）

`IDC_SHORTCUTS_AC` 内容来自 `[KBShortcuts]` 键名，「预选」= 按名字定位索引：

- `KeyboardPageDialogProc` 内的 `static int edit_shortcut_idx`（`config.c:1339`）提到文件作用域；
- 新增 `static const TCHAR *g_preselect_shortcut = NULL;`；
- `PSN_SETACTIVE` 里 `CB_SetCurSel(control, edit_shortcut_idx)` 之前：

```c
if (g_preselect_shortcut) {
    int idx = CB_FindStringExact(control, -1, g_preselect_shortcut);
    if (idx >= 0) edit_shortcut_idx = idx;
    g_preselect_shortcut = NULL;
}
```

### 5.6 文案（languages.h + Lang/zh_CN.ini）

| 键 | en | zh-CN |
| --- | --- | --- |
| `MenuDeepSeek` | `&DeepSeek` | `DeepSeek(&D)` |
| `DeepSeekAppNotFound` | `pake-deepseek.exe not found next to AltSnap.exe: ` | `未在 AltSnap.exe 同目录找到 pake-deepseek.exe：` |

### 5.7 AltSnap.dni

`[KBShortcuts]` 段补 3 行注释：`DeepSeek=` 由托盘菜单「DeepSeek」写入（十进制 VK+修饰键），
`1092` = Shift+D。只加注释，不给默认键值。

## 6. pake-deepseek 侧设计

### 6.1 配置

`pake.json`：`system_tray.windows = false`（macos/linux 一并 false）。
`hide_on_close` **保持 `true`**：点 X = 隐藏（保留登录态），由 AltSnap 热键唤回。

### 6.2 新增：隐藏启动参数

- `lib.rs`：`let hidden = std::env::args().any(|a| a == "--start-hidden");`
  → `WebviewWindowBuilder ... .visible(!hidden)`。
- 单实例回调改为：`if !args.iter().any(|a| a == "--start-hidden") { show_main_window(app); }`。
  否则「AltSnap 重启时再次预加载」会把已经常驻隐藏的窗口强行弹出来。

### 6.3 删除 / 迁移清单

| 文件 | 处理 |
| --- | --- |
| `src-tauri/src/tray.rs` | 删除（托盘构建、菜单、左键显示） |
| `src-tauri/src/shortcut.rs` | 删除（HKCU 读写、校验、注册） |
| `src-tauri/src/autostart.rs` | **保留一个 `remove_legacy()`**（只做删除 Run 值），其余（`is_autostart`/`set_autostart`/`build_autostart_value`）删除 |
| `src-tauri/src/lib.rs` | 去掉 global-shortcut 插件及其 handler、`setup` 里的 `load_shortcut/apply`、`setup_tray`、`toggle_main_window`、`decide_window_action`、`WindowAction`、对应 `pub mod`；`setup` 里调用一次 `autostart::remove_legacy(identifier)` |
| `src-tauri/src/commands.rs` | 删除 `get_activation_shortcut` / `set_activation_shortcut` |
| `lib.rs` 的 `generate_handler!`、`build.rs`、`capabilities/default.json` | 去掉这两条命令 |
| `src-tauri/permissions/autogenerated/{get,set}_activation_shortcut.toml` | 删除 |
| `src-tauri/tests/{tray,window,shortcut,autostart}_test.rs` | 删除（被测代码已不存在） |
| `src/inject/pake-inject.js` | 删除 `__PAKE_OPEN_SHORTCUT_PANEL__` 面板及其样式/录制逻辑 |
| `src-tauri/Cargo.toml` | 去掉 `tauri-plugin-global-shortcut`；`winreg` 保留（`autostart.rs` 的迁移函数还要用） |

### 6.4 保留不动

`identifier`（`com.pake.a9a7d02`）、内嵌 `pake.json` 的其余字段、导航/外链/缩放/下载/通知的 `invoke` 契约、
图标、单实例插件必须第一个注册、`events::should_hide_on_close`（`hide_on_close` 仍为 true）。

## 7. 已定决策

| 议题 | 决定 |
| --- | --- |
| 快捷键入口 | 复用配置对话框键盘页并预选 `DeepSeek` 行 |
| 热键语义 | 切换：可见→收起，隐藏/最小化→唤起，无进程→可见启动 |
| 程序路径 | 固定在 `AltSnap.exe` 同目录的 `pake-deepseek.exe`，不提供 ini 覆盖项 |
| 托盘项形态 | 单项「DeepSeek」，点击进快捷键设置；不新增第二个托盘图标 |
| 关闭行为 | `hide_on_close` 保持 `true`（关=隐藏，热键唤回） |
| pake 清理深度 | 彻底删除托盘/自带热键/自启开关及其命令、权限、注入面板、单测（仅保留自启项清理函数） |
| 初始热键 | 默认 `Shift+D`（ini 值 `1092`），首次点托盘项时写入 |
| 启动与退出 | AltSnap 启动 → 隐藏预加载 pake；AltSnap 退出 → 结束 pake 进程 |
| 开机自启 | pake 自启项删除（并在其启动时清理旧值）；要开机启动请用 AltSnap 自带的自启选项 |

## 8. 影响面

AltSnap：`hooks.h`（2 个常量）、`tray.c`（约 130 行）、`altsnap.c`（`WM_HOTKEY` 拦截 + `WM_COMMAND` + `WM_DESTROY` +
`tWinMain` 两行 + `UpdateSettings`/`ToggleState` 各一行）、`config.c`（预选 8 行）、`languages.h`（2 条）、
`Lang/zh_CN.ini`（2 条）、`AltSnap.dni`（注释）。
不新增 .c 文件（不动 8 个 Makefile），不加对话框模板。

pake：见 §6.2/§6.3，净减约 300 行。

## 9. 验证

机械（本环境可做）

1. AltSnap：`$env:PATH="D:\Documents\Code\AltSnap\tools\w64devkit\bin;"+$env:PATH; make -fMakefileX64 -j2` → `exit=0`，无新增警告。
2. pake：`export PATH="$HOME/.cargo/bin:$PATH"; cargo test`（删掉的 4 个测试文件之外全绿）+ `cargo build --release`。
3. `rg` 核对：`HOTKEY_DEEPSEEK` 不与 `0xC001..0xC040` 冲突；`DeepSeek` 未进 `ACTION_MAP`；
   `languages.h` 与 `Lang/zh_CN.ini` 键一致；被删命令在 `build.rs`/capabilities/`pake-inject.js` 中无残留；
   `--start-hidden` 在 pake 的 `lib.rs` 与 AltSnap 的 `tray.c` 里字符串一致。

真机（需用户执行）

4. 把 `pake-deepseek.exe` 放到构建出的 `AltSnap.exe` 同目录，启动 AltSnap：
   pake 进程存在、**无窗口显示、无 pake 托盘图标**。
5. 托盘右键 →「DeepSeek」→ 配置框停在键盘页且已选中 `DeepSeek`；不录制直接关对话框，按 `Shift+D` 应能用。
6. 连按三次热键：唤起 → 收起 → 唤起（预加载后第一次应该是「唤起」而非「启动」）。
7. 托盘点「禁用」AltSnap 后再按热键：仍然切换（核心验收点）；禁用状态下改组合键也立即可用。
8. 点窗口 X → 隐藏，热键可唤回。
9. 重启 AltSnap（pake 保持在后台）：**不得出现窗口被弹出的现象**（验证单实例回调的 `--start-hidden` 判断）。
10. 从托盘退出 AltSnap → pake 进程随之消失。
11. 把 exe 改名后：启动 AltSnap 不弹任何错误；按热键弹「未找到」提示。

## 10. 已知限制

1. **AltSnap.exe 退出后热键消失**，且 pake 会被一起结束 —— 这是「统一入口」的自洽代价。
2. **结束方式是硬杀**（`TerminateProcess` + Job 兜底）：WebView2/Chromium 对非正常退出有容忍，但用户数据目录是否绝对无损未验证。
   非 AltSnap 启动的 pake（用户手动运行）不在 Job 里，只能靠 `OpenProcess`；权限不一致时会留下孤儿进程。
3. **组合键被别的程序占用**时 `RegisterHotKey` 失败只写日志，界面无提示（既有风格）。
4. **外部 `SW_HIDE` 与 pake 内部状态不同步**：pake 自己的 `is_visible()` 在外部隐藏后可能仍为真 —— 它自己的热键已删除，
   影响面消失；`Resized`→「最小化即隐藏」逻辑保留，需实测确认不被干扰。
5. **默认热键 `Shift+D` 会全局吞键**：`RegisterHotKey` 注册的组合在系统范围内被吃掉，所以注册期间任何程序都无法用 Shift+D 输入大写 D。
   这是用户明确接受的取舍（配置页里可以随时改），不要当作缺陷去“修”。
6. **只验证 x64**：32 位 / ARM64 Makefile 未验证（与既有记录一致）。
6. **部署约定**：`pake-deepseek.exe` 必须与 `AltSnap.exe` 同目录。
7. **手动启动的 pake 也会被 AltSnap 退出带走**：AltSnap 无法区分是谁启动的，这是「统一管理」的直接结果。