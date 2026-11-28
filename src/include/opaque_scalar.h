#pragma once
#include <cstdint>

// Retail APIs sometimes transport a numeric DWORD in an opaque argument. These
// helpers are for documented scalar contracts only, never recoverable pointers.
inline unsigned long OpaqueScalarWord(const void* Value)
{
    const std::uintptr_t ScalarBits = reinterpret_cast<std::uintptr_t>(Value) & UINT32_MAX;
    return static_cast<unsigned long>(ScalarBits);
}
// Some reconstructed routines deliberately seed a numeric output/scratch DWORD
// with address bits before an optional writer runs. Preserve that Win32 quirk;
// the result is not an object identity or a pointer to be recovered.
inline unsigned long LegacyScratchWord(const void* Address)
{
    const std::uintptr_t ScratchBits = reinterpret_cast<std::uintptr_t>(Address) & UINT32_MAX;
    return static_cast<unsigned long>(ScratchBits);
}
