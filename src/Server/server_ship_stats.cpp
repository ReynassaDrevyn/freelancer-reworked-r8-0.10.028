#include "server_ship_stats.h"
#include "common_ship_stats.h"
#include "common_archetype.h"
#include "common_goods.h"
#include "dacom.h"
#include <windows.h>
#include <filesystem>
#include <fstream>

namespace {
using namespace pub::ShipStats;
shipstats::Model model;
std::vector<Entry> catalog;
struct Speeds { Result npc, player; };
std::map<unsigned, Speeds> resolved;
std::filesystem::path path;
std::string status;
float cachedGlobal = 0;
char const* TypeName(unsigned bits) {
    // These are shiparch "type" values, NOT the numeric "ship_class" field.
    switch (bits) {
    case 0x10000: return "FIGHTER"; case 0x20000: return "FREIGHTER";
    case 0x40000: return "GUNBOAT"; case 0x80000: return "CRUISER";
    case 0x100000: return "TRANSPORT"; case 0x200000: return "CAPITAL";
    case 0x400000: return "MINING"; default: return "NONE";
    }
}
void Refresh() {
    resolved.clear(); cachedGlobal = EngineEquipConsts::CRUISING_SPEED;
    for (auto const& entry : catalog)
        resolved[entry.id] = {
            model.Resolve(Statistic::CruiseSpeed, entry.name, entry.type, false, cachedGlobal),
            model.Resolve(Statistic::CruiseSpeed, entry.name, entry.type, true, cachedGlobal)};
}
bool Reload() {
    std::error_code error;
    bool exists = std::filesystem::exists(path, error);
    if (error) { status = "Cannot inspect ship_stats.ini"; return false; }
    std::string text;
    if (exists) {
        auto size = std::filesystem::file_size(path, error);
        if (error || size > shipstats::Model::MaxBytes) { status = "Cannot read ship_stats.ini (limit 1 MiB)"; return false; }
        std::ifstream input(path, std::ios::binary);
        if (!input) { status = "Cannot open ship_stats.ini"; return false; }
        text.assign(std::istreambuf_iterator<char>(input), {});
        if (input.bad()) { status = "Failed reading ship_stats.ini"; return false; }
    }
    if (!model.Load(text, status)) return false;
    Refresh(); status = exists ? "Reloaded ship_stats.ini" : "No ship_stats.ini; using global constants"; return true;
}
bool Save() {
    auto text = model.Serialize();
    if (text.size() > shipstats::Model::MaxBytes) { status = "Save exceeds 1 MiB"; return false; }
    // Do not create missing directories or mutate other configuration on failure.
    auto temp = path; temp += L".tmp";
    HANDLE file = CreateFileW(temp.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_NEW, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file == INVALID_HANDLE_VALUE) { status = "Cannot create ship_stats.ini.tmp; changes remain unsaved"; return false; }
    DWORD written = 0;
    bool ok = WriteFile(file, text.data(), static_cast<DWORD>(text.size()), &written, nullptr) && written == text.size();
    ok = FlushFileBuffers(file) && ok; CloseHandle(file);
    if (ok) ok = MoveFileExW(temp.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH) != 0;
    if (!ok) { DeleteFileW(temp.c_str()); status = "Could not save ship_stats.ini; live changes remain unsaved"; return false; }
    model.original = text; model.dirty = false; status = "Saved ship_stats.ini"; return true;
}
Result Resolve(Statistic stat, Context const& context) {
    if (cachedGlobal != EngineEquipConsts::CRUISING_SPEED) Refresh();
    if (stat != Statistic::CruiseSpeed) return {EngineEquipConsts::CRUISING_SPEED, Level::Global};
    auto it = resolved.find(context.archetype);
    if (it != resolved.end()) return context.pilot ? it->second.player : it->second.npc;
    return model.Resolve(stat, {}, {}, context.pilot != 0, cachedGlobal);
}
bool Execute(Request const& request) {
    if (request.action == Action::Save) return Save();
    if (request.action == Action::Reload) return Reload();
    if (request.action != Action::Set && request.action != Action::Clear) { status = "Invalid request"; return false; }
    if (!memchr(request.name, 0, sizeof(request.name))) { status = "Invalid name"; return false; }
    if (request.level == Level::Ship || request.level == Level::Type) {
        bool found = false;
        for (auto const& entry : catalog)
            if (shipstats::Lower(request.level == Level::Ship ? entry.name : entry.type) == shipstats::Lower(request.name)) found = true;
        if (!found) { status = "Choose a loaded ship or type"; return false; }
    }
    if (!model.Set(request.level, request.name, request.value, request.action == Action::Clear)) {
        status = "Speed must be greater than 0 and at most 100000"; return false;
    }
    Refresh(); status = "Applied live; not saved"; return true;
}
bool Describe(Level level, char const* name, Info& result) {
    result = {}; result.ready = true; result.dirty = model.dirty;
    std::string ship, type;
    if ((level == Level::Ship || level == Level::Player) && name) for (auto const& entry : catalog)
        if (shipstats::Lower(entry.name) == shipstats::Lower(name)) { ship = entry.name; type = entry.type; break; }
    if (level == Level::Type && name) type = name;
    auto it = model.values.find(shipstats::Key(level, name ? name : ""));
    result.isSet = it != model.values.end(); if (result.isSet) result.configured = it->second;
    result.effective = model.Resolve(Statistic::CruiseSpeed, ship, type, level == Level::Player, EngineEquipConsts::CRUISING_SPEED);
    strncpy_s(result.status, status.c_str(), _TRUNCATE); return true;
}
bool Catalog(unsigned index, Entry& entry) {
    if (index >= catalog.size()) return false;
    entry = catalog[index]; return true;
}
Provider const provider{Resolve, Execute, Describe, Catalog};
}
void ServerShipStatsStart() {
    ServerShipStatsStop();
    wchar_t executable[32768]{};
    if (!GetModuleFileNameW(nullptr, executable, static_cast<DWORD>(std::size(executable)))) return;
    path = std::filesystem::path(executable).parent_path().parent_path() / "DATA_EXTRA" / "ship_stats.ini";
    for (unsigned i = 0, count = Archetype::GetIdCount(Archetype::AClassShip); i < count; ++i) {
        unsigned id = Archetype::GetId(Archetype::AClassShip, i);
        auto ship = Archetype::GetShip(id); Entry entry{}; entry.id = id;
        if (!ship || !pub::ShipStats::ShipNickname(id, entry.name, sizeof(entry.name))) continue;
        strcpy_s(entry.type, TypeName(ship->ObjectType)); catalog.push_back(entry);
    }
    std::sort(catalog.begin(), catalog.end(), [](Entry const& a, Entry const& b) { return strcmp(a.name, b.name) < 0; });
    if (!Reload()) { Refresh(); FDUMP(0x100001, "Ship speeds: %s", status.c_str()); }
    pub::ShipStats::RegisterProvider(&provider);
}
void ServerShipStatsStop() {
    pub::ShipStats::RegisterProvider(nullptr); model = {}; catalog.clear(); resolved.clear(); status.clear();
}
