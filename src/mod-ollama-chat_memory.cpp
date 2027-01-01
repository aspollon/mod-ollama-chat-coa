/*
 * The world's memory, and people who talk (Conquest of Azeroth).
 *
 * Memory: short sentences about real players - deeds, quests, conversations - each with who it was with, where and
 * when, and how much it matters. A prompt never gets all of them: Memory_Recall scores them for the moment (the
 * speaker's own dealings first, then what is told where it stands, then what fits the words) and hands over a few.
 * Word travels: a fact is known around its place at once and further out with time, the more so the bigger it is.
 *
 * Talk: a player with a friendly creature in his target who says something gets an answer from it, from the language
 * model, with what it knows of him. Now and then a creature speaks first. A conversation may end in a request, which
 * the quest module (mod-personal-journey) turns into a task from that creature. A finished conversation is summed
 * up into a memory and told to the journal.
 *
 * World thread for everything that touches a Player, Creature or Map; the workers only run QueryOllama.
 */

#include "mod-ollama-chat_modelpeople.h"
#include "mod-ollama-chat_npcnames.h"
#include "mod-ollama-chat_memory.h"
#include "mod-ollama-chat_standing.h"
#include "mod-ollama-chat_rp.h"
#include "mod-ollama-chat_api.h"
#include "mod-ollama-chat_config.h"
#include "mod-ollama-chat_dispatch.h"
#include "mod-ollama-chat_world.h"
#include "CoaChatBridge.h"

#include "CellImpl.h"
#include "Chat.h"
#include "Config.h"
#include "Creature.h"
#include "DatabaseEnv.h"
#include "DBCStores.h"
#include "GameTime.h"
#include "GridNotifiers.h"
#include "GridNotifiersImpl.h"
#include "Log.h"
#include "ObjectAccessor.h"
#include "ObjectMgr.h"
#include "Player.h"
#include "QuestDef.h"
#include "ScriptMgr.h"

#include <algorithm>
#include <cmath>
#include <deque>
#include <map>
#include <mutex>
#include <set>
#include <unordered_map>
#include <vector>

namespace
{
    struct MemCfg
    {
        bool enabled = true;
        uint32 perPlayer = 300;          // facts kept per player; the least worth go first
        uint32 promptFacts = 5;          // at most this many in one prompt
        float rumorSpeed = 800.0f;       // yards a word travels in an hour, for a middling deed
        bool talk = true;                // creatures answer a player who targets them
        float talkRange = 20.0f;
        uint32 talkTokens = 220;
        bool approach = true;            // and now and then speak first
        uint32 approachChance = 15;      // percent per minute near a creature
        uint32 approachCooldown = 600;   // seconds between two such for one player
        uint32 taskChance = 25;          // percent of conversations in which a creature may ask for help
        bool summaries = true;           // conversations become memories and journal lines
        uint32 summaryIdle = 120;        // seconds of silence that end a conversation
        uint32 rumorChatter = 15;        // percent of a bot's idle lines that pass on a rumour
    } g_mc;

    struct Fact
    {
        uint32 id = 0;
        std::string partner;    // "n<entry>" a creature, "b<guid>" a bot, "" none
        uint32 map = 0, zone = 0, area = 0;
        float x = 0, y = 0;
        uint8 importance = 1;
        time_t at = 0;
        std::string text;
    };

    std::unordered_map<ObjectGuid::LowType, std::vector<Fact>> g_facts;   // world thread
    uint32 g_nextId = 1;

    std::string Lower(std::string s)
    {
        std::transform(s.begin(), s.end(), s.begin(), [](unsigned char c) { return std::tolower(c); });
        return s;
    }

    std::vector<std::string> Words(std::string const& s)
    {
        std::vector<std::string> out;
        std::string w;
        for (char ch : Lower(s) + " ")
        {
            if (std::isalnum((unsigned char)ch) || (unsigned char)ch >= 0x80)
                w += ch;
            else
            {
                if (w.size() >= 4)
                    out.push_back(w);
                w.clear();
            }
        }
        return out;
    }

    std::string Esc(std::string s)
    {
        CharacterDatabase.EscapeString(s);
        return s;
    }

    // how far word of a fact has gone by now
    float Reach(Fact const& f, time_t now)
    {
        static float const cap[11] = { 0, 200, 300, 1200, 3000, 3000, 9000, 9000, 1e9f, 1e9f, 1e9f };
        float hours = float(now - f.at) / 3600.0f;
        float r = 150.0f + g_mc.rumorSpeed * hours * float(f.importance) / 5.0f;
        return std::min(r, cap[std::min<uint8>(f.importance, 10)]);
    }

    std::string Ago(time_t at, time_t now)
    {
        long d = long(now - at) / 86400;
        return d < 1 ? "today" : d < 2 ? "yesterday" : d < 7 ? "a few days ago" : d < 30 ? "some weeks ago" : "long ago";
    }

