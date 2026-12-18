#ifndef SIMDTEST_UTILS_H_
#define SIMDTEST_UTILS_H_

#include "constants.h"
#include "framework.h"

// CLI flags. Set by ParseCommandLine so --version / --help can short-circuit
// wWinMain before the window is created.
extern bool g_show_version;
extern bool g_show_help;
// --no-avx: stop the tests at the SSE family, never executing anything that is
// VEX/EVEX encoded (AVX and newer), even when the CPU and OS support it.
// Detection still reports everything.
extern bool g_no_avx;

/* ---------------------------------- Log ----------------------------------- */

// Creates the log control as a child filling `hWndParent`'s client area: a
// read-only RichEdit when riched20.dll is available, otherwise a plain
// multiline EDIT (same text, no colors). Returns nullptr on failure. The
// control and its font are owned here; call DestroyLogControl on WM_DESTROY.
HWND CreateLogControl(HWND hWndParent, HINSTANCE hInst, int id);

// Frees what CreateLogControl allocated (font, RichEdit DLL).
void DestroyLogControl();

// Whether the log control is a RichEdit (i.e. whether colors are shown).
bool IsLogRichEdit();

// Appends text to the end of the log in the given color. No newline is added.
void LogAppend(const std::wstring& text, COLORREF color = kLogTextColor);

// Appends text plus a newline.
void LogLine(const std::wstring& text = std::wstring(), COLORREF color = kLogTextColor);

// Appends a section header: a blank line, the title, and an underline.
void LogHeader(const std::wstring& title);

// Appends a "  Label ......... value" row, the dots padding the label out to a
// fixed column so the values line up. `color` applies to the value only.
void LogField(const std::wstring& label, const std::wstring& value,
              COLORREF color = kLogValueColor);

// Appends just the "  Label ......... " part of a LogField row, for rows whose
// value is built from several differently colored pieces.
void LogFieldLabel(const std::wstring& label);

// Bracket a burst of Log* calls with these: redraw is held off in between so
// the control doesn't repaint (and visibly scroll) once per appended run.
// EndLogUpdate leaves the view at the top when `scroll_to_top`, else the end.
void BeginLogUpdate();
void EndLogUpdate(bool scroll_to_top);

// Empties the log.
void ClearLog();

// Whether the log has any text in it.
bool LogHasText();

// Monochrome mode: all text in one green, like a green phosphor CRT. Applies to
// what is already in the log as well as to what is appended from then on, and
// switching it off brings the colors back.
bool IsLogMonochrome();
void SetLogMonochrome(bool monochrome);

// Writes the whole log to `path` as UTF-16 (little endian, with a byte order
// mark) text with CR LF line ends, which Notepad opens on any Windows version.
// An existing file is replaced. Returns false on failure, with GetLastError set.
bool SaveLogToFile(const std::wstring& path);

// Whether any text in the log is selected.
bool LogHasSelection();

// Copies the log to the clipboard as text: just the selected text with
// `selection_only`, otherwise the whole log. The user's selection is left as
// it was either way. Returns false when there was nothing to copy (an empty
// log, or no selection when only the selection was asked for).
bool CopyLogToClipboard(bool selection_only);

// Paints the plain EDIT fallback light-on-black to match the RichEdit. Call
// from WM_CTLCOLORSTATIC / WM_CTLCOLOREDIT; returns nullptr when `hWndCtl`
// isn't the fallback log (the caller should then defer to DefWindowProc).
HBRUSH OnLogCtlColor(HDC hdc, HWND hWndCtl);

/* --------------------------------- Common --------------------------------- */

// Gets the desired font at the specified size (in pixels). Face name
// defaults to Tahoma. `fixed_pitch` asks for a monospace font, which also
// keeps the fallback monospace when the face isn't installed. Caller owns
// the returned HFONT and must DeleteObject it when done. Returns nullptr
// on failure.
HFONT GetFont(int size,
              std::wstring font = L"Tahoma",
              bool italic       = false,
              bool fixed_pitch  = false);

// Helper functions for MessageBoxW
bool InfoBox(HWND hWnd, const std::wstring& title, const std::wstring& message);

bool WarnBox(HWND hWnd, const std::wstring& title, const std::wstring& message);

bool ErrorBox(HWND hWnd, const std::wstring& title, const std::wstring& message);

// Gets version as human readable wstring.
const std::wstring GetVersionString();

// Returns APP_NAME as wstring, for easier usage.
const std::wstring GetAppName();

// Welcome message, the first thing in the log
const std::wstring GetWelcomeMessage();

// The --help text, listing the recognised flags.
const std::wstring GetUsageMessage();

// Walks the wchar_t argv produced by CommandLineToArgvW and flips
// g_show_version / g_show_help / g_no_avx when the user passed them. Returns false only
// when argv itself is null.
bool ParseCommandLine(int argc, LPWSTR argv[]);

// Centers `hWnd` on screen. When `multimon` is true, uses
// MonitorFromWindow + GetMonitorInfo so the window centres inside the
// work area (minus the taskbar) of whichever monitor it currently sits
// on. When false (or when running on NT4 where the multimon APIs don't
// exist), falls back to the primary display's full desktop rect.
// Returns false on failure.
bool CenterWindowOnScreen(HWND hWnd, bool multimon);

// Gets the real NT version of the host system; ported from winwrap's function
// of the same name. Returns it in the format _WIN32_WINNT takes, so 0x0501 on
// XP, or 0 if it cannot be determined. Unaffected by the compatibility mode tab
// and by the manifest based lying GetVersionEx does from Windows 8.1 on.
// Unlike winwrap's, this one can also hand back the build number (e.g. 2600).
uint32_t GetRealNTVersion(DWORD* outBuild = nullptr);

// The above as readable text: "NT 5.1.2600", or "Unknown".
const std::wstring GetNtVersionString();

// Gets if program is running on Wine, with optional string to get version.
bool IsRunningOnWine(std::string* outWineVer = nullptr);

// Widens a plain ASCII string (e.g. the Wine version) for display.
const std::wstring WidenAscii(const std::string& in);

#endif // SIMDTEST_UTILS_H_
