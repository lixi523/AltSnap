/* * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * *
 * Copyright (C) 2015    Stefan Sundin                                   *
 * This program is free software: you can redistribute it and/or modify  *
 * it under the terms of the GNU General Public License as published by  *
 * the Free Software Foundation, either version 3 or later.              *
 * Modified By Raymond Gillibert in 2020                                 *
 * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * */

#ifndef NIF_INFO
#define NIF_INFO 0x00000010
#endif

static struct { // NOTIFYICONDATA for NT4
    DWORD cbSize;
    HWND hWnd;
    UINT uID;
    UINT uFlags;
    UINT uCallbackMessage;
    HICON hIcon;
    TCHAR szTip[64];
} tray;

static unsigned char tray_added = 0;
static unsigned char tray_hidden = 0;
static unsigned char UseZones = 0;
static int LayoutNumber = 0;
static int MaxLayouts = 0;

enum { ICONS_COUNT = 3};
static const TCHAR *tray_iconstr[] = {
    TEXT("TRAY_OFF"),
    TEXT("TRAY_ON"),
    TEXT("TRAY_SUS")
};
static const TCHAR *tray_tooltipstr[] = {
    TEXT(APP_NAMEA)TEXT(" (Off)"),
    TEXT(APP_NAMEA)TEXT(" (On)"),
    TEXT(APP_NAMEA)TEXT("..."),
};
static HICON g_icons[ICONS_COUNT];

static void LoadAllIcons(void)
{
    TCHAR theme[MAX_PATH]; // Get theme name
    int ret = GetPrivateProfileString(TEXT("General"), TEXT("Theme"), TEXT(""), theme, ARR_SZ(theme), inipath);
    if (ret && theme[1]) {
        TCHAR path[MAX_PATH];
        DWORD mod = GetModuleFileName(NULL, path, ARR_SZ(path));
        if (mod) {
            PathRemoveFileSpecL(path);
            sb_t sb = { path, lstrlen(path), ARR_SZ(path) };
            SbAppendStr(&sb, TEXT("\\Themes\\")); // Themes subfolder
            SbAppendStr(&sb, theme); // Theme name
            SbAppendStr(&sb, TEXT("\\"));
            size_t base_path_len = sb.len;
            if (base_path_len < MAX_PATH-13) { // strlen("TRAY_OFF.ICO")==12
                for(size_t i=0; i<3; i++) {
                    sb.len = base_path_len;
                    SbAppendStr(&sb, tray_iconstr[i]);
                    SbAppendStr(&sb, TEXT(".ico"));
                    HICON tmp = (HICON)LoadImage(g_hinst, path, IMAGE_ICON,0,0, LR_LOADFROMFILE|LR_DEFAULTSIZE|LR_LOADTRANSPARENT);
                    g_icons[i] = tmp? tmp: LoadIcon(g_hinst, MAKEINTRESOURCE( TRAY_OFF+i ));
                    //MessageBox(NULL, path, NULL, 0);
                }
                return;
            }
        }
    }
    // Fallback to internal icons.
    for (size_t i = 0; i < ICONS_COUNT; i++)
        g_icons[i] = LoadIcon(g_hinst, MAKEINTRESOURCE( TRAY_OFF+i ));
}

