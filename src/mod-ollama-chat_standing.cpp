#include "mod-ollama-chat_npcnames.h"
#include "mod-ollama-chat_standing.h"
#include "CoaChatBridge.h"
#include "mod-ollama-chat_world.h"

#include "CharacterCache.h"
#include "Chat.h"
#include "DBCStores.h"
#include "ObjectMgr.h"
#include "Config.h"
#include "DatabaseEnv.h"
#include "GameTime.h"
#include "Log.h"
#include "ObjectAccessor.h"
#include "Player.h"
#include "ScriptMgr.h"
#include "WorldPacket.h"
#include "WorldSession.h"

#include <algorithm>
#include <cctype>
#include <map>
#include <set>
#include <vector>
#include <string>
#include <unordered_map>

// The ladder is fed by what already happens: each conversation's summary rates its mood in the same call, and other
// modules add deeds (a task done, a letter) through the bridge. No extra model calls.
namespace
{
    struct StandCfg
    {
        bool enabled = true, names = true;
        int32 moodStep = 12;          // one conversation at mood +3: +36
    } g_st;

    struct StBond
    {
        std::string name;
        int32 score = 0;
        bool known = false;
        uint32 last = 0;
    };
    std::unordered_map<ObjectGuid::LowType, std::map<std::string, StBond>> g_stBonds;   // world thread

    int32 const ST_LIMIT = 500;

    std::string StEsc(std::string s)
    {
        CharacterDatabase.EscapeString(s);
        return s;
    }

    void StSave(ObjectGuid::LowType player, std::string const& partner, StBond const& b)
    {
        CharacterDatabase.Execute("REPLACE INTO `mod_ollama_chat_standing` (`player`, `partner`, `name`, `score`, `known`, `last`) VALUES "
                                  "({}, '{}', '{}', {}, {}, {})", player, StEsc(partner), StEsc(b.name.substr(0, 60)), b.score,
                                  b.known ? 1 : 0, b.last);
    }

    StBond* StGet(Player* p, std::string const& partner, std::string const& name)
    {
        if (!g_st.enabled || !p || partner.size() < 2 || !OllamaIsRealPlayer(p))
            return nullptr;
        auto it = g_stBonds.find(p->GetGUID().GetCounter());
        if (it == g_stBonds.end())
            return nullptr;
        StBond& b = it->second[partner];
        if (!name.empty())
            b.name = name;
        return &b;
    }

    // the word the add-on shows and the stance the partner takes
    struct StRank { int32 from; char const* word; char const* stance; };
    StRank const ST_RANKS[] = {
        { -ST_LIMIT, "hostile", "You dislike and distrust them deeply. Be cold or openly hostile; you would rather not help them at all." },
        { -299, "unfriendly", "You think poorly of them after how they treated you. Be curt and guarded; help only grudgingly." },
        { -99, "wary", "You are not sure you can trust them. Be careful and a little reserved." },
        { -29, "neutral", "" },
        { 30, "friendly", "You like them. Be open and friendly." },
        { 150, "trusted", "You trust them and are glad to see them. Be warm, speak freely, share what you know." },
        { 300, "close friend", "They are a close friend of yours. Be warm and familiar, as with someone you have been through a lot with." },
    };

    StRank const& StRankOf(int32 score)
    {
        size_t i = 0;
        for (size_t n = 0; n < sizeof(ST_RANKS) / sizeof(ST_RANKS[0]); ++n)
            if (score >= ST_RANKS[n].from)
                i = n;
        return ST_RANKS[i];
    }

    void StSend(Player* to, std::string const& body)
    {
        WorldPacket data;
        ChatHandler::BuildChatPacket(data, CHAT_MSG_WHISPER, LANG_ADDON, to, to, "AFKRP\t" + body);
        to->SendDirectMessage(&data);
    }

