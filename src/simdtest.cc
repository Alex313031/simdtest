// Copyright (c) 2026 Alex313031

// Test dispatch/checking functions

#include "simdtest.h"

#include "forwarders.h"

/* ------------------------------ Static state ------------------------------ */

// Status words in the feature listing.
static constexpr wchar_t kYes[]        = L"Yes";
static constexpr wchar_t kNo[]         = L"No";
static constexpr wchar_t kOsDisabled[] = L"CPU only (not enabled by the OS)";

// Indexes of the three operand blocks handed to a test routine (the asm side
// knows them as byte offsets, see simd.inc).
enum { IN_A = 0, IN_B = 1, IN_C = 2 };

// Computes what a routine must produce for the given operands.
typedef void (*ExpectFn)(const TEST_BLOCK* in, TEST_BLOCK* expected);

// One instruction set test.
struct SimdTest {
  const wchar_t* name;        // Listing name, matches the feature listing
  const wchar_t* instruction; // The instruction it exercises, for the log
  CPU_FEATURE feature;        // What it needs to run
  CPU_FEATURE also;           // A second requirement, or FEATURE_COUNT for none
  AsmTestFn run;              // The routine in src/asm/
  const TEST_BLOCK* input;    // Its TEST_INPUT_BLOCKS operand blocks
  ExpectFn expect;            // The C++ reference
};

// Operand sets, one per element type. Filled once by InitTestInputs().
static TEST_BLOCK s_in_f32[TEST_INPUT_BLOCKS];
static TEST_BLOCK s_in_f64[TEST_INPUT_BLOCKS];
static TEST_BLOCK s_in_int[TEST_INPUT_BLOCKS];
static TEST_BLOCK s_in_aes[TEST_INPUT_BLOCKS];
static bool s_inputs_ready = false;

// AES has no short C++ reference (it would need the whole S-box), so it is a
// known-answer test instead, straight from FIPS-197 appendix C.1 (AES-128):
// the state at the start of round 1, that round's key, and the state at the
// start of round 2 - which is exactly what one AESENC produces.
static const uint8_t kAesState[16]    = {0x00, 0x10, 0x20, 0x30, 0x40, 0x50, 0x60, 0x70,
                                         0x80, 0x90, 0xA0, 0xB0, 0xC0, 0xD0, 0xE0, 0xF0};
static const uint8_t kAesRoundKey[16] = {0xD6, 0xAA, 0x74, 0xFD, 0xD2, 0xAF, 0x72, 0xFA,
                                         0xDA, 0xA6, 0x78, 0xF1, 0xD6, 0xAB, 0x76, 0xFE};
static const uint8_t kAesResult[16]   = {0x89, 0xD8, 0x10, 0xE8, 0x85, 0x5A, 0xCE, 0x68,
                                         0x2D, 0x18, 0x43, 0xD8, 0xCB, 0x12, 0x8F, 0xE4};

// CRC-32C (Castagnoli) polynomial, bit reflected: what the crc32 instruction uses.
static constexpr uint32_t kCrc32cPoly = 0x82F63B78u;

/* -------------------------- Forward declarations -------------------------- */

static const std::wstring FormatHex(uint64_t value, int digits);
static const std::wstring FormatMhz(unsigned long mhz);
static const std::wstring FormatCache(const CPU_CACHE& cache);
static void LogYesNo(const std::wstring& label, bool value);

/* ------------------------------- Functions -------------------------------- */

// "0x" + zero padded upper-case hex.
static const std::wstring FormatHex(uint64_t value, int digits) {
  std::wostringstream wostr;
  wostr << L"0x" << std::hex << std::uppercase << std::setw(digits) << std::setfill(L'0') << value;
  return wostr.str();
}

// "3400 MHz (3.40 GHz)", or just the MHz figure below 1 GHz.
static const std::wstring FormatMhz(unsigned long mhz) {
  std::wostringstream wostr;
  wostr << mhz << L" MHz";
  if (mhz >= 1000u) {
    wostr << L" (" << (mhz / 1000u) << L"." << std::setw(2) << std::setfill(L'0')
          << ((mhz % 1000u) / 10u) << L" GHz)";
  }
  return wostr.str();
}

