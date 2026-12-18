// Copyright (c) 2026 Alex313031

#include "utils.h"

#include "globals.h"
#include "resource.h"

// Formatting, parsing, options, and the log control.

/* ------------------------------ Static state ------------------------------ */

// Multimon APIs (Win98 / Win2k+); resolved dynamically so the binary loads
// cleanly on NT4, which has neither export.
typedef HMONITOR(WINAPI* FnMonitorFromWindow)(HWND, DWORD);
typedef BOOL(WINAPI* FnGetMonitorInfoW)(HMONITOR, LPMONITORINFO);

// The log control's resources. s_richEditDll stays loaded for as long as the
// control exists: the DLL owns the window class, so freeing it early would
// pull the window procedure out from under a live window.
static HMODULE s_richEditDll = nullptr;
static HFONT s_logFont       = nullptr;
static HBRUSH s_logBkgBrush  = nullptr; // Background for the plain EDIT fallback
static bool s_logIsRichEdit  = false;
static bool s_logMonochrome  = false;

// Everything in the log, as the runs it was appended in. The control only keeps
// what it shows: this is what monochrome mode is switched back from, and what
// Save As writes out.
struct LogRun {
  std::wstring text;
  COLORREF color;
};
static std::vector<LogRun> s_logRuns;

// Column (in characters) that LogField pads its labels out to.
static constexpr size_t kLogFieldColumn = 24u;

// Windows-style line ending; both control flavors accept it.
static constexpr wchar_t kNewLine[] = L"\r\n";

/* -------------------------- Forward declarations -------------------------- */

static FnMonitorFromWindow ResolveMonitorFromWindow();
static FnGetMonitorInfoW ResolveGetMonitorInfoW();

/* -------------------------------- Globals --------------------------------- */

bool g_show_version = false;
bool g_show_help    = false;
bool g_no_avx       = false;

/* ---------------------------------- Log ----------------------------------- */

HWND CreateLogControl(HWND hWndParent, HINSTANCE hInst, int id) {
  if (hWndParent == nullptr || hLogEdit != nullptr) {
    return nullptr;
  }
  // No word wrap (ES_AUTOHSCROLL + WS_HSCROLL): the log is columnar, and
  // wrapped rows would be harder to read than scrolling sideways.
  static constexpr DWORD style = dwCHILD | WS_VSCROLL | WS_HSCROLL | ES_MULTILINE | ES_READONLY |
                                 ES_AUTOVSCROLL | ES_AUTOHSCROLL | ES_NOHIDESEL;
  // RichEdit only (the same bit means ES_NUMBER to a plain EDIT): keep both
  // scrollbars on screen, disabled when there is nothing to scroll, rather
  // than hiding and re-showing them as the log empties and fills.
  static constexpr DWORD richStyle = style | ES_DISABLENOSCROLL;
  const HMENU hId = reinterpret_cast<HMENU>(static_cast<UINT_PTR>(id));

  // RichEdit's window class only exists once its DLL is loaded.
  s_richEditDll = LoadLibraryW(kRichEditDll);
  HWND hLog     = nullptr;
  if (s_richEditDll != nullptr) {
    hLog = CreateWindowExW(WS_EX_CLIENTEDGE, RICHEDIT_CLASSW, L"", richStyle, 0, 0, 0, 0, hWndParent,
                           hId, hInst, nullptr);
  }
  s_logIsRichEdit = hLog != nullptr;
  if (hLog == nullptr) {
    // No RichEdit on this system: same log, minus the colors.
    hLog = CreateWindowExW(WS_EX_CLIENTEDGE, L"EDIT", L"", style, 0, 0, 0, 0, hWndParent, hId,
                           hInst, nullptr);
  }
  if (hLog == nullptr) {
    DestroyLogControl();
    return nullptr;
  }

  // Point size -> pixel height at the screen's DPI.
  HDC hdc      = GetDC(hWndParent);
  int font_px  = kLogFontPoints;
  if (hdc != nullptr) {
    font_px = MulDiv(kLogFontPoints, GetDeviceCaps(hdc, LOGPIXELSY), 72);
    ReleaseDC(hWndParent, hdc);
  }
  s_logFont = GetFont(font_px, kLogFontFace, /*italic=*/false, /*fixed_pitch=*/true);
  if (s_logFont != nullptr) {
    SendMessageW(hLog, WM_SETFONT, reinterpret_cast<WPARAM>(s_logFont), FALSE);
  }

  if (s_logIsRichEdit) {
    SendMessageW(hLog, EM_SETBKGNDCOLOR, 0, static_cast<LPARAM>(kLogBkgColor));
    SendMessageW(hLog, EM_EXLIMITTEXT, 0, static_cast<LPARAM>(kLogTextLimit));
  } else {
    s_logBkgBrush = CreateSolidBrush(kLogBkgColor);
    SendMessageW(hLog, EM_SETLIMITTEXT, static_cast<WPARAM>(kLogTextLimit), 0);
  }
  return hLog;
}