    // people, class and side of a bot, or the trade of a creature, for the list: "<people>\t<class or trade>\t<side>"
    std::string StWho(std::string const& partner)
    {
        uint32 const id = uint32(std::strtoul(partner.c_str() + 1, nullptr, 10));
        if (partner[0] == 'n')
        {
            CreatureTemplate const* t = sObjectMgr->GetCreatureTemplate(id);
            return std::string("\t") + (t ? t->SubName : "") + "\t" + Npc_ZoneOfEntry(id);
        }
        if (partner[0] == 's')   // a townsperson with a name of their own: their kind as trade, and where they stand
        {
            std::string d = Npc_DescribeSpawn(id);
            size_t tab = d.find('\t');
            return "\t" + d.substr(0, tab) + "\t" + (tab == std::string::npos ? "" : d.substr(tab + 1));
        }
        ObjectGuid const guid = ObjectGuid::Create<HighGuid::Player>(id);
        CharacterCacheEntry const* e = sCharacterCache->GetCharacterCacheByGuid(guid);
        if (!e)
            return "\t\t";
        ChrRacesEntry const* race = sChrRacesStore.LookupEntry(e->Race);
        ChrClassesEntry const* cls = sChrClassesStore.LookupEntry(e->Class);
        Player* bot = ObjectAccessor::FindConnectedPlayer(guid);
        TeamId const team = bot ? bot->GetTeamId() : Player::TeamIdForRace(e->Race);
        return std::string(race ? race->name[0] : "") + "\t" + (cls ? cls->name[0] : "") + "\t" +
               (team == TEAM_ALLIANCE ? "Alliance" : team == TEAM_HORDE ? "Horde" : "");
    }

    std::string StLowered(std::string s)
    {
        std::transform(s.begin(), s.end(), s.begin(), [](unsigned char c) { return char(std::tolower(c)); });
        return s;
    }
}

int32_t Standing_Of(Player* p, std::string const& partner)
{
    if (!g_st.enabled || !p)
        return 0;
    auto it = g_stBonds.find(p->GetGUID().GetCounter());
    if (it == g_stBonds.end())
        return 0;
    auto b = it->second.find(partner);
    return b == it->second.end() ? 0 : b->second.score;
}

bool Standing_KnowsName(Player* p, std::string const& partner)
{
    if (!g_st.enabled || !g_st.names)
        return true;
    auto it = g_stBonds.find(p ? p->GetGUID().GetCounter() : 0);
    if (it == g_stBonds.end())
        return false;
    auto b = it->second.find(partner);
    return b != it->second.end() && b->second.known;
}

bool Standing_Met(Player* p, std::string const& partner)
{
    auto it = g_stBonds.find(p ? p->GetGUID().GetCounter() : 0);
    return it != g_stBonds.end() && it->second.count(partner) != 0;
}

void Standing_Add(Player* p, std::string const& partner, std::string const& name, int32_t delta)
{
    StBond* b = StGet(p, partner, name);
    if (!b || (!delta && b->last))
        return;
    b->score = std::clamp<int32>(b->score + delta, -ST_LIMIT, ST_LIMIT);
    b->last = uint32(GameTime::GetGameTime().count());
    StSave(p->GetGUID().GetCounter(), partner, *b);
}

void Standing_Introduce(Player* p, std::string const& partner, std::string const& name)
{
    StBond* b = StGet(p, partner, name);
    if (!b || b->known)
        return;
    b->known = true;
    b->last = uint32(GameTime::GetGameTime().count());
    StSave(p->GetGUID().GetCounter(), partner, *b);
}

void Standing_Conversation(Player* p, std::string const& partner, std::string const& name, int32_t mood, bool introduced)
{
    if (introduced)
        Standing_Introduce(p, partner, name);
    Standing_Add(p, partner, name, std::clamp(mood, -3, 3) * g_st.moodStep);
}

std::string Standing_PromptLine(Player* p, std::string const& partner)
{
    if (!g_st.enabled || !p || !OllamaIsRealPlayer(p))
        return "";
    std::string const who = p->GetName();
    std::string out;
    auto it = g_stBonds.find(p->GetGUID().GetCounter());
    StBond const* b = nullptr;
    if (it != g_stBonds.end())
    {
        auto f = it->second.find(partner);
        if (f != it->second.end())
            b = &f->second;
    }
    if (b && b->score)
    {
        StRank const& r = StRankOf(b->score);
        if (*r.stance)
            out += "How you feel about " + who + ": " + r.word + ". " + r.stance;
    }
    if (g_st.names && !(b && b->known))
        out += std::string(out.empty() ? "" : " ") + "You have never been told this person's name: they are called " + who +
               " here only so you can follow the talk. Never call them by it; say traveller, friend or stranger, or name them by what you"
               " see, until they tell you who they are. What you heard about someone of that name is hearsay about a name: you cannot"
               " be sure this stranger is them, though you may wonder aloud or ask.";
    return out;
}

