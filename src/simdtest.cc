// Copyright (c) 2026 Alex313031

// Test dispatch/checking functions

#include "simdtest.h"

/* ------------------------------ Static state ------------------------------ */

// Status words in the feature listing.
static constexpr wchar_t kYes[]        = L"Yes";
static constexpr wchar_t kNo[]         = L"No";
static constexpr wchar_t kOsDisabled[] = L"CPU only (not enabled by the OS)";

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

  if (info.has_hypervisor) {
    LogField(L"Hypervisor", info.raw_hypervisor[0] != L'\0' ? info.raw_hypervisor : L"Unknown",
             kLogWarnColor);
  }
}

void ReportOsSupport(const CPU_INFO& info) {
  LogHeader(L"Operating System Support");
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

bool RunTests() {
  // TODO(Alex313031): Dispatch to the src/asm/ routines, gated on ShouldTest().
  LogLine();
  if (g_no_avx) {
    LogLine(L"  --no-avx: tests are limited to the SSE family and older.", kLogWarnColor);
  }
  LogLine(L"  Instruction tests are not implemented yet.", kLogDimColor);
  return false;
}
