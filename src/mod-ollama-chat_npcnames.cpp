#include "mod-ollama-chat_modelpeople.h"
#include "mod-ollama-chat_npcnames.h"
#include "CoaPeopleNames.h"
#include "mod-ollama-chat_standing.h"
#include "CoaChatBridge.h"

#include "Chat.h"
#include "Creature.h"
#include "DBCStores.h"
#include "MapMgr.h"
#include "ObjectMgr.h"
#include "Player.h"
#include "ScriptMgr.h"
#include "ObjectAccessor.h"
#include "mod-ollama-chat_world.h"
#include "GridNotifiersImpl.h"
#include "GridNotifiers.h"
#include "CellImpl.h"
#include "World.h"
#include "WorldPacket.h"

#include <algorithm>
#include <cstdio>
#include <list>
#include <unordered_set>
#include <cstdlib>
#include <unordered_map>
#include <vector>

namespace
{
    std::unordered_map<uint32_t, uint32_t> g_kindSpawns;   // entry -> spawns in the world database

    // the people and sex of the creature: its character model knows its race; other models go by the creature's name
    CoaPeopleNames::People const& PeopleOf(Creature const* c, bool& female)
    {
        female = false;
        if (CreatureModelInfo const* mi = sObjectMgr->GetCreatureModelInfo(c->GetDisplayId()))
            female = mi->gender == GENDER_FEMALE;
        if (CreatureDisplayInfoEntry const* di = sCreatureDisplayInfoStore.LookupEntry(c->GetDisplayId()))
            if (CreatureDisplayInfoExtraEntry const* ex = sCreatureDisplayInfoExtraStore.LookupEntry(di->ExtendedDisplayInfoID))
                if (ChrRacesEntry const* race = sChrRacesStore.LookupEntry(ex->DisplayRaceID))
                    if (race->name[0] && *race->name[0])
                        return CoaPeopleNames::ForRace(race->name[0]);
        if (ChrRacesEntry const* race = PeopleOfPlayerModel(c->GetDisplayId(), female); race && race->name[0] && *race->name[0])
            return CoaPeopleNames::ForRace(race->name[0]);
        if (CoaPeopleNames::People const* p = CoaPeopleNames::Find(c->GetName(), true, true))
            return *p;
        return CoaPeopleNames::ForRace("human");
    }

    uint32_t Mix(uint32_t x)
    {
        x ^= x >> 16; x *= 0x7feb352dU; x ^= x >> 15; x *= 0x846ca68bU; x ^= x >> 16;
        return x;
    }

    // the same name for a spawn on every start: drawn from its spawn id
    std::string NameFor(uint32_t spawnId, CoaPeopleNames::People const& p, bool female)
    {
        uint32_t h = Mix(spawnId * 2654435761U + 17);
        std::string name = CoaPeopleNames::First(p, female, Mix(h + 7));
        std::string surname = CoaPeopleNames::Surname(p, h);
        return surname.empty() ? name : name + " " + surname;
    }

}

bool Npc_GenericKind(uint32_t entry)
{
    CreatureTemplate const* t = sObjectMgr->GetCreatureTemplate(entry);
    if (!t || t->rank == CREATURE_ELITE_WORLDBOSS || (t->type != CREATURE_TYPE_HUMANOID && t->type != CREATURE_TYPE_UNDEAD))
        return false;
    auto it = g_kindSpawns.find(entry);
    return it != g_kindSpawns.end() && it->second >= 2;
}

bool Npc_Generic(Creature const* c)
{
    if (!c || c->IsPet() || c->IsSummon() || !c->GetSpawnId())
        return false;
    CreatureTemplate const* t = c->GetCreatureTemplate();
    if (!t || t->rank == CREATURE_ELITE_WORLDBOSS || (t->type != CREATURE_TYPE_HUMANOID && t->type != CREATURE_TYPE_UNDEAD))
        return false;
    auto it = g_kindSpawns.find(t->Entry);
    return it != g_kindSpawns.end() && it->second >= 2;
}

