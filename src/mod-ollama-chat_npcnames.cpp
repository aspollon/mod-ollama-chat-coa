#include "mod-ollama-chat_npcnames.h"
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
#include "World.h"
#include "WorldPacket.h"

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <unordered_map>
#include <vector>

namespace
{
    std::unordered_map<uint32_t, uint32_t> g_kindSpawns;   // entry -> spawns in the world database

    std::string Lower(std::string s)
    {
        std::transform(s.begin(), s.end(), s.begin(), [](unsigned char ch) { return char(std::tolower(ch)); });
        return s;
    }

    struct People
    {
        std::vector<char const*> male, female, first, second;
    };

    // First names by people and sex; surnames from two parts, as the bots' (playerbots-bot-surnames.patch).
    People const& PeopleFor(uint32_t race)
    {
        static People const human = {
            { "Aldric", "Bram", "Cedric", "Doran", "Edwin", "Gareth", "Harlan", "Jory", "Kendrick", "Lucan", "Merrick", "Osric", "Percival",
              "Roland", "Tobias", "Wendel", "Corwin", "Alden", "Bennet", "Garrick", "Hollis", "Marten", "Rowan", "Silas" },
            { "Adela", "Brienne", "Cecily", "Delia", "Elspeth", "Gwen", "Helena", "Isolde", "Joanna", "Liesel", "Maren", "Nora", "Rosalind",
              "Sabine", "Tamsin", "Wilma", "Edith", "Mirabel", "Agatha", "Beatrix", "Lenore", "Margery", "Odette", "Ysolde" },
            { "Ash", "Black", "Bright", "Cald", "Thorn", "Har", "White", "Raven", "Stone", "Fair", "Hollow", "Lock", "West", "Haw", "Red",
              "Brook", "Cold", "Green", "Oak", "Wynd", "Moss", "Hart" },
            { "ford", "wood", "water", "well", "ton", "grove", "more", "croft", "bridge", "weather", "way", "ridge", "brook", "thorne", "mond",
              "shire", "field", "ley", "wick", "worth", "hall", "gate", "stead", "mere" } };
        static People const dwarf = {
            { "Brogan", "Thorin", "Durgan", "Hargrim", "Kardel", "Magni", "Bruni", "Torvald", "Grundar", "Olgar", "Brann", "Dolgrin", "Fargus",
              "Gimrik", "Haldrin", "Korgan", "Murdin", "Rurik", "Thargas", "Ulfar", "Bofur", "Dagran", "Gorrik", "Tharnok" },
            { "Brenna", "Dagna", "Helga", "Kara", "Moira", "Thalga", "Yrsa", "Bryndis", "Dalla", "Edda", "Freyda", "Gunna", "Hilda", "Ingra",
              "Jorunn", "Katla", "Marga", "Runa", "Sigrid", "Tova", "Vigdis", "Ashild", "Borghild", "Ragna" },
            { "Stone", "Iron", "Copper", "Gold", "Flint", "Deep", "Stout", "Granite", "Battle", "Coal", "Ember", "Rock", "Silver", "Grim",
              "Barrel", "Fire", "Thunder", "Anvil", "Hammer", "Frost" },
            { "hammer", "brew", "vein", "beard", "heart", "delver", "hand", "axe", "fist", "forge", "jaw", "anvil", "belly", "mantle", "shield",
              "helm", "mug", "braid", "back", "boot", "pick", "keg" } };
        static People const gnome = {
            { "Fizwick", "Toggle", "Binkus", "Nibbin", "Gelbin", "Kazbo", "Pip", "Wizzle", "Dinkle", "Fenwick", "Gimble", "Hobart", "Jinkus",
              "Milton", "Nobbin", "Ozzle", "Tinkle", "Zippo", "Bixby", "Cogsworth" },
            { "Bimble", "Fizzy", "Gella", "Kinna", "Lulu", "Mimsy", "Nissa", "Pippa", "Tilly", "Winnie", "Zizzy", "Dottie", "Elsie", "Fannie",
              "Hettie", "Juniper", "Libby", "Millie", "Posy", "Trixie" },
            { "Cog", "Spark", "Fizzle", "Gizmo", "Tinker", "Copper", "Sprocket", "Wobble", "Fuse", "Bolt", "Spanner", "Gadget", "Click",
              "Nittle", "Whirl", "Gear", "Wizzle", "Sputter", "Twiddle" },
            { "spinner", "wrench", "bolt", "fuse", "pot", "whiz", "gear", "wick", "buckle", "spin", "clack", "bit", "crank", "gig", "sprocket",
              "top", "bang", "nozzle", "dash", "pocket" } };
        static People const nightElf = {
            { "Aeltharion", "Faelan", "Ilthar", "Kaelith", "Lorthar", "Mythrel", "Nerith", "Saelorn", "Thaedris", "Varion", "Elandor",
              "Galadris", "Illidar", "Jaelis", "Taldren", "Voryn" },
            { "Aelyth", "Elune'ara", "Faeleth", "Ilyra", "Kaela", "Lyria", "Mirelle", "Naelis", "Sylandra", "Talanna", "Ysera'lis", "Arianel",
              "Daelyn", "Ilanthe", "Shaelis", "Velaria" },
            { "Moon", "Star", "Night", "Shadow", "Silver", "Dusk", "Swift", "Mist", "Wind", "Thorn", "Earth", "Sage", "Raven", "Leaf", "Dream",
              "Glade", "Ever", "Sky", "Fern" },
            { "whisper", "breeze", "song", "leaf", "bough", "wind", "fall", "arrow", "walker", "bloom", "feather", "shade", "strider", "glow",
              "weaver", "brook", "root", "grove", "petal" } };
        static People const highElf = {
            { "Aelthas", "Belanor", "Caelan", "Daeron", "Faendril", "Lorien", "Mael", "Quel'tor", "Saldren", "Thalor", "Vaelan", "Elathor" },
            { "Aelira", "Belinda", "Caelia", "Elira", "Faelyn", "Lyanna", "Saelora", "Thalia", "Vaerie", "Ilsara", "Merith", "Sylvia" },
            { "Dawn", "Golden", "Bright", "Fire", "Ember", "Light", "Sun", "Gold", "Star", "Fair", "Ash", "Flame", "Spell", "Silver", "Crimson",
              "Blaze", "Ruby", "Amber" },
            { "blade", "leaf", "song", "mane", "whisper", "star", "weaver", "mantle", "flare", "wind", "bloom", "heart", "seeker", "bright",
              "glow", "thread", "crest", "spire", "fall", "veil" } };
        static People const orc = {
            { "Grukar", "Throk", "Mog'dar", "Karg", "Durak", "Gromash", "Narg", "Rokhan", "Thrag", "Urgok", "Brak", "Dagor", "Gorlak", "Krusk",
              "Morg", "Rakash", "Tagar", "Zugg" },
            { "Garona", "Grasha", "Kerra", "Mogka", "Narra", "Shagra", "Tharga", "Urzula", "Zarga", "Drakka", "Gorna", "Kashka", "Murga",
              "Rokka", "Sharga", "Uzka", "Yazga", "Zura" },
            { "Blood", "Skull", "Iron", "Stone", "Axe", "Bone", "Wolf", "Grim", "Black", "Rage", "Blade", "Rock", "Ash", "War", "Thunder",
              "Gore", "Storm", "Fang", "Steel", "Dark" },
            { "fist", "crush", "jaw", "fang", "breaker", "grinder", "rider", "tusk", "maw", "cleave", "claw", "maul", "howl", "hide", "eye",
              "spine", "ripper", "axe", "scar" } };
        static People const troll = {
            { "Zul'jin", "Rokhan", "Vol'jamba", "Zanjo", "Tikki", "Mazru", "Jinzo", "Kaz'ji", "Rastaka", "Zalazane", "Gurubo", "Juju" },
            { "Zula", "Jinka", "Mazala", "Sen'ji", "Zandra", "Kaja", "Vanira", "Rika", "Tazala", "Yenni", "Zahra", "Jaliya" },
            { "Shadow", "Hex", "Mojo", "Spirit", "Raptor", "Snake", "Bone", "Jungle", "Tiger", "Voodoo", "Moss", "Bat", "Spear", "Dark", "Blood",
              "Witch", "Juju", "Grave", "Wild" },
            { "tusk", "walker", "maker", "fang", "bane", "tongue", "charm", "stride", "hand", "mane", "rider", "caller", "juju", "scalp", "spear",
              "eye", "dancer", "skull", "mask", "totem" } };
        static People const tauren = {
            { "Ahanu", "Hakan", "Kotori", "Mahkah", "Nahele", "Tahoma", "Ohanzee", "Takoda", "Wahkan", "Yuma", "Chaske", "Enapay", "Hotah", "Kele" },
            { "Aiyana", "Hehewuti", "Kaya", "Magena", "Nita", "Onawa", "Sakari", "Tala", "Winona", "Yepa", "Ayita", "Chenoa", "Dyani", "Halona" },
            { "Thunder", "Earth", "High", "Sky", "Storm", "Rage", "Wild", "Cloud", "Iron", "Long", "Stone", "River", "Eagle", "Dawn", "Grass",
              "Moss", "Plain", "Wind", "Sun", "Mesa", "Grey" },
            { "hoof", "song", "mane", "horn", "totem", "hide", "stride", "breaker", "walker", "back", "hunter", "call", "drum", "bluff", "plume",
              "ram", "tail", "born" } };
        static People const undead = {
            { "Mordecai", "Ezekiel", "Barthol", "Cyprian", "Darius", "Lucius", "Malachi", "Osgood", "Septimus", "Thaddeus", "Wilhelm", "Ambrose" },
            { "Morwenna", "Agnes", "Cordelia", "Drusilla", "Eleanor", "Lavinia", "Mildred", "Ophelia", "Prudence", "Rowena", "Theodora", "Wilhelmina" },
            { "Ash", "Mourn", "Black", "Cold", "Dusk", "Grave", "Hollow", "Rot", "Sorrow", "Raven", "Worm", "Cinder", "Bleak", "Grim", "Gloom",
              "Night", "Crow", "Bone", "Pale", "Wither" },
            { "grave", "wood", "moor", "hollow", "fall", "born", "well", "send", "mere", "hill", "wick", "whisper", "marrow", "shroud", "rot",
              "gate", "ward", "field", "vale", "thorn" } };
        static People const draenei = {
            { "Arkonos", "Dorvaan", "Haduun", "Kordaar", "Maraad", "Noraan", "Ruulek", "Teronar", "Velkaan", "Ishanah", "Akaar", "Mehlar" },
            { "Aalia", "Elaara", "Ishara", "Kaleena", "Moriah", "Nashaa", "Saaleri", "Taneka", "Velaaria", "Yrela", "Ahlunna", "Eshara" },
            { "Light", "Star", "Crystal", "Dawn", "True", "Sun", "Azure", "Hope", "Shimmer", "Gleam", "Bright", "Holy", "Faith", "Ever", "Sky",
              "Silver" },
            { "ward", "seeker", "song", "veil", "hammer", "hallow", "wind", "bringer", "mend", "sworn", "light", "gaze", "forge", "spire",
              "keeper", "heart", "shard", "grace" } };
        static People const goblin = {
            { "Grizzik", "Kezzik", "Nixx", "Razzle", "Skeezer", "Wizzik", "Bixxle", "Fizzlo", "Gazlo", "Krazzo", "Noggle", "Zapnik" },
            { "Bixy", "Fizzi", "Gazzie", "Kezzy", "Nixie", "Razzi", "Sprinkle", "Tizzy", "Zixie", "Jinxy", "Lizzle", "Pixxa" },
            { "Fizzle", "Gear", "Quick", "Coin", "Grease", "Spark", "Big", "Fast", "Gold", "Scrap", "Boom", "Rust", "Cash", "Gizzle", "Nitro",
              "Bilge", "Zap", "Tinsel" },
            { "cash", "snap", "fuse", "purse", "grip", "grin", "sprocket", "tooth", "spark", "bolt", "wrench", "cog", "bang", "fizz", "nose",
              "buck", "haggle", "deal", "flash", "pocket" } };

        ChrRacesEntry const* entry = sChrRacesStore.LookupEntry(race);
        std::string name = entry && entry->name[0] ? entry->name[0] : "";
        std::transform(name.begin(), name.end(), name.begin(), [](unsigned char ch) { return char(std::tolower(ch)); });
        auto has = [&name](char const* part) { return name.find(part) != std::string::npos; };
        if (has("night elf")) return nightElf;
        if (has("elf")) return highElf;
        if (has("dwarf")) return dwarf;
        if (has("gnome")) return gnome;
        if (has("goblin")) return goblin;
        if (has("troll")) return troll;
        if (has("tauren")) return tauren;
        if (has("orc")) return orc;
        if (has("undead") || has("forsaken") || has("scourge")) return undead;
        if (has("draenei")) return draenei;
        return human;
    }