    void Prune(std::vector<Fact>& v, ObjectGuid::LowType guid)
    {
        if (v.size() <= g_mc.perPlayer)
            return;
        time_t now = GameTime::GetGameTime().count();
        auto worth = [now](Fact const& f) { return float(f.importance) - float(now - f.at) / 86400.0f * 0.2f; };
        std::sort(v.begin(), v.end(), [&](Fact const& a, Fact const& b) { return worth(a) > worth(b); });
        for (size_t i = g_mc.perPlayer; i < v.size(); ++i)
            CharacterDatabase.Execute("DELETE FROM `ollama_chat_memory` WHERE `id` = {} AND `subject` = {}", v[i].id, guid);
        v.resize(g_mc.perPlayer);
        std::sort(v.begin(), v.end(), [](Fact const& a, Fact const& b) { return a.at < b.at; });
    }

    void Store(Player* p, std::string const& partner, WorldObject const* where, std::string text, uint8 importance)
    {
        if (!g_mc.enabled || !p || text.empty())
            return;
        if (text.size() > 380)
            text.resize(380);
        WorldObject const* at = where ? where : p;
        Fact f;
        f.id = g_nextId++;
        f.partner = partner;
        f.map = at->GetMapId();
        f.zone = at->GetZoneId();
        f.area = at->GetAreaId();
        f.x = at->GetPositionX();
        f.y = at->GetPositionY();
        f.importance = uint8(std::clamp<int>(importance, 1, 10));
        f.at = GameTime::GetGameTime().count();
        f.text = text;
        ObjectGuid::LowType guid = p->GetGUID().GetCounter();
        CharacterDatabase.Execute("INSERT INTO `ollama_chat_memory` (`id`, `subject`, `partner`, `map`, `zone`, `area`, `x`, `y`, "
                                  "`importance`, `at`, `text`) VALUES ({}, {}, '{}', {}, {}, {}, {}, {}, {}, {}, '{}')",
                                  f.id, guid, Esc(f.partner), f.map, f.zone, f.area, f.x, f.y, f.importance, uint32(f.at), Esc(f.text));
        auto& v = g_facts[guid];
        v.push_back(std::move(f));
        Prune(v, guid);
    }

    std::string RecallFor(ObjectGuid::LowType subject, WorldObject const* listener, std::string const& partner,
                          std::string const& about, uint32 max)
    {
        auto it = g_facts.find(subject);
        if (!g_mc.enabled || it == g_facts.end() || !listener || !max)
            return "";
        time_t now = GameTime::GetGameTime().count();
        std::vector<std::string> words = Words(about);
        struct Pick { float score; Fact const* f; int how; };   // 0 own, 1 told here, 2 rumour from afar
        std::vector<Pick> picks;
        for (Fact const& f : it->second)
        {
            bool own = !partner.empty() && f.partner == partner;
            float d = f.map == listener->GetMapId() ? std::hypot(f.x - listener->GetPositionX(), f.y - listener->GetPositionY()) : 1e9f;
            bool faraway = (f.importance >= 9 && now - f.at >= 2 * 86400);
            if (!own && d > Reach(f, now) && !faraway)
                continue;
            float score = float(f.importance) - float(now - f.at) / 86400.0f * 0.3f;
            if (own)
                score += 6.0f;
            else if (f.area == listener->GetAreaId() || d < 300.0f)
                score += 2.0f;
            std::string low = Lower(f.text);
            for (std::string const& w : words)
                if (low.find(w) != std::string::npos)
                    score += 2.0f;
            picks.push_back({ score, &f, own ? 0 : d < 1500.0f ? 1 : 2 });
        }
        std::sort(picks.begin(), picks.end(), [](Pick const& a, Pick const& b) { return a.score > b.score; });
        if (picks.size() > max)
            picks.resize(max);
        std::string out;
        for (Pick const& k : picks)
        {
            char const* how = k.how == 0 ? "You were part of it yourself" : k.how == 1 ? "People around here say" : "A rumour from afar has it";
            out += "- " + std::string(how) + " (" + Ago(k.f->at, now) + "): " + k.f->text + "\n";
        }
        return out;
    }

    // ---- conversations, summed up when they end ------------------------------------------------------------

    struct Session
    {
        ObjectGuid::LowType player = 0;
        std::string partner, partnerName;
        uint32 entry = 0;            // a creature's
        std::vector<std::string> lines;
        uint32 exchanges = 0;
        time_t last = 0;
        uint32 map = 0;
        float x = 0, y = 0;
    };
    std::map<std::pair<ObjectGuid::LowType, std::string>, Session> g_sessions;   // world thread

    struct Summary { ObjectGuid::LowType player; std::string partner, partnerName; uint32 entry; bool ok; std::string text; };
    std::mutex g_sumLock;
    std::vector<Summary> g_sums;

    void Note(Player* p, std::string const& partner, std::string const& partnerName, uint32 entry, WorldObject const* where,
              std::string const& said, std::string const& answer)
    {
        if (!g_mc.summaries || !p)
            return;
        Session& s = g_sessions[{ p->GetGUID().GetCounter(), partner }];
        s.player = p->GetGUID().GetCounter();
        s.partner = partner;
        s.partnerName = partnerName;
        s.entry = entry;
        if (!said.empty())
            s.lines.push_back(std::string(p->GetName()) + ": " + said);
        if (!answer.empty())
            s.lines.push_back(partnerName + ": " + answer);
        while (s.lines.size() > 14)
            s.lines.erase(s.lines.begin());
        ++s.exchanges;
        s.last = GameTime::GetGameTime().count();
        WorldObject const* at = where ? where : p;
        s.map = at->GetMapId();
        s.x = at->GetPositionX();
        s.y = at->GetPositionY();
    }

