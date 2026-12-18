#ifndef SIMDTEST_CPUINFO_H_
#define SIMDTEST_CPUINFO_H_

// Structures for CPU information

#include "framework.h"

/* Miscellaneous constants */
#define CPUID_EAX       0          // Index of EAX value in array.
#define CPUID_EBX       1          // Index of EBX value in array.
#define CPUID_ECX       2          // Index of ECX value in array
#define CPUID_EDX       3          // Index of EDX value in array.
#define CPUID_STD_BASE  0x00000000 // Standard leaves base.
#define CPUID_EXT_BASE  0x80000000 // Extended leaves base.
#define CPUID_BRAND_1ST 0x80000002 // First brand string leaf.
#define CPUID_HV_BASE   0x40000000 // Hypervisor leaves base (only valid under a VM).

// Vendor string leaf is 12 bytes on all x86 CPUs
inline constexpr size_t kVendorStrSize = 12u;

// Max chars for holding the model string
inline constexpr size_t kModelStrSize = 48u;

// Human readable manufacturer string constants
inline constexpr wchar_t kIntelBrand[]   = L"Intel";
inline constexpr wchar_t kAmdBrand[]     = L"AMD";
inline constexpr wchar_t kHygonBrand[]   = L"Hygon";
inline constexpr wchar_t kCyrixBrand[]   = L"Cyrix";
inline constexpr wchar_t kViaBrand[]     = L"VIA";
inline constexpr wchar_t kZhaoxinBrand[] = L"Zhaoxin";
inline constexpr wchar_t kCentaurBrand[] = L"Centaur";
inline constexpr wchar_t kTransBrand[]   = L"Transmeta";
inline constexpr wchar_t kUnknownBrand[] = L"Unknown Brand";
inline constexpr wchar_t kUnknownModel[] = L"Unknown Model";

enum CPU_VENDOR {
  VENDOR_UNKNOWN = 0, // Other
  VENDOR_INTEL,
  VENDOR_AMD,
  VENDOR_HYGON,
  VENDOR_CYRIX,
  VENDOR_VIA,
  VENDOR_ZHAOXIN,
  VENDOR_CENTAUR,
  VENDOR_TRANSMETA,
};

// Every instruction set / CPU feature we know how to detect. The order here is
// the order they are stored in CPU_INFO::features and listed in the log, and it
// must match kFeatureTable in cpuinfo.cc (a static_assert checks the count).
enum CPU_FEATURE {
  /* Legacy */
  FEATURE_X87 = 0,   // On-chip x87 FPU. Available since i486DX/Pentium.
  FEATURE_CMOV,      // Conditional moves, Pentium Pro
  FEATURE_MMX,       // MultiMedia eXtensions, Pentium MMX
  FEATURE_MMXEXT,    // AMD's MMX extensions (a subset of what became SSE)
  FEATURE_3DNOW,     // AMD K6-2, removed again with Bulldozer
  FEATURE_3DNOWEXT,  // AMD Athlon
  /* SSE family */
  FEATURE_SSE,       // Only single precision, Pentium III
  FEATURE_SSE2,      // Pentium 4, x64 baseline
  FEATURE_SSE3,      // Pentium 4 "Prescott"
  FEATURE_SSSE3,     // Supplemental SSE3, Core 2 "Merom"
  FEATURE_SSE41,     // Core 2 "Penryn"
  FEATURE_SSE42,     // Nehalem
  FEATURE_SSE4A,     // AMD only, K10 "Barcelona"
  FEATURE_POPCNT,    // Nehalem / K10
  FEATURE_LZCNT,     // aka ABM. K10 / Haswell
  FEATURE_AES,       // aka AES-NI, Westmere
  FEATURE_PCLMULQDQ, // Carry-less multiply, Westmere
  FEATURE_SHA,       // SHA-1 / SHA-256, Goldmont / Zen
  FEATURE_GFNI,      // Galois Field instructions
  /* AVX family */
  FEATURE_AVX,        // Sandy Bridge / Bulldozer
  FEATURE_F16C,       // Half precision float conversion, Ivy Bridge
  FEATURE_FMA3,       // Fused Multiply Add, Haswell / Piledriver
  FEATURE_FMA4,       // AMD only, Bulldozer through Excavator
  FEATURE_XOP,        // AMD only, Bulldozer through Excavator
  FEATURE_AVX2,       // Haswell / Excavator
  FEATURE_BMI1,       // Bit Manipulation Instructions, Haswell / Piledriver
  FEATURE_BMI2,       // Haswell / Excavator
  FEATURE_VAES,       // 256/512 bit wide AES
  FEATURE_VPCLMULQDQ, // 256/512 bit wide carry-less multiply
  FEATURE_AVX_VNNI,   // VEX encoded VNNI, Alder Lake
  /* AVX-512 family */
  FEATURE_AVX512F, // "Foundation" - All AVX-512 CPUs have this
  FEATURE_AVX512CD,
  FEATURE_AVX512DQ,
  FEATURE_AVX512BW,
  FEATURE_AVX512VL,
  FEATURE_AVX512IFMA,
  FEATURE_AVX512VBMI,
  FEATURE_AVX512VBMI2,
  FEATURE_AVX512VNNI,
  FEATURE_AVX512BITALG,
  FEATURE_AVX512VPOPCNTDQ,
  FEATURE_AVX512BF16,
  FEATURE_AVX512FP16,
  FEATURE_AVX10, // Converged AVX-512 successor, see CPU_INFO::avx10_version

