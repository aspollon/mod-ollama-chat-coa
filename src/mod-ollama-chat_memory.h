#ifndef MOD_OLLAMA_CHAT_MEMORY_H
#define MOD_OLLAMA_CHAT_MEMORY_H

#include <string>

class Player;

// A real player said something with a friendly creature in his target: it answers (from the model). True when the
// creature took the line, so the bots leave it be. World thread.
bool Npc_TryTalk(Player* player, std::string const& msg);

// A bot answered a real player: the exchange goes into the conversation that is summed up when it ends. World thread.
void Memory_NoteExchange(Player* player, Player* bot, std::string const& said, std::string const& answer);

// What `listener` knows of `about` for a prompt (its own dealings, what is told where it stands), "" when nothing.
std::string Memory_Section(Player* listener, Player* about, std::string const& said);

// Now and then (OllamaChat.Memory.RumorChatter) one thing told of a real player that has reached `listener`, for a
// bot's idle talk; "" most of the time. World thread.
std::string Memory_Rumour(Player* listener);

void AddOllamaMemoryScripts();

#endif
