#ifndef SIMDTEST_CONSTANTS_H_
#define SIMDTEST_CONSTANTS_H_

#include "framework.h"

// Color constants
#define RGB_BLACK   RGB(0, 0, 0)
#define RGB_WHITE   RGB(255, 255, 255)
#define RGB_GREY    RGB(128, 128, 128)
#define RGB_LTGREY  RGB(192, 192, 192)
#define RGB_RED     RGB(255, 80, 80)
#define RGB_GREEN   RGB(0, 255, 0)
#define RGB_YELLOW  RGB(255, 255, 0)
#define RGB_CYAN    RGB(0, 255, 255)

// Log colors: a console-like light-on-black scheme.
inline constexpr COLORREF kLogBkgColor     = RGB_BLACK;  // Log background
inline constexpr COLORREF kLogTextColor    = RGB_LTGREY; // Plain text
inline constexpr COLORREF kLogHeaderColor  = RGB_CYAN;   // Section headers
inline constexpr COLORREF kLogValueColor   = RGB_WHITE;  // Values next to their labels
inline constexpr COLORREF kLogGoodColor    = RGB_GREEN;  // Supported / passed
inline constexpr COLORREF kLogWarnColor    = RGB_YELLOW; // There, but not usable
inline constexpr COLORREF kLogBadColor     = RGB_RED;    // Unsupported / failed
inline constexpr COLORREF kLogDimColor     = RGB_GREY;   // De-emphasized
// The one color of all text in monochrome mode: a green phosphor CRT.
inline constexpr COLORREF kLogMonoColor    = RGB_GREEN;

// Log font: monospace so the columns line up. Lucida Console ships with every
// Windows since NT 4.0; size is in points.
inline constexpr wchar_t kLogFontFace[] = L"Lucida Console";
inline constexpr int kLogFontPoints     = 10;

// How much text the log may hold. A rich edit's default limit is only 64K.
inline constexpr LONG kLogTextLimit = 4 * 1024 * 1024;

// Save As: the name offered, the extension added when none is typed, and the
// file type list (pairs of description and pattern, each NUL terminated).
inline constexpr wchar_t kLogSaveName[]   = L"simdtest.log";
inline constexpr wchar_t kLogSaveExt[]    = L"log";
inline constexpr wchar_t kLogSaveFilter[] =
    L"Log files (*.log)\0*.log\0Text files (*.txt)\0*.txt\0All files (*.*)\0*.*\0";

// How many times each instruction test routine is called for its timing.
inline constexpr unsigned int kTestIterations = 10000000u; // 10 million

// Names of the system DLLs we dynamically resolve symbols from. Centralized
// so a typo only has to be fixed once and so call sites read by intent
// (kNtDll) rather than literal ("ntdll.dll").
inline constexpr wchar_t kNtDll[]       = L"ntdll.dll";
inline constexpr wchar_t kKernel32Dll[] = L"kernel32.dll";
inline constexpr wchar_t kUser32Dll[]   = L"user32.dll";
inline constexpr wchar_t kPowrProfDll[] = L"powrprof.dll";
inline constexpr wchar_t kRichEditDll[] = L"riched20.dll"; // RichEdit 2.0/3.0, Windows 98+

// Default desired outer window size at startup.
inline constexpr INT CW_WIDTH  = 600;
inline constexpr INT CW_HEIGHT = 600;

// Min window size
inline constexpr INT CW_MINWIDTH  = 300;
inline constexpr INT CW_MINHEIGHT = 300;

// Child window style
inline constexpr DWORD dwCHILD = WS_CHILD | WS_VISIBLE;

#endif // SIMDTEST_CONSTANTS_H_
