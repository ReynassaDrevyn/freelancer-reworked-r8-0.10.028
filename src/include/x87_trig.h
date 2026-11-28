// Freelancer Decomp: a reimplementation of the Freelancer (2003) game client and engine,
// faithful to the behaviour of the original game.
// This file was reconstructed by reverse engineering the binaries of Freelancer 1.1,
// developed by Digital Anvil.
// Author: Giperion.

#pragma once

// Retail trigonometry: the x87 instructions VC6 inlines for sin / cos / tan / atan / atan2.
//
// Retail Common.dll never imports _CIsin/_CIcos/_CItan/_CIatan/_CIatan2: every sin, cos, tan,
// atan and atan2 is inlined as one FSIN / FCOS / FPTAN / FPATAN instruction on the x87 stack,
// with no range reduction and no SSE2 path (e.g. .text:06350b32, 062883c0, 06358c1c). The UCRT
// sin/cos/tan/atan/atan2 the port would otherwise call dispatch to an SSE2 implementation
// whenever MXCSR and the x87 exception masks are at their defaults, so their last bits differ
// from the x87 instruction. These helpers execute the instruction itself.
//
// Rounding: FSIN, FCOS, FPTAN and FPATAN ignore the x87 precision control and return a 64-bit
// significand. The result is rounded exactly once, to the width retail stores it at:
//   - the plain names return double (FSTP qword): retail keeps the result on the x87 stack
//     (the port's convention for a value retail keeps on the stack is double);
//   - the ...F names return float (FSTP dword straight from the register): retail stores the
//     result to a float right after the instruction. Never write (float)X87Sin(A) for such a
//     site: that rounds 80 -> 53 -> 24 bits where retail rounds 80 -> 24 once.
// The argument is passed as double; every retail argument found so far is a float load or a
// PC-rounded x87 product / quotient, which a double holds exactly.
//
// NOT here: asin / acos. Retail calls MSVCRT _CIasin / _CIacos (IAT thunks .text:06391fce /
// 06391fc2). On the target system the system msvcrt.dll's _CIasin / _CIacos and ucrtbase's
// asin / acos dispatch, with default MXCSR and masked x87 exceptions, to the same SSE2 code
// (instruction streams and constant tables compared byte for byte), so CRT asin / acos already
// match retail; see the tracker notes of 06350a60.
//
// Out-of-range operands (|x| >= 2^63) behave as the instruction does: FSIN / FCOS / FPTAN set
// C2 and leave the operand unchanged; retail has no fallback either.

// Since the float switch (M15) these are the C runtime functions. The names are kept so the
// call sites still say which result width they want: the plain names return double, the
// ...F names round once to float.
#include <cmath>

inline double X87Sin(double Angle) { return std::sin(Angle); }
inline float X87SinF(double Angle) { return static_cast<float>(std::sin(Angle)); }
inline double X87Cos(double Angle) { return std::cos(Angle); }
inline float X87CosF(double Angle) { return static_cast<float>(std::cos(Angle)); }
inline double X87Tan(double Angle) { return std::tan(Angle); }
inline float X87TanF(double Angle) { return static_cast<float>(std::tan(Angle)); }
inline double X87Atan(double X) { return std::atan(X); }
inline float X87AtanF(double X) { return static_cast<float>(std::atan(X)); }
inline double X87Atan2(double Y, double X) { return std::atan2(Y, X); }
inline float X87Atan2F(double Y, double X) { return static_cast<float>(std::atan2(Y, X)); }