    void EndSessions(bool all)
    {
        time_t now = GameTime::GetGameTime().count();
        for (auto it = g_sessions.begin(); it != g_sessions.end();)
        {
            Session const& s = it->second;
            if (!all && now - s.last < time_t(g_mc.summaryIdle))
            {
                ++it;
                continue;
            }
            if (s.exchanges >= 2 && !all)
            {
                Player* p = ObjectAccessor::FindPlayerByLowGUID(s.player);
                std::string talk;
                for (std::string const& l : s.lines)
                    talk += l + "\n";
                std::string name = p ? std::string(p->GetName()) : std::string("the traveller");
                std::string prompt = "Here is a conversation in World of Warcraft between " + name + " and " + s.partnerName + ":\n\n" + talk +
                    "\nSum it up in one sentence, in English, in the third person and past tense, the way people would retell it "
                    "(\"" + name + " talked with " + s.partnerName + " about ...\"). Name what was talked of, and how it went if "
                    "it was not plain. Rate how memorable it is from 1 (small talk) to 6 (a matter of weight); how it left " +
                    s.partnerName + " feeling about " + name + ", from -3 (insulted, threatened, cheated) through 0 (plain) to 3 "
                    "(warmly, grateful); and 1 if " + name + " told their name, else 0. Answer exactly in the form: "
                    "<memorable>|<feeling>|<named>|<sentence>";
                Summary base{ s.player, s.partner, s.partnerName, s.entry, false, "" };
                OllamaDispatch_SubmitJob([prompt, base]()
                {
                    OllamaApiResult r = QueryOllama(prompt, OllamaRequestKind::Background, 200);
                    Summary done = base;
                    done.ok = r.ok && !r.text.empty();
                    done.text = r.text;
                    std::lock_guard<std::mutex> lock(g_sumLock);
                    g_sums.push_back(std::move(done));
                });
            }
            it = g_sessions.erase(it);
        }
    }

    void TakeSummaries()
    {
        std::vector<Summary> sums;
        {
            std::lock_guard<std::mutex> lock(g_sumLock);
            sums.swap(g_sums);
        }
        for (Summary const& s : sums)
        {
            Player* p = ObjectAccessor::FindPlayerByLowGUID(s.player);
            if (!p || !s.ok)
                continue;
            std::string t = s.text;
            // <memorable>|<feeling>|<named>|<sentence>; an older or loose answer may carry only the first
            std::vector<int> nums;
            for (size_t bar = t.find('|'); bar != std::string::npos && nums.size() < 3; bar = t.find('|'))
            {
                std::string num;
                bool neg = false;
                for (char ch : t.substr(0, bar))
                    if (std::isdigit((unsigned char)ch))
                        num += ch;
                    else if (ch == '-' && num.empty())
                        neg = true;
                nums.push_back(num.empty() ? 0 : (neg ? -1 : 1) * std::atoi(num.c_str()));
                t = t.substr(bar + 1);
            }
            uint8 imp = uint8(std::clamp(nums.empty() || !nums[0] ? 2 : nums[0], 1, 6));
            if (nums.size() >= 3 && !s.partner.empty())
                Standing_Conversation(p, s.partner, s.partnerName, nums[1], nums[2] == 1);
            while (!t.empty() && (std::isspace((unsigned char)t.front()) || t.front() == '"'))
                t.erase(t.begin());
            while (!t.empty() && (std::isspace((unsigned char)t.back()) || t.back() == '"'))
                t.pop_back();
            if (t.size() < 12)
                continue;
            Store(p, s.partner, nullptr, t, imp);
            // the journal hears it in the second person
            std::string name = p->GetName();
            std::string you = t;
            if (you.compare(0, name.size(), name) == 0)
                you = "You" + you.substr(name.size());
            CoaChatBridge::Happened(p, you);
        }
    }

    // ---- creatures who talk ----------------------------------------------------------------------------------

    std::string RaceOf(Creature const* c, bool& female)
    {
        female = false;
        uint32 display = c->GetDisplayId();
        if (CreatureModelInfo const* m = sObjectMgr->GetCreatureModelInfo(display))
            female = m->gender == GENDER_FEMALE;
        if (CreatureDisplayInfoEntry const* d = sCreatureDisplayInfoStore.LookupEntry(display))
            if (CreatureDisplayInfoExtraEntry const* x = sCreatureDisplayInfoExtraStore.LookupEntry(d->ExtendedDisplayInfoID))
                if (ChrRacesEntry const* r = sChrRacesStore.LookupEntry(x->DisplayRaceID))
                    return r->name[0];
        if (ChrRacesEntry const* r = PeopleOfPlayerModel(display, female))
            return r->name[0];
        return "";
    }

    uint32 FactionOf(Creature const* c, std::string* name = nullptr)
    {
        FactionTemplateEntry const* ft = sFactionTemplateStore.LookupEntry(c->GetFaction());
        FactionEntry const* f = ft ? sFactionStore.LookupEntry(ft->faction) : nullptr;
        if (f && name)
            *name = f->name[0];
        return f && f->reputationListID >= 0 ? f->ID : 0;
    }