void DestroyLogControl() {
  if (s_logFont != nullptr) {
    DeleteObject(s_logFont);
    s_logFont = nullptr;
  }
  if (s_logBkgBrush != nullptr) {
    DeleteObject(s_logBkgBrush);
    s_logBkgBrush = nullptr;
  }
  // Only safe once the control itself is gone (see s_richEditDll's comment).
  if (s_richEditDll != nullptr && (hLogEdit == nullptr || !IsWindow(hLogEdit))) {
    FreeLibrary(s_richEditDll);
    s_richEditDll = nullptr;
  }
  s_logIsRichEdit = false;
}

bool IsLogRichEdit() {
  return s_logIsRichEdit;
}

// Puts one run of text at the end of the control.
static void AppendRun(const std::wstring& text, COLORREF color) {
  if (s_logMonochrome) {
    color = kLogMonoColor;
  }
  if (s_logIsRichEdit) {
    // Collapse the selection to the very end, color the (empty) selection so
    // the inserted run picks the format up, then insert.
    CHARRANGE end_range = {-1, -1};
    SendMessageW(hLogEdit, EM_EXSETSEL, 0, reinterpret_cast<LPARAM>(&end_range));
    CHARFORMATW format = {};
    format.cbSize      = sizeof(format);
    format.dwMask      = CFM_COLOR;
    format.dwEffects   = 0; // i.e. not CFE_AUTOCOLOR, which would ignore crTextColor
    format.crTextColor = color;
    SendMessageW(hLogEdit, EM_SETCHARFORMAT, SCF_SELECTION, reinterpret_cast<LPARAM>(&format));
  } else {
    const int length = GetWindowTextLengthW(hLogEdit);
    SendMessageW(hLogEdit, EM_SETSEL, static_cast<WPARAM>(length), static_cast<LPARAM>(length));
  }
  // FALSE = not undoable; a log has no use for an undo buffer.
  SendMessageW(hLogEdit, EM_REPLACESEL, FALSE, reinterpret_cast<LPARAM>(text.c_str()));
}

void LogAppend(const std::wstring& text, COLORREF color) {
  if (hLogEdit == nullptr || text.empty()) {
    return;
  }
  s_logRuns.push_back({text, color});
  AppendRun(text, color);
}

void LogLine(const std::wstring& text, COLORREF color) {
  LogAppend(text, color);
  LogAppend(kNewLine, color);
}

void LogHeader(const std::wstring& title) {
  LogLine();
  LogLine(title, kLogHeaderColor);
  LogLine(std::wstring(title.length(), L'='), kLogHeaderColor);
}

void LogFieldLabel(const std::wstring& label) {
  std::wstring left = L"  " + label + L" ";
  if (left.length() < kLogFieldColumn) {
    left.append(kLogFieldColumn - left.length(), L'.');
  }
  left += L" ";
  LogAppend(left, kLogTextColor);
}

void LogField(const std::wstring& label, const std::wstring& value, COLORREF color) {
  LogFieldLabel(label);
  LogLine(value, color);
}

// Repaints the whole control after redraw was held off. The scrollbars live
// in the non-client area, which InvalidateRect doesn't cover: changes made to
// them while WM_SETREDRAW was FALSE (range, or being shown again after the log
// was emptied) only reach the screen with RDW_FRAME, else the bars are left
// half drawn, e.g. without their arrow buttons.
static void RedrawLog() {
  RedrawWindow(hLogEdit, nullptr, nullptr,
               RDW_ERASE | RDW_FRAME | RDW_INVALIDATE | RDW_ALLCHILDREN | RDW_UPDATENOW);
}

