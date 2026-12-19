// Copyright (c) 2026 Alex313031

// Small GUI app that checks what SIMD level the host
// cpu is capable of, and then runs tests exercising those instructions, logging
// everything in an edit control with colored text.

// Main entry point and option parsing.

#include "simdtest_main.h"

#include "cpuinfo.h"
#include "globals.h"
#include "resource.h"
#include "simdtest.h"

/* -------------------------------- Statics --------------------------------- */

static std::string winever = ""; // For storing Wine version if applicable

/* -------------------------------- Globals --------------------------------- */

HWND mainHwnd = nullptr;
HWND hLogEdit = nullptr;

HINSTANCE g_hInstance = nullptr;

int cxClient = 0;
int cyClient = 0;

// Store handles to main icon since commonly used
HICON kMainIcon  = nullptr;
HICON kSmallIcon = nullptr;

bool is_on_wine = false; // Whether we are on wine

/* -------------------------- Forward declarations -------------------------- */

static void LayoutChildren(HWND hWnd);
static void RefreshLog(bool refresh);
static void SaveLogAs(HWND hWnd);

/* ------------------------------- Functions -------------------------------- */

bool RegisterWndClass(HINSTANCE hInstance, LPCWSTR className) {
  if (kMainIcon == nullptr) {
    return false;
  }
  WNDCLASSEXW wndclass;
  wndclass.cbSize      = sizeof(WNDCLASSEX);
  wndclass.style       = CS_HREDRAW | CS_VREDRAW;
  wndclass.lpfnWndProc = WindowProc;
  wndclass.cbClsExtra  = 0;
  wndclass.cbWndExtra  = 0;
  wndclass.hInstance   = hInstance;
  wndclass.hIcon       = kMainIcon;
  wndclass.hCursor     = LoadCursorW(nullptr, IDC_ARROW);
  // Classic grey client area; the OS repaints it on WM_SYSCOLORCHANGE because
  // we hand it the system pseudo-brush rather than a fixed HBRUSH. The log
  // covers all of it anyway, so this only shows if the log failed to create.
  wndclass.hbrBackground = reinterpret_cast<HBRUSH>(COLOR_3DFACE + 1);
  wndclass.lpszMenuName  = MAKEINTRESOURCEW(IDR_MAIN);
  wndclass.lpszClassName = className;
  wndclass.hIconSm       = kSmallIcon; // nullptr is fine: Windows picks one from hIcon

  // RegisterClassEx returns an ATOM (typedef unsigned short - really a short
  // pointer left over from Win16 days), 0 on failure. The double cast spells
  // out "this is an ATOM-shaped zero" rather than relying on the implicit
  // promotion from int 0.
  if (RegisterClassExW(&wndclass) == static_cast<ATOM>(static_cast<unsigned short>(0))) {
    return false;
  }
  return true;
}

bool InitWindow(HINSTANCE hInstance, LPCWSTR className, LPCWSTR title, int iCmdShow) {
  static constexpr DWORD exStyle = WS_EX_OVERLAPPEDWINDOW;
  // WS_CLIPCHILDREN: the log fills the client area, so never erase under it
  // (that erase-then-repaint is what makes a resize flicker).
  static constexpr DWORD style = WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX |
                                 WS_MAXIMIZEBOX | WS_SIZEBOX | WS_CLIPCHILDREN;

  // Create main window
  mainHwnd = CreateWindowExW(exStyle, className, title, style, CW_USEDEFAULT, CW_USEDEFAULT,
                             CW_WIDTH, CW_HEIGHT, nullptr, nullptr, hInstance, nullptr);

  if (mainHwnd == nullptr) {
    return false;
  }
  ShowWindow(mainHwnd, iCmdShow);
  if (!UpdateWindow(mainHwnd)) {
    return false;
  }
  return true;
}