    std::string RoleOf(Creature const* c)
    {
        std::vector<std::string> r;
        if (c->IsGuard())
            r.push_back("a guard");
        if (c->HasNpcFlag(UNIT_NPC_FLAG_INNKEEPER))
            r.push_back("the innkeeper");
        if (c->HasNpcFlag(UNIT_NPC_FLAG_VENDOR_MASK) || c->HasNpcFlag(UNIT_NPC_FLAG_VENDOR_FOOD))
            r.push_back("a merchant");
        if (c->HasNpcFlag(UNIT_NPC_FLAG_REPAIR))
            r.push_back("who mends arms and armour");
        if (c->HasNpcFlag(UNIT_NPC_FLAG_TRAINER))
            r.push_back("a trainer");
        if (c->HasNpcFlag(UNIT_NPC_FLAG_FLIGHTMASTER))
            r.push_back("the flight master");
        if (c->HasNpcFlag(UNIT_NPC_FLAG_BANKER))
            r.push_back("a banker");
        if (c->HasNpcFlag(UNIT_NPC_FLAG_AUCTIONEER))
            r.push_back("an auctioneer");
        if (c->HasNpcFlag(UNIT_NPC_FLAG_STABLEMASTER))
            r.push_back("the stable master");
        if (c->HasNpcFlag(UNIT_NPC_FLAG_BATTLEMASTER))
            r.push_back("a battlemaster");
        if (c->HasNpcFlag(UNIT_NPC_FLAG_QUESTGIVER))
            r.push_back("someone who often needs a hand");
        std::string out;
        for (size_t i = 0; i < r.size(); ++i)
            out += (i ? (i + 1 == r.size() ? " and " : ", ") : "") + r[i];
        return out;
    }

    bool Talkable(Player* p, Creature* c, float range)
    {
        if (!c || !c->IsAlive() || c->IsInCombat() || c->IsPet() || c->IsTotem() || c->IsSummon() || c->IsTrigger() ||
            c->IsHostileTo(p) || !c->IsInWorld() || c->GetMapId() != p->GetMapId() || !p->IsWithinDist(c, range))
            return false;
        CreatureTemplate const* t = c->GetCreatureTemplate();
        if (!t || t->type != CREATURE_TYPE_HUMANOID)
            return false;
        // a people that holds the player in low standing does not chat with him
        if (FactionTemplateEntry const* ft = c->GetFactionTemplateEntry())
            if (FactionEntry const* f = sFactionStore.LookupEntry(ft->faction); f && f->CanHaveReputation() &&
                p->GetReputationRank(f->ID) < REP_NEUTRAL)
                return false;
        return !c->HasUnitFlag(UNIT_FLAG_NOT_SELECTABLE);
    }

    struct Talk
    {
        std::deque<std::string> lines;   // the talk so far, both sides
        time_t last = 0;
        bool waiting = false;
    };
    std::map<std::pair<ObjectGuid::LowType, ObjectGuid::LowType>, Talk> g_talks;   // player, creature
    std::unordered_map<ObjectGuid::LowType, time_t> g_approachNext;               // player: when a creature may speak first
    std::map<std::pair<ObjectGuid::LowType, ObjectGuid::LowType>, time_t> g_approached;

    struct Reply { ObjectGuid::LowType player; ObjectGuid creature; std::string said; bool first; bool ok; std::string text; };
    std::mutex g_replyLock;
    std::vector<Reply> g_replies;

    char const* RankWord(ReputationRank r)
    {
        switch (r)
        {
            case REP_HATED: return "hated";
            case REP_HOSTILE: return "hostile";
            case REP_UNFRIENDLY: return "distrusted";
            case REP_NEUTRAL: return "a stranger";
            case REP_FRIENDLY: return "welcome";
            case REP_HONORED: return "honoured";
            case REP_REVERED: return "revered";
            case REP_EXALTED: return "a hero";
            default: return "a stranger";
        }
    }

    // the player asks for something to do ("any work?", "can I help?"): the model may answer with a task
    bool AsksForWork(std::string const& said)
    {
        std::string l = Lower(said);
        for (char const* w : { "work", "job", "task", "help you", "can i help", "need help", "anything i can", "what is it",
                               "what do you need", "errand", "quest", "arbeit", "auftrag", "helfen" })
            if (l.find(w) != std::string::npos)
                return true;
        return false;
    }

    // the talk so far already turned to something the speaker needs (they began to ask in words)
    bool TalkAboutWork(Talk const& t)
    {
        for (auto it = t.lines.rbegin(); it != t.lines.rend() && it - t.lines.rbegin() < 4; ++it)
        {
            std::string l = Lower(*it);
            for (char const* w : { "need someone", "need you", "need help", "retrieve", "fetch", "bring", "could you", "would you",
                                   "reward", "favor", "favour" })
                if (l.find(w) != std::string::npos)
                    return true;
        }
        return false;
    }