void BeginLogUpdate() {
  if (hLogEdit != nullptr) {
    SendMessageW(hLogEdit, WM_SETREDRAW, FALSE, 0);
  }
}

void EndLogUpdate(bool scroll_to_top) {
  if (hLogEdit == nullptr) {
    return;
  }
  SendMessageW(hLogEdit, WM_SETREDRAW, TRUE, 0);
  // Scroll by message rather than EM_SCROLLCARET, which needs the focus.
  SendMessageW(hLogEdit, WM_VSCROLL, scroll_to_top ? SB_TOP : SB_BOTTOM, 0);
  SendMessageW(hLogEdit, WM_HSCROLL, SB_LEFT, 0);
  RedrawLog();
}

void ClearLog() {
  s_logRuns.clear();
  if (hLogEdit != nullptr) {
    SetWindowTextW(hLogEdit, L"");
  }
}

bool LogHasText() {
  return !s_logRuns.empty();
}

bool IsLogMonochrome() {
  return s_logMonochrome;
}

void SetLogMonochrome(bool monochrome) {
  if (monochrome == s_logMonochrome) {
    return;
  }
  s_logMonochrome = monochrome;
  if (hLogEdit == nullptr) {
    return;
  }
  if (!s_logIsRichEdit) {
    // The plain EDIT has one color for everything, asked for as it paints.
    InvalidateRect(hLogEdit, nullptr, TRUE);
    return;
  }
  // Write the log out again from the runs, in their new colors, and put the
  // view back where it was. The selection is not kept.
  const int first_line = static_cast<int>(SendMessageW(hLogEdit, EM_GETFIRSTVISIBLELINE, 0, 0));
  SendMessageW(hLogEdit, WM_SETREDRAW, FALSE, 0);
  SetWindowTextW(hLogEdit, L"");
  for (size_t i = 0u; i < s_logRuns.size(); ++i) {
    AppendRun(s_logRuns[i].text, s_logRuns[i].color);
  }
  CHARRANGE start_range = {0, 0};
  SendMessageW(hLogEdit, EM_EXSETSEL, 0, reinterpret_cast<LPARAM>(&start_range));
  SendMessageW(hLogEdit, WM_SETREDRAW, TRUE, 0);
  SendMessageW(hLogEdit, WM_VSCROLL, SB_TOP, 0);
  SendMessageW(hLogEdit, WM_HSCROLL, SB_LEFT, 0);
  SendMessageW(hLogEdit, EM_LINESCROLL, 0, first_line);
  RedrawLog();
}

bool SaveLogToFile(const std::wstring& path) {
  // UTF-16 little endian is what a wchar_t string already is in memory, so the
  // text goes out as it is behind a byte order mark. Line ends are made CR LF
  // whatever they were appended as.
  std::wstring text(1u, L'\xFEFF');
  for (size_t i = 0u; i < s_logRuns.size(); ++i) {
    const std::wstring& run = s_logRuns[i].text;
    for (size_t pos = 0u; pos < run.length(); ++pos) {
      const wchar_t ch = run[pos];
      if (ch == L'\n' && text.back() != L'\r') {
        text += L'\r';
      }
      text += ch;
    }
  }
  HANDLE hFile = CreateFileW(path.c_str(), GENERIC_WRITE, 0u, nullptr, CREATE_ALWAYS,
                             FILE_ATTRIBUTE_NORMAL, nullptr);
  if (hFile == INVALID_HANDLE_VALUE) {
    return false;
  }
  const DWORD size = static_cast<DWORD>(text.length() * sizeof(wchar_t));
  DWORD written    = 0u;
  const bool ok    = WriteFile(hFile, text.data(), size, &written, nullptr) && written == size;
  const DWORD error = GetLastError();
  CloseHandle(hFile);
  if (!ok) {
    DeleteFileW(path.c_str()); // Don't leave half a log behind.
    SetLastError(error);
  }
  return ok;
}