int APIENTRY wWinMain(HINSTANCE hInstance,
                      HINSTANCE hPrevInstance,
                      LPWSTR lpCmdLine,
                      int iCmdShow) {
  UNREFERENCED_PARAMETER(hPrevInstance);
  UNREFERENCED_PARAMETER(lpCmdLine);
  g_hInstance = hInstance;

  // Initialize common controls
  INITCOMMONCONTROLSEX icex;
  icex.dwSize = sizeof(INITCOMMONCONTROLSEX);
  icex.dwICC  = ICC_STANDARD_CLASSES;
  InitCommonControlsEx(&icex);

  static const std::wstring name   = GetAppName();
  static const LPCWSTR appTitle    = name.c_str();
  static const LPCWSTR szClassName = MAIN_WNDCLASS;

  // Parse the command line into a real argv via CommandLineToArgvW
  // (lpCmdLine is the post-exe-path tail only; we want the full thing
  // so argv[0] is the exe path that ParseCommandLine's loop skips).
  int argc     = 0;
  LPWSTR* argv = CommandLineToArgvW(GetCommandLineW(), &argc);
  if (!ParseCommandLine(argc, argv)) {
    ErrorBox(nullptr, appTitle, L"Failed to parse command line, aborting!");
    return 2;
  }
  if (argv != nullptr) {
    LocalFree(argv);
  }

  // A GUI app has no console to print to, so --version / --help get a box.
  if (g_show_version) {
    InfoBox(nullptr, appTitle, name + L" Version " + GetVersionString());
    return 0;
  }
  if (g_show_help) {
    InfoBox(nullptr, appTitle, GetUsageMessage());
    return 0;
  }

  is_on_wine = IsRunningOnWine(&winever);

  kMainIcon = LoadIconW(hInstance, MAKEINTRESOURCEW(IDI_MAIN));
  // LoadImage picks the image in the icon nearest the size asked for: the 16x16
  // one for the titlebar at normal DPI.
  kSmallIcon = static_cast<HICON>(
      LoadImageW(hInstance, MAKEINTRESOURCEW(IDI_MAIN), IMAGE_ICON, GetSystemMetrics(SM_CXSMICON),
                 GetSystemMetrics(SM_CYSMICON), LR_DEFAULTCOLOR));

  // Register our window class.
  if (!RegisterWndClass(g_hInstance, szClassName)) {
    ErrorBox(nullptr, L"RegisterClassEx Error", L"This program requires Windows NT!");
    return 1;
  }

  // Open our window now
  if (!InitWindow(g_hInstance, szClassName, appTitle, iCmdShow)) {
    return 4;
  }

  HACCEL hAccel = LoadAcceleratorsW(hInstance, MAKEINTRESOURCEW(IDR_MAIN));
  if (hAccel == nullptr) {
    return 5;
  }

  MSG msg;
  while (GetMessageW(&msg, nullptr, 0, 0)) {
    // Accelerators are translated against the main window, so they work even
    // though the log control is what actually holds the focus.
    if (TranslateAcceleratorW(mainHwnd, hAccel, &msg)) {
      continue;
    }
    TranslateMessage(&msg);
    DispatchMessageW(&msg);
  }
  if (hAccel != nullptr) {
    DestroyAcceleratorTable(hAccel);
  }
  if (kSmallIcon != nullptr) {
    DestroyIcon(kSmallIcon);
  }
  return static_cast<int>(msg.wParam);
}

