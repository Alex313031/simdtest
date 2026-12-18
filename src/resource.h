// {{NO_DEPENDENCIES}}
// For #define-ing static resources for resource script file(s).
// Used by simdtest.rc
//
// ID range map (keep new entries inside their range):
//   100-119  IDI_*  Icons
//   120-129  IDR_*  Main program resource (menu / accelerators)
//   130-149  IDD_*  Dialogs
//   200-299  IDM_*  Menu commands
//   300-399  IDC_*  Child control IDs, grouped by logical role

// clang-format off

/* Icons (100-119) */
#define IDI_MAIN                101 /* 32x32 icon, also scaled for the 16x16 one */

/* Main application resource - also used to attach menu */
#define IDR_MAIN                120

/* Dialogs (130-149) */
#define IDD_ABOUTDLG            130 // About Dialog

/* Menu items (200-299) */
#define IDM_ABOUT               200 // About dialog
#define IDM_EXIT                201 // Exit immediately
#define IDM_HELP                203 // Opens help
#define IDM_REFRESH             204 // Clear the log and re-run CPU detection
#define IDM_COPYALL             205 // Copy the whole log to the clipboard
#define IDM_CLEAR               206 // Clear the log
#define IDM_COPY                207 // Copy the selected text to the clipboard
#define IDM_SAVEAS              208 // Save the log to a file
#define IDM_MONOCHROME          209 // Toggle the all green log

/* Child control IDs (300-399) */
#define IDC_LOG                 300 // The (rich) edit control everything is logged to

// For resources to be loaded without an ID from the system.
#ifndef IDC_STATIC
 #define IDC_STATIC             -1
#endif // IDC_STATIC

// clang-format on