bool LogHasSelection() {
  if (hLogEdit == nullptr) {
    return false;
  }
  if (s_logIsRichEdit) {
    CHARRANGE range = {0, 0};
    SendMessageW(hLogEdit, EM_EXGETSEL, 0, reinterpret_cast<LPARAM>(&range));
    return range.cpMin != range.cpMax;
  }
  DWORD sel_start = 0u;
  DWORD sel_end   = 0u;
  SendMessageW(hLogEdit, EM_GETSEL, reinterpret_cast<WPARAM>(&sel_start),
               reinterpret_cast<LPARAM>(&sel_end));
  return sel_start != sel_end;
}

bool CopyLogToClipboard(bool selection_only) {
  if (hLogEdit == nullptr || GetWindowTextLengthW(hLogEdit) == 0) {
    return false;
  }
  if (selection_only) {
    if (!LogHasSelection()) {
      return false;
    }
    SendMessageW(hLogEdit, WM_COPY, 0, 0);
    return true;
  }
  // Select everything, let the control do the copying (it knows the clipboard
  // formats), then put the user's selection back. Redraw is off in between so
  // the whole-log selection never flashes on screen.
  SendMessageW(hLogEdit, WM_SETREDRAW, FALSE, 0);
  if (s_logIsRichEdit) {
    CHARRANGE old_range = {0, 0};
    CHARRANGE all_range = {0, -1};
    SendMessageW(hLogEdit, EM_EXGETSEL, 0, reinterpret_cast<LPARAM>(&old_range));
    SendMessageW(hLogEdit, EM_EXSETSEL, 0, reinterpret_cast<LPARAM>(&all_range));
    SendMessageW(hLogEdit, WM_COPY, 0, 0);
    SendMessageW(hLogEdit, EM_EXSETSEL, 0, reinterpret_cast<LPARAM>(&old_range));
  } else {
    DWORD sel_start = 0u;
    DWORD sel_end   = 0u;
    SendMessageW(hLogEdit, EM_GETSEL, reinterpret_cast<WPARAM>(&sel_start),
                 reinterpret_cast<LPARAM>(&sel_end));
    SendMessageW(hLogEdit, EM_SETSEL, 0, -1);
    SendMessageW(hLogEdit, WM_COPY, 0, 0);
    SendMessageW(hLogEdit, EM_SETSEL, static_cast<WPARAM>(sel_start),
                 static_cast<LPARAM>(sel_end));
  }
  SendMessageW(hLogEdit, WM_SETREDRAW, TRUE, 0);
  RedrawLog();
  return true;
}

HBRUSH OnLogCtlColor(HDC hdc, HWND hWndCtl) {
  // A RichEdit paints itself and never sends WM_CTLCOLOR*.
  if (hdc == nullptr || hWndCtl == nullptr || hWndCtl != hLogEdit || s_logIsRichEdit ||
      s_logBkgBrush == nullptr) {
    return nullptr;
  }
  SetTextColor(hdc, s_logMonochrome ? kLogMonoColor : kLogTextColor);
  SetBkColor(hdc, kLogBkgColor);
  return s_logBkgBrush;
}

/* --------------------------------- Common --------------------------------- */

HFONT GetFont(int size, std::wstring font, bool italic, bool fixed_pitch) {
  HDC hdc = GetDC(nullptr);
  if (!hdc) {
    return nullptr;
  }
  // Negative height = "character height" in logical units (the cap
  // box), so passing -size yields ~size-pixel-tall glyphs on a
  // standard MM_TEXT DC.
  int height;
  if (size <= 0) {
    height = -MulDiv(8, GetDeviceCaps(hdc, LOGPIXELSY), 72);
  } else {
    height = -size;
  }
  ReleaseDC(nullptr, hdc);
  // The pitch/family is what the font mapper falls back on when the face isn't
  // installed, so a fixed pitch request still gets a monospace font.
  const DWORD pitch_family = fixed_pitch ? (FIXED_PITCH | FF_MODERN) : (DEFAULT_PITCH | FF_DONTCARE);
  return CreateFontW(height, 0, 0, 0, FW_NORMAL, italic ? TRUE : FALSE, FALSE, FALSE,
                     DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, DEFAULT_QUALITY,
                     pitch_family, font.c_str());
}

