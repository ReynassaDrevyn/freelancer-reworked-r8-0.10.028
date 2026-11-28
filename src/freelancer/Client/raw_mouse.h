#pragma once
#include <windows.h>
#include <cstdint>

namespace input {
struct RawMotion { bool absolute; LONG x, y; int wheel; unsigned down, up; };
// Relative consumers can continue to turn even when the Windows pointer is clipped.
inline POINT WalkMouseDelta(bool windowsPointer, const RawMotion& raw, POINT movement)
{
    if (!windowsPointer || raw.absolute)
        return movement;
    return {raw.x, raw.y};
}

inline bool FollowClientPointer(bool available, POINT point, int& x, int& y)
{
    if (!available || (point.x == x && point.y == y))
        return false;
    x = point.x;
    y = point.y;
    return true;
}

struct RawMouse {
    int wheelRemainder = 0;
    void Reset() { wheelRemainder = 0; }
    RawMotion Translate(RAWMOUSE const& raw, RECT const& desktop) {
        RawMotion event{}; event.absolute = (raw.usFlags & MOUSE_MOVE_ABSOLUTE) != 0;
        event.x = raw.lLastX; event.y = raw.lLastY;
        if (event.absolute) {
            event.x = desktop.left + LONG(int64_t(raw.lLastX) * (desktop.right - desktop.left - 1) / 65535);
            event.y = desktop.top + LONG(int64_t(raw.lLastY) * (desktop.bottom - desktop.top - 1) / 65535);
        }
        for (unsigned i = 0; i < 5; ++i) {
            if (raw.usButtonFlags & (1u << (i * 2))) event.down |= 1u << i;
            if (raw.usButtonFlags & (2u << (i * 2))) event.up |= 1u << i;
        }
        if (raw.usButtonFlags & RI_MOUSE_WHEEL) {
            wheelRemainder += static_cast<SHORT>(raw.usButtonData);
            event.wheel = wheelRemainder / WHEEL_DELTA;
            wheelRemainder %= WHEEL_DELTA;
        }
        return event;
    }
};
}
