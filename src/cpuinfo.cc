// Copyright (c) 2026 Alex313031

// CPU model and capabilities info (SIMD level, Cache, Clock Speed)

#include "cpuinfo.h"

#include "constants.h"

// CPUID is accessed through compiler intrinsics so the same code builds on 32-
// and 64-bit MSVC and GCC/MinGW (MSVC forbids inline asm on x64, and the GCC
// <cpuid.h> macros correctly preserve EBX under 32-bit PIC):
//   MSVC            -> __cpuid / __cpuidex            (<intrin.h>)
//   GCC/Clang/MinGW -> __cpuid_count / __get_cpuid_max (<cpuid.h>)
// NOTE: Nothing in this file may be compiled to use anything newer than the
// build's baseline instruction set - it is what decides whether the rest is safe.
#if defined(_MSC_VER) && !defined(__clang__)
 #include <intrin.h>
#endif
#if defined(__clang__) || defined(__MINGW32__) || !defined(_MSC_VER)
 #include <cpuid.h>
#endif

/* ------------------------------ Static state ------------------------------ */

// XCR0 bits the OS must have enabled for AVX state to survive context switches:
// bit 1 (SSE/XMM state) and bit 2 (AVX/YMM state).
static constexpr uint64_t kXcr0AvxMask = 0x6u;

// AVX-512 additionally needs bit 5 (opmask k0-k7), bit 6 (upper halves of
// ZMM0-15) and bit 7 (ZMM16-31), on top of the AVX (XMM+YMM) bits.
static constexpr uint64_t kXcr0Avx512Mask = 0xE6u;

// CPUID.1 bits that aren't "features" in the listing sense, but that the OS
// support checks need.
static constexpr unsigned int kEdxFxsrBit    = 24u; // CPUID.1:EDX[24] - FXSAVE/FXRSTOR
static constexpr unsigned int kEcxXsaveBit   = 26u; // CPUID.1:ECX[26] - XSAVE/XRSTOR
static constexpr unsigned int kEcxOsxsaveBit = 27u; // CPUID.1:ECX[27] - OS enabled XSAVE
static constexpr unsigned int kEcxHypervBit  = 31u; // CPUID.1:ECX[31] - running under a hypervisor
static constexpr unsigned int kEdxLongMode   = 29u; // CPUID.80000001h:EDX[29] - Long mode (x64)

// AVX10 version lives in its own leaf: CPUID.24h.0:EBX[7:0].
static constexpr uint32_t kAvx10Leaf = 0x24u;

// Deterministic cache parameter leaves: 4 on Intel, 8000001Dh on AMD (same layout).
static constexpr uint32_t kIntelCacheLeaf = 0x4u;
static constexpr uint32_t kAmdCacheLeaf   = 0x8000001Du;

// CallNtPowerInformation's ProcessorInformation level, and the struct it fills
// (one per logical processor). Neither is reliably declared by every SDK, so
// both are spelled out here under our own names.
static constexpr int kProcessorInformationLevel = 11;
struct PROCESSOR_POWER_INFO {
  ULONG Number;
  ULONG MaxMhz;
  ULONG CurrentMhz;
  ULONG MhzLimit;
  ULONG MaxIdleState;
  ULONG CurrentIdleState;
};

// Registry fallback for the clock speed, for when powrprof.dll can't tell us.
static constexpr wchar_t kCpuRegKey[] = L"HARDWARE\\DESCRIPTION\\System\\CentralProcessor\\0";
static constexpr wchar_t kCpuRegMhz[] = L"~MHz";

// For mapping reported vendor strings to CPU_VENDOR id
struct VendorMap {
  const char* raw;
  int vendor;
  const wchar_t* name;
};

// Anything not listed here falls through to VENDOR_UNKNOWN.
static const VendorMap kVendors[] = {
    {"GenuineIntel", VENDOR_INTEL,     kIntelBrand},
    {"AuthenticAMD", VENDOR_AMD,       kAmdBrand},
    {"AMDisbetter!", VENDOR_AMD,       kAmdBrand}, // Early K5 engineering samples
    {"HygonGenuine", VENDOR_HYGON,     kHygonBrand},
    {"CyrixInstead", VENDOR_CYRIX,     kCyrixBrand},
    {"Geode by NSC", VENDOR_CYRIX,     kCyrixBrand},
    {"VIA VIA VIA ", VENDOR_VIA,       kViaBrand},
    {"  Shanghai  ", VENDOR_ZHAOXIN,   kZhaoxinBrand},
    {"CentaurHauls", VENDOR_CENTAUR,   kCentaurBrand},
    {"GenuineTMx86", VENDOR_TRANSMETA, kTransBrand},
    {"TransmetaCPU", VENDOR_TRANSMETA, kTransBrand},
};

// Where a feature's CPUID bit lives, and what it takes to run it.
struct FeatureDesc {
  CPU_FEATURE feature;  // Must equal the entry's index in kFeatureTable
  const wchar_t* name;  // Display name
  FEATURE_GROUP group;  // Listing section
  OS_STATE os_state;    // Register state the OS has to manage
  uint32_t leaf;        // CPUID leaf
  uint32_t subleaf;     // CPUID subleaf (ECX input)
  unsigned int reg;     // CPUID_EAX .. CPUID_EDX
  unsigned int bit;     // Bit index in that register
};