// "8 x 32 KB", "16 MB", or "Not reported". The count is only known when the
// OS reported the caches (see CPU_CACHE).
static const std::wstring FormatCache(const CPU_CACHE& cache) {
  if (cache.size_kb == 0u) {
    return L"Not reported";
  }
  std::wostringstream wostr;
  if (cache.count > 1u) {
    wostr << cache.count << L" x ";
  }
  if (cache.size_kb >= 1024u && (cache.size_kb % 1024u) == 0u) {
    wostr << (cache.size_kb / 1024u) << L" MB";
  } else {
    wostr << cache.size_kb << L" KB";
  }
  return wostr.str();
}

static void LogYesNo(const std::wstring& label, bool value) {
  LogField(label, value ? kYes : kNo, value ? kLogGoodColor : kLogBadColor);
}

void ReportCpuIdentity(const CPU_INFO& info) {
  LogHeader(L"Processor");
  LogField(L"Model", info.raw_model);
  if (info.has_cpuid) {
    LogField(L"Vendor", std::wstring(GetVendorName(info)) + L" (" + info.raw_vendor + L")");
    std::wostringstream signature;
    signature << L"Family " << info.family << L", Model " << info.model << L", Stepping "
              << info.stepping;
    LogField(L"Signature", signature.str());
    LogField(L"Max CPUID leaf", FormatHex(info.max_basic_leaf, 8) + L" / " +
                                    FormatHex(info.max_ext_leaf, 8));
    LogField(L"64 bit capable", info.is_64_bit ? kYes : kNo);
  }

  if (info.mhz_max != 0u) {
    LogField(L"Clock speed", FormatMhz(info.mhz_max));
  } else {
    LogField(L"Clock speed", L"Not reported", kLogDimColor);
  }
  // Always its own row, even when it equals the rated speed or the OS didn't
  // say: a row that comes and goes between Windows versions looks like a bug.
  if (info.mhz_current != 0u) {
    LogField(L"Current speed", FormatMhz(info.mhz_current));
  } else {
    LogField(L"Current speed", L"Not reported", kLogDimColor);
  }

  const CPU_TOPOLOGY& topo = info.topology;
  std::wostringstream cores;
  cores << topo.physical_cores << (topo.physical_cores == 1u ? L" core, " : L" cores, ")
        << topo.logical_cores << (topo.logical_cores == 1u ? L" thread" : L" threads");
  if (topo.packages > 1u) {
    cores << L", " << topo.packages << L" sockets";
  }
  LogField(L"Cores", cores.str());
  LogField(L"L1 data cache", FormatCache(topo.l1d_cache));
  LogField(L"L1 code cache", FormatCache(topo.l1i_cache));
  LogField(L"L2 cache", FormatCache(topo.l2_cache));
  LogField(L"L3 cache", FormatCache(topo.l3_cache));

  // Which query answered what. They fall back separately and silently, and the
  // fallbacks know less (no current speed, no cache counts), so say which ran.
  LogField(L"Speed source", GetSourceName(info.mhz_source), kLogDimColor);
  LogField(L"Cores source", GetSourceName(topo.cores_source), kLogDimColor);
  LogField(L"Caches source", GetSourceName(topo.caches_source), kLogDimColor);

  if (info.has_hypervisor) {
    LogField(L"Hypervisor", info.raw_hypervisor[0] != L'\0' ? info.raw_hypervisor : L"Unknown",
             kLogWarnColor);
  }
}