  FEATURE_COUNT // Keep last
};

// Which section of the feature listing a feature belongs to.
enum FEATURE_GROUP {
  GROUP_LEGACY = 0,
  GROUP_SSE,
  GROUP_AVX,
  GROUP_AVX512,

  GROUP_COUNT // Keep last
};

// What register state the OS has to save/restore across context switches
// before a feature's instructions can actually be executed. A CPU can have a
// feature the OS never turned on (e.g. AVX on Windows XP), in which case
// running it faults with #UD.
enum OS_STATE {
  OS_STATE_NONE = 0, // Nothing beyond what every 32 bit OS already saves
  OS_STATE_SSE,      // XMM0-15, enabled by CR4.OSFXSR (Windows 98 / 2000 and up)
  OS_STATE_AVX,      // YMM upper halves, XCR0[2:1] (Windows 7 SP1 and up)
  OS_STATE_AVX512,   // Opmask + ZMM, XCR0[7:5] (Windows 10 and up)
};

// Detection result for a single feature.
enum FEATURE_STATUS {
  STATUS_UNSUPPORTED = 0, // CPU doesn't have it
  STATUS_OS_DISABLED,     // CPU has it, but the OS hasn't enabled the state it needs
  STATUS_USABLE,          // CPU has it and it is safe to execute
};

// One cache level. `size_kb` is the size of a single cache instance, `count`
// how many of them the machine has (0 when only CPUID could be asked, which
// doesn't know the count).
// `shared_by` is how many logical processors share one instance going by CPUID
// (0 if CPUID wasn't asked or doesn't say); it is what a missing count is
// worked out from.
struct CPU_CACHE {
  unsigned int size_kb;
  unsigned int count;
  unsigned int shared_by;
};

// Where the core counts, the cache sizes and the clock speed came from. They are
// asked from the OS first and fall back separately, so each has its own.
enum INFO_SOURCE {
  SOURCE_NONE = 0,   // Nothing could tell us
  SOURCE_OS_EX,      // GetLogicalProcessorInformationEx (Windows 7+)
  SOURCE_OS_LEGACY,  // GetLogicalProcessorInformation (XP SP3, Server 2003 SP1+)
  SOURCE_OS_COUNT,   // Only the processor count from Get(Native)SystemInfo
  SOURCE_CPUID,      // Read from CPUID ourselves
  SOURCE_OS_AND_CPUID, // The OS reported some cache levels, CPUID filled in the rest
  SOURCE_POWER_API,  // CallNtPowerInformation
  SOURCE_REGISTRY,   // The ~MHz registry value
  SOURCE_COUNT
};

// Physical CPU topology and cache sizes. Counts are floored so
// logical_cores/physical_cores/packages are always at least 1; fields that the
// running Windows version cannot report stay 0.
struct CPU_TOPOLOGY {
  unsigned int logical_cores;  // Logical processors (includes SMT/hyperthreads)
  unsigned int physical_cores; // Physical cores
  unsigned int packages;       // Physical CPU packages (sockets)
  CPU_CACHE l1d_cache;         // L1 data
  CPU_CACHE l1i_cache;         // L1 instruction
  CPU_CACHE l2_cache;
  CPU_CACHE l3_cache;
  bool has_hyperthreading; // True if logical_cores > physical_cores
  int cores_source;        // INFO_SOURCE of the core and package counts
  int caches_source;       // INFO_SOURCE of the cache sizes
};

