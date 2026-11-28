#pragma once

#define FL_DISPLAY_VERSION "VER 0.10.028 x64"
#define FL_WIDEN_IMPL(Text) L##Text
#define FL_WIDEN(Text) FL_WIDEN_IMPL(Text)
inline constexpr char kClientDisplayVersionUtf8[] = FL_DISPLAY_VERSION;
inline constexpr wchar_t kClientDisplayVersion[] = FL_WIDEN(FL_DISPLAY_VERSION);
#undef FL_WIDEN
#undef FL_WIDEN_IMPL
#undef FL_DISPLAY_VERSION