    std::string Persona(Player* p, Creature* c)
    {
        bool female = false;
        std::string race = RaceOf(c, female), factionName;
        uint32 faction = FactionOf(c, &factionName);
        std::string sub = c->GetCreatureTemplate()->SubName;
        std::string area, zone;
        if (AreaTableEntry const* a = sAreaTableStore.LookupEntry(c->GetAreaId()))
            area = a->area_name[0];
        if (AreaTableEntry const* z = sAreaTableStore.LookupEntry(c->GetZoneId()))
            zone = z->area_name[0];
        std::string role = RoleOf(c);
        std::string out = "You are " + Npc_Name(c);
        if (Npc_Generic(c))
            out += ", one of the " + std::string(c->GetName()) + "s";   // "Brogan Stonehelm, one of the Coldridge Mountaineers"
        else if (!sub.empty())
            out += ", " + sub;
        out += ", " + std::string(female ? "a woman" : "a man");
        if (!race.empty())
            out += " of the " + race + " people";
        out += ", in " + (area.empty() || area == zone ? zone : area + " in " + zone) + ".";
        if (!role.empty())
            out += " You are " + role + ".";
        if (!factionName.empty())
            out += " You belong to " + factionName + ".";
        std::string cls, prace;
        if (ChrClassesEntry const* ce = sChrClassesStore.LookupEntry(p->getClass()))
            cls = ce->name[0];
        if (ChrRacesEntry const* re = sChrRacesStore.LookupEntry(p->getRace()))
            prace = re->name[0];
        out += "\n\nBefore you stands " + std::string(p->GetName()) + ", a level " + std::to_string(p->GetLevel()) + " " + prace + " " + cls + ".";
        if (faction)
            out += " To your people, " + std::string(p->GetName()) + " is " + RankWord(p->GetReputationRank(faction)) + ".";
        return out;
    }

    void Ask(Player* p, Creature* c, std::string const& said, bool first)
    {
        auto key = std::make_pair(p->GetGUID().GetCounter(), c->GetGUID().GetCounter());
        Talk& t = g_talks[key];
        if (t.waiting)
            return;
        std::string name = p->GetName();
        std::string prompt = Persona(p, c);
        std::string mem = RecallFor(p->GetGUID().GetCounter(), c, Npc_Key(c), said, g_mc.promptFacts);
        if (!mem.empty())
            prompt += "\n\nWhat you know of " + name + ":\n" + mem;
        std::string const stand = Standing_PromptLine(p, Npc_Key(c));
        if (!stand.empty())
            prompt += "\n" + stand;
        std::string const sheet = Rp_AboutPlayer(p, Npc_Key(c));
        if (!sheet.empty())
            prompt += "\n" + sheet;
        std::string const renown = CoaChatBridge::RenownLine(p);   // how this land knows them: a stranger or its hero
        if (!renown.empty())
            prompt += "\n" + renown + " Treat them accordingly.";
        if (!t.lines.empty())
        {
            prompt += "\nYour talk so far:\n";
            for (std::string const& l : t.lines)
                prompt += l + "\n";
        }
        if (first)
            prompt += "\n" + name + " is passing by. Speak to them first, in one or two short sentences: a greeting in your own "
                      "manner, a word about what you are doing, or - if you heard something of them - what you heard. Speak "
                      "English.";
        else
            prompt += "\n" + name + " says to you: \"" + said + "\"\n\nAnswer " + name + " as yourself, in one to three short "
                      "sentences, in the language they wrote in. Stay true to who you are; you may bring up what you heard of them "
                      "when it fits.";
        prompt += " Speak only your words: no name in front, no actions in asterisks, no quotation marks.";
        // a request in words alone hands out nothing: help is asked only where a task can follow (a crate promised, no quest)
        if (!CoaChatBridge::CanOfferTask(p))
            prompt += "\n\nDo not ask " + name + " for help, offer them work or promise a reward now: they have their hands full."
                      " If they ask for work, tell them to come back when they are free.";
        else if (!first && (g_mc.taskChance && urand(1, 100) <= g_mc.taskChance || AsksForWork(said) || TalkAboutWork(t)))
        {
            // only what can really be done here: a crate of reagents that does not exist cannot be fetched
            std::string const can = CoaChatBridge::TaskOptions(p);
            if (can.empty())
                prompt += "\n\nDo not ask " + name + " for help or offer them work now: there is nothing here to send them to.";
            else
                prompt += "\n\nIf it truly fits the talk (they ask for work, or you need help), you may ask " + name + " for help,"
                          " but only with one of these things, which are really around here (name it as written):\n" + can +
                          "Never ask for anything else (no crates, letters, relics or places that are not in this list). Then you"
                          " must add one last line: TASK: <hunt, gather, deliver, scout or make> - <the thing from the list, as written>."
                          " Without that line nothing is asked. Most of the time, do not.";
        }
        else
            prompt += "\n\nDo not ask " + name + " for help or offer them work in this answer.";
        t.waiting = true;
        t.last = GameTime::GetGameTime().count();
        Reply base{ p->GetGUID().GetCounter(), c->GetGUID(), said, first, false, "" };
        uint32 tokens = g_mc.talkTokens;
        if (!OllamaDispatch_SubmitUrgentJob([prompt, base, tokens]()
            {
                OllamaApiResult r = QueryOllama(prompt, OllamaRequestKind::ChatReply, tokens);
                Reply done = base;
                done.ok = r.ok && !r.text.empty();
                done.text = r.text;
                std::lock_guard<std::mutex> lock(g_replyLock);
                g_replies.push_back(std::move(done));
            }))
            t.waiting = false;
    }

