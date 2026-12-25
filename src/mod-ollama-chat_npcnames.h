#ifndef MOD_OLLAMA_CHAT_NPCNAMES_H
#define MOD_OLLAMA_CHAT_NPCNAMES_H

#include <cstdint>
#include <string>

class Creature;
class Player;

// Townsfolk without a name of their own (a Coldridge Mountaineer, a Stormwind City Guard: one kind, many spawns)
// get one per spawn, of their people and sex, the same for good: "Brogan Stonehelm", the kind as title. Their
// memory and standing are then kept per spawn ("s<spawn id>") instead of shared by every one of the kind.
bool Npc_Generic(Creature const* c);
// "Brogan Stonehelm" for a generic one, the creature's own name otherwise
std::string Npc_Name(Creature const* c);
// the world's memory's key: "s<spawn id>" for a generic one, "n<entry>" otherwise
std::string Npc_Key(Creature const* c);
// a spawn's name and kind and where it stands, for the list of acquaintances: "<name>\t<kind>\t<zone>"; "" if unknown
std::string Npc_DescribeSpawn(uint32_t spawnId);
// says `text` aloud under its own name (Creature::Say would show the kind's name)
void Npc_Say(Creature* c, std::string const& text, class Player const* target);

// tells the player's add-on the name of a townsperson they have met ("nm", guid, name, kind); nothing for others
// a kind whose folk carry names of their own (their standing is kept per person, never for the kind)
bool Npc_GenericKind(uint32_t entry);
// the zone a creature with a name of its own lives in (its first spawn); "" when it has none
std::string Npc_ZoneOfEntry(uint32_t entry);

void Npc_SendName(Player* p, Creature const* c);
// the add-on asks about the unit under the mouse: "nm" with its GUID in hex
void Npc_AnswerName(Player* p, std::string const& guidHex);

void AddOllamaNpcNameScripts();

#endif