// the continent a land lies on, by its name, for the World tab's grouping (cached; names are English, as the list's)
static std::string StContinent(std::string const& zone)
{
    static std::unordered_map<std::string, std::string> cache;
    if (auto c = cache.find(zone); c != cache.end())
        return c->second;
    AreaTableEntry const* found = nullptr;
    for (uint32 i = 0; i < sAreaTableStore.GetNumRows() && !found; ++i)
        if (AreaTableEntry const* a = sAreaTableStore.LookupEntry(i); a && zone == a->area_name[0])
            found = a;
    std::string out;
    if (found)
    {
        AreaTableEntry const* top = found->zone ? sAreaTableStore.LookupEntry(found->zone) : found;
        uint32 const id = top ? top->ID : found->ID;
        switch (found->mapid)
        {
            case 0: out = "Eastern Kingdoms"; break;
            case 1: out = "Kalimdor"; break;
            case 571: out = "Northrend"; break;
            case 530:   // the blood elf and draenei lands lie on the Outland map
                out = (id == 3430 || id == 3433 || id == 3487 || id == 4080) ? "Eastern Kingdoms"
                    : (id == 3524 || id == 3525 || id == 3557) ? "Kalimdor" : "Outland";
                break;
            default:
                if (MapEntry const* m = sMapStore.LookupEntry(found->mapid))
                    out = m->name[0];
        }
    }
    cache[zone] = out;
    return out;
}

void Standing_SendList(Player* p)
{
    auto it = g_stBonds.find(p->GetGUID().GetCounter());
    std::vector<std::pair<uint32, std::string>> rows;
    if (it != g_stBonds.end())
        for (auto const& [partner, b] : it->second)
            // everyone met, also those who don't know the name yet; not a kind of townsfolk as a whole (kept from before)
            if (!b.name.empty() && (b.known || b.score || b.last) &&
                !(partner[0] == 'n' && Npc_GenericKind(uint32(std::strtoul(partner.c_str() + 1, nullptr, 10)))))
            {
                bool online = partner[0] == 'b' &&
                    ObjectAccessor::FindConnectedPlayer(ObjectGuid::Create<HighGuid::Player>(uint32(std::strtoul(partner.c_str() + 1, nullptr, 10))));
                rows.push_back({ b.last, std::string(1, partner[0]) + "\t" + b.name + "\t" + std::to_string(b.score) + "\t" +
                                 StRankOf(b.score).word + "\t" + (b.known ? "1" : "0") + "\t" + StWho(partner) + "\t" + (online ? "1" : "0") });
            }
    std::sort(rows.begin(), rows.end(), [](auto const& a, auto const& b) { return a.first > b.first; });
    if (rows.size() > 300)
        rows.resize(300);
    StSend(p, "bl\t");   // the list starts over
    std::string lands = CoaChatBridge::RenownList(p);
    for (size_t at = 0, nl; at < lands.size(); at = nl + 1)
    {
        nl = lands.find('\n', at);
        if (nl == std::string::npos)
            nl = lands.size();
        if (nl > at)
            StSend(p, "rn\t" + lands.substr(at, nl - at));
    }
    std::set<std::string> zones;   // every land in the list: its continent, so the add-on can fold them
    for (size_t at = 0, nl; at < lands.size(); at = nl + 1)
    {
        nl = lands.find('\n', at);
        if (nl == std::string::npos)
            nl = lands.size();
        if (nl > at)
            zones.insert(lands.substr(at, lands.find('\t', at) - at));
    }
    for (auto const& r : rows)
    {
        StSend(p, "b\t" + r.second);
        if (r.second[0] != 'b')   // townsfolk: the 8th field is their land
        {
            std::vector<std::string> f;
            for (size_t at = 0;;)
            {
                size_t tab = r.second.find('\t', at);
                f.push_back(r.second.substr(at, tab == std::string::npos ? std::string::npos : tab - at));
                if (tab == std::string::npos)
                    break;
                at = tab + 1;
            }
            if (f.size() > 7)
                zones.insert(f[7]);
        }
    }
    for (std::string const& z : zones)
        if (!z.empty())
            if (std::string c = StContinent(z); !c.empty())
                StSend(p, "cz\t" + z + "\t" + c);
    StSend(p, "be\t");
}

namespace
{
    class OllamaStandingPlayer : public PlayerScript
    {
    public:
        OllamaStandingPlayer() : PlayerScript("OllamaStandingPlayer", { PLAYERHOOK_ON_LOGIN, PLAYERHOOK_ON_LOGOUT, PLAYERHOOK_ON_DELETE,
                                                                       PLAYERHOOK_CAN_PLAYER_USE_PRIVATE_CHAT, PLAYERHOOK_CAN_PLAYER_USE_CHAT }) { }