/////////////////////////////////////////////////////////////////////////////
static int InitTray(void)
{
    ScrollLockState = GetPrivateProfileInt(TEXT("Input"), TEXT("ScrollLockState"), 0, inipath);
    LayoutNumber    = (int)GetPrivateProfileInt(TEXT("Zones"), TEXT("LayoutNumber"), 0, inipath);
    MaxLayouts      = (int)GetPrivateProfileInt(TEXT("Zones"), TEXT("MaxLayouts"), 0, inipath);
    MaxLayouts = CLAMP(0, MaxLayouts, 10);
    LayoutNumber = CLAMP(0, LayoutNumber, max(0,MaxLayouts-1));

    LoadAllIcons();

    // Create icondata
    tray.cbSize = sizeof(tray);
    tray.hWnd = g_hwnd;
    tray.uID = 0;
    tray.uFlags = NIF_MESSAGE|NIF_ICON|NIF_TIP;
    tray.uCallbackMessage = WM_TRAY;

    // Register TaskbarCreated so we can re-add the tray icon if (when) explorer.exe crashes
    WM_TASKBARCREATED = RegisterWindowMessage(TEXT("TaskbarCreated"));
    LOG("Register TaskbarCreated message: %X", WM_TASKBARCREATED);

    return 0;
}
/////////////////////////////////////////////////////////////////////////////
static int UpdateTray(void)
{
    int Index = !!ENABLED();
    if (Index) {
        Index += (ScrollLockState&1)
               && !( !(GetKeyState(VK_SCROLL)&1) ^ !(ScrollLockState&2) );
        if (GetProp(g_hwnd, APP_ASONOFF))
            Index=2;
    }
    // Load info tool tip and tray icon
    lstrcpy_s(tray.szTip, ARR_SZ(tray.szTip), tray_tooltipstr[Index]);
    tray.hIcon = g_icons[Index];

    // Only add or modify if not hidden or if balloon will be displayed
    if (!tray_hidden || tray.uFlags&NIF_INFO) {
        // Try a few times, sleep 100 ms between each attempt
        int i=1;
        LOG("Updating tray icon");
        while (!Shell_NotifyIcon(tray_added? NIM_MODIFY: NIM_ADD, (PNOTIFYICONDATA)&tray) ) {
            LOG("Failed in try No. %d", i);

            // Maybe we just tried to add an already existing tray.
            // Happens after DPI change under Win 10 (TaskbarCreated) msg.
            if (!tray_added && Shell_NotifyIcon(NIM_MODIFY, (PNOTIFYICONDATA)&tray)) {
                LOG("Updated tray icon");
                tray_added = 1;
                return 0;
            }

            if (i > 2) {
                LOG("Failed all atempts!!");
                return 1;
            }
            Sleep(100);
            i++;
        }
        LOG("Sucess at try %d", i);
        // Success
        tray_added = 1;
    }
    return 0;
}
/////////////////////////////////////////////////////////////////////////////
static int RemoveTray(void)
{
    LOG("RemoveTray() tray_added=%d", (int)tray_added);
    if (!tray_added)
        return 1;

    if (!Shell_NotifyIcon(NIM_DELETE, (PNOTIFYICONDATA)&tray))
        return 1;

    // Success
    tray_added = 0;
    return 0;
}

/////////////////////////////////////////////////////////////////////////////
// Zones functions
static void WriteCurrentLayoutNumber(void)
{
    if (MaxLayouts) {
        TCHAR txt[UINT_DIGITS+1];
        WritePrivateProfileString(TEXT("Zones"), TEXT("LayoutNumber"), Uint2lStr(txt, LayoutNumber), inipath);
    }
}
static TCHAR *RectToStr(const RECT *rc, TCHAR rectstr[AT_LEAST INT_DIGITS*4+4+1])
{
    TCHAR txt[INT_DIGITS+1];
    const long *RC = (const long *)rc;
    rectstr[0] = '\0';
    for (size_t i = 0; i < 4; i++) {
        lstrcat_s(rectstr, 64, Int2lStr(txt, (int)RC[i]));
        lstrcat_s(rectstr, 64, TEXT(","));
    }
    return rectstr;
}
// Save a rect as a string in a Zone<num> entry in the inifile
static void SaveZone(const RECT *rc, unsigned num)
{
    TCHAR txt[64], name[32];
    WritePrivateProfileString(TEXT("Zones"), ZidxToZonestr(LayoutNumber, num, name), RectToStr(rc, txt), inipath);
}
static void ClearAllZones(void)
{
    int i;
    TCHAR txt[128], name[32];
    for (i = 0; i < 2048; i++) {
        ZidxToZonestr(LayoutNumber, i, name);
        if (GetPrivateProfileString(TEXT("Zones"), name, TEXT(""), txt, ARR_SZ(txt), inipath)) {
            WritePrivateProfileString(TEXT("Zones"), name, TEXT(""), inipath);
        }
    }
}
// Call with lParam = 1 to reset NZones
BOOL CALLBACK SaveTestWindow(HWND hwnd, LPARAM lParam)
{
    static unsigned NZones;
    if (lParam) { // Reset number of Zones
        NZones = 0;
        return FALSE;
    }

    TCHAR classn[256];
    RECT rc;
    if (IsWindowVisible(hwnd)
    && GetClassName(hwnd, classn, ARR_SZ(classn))
    && !lstrcmp(classn, TEXT(APP_NAMEA) TEXT("-Test"))
    && GetWindowRectL(hwnd, &rc)) {
        SaveZone(&rc, NZones++);
        PostMessage(hwnd, WM_CLOSE, 0, 0);
    }
    return TRUE;
}