LRESULT CALLBACK WindowProc(HWND hWnd, UINT message, WPARAM wParam, LPARAM lParam) {
  switch (message) {
    case WM_CREATE: {
      if (mainHwnd == nullptr) {
        mainHwnd = hWnd; // Prevent race condition in InitApp
      }
      CenterWindowOnScreen(hWnd, /*multimon=*/true);
      hLogEdit = CreateLogControl(hWnd, g_hInstance, IDC_LOG);
      if (hLogEdit == nullptr) {
        ErrorBox(hWnd, L"CreateWindowEx Error", L"Failed to create the log control!");
        return -1;
      }
      LayoutChildren(hWnd);
      InitApp(hWnd);
    } break;
    case WM_GETMINMAXINFO: {
      LPMINMAXINFO pMinMaxInfo      = reinterpret_cast<LPMINMAXINFO>(lParam);
      pMinMaxInfo->ptMinTrackSize.x = CW_MINWIDTH;
      pMinMaxInfo->ptMinTrackSize.y = CW_MINHEIGHT;
      break;
    }
    case WM_SIZE: {
      // cxClient / cyClient mirror the main window's client area in pixels.
      cxClient = LOWORD(lParam);
      cyClient = HIWORD(lParam);
      if (wParam != SIZE_MINIMIZED) {
        LayoutChildren(hWnd);
      }
      break;
    }
    case WM_SETFOCUS:
      // The frame itself has nothing to type into or scroll; pass the focus on
      // so the keyboard (arrows, PgUp/PgDn, Ctrl+C) drives the log.
      if (hLogEdit != nullptr) {
        SetFocus(hLogEdit);
      }
      break;
    case WM_CTLCOLORSTATIC: // A read-only EDIT asks with this one...
    case WM_CTLCOLOREDIT: { // ...and an editable one with this.
      HBRUSH hBrush = OnLogCtlColor(reinterpret_cast<HDC>(wParam), reinterpret_cast<HWND>(lParam));
      if (hBrush != nullptr) {
        return reinterpret_cast<LRESULT>(hBrush);
      }
      return DefWindowProcW(hWnd, message, wParam, lParam);
    }
    case WM_COMMAND: {
      const int id = LOWORD(wParam);
      switch (id) {
        case IDM_REFRESH:
          RefreshLog(/*refresh=*/true);
          break;
        case IDM_COPY:
        case IDM_COPYALL:
          // Ctrl+C itself is not an accelerator: the log control has the focus
          // and copies its selection natively. IDM_COPY is the menu's route to
          // the same thing; Ctrl+Shift+C (IDM_COPYALL) takes the whole log.
          if (!CopyLogToClipboard(/*selection_only=*/id == IDM_COPY)) {
            MessageBeep(MB_OK); // Nothing to copy
          }
          break;
        case IDM_CLEAR:
          ClearLog();
          break;
        case IDM_SAVEAS:
          SaveLogAs(hWnd);
          break;
        case IDM_MONOCHROME:
          SetLogMonochrome(!IsLogMonochrome());
          break;
        case IDM_EXIT:
          ShutDownApp();
          break;
        case IDM_ABOUT:
          DialogBoxW(g_hInstance, MAKEINTRESOURCEW(IDD_ABOUTDLG), hWnd, AboutDlgProc);
          break;
        case IDM_HELP:
          LaunchHelp(hWnd);
          break;
        default:
          return DefWindowProcW(hWnd, message, wParam, lParam);
      }
    } break;
    case WM_INITMENUPOPUP: {
      // Grey out the items that would have nothing to copy or save right now,
      // and tick the settings that are on.
      HMENU hMenu          = reinterpret_cast<HMENU>(wParam);
      const bool has_text  = hLogEdit != nullptr && GetWindowTextLengthW(hLogEdit) > 0;
      EnableMenuItem(hMenu, IDM_SAVEAS, MF_BYCOMMAND | (LogHasText() ? MF_ENABLED : MF_GRAYED));
      CheckMenuItem(hMenu, IDM_MONOCHROME,
                    MF_BYCOMMAND | (IsLogMonochrome() ? MF_CHECKED : MF_UNCHECKED));
      EnableMenuItem(hMenu, IDM_COPY,
                     MF_BYCOMMAND | (LogHasSelection() ? MF_ENABLED : MF_GRAYED));
      EnableMenuItem(hMenu, IDM_COPYALL, MF_BYCOMMAND | (has_text ? MF_ENABLED : MF_GRAYED));
      break;
    }
    case WM_CONTEXTMENU: {
      // Right click (or the Menu key / Shift+F10) in the log, which passes it up
      // to us: a rich edit has no context menu of its own. The plain EDIT
      // fallback does, and so never gets here. Only with a selection, since
      // "Copy" is all the menu offers.
      if (reinterpret_cast<HWND>(wParam) != hLogEdit || !LogHasSelection()) {
        return DefWindowProcW(hWnd, message, wParam, lParam);
      }
      POINT pt = {static_cast<short>(LOWORD(lParam)), static_cast<short>(HIWORD(lParam))};
      if (lParam == -1) {
        // From the keyboard there is no click position: use the log's corner.
        pt.x = pt.y = 0;
        ClientToScreen(hLogEdit, &pt);
      }
      HMENU hPopup = CreatePopupMenu();
      if (hPopup != nullptr) {
        AppendMenuW(hPopup, MF_STRING, IDM_COPY, L"&Copy");
        // The choice arrives as an ordinary WM_COMMAND, same as the menu bar's.
        TrackPopupMenu(hPopup, TPM_LEFTALIGN | TPM_TOPALIGN | TPM_RIGHTBUTTON, pt.x, pt.y, 0, hWnd,
                       nullptr);
        DestroyMenu(hPopup);
      }
      break;
    }
    case WM_HELP:
      LaunchHelp(hWnd);
      break;
    case WM_CLOSE:
      ShutDownApp();
      break;
    case WM_QUERYENDSESSION:
      return TRUE;
    case WM_DESTROY:
      PostQuitMessage(0); // WM_QUIT
      break;
    case WM_NCDESTROY:
      // Last message this window will receive. The child controls are gone by
      // now (they are destroyed between WM_DESTROY and here), which is what
      // makes it safe to unload the RichEdit DLL that owned the log's class.
      hLogEdit = nullptr;
      DestroyLogControl();
      mainHwnd = nullptr;
      break;
    default:
      return DefWindowProcW(hWnd, message, wParam, lParam);
  }
  return 0;
}

bool InitApp(HWND hWnd) {
  if (hWnd == nullptr || hLogEdit == nullptr) {
    return false;
  }
  // Posted rather than run right here: this is still WM_CREATE, before the
  // window is shown, and the tests take a while on a slow CPU. This way the
  // window is on screen first and the log fills in once they are done.
  return PostMessageW(hWnd, WM_COMMAND, MAKEWPARAM(IDM_REFRESH, 0), 0) != FALSE;
}

