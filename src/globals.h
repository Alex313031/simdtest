#ifndef SIMDTEST_GLOBALS_H_
#define SIMDTEST_GLOBALS_H_

#include "framework.h"

// Main client width/height
extern int cxClient;
extern int cyClient;

extern HINSTANCE g_hInstance; // This program instance, everything descends from this

extern HWND mainHwnd; // Our main window handle

extern HWND hLogEdit; // The (rich) edit control everything is logged to

extern bool is_on_wine;

#endif // SIMDTEST_GLOBALS_H_