    std::string Clean(std::string s, std::string const& name)
    {
        auto trim = [](std::string& x)
        {
            while (!x.empty() && (std::isspace((unsigned char)x.front()) || x.front() == '"'))
                x.erase(x.begin());
            while (!x.empty() && (std::isspace((unsigned char)x.back()) || x.back() == '"'))
                x.pop_back();
        };
        trim(s);
        if (s.compare(0, name.size() + 1, name + ":") == 0)
            s = s.substr(name.size() + 1);
        std::string out;   // no *actions*
        bool star = false;
        for (char ch : s)
        {
            if (ch == '*') { star = !star; continue; }
            if (!star)
                out += ch == '\n' ? ' ' : ch;
        }
        trim(out);
        if (out.size() > 480)
            out.resize(480);
        return out;
    }

    void TakeReplies()
    {
        std::vector<Reply> replies;
        {
            std::lock_guard<std::mutex> lock(g_replyLock);
            replies.swap(g_replies);
        }
        for (Reply const& r : replies)
        {
            auto key = std::make_pair(r.player, r.creature.GetCounter());
            Talk& t = g_talks[key];
            t.waiting = false;
            Player* p = ObjectAccessor::FindPlayerByLowGUID(r.player);
            Creature* c = p && p->IsInWorld() ? ObjectAccessor::GetCreature(*p, r.creature) : nullptr;
            if (!p || !c || !r.ok || !Talkable(p, c, g_mc.talkRange + 15.0f))
                continue;
            std::string text = r.text, kind, ask;
            size_t task = text.find("TASK:");
            if (task != std::string::npos)
            {
                std::string line = text.substr(task + 5);
                text = text.substr(0, task);
                size_t nl = line.find('\n');
                if (nl != std::string::npos)
                    line = line.substr(0, nl);
                size_t dash = line.find('-');
                kind = Lower(line.substr(0, dash));
                ask = dash == std::string::npos ? "" : line.substr(dash + 1);
                kind.erase(std::remove_if(kind.begin(), kind.end(), [](char ch) { return !std::isalpha((unsigned char)ch); }), kind.end());
            }
            text = Clean(text, c->GetName());
            if (text.empty())
                continue;
            c->SetFacingToObject(p);
            c->PauseMovement(20000);
            c->HandleEmoteCommand(EMOTE_ONESHOT_TALK);
            Npc_Say(c, text, p);
            Standing_Add(p, Npc_Key(c), Npc_Name(c), 0);   // met: the add-on may show their name now
            Npc_SendName(p, c);
            if (!r.said.empty())
                t.lines.push_back(std::string(p->GetName()) + ": " + r.said);
            t.lines.push_back(Npc_Name(c) + ": " + text);
            while (t.lines.size() > 10)
                t.lines.pop_front();
            t.last = GameTime::GetGameTime().count();
            Note(p, Npc_Key(c), Npc_Name(c), c->GetEntry(), c, r.said, text);
            if (!kind.empty() && !ask.empty())
                CoaChatBridge::OfferTask(p, c, kind, Clean(ask, ""));
        }
    }

    void Approach()
    {
        if (!g_mc.approach || !g_mc.talk)
            return;
        OllamaDispatchStats st = OllamaDispatch_GetStats();
        if (st.queuedRequests > 1)
            return;   // the model is busy with what people asked
        time_t now = GameTime::GetGameTime().count();
        for (auto const& pair : ObjectAccessor::GetPlayers())
        {
            Player* p = pair.second;
            if (!p || !p->IsInWorld() || !OllamaIsRealPlayer(p) || !p->IsAlive() || p->IsInCombat() || p->IsMounted() ||
                p->IsBeingTeleported() || p->isAFK())
                continue;
            time_t& next = g_approachNext[p->GetGUID().GetCounter()];
            if (now < next)
                continue;
            next = now + 60;
            if (urand(1, 100) > g_mc.approachChance)
                continue;
            Acore::AnyUnitInObjectRangeCheck check(p, 12.0f);
            std::list<Unit*> units;
            Acore::UnitListSearcher<Acore::AnyUnitInObjectRangeCheck> searcher(p, units, check);
            Cell::VisitObjects(p, searcher, 12.0f);
            std::vector<Creature*> can;
            for (Unit* u : units)
            {
                Creature* c = u->ToCreature();
                if (!c || !Talkable(p, c, 12.0f))
                    continue;
                auto k = std::make_pair(p->GetGUID().GetCounter(), c->GetGUID().GetCounter());
                auto it = g_approached.find(k);
                if (it != g_approached.end() && now - it->second < 3600)
                    continue;
                if (g_talks.count(k) && now - g_talks[k].last < 600)
                    continue;
                can.push_back(c);
            }
            if (can.empty())
                continue;
            Creature* c = can[urand(0, can.size() - 1)];
            g_approached[{ p->GetGUID().GetCounter(), c->GetGUID().GetCounter() }] = now;
            next = now + g_mc.approachCooldown;
            Ask(p, c, "", true);
        }
    }

    // ---- deeds the world notices -----------------------------------------------------------------------------

    class OllamaMemoryPlayer : public PlayerScript
    {
    public:
        OllamaMemoryPlayer() : PlayerScript("OllamaMemoryPlayer", { PLAYERHOOK_ON_PLAYER_COMPLETE_QUEST,
            PLAYERHOOK_ON_CREATURE_KILL, PLAYERHOOK_ON_DELETE, PLAYERHOOK_ON_LOGOUT }) { }