static void SaveCurrentLayout(void)
{
    ClearAllZones();
    SaveTestWindow(NULL, 1);
    EnumThreadWindows(GetCurrentThreadId(), SaveTestWindow, 0);
}

BOOL CALLBACK CloseTestWindowCB(HWND hwnd, LPARAM lParam)
{
    TCHAR classn[256];
    if (GetClassName(hwnd, classn, ARR_SZ(classn))
    && !lstrcmp(classn, TEXT(APP_NAMEA) TEXT("-Test")) ) {
        PostMessage(hwnd, WM_CLOSE, 0, 0);
    }
    return TRUE;
}

static void CloseAllTestWindows(void)
{
    EnumThreadWindows(GetCurrentThreadId(), CloseTestWindowCB, 0);
}

static void catFullLayoutName(sb_t *sb, int laynum)
{
    SbAppendStr(sb, l10n->MenuSnapLayout);
    SbAppendUint(sb, laynum + 1);
    if (G_HooksWinPorc) {
        DWORD rez =0;
        if ((rez = G_HooksWinPorc(g_hwnd, WM_GETLAYOUTREZ, laynum, 0))) {
            // Add (width:height) to label the layout.
            SbAppendStr(sb, TEXT("  ("));
            SbAppendUint(sb, LOWORD(rez));
            SbAppendStr(sb, TEXT(":"));
            SbAppendUint(sb, HIWORD(rez));
            SbAppendStr(sb, TEXT(")"));
        } else {
            SbAppendStr(sb, TEXT("  "));
            SbAppendStr(sb, l10n->MenuEmptyZone); // (empty)
        }
    } else {
        SbAppendStr(sb, TEXT("  (...)"));
    }
}

/////////////////////////////////////////////////////////////////////////////
// DeepSeek integration: `pake-deepseek.exe` is expected next to AltSnap.exe.
//
// The global hotkey is registered by the exe side (NOT by hooks.dll) so that it
// keeps working while AltSnap is disabled/suspended: pausing AltSnap unloads
// hooks.dll and unregisters all of its 0xC001+idx hotkeys, while this one keeps
// its own id (HOTKEY_DEEPSEEK) registered. The value is stored in the usual
// [KBShortcuts] section under the name "DeepSeek"; hooks.dll ignores that name
// because it is not in ACTION_MAP, so the two never fight over the same combo.
#define DEEPSEEK_EXE        TEXT("pake-deepseek.exe")
#define DEEPSEEK_HIDDEN_ARG TEXT("--start-hidden")
#define DEEPSEEK_SECTION    TEXT("KBShortcuts")
#define DEEPSEEK_KEY        TEXT("DeepSeek")
// 1092 = VK_D(0x44) + Shift(1024)，即 Shift+D。
// 注意：全局热键会吞键，注册后任何程序里按 Shift+D 都不会再输入大写 D。
// 这是用户明确接受的取舍，不要“修”成 Ctrl+Alt+D 或别的组合。
#define DEEPSEEK_DEFAULT_HK 1092 /* VK_D(0x44) + Shift(1024) */

static HWND g_deepseek_hwnd;
// AltSnap 退出时需要连带结束 pake，但不能依赖权限（pake 可能由提权实例拉起，
// 非提权的 OpenProcess 会失败）。把这个子进程放进一个 KILL_ON_JOB_CLOSE 的 Job：
// AltSnap 以任何方式结束（正常退出 / 崩溃 / 被强杀）句柄消失，系统就杀掉成员。
static HANDLE g_deepseek_job;