    // the people and sex of the model the creature wears now (a character model knows its race)
    void PeopleOf(Creature const* c, uint32_t& race, bool& female)
    {
        race = 1;
        female = false;
        if (CreatureModelInfo const* mi = sObjectMgr->GetCreatureModelInfo(c->GetDisplayId()))
            female = mi->gender == GENDER_FEMALE;
        if (CreatureDisplayInfoEntry const* di = sCreatureDisplayInfoStore.LookupEntry(c->GetDisplayId()))
            if (CreatureDisplayInfoExtraEntry const* ex = sCreatureDisplayInfoExtraStore.LookupEntry(di->ExtendedDisplayInfoID))
                if (ex->DisplayRaceID)
                    race = ex->DisplayRaceID;
    }

    uint32_t Mix(uint32_t x)
    {
        x ^= x >> 16; x *= 0x7feb352dU; x ^= x >> 15; x *= 0x846ca68bU; x ^= x >> 16;
        return x;
    }

    // the same name for a spawn on every start: drawn from its spawn id
    std::string NameFor(uint32_t spawnId, uint32_t race, bool female)
    {
        People const& p = PeopleFor(race);
        auto const& firsts = female ? p.female : p.male;
        uint32_t h = Mix(spawnId * 2654435761U + 17);
        std::string surname = std::string(p.first[h % p.first.size()]) + p.second[Mix(h) % p.second.size()];
        // "Stonestone", "Hammerhammer": the two parts must not be the same word
        if (Lower(surname.substr(0, surname.size() / 2)) == Lower(surname.substr(surname.size() / 2)))
            surname = std::string(p.first[h % p.first.size()]) + p.second[(Mix(h) + 1) % p.second.size()];
        return std::string(firsts[Mix(h + 7) % firsts.size()]) + " " + surname;
    }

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
    uint32_t race;
    bool female;
    PeopleOf(c, race, female);
    return NameFor(c->GetSpawnId(), race, female);
}

std::string Npc_Key(Creature const* c)
{
    if (!c)
        return "";
    return Npc_Generic(c) ? "s" + std::to_string(c->GetSpawnId()) : "n" + std::to_string(c->GetEntry());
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
    class OllamaNpcNamesWorld : public WorldScript
    {
    public:
        OllamaNpcNamesWorld() : WorldScript("OllamaNpcNamesWorld", { WORLDHOOK_ON_STARTUP }) { }

        void OnStartup() override
        {
            g_kindSpawns.clear();
            for (auto const& [spawnId, d] : sObjectMgr->GetAllCreatureData())
                ++g_kindSpawns[d.id];
            CoaChatBridge::NpcNamer() = [](Creature const* c) { return Npc_Name(c); };
            CoaChatBridge::NpcKeyer() = [](Creature const* c) { return Npc_Key(c); };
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
    new OllamaNpcNamesWorld();
}