// MessageBoxW with MB_OK can be dismissed several ways the user considers
// equivalent: clicking OK (IDOK), clicking the X close button (IDCANCEL),
// or pressing Esc (IDCANCEL). All of those mean "the box showed and the
// user dismissed it" - which is what these helpers want to report as
// success. Only a 0 return means the box failed to display in the first
// place (bad hWnd, OOM, no desktop access, etc.); that's the real false.
// `hWnd ? hWnd : mainHwnd` falls back to the main window when the caller
// passed null - useful from helpers that don't have an hWnd of their own.
bool InfoBox(HWND hWnd, const std::wstring& title, const std::wstring& message) {
  return MessageBoxW(hWnd ? hWnd : mainHwnd, message.c_str(), title.c_str(),
                     MB_OK | MB_ICONINFORMATION) != 0;
}

bool WarnBox(HWND hWnd, const std::wstring& title, const std::wstring& message) {
  return MessageBoxW(hWnd ? hWnd : mainHwnd, message.c_str(), title.c_str(),
                     MB_OK | MB_ICONWARNING) != 0;
}

bool ErrorBox(HWND hWnd, const std::wstring& title, const std::wstring& message) {
  return MessageBoxW(hWnd ? hWnd : mainHwnd, message.c_str(), title.c_str(),
                     MB_OK | MB_ICONERROR) != 0;
}

const std::wstring GetVersionString() {
  // Build the wide version string from the integer macros, the single source
  // of truth in version.h.
  return std::to_wstring(MAJOR_VERSION) + L"." + std::to_wstring(MINOR_VERSION) + L"." +
         std::to_wstring(BUILD_VERSION);
}

const std::wstring GetAppName() {
  const std::wstring app_name = std::wstring(APP_NAME);
  return app_name;
}

const std::wstring GetWelcomeMessage() {
  std::wostringstream wostr;
  wostr << GetAppName() << L" v" << GetVersionString() << (is_x64 ? L" (x64)" : L" (x86)")
        << (is_debug ? L" DEBUG" : L"");
  const std::wstring welcome = wostr.str();
  return welcome;
}

// Lists the recognised flags exactly as ParseCommandLine spells them out so
// the two stay in sync.
const std::wstring GetUsageMessage() {
  std::wostringstream wostr;
  wostr << ORIG_FILENAME << L" Usage:\n\n"
        << L"  /n | -n | --no-avx  : Only run tests up to SSE4.2 (no AVX or newer)\n"
        << L"  /v | -v | --version : Show version info\n"
        << L"  /? | -h | --help    : Show this Help";
  const std::wstring usage = wostr.str();
  return usage;
}

// Each flag accepts the common Win32 / Unix variants (--foo, -foo, -f, /f) so
// we work the same way from PowerShell, cmd.exe, and a Unix shell under Wine.
bool ParseCommandLine(int argc, LPWSTR argv[]) {
  if (argv == nullptr) {
    return false;
  }
  bool is_version_mode = false;
  bool is_help_mode    = false;
  bool is_no_avx_mode  = false;
  // argv[0] is the .exe path (CommandLineToArgvW convention); skip it so
  // a path containing characters that happen to match a flag literal
  // can't false-trigger one of the wcscmp checks below.
  for (int arg_idx = 1; arg_idx < argc; ++arg_idx) {
    wchar_t* arg = argv[arg_idx];
    is_no_avx_mode |= (wcscmp(arg, L"--no-avx") == 0) || (wcscmp(arg, L"-n") == 0) ||
                      (wcscmp(arg, L"-no-avx") == 0) || (wcscmp(arg, L"/n") == 0) ||
                      (wcscmp(arg, L"/N") == 0);
    is_version_mode |= (wcscmp(arg, L"--version") == 0) || (wcscmp(arg, L"-v") == 0) ||
                       (wcscmp(arg, L"-ver") == 0) || (wcscmp(arg, L"/v") == 0) ||
                       (wcscmp(arg, L"/V") == 0);
    is_help_mode |= (wcscmp(arg, L"--help") == 0) || (wcscmp(arg, L"-h") == 0) ||
                    (wcscmp(arg, L"-?") == 0) || (wcscmp(arg, L"/h") == 0) ||
                    (wcscmp(arg, L"/H") == 0) || (wcscmp(arg, L"/?") == 0);
  }
  if (is_version_mode && !is_help_mode) {
    g_show_version = true;
  }
  if (is_help_mode) {
    g_show_help = true;
  }
  if (is_no_avx_mode) {
    g_no_avx = true;
  }
  return true;
}