// Top level window, no owner, has a caption, and belongs to pake-deepseek.exe.
// GetWindowProgName reads the exe name of the window's process, so we never
// send a cross-process message on this path.
static BOOL CALLBACK DeepSeekEnumProc(HWND hwnd, LPARAM lParam)
{
    TCHAR exe[MAX_PATH];
    (void)lParam;
    if (GetAncestor(hwnd, GA_ROOT) != hwnd)
        return TRUE;
    if (GetWindow(hwnd, GW_OWNER))
        return TRUE;
    if (!(GetWindowLongPtr(hwnd, GWL_STYLE) & WS_CAPTION))
        return TRUE;
    if (!GetWindowProgName(hwnd, exe, ARR_SZ(exe)))
        return TRUE;
    if (lstrcmpi(exe, DEEPSEEK_EXE))
        return TRUE;
    g_deepseek_hwnd = hwnd;
    return FALSE;
}

static HWND DeepSeekFindWindow(void)
{
    g_deepseek_hwnd = NULL;
    EnumWindows(DeepSeekEnumProc, 0);
    return g_deepseek_hwnd;
}

// Expected path of pake-deepseek.exe: AltSnap.exe's directory + file name.
// Returns 0 when the file is not there, but `path` still holds the expected
// location so the caller can tell the user where it looked.
static int DeepSeekExePath(TCHAR *path, size_t len)
{
    DWORD ret = GetModuleFileName(NULL, path, (DWORD)len);
    if (!ret || ret >= len)
        return 0;
    PathRemoveFileSpecL(path);
    lstrcat_s(path, len, TEXT("\\"));
    lstrcat_s(path, len, DEEPSEEK_EXE);
    return GetFileAttributes(path) != INVALID_FILE_ATTRIBUTES;
}

static void DeepSeekJobInit(void)
{
    JOBOBJECT_EXTENDED_LIMIT_INFORMATION li;
    if (g_deepseek_job)
        return;
    g_deepseek_job = CreateJobObject(NULL, NULL);
    if (!g_deepseek_job) {
        LOG("DeepSeek: CreateJobObject failed");
        return;
    }
    mem00(&li, sizeof(li));
    li.BasicLimitInformation.LimitFlags = JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE;
    if (!SetInformationJobObject(g_deepseek_job, JobObjectExtendedLimitInformation, &li, sizeof(li))) {
        LOG("DeepSeek: SetInformationJobObject failed");
        CloseHandle(g_deepseek_job);
        g_deepseek_job = NULL;
    }
}

// hidden != 0: background preload (--start-hidden + SW_HIDE, silent on error).
// hidden == 0: the user pressed the hotkey, so a missing exe is worth a message.
static void DeepSeekLaunch(int hidden)
{
    TCHAR path[MAX_PATH], dir[MAX_PATH], msg[MAX_PATH+160];
    SHELLEXECUTEINFO sei;
    if (!DeepSeekExePath(path, ARR_SZ(path))) {
        LOG("DeepSeek: pake-deepseek.exe not found");
        if (hidden) // do not bother the user while preloading at startup
            return;
        lstrcpy_s(msg, ARR_SZ(msg), l10n->DeepSeekAppNotFound);
        lstrcat_s(msg, ARR_SZ(msg), TEXT(" "));
        lstrcat_s(msg, ARR_SZ(msg), path);
        MessageBox(g_hwnd, msg, TEXT(APP_NAMEA), MB_ICONINFORMATION|MB_OK);
        return;
    }
    lstrcpy_s(dir, ARR_SZ(dir), path);
    PathRemoveFileSpecL(dir);
    LOG("DeepSeek: launching");
    mem00(&sei, sizeof(sei));
    sei.cbSize = sizeof(sei);
    sei.fMask = SEE_MASK_NOCLOSEPROCESS | SEE_MASK_FLAG_NO_UI;
    sei.hwnd = g_hwnd;
    sei.lpVerb = TEXT("open");
    sei.lpFile = path;
    sei.lpParameters = hidden? DEEPSEEK_HIDDEN_ARG: NULL;
    sei.lpDirectory = dir;
    sei.nShow = hidden? SW_HIDE: SW_SHOWNORMAL;
    if (!ShellExecuteEx(&sei)) {
        LOG("DeepSeek: ShellExecuteEx failed");
        return;
    }
    if (sei.hProcess) {
        DeepSeekJobInit();
        if (g_deepseek_job
        && !AssignProcessToJobObject(g_deepseek_job, sei.hProcess))
            LOG("DeepSeek: AssignProcessToJobObject failed");
        CloseHandle(sei.hProcess);
    }
}