void ReportOsSupport(const CPU_INFO& info) {
  LogHeader(L"Operating System Support");
  const std::wstring os_version = GetNtVersionString();
  LogField(L"OS Version", os_version, os_version == L"Unknown" ? kLogDimColor : kLogValueColor);
  LogYesNo(L"SSE state (XMM)", info.os_sse);
  LogYesNo(L"AVX state (YMM)", info.os_avx);
  LogYesNo(L"AVX-512 state (ZMM)", info.os_avx512);
  if (info.has_osxsave) {
    LogField(L"XCR0", FormatHex(info.xcr0, 8));
  } else {
    LogField(L"XCR0", info.has_xsave ? L"XSAVE not enabled by the OS" : L"No XSAVE on this CPU",
             kLogDimColor);
  }
}

unsigned int ReportFeatures(const CPU_INFO& info) {
  unsigned int usable = 0u;
  for (int group = 0; group < GROUP_COUNT; ++group) {
    LogHeader(std::wstring(GetGroupName(static_cast<FEATURE_GROUP>(group))) + L" Instructions");
    for (int index = 0; index < FEATURE_COUNT; ++index) {
      const CPU_FEATURE feature = static_cast<CPU_FEATURE>(index);
      if (GetFeatureGroup(feature) != group) {
        continue;
      }
      std::wstring label = GetFeatureName(feature);
      switch (GetFeatureStatus(info, feature)) {
        case STATUS_USABLE: {
          std::wstring value = kYes;
          if (feature == FEATURE_AVX10 && info.avx10_version != 0u) {
            value += L" (version " + std::to_wstring(info.avx10_version) + L")";
          }
          LogField(label, value, kLogGoodColor);
          ++usable;
        } break;
        case STATUS_OS_DISABLED:
          LogField(label, kOsDisabled, kLogWarnColor);
          break;
        case STATUS_UNSUPPORTED:
        default:
          LogField(label, kNo, kLogBadColor);
          break;
      }
    }
  }
  return usable;
}

bool RunDetection(bool refresh) {
  const CPU_INFO& info = refresh ? RefreshCpuInfo() : GetCpuInfo();

  LogLine(GetWelcomeMessage(), kLogValueColor);
  ReportCpuIdentity(info);
  if (!info.has_cpuid) {
    LogLine();
    LogLine(L"This CPU has no CPUID instruction, so its features can't be detected.",
            kLogBadColor);
    return false;
  }
  ReportOsSupport(info);
  const unsigned int usable = ReportFeatures(info);

  LogHeader(L"Summary");
  std::wostringstream summary;
  summary << usable << L" of " << static_cast<unsigned int>(FEATURE_COUNT)
          << L" known instruction sets are usable.";
  LogLine(L"  " + summary.str(), kLogValueColor);
  // The classic trap this app exists to show: hardware ahead of the OS.
  if (info.features[FEATURE_AVX] && !info.os_avx) {
    LogLine(L"  This CPU has AVX, but the OS doesn't save its state, so it can't be used.",
            kLogWarnColor);
  }
  if (info.features[FEATURE_AVX512F] && !info.os_avx512) {
    LogLine(L"  This CPU has AVX-512, but the OS doesn't save its state, so it can't be used.",
            kLogWarnColor);
  }
  return true;
}

bool ShouldTest(CPU_FEATURE feature) {
  // The AVX and AVX-512 groups are everything VEX/EVEX encoded; --no-avx cuts
  // the tests off before them, leaving x87 through the SSE family.
  if (g_no_avx && GetFeatureGroup(feature) >= GROUP_AVX) {
    return false;
  }
  return CanExecute(feature);
}

/* ------------------------------ Test inputs ------------------------------- */

