# DeepSeek 集成 — 真机验收记录

**状态：** 代码已完成（AltSnap Task 3–5、pake Task 1–2），编译、静态核对与部分真机验收已通过。
2026-12-01 用户真机确认：**托盘菜单项、录制面板、禁用态热键、改组合键立即可用、重启不弹窗**（下表 #2、#3、#7、#8、#9）。
同日用户报 **#6「点 X 后未隐藏」失败** → 已定位根因并在 pake 侧修复（见下），修后自动化复验通过。
其余条目仍需人工执行。

日期：2026-11-30
Spec：`docs/superpowers/specs/2026-11-30-deepseek-hotkey-design.md`（v4）
Plan：`docs/superpowers/plans/2026-11-30-deepseek-hotkey-integration.md`

## 环境

| 项 | 值 |
| --- | --- |
| AltSnap 构建 | `make -fMakefileX64 -j2`（`tools/w64devkit`，gcc 16.2），产物 x86-64 |
| pake 构建 | `cargo build --release`（Rust 1.100.1），产物 `src-tauri/target/release/pake-deepseek.exe` |
| 部署 | `AltSnap.exe`、`hooks.dll`、`pake-deepseek.exe` 三者同目录 |
| 变态 | `[KBShortcuts] DeepSeek=` 默认 `1092`（Shift+D），首次点托盘项时写入 |

## 机械验证（已完成）

| 检查 | 结果 |
| --- | --- |
| `make -fMakefileX64 -j2` | exit=0，零新增警告 |
| `cargo test` | 10 passed / 0 failed（5 个套件） |
| `cargo build --release` | 通过，产物 14.7 MB |
| `DeepSeek` 未进 `ACTION_MAP` | ✅ `hooks.h` 只有 2 个常量，无动作条目 |
| `--start-hidden` 两仓库一致 | ✅ `tray.c` 与 `src-tauri/src/lib.rs` 同为 `--start-hidden` |
| 删除项无残留引用 | ✅ `rg activation_shortcut\|__PAKE_OPEN_SHORTCUT_PANEL__\|toggle_main_window\|...` 无输出 |
| release 构建产物含新代码 | ✅ `release/AltSnap.exe` 含 `pake-deepseek.exe` 与 `start-hidden` 串；`release/hooks.dll` 不含 `DeepSeek`（hooks 侧未参与） |
| `--start-hidden` 实测生效 | ✅ 启动 `release\pake-deepseek.exe --start-hidden`：主窗口 `cls=Tauri Window, visible=False`（进程正常起来，无托盘不崩） |
| 启动即隐藏预加载（实测） | ✅ 启动 `release\AltSnap.exe` 后 `pake-deepseek.exe` 自动出现，主窗口 `visible=False` |
| 随 AltSnap 结束（实测） | ✅ **强杀** AltSnap（比正常退出更严苛）后 pake 进程随之消失 → `JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE` 生效 |
| 点 X 收起（#6 回归） | ✅ 修复后自动化复验：`--start-hidden` 启动 → 外部 `SW_RESTORE` 唤起 → `SC_CLOSE` → 窗口隐藏且进程存活，连续两轮成立 |
| 关闭拦截的极短竞态（非缺陷） | ✅ 窗口刚创建、`on_window_event` 尚未注册（<~200ms）时投递 `SC_CLOSE` 不会被拦截，进程直接退出；延时 ≥1s 后同样操作即正常隐藏。真人点击无法落入该窗口期，但**自动化脚本若一口气跑「启动 + 点 X」会误判成缺陷** |
| 窗口枚举不会误判 | ✅ pake 进程内 `<identifier>-sic`（单实例通信窗）与 `Tao Thread Event Target` 均无 `WS_CAPTION`，主窗口有；IME 窗有 owner。`DeepSeekEnumProc` 只会命中主窗口 |

## 待人工执行（13 条）

| # | 用例 | 期望 | 结果 |
| --- | --- | --- | --- |
| 1 | 启动 AltSnap | 托盘只有 AltSnap 图标；任务管理器有 `pake-deepseek.exe`，但无可见窗口 | ✅ 进程与「无可见窗口」已自动核验；托盘图标需肉眼确认 |
| 2 | 托盘右键 | 菜单多一项「DeepSeek(&D)」 | ✅ 真机验证（用户，2026-12-01） |
| 3 | 点「DeepSeek」 | 配置框停在「键盘」页，动作下拉已选中 `DeepSeek` | ✅ 真机验证（用户，2026-12-01） |
| 4 | 直接关掉配置框，按 `Shift+D` | 窗口唤起并置前（默认值已生效） | |
| 5 | 再按两次热键 | 「收起」→「唤起」交替正确 | |
| 6 | 点窗口 X，再按热键 | 隐藏 → 唤起正常 | ⚠️ 首次失败（点 X 未隐藏），已修；修复后自动化复验两轮通过 |
| 7 | 托盘「禁用」AltSnap 后按热键 | **仍然切换**（核心承诺） | ✅ 真机验证（用户，2026-12-01） |
| 8 | 禁用状态下再点「DeepSeek」改组合键 | 配置框可开、改完立即可用 | ✅ 真机验证（用户，2026-12-01） |
| 9 | 退出 AltSnap 再启动（pake 一直在后台） | 启动时**不弹窗**，热键仍唤起 | ✅ 真机验证（用户，2026-12-01） |
| 10 | 把组合键设成别的程序已占用的组合 | AltSnap 其它热键正常，无弹窗 | |
| 11 | 把 `pake-deepseek.exe` 改名后启动 AltSnap / 按热键 | 启动不弹错；按热键弹「未找到」提示 | |
| 12 | 托盘退出 AltSnap | `pake-deepseek.exe` 进程随之消失 | ✅ 已自动核验（用强杀代替托盘退出，条件更严苛） |
| 13 | 配置页把 `DeepSeek` 快捷键「清除」后「保存」，再按旧组合键 | 不再触发；再点托盘「DeepSeek」重新设置后恢复 | |

## 已修缺陷：#6 点 X 后未隐藏

**根因（临时探针实测，非推测）**：`hide_on_close` 逻辑本身正常（`prevent_close()` + `hide()` 都被调用），但 **tao 缓存了窗口可见性**——
窗口以 `visible(false)` 创建、被 AltSnap 从外部 `ShowWindow(SW_RESTORE)` 显示，tao 观察不到，仍认为「已隐藏」，
于是 `hide()` 判定无事可做而跳过，窗口留在屏幕上。

**修法**：pake 的 `lib.rs` 关闭处理先 `show()` 再 `hide()`，把 tao 状态同步回 visible 再隐藏（此时窗口本已可见，不会闪）。
该修复在 pake 仓库提交 `a368682`，**必须使用重新构建的 `pake-deepseek.exe`**（`release\` 里的已更新，sha256 前 16 位 `D523E4403B237B26`）。

## 已知限制（来自 spec §10）

1. AltSnap.exe 退出后热键消失，且 pake 会被一起结束。
2. `TerminateProcess` 是硬杀，WebView2 用户数据目录是否绝对无损未验证。
3. 组合键被占用时 `RegisterHotKey` 失败只写日志，界面无提示。
4. 外部 `SW_HIDE` 与 pake 内部 `is_visible()` 可能不同步（其自带热键已删除，影响面消失）。
5. 仅验证 x64；32 位 / ARM64 Makefile 未验证。
6. `pake-deepseek.exe` 必须与 `AltSnap.exe` 同目录。
7. 手动启动的 pake 也会被 AltSnap 退出带走。