// Toggle semantics: a shown window is folded away, anything else is summoned.
// A missing process is launched visibly.
static void DeepSeekToggle(void)
{
    HWND hwnd = DeepSeekFindWindow();
    if (!hwnd) {
        DeepSeekLaunch(0);
        return;
    }
    if (IsWindowVisible(hwnd) && !IsIconic(hwnd)) {
        LOG("DeepSeek: hiding window");
        ShowWindow(hwnd, SW_HIDE);
    } else {
        LOG("DeepSeek: showing window");
        ShowWindow(hwnd, SW_RESTORE);
        SetForegroundWindow(hwnd);
    }
}

// (Re)register the exe-side hotkey from [KBShortcuts] DeepSeek. Called at
// startup, on settings apply, and on AltSnap enable/disable so the ini can be
// refreshed the documented way. An unset value (0) simply leaves it
// unregistered; failures are logged because hotkey ownership cannot be probed.
static void DeepSeekRefreshHotkey(void)
{
    WORD hk;
    UnregisterHotKey(g_hwnd, HOTKEY_DEEPSEEK);
    hk = (WORD)GetPrivateProfileInt(DEEPSEEK_SECTION, DEEPSEEK_KEY, 0, inipath);
    if (!LOBYTE(hk) || !HIBYTE(hk)) // both a vk and a modifier are required
        return;
    if (!RegisterHotKey(g_hwnd, HOTKEY_DEEPSEEK, HIBYTE(hk), LOBYTE(hk)))
        LOG("DeepSeek: RegisterHotKey failed");
}

// AltSnap starts pake hidden so the first hotkey press does not wait for the
// webview to load. If it is already running (e.g. AltSnap was restarted), leave
// it alone: launching again would only reach its single-instance handler.
static void DeepSeekPreload(void)
{
    if (DeepSeekFindWindow())
        return;
    DeepSeekLaunch(1);
}

// AltSnap is going away, and with it the hotkey: a hidden pake process would be
// unreachable afterwards (no tray icon, no title bar). End it so nothing is
// left behind.
static void DeepSeekShutdown(void)
{
    HWND hwnd = DeepSeekFindWindow();
    DWORD pid = 0;
    HANDLE proc;
    if (hwnd) {
        GetWindowThreadProcessId(hwnd, &pid);
        if (pid) {
            proc = OpenProcess(PROCESS_TERMINATE, FALSE, pid);
            if (proc) {
                if (!TerminateProcess(proc, 0))
                    LOG("DeepSeek: TerminateProcess failed");
                CloseHandle(proc);
            } else {
                // 典型原因是权限不一致（pake 由提权实例拉起）：交给下面的 job 兜底。
                LOG("DeepSeek: OpenProcess failed");
            }
        }
    }
    // 关掉 job 句柄，成员进程即被系统终止（含 AltSnap 崩溃 / 被强杀的情形）。
    if (g_deepseek_job) {
        CloseHandle(g_deepseek_job);
        g_deepseek_job = NULL;
    }
}

// Tray entry: jump straight to this action's shortcut row in the config
// dialog's Keyboard page. The ini key is created (with the Ctrl+Alt+D default)
// when it is still missing, so the hotkey is usable without recording anything.
static void DeepSeekSetShortcut(HWND hwnd)
{
    TCHAR txt[16];
    if (!GetPrivateProfileString(DEEPSEEK_SECTION, DEEPSEEK_KEY, TEXT(""), txt, ARR_SZ(txt), inipath)) {
        WritePrivateProfileString(DEEPSEEK_SECTION, DEEPSEEK_KEY, Uint2lStr(txt, DEEPSEEK_DEFAULT_HK), inipath);
        DeepSeekRefreshHotkey();
    }
    g_preselect_shortcut = DEEPSEEK_KEY;
    SendMessage(hwnd, WM_OPENCONFIG, 2, 0); // 2 = Keyboard page (IDD_KBPAGE)
}