// Fills the operand blocks every test reads from. The values are chosen so
// that every floating point result is exactly representable: no rounding
// happens anywhere, so x87, SSE and FMA (fused or not) must all agree with
// the plain C++ reference bit for bit.
static void InitTestInputs() {
  if (s_inputs_ready) {
    return;
  }
  for (int i = 0; i < 16; ++i) {
    s_in_f32[IN_A].f32[i] = static_cast<float>(i) + 1.5f;
    s_in_f32[IN_B].f32[i] = static_cast<float>(i) * 0.25f + 2.0f;
    s_in_f32[IN_C].f32[i] = static_cast<float>(i) * 0.5f - 3.0f;
  }
  for (int i = 0; i < 8; ++i) {
    s_in_f64[IN_A].f64[i] = static_cast<double>(i) + 1.5;
    s_in_f64[IN_B].f64[i] = static_cast<double>(i) * 0.25 + 2.0;
    s_in_f64[IN_C].f64[i] = static_cast<double>(i) * 0.5 - 3.0;
  }
  // Arbitrary but fixed byte patterns, with a mix of high bits set and clear
  // (pshufb treats a set high bit in its control byte specially).
  for (int i = 0; i < 64; ++i) {
    s_in_int[IN_A].u8[i] = static_cast<uint8_t>(i * 37 + 11);
    s_in_int[IN_B].u8[i] = static_cast<uint8_t>(i * 29 + 7);
    s_in_int[IN_C].u8[i] = static_cast<uint8_t>(i * 53 + 3);
  }
  // The AES state and round key, repeated in every 128 bit lane.
  for (int i = 0; i < 64; ++i) {
    s_in_aes[IN_A].u8[i] = kAesState[i % 16];
    s_in_aes[IN_B].u8[i] = kAesRoundKey[i % 16];
  }
  s_inputs_ready = true;
}

/* -------------------------- Reference results ----------------------------- */
// Each computes, in plain C++, what the matching routine in src/asm/ must
// produce. `expected` arrives zeroed; anything a routine doesn't write stays 0.

static void ExpectX87(const TEST_BLOCK* in, TEST_BLOCK* expected) {
  expected->f32[0] = in[IN_A].f32[0] * in[IN_B].f32[0];
}

// pmullw: low 16 bits of each 16 bit product, `lanes` of them.
static void ExpectMul16(const TEST_BLOCK* in, TEST_BLOCK* expected, int lanes) {
  for (int i = 0; i < lanes; ++i) {
    expected->u16[i] = static_cast<uint16_t>(static_cast<uint32_t>(in[IN_A].u16[i]) *
                                             static_cast<uint32_t>(in[IN_B].u16[i]));
  }
}

// pmulld: low 32 bits of each 32 bit product.
static void ExpectMul32(const TEST_BLOCK* in, TEST_BLOCK* expected, int lanes) {
  for (int i = 0; i < lanes; ++i) {
    expected->u32[i] = in[IN_A].u32[i] * in[IN_B].u32[i];
  }
}

// mulps
static void ExpectMulF32(const TEST_BLOCK* in, TEST_BLOCK* expected, int lanes) {
  for (int i = 0; i < lanes; ++i) {
    expected->f32[i] = in[IN_A].f32[i] * in[IN_B].f32[i];
  }
}

// One AES round, `lanes` 128 bit lanes of it.
static void ExpectAesRound(TEST_BLOCK* expected, int lanes) {
  for (int i = 0; i < lanes * 16; ++i) {
    expected->u8[i] = kAesResult[i % 16];
  }
}

static void ExpectMmx(const TEST_BLOCK* in, TEST_BLOCK* expected) {
  ExpectMul16(in, expected, 4);
}

static void ExpectSse(const TEST_BLOCK* in, TEST_BLOCK* expected) {
  ExpectMulF32(in, expected, 4);
}

static void ExpectSse2(const TEST_BLOCK* in, TEST_BLOCK* expected) {
  for (int i = 0; i < 2; ++i) {
    expected->f64[i] = in[IN_A].f64[i] * in[IN_B].f64[i];
  }
}

// haddps: { a0 + a1, a2 + a3, b0 + b1, b2 + b3 }
static void ExpectSse3(const TEST_BLOCK* in, TEST_BLOCK* expected) {
  expected->f32[0] = in[IN_A].f32[0] + in[IN_A].f32[1];
  expected->f32[1] = in[IN_A].f32[2] + in[IN_A].f32[3];
  expected->f32[2] = in[IN_B].f32[0] + in[IN_B].f32[1];
  expected->f32[3] = in[IN_B].f32[2] + in[IN_B].f32[3];
}