static FnMonitorFromWindow ResolveMonitorFromWindow() {
  static FnMonitorFromWindow pfn = nullptr;
  static bool s_resolved         = false;
  if (!s_resolved) {
    HMODULE hUser32 = GetModuleHandleW(kUser32Dll);
    if (hUser32 != nullptr) {
      pfn = reinterpret_cast<FnMonitorFromWindow>(GetProcAddress(hUser32, "MonitorFromWindow"));
    }
    s_resolved = true;
  }
  return pfn;
}

static FnGetMonitorInfoW ResolveGetMonitorInfoW() {
  static FnGetMonitorInfoW pfn = nullptr;
  static bool s_resolved       = false;
  if (!s_resolved) {
    HMODULE hUser32 = GetModuleHandleW(kUser32Dll);
    if (hUser32 != nullptr) {
      pfn = reinterpret_cast<FnGetMonitorInfoW>(GetProcAddress(hUser32, "GetMonitorInfoW"));
    }
    s_resolved = true;
  }
  return pfn;
}

bool CenterWindowOnScreen(HWND hWnd, bool multimon) {
  if (hWnd == nullptr) {
    return false;
  }
  RECT window_rect;
  if (!GetWindowRect(hWnd, &window_rect)) {
    return false;
  }
  const int window_w = window_rect.right - window_rect.left;
  const int window_h = window_rect.bottom - window_rect.top;

  // NT4 has neither MonitorFromWindow nor GetMonitorInfoW. When the caller
  // asks for multimon placement but the OS can't deliver, silently fall
  // through to the single-monitor path rather than failing - the window
  // still gets centred, just on the primary display.
  FnMonitorFromWindow pfnMonitorFromWindow = multimon ? ResolveMonitorFromWindow() : nullptr;
  FnGetMonitorInfoW pfnGetMonitorInfoW     = multimon ? ResolveGetMonitorInfoW() : nullptr;
  const bool use_multimon = multimon && (pfnMonitorFromWindow != nullptr) &&
                            (pfnGetMonitorInfoW != nullptr);

  RECT screen_rect;
  if (use_multimon) {
    // Pick the monitor `hWnd` currently sits on; DEFAULTTONEAREST guarantees
    // a valid HMONITOR even for off-screen windows. rcWork excludes the
    // taskbar / docked appbars so the centred window doesn't end up half
    // under them.
    HMONITOR hMon            = pfnMonitorFromWindow(hWnd, MONITOR_DEFAULTTONEAREST);
    MONITORINFO monitor_info = {};
    monitor_info.cbSize      = sizeof(monitor_info);
    if (hMon == nullptr || !pfnGetMonitorInfoW(hMon, &monitor_info)) {
      return false;
    }
    screen_rect = monitor_info.rcWork;
  } else {
    // Classic single-monitor path: GetDesktopWindow is the whole primary
    // screen rect, taskbar and all.
    if (!GetWindowRect(GetDesktopWindow(), &screen_rect)) {
      return false;
    }
  }
  const int screen_w = screen_rect.right - screen_rect.left;
  const int screen_h = screen_rect.bottom - screen_rect.top;
  const int new_x    = screen_rect.left + (screen_w - window_w) / 2;
  const int new_y    = screen_rect.top + (screen_h - window_h) / 2;
  // SWP_NOSIZE / NOZORDER / NOACTIVATE: pure reposition, don't disturb
  // size, stacking order, or focus.
  return SetWindowPos(hWnd, nullptr, new_x, new_y, 0, 0,
                      SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE) != FALSE;
}