/////////////////////////////////////////////////////////////////////////////
static void ShowContextMenu(HWND hwnd)
{
    POINT pt;
    GetCursorPos(&pt);
    HMENU menu = CreatePopupMenu();

    AppendMenu(menu, MF_STRING, CMD_TOGGLE, (ENABLED()?l10n->MenuDisable:l10n->MenuEnable));
    AppendMenu(menu, MF_STRING, CMD_AWAKE_TOGGLE, (AwakeEnabled()? l10n->AwakeMenuDisable: l10n->AwakeMenuEnable));
    AppendMenu(menu, MF_STRING, CMD_HIDE, l10n->MenuHideTray);
    if(WinVer >= VISTA) // Vista+
        InsertMenu(menu, -1, elevated?MF_BYPOSITION|MF_GRAYED:MF_BYPOSITION
                 , CMD_ELEVATE, (elevated? l10n->GeneralElevated: l10n->GeneralElevate));

    AppendMenu(menu, MF_SEPARATOR, 0, NULL);
    AppendMenu(menu, MF_STRING, CMD_DEEPSEEK_SETSHORTCUT, l10n->MenuDeepSeek);
    AppendMenu(menu, MF_SEPARATOR, 0, NULL);
    AppendMenu(menu, MF_STRING, CMD_CONFIG, l10n->MenuConfigure);
    AppendMenu(menu, MF_STRING, CMD_ABOUT, l10n->MenuAbout);
    AppendMenu(menu, MF_STRING, CMD_OPENINIFILE, l10n->MenuOpenIniFile);

    if (UseZones&1) { // Zones section
        if(MaxLayouts)
            AppendMenu(menu, MF_SEPARATOR, 0, NULL);
        int i;
        TCHAR txt_buf[128]; txt_buf[0] = TEXT('\0');
        sb_t sb = { txt_buf, 0, ARR_SZ(txt_buf) };
        for (i=0; i < MaxLayouts; i++) {
            sb.len = 0;
            catFullLayoutName(&sb, i);
            // Check the current layout We use a simple checkmark,
            // because a radio button is more complex to setup.
            UINT mfflags = i==LayoutNumber? MF_STRING|MF_CHECKED: MF_STRING|MF_UNCHECKED;
            AppendMenu(menu, mfflags, CMD_SNAPLAYOUT+i, sb.it);
        }

        if (!(UseZones&2)) {
            sb.len = 0;
            SbAppendStr(&sb, l10n->MenuEditLayout);
            SbAppendStr(&sb, TEXT(" "));
            SbAppendUint(&sb, LayoutNumber + 1);
            AppendMenu(menu, MF_SEPARATOR, 0, NULL);
            AppendMenu(menu, MF_STRING, CMD_TESTWIN,  l10n->AdvancedTestWindow);
            AppendMenu(menu, MF_STRING, CMD_EDITLAYOUT, sb.it);
            AppendMenu(menu, FindWindow(TEXT(APP_NAMEA)TEXT("-test"), NULL)? MF_STRING :MF_STRING|MF_GRAYED
                      , CMD_SAVEZONES, l10n->MenuSaveZones);

            AppendMenu(menu, FindWindow(TEXT(APP_NAMEA)TEXT("-test"), NULL)? MF_STRING :MF_STRING|MF_GRAYED
                      , CMD_CLOSEZONES, l10n->MenuCloseAllZones);
        }
    }

    AppendMenu(menu, MF_SEPARATOR, 0, NULL);
    AppendMenu(menu, MF_STRING, CMD_EXIT, l10n->MenuExit);

    // Track menu
    SetForegroundWindow(hwnd);
    TrackPopupMenu(menu, TPM_BOTTOMALIGN, pt.x, pt.y, 0, hwnd, NULL);
    DestroyMenu(menu);
}
