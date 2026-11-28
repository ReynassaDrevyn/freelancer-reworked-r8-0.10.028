#pragma once

inline unsigned CompactNearbyObjects(void** items, unsigned count)
{
    unsigned kept = 0;
    for (unsigned index = 0; index < count; ++index)
    {
        void* item = items[index];
        if (!item)
            continue;
        for (unsigned later = index + 1; later < count; ++later)
            if (items[later] == item)
                items[later] = nullptr;
        items[kept++] = item;
    }
    return kept;
}