// clang-format off
// One row per CPU_FEATURE, in enum order.
// NOTE: BMI1/BMI2 are VEX encoded but only touch general purpose registers, so
// unlike the rest of the AVX-era sets they need no YMM state from the OS.
static const FeatureDesc kFeatureTable[] = {
    /* Legacy */
    {FEATURE_X87,             L"x87 FPU",          GROUP_LEGACY, OS_STATE_NONE,   0x00000001u, 0u, CPUID_EDX,  0u},
    {FEATURE_CMOV,            L"CMOV",             GROUP_LEGACY, OS_STATE_NONE,   0x00000001u, 0u, CPUID_EDX, 15u},
    {FEATURE_MMX,             L"MMX",              GROUP_LEGACY, OS_STATE_NONE,   0x00000001u, 0u, CPUID_EDX, 23u},
    {FEATURE_MMXEXT,          L"MMX+ (AMD)",       GROUP_LEGACY, OS_STATE_NONE,   0x80000001u, 0u, CPUID_EDX, 22u},
    {FEATURE_3DNOW,           L"3DNow!",           GROUP_LEGACY, OS_STATE_NONE,   0x80000001u, 0u, CPUID_EDX, 31u},
    {FEATURE_3DNOWEXT,        L"3DNow!+",          GROUP_LEGACY, OS_STATE_NONE,   0x80000001u, 0u, CPUID_EDX, 30u},
    /* SSE family */
    {FEATURE_SSE,             L"SSE",              GROUP_SSE,    OS_STATE_SSE,    0x00000001u, 0u, CPUID_EDX, 25u},
    {FEATURE_SSE2,            L"SSE2",             GROUP_SSE,    OS_STATE_SSE,    0x00000001u, 0u, CPUID_EDX, 26u},
    {FEATURE_SSE3,            L"SSE3",             GROUP_SSE,    OS_STATE_SSE,    0x00000001u, 0u, CPUID_ECX,  0u},
    {FEATURE_SSSE3,           L"SSSE3",            GROUP_SSE,    OS_STATE_SSE,    0x00000001u, 0u, CPUID_ECX,  9u},
    {FEATURE_SSE41,           L"SSE4.1",           GROUP_SSE,    OS_STATE_SSE,    0x00000001u, 0u, CPUID_ECX, 19u},
    {FEATURE_SSE42,           L"SSE4.2",           GROUP_SSE,    OS_STATE_SSE,    0x00000001u, 0u, CPUID_ECX, 20u},
    {FEATURE_SSE4A,           L"SSE4A (AMD)",      GROUP_SSE,    OS_STATE_SSE,    0x80000001u, 0u, CPUID_ECX,  6u},
    {FEATURE_POPCNT,          L"POPCNT",           GROUP_SSE,    OS_STATE_NONE,   0x00000001u, 0u, CPUID_ECX, 23u},
    {FEATURE_LZCNT,           L"LZCNT (ABM)",      GROUP_SSE,    OS_STATE_NONE,   0x80000001u, 0u, CPUID_ECX,  5u},
    {FEATURE_AES,             L"AES-NI",           GROUP_SSE,    OS_STATE_SSE,    0x00000001u, 0u, CPUID_ECX, 25u},
    {FEATURE_PCLMULQDQ,       L"PCLMULQDQ",        GROUP_SSE,    OS_STATE_SSE,    0x00000001u, 0u, CPUID_ECX,  1u},
    {FEATURE_SHA,             L"SHA",              GROUP_SSE,    OS_STATE_SSE,    0x00000007u, 0u, CPUID_EBX, 29u},
    {FEATURE_GFNI,            L"GFNI",             GROUP_SSE,    OS_STATE_SSE,    0x00000007u, 0u, CPUID_ECX,  8u},
    /* AVX family */
    {FEATURE_AVX,             L"AVX",              GROUP_AVX,    OS_STATE_AVX,    0x00000001u, 0u, CPUID_ECX, 28u},
    {FEATURE_F16C,            L"F16C",             GROUP_AVX,    OS_STATE_AVX,    0x00000001u, 0u, CPUID_ECX, 29u},
    {FEATURE_FMA3,            L"FMA3",             GROUP_AVX,    OS_STATE_AVX,    0x00000001u, 0u, CPUID_ECX, 12u},
    {FEATURE_FMA4,            L"FMA4 (AMD)",       GROUP_AVX,    OS_STATE_AVX,    0x80000001u, 0u, CPUID_ECX, 16u},
    {FEATURE_XOP,             L"XOP (AMD)",        GROUP_AVX,    OS_STATE_AVX,    0x80000001u, 0u, CPUID_ECX, 11u},
    {FEATURE_AVX2,            L"AVX2",             GROUP_AVX,    OS_STATE_AVX,    0x00000007u, 0u, CPUID_EBX,  5u},
    {FEATURE_BMI1,            L"BMI1",             GROUP_AVX,    OS_STATE_NONE,   0x00000007u, 0u, CPUID_EBX,  3u},
    {FEATURE_BMI2,            L"BMI2",             GROUP_AVX,    OS_STATE_NONE,   0x00000007u, 0u, CPUID_EBX,  8u},
    {FEATURE_VAES,            L"VAES",             GROUP_AVX,    OS_STATE_AVX,    0x00000007u, 0u, CPUID_ECX,  9u},
    {FEATURE_VPCLMULQDQ,      L"VPCLMULQDQ",       GROUP_AVX,    OS_STATE_AVX,    0x00000007u, 0u, CPUID_ECX, 10u},
    {FEATURE_AVX_VNNI,        L"AVX-VNNI",         GROUP_AVX,    OS_STATE_AVX,    0x00000007u, 1u, CPUID_EAX,  4u},
    /* AVX-512 family */
    {FEATURE_AVX512F,         L"AVX-512 F",        GROUP_AVX512, OS_STATE_AVX512, 0x00000007u, 0u, CPUID_EBX, 16u},
    {FEATURE_AVX512CD,        L"AVX-512 CD",       GROUP_AVX512, OS_STATE_AVX512, 0x00000007u, 0u, CPUID_EBX, 28u},
    {FEATURE_AVX512DQ,        L"AVX-512 DQ",       GROUP_AVX512, OS_STATE_AVX512, 0x00000007u, 0u, CPUID_EBX, 17u},
    {FEATURE_AVX512BW,        L"AVX-512 BW",       GROUP_AVX512, OS_STATE_AVX512, 0x00000007u, 0u, CPUID_EBX, 30u},
    {FEATURE_AVX512VL,        L"AVX-512 VL",       GROUP_AVX512, OS_STATE_AVX512, 0x00000007u, 0u, CPUID_EBX, 31u},
    {FEATURE_AVX512IFMA,      L"AVX-512 IFMA",     GROUP_AVX512, OS_STATE_AVX512, 0x00000007u, 0u, CPUID_EBX, 21u},
    {FEATURE_AVX512VBMI,      L"AVX-512 VBMI",     GROUP_AVX512, OS_STATE_AVX512, 0x00000007u, 0u, CPUID_ECX,  1u},
    {FEATURE_AVX512VBMI2,     L"AVX-512 VBMI2",    GROUP_AVX512, OS_STATE_AVX512, 0x00000007u, 0u, CPUID_ECX,  6u},
    {FEATURE_AVX512VNNI,      L"AVX-512 VNNI",     GROUP_AVX512, OS_STATE_AVX512, 0x00000007u, 0u, CPUID_ECX, 11u},
    {FEATURE_AVX512BITALG,    L"AVX-512 BITALG",   GROUP_AVX512, OS_STATE_AVX512, 0x00000007u, 0u, CPUID_ECX, 12u},
    {FEATURE_AVX512VPOPCNTDQ, L"AVX-512 VPOPCNTDQ", GROUP_AVX512, OS_STATE_AVX512, 0x00000007u, 0u, CPUID_ECX, 14u},
    {FEATURE_AVX512BF16,      L"AVX-512 BF16",     GROUP_AVX512, OS_STATE_AVX512, 0x00000007u, 1u, CPUID_EAX,  5u},
    {FEATURE_AVX512FP16,      L"AVX-512 FP16",     GROUP_AVX512, OS_STATE_AVX512, 0x00000007u, 0u, CPUID_EDX, 23u},
    {FEATURE_AVX10,           L"AVX10",            GROUP_AVX512, OS_STATE_AVX512, 0x00000007u, 1u, CPUID_EDX, 19u},
};
// clang-format on

