#ifndef MOD_OLLAMA_CHAT_STANDING_H
#define MOD_OLLAMA_CHAT_STANDING_H

#include <cstdint>
#include <string>

class Player;

// How each bot and creature stands with a real player, -500 (hostile) to +500 (close friend), and whether it knows
// the player's name. `partner`: "b<bot guid>" or "n<creature entry>", the world's memory's keys. World thread.
int32_t Standing_Of(Player* p, std::string const& partner);
bool Standing_KnowsName(Player* p, std::string const& partner);
// the player has met the partner at all (talked, or took a task from them)
bool Standing_Met(Player* p, std::string const& partner);
void Standing_Add(Player* p, std::string const& partner, std::string const& name, int32_t delta);
// the player told the partner who they are
void Standing_Introduce(Player* p, std::string const& partner, std::string const& name);
// written to the partner: how it feels about the player, and the name rule; "" when the module is off
std::string Standing_PromptLine(Player* p, std::string const& partner);
// a conversation ended; mood -3 .. +3 as the summary rated it
void Standing_Conversation(Player* p, std::string const& partner, std::string const& name, int32_t mood, bool introduced);
// the add-on's list of acquaintances
void Standing_SendList(Player* p);

void AddOllamaStandingScripts();

#endif
