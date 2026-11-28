#pragma once

#include "common_misc.h"
#include <algorithm>
#include <cstdlib>
#include <cstring>
#include <string>

enum class SaveTextFormat { Fls1, PlainSave, Seed };

inline SaveTextFormat GetSaveTextFormat(const char* path, bool encoded)
{
    if (encoded)
        return SaveTextFormat::Fls1;
    const auto* extension = std::strrchr(path, '.');
    return extension && _stricmp(extension, ".seed") == 0 ? SaveTextFormat::Seed : SaveTextFormat::PlainSave;
}

inline bool ReadSaveText(const char* text, SaveTextFormat format, std::wstring& result)
{
    if (!text)
        return false;
    wchar_t wide[1024]{};
    const size_t length = std::strlen(text);
    const size_t units = length / 4;
    const bool hasHexEncoding = length % 4 == 0 && units < _countof(wide) &&
                                std::strspn(text, "0123456789ABCDEFabcdef") == length;
    if (hasHexEncoding && format != SaveTextFormat::Seed)
    {
        HexToWide(text, wide);
        if (format == SaveTextFormat::Fls1 ||
            std::none_of(wide, wide + units, [](wchar_t unit) {
                return unit < 0x20 || (unit >= 0x7f && unit <= 0x9f) ||
                       (unit >= 0xd800 && unit <= 0xdfff);
            }))
        {
            result.assign(wide);
            return true;
        }
    }
    if (format == SaveTextFormat::Fls1)
        return false;

    size_t converted = 0;
    if (mbstowcs_s(&converted, wide, text, _TRUNCATE) != 0)
        return false;
    result.assign(wide);
    return true;
}