static_assert(sizeof(kFeatureTable) / sizeof(kFeatureTable[0]) == FEATURE_COUNT,
              "kFeatureTable is out of sync with CPU_FEATURE!");

static const wchar_t* const kSourceNames[] = {
    L"None",                                  // SOURCE_NONE
    L"OS (GetLogicalProcessorInformationEx)", // SOURCE_OS_EX
    L"OS (GetLogicalProcessorInformation)",   // SOURCE_OS_LEGACY
    L"OS (GetNativeSystemInfo)",              // SOURCE_OS_COUNT
    L"CPUID",                                 // SOURCE_CPUID
    L"OS + CPUID",                            // SOURCE_OS_AND_CPUID
    L"OS (CallNtPowerInformation)",           // SOURCE_POWER_API
    L"Registry",                              // SOURCE_REGISTRY
};
static_assert(sizeof(kSourceNames) / sizeof(kSourceNames[0]) == SOURCE_COUNT,
              "kSourceNames must have one name per INFO_SOURCE");

static const wchar_t* const kGroupNames[] = {
    L"Legacy",
    L"SSE",
    L"AVX",
    L"AVX-512",
};

static_assert(sizeof(kGroupNames) / sizeof(kGroupNames[0]) == GROUP_COUNT,
              "kGroupNames is out of sync with FEATURE_GROUP");

// The cached detection result behind GetCpuInfo() / RefreshCpuInfo().
static CPU_INFO s_cpu_info   = {};
static bool s_cpu_info_valid = false;

/* -------------------------- Forward declarations -------------------------- */

static void FillRegInfo(uint32_t leaf, uint32_t subleaf, uint32_t regs[4]);
static uint32_t GetLeafCount(uint32_t base);
static bool ReadLeaf(const CPU_INFO& info, uint32_t leaf, uint32_t subleaf, uint32_t regs[4]);
static uint64_t ReadXcr0();
static void WidenString(wchar_t* out, const char* in, size_t count, bool trim);
static bool OsSupportsSse();
static DWORD GetLogicalProcessorCount();
static void DetectClockSpeed(CPU_INFO* info);
static void DetectTopology(const CPU_INFO& info, CPU_TOPOLOGY* topo);

/* ------------------------------- Functions -------------------------------- */

// Returns bit `bit_index` of `value` as a bool.
static inline bool BitCheck(uint32_t value, unsigned int bit_index) {
  return ((value >> bit_index) & 1u) != 0u;
}

// Fills regs[4] = {EAX, EBX, ECX, EDX} for the given CPUID leaf/subleaf.
static void FillRegInfo(uint32_t leaf, uint32_t subleaf, uint32_t regs[4]) {
#if defined(_MSC_VER) && !defined(__clang__)
  int signed_regs[4];
  __cpuidex(signed_regs, static_cast<int>(leaf), static_cast<int>(subleaf));
  regs[CPUID_EAX] = static_cast<uint32_t>(signed_regs[CPUID_EAX]);
  regs[CPUID_EBX] = static_cast<uint32_t>(signed_regs[CPUID_EBX]);
  regs[CPUID_ECX] = static_cast<uint32_t>(signed_regs[CPUID_ECX]);
  regs[CPUID_EDX] = static_cast<uint32_t>(signed_regs[CPUID_EDX]);
#else
  unsigned int eax = 0u, ebx = 0u, ecx = 0u, edx = 0u;
  __cpuid_count(leaf, subleaf, eax, ebx, ecx, edx);
  regs[CPUID_EAX] = eax;
  regs[CPUID_EBX] = ebx;
  regs[CPUID_ECX] = ecx;
  regs[CPUID_EDX] = edx;
#endif
}

// Highest supported leaf for a CPUID range base (0 for standard, 0x80000000 for
// extended). Returns 0 if the range / CPUID itself is unavailable.
static uint32_t GetLeafCount(uint32_t base) {
#if defined(_MSC_VER) && !defined(__clang__)
  uint32_t regs[4];
  FillRegInfo(base, 0u, regs);
  // EAX < base means the range is not implemented.
  return regs[CPUID_EAX] >= base ? regs[CPUID_EAX] : 0u;
#else
  // __get_cpuid_max also performs the CPUID-presence check on 32-bit and
  // returns 0 when CPUID is unsupported.
  return __get_cpuid_max(base, nullptr);
#endif
}

// Range-checked CPUID read. Asking a CPU for a leaf above its maximum returns
// the data of its highest basic leaf (Intel) rather than zeros, which would
// make feature bits appear out of thin air - so every table lookup goes through
// here. Returns false (and zeroes regs) when the leaf/subleaf doesn't exist.
static bool ReadLeaf(const CPU_INFO& info, uint32_t leaf, uint32_t subleaf, uint32_t regs[4]) {
  regs[CPUID_EAX] = regs[CPUID_EBX] = regs[CPUID_ECX] = regs[CPUID_EDX] = 0u;
  if (!info.has_cpuid) {
    return false;
  }
  const bool is_ext      = leaf >= CPUID_EXT_BASE;
  const uint32_t max_leaf = is_ext ? info.max_ext_leaf : info.max_basic_leaf;
  if (leaf > max_leaf) {
    return false;
  }
  // Leaf 7 reports its own highest subleaf in subleaf 0's EAX.
  if (leaf == 7u && subleaf > 0u) {
    uint32_t leaf7[4];
    FillRegInfo(7u, 0u, leaf7);
    if (subleaf > leaf7[CPUID_EAX]) {
      return false;
    }
  }
  FillRegInfo(leaf, subleaf, regs);
  return true;
}

// Reads extended control register XCR0 via XGETBV. ONLY call this when CPUID
// reports OSXSAVE (CPUID.1:ECX[27]); executing XGETBV otherwise faults (#UD).
static uint64_t ReadXcr0() {
#if defined(_MSC_VER) && !defined(__clang__)
  return _xgetbv(0);
#else
  uint32_t eax = 0u, edx = 0u;
  // XGETBV with ECX=0. Emitted as raw bytes so it assembles without -mxsave.
  __asm__ volatile(".byte 0x0f, 0x01, 0xd0" : "=a"(eax), "=d"(edx) : "c"(0u));
  return (static_cast<uint64_t>(edx) << 32) | eax;
#endif
}

// Copies `count` ASCII bytes of a CPUID string into a wide buffer of at least
// count + 1 chars. Stops at an embedded NUL; `trim` drops the leading and
// trailing padding spaces that model strings commonly carry.
static void WidenString(wchar_t* out, const char* in, size_t count, bool trim) {
  size_t start = 0u;
  size_t end   = 0u;
  while (end < count && in[end] != '\0') {
    ++end;
  }
  if (trim) {
    while (start < end && in[start] == ' ') {
      ++start;
    }
    while (end > start && in[end - 1u] == ' ') {
      --end;
    }
  }
  size_t pos = 0u;
  for (size_t i = start; i < end; ++i) {
    out[pos++] = static_cast<wchar_t>(static_cast<unsigned char>(in[i]));
  }
  out[pos] = L'\0';
}