/* Report the *true* NT kernel version. Two Windows mechanisms lie about it:
   since 8.1, GetVersionEx reports 6.2 (Windows 8) for apps without a
   compatibility manifest; and since XP, the "compatibility mode" tab can shim
   the version an app sees. Resolve dynamically (older targets lack the newer
   calls) and pick, per OS, the API that defeats every lie that applies there:
     RtlGetNtVersionNumbers: XP+, undocumented. Reads ntdll's baked-in build
       number, so it ignores BOTH the manifest lie and the compat tab.
       Preferred whenever present.
     RtlGetVersion: 2000+, documented. Defeats the manifest lie, but the
       compatibility tab can still shim it, so it is only reached on 2000,
       which has neither a compat tab nor RtlGetNtVersionNumbers by name, and
       where it is therefore exact. */
uint32_t GetRealNTVersion(DWORD* outBuild) {
  // Cached: the answer cannot change while the process runs.
  static uint32_t s_version = 0u;
  static DWORD s_build      = 0u;
  if (s_version == 0u) {
    DWORD major = 0u;
    DWORD minor = 0u;
    DWORD build = 0u;
    HMODULE ntdll = GetModuleHandleW(kNtDll);
    typedef void(NTAPI * RtlGetNtVersionNumbers_t)(LPDWORD, LPDWORD, LPDWORD);
    const RtlGetNtVersionNumbers_t pversion_numbers = reinterpret_cast<RtlGetNtVersionNumbers_t>(
        GetProcAddress(ntdll, "RtlGetNtVersionNumbers"));
    if (pversion_numbers != nullptr) {
      pversion_numbers(&major, &minor, &build);
      // The build number carries flag bits in its top nibble (0xF0000A28 is a
      // free build of 2600).
      build &= 0xFFFFu;
    }
    if (major == 0u) {
      typedef LONG(NTAPI * RtlGetVersion_t)(PRTL_OSVERSIONINFOW);
      const RtlGetVersion_t pget_version =
          reinterpret_cast<RtlGetVersion_t>(GetProcAddress(ntdll, "RtlGetVersion"));
      if (pget_version != nullptr) {
        RTL_OSVERSIONINFOW info  = {};
        info.dwOSVersionInfoSize = sizeof(info);
        if (pget_version(&info) == STATUS_SUCCESS) {
          major = info.dwMajorVersion;
          minor = info.dwMinorVersion;
          build = info.dwBuildNumber;
        }
      }
    }
    // Deliberately no GetVersionEx fallback: both lies above apply to it, so a
    // wrong answer would be indistinguishable from a right one.
    // _WIN32_WINNT packs the two numbers one byte each: 5.1 is 0x0501.
    s_version = ((major & 0xFFu) << 8) | (minor & 0xFFu);
    s_build   = build;
  }
  if (outBuild != nullptr) {
    *outBuild = s_build;
  }
  return s_version;
}

const std::wstring GetNtVersionString() {
  DWORD build            = 0u;
  const uint32_t version = GetRealNTVersion(&build);
  if (version == 0u) {
    return L"Unknown";
  }
  std::wostringstream wostr;
  wostr << L"NT " << ((version >> 8) & 0xFFu) << L"." << (version & 0xFFu) << L"." << build;
  return wostr.str();
}

bool IsRunningOnWine(std::string* outWineVer) {
  HMODULE ntdll = GetModuleHandleW(kNtDll);
  if (ntdll == nullptr) {
    return false;
  }
  typedef const char*(CDECL * WineGetVersion_t)(void);
  const WineGetVersion_t pwine_get_version =
      reinterpret_cast<WineGetVersion_t>(GetProcAddress(ntdll, "wine_get_version"));
  if (pwine_get_version == nullptr) {
    return false;
  }
  // Wine's implementation always returns a valid string in practice, but
  // std::string(nullptr) is undefined behavior - guard it.
  const char* wineVer = pwine_get_version();
  if (wineVer == nullptr) {
    return false;
  }
  // outWineVer is optional: callers that only care about the bool can pass
  // nullptr.
  if (outWineVer != nullptr) {
    *outWineVer = wineVer;
  }
  return true;
}

const std::wstring WidenAscii(const std::string& in) {
  std::wstring out;
  out.reserve(in.length());
  for (size_t i = 0u; i < in.length(); ++i) {
    out.push_back(static_cast<wchar_t>(static_cast<unsigned char>(in[i])));
  }
  return out;
}