std::string Npc_Name(Creature const* c)
{
    if (!Npc_Generic(c))
        return c ? c->GetName() : "";
    bool female;
    CoaPeopleNames::People const& p = PeopleOf(c, female);
    return NameFor(c->GetSpawnId(), p, female);
}

std::string Npc_Key(Creature const* c)
{
    if (!c)
        return "";
    return Npc_Generic(c) ? "s" + std::to_string(c->GetSpawnId()) : "n" + std::to_string(c->GetEntry());
}

std::string Npc_ZoneOfEntry(uint32_t entry)
{
    // where a creature with a name of its own lives: the zone of its first spawn (looked up once per entry)
    static std::unordered_map<uint32_t, uint32_t> firstSpawn, zoneOf;
    if (firstSpawn.empty())
        for (auto const& [spawnId, d] : sObjectMgr->GetAllCreatureData())
            firstSpawn.emplace(d.id, spawnId);
    auto z = zoneOf.find(entry);
    if (z == zoneOf.end())
    {
        uint32_t zone = 0;
        auto f = firstSpawn.find(entry);
        if (f != firstSpawn.end())
            if (CreatureData const* d = sObjectMgr->GetCreatureData(f->second))
                zone = sMapMgr->GetZoneId(PHASEMASK_NORMAL, d->mapid, d->posX, d->posY, d->posZ);
        z = zoneOf.emplace(entry, zone).first;
    }
    AreaTableEntry const* a = sAreaTableStore.LookupEntry(z->second);
    return a ? a->area_name[0] : "";
}

std::string Npc_DescribeSpawn(uint32_t spawnId)
{
    CreatureData const* d = sObjectMgr->GetCreatureData(spawnId);
    if (!d)
        return "";
    CreatureTemplate const* t = sObjectMgr->GetCreatureTemplate(d->id);
    if (!t)
        return "";
    static std::unordered_map<uint32_t, uint32_t> zoneOf;   // spawns don't move; the lookup loads map data
    auto it = zoneOf.find(spawnId);
    if (it == zoneOf.end())
        it = zoneOf.emplace(spawnId, sMapMgr->GetZoneId(PHASEMASK_NORMAL, d->mapid, d->posX, d->posY, d->posZ)).first;
    std::string zone;
    if (AreaTableEntry const* a = sAreaTableStore.LookupEntry(it->second))
        zone = a->area_name[0];
    return t->Name + "\t" + zone;
}

void Npc_Say(Creature* c, std::string const& text, Player const* target)
{
    if (!c)
        return;
    if (!Npc_Generic(c))
    {
        c->Say(text, LANG_UNIVERSAL, target);
        return;
    }
    WorldPacket data;
    ChatHandler::BuildChatPacket(data, CHAT_MSG_MONSTER_SAY, LANG_UNIVERSAL, c->GetGUID(), target ? target->GetGUID() : ObjectGuid::Empty,
                                 text, 0, Npc_Name(c), target ? target->GetName() : "");
    c->SendMessageToSetInRange(&data, sWorld->getFloatConfig(CONFIG_LISTEN_RANGE_SAY), true);
}

void Npc_SendName(Player* p, Creature const* c)
{
    if (!p || !Npc_Generic(c))
        return;
    char hex[24];
    std::snprintf(hex, sizeof(hex), "0x%016llX", (unsigned long long)c->GetGUID().GetRawValue());
    std::string body = std::string("AFKRP\tnm\t") + hex + "\t" + Npc_Name(c) + "\t" + c->GetName();
    WorldPacket data;
    ChatHandler::BuildChatPacket(data, CHAT_MSG_WHISPER, LANG_ADDON, p, p, body);
    p->SendDirectMessage(&data);
}

void Npc_AnswerName(Player* p, std::string const& guidHex)
{
    uint64_t raw = std::strtoull(guidHex.c_str(), nullptr, 16);
    if (!p || !raw)
        return;
    Creature* c = ObjectAccessor::GetCreature(*p, ObjectGuid(raw));
    // only once they met: a stranger keeps the name of their kind
    if (c && Npc_Generic(c) && Standing_Met(p, Npc_Key(c)))
        Npc_SendName(p, c);
}