// SSE OS-enablement (CR4.OSFXSR) is not exposed via CPUID, so ask Windows.
// IsProcessorFeaturePresent reports CPU and OS support together; it is absent on
// NT 4.0, where SSE state is never OS-saved, so a missing export maps to false.
static bool OsSupportsSse() {
#ifdef IS_X64
  return true; // SSE2 is part of the x64 ABI, the OS can't not support it.
#else
  typedef BOOL(WINAPI * FnIsProcessorFeaturePresent)(DWORD);
  const FnIsProcessorFeaturePresent pfn = reinterpret_cast<FnIsProcessorFeaturePresent>(
      GetProcAddress(GetModuleHandleW(kKernel32Dll), "IsProcessorFeaturePresent"));
  return pfn != nullptr && pfn(PF_XMMI_INSTRUCTIONS_AVAILABLE) != FALSE;
#endif
}

// Returns the OS-reported logical processor count (native count via
// GetNativeSystemInfo on XP+, GetSystemInfo otherwise); always at least 1.
static DWORD GetLogicalProcessorCount() {
  typedef void(WINAPI * FnGetNativeSystemInfo)(LPSYSTEM_INFO);
  const FnGetNativeSystemInfo pfn = reinterpret_cast<FnGetNativeSystemInfo>(
      GetProcAddress(GetModuleHandleW(kKernel32Dll), "GetNativeSystemInfo"));
  SYSTEM_INFO system_info = {};
  if (pfn != nullptr) {
    pfn(&system_info);
  } else {
    GetSystemInfo(&system_info);
  }
  return (system_info.dwNumberOfProcessors > 0u) ? system_info.dwNumberOfProcessors : 1u;
}

/* ------------------------------ Clock speed ------------------------------- */

// Preferred: CallNtPowerInformation, which knows both the rated and the current
// speed. Resolved dynamically rather than statically imported, so the .exe still
// loads on systems where powrprof.dll lacks it.
//
// The buffer has to hold one entry per processor the OS runs, or the call fails
// with STATUS_BUFFER_TOO_SMALL; a larger one is fine, the extra entries are just
// left zeroed. So `num_cores` may be an over-estimate, and entries without a
// rated speed are not counted.
static bool QueryPowerInfoMhz(unsigned int num_cores, unsigned long* max, unsigned long* current) {
  typedef LONG(WINAPI * FnCallNtPowerInformation)(int, PVOID, ULONG, PVOID, ULONG);
  // powrprof.dll is not always mapped, so LoadLibrary (not GetModuleHandle).
  HMODULE hPowrProf = LoadLibraryW(kPowrProfDll);
  if (hPowrProf == nullptr) {
    return false;
  }
  bool success                       = false;
  const FnCallNtPowerInformation pfn = reinterpret_cast<FnCallNtPowerInformation>(
      GetProcAddress(hPowrProf, "CallNtPowerInformation"));
  if (pfn != nullptr && num_cores > 0u) {
    std::vector<PROCESSOR_POWER_INFO> power_info(num_cores);
    const LONG status =
        pfn(kProcessorInformationLevel, nullptr, 0u, &power_info[0],
            static_cast<ULONG>(sizeof(PROCESSOR_POWER_INFO) * power_info.size()));
    if (status == STATUS_SUCCESS) {
      // Cores can be clocked independently (and P/E cores are rated differently),
      // so report the fastest rating and the average of what they run at now.
      ULONG max_mhz            = 0u;
      unsigned long long total = 0u;
      unsigned int filled      = 0u;
      for (size_t i = 0u; i < power_info.size(); ++i) {
        if (power_info[i].MaxMhz == 0u) {
          continue; // Not a processor the OS filled in.
        }
        if (power_info[i].MaxMhz > max_mhz) {
          max_mhz = power_info[i].MaxMhz;
        }
        total += power_info[i].CurrentMhz;
        ++filled;
      }
      if (filled > 0u) {
        *max     = max_mhz;
        *current = static_cast<unsigned long>(total / filled);
        success  = true;
      }
    }
  }
  FreeLibrary(hPowrProf);
  return success;
}

// Fallback: the ~MHz value the kernel measured at boot and left in the registry.
static bool QueryRegistryMhz(unsigned long* mhz) {
  HKEY hKey = nullptr;
  if (RegOpenKeyExW(HKEY_LOCAL_MACHINE, kCpuRegKey, 0u, KEY_QUERY_VALUE, &hKey) != ERROR_SUCCESS) {
    return false;
  }
  DWORD value      = 0u;
  DWORD size       = sizeof(value);
  DWORD type       = 0u;
  const LONG query = RegQueryValueExW(hKey, kCpuRegMhz, nullptr, &type,
                                      reinterpret_cast<LPBYTE>(&value), &size);
  RegCloseKey(hKey);
  if (query != ERROR_SUCCESS || type != REG_DWORD || value == 0u) {
    return false;
  }
  *mhz = value;
  return true;
}

static void DetectClockSpeed(CPU_INFO* info) {
  info->mhz_max     = 0u;
  info->mhz_current = 0u;
  info->mhz_source  = SOURCE_NONE;
  // The power query is sized by the OS's own processor count, not the topology's:
  // a topology count that is off (old Windows versions get multi core CPUs
  // wrong) must not be able to break or skew the clock speed. Take the larger of
  // the two, so machines with several processor groups are still covered.
  unsigned int num_cores = static_cast<unsigned int>(GetLogicalProcessorCount());
  if (info->topology.logical_cores > num_cores) {
    num_cores = info->topology.logical_cores;
  }
  if (QueryPowerInfoMhz(num_cores, &info->mhz_max, &info->mhz_current)) {
    info->mhz_source = SOURCE_POWER_API;
    return;
  }
  unsigned long mhz = 0u;
  if (QueryRegistryMhz(&mhz)) {
    info->mhz_max    = mhz;
    info->mhz_source = SOURCE_REGISTRY;
  }
}

/* ---------------------- Topology (cores and caches) ----------------------- */
//
// The query APIs differ by Windows version, so they are resolved at runtime and
// gated accordingly (the structs themselves are available at any _WIN32_WINNT):
//   * GetLogicalProcessorInformationEx (Windows 7 / Server 2008 R2+) - preferred;
//     it reports every processor group, so it is correct on machines with more
//     than 64 logical processors.
//   * GetLogicalProcessorInformation (Windows XP SP3 / Server 2003+) - fallback;
//     a single processor group only (<= 64 logical processors). Server 2003
//     before SP1 has it, but without the cache and package records.
//   * Neither (Windows 2000 / NT 4.0) - the logical core count from the OS, and
//     the cache sizes straight from CPUID.

typedef BOOL(WINAPI* FnGetLogicalProcessorInformation)(PSYSTEM_LOGICAL_PROCESSOR_INFORMATION,
                                                       PDWORD);