// Everything we know about the host CPU. Plain POD, filled by DetectCpu().
struct CPU_INFO {
  bool has_cpuid;                          // False on pre-Pentium CPUs: nothing below is valid
  int vendor;                              // The CPU brand, see CPU_VENDOR above.
  wchar_t raw_vendor[kVendorStrSize + 1];  // Raw vendor ID, e.g. "GenuineIntel"
  wchar_t raw_model[kModelStrSize + 1];    // Model string, e.g. "Intel(R) Core(TM) i7-..."
  unsigned int family;                     // Display family (base + extended)
  unsigned int model;                      // Display model (base + extended)
  unsigned int stepping;                   // Stepping
  uint32_t max_basic_leaf;                 // Highest standard CPUID leaf
  uint32_t max_ext_leaf;                   // Highest extended CPUID leaf (0 if none)
  bool is_64_bit;                          // Whether CPU is capable of long mode
  bool has_hypervisor;                     // Running under a hypervisor (CPUID.1:ECX[31])
  wchar_t raw_hypervisor[kVendorStrSize + 1]; // Raw hypervisor signature (empty on bare metal)
  bool features[FEATURE_COUNT];            // What the CPU itself reports, indexed by CPU_FEATURE
  unsigned int avx10_version;              // AVX10 version number (0 without AVX10)
  bool has_fxsr;                           // FXSAVE/FXRSTOR, prerequisite for OS SSE support
  bool has_xsave;                          // XSAVE/XRSTOR, prerequisite for OS AVX support
  bool has_osxsave;                        // OS has enabled XSAVE (so XGETBV is safe)
  uint64_t xcr0;                           // XCR0 register (0 without OSXSAVE)
  bool os_sse;                             // OS saves XMM state
  bool os_avx;                             // OS saves YMM state
  bool os_avx512;                          // OS saves opmask + ZMM state
  unsigned long mhz_max;                   // Rated max clock speed in MHz (0 if unknown)
  unsigned long mhz_current;               // Current clock speed in MHz (0 if unknown)
  int mhz_source;                          // INFO_SOURCE of the clock speeds
  CPU_TOPOLOGY topology;                   // Cores and caches
};

// Probes the CPU and OS, filling *info. Returns false if info is null or the
// CPUID instruction is unavailable (in which case only the OS-derived fields
// like the topology are valid). Runs the full detection every call; use
// GetCpuInfo() for the cached copy.
bool DetectCpu(CPU_INFO* info);

// The process-wide detection result. Detected on first use.
const CPU_INFO& GetCpuInfo();

// Throws away the cached result and detects again (the clock speed and OS
// state can be re-read; everything else never changes).
const CPU_INFO& RefreshCpuInfo();

// Returns whether a feature is unsupported, there but OS-disabled, or usable.
// This is what the tests must check before executing any instruction.
FEATURE_STATUS GetFeatureStatus(const CPU_INFO& info, CPU_FEATURE feature);

// Shorthand for GetFeatureStatus(GetCpuInfo(), feature) == STATUS_USABLE.
bool CanExecute(CPU_FEATURE feature);

// Display name of a feature, e.g. "SSE4.1". Never null.
const wchar_t* GetFeatureName(CPU_FEATURE feature);

// The listing section a feature belongs to.
FEATURE_GROUP GetFeatureGroup(CPU_FEATURE feature);

// The OS state a feature requires.
OS_STATE GetFeatureOsState(CPU_FEATURE feature);

// Display name of a feature group, e.g. "AVX-512". Never null.
const wchar_t* GetGroupName(FEATURE_GROUP group);

// Returns a string like "Intel" or "AMD".
const wchar_t* GetVendorName(const CPU_INFO& info);

// Short display name of an INFO_SOURCE, e.g. "CPUID".
const wchar_t* GetSourceName(int source);

#endif // SIMDTEST_CPUINFO_H_
