// Names of every people of CoA and CoA Custom, for the random bots (patch on mod-playerbots) and for townsfolk
// (mod-ollama-chat-coa). Both carry this same file: change it in mod-ollama-chat-coa and rebuild the patch
// (tools/gen_people_names.py writes it; copy it into the patch's src/Ai/Class/Coa/). A first name is a start and an ending; a surname two parts, or none.
#ifndef COA_PEOPLE_NAMES_H
#define COA_PEOPLE_NAMES_H

#include <algorithm>
#include <cctype>
#include <cstdint>
#include <string>
#include <vector>

namespace CoaPeopleNames
{
struct People
{
    char const* key;
    char const* match;   // words of the race's or creature's name, '|' between; empty: the people of last resort
    std::vector<char const*> malePre, maleSuf, femalePre, femaleSuf, sur1, sur2;
};

inline std::vector<People> const& All()
{
    static std::vector<People> const all = {
        { "zandalari", "zandalari",
          { "Zul", "Raz", "Jin", "Kaz", "Tal", "Vol", "Rak", "Zan", "Mal", "Han", "Gaz", "Yaz", "Shan", "Jak" },
          { "jin", "zan", "anji", "ak", "ul", "ozo", "atu", "ekk", "ari", "ok" },
          { "Zul", "Raz", "Jin", "Tal", "Vash", "Zen", "Yaz", "Shad", "Ma", "Kil", "Nal", "Ze" },
          { "ara", "ani", "ika", "ira", "ena", "aja", "eeka", "ula", "iri" },
          { "Gold", "Sun", "Tide", "Loa", "Blood", "Jade", "Bone", "Sky", "Zul", "Pyramid", "Temple", "Spirit", "Gilded", "Storm" },
          { "fang", "crest", "scale", "mane", "tusk", "blade", "claw", "priest", "seer", "spear", "rider", "caller" } },
        { "troll", "troll",
          { "Zul", "Raj", "Jin", "Ven", "Kaz", "Tal", "Vol", "Gaz", "Rok", "Mak", "Jor", "Nek", "Zek", "Han", "Sen" },
          { "jin", "zan", "ji", "ak", "ul", "ozo", "atu", "ekk", "ari", "ok", "enji" },
          { "Zul", "Ven", "Jin", "Tal", "Vash", "Zen", "Yaz", "Shad", "Ma", "Kil", "Nal", "Ze", "Ri" },
          { "ara", "ani", "ika", "ira", "ena", "aja", "eeka", "ula", "iri" },
          { "Shadow", "Hex", "Mojo", "Spirit", "Raptor", "Snake", "Bone", "Jungle", "Tiger", "Voodoo", "Moss", "Bat", "Spear", "Dark", "Blood", "Witch", "Juju", "Grave", "Wild" },
          { "tusk", "walker", "maker", "fang", "bane", "tongue", "charm", "stride", "hand", "mane", "rider", "caller", "juju", "scalp", "spear", "eye", "dancer", "skull", "mask", "totem" } },
        { "worgen", "worgen",
          { "Dar", "Gen", "Lor", "Ivar", "Ael", "Cro", "Hal", "God", "Ash", "Bram", "Mor", "Wil", "Ed", "Har", "Cyn" },
          { "ius", "wyn", "ric", "mond", "frey", "ton", "ard", "ley", "worth", "as", "ian" },
          { "Mar", "Bel", "Lor", "Ade", "Ros", "Eve", "Cel", "Ivy", "Lia", "Vic", "Gwen", "Ag" },
          { "ina", "ella", "ora", "ine", "ia", "wyn", "eth", "ira", "anne" },
          { "Crow", "Grey", "Raven", "Black", "Moon", "Ash", "Thorn", "Hollow", "Wolf", "Mourn", "Shadow", "Bleak", "Ember", "Duskwood" },
          { "ley", "wood", "moor", "shire", "mane", "fang", "hollow", "ridge", "cliff", "howl", "ford", "claw" } },
        { "nightborne", "nightborne",
          { "Thal", "Ocu", "Valt", "Elis", "Aral", "Ner", "Vel", "Mel", "Suram", "Ilt", "Tel", "Ana", "Lyss" },
          { "eth", "ion", "andor", "ar", "ius", "ethil", "arin", "oran", "adis" },
          { "Thal", "Elis", "Ana", "Ly", "Vel", "Mel", "Sil", "Ila", "Ner", "Shal", "Tir", "Oc" },
          { "yssra", "ande", "ria", "eth", "ira", "ene", "ara", "essa", "ianna" },
          { "Star", "Arcan", "Moon", "Night", "Twilight", "Silver", "Leyline", "Astral", "Mana", "Dusk", "Dream", "Suramar" },
          { "well", "weaver", "spire", "veil", "gaze", "song", "ward", "bloom", "glimmer", "shard", "light", "lance" } },
        { "nightElf", "night elf|elune|dreamtalon",
          { "Mal", "Fan", "Tyr", "Ara", "Ilth", "Jar", "Shan", "Kel", "Rav", "Del", "Lor", "Var", "Sel", "Tal" },
          { "orn", "dris", "ande", "ion", "ius", "anor", "ethil", "ador", "ias", "ian" },
          { "Shan", "Ty", "Ma", "Ara", "Ly", "Ela", "Mae", "Na", "Sha", "Ty", "Ili", "Fae", "Iny" },
          { "ande", "dra", "ria", "ara", "iel", "ira", "essa", "ys", "ianna", "ae" },
          { "Moon", "Star", "Night", "Shadow", "Silver", "Dusk", "Swift", "Mist", "Wind", "Thorn", "Earth", "Sage", "Raven", "Leaf", "Dream", "Glade", "Owl", "Ever", "Sky", "Fern" },
          { "whisper", "breeze", "song", "leaf", "bough", "wind", "fall", "arrow", "walker", "bloom", "feather", "shade", "strider", "glow", "weaver", "brook", "root", "grove", "petal" } },
        { "highElf", "elf|darkfallen|wretched",
          { "Ael", "Lor", "Kael", "Ana", "Vel", "Hal", "Sal", "Thal", "Ron", "Ily", "Dar", "Sil", "Vor", "Ely" },
          { "thas", "ion", "andor", "ar", "ius", "ethas", "aran", "inar", "oran", "adis" },
          { "Ael", "Lor", "Syl", "Ana", "Vel", "Ly", "Sal", "Thal", "Ilyn", "Dae", "Sil", "Ely", "Ela" },
          { "anna", "ena", "ria", "eth", "ira", "iel", "ara", "essa", "ianna" },
          { "Dawn", "Golden", "Bright", "Fire", "Ember", "Light", "Sun", "Gold", "Star", "Fair", "Ash", "Flame", "Spell", "Silver", "Crimson", "Blaze", "Ruby", "Amber" },
          { "blade", "leaf", "song", "mane", "whisper", "star", "weaver", "mantle", "flare", "wind", "bloom", "heart", "seeker", "bright", "glow", "thread", "crest", "spire", "fall", "veil" } },
        { "dwarf", "dwarf|earthen",
          { "Bael", "Brann", "Dur", "Thor", "Gim", "Mur", "Brom", "Dag", "Kor", "Grim", "Hor", "Thur", "Mag", "Rag" },
          { "in", "ar", "ek", "ok", "gar", "ric", "dan", "um", "nar", "bur" },
          { "Mor", "Bryn", "Hild", "Ker", "Dag", "Gret", "Thur", "Kat", "Bel", "Ingr", "Mag", "Ros" },
          { "a", "ia", "ra", "ine", "wyn", "gret", "hild", "dis", "na" },
          { "Stone", "Iron", "Copper", "Gold", "Flint", "Deep", "Stout", "Granite", "Battle", "Coal", "Ember", "Rock", "Silver", "Grim", "Barrel", "Fire", "Thunder", "Anvil", "Hammer", "Frost", "Mithril", "Steel", "Oak", "Ale" },
          { "hammer", "brew", "vein", "beard", "heart", "delver", "hand", "axe", "fist", "forge", "jaw", "anvil", "belly", "mantle", "shield", "helm", "mug", "braid", "back", "boot", "pick", "keg" } },
        { "gnome", "gnome",
          { "Fizz", "Mek", "Gel", "Tink", "Bink", "Nim", "Wiz", "Cog", "Rizz", "Pip", "Sprock", "Fen", "Dob", "Glim" },
          { "bin", "ex", "ik", "wick", "nik", "le", "bo", "ny", "zo", "dle" },
          { "Fizz", "Pip", "Nim", "Tink", "Bix", "Wiz", "Mil", "Ella", "Cog", "Glim", "Sprin", "Nix" },
          { "ie", "y", "a", "ette", "ina", "le", "bel", "wick", "sy" },
          { "Cog", "Spark", "Fizzle", "Gizmo", "Tinker", "Copper", "Sprocket", "Wobble", "Fuse", "Bolt", "Spanner", "Gadget", "Click", "Nittle", "Whirl", "Gear", "Wizzle", "Sputter", "Twiddle", "Pepper" },
          { "spinner", "wrench", "bolt", "fuse", "pot", "whiz", "gear", "wick", "buckle", "spin", "clack", "bit", "crank", "gig", "sprocket", "top", "bang", "nozzle", "dash", "pocket" } },
        { "goblin", "goblin",
          { "Griz", "Kez", "Nix", "Raz", "Skee", "Wiz", "Bix", "Fiz", "Gaz", "Kraz", "Nog", "Zap", "Gal", "Mek" },
          { "zik", "zle", "zer", "lo", "nik", "bo", "gle", "ik", "go", "ax" },
          { "Bix", "Fiz", "Gaz", "Kez", "Nix", "Raz", "Tiz", "Zix", "Jinx", "Liz", "Pix", "Sprin" },
          { "y", "ie", "zy", "xa", "xie", "zle", "kle", "ette" },
          { "Fizzle", "Gear", "Quick", "Coin", "Grease", "Spark", "Big", "Fast", "Gold", "Scrap", "Boom", "Rust", "Cash", "Gizzle", "Nitro", "Bilge", "Zap", "Tinsel" },
          { "cash", "snap", "fuse", "purse", "grip", "grin", "sprocket", "tooth", "spark", "bolt", "wrench", "cog", "bang", "fizz", "nose", "buck", "haggle", "deal", "flash", "pocket" } },
        { "tuskarr", "tuskarr",
          { "Anu", "Kam", "Tor", "Iki", "Nao", "Utu", "Kav", "Tak", "Pal", "Oku", "Nak", "Siq", "Aku", "Ima" },
          { "niaq", "ak", "uq", "ik", "nuk", "tok", "aluk", "vik", "suk" },
          { "Anu", "Ika", "Nau", "Siq", "Aku", "Ima", "Pia", "Uki", "Ala", "Kiv", "Nuk", "Tal" },
          { "aq", "na", "lik", "ra", "tak", "sa", "uq", "niq", "ka" },
          { "Ice", "Tide", "Whale", "Seal", "Walrus", "Harpoon", "Kelp", "Shore", "Floe", "Salt", "Frost", "Fjord", "Net", "Tusk" },
          { "catcher", "hunter", "caller", "singer", "tusk", "net", "rider", "fisher", "watcher", "drift", "line", "hook" } },
        { "kulTiran", "kul tiran",
          { "Ash", "Dan", "Bram", "Ewan", "Fin", "Hal", "Jas", "Mor", "Nat", "Ros", "Sam", "Tob", "Wil", "Cor" },
          { "vane", "ford", "ley", "ric", "mund", "ton", "win", "as", "en", "ard" },
          { "Ali", "Bri", "Cath", "Eli", "Jai", "Kat", "Mae", "Nel", "Ros", "Tal", "Wyn", "Mer" },
          { "na", "sa", "ine", "elle", "ana", "yn", "ara", "ice" },
          { "Proud", "Ash", "Storm", "Wave", "Salt", "Anchor", "Tide", "Fogg", "Gale", "Harbor", "Keel", "Sail", "Grey", "Brine" },
          { "moore", "vane", "wind", "well", "water", "ford", "cliff", "ridge", "haven", "mast", "more", "wick" } },
        { "tauren", "tauren|taunka|highmountain",
          { "Cairn", "Bain", "Ahan", "Hak", "Kot", "Mah", "Nah", "Tah", "Ohan", "Tak", "Wah", "Yum", "Chas", "Hot" },
          { "u", "e", "o", "ah", "an", "ak", "ota", "ee", "ahe", "ozee" },
          { "Aiy", "Heh", "Kay", "Mag", "Nit", "Onaw", "Sak", "Tal", "Win", "Yep", "Ayit", "Chen", "Dyan", "Hal" },
          { "ana", "a", "ena", "ona", "eta", "ita", "ie", "ina" },
          { "Thunder", "Earth", "High", "Sky", "Storm", "Rage", "Wild", "Cloud", "Iron", "Long", "Stone", "River", "Eagle", "Dawn", "Grass", "Moss", "Plain", "Wind", "Sun", "Mesa", "Grey", "Spirit" },
          { "hoof", "song", "mane", "horn", "totem", "hide", "stride", "breaker", "walker", "back", "hunter", "call", "drum", "bluff", "plume", "ram", "tail", "born" } },
        { "vrykul", "vrykul|stormforged",
          { "Bjorn", "Hrod", "Ulf", "Ing", "Sig", "Thor", "Har", "Grim", "Ragn", "Eir", "Hal", "Skar", "Vol", "Yng" },
          { "ar", "ulf", "ir", "grim", "mund", "vald", "ric", "gar", "stein" },
          { "Hel", "Ing", "Sig", "Ast", "Brun", "Gud", "Hild", "Ragn", "Sol", "Thy", "Yrs", "Eir" },
          { "a", "hild", "run", "veig", "dis", "ny", "rid", "gerd" },
          { "Iron", "Frost", "Storm", "Rune", "Bone", "Wolf", "Raven", "Shield", "Axe", "Dragon", "Sky", "Winter", "Blood", "Grim" },
          { "arm", "born", "breaker", "helm", "fist", "cleaver", "jaw", "mane", "shield", "brand", "heart", "son" } },
        { "vulpera", "vulpera",
          { "Kiwi", "Nub", "Zab", "Tik", "Fen", "Ruk", "Sab", "Pik", "Mox", "Rif", "Tum", "Dob", "Kal", "Wix" },
          { "o", "ik", "al", "ix", "ek", "ee", "ab", "un", "ot" },
          { "Kiwi", "Zaa", "Pip", "Nib", "Tia", "Sab", "Lix", "Fen", "Mira", "Tum", "Dez", "Ziz" },
          { "a", "i", "ie", "ka", "ra", "wa", "ly", "na" },
          { "Sand", "Dune", "Dust", "Bright", "Quick", "Sun", "Junk", "Wander", "Scrap", "Sly", "Copper", "Red", "Tumble", "Thistle", "Rust" },
          { "tail", "fur", "step", "ear", "whisker", "paw", "finder", "snout", "trot", "tuft", "scent", "sniff", "nose", "dash" } },
        { "pandaren", "pandaren",
          { "Chen", "Li", "Bao", "Shan", "Tao", "Wei", "Jun", "Hao", "Ping", "Lin", "Zhu", "Yu", "Han", "Kai" },
          { "", "bo", "lin", "shu", "po", "zhi", "long" },
          { "Mei", "Lin", "Xia", "Yan", "Hua", "Lan", "Jia", "Li", "Qing", "Fen", "Yue", "Bai" },
          { "", "li", "mei", "lan", "hua", "ying" },
          { "Brew", "Jade", "Silk", "Mist", "Peach", "Thunder", "Cloud", "Soft", "River", "Lotus", "Plum", "White", "Bamboo", "Tea", "Rice", "Ember", "Stone", "Willow" },
          { "belly", "paw", "brew", "blossom", "step", "wind", "leaf", "foot", "peak", "song", "whisker", "stripe", "field", "cup", "kettle", "drift" } },
        { "naga", "naga",
          { "Szar", "Vash", "Ilz", "Sith", "Zass", "Nazj", "Kar", "Vor", "Ssar", "Ser", "Tal", "Hiss", "Lady" },
          { "ith", "ass", "oth", "eron", "ak", "ius", "iss", "ar" },
          { "Vash", "Ilz", "Sith", "Zass", "Nazj", "Szar", "Sel", "Ssa", "Nae", "Lyss", "Ser" },
          { "ara", "ia", "ith", "ira", "essa", "ina", "ys", "ka" },
          { "Tide", "Deep", "Coral", "Abyss", "Salt", "Brine", "Pearl", "Storm", "Wave", "Murk", "Kelp", "Scale" },
          { "scale", "coil", "tail", "fin", "fang", "crest", "maw", "serpent", "strike", "lash" } },
        { "draenei", "broken|lost one|draenei",
          { "Ark", "Dor", "Had", "Kor", "Mar", "Nor", "Ruul", "Ter", "Vel", "Ish", "Ak", "Meh", "Vel", "Nob" },
          { "onos", "vaan", "uun", "daar", "aad", "aan", "ek", "onar", "aan", "aar", "lar" },
          { "Aal", "Elaa", "Ish", "Kal", "Mor", "Nash", "Saal", "Tan", "Vela", "Yre", "Ahl", "Esh" },
          { "ia", "ra", "ara", "eena", "iah", "aa", "eri", "eka", "la", "unna" },
          { "Light", "Star", "Crystal", "Dawn", "True", "Sun", "Azure", "Hope", "Shimmer", "Gleam", "Bright", "Holy", "Faith", "Ever", "Sky", "Silver" },
          { "ward", "seeker", "song", "veil", "hammer", "hallow", "wind", "bringer", "mend", "sworn", "light", "gaze", "forge", "spire", "keeper", "heart", "shard", "grace" } },
        { "eredar", "eredar",
          { "Kil", "Arch", "Tal", "Ven", "Dor", "Zor", "Mal", "Kaz", "Sar", "Gul", "Az", "Ner", "Xer" },
          { "jaeden", "imonde", "gor", "gath", "aal", "oth", "eth", "aras", "ax" },
          { "Kil", "Ven", "Sar", "Zor", "Mal", "Az", "Ner", "Xer", "Ves", "Shi", "Tal" },
          { "ara", "ia", "ith", "essa", "ira", "ya", "eth" },
          { "Fel", "Doom", "Hell", "Void", "Shadow", "Chaos", "Dread", "Black", "Flame", "Burning", "Soul" },
          { "flame", "brand", "caller", "binder", "fire", "blade", "bringer", "weaver", "scourge", "eye" } },
        { "ogre", "ogre",
          { "Gor", "Mog", "Grul", "Krag", "Durn", "Mug", "Rok", "Thok", "Bor", "Gok", "Kul", "Mok", "Grak", "Brak" },
          { "lok", "gar", "rum", "dan", "ug", "ok", "on", "ash", "gor" },
          { "Gor", "Mog", "Grul", "Krag", "Mug", "Rok", "Thok", "Bor", "Gok", "Ug", "Ma" },
          { "a", "ga", "na", "ra", "uga", "lah" },
          { "Stone", "Rock", "Club", "Gut", "Skull", "Boulder", "Thick", "Big", "Ugly", "Mud", "Fist", "Boom" },
          { "crusher", "smasher", "belly", "fist", "skull", "maul", "basher", "eater", "thumper", "head" } },
        { "orc", "orc",
          { "Gar", "Thr", "Drek", "Grom", "Kar", "Naz", "Ruk", "Zug", "Mog", "Grul", "Dur", "Kor", "Brog", "Rag" },
          { "rosh", "all", "thar", "mash", "gath", "ak", "gar", "nok", "ul", "rak" },
          { "Ag", "Zan", "Gra", "Gesh", "Dra", "Kas", "Mor", "Shar", "Gar", "Rok", "Ur", "Zul" },
          { "ra", "ka", "ga", "sha", "ta", "na", "ruk", "lah" },
          { "Blood", "Skull", "Iron", "Stone", "Axe", "Bone", "Wolf", "Grim", "Black", "Rage", "Blade", "Rock", "Ash", "War", "Thunder", "Gore", "Storm", "Fang", "Steel", "Dark" },
          { "fist", "crush", "jaw", "fang", "breaker", "grinder", "rider", "tusk", "maw", "cleave", "claw", "maul", "howl", "hide", "eye", "spine", "ripper", "axe", "scar" } },
        { "undead", "skeleton|lich|banshee|forgotten|undead|forsaken|scourge",
          { "Mord", "Ezek", "Barth", "Cypr", "Dar", "Luc", "Mal", "Osg", "Sept", "Thadd", "Wil", "Amb", "Ger", "Ber" },
          { "ecai", "iel", "ol", "ian", "ius", "ood", "achi", "eus", "eon" },
          { "Mor", "Agn", "Cord", "Drus", "Elea", "Lav", "Mild", "Oph", "Prud", "Row", "Theo", "Wil" },
          { "wenna", "es", "elia", "illa", "nor", "inia", "red", "elia", "ence", "ena", "dora" },
          { "Ash", "Mourn", "Black", "Cold", "Dusk", "Grave", "Hollow", "Rot", "Sorrow", "Raven", "Worm", "Cinder", "Bleak", "Grim", "Gloom", "Night", "Crow", "Bone", "Pale", "Wither" },
          { "grave", "wood", "moor", "hollow", "fall", "born", "well", "send", "mere", "hill", "wick", "whisper", "marrow", "shroud", "rot", "gate", "ward", "field", "vale", "thorn" } },
        { "murloc", "murloc",
          { "Mrgl", "Murk", "Grl", "Blub", "Mur", "Glub", "Rrl", "Gurg", "Mrr", "Brl", "Flrg", "Skrl" },
          { "glug", "lurk", "gle", "urk", "ulgl", "lop", "urg", "ub" },
          { "Mrgl", "Murk", "Blub", "Glub", "Mur", "Gurg", "Brl", "Flrg", "Skrl", "Nrl" },
          { "la", "lee", "lub", "blee", "ri", "ga" },
          {  },
          {  } },
        { "troglodyte", "troglodyte",
          { "Grub", "Krag", "Ug", "Drok", "Thug", "Mog", "Gruk", "Rok", "Zug", "Bok", "Snar", "Kruk" },
          { "ug", "ok", "ik", "ash", "ug", "ak" },
          { "Grub", "Krag", "Ug", "Drok", "Mog", "Gruk", "Rok", "Zug", "Bok", "Snar" },
          { "a", "ga", "uka", "ra" },
          {  },
          {  } },
        { "furbolg", "furbolg",
          { "Ursoc", "Ung", "Tor", "Bram", "Hro", "Gar", "Ruk", "Orn", "Thu", "Bor", "Mar", "Kru" },
          { "an", "ok", "rum", "ul", "og", "ar" },
          { "Ursa", "Ung", "Tor", "Hro", "Gar", "Orn", "Bra", "Mara", "Thu", "Bri" },
          { "a", "ra", "la", "na" },
          { "Bark", "Moss", "Honey", "Thistle", "Oak", "Fern", "Root", "Berry", "Pine", "Timber", "Wild", "Tall" },
          { "paw", "claw", "pelt", "hide", "fur", "foot", "snout", "tooth", "mane", "coat" } },
        { "dragonkin", "dracthyr|drakonid|drakkin",
          { "Wrath", "Kalec", "Ebon", "Saria", "Kor", "Vel", "Dra", "Neth", "Ser", "Zar", "Tyr", "Aza", "Vyr", "Kain" },
          { "ion", "gos", "onar", "ath", "ath", "ex", "oth", "arion", "astrasz", "osz" },
          { "Saria", "Kalec", "Ala", "Ysa", "Vel", "Dra", "Neth", "Ser", "Zar", "Tyr", "Aza", "Vyr", "Ebyss" },
          { "strasza", "ra", "a", "ia", "ira", "essa", "ystra", "iel" },
          { "Scale", "Ember", "Flame", "Storm", "Bronze", "Azure", "Obsidian", "Ruby", "Emerald", "Sky", "Wing", "Time", "Black", "Dawn" },
          { "wing", "scale", "claw", "fang", "tail", "heart", "breath", "horn", "flight", "spire" } },
        { "harpy", "harpy",
          { "Skrek", "Vor", "Kraw", "Shre", "Zek", "Rav", "Tal", "Krel" },
          { "a", "ka", "ek", "ik" },
          { "Skree", "Vora", "Kraw", "Shre", "Zeka", "Rava", "Tal", "Krel", "Ish", "Sha", "Mel" },
          { "a", "ka", "ra", "ia", "ess" },
          { "Wind", "Storm", "Cliff", "Sky", "Talon", "Bone", "Raven", "Gale", "Shriek", "Crag" },
          { "talon", "wing", "feather", "claw", "cry", "screech", "eye", "plume" } },
        { "haranir", "haranir",
          { "Ora", "Tel", "Hal", "Mur", "Vae", "Ran", "Ser", "Thal", "Ilo", "Kar", "Sev", "Ath" },
          { "ion", "ren", "ar", "oth", "ael", "un", "ir", "em" },
          { "Ora", "Tel", "Hal", "Vae", "Ran", "Ser", "Thal", "Ilo", "Kae", "Sev", "Ath", "Lu" },
          { "a", "ria", "wen", "ia", "ye", "ena", "ae" },
          { "Root", "Deep", "Moss", "Glow", "Hollow", "Bloom", "Thorn", "Vine", "Under", "Amber", "Loam", "Shade" },
          { "root", "bloom", "vine", "heart", "song", "leaf", "grove", "spore", "shade", "weaver" } },
        { "arakkoa", "arakkoa|skyborne",
          { "Ikis", "Terok", "Rukh", "Ana", "Sethe", "Kaa", "Reshad", "Iri", "Talon", "Kor", "Akk", "Skar" },
          { "kar", "ak", "ran", "esh", "tik", "ir", "oth" },
          { "Ikis", "Ana", "Sethe", "Kaa", "Iri", "Ree", "Akka", "Ske", "Ira", "Tee", "Sha" },
          { "ka", "ra", "ia", "ee", "sha", "ira" },
          { "Sun", "Sky", "Talon", "Shadow", "Feather", "Spire", "Wind", "Raven", "Dusk", "Cloud", "Shade" },
          { "talon", "wing", "beak", "feather", "sight", "cry", "gaze", "plume", "claw", "crest" } },
        { "centaur", "centaur",
          { "Kolk", "Gelk", "Mag", "Mar", "Theo", "Tor", "Kald", "Ruk", "Grath", "Hor", "Vor", "Thorn" },
          { "ar", "ra", "ok", "rus", "dor", "ash", "eth" },
          { "Mag", "Theo", "Kel", "Ruk", "Hor", "Vor", "Ilth", "Sar", "Tal", "Ara" },
          { "ra", "a", "ia", "ira", "eth" },
          { "Swift", "Storm", "Plain", "Thunder", "Dust", "Wild", "Iron", "Long", "Stone", "Grass", "Wind" },
          { "hoof", "stride", "mane", "runner", "spear", "chaser", "kick", "tail", "charger" } },
        { "jinyu", "jinyu",
          { "Ki", "Lu", "Shi", "Jin", "Wa", "Yu", "Mu", "Ri", "Su", "Bao", "Tsu", "Ko" },
          { "ru", "shu", "ka", "kun", "wa", "no", "ri", "lo", "mi" },
          { "Ki", "Lu", "Shi", "Wa", "Yu", "Mu", "Ri", "Su", "Ma", "Hi", "Tsu", "Ko" },
          { "ra", "mi", "na", "ko", "ri", "lu" },
          { "River", "Pool", "Pearl", "Rain", "Stream", "Lotus", "Wave", "Spring", "Reed", "Still", "Jade", "Mist" },
          { "scale", "fin", "gill", "tide", "water", "song", "drop", "current", "pool" } },
        { "sethrak", "sethrak",
          { "Sez", "Vor", "Zekh", "Ath", "Rak", "Tal", "Seth", "Nez", "Kaz", "Har", "Vul", "Zan" },
          { "ar", "ek", "ath", "hal", "un", "iss", "esh" },
          { "Sez", "Vor", "Ath", "Rak", "Tal", "Seth", "Nez", "Kaz", "Har", "Zan", "Iss" },
          { "ara", "ia", "isha", "eth", "ira" },
          { "Sand", "Sun", "Dune", "Scale", "Venom", "Gold", "Coil", "Fang", "Desert", "Serpent", "Dust" },
          { "fang", "coil", "scale", "tongue", "strike", "tail", "hiss", "spine", "eye" } },
        { "gnoll", "gnoll",
          { "Hogg", "Grr", "Yip", "Snar", "Gnash", "Rak", "Fang", "Mange", "Krr", "Gor", "Snik", "Hyk" },
          { "ar", "ak", "ok", "uk", "ash" },
          { "Yip", "Snar", "Gnash", "Rak", "Mange", "Gor", "Snik", "Hyk", "Grr", "Hyena" },
          { "a", "ka", "ra", "ya" },
          {  },
          {  } },
        { "nerubian", "sureki|nerubian",
          { "Anub", "Hadr", "Krik", "Nar", "Zek", "Ixk", "Kor", "Xik", "Rek", "Tik", "Ses", "Vex" },
          { "arak", "onox", "thir", "ix", "esh", "azz", "ek" },
          { "Anub", "Hadr", "Krik", "Nar", "Zek", "Ixk", "Kor", "Xik", "Rek", "Ses", "Vex", "Ana" },
          { "isha", "ixa", "eth", "ira", "ika", "essa" },
          { "Silk", "Web", "Venom", "Shadow", "Deep", "Chitin", "Void", "Night", "Black", "Hollow" },
          { "weaver", "fang", "spinner", "leg", "carapace", "maw", "stinger", "skitter" } },
        { "faceless", "faceless",
          { "Zon", "Vex", "Ilg", "Yor", "Shu", "Ozz", "Gor", "Kth", "Ulth", "Xal", "Nyth", "Zarr" },
          { "ozz", "ath", "on", "oth", "uun", "ax" },
          { "Zon", "Vex", "Ilg", "Yor", "Shu", "Ozz", "Kth", "Ulth", "Xal", "Nyth" },
          { "a", "ith", "ara", "yx" },
          {  },
          {  } },
        { "qiraji", "qiraji",
          { "Vek", "Skeram", "Ouro", "Kur", "Hazz", "Sartu", "Yau", "Huhu", "Kri", "Zek", "Ixt" },
          { "lor", "nilash", "ra", "ik", "zz", "ul", "ax" },
          { "Vek", "Sartu", "Yau", "Kri", "Zek", "Ixt", "Hazz", "Kur", "Ix", "Ra" },
          { "ura", "ra", "ix", "ith" },
          {  },
          {  } },
        { "dreadlord", "dreadlord",
          { "Mal", "Tich", "Var", "Detheroc", "Bal", "Anetheron", "Mephis", "Lan", "Kal", "Ner", "Sar", "Xer" },
          { "ganis", "ondrius", "imathras", "naaz", "oc", "eron", "ros" },
          { "Mal", "Var", "Bal", "Lan", "Kal", "Ner", "Sar", "Xer", "Ves", "Lil" },
          { "ithra", "essa", "ara", "ia" },
          { "Night", "Dread", "Shadow", "Dusk", "Blood", "Soul", "Dream", "Black", "Grave" },
          { "wing", "fang", "terror", "shroud", "weaver", "bane", "veil", "eye" } },
        { "titan", "titan",
          { "Aman", "Khaz", "Norg", "Aggr", "Ar", "Eon", "Gol", "Sarg", "Thor", "Odyn", "Tyr", "Hod" },
          { "thul", "goroth", "anoth", "amar", "gus", "ar", "ir" },
          { "Eon", "Aman", "Khaz", "Norg", "Aggr", "Ar", "Gol", "Tyr", "Hel", "Fre", "Sif" },
          { "ar", "a", "ia", "ra", "ya" },
          { "Star", "Forge", "Sky", "Order", "Iron", "Thunder", "Dawn", "Sun", "Storm", "Eternal" },
          { "forged", "keeper", "shaper", "warden", "ward", "hand", "heart", "crown" } },
        { "fungarian", "fungarian|sporeling",
          { "Moss", "Spor", "Fen", "Myco", "Lich", "Gill", "Puff", "Loam", "Toad", "Murk", "Cap", "Mold" },
          { "u", "ul", "ub", "ip", "lo", "um", "ush" },
          { "Moss", "Spor", "Fen", "Myco", "Gill", "Puff", "Loam", "Cap", "Mold", "Mira" },
          { "a", "la", "ie", "ia" },
          { "Cap", "Spore", "Gill", "Moss", "Bog", "Damp", "Glow", "Bloom", "Murk", "Mire" },
          { "cap", "stem", "spore", "gill", "bloom", "root", "sprout", "puff" } },
        { "snagtooth", "snagtooth",
          { "Snag", "Nib", "Grik", "Skrit", "Krunk", "Ratch", "Gob", "Mug", "Zit", "Pog", "Rik", "Fik" },
          { "gle", "nik", "ik", "ug", "zle", "et" },
          { "Snag", "Nib", "Grik", "Skrit", "Ratch", "Gob", "Zit", "Pog", "Rik", "Fik" },
          { "a", "ie", "ka", "ra" },
          { "Snag", "Rust", "Crook", "Rat", "Mud", "Grubby", "Scrap", "Hook" },
          { "tooth", "nose", "finger", "ear", "foot", "claw" } },
        { "saberon", "saberon",
          { "Rakh", "Shir", "Vash", "Kar", "Tor", "Zar", "Raz", "Gron", "Thar", "Ruk", "Fang", "Khar" },
          { "an", "ak", "ok", "eth", "ur", "ash" },
          { "Rakh", "Shir", "Vash", "Kar", "Zar", "Raz", "Thar", "Shar", "Ria", "Kha" },
          { "a", "ra", "ia", "isha" },
          { "Shadow", "Fang", "Blood", "Moon", "Stripe", "Claw", "Night", "Prowl", "Dusk" },
          { "claw", "fang", "pelt", "stripe", "maw", "paw", "stalker", "eye" } },
        { "venthyr", "venthyr",
          { "Den", "Kar", "Theo", "Pril", "Vail", "Ren", "Dras", "Cast", "Rem", "Alex", "Sire", "Gho" },
          { "athrius", "iel", "otar", "ius", "ior", "aste", "ol" },
          { "Den", "Kar", "Theo", "Pril", "Vail", "Ren", "Dras", "Cast", "Lady", "Ela", "Iza" },
          { "ora", "elia", "ina", "essa", "ia", "ette" },
          { "Night", "Blood", "Grave", "Dusk", "Crimson", "Ashen", "Sorrow", "Velvet", "Shade", "Black", "Stone" },
          { "veil", "fang", "heart", "court", "thorn", "bough", "wing", "claw", "rest" } },
        { "grummle", "grummle",
          { "Gromp", "Lum", "Tib", "Grum", "Pob", "Mok", "Bram", "Tok", "Pip", "Lob", "Hum", "Gub" },
          { "ble", "py", "le", "bin", "bo" },
          { "Gromp", "Lum", "Tib", "Grum", "Pob", "Mok", "Tok", "Pip", "Lob", "Gub" },
          { "a", "ie", "ble", "py" },
          { "Luck", "Trail", "Pack", "Snow", "Bundle", "Stone", "Charm", "Clover" },
          { "pack", "foot", "charm", "stick", "shoe", "pouch" } },
        { "slime", "slime",
          { "Glorp", "Blub", "Oozl", "Splosh", "Gloop", "Plop", "Squelch", "Slurp", "Drip", "Bloop" },
          { "", "ob", "ug" },
          { "Glorp", "Blub", "Oozl", "Splosh", "Gloop", "Plop", "Slurp", "Drip", "Bloop" },
          { "", "a", "ie" },
          {  },
          {  } },
        { "mantid", "mantid",
          { "Klax", "Kor", "Zor", "Ik", "Ka", "Shek", "Rik", "Tik", "Xar", "Ze", "Vex", "Kil" },
          { "xxi", "rok", "zek", "thik", "ak", "ruk" },
          { "Shek", "Zor", "Ik", "Ka", "Rik", "Tik", "Xar", "Ze", "Vex", "Kil", "Klax" },
          { "zeer", "ri", "ka", "ixa" },
          {  },
          {  } },
        { "kyrian", "kyrian",
          { "Kle", "Ura", "Pel", "Mik", "Dev", "Elp", "Uth", "Kal", "Thar", "Asp", "Nik", "Lyk" },
          { "ia", "nus", "agos", "anor", "os", "on", "es" },
          { "Kle", "Ura", "Pel", "Dev", "Elp", "Asp", "Nik", "Lyk", "Hel", "Thea" },
          { "ia", "a", "is", "eia", "era" },
          { "Bright", "Dawn", "Wing", "Hope", "Silver", "Light", "Gold", "Clear", "Bastion" },
          { "wing", "feather", "heart", "ward", "spire", "sworn", "song", "bearer" } },
        { "quillboar", "quillboar",
          { "Charl", "Ag", "Raz", "Tusk", "Krog", "Grak", "Snor", "Brug", "Hogg", "Mor", "Gor", "Rik" },
          { "ga", "athor", "orm", "urk", "ug", "og", "ok" },
          { "Charl", "Ag", "Raz", "Snor", "Brug", "Mor", "Gor", "Rik", "Tula" },
          { "ga", "ra", "a", "la" },
          { "Razor", "Thorn", "Bristle", "Bramble", "Spine", "Mud", "Barb", "Brush", "Tusk" },
          { "flank", "back", "snout", "tusk", "mane", "hide", "hoof", "quill" } },
        { "ethereal", "ethereal",
          { "Ham", "Sha", "Khad", "Sau", "Zar", "Kael", "Nex", "Ved", "Ilth", "Bar", "Sal", "Vor" },
          { "arad", "ffar", "gar", "ul", "aar", "eth", "ix" },
          { "Sha", "Sau", "Zar", "Nex", "Ved", "Ilth", "Sal", "Vor", "Ana", "Ira" },
          { "a", "ira", "ia", "essa" },
          { "Void", "Star", "Nexus", "Arcane", "Light", "Shadow", "Prism", "Cosmic", "Mana" },
          { "weaver", "walker", "bound", "binder", "light", "veil", "shard", "sight" } },
        { "sylvari", "sylvari",
          { "Trah", "Cael", "Ven", "Ryl", "Aed", "Riv", "Lan", "Kas", "Gwyn", "Mal", "Dun", "Orr" },
          { "earne", "ithe", "ion", "an", "er", "ish" },
          { "Cael", "Ven", "Ryl", "Aed", "Riv", "Lan", "Kas", "Gwyn", "Mal", "Caith", "Nim" },
          { "ith", "a", "ia", "wen", "ara" },
          {  },
          {  } },
        { "hozen", "hozen",
          { "Ook", "Zan", "Bo", "Ruk", "Hoz", "Gib", "Kit", "Mog", "Pik", "Jak", "Zik", "Bak" },
          { "ook", "ok", "ik", "ba", "ki", "zo" },
          { "Ook", "Zan", "Bo", "Ruk", "Gib", "Kit", "Mog", "Pik", "Jak", "Zik" },
          { "a", "ki", "ka", "ni" },
          {  },
          {  } },
        { "satyr", "satyr",
          { "Xav", "Lath", "Haz", "Vel", "Mal", "Kor", "Ser", "Ner", "Zar", "Pan", "Thal", "Vex" },
          { "ius", "orn", "iel", "ath", "os", "en", "ar" },
          { "Xav", "Lath", "Haz", "Vel", "Mal", "Ser", "Ner", "Zar", "Thal", "Vex", "Lil" },
          { "a", "ia", "essa", "ira", "yth" },
          { "Shadow", "Fel", "Thorn", "Hate", "Dusk", "Night", "Bramble", "Wicked", "Felwood" },
          { "hoof", "horn", "song", "thorn", "piper", "tongue", "heart" } },
        { "moarg", "mo'arg|moarg",
          { "Gorg", "Mor", "Kaz", "Drak", "Thog", "Grak", "Zul", "Varg", "Brok", "Gash" },
          { "ok", "rum", "ul", "ash", "og", "ar" },
          { "Gorg", "Mor", "Kaz", "Drak", "Grak", "Varg", "Brok", "Gash" },
          { "a", "ra", "ka" },
          { "Fel", "Iron", "Hell", "Doom", "Slag", "Chain", "Scrap", "Furnace" },
          { "forge", "maul", "hand", "hammer", "grinder", "smith" } },
        { "mogu", "mogu",
          { "Qin", "Lei", "Kao", "Xin", "Zian", "Meng", "Ming", "Gara", "Shan", "Jin", "Huo", "Lao" },
          { "", "xi", "shen", "kai", "lun", "zan" },
          { "Qin", "Lei", "Xin", "Zian", "Meng", "Ming", "Shan", "Jin", "Huo", "Lao", "Mei" },
          { "", "xi", "ra", "lin", "shi" },
          {  },
          {  } },
        { "tortollan", "tortollan",
          { "Tosh", "Kal", "Ruo", "Tor", "Mol", "Pul", "Shel", "Tob", "Gom", "Hob", "Nok", "Bar" },
          { "ok", "an", "ub", "om", "ul" },
          { "Tosh", "Kal", "Ruo", "Mol", "Pul", "Shel", "Tob", "Gom", "Hob", "Nok" },
          { "a", "ia", "ella", "ina" },
          { "Tide", "Shell", "Sand", "Slow", "Reef", "Sea", "Wave", "Moss", "Calm", "Long" },
          { "shell", "back", "step", "stride", "wave", "tale", "song" } },
        { "human", "",
          { "Al", "Bran", "Cal", "Dar", "Ed", "Gar", "Hal", "Jor", "Mar", "Ow", "Rod", "Ster", "Wil", "Ber", "Tom", "Ger" },
          { "ric", "an", "en", "wyn", "ard", "ton", "mund", "ald", "ias", "ert", "in", "ell" },
          { "Al", "Bri", "Cat", "El", "Is", "Jes", "Kat", "Lyd", "Mar", "Ros", "Sar", "Wyn", "Ad", "Ev" },
          { "a", "ine", "elle", "yn", "anna", "ette", "ia", "wen", "ara", "ice" },
          { "Ash", "Black", "Bright", "Cald", "Thorn", "Har", "White", "Raven", "Stone", "Fair", "Hollow", "Lock", "West", "Haw", "Red", "Brook", "Cold", "Green", "Oak", "Wynd", "Moss", "Hart", "Elm", "Grey" },
          { "ford", "wood", "water", "well", "ton", "grove", "more", "croft", "bridge", "weather", "way", "ridge", "brook", "thorne", "mond", "shire", "field", "ley", "wick", "worth", "hall", "gate", "stead", "mere" } },
    };
    return all;
}

inline std::string Lower(std::string s)
{
    std::transform(s.begin(), s.end(), s.begin(), [](unsigned char c) { return char(std::tolower(c)); });
    return s;
}

// a name the realm takes: 3 to 12 letters, never one three times in a row
inline bool Valid(std::string const& name)
{
    if (name.size() < 3 || name.size() > 12)
        return false;
    for (size_t i = 0; i < name.size(); ++i)
    {
        if (!std::isalpha(static_cast<unsigned char>(name[i])))
            return false;
        if (i >= 2 && std::tolower(name[i]) == std::tolower(name[i - 1]) && std::tolower(name[i]) == std::tolower(name[i - 2]))
            return false;
    }
    return true;
}

// wholeWords for a creature's name ("Scorched Guardian" holds "orc"); a race's name is matched as it is written
inline bool Matches(People const& p, std::string const& lowerName, bool wholeWords)
{
    std::string m = p.match;
    for (size_t at = 0; at <= m.size();)
    {
        size_t end = m.find('|', at);
        if (end == std::string::npos)
            end = m.size();
        std::string word = m.substr(at, end - at);
        at = end + 1;
        if (word.empty())
            continue;
        for (size_t f = lowerName.find(word); f != std::string::npos; f = lowerName.find(word, f + 1))
        {
            if (!wholeWords)
                return true;
            bool const before = f == 0 || !std::isalpha(static_cast<unsigned char>(lowerName[f - 1]));
            size_t const e = f + word.size();
            bool const after = e >= lowerName.size() || !std::isalpha(static_cast<unsigned char>(lowerName[e])) || lowerName[e] == 's';
            if (before && after)
                return true;
        }
    }
    return false;
}

// the people of a race's or creature's name; humans when nothing fits. Null with orNull when nothing fits.
inline People const* Find(std::string const& name, bool wholeWords, bool orNull = false)
{
    std::string const lower = Lower(name);
    for (People const& p : All())
        if (*p.match && Matches(p, lower, wholeWords))
            return &p;
    return orNull ? nullptr : &All().back();
}

inline People const& ForRace(std::string const& raceName)
{
    return *Find(raceName, false);
}

// a first name of the people, from any number (the same number, the same name)
inline std::string First(People const& p, bool female, uint32_t pick)
{
    auto const& pre = female ? p.femalePre : p.malePre;
    auto const& suf = female ? p.femaleSuf : p.maleSuf;
    size_t const a = pre.size(), b = suf.size(), all = a * b;
    for (size_t k = 0; k < all; ++k)
    {
        size_t const i = (pick + k * 7919) % all;
        std::string name = std::string(pre[i % a]) + suf[i / a];
        if (Valid(name))
            return name;
    }
    return std::string();
}

// how many first names the people has: a bot creation that drew this many and found all taken gives up
inline size_t FirstCount(People const& p, bool female)
{
    return (female ? p.femalePre.size() * p.femaleSuf.size() : p.malePre.size() * p.maleSuf.size());
}

// a surname, or "" for a people that carries none (murlocs, gnolls, the mogu ...)
inline std::string Surname(People const& p, uint32_t pick)
{
    size_t const a = p.sur1.size(), b = p.sur2.size(), all = a * b;
    for (size_t k = 0; k < all; ++k)
    {
        size_t const i = (pick + k * 7919) % all;
        std::string s = std::string(p.sur1[i % a]) + p.sur2[i / a];
        if (Valid(s) && Lower(p.sur1[i % a]) != p.sur2[i / a])   // no "Gravegrave"
            return s;
    }
    return std::string();
}

inline bool HasSurname(People const& p)
{
    return !p.sur1.empty() && !p.sur2.empty();
}
}  // namespace CoaPeopleNames

#endif