        void OnPlayerCompleteQuest(Player* player, Quest const* quest) override
        {
            // the personal journey's own tasks are told by that module, with whom they were for
            if (!g_mc.enabled || !quest || !OllamaIsRealPlayer(player) || (quest->GetQuestId() >= 9900000 && quest->GetQuestId() < 9910000))
                return;
            uint8 imp = quest->GetType() == QUEST_TYPE_DUNGEON || quest->IsRaidQuest(RAID_DIFFICULTY_10MAN_NORMAL) ? 4 : quest->GetSuggestedPlayers() > 1 ? 3 : 2;
            Store(player, "", nullptr, std::string(player->GetName()) + " saw the task \"" + quest->GetTitle() + "\" through.", imp);
        }

        void OnPlayerCreatureKill(Player* killer, Creature* victim) override
        {
            if (!g_mc.enabled || !victim || !OllamaIsRealPlayer(killer))
                return;
            CreatureTemplate const* t = victim->GetCreatureTemplate();
            uint8 imp = t->rank == CREATURE_ELITE_WORLDBOSS ? 9 : victim->IsDungeonBoss() ? 5 : t->rank == CREATURE_ELITE_RAREELITE ? 5 :
                        t->rank == CREATURE_ELITE_RARE ? 4 : 0;
            if (!imp)
                return;
            std::string where;
            if (AreaTableEntry const* a = sAreaTableStore.LookupEntry(victim->GetAreaId()))
                where = a->area_name[0];
            Store(killer, "", victim, std::string(killer->GetName()) + " slew " + victim->GetName() + (where.empty() ? "" : " in " + where) + ".", imp);
        }

        void OnPlayerDelete(ObjectGuid guid, uint32 /*accountId*/) override
        {
            g_facts.erase(guid.GetCounter());
            CharacterDatabase.Execute("DELETE FROM `ollama_chat_memory` WHERE `subject` = {}", guid.GetCounter());
        }

        void OnPlayerLogout(Player* player) override
        {
            ObjectGuid::LowType g = player->GetGUID().GetCounter();
            for (auto it = g_talks.begin(); it != g_talks.end();)
                it = it->first.first == g ? g_talks.erase(it) : std::next(it);
            g_approachNext.erase(g);
        }
    };

    class OllamaMemoryWorld : public WorldScript
    {
    public:
        OllamaMemoryWorld() : WorldScript("OllamaMemoryWorld", { WORLDHOOK_ON_AFTER_CONFIG_LOAD, WORLDHOOK_ON_STARTUP, WORLDHOOK_ON_UPDATE }) { }

        void OnAfterConfigLoad(bool /*reload*/) override
        {
            g_mc.enabled = sConfigMgr->GetOption<bool>("OllamaChat.Memory.Enable", true);
            g_mc.perPlayer = std::max<uint32>(20, sConfigMgr->GetOption<uint32>("OllamaChat.Memory.PerPlayer", 300));
            g_mc.promptFacts = sConfigMgr->GetOption<uint32>("OllamaChat.Memory.PromptFacts", 5);
            g_mc.rumorSpeed = sConfigMgr->GetOption<float>("OllamaChat.Memory.RumorSpeed", 800.0f);
            g_mc.summaries = sConfigMgr->GetOption<bool>("OllamaChat.Memory.Conversations", true);
            g_mc.summaryIdle = std::max<uint32>(30, sConfigMgr->GetOption<uint32>("OllamaChat.Memory.ConversationIdle", 120));
            g_mc.talk = sConfigMgr->GetOption<bool>("OllamaChat.NpcTalk.Enable", true);
            g_mc.talkRange = sConfigMgr->GetOption<float>("OllamaChat.NpcTalk.Range", 20.0f);
            g_mc.talkTokens = sConfigMgr->GetOption<uint32>("OllamaChat.NpcTalk.MaxTokens", 220);
            g_mc.approach = sConfigMgr->GetOption<bool>("OllamaChat.NpcTalk.Approach", true);
            g_mc.approachChance = sConfigMgr->GetOption<uint32>("OllamaChat.NpcTalk.ApproachChance", 15);
            g_mc.approachCooldown = sConfigMgr->GetOption<uint32>("OllamaChat.NpcTalk.ApproachCooldown", 600);
            g_mc.taskChance = sConfigMgr->GetOption<uint32>("OllamaChat.NpcTalk.TaskChance", 25);
            g_mc.rumorChatter = sConfigMgr->GetOption<uint32>("OllamaChat.Memory.RumorChatter", 15);
        }