        void OnPlayerLogin(Player* player) override
        {
            if (!g_st.enabled || !OllamaIsRealPlayer(player))
                return;
            auto& bonds = g_stBonds[player->GetGUID().GetCounter()];
            bonds.clear();
            if (QueryResult r = CharacterDatabase.Query("SELECT `partner`, `name`, `score`, `known`, `last` FROM `mod_ollama_chat_standing` "
                                                        "WHERE `player` = {}", player->GetGUID().GetCounter()))
                do
                {
                    Field* f = r->Fetch();
                    StBond& b = bonds[f[0].Get<std::string>()];
                    b.name = f[1].Get<std::string>(); b.score = f[2].Get<int32>(); b.known = f[3].Get<uint8>() != 0; b.last = f[4].Get<uint32>();
                } while (r->NextRow());
        }

        void OnPlayerLogout(Player* player) override { g_stBonds.erase(player->GetGUID().GetCounter()); }

        void OnPlayerDelete(ObjectGuid guid, uint32 /*accountId*/) override
        {
            CharacterDatabase.Execute("DELETE FROM `mod_ollama_chat_standing` WHERE `player` = {}", guid.GetCounter());
        }

        // a whisper carries the sender's name
        bool OnPlayerCanUseChat(Player* player, uint32 /*type*/, uint32 language, std::string& /*msg*/, Player* receiver) override
        {
            if (language != LANG_ADDON && receiver && OllamaIsBotPlayer(receiver) && OllamaIsRealPlayer(player))
                Standing_Introduce(player, "b" + std::to_string(receiver->GetGUID().GetCounter()), receiver->GetName());
            return true;
        }

        // saying one's own name aloud near a bot or creature: whoever is in the player's target hears it
        bool OnPlayerCanUseChat(Player* player, uint32 /*type*/, uint32 language, std::string& msg) override
        {
            if (!g_st.enabled || language == LANG_ADDON || !OllamaIsRealPlayer(player) || msg.empty() || msg[0] == '.')
                return true;
            std::string const low = StLowered(msg), name = StLowered(player->GetName());
            size_t at = low.find(name);
            bool const said = at != std::string::npos && (at == 0 || !std::isalpha((unsigned char)low[at - 1])) &&
                              (at + name.size() >= low.size() || !std::isalpha((unsigned char)low[at + name.size()]));
            if (!said)
                return true;
            if (Unit* t = ObjectAccessor::GetUnit(*player, player->GetTarget()))
            {
                if (Player* bot = t->ToPlayer())
                {
                    if (OllamaIsBotPlayer(bot))
                        Standing_Introduce(player, "b" + std::to_string(bot->GetGUID().GetCounter()), bot->GetName());
                }
                else if (Creature* c = t->ToCreature())
                    Standing_Introduce(player, Npc_Key(c), Npc_Name(c));
            }
            return true;
        }
    };

    class OllamaStandingWorld : public WorldScript
    {
    public:
        OllamaStandingWorld() : WorldScript("OllamaStandingWorld", { WORLDHOOK_ON_AFTER_CONFIG_LOAD, WORLDHOOK_ON_STARTUP }) { }

        void OnAfterConfigLoad(bool /*reload*/) override
        {
            g_st.enabled = sConfigMgr->GetOption<bool>("OllamaChat.Standing.Enable", true);
            g_st.names = sConfigMgr->GetOption<bool>("OllamaChat.Standing.Strangers", true);
            g_st.moodStep = std::clamp<int32>(sConfigMgr->GetOption<int32>("OllamaChat.Standing.MoodStep", 12), 0, 100);
        }

        void OnStartup() override
        {
            CoaChatBridge::Stander() = [](Player* p, std::string const& partner) { return Standing_Of(p, partner); };
            CoaChatBridge::StandingLiner() = [](Player* p, std::string const& partner) { return Standing_PromptLine(p, partner); };
            CoaChatBridge::StandingAdder() = [](Player* p, std::string const& partner, std::string const& name, int32_t delta)
            {
                Standing_Add(p, partner, name, delta);
                Standing_Introduce(p, partner, name);   // a deed or a letter between them: they know each other
            };
        }
    };
}

void AddOllamaStandingScripts()
{
    new OllamaStandingPlayer();
    new OllamaStandingWorld();
}
