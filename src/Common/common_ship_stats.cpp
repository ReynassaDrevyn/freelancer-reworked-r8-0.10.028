#include "common_ship_stats.h"
#include "common_cobject.h"
#include "common_archetype.h"
#include "common_goods.h"
#include <cstring>

namespace pub { namespace ShipStats {
namespace {
Provider const* server = nullptr; // local server and simulation run on the main thread
std::map<unsigned, std::string> names;
}
void RegisterProvider(Provider const* value) { server = value; }
Result Resolve(Statistic statistic, Context const& context) {
    return server ? server->resolve(statistic, context) : Result{EngineEquipConsts::CRUISING_SPEED, Level::Global};
}
Result ResolveCruiseSpeed(CShip const* ship) {
    if (!ship || !ship->shiparch()) return {EngineEquipConsts::CRUISING_SPEED, Level::Global};
    return Resolve(Statistic::CruiseSpeed, {ship->shiparch()->get_id(), ship->GetOwnerPlayer()});
}
float CruiseSpeed(CShip const* ship) { return ResolveCruiseSpeed(ship).value; }
bool Execute(Request const& request) { return server && server->execute(request); }
bool Describe(Level level, char const* name, Info& result) {
    result = {};
    if (!server) { strcpy_s(result.status, "Start or load a game to edit ship speeds."); return false; }
    return server->describe(level, name, result);
}
bool Catalog(unsigned index, Entry& result) { result = {}; return server && server->catalog(index, result); }
void RememberShipNickname(unsigned id, char const* name) {
    if (name && shipstats::ValidName(name) && (names.size() < shipstats::Model::MaxEntries || names.count(id)))
        names[id] = shipstats::Lower(name);
}
bool ShipNickname(unsigned id, char* name, unsigned capacity) {
    auto it = names.find(id);
    if (!name || it == names.end() || it->second.size() >= capacity) return false;
    strcpy_s(name, capacity, it->second.c_str()); return true;
}
void ClearShipNicknames() { names.clear(); }
}}