typedef BOOL(WINAPI* FnGetLogicalProcessorInformationEx)(LOGICAL_PROCESSOR_RELATIONSHIP,
                                                         PSYSTEM_LOGICAL_PROCESSOR_INFORMATION_EX,
                                                         PDWORD);

// RelationAll (0xffff) asks the *Ex query for every relationship type at once.
// Defined locally so the build does not depend on the SDK enum carrying it.
static constexpr LOGICAL_PROCESSOR_RELATIONSHIP kRelationAll =
    static_cast<LOGICAL_PROCESSOR_RELATIONSHIP>(0xffff);

// First buffer size for the topology queries, and how often to retry with the
// size the call asked for (the answer can grow in between if a CPU is hot added).
static constexpr size_t kTopologyBufferSize = 16u * 1024u;
static constexpr int kTopologyQueryAttempts = 4;

// Number of set bits in a processor affinity mask (its logical processor count).
// Done by hand: this must run on CPUs without POPCNT.
static unsigned int PopCount(ULONG_PTR mask) {
  unsigned int count = 0u;
  while (mask != 0u) {
    mask &= (mask - 1u); // Clear the lowest set bit.
    ++count;
  }
  return count;
}

// Records one cache instance. Hybrid CPUs have differently sized caches per core
// type, so the largest size seen wins and every instance is counted.
static void AddCache(CPU_TOPOLOGY* topo, unsigned int level, PROCESSOR_CACHE_TYPE type,
                     unsigned int size_bytes, unsigned int instances,
                     unsigned int shared_by = 0u) {
  CPU_CACHE* cache = nullptr;
  switch (level) {
    case 1u:
      // A unified L1 is listed as data; trace caches aren't counted at all.
      if (type == CacheInstruction) {
        cache = &topo->l1i_cache;
      } else if (type == CacheData || type == CacheUnified) {
        cache = &topo->l1d_cache;
      }
      break;
    case 2u:
      cache = &topo->l2_cache;
      break;
    case 3u:
      cache = &topo->l3_cache;
      break;
    default:
      break;
  }
  if (cache == nullptr) {
    return;
  }
  const unsigned int size_kb = size_bytes / 1024u;
  if (size_kb > cache->size_kb) {
    cache->size_kb = size_kb;
  }
  cache->count += instances;
  if (shared_by > cache->shared_by) {
    cache->shared_by = shared_by;
  }
}

// Preferred path: GetLogicalProcessorInformationEx, group-aware (Windows 7+).
static bool DetectTopologyEx(CPU_TOPOLOGY* topo) {
  const FnGetLogicalProcessorInformationEx pfn =
      reinterpret_cast<FnGetLogicalProcessorInformationEx>(
          GetProcAddress(GetModuleHandleW(kKernel32Dll), "GetLogicalProcessorInformationEx"));
  if (pfn == nullptr) {
    return false;
  }

  // Start with a buffer that is usually enough and grow it to what the call asks
  // for. Deliberately not the usual "call with a null buffer and expect
  // ERROR_INSUFFICIENT_BUFFER": that depends on the exact error code, see
  // DetectTopologyLegacy(). operator new (via vector) is max-aligned, so the
  // buffer is safe to reinterpret.
  std::vector<char> buffer(kTopologyBufferSize);
  DWORD length = 0u;
  bool queried = false;
  for (int attempt = 0; attempt < kTopologyQueryAttempts && !queried; ++attempt) {
    length  = static_cast<DWORD>(buffer.size());
    queried = pfn(kRelationAll,
                  reinterpret_cast<PSYSTEM_LOGICAL_PROCESSOR_INFORMATION_EX>(&buffer[0]),
                  &length) != FALSE;
    if (!queried) {
      if (length <= buffer.size()) {
        return false; // Failed for some reason other than the buffer size.
      }
      buffer.resize(length);
    }
  }
  if (!queried) {
    return false;
  }

  DWORD offset = 0u;
  while (offset < length) {
    const SYSTEM_LOGICAL_PROCESSOR_INFORMATION_EX* record =
        reinterpret_cast<const SYSTEM_LOGICAL_PROCESSOR_INFORMATION_EX*>(&buffer[0] + offset);
    switch (record->Relationship) {
      case RelationProcessorCore:
        ++topo->physical_cores;
        for (WORD group = 0u; group < record->Processor.GroupCount; ++group) {
          topo->logical_cores += PopCount(record->Processor.GroupMask[group].Mask);
        }
        break;
      case RelationProcessorPackage:
        ++topo->packages;
        break;
      case RelationCache:
        AddCache(topo, record->Cache.Level, record->Cache.Type, record->Cache.CacheSize, 1u);
        break;
      default:
        break;
    }
    if (record->Size == 0u) {
      break; // Defensive: a zero Size would loop forever.
    }
    offset += record->Size;
  }
  return topo->physical_cores > 0u;
}

// Fallback path: GetLogicalProcessorInformation, single group (Windows XP SP3+).
static bool DetectTopologyLegacy(CPU_TOPOLOGY* topo) {
  const FnGetLogicalProcessorInformation pfn = reinterpret_cast<FnGetLogicalProcessorInformation>(
      GetProcAddress(GetModuleHandleW(kKernel32Dll), "GetLogicalProcessorInformation"));
  if (pfn == nullptr) {
    return false;
  }

  // Same buffer strategy as DetectTopologyEx(). Underneath, this is
  // NtQuerySystemInformation, whose "buffer too small" status is not the one
  // that maps to ERROR_INSUFFICIENT_BUFFER; whether kernel32 translates it, and
  // whether a null buffer is accepted at all, is up to that Windows version.
  // Going by the returned length instead works on all of them.
  const size_t record_size = sizeof(SYSTEM_LOGICAL_PROCESSOR_INFORMATION);
  std::vector<SYSTEM_LOGICAL_PROCESSOR_INFORMATION> records(kTopologyBufferSize / record_size);
  DWORD length = 0u;
  bool queried = false;
  for (int attempt = 0; attempt < kTopologyQueryAttempts && !queried; ++attempt) {
    length  = static_cast<DWORD>(records.size() * record_size);
    queried = pfn(&records[0], &length) != FALSE;
    if (!queried) {
      if (length <= records.size() * record_size) {
        return false; // Failed for some reason other than the buffer size.
      }
      records.resize((length + record_size - 1u) / record_size);
    }
  }
  if (!queried) {
    return false;
  }
  // `length` is now what was written, which is less than the buffer.
  records.resize(length / record_size);

  for (size_t i = 0u; i < records.size(); ++i) {
    const SYSTEM_LOGICAL_PROCESSOR_INFORMATION& entry = records[i];
    switch (entry.Relationship) {
      case RelationProcessorCore:
        ++topo->physical_cores;
        topo->logical_cores += PopCount(entry.ProcessorMask);
        break;
      case RelationProcessorPackage:
        ++topo->packages;
        break;
      case RelationCache:
        AddCache(topo, entry.Cache.Level, entry.Cache.Type, entry.Cache.Size, 1u);
        break;
      default:
        break;
    }
  }
  return topo->physical_cores > 0u;
}