// pshufb: each control byte picks a source byte, or zero when its high bit is set.
static void ExpectSsse3(const TEST_BLOCK* in, TEST_BLOCK* expected) {
  for (int i = 0; i < 16; ++i) {
    const uint8_t control = in[IN_B].u8[i];
    expected->u8[i]       = (control & 0x80u) ? 0u : in[IN_A].u8[control & 0x0Fu];
  }
}

static void ExpectSse41(const TEST_BLOCK* in, TEST_BLOCK* expected) {
  ExpectMul32(in, expected, 4);
}

// crc32 r32, r/m32: the bare CRC-32C (Castagnoli) update, bit reflected, with
// none of the usual pre/post inversion.
static void ExpectSse42(const TEST_BLOCK* in, TEST_BLOCK* expected) {
  uint32_t crc = in[IN_B].u32[0] ^ in[IN_A].u32[0];
  for (int bit = 0; bit < 32; ++bit) {
    crc = (crc >> 1) ^ ((crc & 1u) ? kCrc32cPoly : 0u);
  }
  expected->u32[0] = crc;
}

// extrq xmm0, 16, 8: 16 bits starting at bit 8, zero extended.
static void ExpectSse4a(const TEST_BLOCK* in, TEST_BLOCK* expected) {
  expected->u64[0] = (in[IN_A].u64[0] >> 8) & 0xFFFFu;
}

static void ExpectPopcnt(const TEST_BLOCK* in, TEST_BLOCK* expected) {
  uint32_t value = in[IN_A].u32[0];
  uint32_t count = 0u;
  while (value != 0u) {
    value &= (value - 1u); // Clear the lowest set bit.
    ++count;
  }
  expected->u32[0] = count;
}

static void ExpectLzcnt(const TEST_BLOCK* in, TEST_BLOCK* expected) {
  const uint32_t value = in[IN_A].u32[1];
  uint32_t count       = 0u;
  while (count < 32u && (value & (0x80000000u >> count)) == 0u) {
    ++count;
  }
  expected->u32[0] = count;
}

static void ExpectAes(const TEST_BLOCK* in, TEST_BLOCK* expected) {
  UNREFERENCED_PARAMETER(in);
  ExpectAesRound(expected, 1);
}

static void ExpectVaes(const TEST_BLOCK* in, TEST_BLOCK* expected) {
  UNREFERENCED_PARAMETER(in);
  ExpectAesRound(expected, 2);
}

static void ExpectAvx(const TEST_BLOCK* in, TEST_BLOCK* expected) {
  ExpectMulF32(in, expected, 8);
}

static void ExpectAvx2(const TEST_BLOCK* in, TEST_BLOCK* expected) {
  ExpectMul32(in, expected, 8);
}

// a * b + c. Exact for these inputs, so fused and unfused agree.
static void ExpectFma(const TEST_BLOCK* in, TEST_BLOCK* expected) {
  for (int i = 0; i < 8; ++i) {
    expected->f32[i] = in[IN_A].f32[i] * in[IN_B].f32[i] + in[IN_C].f32[i];
  }
}

static void ExpectAvx512(const TEST_BLOCK* in, TEST_BLOCK* expected) {
  ExpectMulF32(in, expected, 16);
}

/* ------------------------------- Test table ------------------------------- */