namespace
{
    // GUIDs whose names each player's client was told this session: met townsfolk are announced once they come near,
    // so their names stand over their heads without hovering over each of them first
    std::unordered_map<uint32_t, std::unordered_set<uint64_t>> g_told;
    uint32_t g_tellTimer = 0;
    constexpr float TELL_RANGE = 100.0f;
    constexpr uint32_t TELL_EVERY_MS = 3000;
    constexpr size_t TELL_MAX = 25;   // per player and round: a town full of met townsfolk arrives over a few seconds

    struct GenericNearby
    {
        GenericNearby(WorldObject const* obj, float range) : _obj(obj), _range(range) { }
        bool operator()(Creature* c) const { return c && _obj->IsWithinDistInMap(c, _range) && Npc_Generic(c); }
        WorldObject const* _obj;
        float _range;
    };

    void TellNearby(Player* p)
    {
        std::list<Creature*> around;
        GenericNearby check(p, TELL_RANGE);
        Acore::CreatureListSearcher<GenericNearby> searcher(p, around, check);
        Cell::VisitObjects(p, searcher, TELL_RANGE);
        auto& told = g_told[p->GetGUID().GetCounter()];
        size_t sent = 0;
        for (Creature* c : around)
        {
            uint64_t raw = c->GetGUID().GetRawValue();
            if (told.count(raw) || !Standing_Met(p, Npc_Key(c)))
                continue;
            told.insert(raw);
            Npc_SendName(p, c);
            if (++sent >= TELL_MAX)
                break;
        }
    }

    class OllamaNpcNamesPlayer : public PlayerScript
    {
    public:
        OllamaNpcNamesPlayer() : PlayerScript("OllamaNpcNamesPlayer", { PLAYERHOOK_ON_LOGIN, PLAYERHOOK_ON_LOGOUT }) { }
        // a new session: the client's names are gone
        void OnPlayerLogin(Player* p) override { g_told.erase(p->GetGUID().GetCounter()); }
        void OnPlayerLogout(Player* p) override { g_told.erase(p->GetGUID().GetCounter()); }
    };

    class OllamaNpcNamesWorld : public WorldScript
    {
    public:
        OllamaNpcNamesWorld() : WorldScript("OllamaNpcNamesWorld", { WORLDHOOK_ON_STARTUP, WORLDHOOK_ON_UPDATE }) { }

        // the world thread, before the maps update: reading the grids here is safe
        void OnUpdate(uint32 diff) override
        {
            g_tellTimer += diff;
            if (g_tellTimer < TELL_EVERY_MS)
                return;
            g_tellTimer = 0;
            for (auto const& [guid, p] : ObjectAccessor::GetPlayers())
                if (p && p->IsInWorld() && OllamaIsRealPlayer(p))
                    TellNearby(p);
        }

        void OnStartup() override
        {
            g_kindSpawns.clear();
            for (auto const& [spawnId, d] : sObjectMgr->GetAllCreatureData())
                ++g_kindSpawns[d.id];
            CoaChatBridge::NpcNamer() = [](Creature const* c) { return Npc_Name(c); };
            CoaChatBridge::NpcKeyer() = [](Creature const* c) { return Npc_Key(c); };
            CoaChatBridge::NameKnower() = [](Player* p, std::string const& key) { return Standing_KnowsName(p, key); };
            CoaChatBridge::NpcMeeter() = [](Player* p, Creature const* c) {
                if (!Npc_Generic(c))
                    return;
                Standing_Add(p, Npc_Key(c), Npc_Name(c), 0);
                Npc_SendName(p, c);
            };
        }
    };
}

void AddOllamaNpcNameScripts()
{
    new OllamaNpcNamesPlayer();
    new OllamaNpcNamesWorld();
}