// Last resort for the cache sizes when the OS can't report them: CPUID's
// deterministic cache parameters (leaf 4 on Intel, 8000001Dh on AMD with
// TOPOEXT), or failing that AMD's older fixed-format leaves 80000005h/6h.
// CPUID only describes the core it runs on, so the instance counts stay 0.
static void DetectCachesFromCpuid(const CPU_INFO& info, CPU_TOPOLOGY* topo) {
  uint32_t regs[4];
  const uint32_t cache_leaves[] = {kIntelCacheLeaf, kAmdCacheLeaf};
  for (size_t leaf_idx = 0u; leaf_idx < 2u; ++leaf_idx) {
    bool found_any = false;
    // 16 subleaves is far more than any real CPU has; it just bounds the loop.
    for (uint32_t subleaf = 0u; subleaf < 16u; ++subleaf) {
      if (!ReadLeaf(info, cache_leaves[leaf_idx], subleaf, regs)) {
        break;
      }
      const unsigned int type = regs[CPUID_EAX] & 0x1Fu; // 0 = no more caches
      if (type == 0u) {
        break;
      }
      const unsigned int level      = (regs[CPUID_EAX] >> 5) & 0x7u;
      const unsigned int line_size  = (regs[CPUID_EBX] & 0xFFFu) + 1u;
      const unsigned int partitions = ((regs[CPUID_EBX] >> 12) & 0x3FFu) + 1u;
      const unsigned int ways       = ((regs[CPUID_EBX] >> 22) & 0x3FFu) + 1u;
      const unsigned int sets       = regs[CPUID_ECX] + 1u;
      // CPUID's type numbering: 1 = data, 2 = instruction, 3 = unified.
      PROCESSOR_CACHE_TYPE cache_type = CacheUnified;
      if (type == 1u) {
        cache_type = CacheData;
      } else if (type == 2u) {
        cache_type = CacheInstruction;
      }
      // EAX[25:14]: logical processors sharing this cache, minus one.
      const unsigned int shared_by = ((regs[CPUID_EAX] >> 14) & 0xFFFu) + 1u;
      AddCache(topo, level, cache_type, line_size * partitions * ways * sets, 0u, shared_by);
      found_any = true;
    }
    if (found_any) {
      return;
    }
  }

  // K6 through K10: sizes are given directly, L1 in KB and L2/L3 in KB / 512 KB.
  if (ReadLeaf(info, 0x80000005u, 0u, regs)) {
    AddCache(topo, 1u, CacheData, ((regs[CPUID_ECX] >> 24) & 0xFFu) * 1024u, 0u);
    AddCache(topo, 1u, CacheInstruction, ((regs[CPUID_EDX] >> 24) & 0xFFu) * 1024u, 0u);
  }
  if (ReadLeaf(info, 0x80000006u, 0u, regs)) {
    AddCache(topo, 2u, CacheUnified, ((regs[CPUID_ECX] >> 16) & 0xFFFFu) * 1024u, 0u);
    AddCache(topo, 3u, CacheUnified, ((regs[CPUID_EDX] >> 18) & 0x3FFFu) * 512u * 1024u, 0u);
  }
}

// The most logical processors one core of this CPU can have, going by CPUID,
// or 0 if CPUID doesn't say. An upper bound: the older leaves give what the
// package was designed for, which SMT being switched off doesn't change.
static unsigned int GetMaxThreadsPerCore(const CPU_INFO& info) {
  uint32_t regs[4];
  // Leaf 0Bh (Intel Nehalem+, AMD Zen 2+): subleaf 0 is the SMT level.
  if (ReadLeaf(info, 0xBu, 0u, regs) && ((regs[CPUID_ECX] >> 8) & 0xFFu) == 1u &&
      (regs[CPUID_EBX] & 0xFFFFu) != 0u) {
    return regs[CPUID_EBX] & 0xFFFFu;
  }
  // AMD with TOPOEXT (CPUID.80000001h:ECX[22]): threads per core, minus one.
  if (ReadLeaf(info, 0x80000001u, 0u, regs) && BitCheck(regs[CPUID_ECX], 22u) &&
      ReadLeaf(info, 0x8000001Eu, 0u, regs)) {
    return ((regs[CPUID_EBX] >> 8) & 0xFFu) + 1u;
  }
  // The original scheme: logical processors per package over cores per package.
  if (!ReadLeaf(info, 0x1u, 0u, regs)) {
    return 0u;
  }
  if (!BitCheck(regs[CPUID_EDX], 28u)) {
    return 1u; // No HTT flag: one logical processor per package.
  }
  const unsigned int logical_per_package = (regs[CPUID_EBX] >> 16) & 0xFFu;
  unsigned int cores_per_package         = 0u;
  if (ReadLeaf(info, 0x80000008u, 0u, regs) && info.vendor != VENDOR_INTEL) {
    cores_per_package = (regs[CPUID_ECX] & 0xFFu) + 1u; // AMD: core count, minus one
  } else if (ReadLeaf(info, kIntelCacheLeaf, 0u, regs) && (regs[CPUID_EAX] & 0x1Fu) != 0u) {
    cores_per_package = ((regs[CPUID_EAX] >> 26) & 0x3Fu) + 1u; // Intel: likewise
  }
  if (logical_per_package == 0u || cores_per_package == 0u) {
    return 0u;
  }
  const unsigned int threads = logical_per_package / cores_per_package;
  return (threads > 0u) ? threads : 1u;
}

// How many instances of a cache the machine has, given how many logical
// processors CPUID says share one (`shared_by`) and share an L1 (`l1_shared_by`).
//
// Counted in cores, not in logical processors: under a hypervisor the cache
// leaves are often the host's (two threads to an L1) while the guest's cores
// have one thread each, and dividing the guest's processors by the host's
// figure halves every count. An L1 belongs to exactly one core, so its figure
// is the cache leaves' own idea of a core, and the ratio to it is a number of
// cores whichever CPU the leaves describe. Worked out per package, and clamped
// to a package's cores: Intel gives the most the design allows, not the actual
// number.
static unsigned int CountCacheInstances(const CPU_TOPOLOGY& topo, unsigned int shared_by,
                                        unsigned int l1_shared_by) {
  // Shared by every logical processor of a package: one per package, whatever
  // the L1 figure says. Hypervisors cap each figure at the guest's processor
  // count on its own, which leaves the ratio between two of them meaningless
  // for the outer caches (an L3 "shared by 6" next to an L1 "shared by 2").
  // Not for a cache shared no wider than an L1, though: that is one per core,
  // even when a two processor guest makes "one core" look like "everything".
  if (l1_shared_by == 0u) {
    l1_shared_by = 1u;
  }
  if (shared_by > l1_shared_by && shared_by * topo.packages >= topo.logical_cores) {
    return topo.packages;
  }
  unsigned int cores_sharing = (shared_by + l1_shared_by - 1u) / l1_shared_by;
  unsigned int per_package   = topo.physical_cores / topo.packages;
  if (per_package == 0u) {
    per_package = 1u;
  }
  if (cores_sharing > per_package) {
    cores_sharing = per_package;
  }
  return topo.packages * ((per_package + cores_sharing - 1u) / cores_sharing);
}

