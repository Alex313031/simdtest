#ifndef SIMDTEST_FRAMEWORK_H_
#define SIMDTEST_FRAMEWORK_H_

// clang-format off
#include "version.h" // Keep this at the top!

// Use std::min / std::max, instead of the Win32-specific MIN/MAX.
#ifndef NOMINMAX
 #define NOMINMAX
#endif

// On MSVC, <windows.h> defines a small subset of NTSTATUS codes, which then
// conflict with the full set in <ntstatus.h>. WIN32_NO_STATUS suppresses those
// definitions so <ntstatus.h> can own them without redefinition errors.
// MinGW handles this automatically, so the guard is MSVC-only.
#ifdef _MSC_VER
 #define WIN32_NO_STATUS
#endif
#include <windows.h> // Main Windows header
#ifdef _MSC_VER
 #undef WIN32_NO_STATUS
#endif
#include <commctrl.h> // Common Controls
#include <commdlg.h>  // GetSaveFileNameW
#include <richedit.h> // RichEdit: the colored log control
#include <shellapi.h> // CommandLineToArgvW
#include <ntstatus.h> // Full NTSTATUS codes (e.g. STATUS_SUCCESS)

// C++ STL Headers
#include <cstdint>  // uint32_t / uint64_t (CPUID registers, XCR0)
#include <cwchar>   // wcscmp
#include <iomanip>  // std::setw / std::setfill
#include <sstream>  // std::wostringstream
#include <string>   // std::string / std::wstring
#include <vector>   // Vector storage

#ifndef __cplusplus
 #error APP_NAME requires a C++ compiler
#endif // !__cplusplus

#if __cplusplus < 201103L
 // For old compilers without constexpr or inline
 #if !defined(__cpp_constexpr)
  #define constexpr const
 #endif // constexpr
 #define inline
#endif // __cplusplus < 201103L

// clang-format on

// Alias
#ifndef __FUNC__
 #define __FUNC__ __func__
#endif // !__FUNC__

// Convert compiler defines to usable bools
inline constexpr bool is_dcheck =
#ifdef DCHECK_ON
    true;
#else
    false;
#endif // DCHECK_ON

inline constexpr bool is_debug =
#if defined(DEBUG) || defined(_DEBUG)
    true;
#else
    false;
#endif // DEBUG || _DEBUG

// Universal pre-processer check for x86_64 arch is nonexistant. Make our own.
// clang-format off
inline constexpr bool is_x64 =
#if defined(__x86_64__) || defined(_M_X64) || defined(_M_AMD64)
    true;
 #define IS_X64
#else
    false;
 #define IS_X86
#endif // defined(__x86_64__) || defined(_M_X64) || defined(_M_AMD64)
// clang-format on

// Sanity check of above
#if defined(IS_X86) && defined(IS_X64)
 #error IS_X86 and IS_X64 both defined!
#endif

#endif // SIMDTEST_FRAMEWORK_H_