// clang-format off
// One row per routine in src/asm/, in the order they are run. `also` is a
// second feature the routine needs on top of its own (FEATURE_COUNT = none).
static const SimdTest kTests[] = {
    {L"x87 FPU",      L"fmul",            FEATURE_X87,     FEATURE_COUNT, AsmTestX87,    s_in_f32, ExpectX87},
    {L"MMX",          L"pmullw mm",       FEATURE_MMX,     FEATURE_COUNT, AsmTestMmx,    s_in_int, ExpectMmx},
    {L"SSE",          L"mulps xmm",       FEATURE_SSE,     FEATURE_COUNT, AsmTestSse,    s_in_f32, ExpectSse},
    {L"SSE2",         L"mulpd xmm",       FEATURE_SSE2,    FEATURE_COUNT, AsmTestSse2,   s_in_f64, ExpectSse2},
    {L"SSE3",         L"haddps xmm",      FEATURE_SSE3,    FEATURE_COUNT, AsmTestSse3,   s_in_f32, ExpectSse3},
    {L"SSSE3",        L"pshufb xmm",      FEATURE_SSSE3,   FEATURE_COUNT, AsmTestSsse3,  s_in_int, ExpectSsse3},
    {L"SSE4.1",       L"pmulld xmm",      FEATURE_SSE41,   FEATURE_COUNT, AsmTestSse41,  s_in_int, ExpectSse41},
    {L"SSE4.2",       L"crc32",           FEATURE_SSE42,   FEATURE_COUNT, AsmTestSse42,  s_in_int, ExpectSse42},
    {L"SSE4a (AMD)",  L"extrq xmm",       FEATURE_SSE4A,   FEATURE_COUNT, AsmTestSse4a,  s_in_int, ExpectSse4a},
    {L"POPCNT",       L"popcnt",          FEATURE_POPCNT,  FEATURE_COUNT, AsmTestPopcnt, s_in_int, ExpectPopcnt},
    {L"LZCNT (ABM)",  L"lzcnt",           FEATURE_LZCNT,   FEATURE_COUNT, AsmTestLzcnt,  s_in_int, ExpectLzcnt},
    {L"AES-NI",       L"aesenc xmm",      FEATURE_AES,     FEATURE_COUNT, AsmTestAes,    s_in_aes, ExpectAes},
    {L"AES-NI (VEX)", L"vaesenc xmm",     FEATURE_AES,     FEATURE_AVX,   AsmTestAesAvx, s_in_aes, ExpectAes},
    {L"VAES",         L"vaesenc ymm",     FEATURE_VAES,    FEATURE_AVX,   AsmTestVaes,   s_in_aes, ExpectVaes},
    {L"AVX",          L"vmulps ymm",      FEATURE_AVX,     FEATURE_COUNT, AsmTestAvx,    s_in_f32, ExpectAvx},
    {L"AVX2",         L"vpmulld ymm",     FEATURE_AVX2,    FEATURE_COUNT, AsmTestAvx2,   s_in_int, ExpectAvx2},
    {L"FMA3",         L"vfmadd213ps ymm", FEATURE_FMA3,    FEATURE_COUNT, AsmTestFma3,   s_in_f32, ExpectFma},
    {L"FMA4 (AMD)",   L"vfmaddps ymm",    FEATURE_FMA4,    FEATURE_COUNT, AsmTestFma4,   s_in_f32, ExpectFma},
    {L"AVX-512 F",    L"vmulps zmm",      FEATURE_AVX512F, FEATURE_COUNT, AsmTestAvx512, s_in_f32, ExpectAvx512},
};
// clang-format on

/* ------------------------------ Test running ------------------------------ */

// Why a test can't run, or nullptr when it can: the first of its features that
// is ruled out by --no-avx, missing from the CPU, or not enabled by the OS.
static const wchar_t* GetSkipReason(const CPU_INFO& info, const SimdTest& test) {
  const CPU_FEATURE needed[] = {test.feature, test.also};
  for (size_t i = 0u; i < 2u; ++i) {
    if (needed[i] == FEATURE_COUNT || ShouldTest(needed[i])) {
      continue;
    }
    switch (GetFeatureStatus(info, needed[i])) {
      case STATUS_UNSUPPORTED:
        return L"Skipped (not supported by the CPU)";
      case STATUS_OS_DISABLED:
        return L"Skipped (not enabled by the OS)";
      case STATUS_USABLE:
      default:
        return L"Skipped (--no-avx)"; // Usable, so only the flag can be why
    }
  }
  return nullptr;
}