        void OnStartup() override
        {
            g_facts.clear();
            uint32 n = 0;
            // small passing things older than two months are forgotten
            CharacterDatabase.DirectExecute("DELETE FROM `ollama_chat_memory` WHERE `importance` <= 3 AND `at` < {}",
                                            uint32(GameTime::GetGameTime().count() - 60 * 86400));
            if (QueryResult r = CharacterDatabase.Query("SELECT `id`, `subject`, `partner`, `map`, `zone`, `area`, `x`, `y`, `importance`, "
                                                        "`at`, `text` FROM `ollama_chat_memory` ORDER BY `at`"))
                do
                {
                    Field* f = r->Fetch();
                    Fact fact;
                    fact.id = f[0].Get<uint32>();
                    fact.partner = f[2].Get<std::string>();
                    fact.map = f[3].Get<uint32>();
                    fact.zone = f[4].Get<uint32>();
                    fact.area = f[5].Get<uint32>();
                    fact.x = f[6].Get<float>();
                    fact.y = f[7].Get<float>();
                    fact.importance = f[8].Get<uint8>();
                    fact.at = time_t(f[9].Get<uint32>());
                    fact.text = f[10].Get<std::string>();
                    g_nextId = std::max(g_nextId, fact.id + 1);
                    g_facts[f[1].Get<uint32>()].push_back(std::move(fact));
                    ++n;
                } while (r->NextRow());
            LOG_INFO("server.loading", "[Ollama Chat] The world's memory: {} things remembered of {} characters.", n, g_facts.size());

            CoaChatBridge::Recorder() = [](Player* p, uint32_t npcEntry, std::string const& what, uint8_t importance)
            {
                Store(p, npcEntry ? "n" + std::to_string(npcEntry) : "", nullptr, what, importance);
            };
            CoaChatBridge::PartnerRecorder() = [](Player* p, std::string const& partner, std::string const& what, uint8_t importance)
            {
                Store(p, partner, nullptr, what, importance);
            };
            CoaChatBridge::PartnerRecaller() = [](Player* p, std::string const& partner, std::string const& about, uint32_t maxFacts)
            {
                return p ? RecallFor(p->GetGUID().GetCounter(), p, partner, about, maxFacts) : std::string();
            };
            CoaChatBridge::Recaller() = [](Player* p, uint32_t npcEntry, std::string const& about, uint32_t maxFacts)
            {
                return p ? RecallFor(p->GetGUID().GetCounter(), p, npcEntry ? "n" + std::to_string(npcEntry) : "", about, maxFacts)
                         : std::string();
            };
        }

        void OnUpdate(uint32 diff) override
        {
            TakeReplies();
            TakeSummaries();
            _timer += diff;
            if (_timer < 5000)
                return;
            _timer = 0;
            EndSessions(false);
            if (++_ticks % 2 == 0)
                Approach();
            time_t now = GameTime::GetGameTime().count();
            for (auto it = g_talks.begin(); it != g_talks.end();)   // a talk long over is forgotten (the memory keeps it)
                it = !it->second.waiting && now - it->second.last > 900 ? g_talks.erase(it) : std::next(it);
        }

    private:
        uint32 _timer = 0, _ticks = 0;
    };
}

bool Npc_TryTalk(Player* player, std::string const& msg)
{
    if (!g_mc.talk || !player || !OllamaIsRealPlayer(player) || msg.empty() || msg[0] == '.')
        return false;
    ObjectGuid target = player->GetTarget();
    if (!target.IsCreature())
        return false;
    Creature* c = ObjectAccessor::GetCreature(*player, target);
    if (!Talkable(player, c, g_mc.talkRange))
        return false;
    Ask(player, c, msg, false);
    return true;
}

void Memory_NoteExchange(Player* player, Player* bot, std::string const& said, std::string const& answer)
{
    if (!player || !bot)
        return;
    Note(player, "b" + std::to_string(bot->GetGUID().GetCounter()), bot->GetName(), 0, bot, said, answer);
    // met: on the acquaintances list at once, not only when the talk is summed up later
    Standing_Add(player, "b" + std::to_string(bot->GetGUID().GetCounter()), bot->GetName(), 0);
}

std::string Memory_Section(Player* listener, Player* about, std::string const& said)
{
    if (!g_mc.enabled || !listener || !about || !OllamaIsRealPlayer(about))
        return "";
    std::string mem = RecallFor(about->GetGUID().GetCounter(), listener, "b" + std::to_string(listener->GetGUID().GetCounter()), said,
                                g_mc.promptFacts);
    return mem.empty() ? "" : "What you know of " + std::string(about->GetName()) + ":\n" + mem;
}

std::string Memory_Rumour(Player* listener)
{
    if (!g_mc.enabled || !listener || !g_mc.rumorChatter || urand(1, 100) > g_mc.rumorChatter)
        return "";
    time_t now = GameTime::GetGameTime().count();
    std::vector<std::pair<float, Fact const*>> told;
    for (auto const& [who, facts] : g_facts)
    {
        if (who == listener->GetGUID().GetCounter())
            continue;
        for (Fact const& f : facts)
        {
            if (f.importance < 3 || now - f.at > 14 * 86400)
                continue;
            float d = f.map == listener->GetMapId() ? std::hypot(f.x - listener->GetPositionX(), f.y - listener->GetPositionY()) : 1e9f;
            if (d > Reach(f, now) && !(f.importance >= 9 && now - f.at >= 2 * 86400))
                continue;
            told.emplace_back(float(f.importance) - float(now - f.at) / 86400.0f * 0.5f, &f);
        }
    }
    if (told.empty())
        return "";
    std::sort(told.begin(), told.end(), [](auto const& a, auto const& b) { return a.first > b.first; });
    size_t pick = urand(0, std::min<size_t>(told.size(), 4) - 1);   // among the most talked of
    return told[pick].second->text;
}

void AddOllamaMemoryScripts()
{
    new OllamaMemoryPlayer();
    new OllamaMemoryWorld();
}
