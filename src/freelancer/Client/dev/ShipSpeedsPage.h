#pragma once
#include "common_ship_stats.h"
#include "../settings_registry.h"
#include "../../../thirdparty/imgui/imgui.h"
#include <array>
#include <set>

namespace dev {
class ShipSpeedsPage {
    using Level = pub::ShipStats::Level;
    using Action = pub::ShipStats::Action;
    std::array<pub::ShipStats::Request, 16> queue{};
    unsigned count = 0;
    std::vector<pub::ShipStats::Entry> ships;
    std::vector<std::string> types;
    std::string selectedShip, selectedType;
    std::array<pub::ShipStats::Info, 4> rows{};
    std::array<float, 4> edit{{300, 700, 300, 300}};
    bool overflow = false;
    static char const* Source(Level level) {
        switch (level) {
        case Level::Player: return "player-only"; case Level::Ship: return "exact ship";
        case Level::Type: return "ship type"; case Level::Default: return "default";
        default: return "global constants.ini";
        }
    }
    void Queue(Action action, Level level = Level::Default, char const* name = "", float value = 300) {
        if (count == queue.size()) { overflow = true; return; }
        auto& request = queue[count++]; request = {}; request.action = action; request.level = level;
        strncpy_s(request.name, name, _TRUNCATE); request.value = value;
    }
    void DescribeSetting(unsigned index, const char* level, const std::string& name = {})
    {
        const auto& info = rows[index];
        if (!info.ready)
            return;
        const std::string key = "cruise." + std::string(level) + (name.empty() ? "" : "." + name);
        auto& registry = settings::Client();
        if (!registry.Find(key))
            registry.Add({key, "Cruise speed (" + std::string(level) +
                          (name.empty() ? ")" : ", " + name + ")"), "Ship speeds",
                          "Effective cruise speed. Use the Ship speeds tab to edit and save ship_stats.ini.",
                          settings::Scope::GameRule, 300.0, 0, 100000, {},
                          settings::Timing::Live, settings::Storage::GameData});
        registry.Set(key, static_cast<double>(info.effective.value), false);
    }

    void Row(unsigned i, char const* label, Level level, std::string const& name = {}) {
        auto const& info = rows[i];
        ImGui::PushID(int(i)); ImGui::SeparatorText(label);
        if (info.isSet) ImGui::Text("Set here: %.1f", info.configured);
        else ImGui::TextUnformatted("Set here: not set");
        ImGui::Text("Effective: %.1f (from %s)", info.effective.value, Source(info.effective.source));
        ImGui::SetNextItemWidth(180); ImGui::InputFloat("Speed", &edit[i], 10, 100, "%.1f");
        ImGui::SameLine(); if (ImGui::Button("Apply")) Queue(Action::Set, level, name.c_str(), edit[i]);
        ImGui::SameLine(); if (ImGui::Button("Clear override")) Queue(Action::Clear, level, name.c_str());
        ImGui::PopID();
    }
public:
    // Called from DevOverlayTick, never from the renderer's draw callback.
    void Tick(bool opened) {
        for (unsigned i = 0; i < count; ++i) pub::ShipStats::Execute(queue[i]);
        count = 0;
        if (!opened) return;
        pub::ShipStats::Describe(Level::Default, "", rows[0]);
        if (!rows[0].ready) { ships.clear(); types.clear(); return; }
        if (ships.empty()) {
            std::set<std::string> loadedTypes;
            pub::ShipStats::Entry entry{};
            for (unsigned i = 0; i < shipstats::Model::MaxEntries && pub::ShipStats::Catalog(i, entry); ++i) {
                ships.push_back(entry); loadedTypes.insert(entry.type);
            }
            types.assign(loadedTypes.begin(), loadedTypes.end());
            if (!ships.empty()) selectedShip = ships.front().name;
            if (!types.empty()) selectedType = types.front();
        }
        pub::ShipStats::Describe(Level::Player, selectedShip.c_str(), rows[1]);
        pub::ShipStats::Describe(Level::Type, selectedType.c_str(), rows[2]);
        pub::ShipStats::Describe(Level::Ship, selectedShip.c_str(), rows[3]);
        DescribeSetting(0, "default");
        DescribeSetting(1, "player");
        if (!selectedType.empty()) DescribeSetting(2, "type", selectedType);
        if (!selectedShip.empty()) DescribeSetting(3, "ship", selectedShip);
    }
    void Reset() { count = 0; ships.clear(); types.clear(); rows = {}; overflow = false; }
    void Draw() {
        ImGui::TextWrapped("Cruise speeds: player-only overrides exact ship, then ship type, then default, then constants.ini. Ship/type values below describe NPCs; player-only overrides apply to players.");
        ImGui::TextUnformatted(rows[0].status);
        if (!rows[0].ready) return;
        if (overflow) ImGui::TextUnformatted("Request queue was full. Retry the last change.");
        ImGui::TextUnformatted(rows[0].dirty ? "Unsaved live changes" : "Settings match the loaded file");
        if (ImGui::Button("Save to ship_stats.ini")) Queue(Action::Save);
        ImGui::SameLine(); if (ImGui::Button("Reload (discard unsaved)")) Queue(Action::Reload);
        Row(0, "Default for all ships", Level::Default);
        ImGui::Text("Player fallback shown for: %s", selectedShip.c_str());
        Row(1, "Player-only", Level::Player);
        if (ImGui::BeginCombo("Ship type", selectedType.c_str())) {
            for (auto const& type : types) if (ImGui::Selectable(type.c_str(), type == selectedType)) selectedType = type;
            ImGui::EndCombo();
        }
        if (!selectedType.empty()) Row(2, "Selected type", Level::Type, selectedType);
        if (ImGui::BeginCombo("Exact ship", selectedShip.c_str())) {
            for (auto const& ship : ships) if (ImGui::Selectable(ship.name, selectedShip == ship.name)) selectedShip = ship.name;
            ImGui::EndCombo();
        }
        if (!selectedShip.empty()) Row(3, "Selected ship", Level::Ship, selectedShip);
        ImGui::TextWrapped("Changes apply live, including ships already cruising. Save writes DATA_EXTRA/ship_stats.ini; Reload restores that file's values. Cruise charge time, disruption and trade lanes are unchanged.");
    }
};
}
