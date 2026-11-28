#pragma once

// Pure value/configuration model. The server owns the live instance; no save data.
#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <map>
#include <sstream>
#include <string>
#include <vector>

namespace shipstats {
enum class Statistic { CruiseSpeed };
enum class Level { Global, Default, Type, Ship, Player };
enum class ModifierKind { Add, Multiply };
struct Modifier { Statistic statistic; ModifierKind kind; float value; };
struct Result { float value; Level source; };
inline std::string Lower(std::string s) {
    for (char& c : s) if (c >= 'A' && c <= 'Z') c += 'a' - 'A';
    return s;
}
inline std::string Trim(std::string s) {
    auto a = s.find_first_not_of(" \t\r\n");
    return a == std::string::npos ? "" : s.substr(a, s.find_last_not_of(" \t\r\n") - a + 1);
}
inline bool ValidName(std::string const& name) {
    if (name.empty() || name.size() >= 64) return false;
    return name.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_-") == std::string::npos;
}
inline bool KnownKey(std::string const& key) {
    return key == "default" || key == "player" ||
        (key.compare(0, 5, "ship.") == 0 && ValidName(key.substr(5))) ||
        (key.compare(0, 5, "type.") == 0 && ValidName(key.substr(5)));
}
inline bool ValidSpeed(float value) { return std::isfinite(value) && value > 0 && value <= 100000; }
inline std::string Key(Level level, std::string name = {}) {
    switch (level) {
    case Level::Default: return "default";
    case Level::Player: return "player";
    case Level::Ship: return "ship." + Lower(name);
    case Level::Type: return "type." + Lower(name);
    default: return {};
    }
}
class Model {
public:
    static constexpr size_t MaxBytes = 1024 * 1024, MaxEntries = 4096;
    std::map<std::string, float> values;
    std::string original;
    bool dirty = false;

    bool Load(std::string const& text, std::string& error) {
        if (text.size() > MaxBytes) { error = "ship_stats.ini exceeds 1 MiB"; return false; }
        std::map<std::string, float> parsed;
        std::istringstream input(text); std::string line, section;
        while (std::getline(input, line)) {
            auto clean = Trim(line.substr(0, line.find_first_of(";#")));
            if (clean.size() >= 2 && clean.front() == '[' && clean.back() == ']') {
                section = Lower(Trim(clean.substr(1, clean.size() - 2))); continue;
            }
            if (section != "cruise") continue;
            auto split = clean.find('='); if (split == std::string::npos) continue;
            auto key = Lower(Trim(clean.substr(0, split)));
            if (!KnownKey(key)) continue;
            auto number = Trim(clean.substr(split + 1)); char* end = nullptr;
            float speed = std::strtof(number.c_str(), &end);
            if (end == number.c_str() || *end || !ValidSpeed(speed)) {
                error = "Invalid cruise speed for " + key; return false;
            }
            parsed[key] = speed;
            if (parsed.size() > MaxEntries) { error = "Too many ship speed entries"; return false; }
        }
        values = std::move(parsed); original = text; dirty = false; error.clear(); return true;
    }
    bool Set(Level level, std::string const& name, float value, bool clear) {
        auto key = Key(level, name);
        if (!KnownKey(key) || (!clear && !ValidSpeed(value))) return false;
        if (clear) values.erase(key);
        else {
            if (values.size() >= MaxEntries && values.find(key) == values.end()) return false;
            values[key] = value;
        }
        dirty = true; return true;
    }
    Result Resolve(Statistic stat, std::string const& ship, std::string const& type,
                   bool player, float global, std::vector<Modifier> const& modifiers = {}) const {
        Result result{global, Level::Global};
        if (stat != Statistic::CruiseSpeed) return result;
        for (auto const& level : {Level::Default, Level::Type, Level::Ship, Level::Player}) {
            if (level == Level::Player && !player) continue;
            auto it = values.find(Key(level, level == Level::Type ? type : ship));
            if (it != values.end()) result = {it->second, level};
        }
        // Stable list order within each phase, regardless of input interleaving.
        for (auto kind : {ModifierKind::Add, ModifierKind::Multiply})
            for (auto const& modifier : modifiers)
                if (modifier.statistic == stat && modifier.kind == kind)
                    result.value = kind == ModifierKind::Add ? result.value + modifier.value : result.value * modifier.value;
        if (!ValidSpeed(result.value)) result.value = global;
        return result;
    }
    std::string Serialize() const {
        std::istringstream input(original); std::string output, line, section;
        std::map<std::string, bool> written;
        size_t insertAt = std::string::npos;
        std::string newline = original.find("\r\n") == std::string::npos ? "\n" : "\r\n";
        while (std::getline(input, line)) {
            bool cr = !line.empty() && line.back() == '\r'; if (cr) line.pop_back();
            auto comment = line.find_first_of(";#");
            auto clean = Trim(line.substr(0, comment));
            if (clean.size() >= 2 && clean.front() == '[' && clean.back() == ']')
                section = Lower(Trim(clean.substr(1, clean.size() - 2)));
            auto split = clean.find('=');
            auto key = split == std::string::npos ? "" : Lower(Trim(clean.substr(0, split)));
            if (section == "cruise" && KnownKey(key)) {
                auto it = values.find(key);
                if (it != values.end()) {
                    std::ostringstream value; value.precision(9); value << it->second;
                    auto equal = line.find('=');
                    line = line.substr(0, equal + 1) + " " + value.str() +
                        (comment == std::string::npos ? "" : " " + line.substr(comment));
                    written[key] = true;
                } else line = comment == std::string::npos ? "" : line.substr(comment);
            }
            output += line + (cr ? "\r\n" : "\n");
            if (section == "cruise") {
                insertAt = output.size();
                newline = cr ? "\r\n" : "\n";
            }
        }
        std::string additions;
        for (auto const& entry : values) if (!written[entry.first]) {
            std::ostringstream value; value.precision(9); value << entry.second;
            additions += entry.first + " = " + value.str() + newline;
        }
        if (!additions.empty()) {
            if (insertAt == std::string::npos) output += "[Cruise]" + newline + additions;
            else output.insert(insertAt, additions);
        }
        return output;
    }
};
} // namespace shipstats
