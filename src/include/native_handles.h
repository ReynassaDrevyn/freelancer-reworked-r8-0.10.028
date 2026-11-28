#pragma once
#include <cstdint>
// Opaque native engine pointers with the historic -1 sentinel. The two aliases
// preserve Win32 int/long export spellings; both have pointer width on Win64.
#ifdef _WIN64
using FEngineHandle = std::intptr_t;
#else
using FEngineHandle = long;
#endif
using FEngineIndex = std::intptr_t;
static_assert(sizeof(FEngineHandle) == sizeof(void*), "native engine handle width");
static_assert(sizeof(FEngineIndex) == sizeof(void*), "native engine index width");

#ifdef _WIN64
using FChannelKey = std::uintptr_t;
#else
using FChannelKey = unsigned long;
#endif
constexpr FChannelKey InvalidChannelKey = static_cast<FChannelKey>(-1);
