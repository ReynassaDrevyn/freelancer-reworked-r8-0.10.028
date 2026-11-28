// Freelancer Reworked: offline numerical checks for the float switch (M15-M17).
// Built and run by tools/verify_float_switch.py; not part of Freelancer.sln.
//
// A test only emits values. The same program built from the x87 assembly recorded the
// reference files in src/FloatTests/golden/; the Python driver compares a new run with them.
// Inputs must be exact in every build: integers from the generator below, scaled by a power
// of two. Never derive an input from floating-point arithmetic that could round differently.

#pragma once

#ifdef __cplusplus
extern "C" {
#endif

void FtGroup(const char* Name); // starts a named group of values
void FtF(float Value);
void FtD(double Value);
void FtI(long long Value); // compared exactly

unsigned int FtNext(void);             // deterministic 32-bit generator
float FtDyadic(int Range, int Shift);  // k / 2^Shift with |k| <= Range, exactly representable
float FtUnit(void);                    // k / 65536 in [-1, 1]
float FtFraction(void);                // k / 1024 in [0, 1]

#ifdef __cplusplus
}
#endif
