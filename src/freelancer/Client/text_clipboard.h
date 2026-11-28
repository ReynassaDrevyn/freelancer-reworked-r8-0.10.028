#pragma once

#include <windows.h>
#include <algorithm>
#include <cwchar>
#include <cstring>
#include <string>

inline bool CopyClipboardText(HWND window, wchar_t const* text)
{
    if (!OpenClipboard(window))
        return false;

    size_t const bytes = (std::wcslen(text) + 1) * sizeof(wchar_t);
    HGLOBAL const memory = GlobalAlloc(GMEM_MOVEABLE, bytes);
    bool copied = false;
    if (memory != nullptr)
    {
        void* const destination = GlobalLock(memory);
        if (destination != nullptr)
        {
            std::memcpy(destination, text, bytes);
            GlobalUnlock(memory);
            copied = EmptyClipboard() && SetClipboardData(CF_UNICODETEXT, memory) != nullptr;
        }
        if (!copied)
            GlobalFree(memory);
    }
    CloseClipboard();
    return copied;
}

inline std::wstring ReadClipboardText(HWND window)
{
    std::wstring text;
    if (!OpenClipboard(window))
        return text;
    HGLOBAL const memory = GetClipboardData(CF_UNICODETEXT);
    if (memory != nullptr)
    {
        auto const* buffer = static_cast<wchar_t const*>(GlobalLock(memory));
        if (buffer != nullptr)
        {
            auto const* end = buffer + GlobalSize(memory) / sizeof(wchar_t);
            text.assign(buffer, std::find(buffer, end, L'\0'));
            GlobalUnlock(memory);
        }
    }
    CloseClipboard();
    return text;
}
