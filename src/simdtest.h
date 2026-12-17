#ifndef SIMDTEST_SIMDTEST_H_
#define SIMDTEST_SIMDTEST_H_

#include "cpuinfo.h"
#include "framework.h"
#include "utils.h"

// Logs the CPU's identity: vendor, model, family/model/stepping, clock speed,
// cores, caches, and the hypervisor if there is one.
void ReportCpuIdentity(const CPU_INFO& info);

// Logs what register state the OS saves (SSE / AVX / AVX-512), which is what
// decides whether an instruction set the CPU has can actually be run.
void ReportOsSupport(const CPU_INFO& info);

// Logs every known instruction set, grouped, each marked as supported,
// present-but-OS-disabled, or unsupported. Returns how many are usable.
unsigned int ReportFeatures(const CPU_INFO& info);

// Runs detection (fresh when `refresh`, else the cached result) and logs the
// full report: the three sections above plus a summary. Returns false when
// the CPU has no CPUID instruction, i.e. there was nothing to report.
bool RunDetection(bool refresh);

// Whether a feature's test may run: the CPU and OS must support it
// (CanExecute), and it must not be ruled out by --no-avx, which stops at the
// SSE family. Every test dispatch must go through this, never CanExecute()
// directly.
bool ShouldTest(CPU_FEATURE feature);

// Runs the src/asm/ routine of every instruction set ShouldTest() allows:
// each is checked against a C++ reference result and then timed, and logged
// as PASS / FAIL / Skipped. Returns false if any test failed.
bool RunTests();

#endif // SIMDTEST_SIMDTEST_H_
