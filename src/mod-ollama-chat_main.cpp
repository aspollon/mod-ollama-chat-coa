#include "mod-ollama-chat_npcnames.h"
#include "mod-ollama-chat_config.h"
#include "mod-ollama-chat_handler.h"
#include "mod-ollama-chat_random.h"
#include "mod-ollama-chat_events.h"
#include "mod-ollama-chat_command.h"
#include "mod-ollama-chat_expression.h"
#include "mod-ollama-chat_rag.h"
#include "mod-ollama-chat_rp.h"
#include "mod-ollama-chat_memory.h"
#include "mod-ollama-chat_standing.h"
#include "Log.h"

void Addmod_ollama_chat_coaScripts()
{
    LOG_INFO("server.loading", "[Ollama Chat] Registering mod-ollama-chat scripts.");
    new OllamaChatConfigWorldScript();
    new PlayerBotChatHandler();
    new OllamaChatMaintenance();
    new OllamaBotRandomChatter();
    Rp_RegisterGlue();

    LOG_INFO("server.loading", "[Ollama Chat] Registering mod-ollama-chat events.");
    new ChatOnKill();
    new ChatOnLoot();
    new ChatOnDeath();
    new ChatOnQuest();
    new ChatOnLearn();
    new ChatOnDuel();
    new ChatOnLevelUp();
    new ChatOnAchievement();
    new ChatOnGameObjectUse();

    // Guild events. ChatOnGuildMemberChange used to exist but was never
    // registered here, and its hooks were not AzerothCore hooks in any case.
    new ChatOnGuild();
    new ChatOnGuildLogin();

    // Bots react when a player emotes at them.
    new ChatOnEmote();

    new OllamaChatConfigCommand();

    // Roleplay sheets for the AFKRoleplay add-on.
    new OllamaRpChat();

    // The world's memory, rumours, and creatures that talk.
    AddOllamaMemoryScripts();
    AddOllamaStandingScripts();
    AddOllamaNpcNameScripts();
}