static void DetectTopology(const CPU_INFO& info, CPU_TOPOLOGY* topo) {
  *topo = CPU_TOPOLOGY{};

  // Prefer the group-aware API, fall back to the single-group one, and finally
  // to just the logical core count on Windows too old for either. A failed
  // attempt can leave partial counts behind, so start clean each time.
  int source = SOURCE_OS_EX;
  if (!DetectTopologyEx(topo)) {
    *topo  = CPU_TOPOLOGY{};
    source = SOURCE_OS_LEGACY;
    if (!DetectTopologyLegacy(topo)) {
      *topo                = CPU_TOPOLOGY{};
      // Windows XP SP2 and lower do not have GetLogicalProcessorInformation
      // so fill core count using GetNativeSystemInfo.
      const unsigned int core_count_fallback =
          static_cast<unsigned int>(GetLogicalProcessorCount());
      source               = SOURCE_OS_COUNT;
      topo->logical_cores  = core_count_fallback;
      topo->physical_cores = core_count_fallback;
    }
  }
  // Set source so we know where the topology info came from.
  topo->cores_source = source;

  // Backfill so the core/package counts are always sane, regardless of source.
  if (topo->logical_cores == 0u) {
    topo->logical_cores = static_cast<unsigned int>(GetLogicalProcessorCount());
  }
  if (topo->physical_cores == 0u) {
    topo->physical_cores = topo->logical_cores;
  }
  if (topo->packages == 0u) {
    topo->packages = 1u;
  }

  // Windows XP before SP3 and Server 2003 don't tell cores from hyperthreads (a
  // hotfix, KB932370, taught 2003 to): every logical processor of a package is
  // reported as one "core". If the OS claims more threads per core than this
  // CPU can have, it is that, so work the core count out from CPUID's ratio.
  bool cores_corrected           = false;
  const unsigned int max_threads = GetMaxThreadsPerCore(info);
  if (max_threads != 0u && source == SOURCE_OS_COUNT) {
    // Windows 2000 only has the processor count, hyperthreads included.
    topo->physical_cores = (topo->logical_cores + max_threads - 1u) / max_threads;
    if (max_threads > 1u) {
      topo->cores_source = SOURCE_OS_AND_CPUID;
    }
  } else if (max_threads != 0u && topo->physical_cores * max_threads < topo->logical_cores) {
    topo->physical_cores = (topo->logical_cores + max_threads - 1u) / max_threads;
    topo->cores_source   = SOURCE_OS_AND_CPUID;
    cores_corrected      = true;
  }
  topo->has_hyperthreading = topo->logical_cores > topo->physical_cores;

  // Fill in every cache level the OS left out from CPUID. Level by level, not
  // only when the OS reported nothing: older kernels only know the CPUID cache
  // leaves that existed when they were written, and so report some levels of a
  // newer CPU and not others.
  CPU_CACHE* const caches[] = {&topo->l1d_cache, &topo->l1i_cache, &topo->l2_cache,
                               &topo->l3_cache};
  CPU_TOPOLOGY from_cpuid = {};
  DetectCachesFromCpuid(info, &from_cpuid);
  const CPU_CACHE* const cpuid_caches[] = {&from_cpuid.l1d_cache, &from_cpuid.l1i_cache,
                                           &from_cpuid.l2_cache, &from_cpuid.l3_cache};
  const unsigned int l1_shared_by = (from_cpuid.l1d_cache.shared_by != 0u)
                                        ? from_cpuid.l1d_cache.shared_by
                                        : from_cpuid.l1i_cache.shared_by;
  bool any_from_os    = false;
  bool any_from_cpuid = false;
  for (size_t i = 0u; i < 4u; ++i) {
    const bool from_os = caches[i]->size_kb != 0u;
    if (from_os) {
      any_from_os = true;
    } else if (cpuid_caches[i]->size_kb != 0u) {
      *caches[i]     = *cpuid_caches[i];
      any_from_cpuid = true;
    } else {
      continue; // No such cache.
    }
    // The OS's count stands unless it comes from the lumped together "core"
    // corrected above, which makes every cache look shared by the whole package.
    if (from_os && !cores_corrected) {
      continue;
    }
    const unsigned int shared_by = cpuid_caches[i]->shared_by;
    if (shared_by != 0u) {
      caches[i]->count = CountCacheInstances(*topo, shared_by, l1_shared_by);
    } else if (from_os && i < 3u) {
      // CPUID doesn't say (AMD before TOPOEXT): on those CPUs the L1 and L2
      // caches are one per core. The L3 count stays unknown.
      caches[i]->count = topo->physical_cores;
    } else {
      caches[i]->count = 0u;
    }
  }
  if (any_from_os) {
    topo->caches_source = any_from_cpuid ? SOURCE_OS_AND_CPUID : source;
  } else {
    topo->caches_source = any_from_cpuid ? SOURCE_CPUID : SOURCE_NONE;
  }
}

/* ------------------------------- Detection -------------------------------- */