bool ShutDownApp() {
  // mainHwnd is cleared in WM_NCDESTROY; guard so a duplicate exit path
  // (e.g. WM_CLOSE arriving after WM_DESTROY's tear-down began) doesn't pass
  // NULL to DestroyWindow, which is undefined per MSDN.
  if (mainHwnd == nullptr) {
    return false;
  }
  return DestroyWindow(mainHwnd); // Send WM_DESTROY
}

bool LaunchHelp(HWND hWnd) {
  std::wostringstream wostr;
  wostr << L"The log lists every instruction set " << GetAppName() << L" knows about:\n\n"
        << L"  Yes\t : The CPU has it and the OS lets it run.\n"
        << L"  CPU only : The CPU has it, but the OS doesn't support\n"
        << L"\t    running the instructions.\n"
        << L"  No\t : The CPU doesn't have it.\n\n"
        << L"F5 or Ctrl+R\t - Run the detection again.\n"
        << L"Ctrl+C\t\t - Copy the selected text.\n"
        << L"Ctrl+Shift+C\t - Copy the whole log.\n"
        << L"Esc or Ctrl+Q\t - Exit the app.";
  return InfoBox(hWnd, GetAppName() + L" Help", wostr.str());
}

INT_PTR CALLBACK AboutDlgProc(HWND hDlg, UINT message, WPARAM wParam, LPARAM lParam) {
  UNREFERENCED_PARAMETER(lParam);
  switch (message) {
    case WM_INITDIALOG:
      // Set icon in titlebar of about dialog
      SendMessageW(hDlg, WM_SETICON, ICON_SMALL, reinterpret_cast<LPARAM>(kSmallIcon));
      SendMessageW(hDlg, WM_SETICON, ICON_BIG, reinterpret_cast<LPARAM>(kMainIcon));
      // The same system sound the Help box gets for free from MessageBox's
      // MB_ICONINFORMATION; a dialog of our own has to ask for it.
      MessageBeep(MB_ICONINFORMATION);
      return TRUE;
    case WM_CLOSE:
      EndDialog(hDlg, TRUE);
      return TRUE;
    case WM_COMMAND:
      if (LOWORD(wParam) == IDOK || LOWORD(wParam) == IDCANCEL) {
        EndDialog(hDlg, LOWORD(wParam));
        return TRUE;
      }
      break;
    default:
      break;
  }
  return FALSE;
}

/* --------------------------- Child controls / UI -------------------------- */

// The log is the only child and takes the whole client area. Safe to call
// before the control exists (WM_SIZE can fire early) - it no-ops until then.
static void LayoutChildren(HWND hWnd) {
  if (hLogEdit == nullptr) {
    return; // control not created yet
  }
  RECT rc;
  GetClientRect(hWnd, &rc);
  MoveWindow(hLogEdit, 0, 0, rc.right - rc.left, rc.bottom - rc.top, TRUE);
}

// Empties the log and fills it again: the CPU report, then the tests.
// `refresh` re-runs the CPU detection rather than reusing the cached result.
// File > Save As: asks where, then writes the log there as text.
static void SaveLogAs(HWND hWnd) {
  if (!LogHasText()) {
    MessageBeep(MB_OK); // Nothing to save
    return;
  }
  // In and out: the name offered, then the full path that was picked.
  wchar_t path[MAX_PATH] = {};
  wcsncpy(path, kLogSaveName, MAX_PATH - 1);
  OPENFILENAMEW ofn = {};
  ofn.lStructSize   = sizeof(ofn);
  ofn.hwndOwner     = hWnd;
  ofn.lpstrFilter   = kLogSaveFilter;
  ofn.nFilterIndex  = 1; // *.log
  ofn.lpstrFile     = path;
  ofn.nMaxFile      = MAX_PATH;
  ofn.lpstrDefExt   = kLogSaveExt; // Added when no extension is typed
  ofn.Flags         = OFN_OVERWRITEPROMPT | OFN_PATHMUSTEXIST | OFN_HIDEREADONLY | OFN_NOCHANGEDIR;
  if (!GetSaveFileNameW(&ofn)) {
    return; // Cancelled
  }
  if (!SaveLogToFile(path)) {
    std::wostringstream wostr;
    wostr << L"Could not save the log to" << std::endl
          << path << std::endl
          << L"(error " << GetLastError() << L")";
    ErrorBox(hWnd, L"Save As", wostr.str());
  }
}

static void RefreshLog(bool refresh) {
  // The tests take a moment on a slow machine; show we're busy.
  HCURSOR hOldCursor = SetCursor(LoadCursorW(nullptr, IDC_WAIT));
  BeginLogUpdate();
  ClearLog();
  if (RunDetection(refresh)) {
    RunTests();
  }
  if (is_on_wine && !winever.empty()) {
    LogLine();
    LogLine(L"  Running on Wine " + WidenAscii(winever), kLogDimColor);
  }
  EndLogUpdate(/*scroll_to_top=*/true);
  SetCursor(hOldCursor);
}
