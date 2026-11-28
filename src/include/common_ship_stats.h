#pragma once
#include "common_exports.h"
#include "ship_stats_model.h"
struct CShip;

namespace pub { namespace ShipStats {
using shipstats::Level;
using shipstats::Statistic;
using shipstats::Result;
enum class Action { Set, Clear, Save, Reload };
struct Request { Action action{}; Level level{}; char name[64]{}; float value = 300; };
struct Info { bool ready = false, dirty = false, isSet = false; float configured = 0; Result effective{}; char status[256]{}; };
struct Entry { char name[64]{}; char type[64]{}; unsigned id = 0; };
struct Context { unsigned archetype = 0, pilot = 0; };

// Public boundary to the local server. The client never accesses the server model.
COMMON_API Result Resolve(Statistic statistic, Context const& context);
COMMON_API Result ResolveCruiseSpeed(CShip const* ship);
COMMON_API float CruiseSpeed(CShip const* ship);
COMMON_API bool Execute(Request const& request);
COMMON_API bool Describe(Level level, char const* name, Info& result);
COMMON_API bool Catalog(unsigned index, Entry& result);

struct Provider {
    Result (*resolve)(Statistic, Context const&);
    bool (*execute)(Request const&);
    bool (*describe)(Level, char const*, Info&);
    bool (*catalog)(unsigned, Entry&);
};
// Server lifecycle registration; unset before server teardown. Local transport only.
COMMON_API void RegisterProvider(Provider const* provider);
// Loader-owned names survive the hashed archetype ID representation.
COMMON_API void RememberShipNickname(unsigned id, char const* name);
COMMON_API bool ShipNickname(unsigned id, char* name, unsigned capacity);
COMMON_API void ClearShipNicknames();
}}