bool DetectCpu(CPU_INFO* info) {
  if (info == nullptr) {
    return false;
  }
  *info = CPU_INFO{};
  lstrcpynW(info->raw_model, kUnknownModel, static_cast<int>(kModelStrSize + 1u));

  info->max_basic_leaf = GetLeafCount(CPUID_STD_BASE);
  info->has_cpuid      = info->max_basic_leaf != 0u;
  if (!info->has_cpuid) {
    // No CPUID (pre-Pentium) - only the OS can tell us anything.
    info->vendor = VENDOR_UNKNOWN;
    DetectTopology(*info, &info->topology);
    DetectClockSpeed(info);
    return false;
  }
  info->max_ext_leaf = GetLeafCount(CPUID_EXT_BASE);

  uint32_t regs[4];

  // Leaf 0: vendor string (EBX, EDX, ECX).
  FillRegInfo(CPUID_STD_BASE, 0u, regs);
  char vendor[kVendorStrSize];
  memcpy(vendor + 0, &regs[CPUID_EBX], 4);
  memcpy(vendor + 4, &regs[CPUID_EDX], 4);
  memcpy(vendor + 8, &regs[CPUID_ECX], 4);
  WidenString(info->raw_vendor, vendor, kVendorStrSize, /*trim=*/false);
  info->vendor = VENDOR_UNKNOWN;
  for (size_t i = 0u; i < sizeof(kVendors) / sizeof(kVendors[0]); ++i) {
    if (memcmp(vendor, kVendors[i].raw, kVendorStrSize) == 0) {
      info->vendor = kVendors[i].vendor;
      break;
    }
  }

  // Leaf 1: family/model/stepping, plus the bits the OS checks need.
  if (ReadLeaf(*info, 1u, 0u, regs)) {
    const uint32_t eax          = regs[CPUID_EAX];
    const unsigned int base_fam = (eax >> 8) & 0xFu;
    const unsigned int base_mod = (eax >> 4) & 0xFu;
    const unsigned int ext_fam  = (eax >> 20) & 0xFFu;
    const unsigned int ext_mod  = (eax >> 16) & 0xFu;
    info->stepping              = eax & 0xFu;
    // The extended fields only count for the families that ran out of bits.
    info->family = (base_fam == 0xFu) ? (base_fam + ext_fam) : base_fam;
    info->model  = (base_fam == 0x6u || base_fam == 0xFu) ? ((ext_mod << 4) | base_mod) : base_mod;

    info->has_fxsr       = BitCheck(regs[CPUID_EDX], kEdxFxsrBit);
    info->has_xsave      = BitCheck(regs[CPUID_ECX], kEcxXsaveBit);
    info->has_osxsave    = BitCheck(regs[CPUID_ECX], kEcxOsxsaveBit);
    info->has_hypervisor = BitCheck(regs[CPUID_ECX], kEcxHypervBit);
  }

  // Every feature bit, straight out of the table.
  for (size_t i = 0u; i < FEATURE_COUNT; ++i) {
    const FeatureDesc& desc = kFeatureTable[i];
    info->features[i]       = ReadLeaf(*info, desc.leaf, desc.subleaf, regs) &&
                              BitCheck(regs[desc.reg], desc.bit);
  }
  if (info->features[FEATURE_AVX10] && ReadLeaf(*info, kAvx10Leaf, 0u, regs)) {
    info->avx10_version = regs[CPUID_EBX] & 0xFFu;
  }

  // Long mode, and the model string in extended leaves 0x80000002..4 (48 bytes).
  if (ReadLeaf(*info, 0x80000001u, 0u, regs)) {
    info->is_64_bit = BitCheck(regs[CPUID_EDX], kEdxLongMode);
  }
  if (info->max_ext_leaf >= CPUID_BRAND_1ST + 2u) {
    char model[kModelStrSize];
    for (uint32_t leaf_index = 0u; leaf_index < 3u; ++leaf_index) {
      FillRegInfo(CPUID_BRAND_1ST + leaf_index, 0u, regs);
      memcpy(model + leaf_index * 16u, regs, 16);
    }
    WidenString(info->raw_model, model, kModelStrSize, /*trim=*/true);
    if (info->raw_model[0] == L'\0') {
      lstrcpynW(info->raw_model, kUnknownModel, static_cast<int>(kModelStrSize + 1u));
    }
  }

  // Hypervisor vendor signature lives in leaf 0x40000000, but ONLY when the
  // hypervisor-present bit is set; that leaf is meaningless on bare metal.
  if (info->has_hypervisor) {
    FillRegInfo(CPUID_HV_BASE, 0u, regs);
    char signature[kVendorStrSize];
    memcpy(signature + 0, &regs[CPUID_EBX], 4);
    memcpy(signature + 4, &regs[CPUID_ECX], 4);
    memcpy(signature + 8, &regs[CPUID_EDX], 4);
    WidenString(info->raw_hypervisor, signature, kVendorStrSize, /*trim=*/false);
  }

  // What the OS lets us run. SSE needs FXSR on the CPU and OSFXSR from the OS;
  // AVX and AVX-512 need the OS to have switched their state on in XCR0, which
  // is only readable (XGETBV) once the OS has enabled XSAVE at all.
  info->os_sse = info->has_fxsr && OsSupportsSse();
  if (info->has_osxsave) {
    info->xcr0      = ReadXcr0();
    info->os_avx    = (info->xcr0 & kXcr0AvxMask) == kXcr0AvxMask;
    info->os_avx512 = (info->xcr0 & kXcr0Avx512Mask) == kXcr0Avx512Mask;
  }

  DetectTopology(*info, &info->topology);
  DetectClockSpeed(info);
  return true;
}

const CPU_INFO& GetCpuInfo() {
  if (!s_cpu_info_valid) {
    DetectCpu(&s_cpu_info);
    s_cpu_info_valid = true;
  }
  return s_cpu_info;
}

const CPU_INFO& RefreshCpuInfo() {
  s_cpu_info_valid = false;
  return GetCpuInfo();
}

FEATURE_STATUS GetFeatureStatus(const CPU_INFO& info, CPU_FEATURE feature) {
  if (feature < 0 || feature >= FEATURE_COUNT || !info.features[feature]) {
    return STATUS_UNSUPPORTED;
  }
  bool os_ok = false;
  switch (kFeatureTable[feature].os_state) {
    case OS_STATE_NONE:
      os_ok = true;
      break;
    case OS_STATE_SSE:
      os_ok = info.os_sse;
      break;
    case OS_STATE_AVX:
      os_ok = info.os_avx;
      break;
    case OS_STATE_AVX512:
      os_ok = info.os_avx512;
      break;
    default:
      break;
  }
  return os_ok ? STATUS_USABLE : STATUS_OS_DISABLED;
}

bool CanExecute(CPU_FEATURE feature) {
  return GetFeatureStatus(GetCpuInfo(), feature) == STATUS_USABLE;
}

const wchar_t* GetFeatureName(CPU_FEATURE feature) {
  if (feature < 0 || feature >= FEATURE_COUNT) {
    return L"Unknown";
  }
  return kFeatureTable[feature].name;
}

FEATURE_GROUP GetFeatureGroup(CPU_FEATURE feature) {
  if (feature < 0 || feature >= FEATURE_COUNT) {
    return GROUP_LEGACY;
  }
  return kFeatureTable[feature].group;
}

OS_STATE GetFeatureOsState(CPU_FEATURE feature) {
  if (feature < 0 || feature >= FEATURE_COUNT) {
    return OS_STATE_NONE;
  }
  return kFeatureTable[feature].os_state;
}

const wchar_t* GetGroupName(FEATURE_GROUP group) {
  if (group < 0 || group >= GROUP_COUNT) {
    return L"Unknown";
  }
  return kGroupNames[group];
}

const wchar_t* GetSourceName(int source) {
  if (source < 0 || source >= SOURCE_COUNT) {
    return L"Unknown";
  }
  return kSourceNames[source];
}

const wchar_t* GetVendorName(const CPU_INFO& info) {
  for (size_t i = 0u; i < sizeof(kVendors) / sizeof(kVendors[0]); ++i) {
    if (kVendors[i].vendor == info.vendor) {
      return kVendors[i].name;
    }
  }
  return kUnknownBrand;
}
