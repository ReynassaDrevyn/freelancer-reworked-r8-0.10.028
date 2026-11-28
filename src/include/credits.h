#pragma once

#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <limits>

using Credits = std::int64_t;
inline constexpr Credits MaxCredits = (std::numeric_limits<Credits>::max)();
inline constexpr Credits NoNextRank = (std::numeric_limits<Credits>::min)();

inline Credits AddCredits(Credits amount, Credits delta)
{
    if (delta > 0 && amount > MaxCredits - delta)
        return MaxCredits;
    constexpr Credits minimum = (std::numeric_limits<Credits>::min)();
    if (delta < 0 && amount < minimum - delta)
        return minimum;
    return amount + delta;
}

// Monetary prices can have fractional credits. Settlements truncate once at the
// original retail conversion point and guard both ends of the integer range.
inline Credits WholeCredits(double value)
{
    if (value >= static_cast<double>(MaxCredits))
        return MaxCredits;
    constexpr Credits minimum = (std::numeric_limits<Credits>::min)();
    if (value <= static_cast<double>(minimum))
        return minimum;
    return std::isnan(value) ? 0 : static_cast<Credits>(value);
}

inline Credits CreditTotal(Credits unitPrice, int quantity)
{
    if (unitPrice <= 0 || quantity <= 0)
        return 0;
    return unitPrice > MaxCredits / quantity ? MaxCredits : unitPrice * quantity;
}

inline Credits ParseCredits(char const* text)
{
    return text ? std::strtoll(text, nullptr, 10) : 0;
}
