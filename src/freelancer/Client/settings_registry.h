#pragma once

#include <cstdint>
#include <filesystem>
#include <functional>
#include <iosfwd>
#include <string>
#include <vector>
#include <variant>

namespace settings {
enum class Scope { Player, GameRule, Developer };
enum class Timing { Live, Restart };
enum class Storage { Profile, GameData, KeyMap, Session };
struct Choice {
    int index;
    bool operator==(Choice other) const { return index == other.index; }
};
struct Binding {
    std::string name;
    bool operator==(const Binding& other) const { return name == other.name; }
};
using Value = std::variant<bool, int64_t, double, Choice, Binding, std::string>;
struct Entry {
    std::string key;
    std::string label;
    std::string category;
    std::string description;
    Scope scope;
    Value initial;
    double minimum = 0;
    double maximum = 1;
    std::vector<std::string> choices{};
    Timing timing = Timing::Live;
    Storage storage = Storage::Profile;
    std::function<void(const Value&)> apply{};
    Value value{false};
};

class Registry {
public:
    const std::vector<Entry>& Entries() const { return entries; }
    const Entry* Find(const std::string& key) const;
    void Add(Entry definition);
    bool Set(const std::string& key, Value value, bool notify = true);
    bool SetText(const std::string& key, const std::string& text, bool notify = true);
    void ApplyProfileValues() const;
    void Reset(const std::string& category = {}, const std::string& key = {});
    bool Read(std::istream& input);
    void Write(std::ostream& output) const;
    bool ImportPerfOptions(std::istream& input);

private:
    std::vector<Entry> entries;
};

std::string ToText(const Value& value);
Registry& Client();
void RegisterClientSettings();
void RefreshGameDataSettings();
bool LoadClientSettings(const std::filesystem::path& legacyFile);
void SaveClientSettings();
void SetRetailOption(const char* key, float value);
const char* ScopeName(Scope scope);
}