// Runs one routine: once to check its result against the C++ reference, then
// kTestIterations more times for the timing. Returns whether the result was
// correct; *elapsed_ms gets the timing (0 when the result was wrong, since
// timing a broken routine means nothing).
static bool RunOneTest(const SimdTest& test, double* elapsed_ms) {
  *elapsed_ms = 0.0;
  // Static: over-aligned locals rely on the compiler realigning the stack,
  // which isn't a given on 32 bit.
  static TEST_BLOCK expected;
  static TEST_BLOCK actual;
  memset(&expected, 0, sizeof(expected));
  memset(&actual, 0, sizeof(actual));

  test.expect(test.input, &expected);
  test.run(test.input, &actual);
  if (memcmp(&expected, &actual, sizeof(expected)) != 0) {
    return false;
  }

  LARGE_INTEGER frequency = {};
  LARGE_INTEGER start     = {};
  LARGE_INTEGER end       = {};
  if (!QueryPerformanceFrequency(&frequency) || frequency.QuadPart == 0) {
    return true; // No high resolution timer: correct, just untimed.
  }
  // Through a volatile pointer, so every iteration is a real call.
  const AsmTestFn volatile run = test.run;
  QueryPerformanceCounter(&start);
  for (unsigned int iteration = 0u; iteration < kTestIterations; ++iteration) {
    run(test.input, &actual);
  }
  QueryPerformanceCounter(&end);
  *elapsed_ms = static_cast<double>(end.QuadPart - start.QuadPart) * 1000.0 /
                static_cast<double>(frequency.QuadPart);

  // Still the right answer after all that?
  return memcmp(&expected, &actual, sizeof(expected)) == 0;
}

bool RunTests() {
  const CPU_INFO& info = GetCpuInfo();
  InitTestInputs();

  LogHeader(L"Instruction Tests");
  std::wostringstream intro;
  intro << L"  Each test checks its result, then times " << kTestIterations << L" calls.";
  LogLine(intro.str(), kLogDimColor);
  if (g_no_avx) {
    LogLine(L"  --no-avx: tests are limited to the SSE family and older.", kLogWarnColor);
  }

  unsigned int passed  = 0u;
  unsigned int failed  = 0u;
  unsigned int skipped = 0u;
  double total_ms      = 0.0;
  for (size_t i = 0u; i < sizeof(kTests) / sizeof(kTests[0]); ++i) {
    const SimdTest& test       = kTests[i];
    const wchar_t* skip_reason = GetSkipReason(info, test);
    if (skip_reason != nullptr) {
      LogField(test.name, skip_reason, kLogDimColor);
      ++skipped;
      continue;
    }

    double elapsed_ms = 0.0;
    if (RunOneTest(test, &elapsed_ms)) {
      // "  SSE2 ......... PASS     12.34 ms  (mulpd xmm)"
      std::wostringstream timing;
      timing << std::fixed << std::setprecision(2) << std::setw(10) << elapsed_ms << L" ms";
      LogFieldLabel(test.name);
      LogAppend(L"PASS", kLogGoodColor);
      LogAppend(timing.str(), kLogValueColor);
      LogLine(std::wstring(L"  (") + test.instruction + L")", kLogDimColor);
      total_ms += elapsed_ms;
      ++passed;
    } else {
      LogFieldLabel(test.name);
      LogAppend(L"FAIL", kLogBadColor);
      LogLine(std::wstring(L"  wrong result from ") + test.instruction, kLogBadColor);
      ++failed;
    }
  }

  LogLine();
  std::wostringstream summary;
  summary << L"  " << passed << L" passed, " << failed << L" failed, " << skipped << L" skipped. "
          << L"Total test time: " << std::fixed << std::setprecision(2) << total_ms << L" ms.";
  LogLine(summary.str(), failed == 0u ? kLogValueColor : kLogBadColor);
  return failed == 0u;
}
