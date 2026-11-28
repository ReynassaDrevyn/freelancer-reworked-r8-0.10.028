#include "settings_registry.h"

#include <algorithm>
#include <charconv>
#include <cctype>
#include <climits>
#include <cstdio>
#include <cmath>
#include <iomanip>
#include <limits>
#include <locale>
#include <sstream>
#include <type_traits>

namespace settings {
namespace {
bool SameKey(const std::string& left, const std::string& right)
{
    return left.size() == right.size() && std::equal(left.begin(), left.end(), right.begin(),
        [](unsigned char a, unsigned char b) { return std::tolower(a) == std::tolower(b); });
}

std::string Trim(const std::string& input)
{
    size_t first = input.find_first_not_of(" \t\r");
    if (first == std::string::npos)
        return {};
    return input.substr(first, input.find_last_not_of(" \t\r") - first + 1);
}

bool ParseInteger(const std::string& text, int64_t& value)
{
    auto result = std::from_chars(text.data(), text.data() + text.size(), value);
    if (result.ec == std::errc::result_out_of_range && result.ptr == text.data() + text.size())
    {
        value = text.front() == '-' ? INT64_MIN : INT64_MAX;
        return true;
    }
    return result.ec == std::errc{} && result.ptr == text.data() + text.size();
}
}

const Entry* Registry::Find(const std::string& key) const
{
    for (const Entry& entry : entries)
        if (SameKey(entry.key, key))
            return &entry;
    return nullptr;
}

void Registry::Add(Entry entry)
{
    if (Find(entry.key))
        return;
    entry.value = entry.initial;
    entries.push_back(std::move(entry));
}

bool Registry::Set(const std::string& key, Value value, bool notify)
{
    for (Entry& entry : entries)
    {
        if (!SameKey(entry.key, key))
            continue;
        if (value.index() != entry.initial.index())
            return false;
        if (auto* integer = std::get_if<int64_t>(&value))
        {
            if (entry.minimum > static_cast<double>(INT64_MIN) && *integer < entry.minimum)
                *integer = static_cast<int64_t>(entry.minimum);
            if (entry.maximum < static_cast<double>(INT64_MAX) && *integer > entry.maximum)
                *integer = static_cast<int64_t>(entry.maximum);
        }
        if (auto* real = std::get_if<double>(&value))
        {
            if (!std::isfinite(*real))
                return false;
            *real = std::clamp(*real, entry.minimum, entry.maximum);
        }
        if (auto* choice = std::get_if<Choice>(&value))
        {
            if (entry.choices.empty())
                return false;
            choice->index = std::clamp(choice->index, 0, static_cast<int>(entry.choices.size() - 1));
        }
        if (entry.value == value)
            return true;
        entry.value = std::move(value);
        if (notify && entry.apply)
            entry.apply(entry.value);
        return true;
    }
    return false;
}

bool Registry::SetText(const std::string& key, const std::string& text, bool notify)
{
    auto* entry = Find(key);
    if (!entry)
        return false;
    if (std::holds_alternative<std::string>(entry->initial))
        return Set(key, text, notify);
    if (std::holds_alternative<Binding>(entry->initial))
        return Set(key, Binding{text}, notify);
    const auto literal = Trim(text);
    if (std::holds_alternative<int64_t>(entry->initial))
    {
        int64_t integer = 0;
        return ParseInteger(literal, integer) && Set(key, integer, notify);
    }
    if (std::holds_alternative<Choice>(entry->initial))
    {
        int64_t integer = 0;
        return ParseInteger(literal, integer) && Set(key, Choice{int(std::clamp(
            integer, int64_t{0}, int64_t{INT_MAX}))}, notify);
    }
    if (std::holds_alternative<bool>(entry->initial))
    {
        if (SameKey(literal, "true") || literal == "1")
            return Set(key, true, notify);
        if (SameKey(literal, "false") || literal == "0")
            return Set(key, false, notify);
        return false;
    }
    double number = 0;
    std::istringstream parser(literal);
    parser.imbue(std::locale::classic());
    return (parser >> number) && parser.peek() == EOF && Set(key, number, notify);
}

void Registry::ApplyProfileValues() const
{
    for (const Entry& entry : entries)
        if (entry.storage == Storage::Profile && entry.apply)
            entry.apply(entry.value);
}

void Registry::Reset(const std::string& category, const std::string& key)
{
    for (const Entry& entry : entries)
        if (entry.storage != Storage::GameData && (category.empty() || entry.category == category) &&
            (key.empty() || entry.key == key))
            Set(entry.key, entry.initial);
}

bool Registry::Read(std::istream& input)
{
    std::string line;
    if (!std::getline(input, line) || Trim(line) != "[Freelancer Settings 1]")
        return false;
    while (std::getline(input, line))
    {
        std::istringstream row(line);
        std::string key, value;
        if (row >> std::quoted(key) >> std::quoted(value))
        {
            const auto* entry = Find(key);
            if (entry && entry->storage == Storage::Profile)
                SetText(key, value, false);
        }
    }
    return !input.bad();
}

void Registry::Write(std::ostream& output) const
{
    output << "[Freelancer Settings 1]\n";
    for (const Entry& entry : entries)
        if (entry.storage == Storage::Profile)
            output << std::quoted(entry.key) << ' ' << std::quoted(ToText(entry.value)) << '\n';
}

bool Registry::ImportPerfOptions(std::istream& input)
{
    std::string section, line;
    bool validVersion = false;
    std::vector<std::pair<std::string, std::string>> options;
    while (std::getline(input, line))
    {
        line = Trim(line.substr(0, line.find(';')));
        if (!line.empty() && line.front() == '[' && line.back() == ']')
        {
            section = line.substr(1, line.size() - 2);
            continue;
        }
        const auto equals = line.find('=');
        if (equals == std::string::npos)
            continue;
        auto key = Trim(line.substr(0, equals));
        auto text = Trim(line.substr(equals + 1));
        if (SameKey(section, "PerfVersion") && SameKey(key, "version"))
        {
            std::istringstream version(text);
            double number = 0;
            validVersion = (version >> number) && number >= 5;
        }
        else if (SameKey(section, "PerfOptions") || SameKey(section, "Client") ||
                 (SameKey(section, "PerfVersion") && SameKey(key, "SkipMachineWarnings")))
        {
            options.emplace_back(std::move(key), std::move(text));
        }
        else if (SameKey(section, "Display"))
        {
            if (SameKey(key, "size"))
            {
                const auto comma = text.find(',');
                if (comma != std::string::npos)
                {
                    options.emplace_back("display_width", text.substr(0, comma));
                    options.emplace_back("display_height", text.substr(comma + 1));
                }
            }
            else
                options.emplace_back("display_" + key, std::move(text));
        }
    }
    if (!validVersion)
        return false;

    for (const auto& option : options)
    {
        const auto* entry = Find(option.first);
        if (!entry || entry->storage != Storage::Profile)
            continue;
        if (SetText(entry->key, option.second, false))
            continue;
        if (std::holds_alternative<bool>(entry->initial))
        {
            std::istringstream number(option.second);
            number.imbue(std::locale::classic());
            double value = 0;
            if (number >> value)
                Set(entry->key, value > 0.5, false);
        }
    }
    return true;
}

std::string ToText(const Value& value)
{
    return std::visit([](const auto& item) -> std::string {
        using Type = std::decay_t<decltype(item)>;
        if constexpr (std::is_same_v<Type, bool>)
            return item ? "true" : "false";
        else if constexpr (std::is_same_v<Type, Binding>)
            return item.name;
        else if constexpr (std::is_same_v<Type, Choice>)
            return std::to_string(item.index);
        else if constexpr (std::is_same_v<Type, std::string>)
            return item;
        else
        {
            std::ostringstream out;
            out.imbue(std::locale::classic());
            out << std::setprecision(std::numeric_limits<double>::max_digits10) << item;
            return out.str();
        }
    }, value);
}

const char* ScopeName(Scope scope)
{
    switch (scope)
    {
    case Scope::Player: return "Player";
    case Scope::GameRule: return "Game rules";
    case Scope::Developer: return "Developer";
    }
    return "";
}
}
