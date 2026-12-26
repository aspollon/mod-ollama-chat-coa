#include "Log.h"
#include "mod-ollama-chat_coa.h"
#include "mod-ollama-chat_lore.h"
#include "mod-ollama-chat_bonds.h"
#include "mod-ollama-chat_standing.h"
#include "mod-ollama-chat_presence.h"
#include "mod-ollama-chat_hygiene.h"
#include "Language.h"
#include "Player.h"
#include "Chat.h"
#include "Channel.h"
#include "PlayerbotAI.h"
#include "PlayerbotMgr.h"
#include "Config.h"
#include "Common.h"
#include "Guild.h"
#include "GuildMgr.h"
#include "ObjectAccessor.h"
#include "World.h"
#include "AiFactory.h"
#include "ChannelMgr.h"
#include <sstream>
#include <vector>
#include <list>
#include "Containers.h"
#include <fmt/core.h>
#include <nlohmann/json.hpp>
#include <thread>
#include <algorithm>
#include <functional>
#include <random>
#include <cctype>
#include <chrono>
#include <ctime>
#include "DatabaseEnv.h"
#include "mod-ollama-chat_handler.h"
#include "mod-ollama-chat_memory.h"
#include "mod-ollama-chat_rp.h"
#include "mod-ollama-chat_api.h"
#include "mod-ollama-chat_personality.h"
#include "mod-ollama-chat_config.h"
#include "mod-ollama-chat-utilities.h"
#include "mod-ollama-chat_rag.h"
#include "mod-ollama-chat_dispatch.h"
#include "mod-ollama-chat_governor.h"
#include "mod-ollama-chat_response.h"
#include "mod-ollama-chat_capability.h"
#include "mod-ollama-chat_expression.h"
#include "mod-ollama-chat_roleplay.h"
#include "mod-ollama-chat_world.h"
#include "mod-ollama-chat_topics.h"
#include "mod-ollama-chat_random.h"
#include <iomanip>
#include "SpellMgr.h"
#include "SpellInfo.h"
#include "SharedDefines.h"
#include "Group.h"
#include "Creature.h"
#include "GameObject.h"
#include "ObjectMgr.h"
#include "QuestDef.h"

// For AzerothCore range checks
#include "GridNotifiersImpl.h"
#include "CellImpl.h"
#include "Map.h"
#include "GridNotifiers.h"

// Forward declarations for internal helper functions.
static bool IsBotEligibleForChatChannelLocal(Player* bot, Player* player,
                                             ChatChannelSourceLocal source, Channel* channel = nullptr, Player* receiver = nullptr);

// Position of botName inside msg as a whole word, or npos. Case-insensitive.
// Hoisted out of ProcessChat because being named is also what makes a message
// direct address, which the governor needs to know.
static size_t OllamaFindBotNameMention(const std::string& msg, const std::string& botName)
{
    // Whole name, a beginning of it, the name in two words or with a typo (Conquest of Azeroth edition).
    return Coa_FindName(msg, botName);
}

// Is this line aimed at this bot in particular, rather than said to the room?
//
// Direct address skips the pacing cooldowns in the governor. Those exist to
// stop ambient chatter running hot; applied to a conversation they make a bot
// answer once and then ignore the next several things said to it, which reads
// as broken rather than as rate limiting.
//
// Four things count:
//   * a whisper -- the bot is the only recipient
//   * being named -- "Uynya, what do you think?"
//   * an open conversation -- this bot already answered this person here, so
//     the next thing they say is a turn in that exchange. Without this a bot
//     answers the opening line and then goes quiet unless it is named again
//     every single message, which is the same bug one step later.
//   * party/raid chat from a person, in a small group the bot belongs to --
//     a five-person party is a conversation, not a crowd. Above
//     DirectAddressGroupSize members it is a crowd again and pacing returns.
static bool OllamaIsDirectAddress(Player* bot, Player* speaker, ChatChannelSourceLocal source,
                                  const std::string& msg, bool senderIsBot,
                                  const std::string& scopeKey)
{
    if (source == SRC_WHISPER_LOCAL)
        return true;

    if (!bot)
        return false;

    if (OllamaFindBotNameMention(msg, bot->GetName()) != std::string::npos)
        return true;

    if (senderIsBot)
        return false;   // only a person's turn obliges an answer

    // Already talking to this person here.
    if (speaker && Governor_InConversation(bot->GetGUID(), speaker->GetGUID(), scopeKey))
        return true;

    if (source != SRC_PARTY_LOCAL && source != SRC_RAID_LOCAL)
        return false;

    if (g_DirectAddressGroupSize == 0)
        return false;

    Group* group = bot->GetGroup();
    if (!group || !speaker || speaker->GetGroup() != group)
        return false;

    return group->GetMembersCount() <= g_DirectAddressGroupSize;
}

namespace
{
    // Unlike Acore::AnyUnitInObjectRangeCheck this keeps dead creatures --
    // a fresh corpse is worth commenting on.
    struct OllamaNearbyCreatureCheck
    {
        OllamaNearbyCreatureCheck(WorldObject const* obj, float range)
            : _obj(obj), _range(range) { }

        bool operator()(Creature* c) const
        {
            return c && _obj->IsWithinDistInMap(c, _range);
        }

        WorldObject const* _obj;
        float              _range;
    };
}

// Helper function to format class name for any player
static std::string FormatPlayerClass(uint8_t classId)
{
    switch (classId)
    {
        case CLASS_WARRIOR:      return "Warrior";
        case CLASS_PALADIN:      return "Paladin";
        case CLASS_HUNTER:       return "Hunter";
        case CLASS_ROGUE:        return "Rogue";
        case CLASS_PRIEST:       return "Priest";
        case CLASS_DEATH_KNIGHT: return "Death Knight";
        case CLASS_SHAMAN:       return "Shaman";
        case CLASS_MAGE:         return "Mage";
        case CLASS_WARLOCK:      return "Warlock";
        case CLASS_DRUID:        return "Druid";
        default:                 return "Unknown";
    }
}

// Helper function to format race name for any player
static std::string FormatPlayerRace(uint8_t raceId)
{
    switch (raceId)
    {
        case RACE_HUMAN:         return "Human";
        case RACE_ORC:           return "Orc";
        case RACE_DWARF:         return "Dwarf";
        case RACE_NIGHTELF:      return "Night Elf";
        case RACE_UNDEAD_PLAYER: return "Undead";
        case RACE_TAUREN:        return "Tauren";
        case RACE_GNOME:         return "Gnome";
        case RACE_TROLL:         return "Troll";
        case RACE_BLOODELF:      return "Blood Elf";
        case RACE_DRAENEI:       return "Draenei";
        default:                 return "Unknown";
    }
}

const char* ChatChannelSourceLocalStr[] =
{
    "Undefined",  // 0
    "Say",        // 1
    "Party",      // 2
    "Raid",       // 3
    "Guild",      // 4
    "Officer",    // 5
    "Yell",       // 6
    "Whisper",    // 7
    "Unknown8",   // 8
    "Unknown9",   // 9
    "Unknown10",  // 10
    "Unknown11",  // 11
    "Unknown12",  // 12
    "Unknown13",  // 13
    "Unknown14",  // 14
    "Unknown15",  // 15
    "Unknown16",  // 16
    "General"     // 17
};

std::string GetConversationEntryKey(uint64_t botGuid, uint64_t playerGuid, const std::string& playerMessage, const std::string& botReply)
{
    // Use a combination that guarantees uniqueness
    return SafeFormat("{}:{}:{}:{}", botGuid, playerGuid, playerMessage, botReply);
}

std::string rtrim(const std::string& s)
{
    const std::string whitespace = " \t\n\r,.!?;:";
    size_t end = s.find_last_not_of(whitespace);
    return (end == std::string::npos) ? "" : s.substr(0, end + 1);
}

ChatChannelSourceLocal GetChannelSourceLocal(uint32_t type)
{
    switch (type)
    {
        case CHAT_MSG_SAY:
            return SRC_SAY_LOCAL;
        case CHAT_MSG_PARTY:
        case CHAT_MSG_PARTY_LEADER:
            return SRC_PARTY_LOCAL;
        case CHAT_MSG_RAID:
        case CHAT_MSG_RAID_LEADER:
        case CHAT_MSG_RAID_WARNING:
            return SRC_RAID_LOCAL;
        case CHAT_MSG_GUILD:
            return SRC_GUILD_LOCAL;
        case CHAT_MSG_OFFICER:
            return SRC_OFFICER_LOCAL;
        case CHAT_MSG_YELL:
            return SRC_YELL_LOCAL;
        case CHAT_MSG_WHISPER:
        case CHAT_MSG_WHISPER_FOREIGN:
        case CHAT_MSG_WHISPER_INFORM:
            return SRC_WHISPER_LOCAL;
        case CHAT_MSG_CHANNEL:
            return SRC_GENERAL_LOCAL;
        default:
            return SRC_UNDEFINED_LOCAL;
    }
}

Channel* GetValidChannel(uint32_t teamId, const std::string& channelName, Player* player)
{
    ChannelMgr* cMgr = ChannelMgr::forTeam(static_cast<TeamId>(teamId));
    Channel* channel = cMgr->GetChannel(channelName, player);
    if (!channel)
    {
        if(g_DebugEnabled)
        {
            LOG_ERROR("module.ollamachat", "[Ollama Chat] Channel '{}' not found for team {}", channelName, teamId);
        }
    }
    return channel;
}

bool PlayerBotChatHandler::OnPlayerCanUseChat(Player* player, uint32_t type, uint32_t lang, std::string& msg)
{
    if (!g_Enable)
        return true;

    ChatChannelSourceLocal sourceLocal = GetChannelSourceLocal(type);
    ProcessChat(player, type, lang, msg, sourceLocal, nullptr, nullptr);
    return true;
}

bool PlayerBotChatHandler::OnPlayerCanUseChat(Player* player, uint32_t type, uint32_t lang, std::string& msg, Group* /*group*/)
{
    if (!g_Enable)
        return true;

    ChatChannelSourceLocal sourceLocal = GetChannelSourceLocal(type);
    ProcessChat(player, type, lang, msg, sourceLocal, nullptr, nullptr);
    return true;
}

bool PlayerBotChatHandler::OnPlayerCanUseChat(Player* player, uint32_t type, uint32_t lang, std::string& msg, Guild* /*guild*/)
{
    if (!g_Enable)
        return true;

    ChatChannelSourceLocal sourceLocal = GetChannelSourceLocal(type);
    ProcessChat(player, type, lang, msg, sourceLocal, nullptr, nullptr);
    return true;
}

bool PlayerBotChatHandler::OnPlayerCanUseChat(Player* player, uint32_t type, uint32_t lang, std::string& msg, Channel* channel)
{
    if (!g_Enable)
        return true;

    ChatChannelSourceLocal sourceLocal = GetChannelSourceLocal(type);
    ProcessChat(player, type, lang, msg, sourceLocal, channel, nullptr);
    return true;
}

bool PlayerBotChatHandler::OnPlayerCanUseChat(Player* player, uint32_t type, uint32_t lang, std::string& msg, Player* receiver)
{
    // Only process if our module is enabled
    if (!g_Enable)
        return true;

    if (type == CHAT_MSG_WHISPER)
    {
        // Check if this is a valid whisper to a bot
        if (!receiver || !player || player == receiver)
            return true;

        // Check if sender is a bot - if so, don't trigger Ollama responses for bot-to-bot whispers
        PlayerbotAI* senderAI = PlayerbotsMgr::instance().GetPlayerbotAI(player);
        if (senderAI && senderAI->IsBotAI())
        {
            return true;
        }

        PlayerbotAI* receiverAI = PlayerbotsMgr::instance().GetPlayerbotAI(receiver);
        if (!receiverAI || !receiverAI->IsBotAI())
            return true;
    }

    if (g_DebugEnabled)
    {
        LOG_INFO("module.ollamachat", "[Ollama Chat] OnPlayerCanUseChat called: player={}, type={}, receiver={}",
            player->GetName(), type, receiver ? receiver->GetName() : "null");
    }

    // Process the chat immediately in OnPlayerCanUseChat to prevent double processing
    ChatChannelSourceLocal sourceLocal = GetChannelSourceLocal(type);
    ProcessChat(player, type, lang, msg, sourceLocal, nullptr, receiver);

    // Return false to prevent the message from being processed again in OnPlayerChat
    return true;
}

void AppendBotConversation(uint64_t botGuid, uint64_t playerGuid, const std::string& playerMessage, const std::string& botReply)
{
    std::lock_guard<std::mutex> lock(g_ConversationHistoryMutex);
    auto& playerHistory = g_BotConversationHistory[botGuid][playerGuid];
    playerHistory.push_back({ playerMessage, botReply, /*persisted*/ false });
    while (playerHistory.size() > g_MaxConversationHistory)
    {
        playerHistory.pop_front();
    }

}

namespace
{
    // A multi-row INSERT is one statement for the database worker instead of
    // one per turn, but it still has to fit inside max_allowed_packet. Flush
    // well short of the 4MB older servers default to.
    constexpr size_t kHistoryInsertMaxBytes = 512 * 1024;
}

void SaveBotConversationHistoryToDB()
{
    // Gathered under the lock, written outside it. Escaping and statement
    // building have no business holding a mutex that reply delivery takes on
    // the world thread.
    struct PendingPair
    {
        uint64_t                                         botGuid;
        uint64_t                                         playerGuid;
        std::vector<std::pair<std::string, std::string>> turns;
    };
    std::vector<PendingPair> pending;

    {
        std::lock_guard<std::mutex> lock(g_ConversationHistoryMutex);

        for (auto& [botGuid, playerMap] : g_BotConversationHistory)
        {
            for (auto& [playerGuid, history] : playerMap)
            {
                PendingPair entry{ botGuid, playerGuid, {} };

                for (BotConversationEntry& turn : history)
                {
                    // The whole point of the flag: this used to re-INSERT
                    // IGNORE every cached turn of every pair on every save,
                    // and let the unique key throw the duplicates away after
                    // MySQL had already done the index probe for each one.
                    if (turn.persisted)
                        continue;

                    entry.turns.emplace_back(turn.playerMessage, turn.botReply);

                    // Marked before the write lands. A dropped row costs one
                    // line of remembered chatter; retrying every turn forever
                    // is the behaviour being removed here.
                    turn.persisted = true;
                }

                if (!entry.turns.empty())
                    pending.push_back(std::move(entry));
            }
        }
    }

    if (pending.empty())
        return;

    // A configured 0 would run the trim below with OFFSET -1.
    const uint32_t keep   = std::max<uint32_t>(g_MaxConversationHistory, 1);
    const uint32_t offset = keep - 1;

    CharacterDatabaseTransaction trans = CharacterDatabase.BeginTransaction();
    uint32_t savedTurns = 0;

    for (const PendingPair& entry : pending)
    {
        std::string values;

        auto flushValues = [&]()
        {
            if (values.empty())
                return;

            trans->Append("INSERT IGNORE INTO mod_ollama_chat_history "
                          "(bot_guid, player_guid, timestamp, player_message, bot_reply) VALUES " + values);
            values.clear();
        };

        for (const auto& [playerMessage, botReply] : entry.turns)
        {
            std::string escPlayerMsg = playerMessage;
            CharacterDatabase.EscapeString(escPlayerMsg);

            std::string escBotReply = botReply;
            CharacterDatabase.EscapeString(escBotReply);

            if (!values.empty())
                values += ',';

            values += SafeFormat("({}, {}, NOW(), '{}', '{}')",
                                 entry.botGuid, entry.playerGuid, escPlayerMsg, escBotReply);
            ++savedTurns;

            if (values.size() >= kHistoryInsertMaxBytes)
                flushValues();
        }

        flushValues();

        // Trim this pair to its newest `keep` rows.
        //
        // This replaces a ROW_NUMBER() window function evaluated over the
        // whole table on every save, whose DELETE then matched rows by
        // (bot_guid, player_guid, timestamp). That tuple has no index, and
        // every row written in one save batch shares the same
        // second-granularity NOW() -- so the delete matched the entire batch,
        // not just the surplus, and quietly wiped whole conversations.
        //
        // Ordering by the auto-increment id is exact and is served end to end
        // by idx_pair_recent (bot_guid, player_guid, id). Only pairs that
        // gained a row are trimmed; the rest of the table is never touched.
        trans->Append(SafeFormat(
            "DELETE FROM mod_ollama_chat_history "
            "WHERE bot_guid = {0} AND player_guid = {1} AND id < ("
                "SELECT keep_id FROM ("
                    "SELECT id AS keep_id FROM mod_ollama_chat_history "
                    "WHERE bot_guid = {0} AND player_guid = {1} "
                    "ORDER BY id DESC LIMIT 1 OFFSET {2}"
                ") AS oldest_kept"
            ")",
            entry.botGuid, entry.playerGuid, offset));
    }

    CharacterDatabase.CommitTransaction(trans);

    if (g_DebugEnabled)
    {
        LOG_INFO("module.ollamachat",
                 "[Ollama Chat] Saved {} new conversation turn(s) across {} bot/player pair(s).",
                 savedTurns, static_cast<uint32_t>(pending.size()));
    }
}

// Drop a bot's persisted history. Called from a worker thread after its
// conversation has been condensed into long-term memories -- without this the
// rows survive, get reloaded on the next startup, and are condensed again.
//
// Worker-safe: Execute() queues, and the statement is a literal plus an
// integer, so no config string is read off the world thread.
void DeleteBotConversationHistoryFromDB(uint64_t botGuid)
{
    CharacterDatabase.Execute(SafeFormat(
        "DELETE FROM mod_ollama_chat_history WHERE bot_guid = {}", botGuid));
}

// Called when a bot sends a message (random chatter or other bot-initiated messages)
// This triggers other bots to potentially reply
void ProcessBotChatMessage(Player* bot, const std::string& msg, ChatChannelSourceLocal sourceLocal, Channel* channel, uint8_t chainDepth)
{
    if (!bot || msg.empty())
        return;

    // Bail before the (not cheap) eligibility validation below when the chain
    // is already spent.
    if (!Governor_ChainDepthAllowed(chainDepth))
        return;

        
    // If channel is nullptr but this is a channel-type message, try to find the channel
    if (!channel && sourceLocal == SRC_GENERAL_LOCAL)
    {
        // Look up the General channel for this bot's faction
        std::string channelName = "General";
        ChannelMgr* cMgr = ChannelMgr::forTeam(bot->GetTeamId());
        if (cMgr)
        {
            channel = cMgr->GetChannel(channelName, bot);
            if (g_DebugEnabled)
            {
                if (channel)
                    LOG_INFO("module.ollamachat", "[Ollama Chat] ProcessBotChatMessage: Found General channel for bot {}", bot->GetName());
                else
                    LOG_ERROR("module.ollamachat", "[Ollama Chat] ProcessBotChatMessage: Could not find General channel for bot {}", bot->GetName());
            }
        }
    }
    
    // Whether other bots may chain a reply to this line. The line itself has
    // already been delivered by this point -- this only gates propagation.
    bool canSendMessage = false;
    switch (sourceLocal)
    {
        case SRC_SAY_LOCAL:
        case SRC_YELL_LOCAL:
            // Distance checks will be applied during eligibility filtering
            canSendMessage = true;
            break;
            
        case SRC_GENERAL_LOCAL:
            // Must have a channel object
            canSendMessage = (channel != nullptr);
            if (!canSendMessage && g_DebugEnabled)
                LOG_ERROR("module.ollamachat", "[Ollama Chat] No bot replies to {} in General - no channel found", bot->GetName());
            break;
            
        case SRC_GUILD_LOCAL:
        case SRC_OFFICER_LOCAL:
            // Must be in a guild with at least one real player online
            if (bot->GetGuildId() != 0)
            {
                Guild* guild = sGuildMgr->GetGuildById(bot->GetGuildId());
                if (guild)
                {
                    OllamaWorldSnapshot world;
                    world.Build();
                    const bool hasRealPlayer = world.GuildHasRealPlayer(bot->GetGuildId());
                    canSendMessage = hasRealPlayer;
                    if (!canSendMessage && g_DebugEnabled)
                        LOG_INFO("module.ollamachat", "[Ollama Chat] No bot replies to {} in Guild - no real players online in guild", bot->GetName());
                }
                else
                {
                    canSendMessage = false;
                    if (g_DebugEnabled)
                        LOG_ERROR("module.ollamachat", "[Ollama Chat] No bot replies to {} in Guild - guild not found", bot->GetName());
                }
            }
            else
            {
                canSendMessage = false;
                if (g_DebugEnabled)
                    LOG_ERROR("module.ollamachat", "[Ollama Chat] No bot replies to {} in Guild - not in a guild", bot->GetName());
            }
            break;
            
        case SRC_PARTY_LOCAL:
        case SRC_RAID_LOCAL:
            // Must be in a group with at least one real player
            if (bot->GetGroup())
            {
                Group* group = bot->GetGroup();
                bool hasRealPlayer = false;
                for (GroupReference* ref = group->GetFirstMember(); ref; ref = ref->next())
                {
                    Player* member = ref->GetSource();
                    if (OllamaIsRealPlayer(member))
                    {
                        hasRealPlayer = true;
                        break;
                    }
                }
                canSendMessage = hasRealPlayer;
                if (!canSendMessage && g_DebugEnabled)
                    LOG_INFO("module.ollamachat", "[Ollama Chat] No bot replies to {} in Party - no real players in group", bot->GetName());
            }
            else
            {
                canSendMessage = false;
                if (g_DebugEnabled)
                    LOG_ERROR("module.ollamachat", "[Ollama Chat] No bot replies to {} in Party - not in a group", bot->GetName());
            }
            break;
            
        case SRC_WHISPER_LOCAL:
            // Whispers are handled separately
            canSendMessage = true;
            break;
            
        default:
            canSendMessage = true;
            break;
    }
    
    if (!canSendMessage)
    {
        if (g_DebugEnabled)
            LOG_INFO("module.ollamachat",
                     "[Ollama Chat] Not propagating {}'s {} line to other bots - no audience.",
                     bot->GetName(), ChatChannelSourceLocalStr[sourceLocal]);
        return;
    }
        
    // Convert ChatChannelSourceLocal back to chat type for ProcessChat
    uint32_t type = 0;
    switch (sourceLocal)
    {
        case SRC_SAY_LOCAL: type = CHAT_MSG_SAY; break;
        case SRC_YELL_LOCAL: type = CHAT_MSG_YELL; break;
        case SRC_PARTY_LOCAL: type = CHAT_MSG_PARTY; break;
        case SRC_RAID_LOCAL: type = CHAT_MSG_RAID; break;
        case SRC_GUILD_LOCAL: type = CHAT_MSG_GUILD; break;
        case SRC_OFFICER_LOCAL: type = CHAT_MSG_OFFICER; break;
        case SRC_WHISPER_LOCAL: type = CHAT_MSG_WHISPER; break;
        case SRC_GENERAL_LOCAL: type = CHAT_MSG_CHANNEL; break;
        default: type = CHAT_MSG_SAY; break;
    }
    
    std::string mutableMsg = msg; // ProcessChat takes non-const reference
    uint32_t lang = bot->GetTeamId() == TEAM_ALLIANCE ? LANG_COMMON : LANG_ORCISH;
    
    // Call the main ProcessChat function with bot as sender
    PlayerBotChatHandler::ProcessChat(bot, type, lang, mutableMsg, sourceLocal, channel, nullptr, chainDepth);
}

std::string GetBotHistoryPrompt(uint64_t botGuid, uint64_t playerGuid, std::string playerMessage, bool withFooter)
{
    if(!g_EnableChatHistory)
    {
        return "";
    }
    
    std::lock_guard<std::mutex> lock(g_ConversationHistoryMutex);

    std::string result;
    const auto botIt = g_BotConversationHistory.find(botGuid);
    if (botIt == g_BotConversationHistory.end())
        return result;
    const auto playerIt = botIt->second.find(playerGuid);
    if (playerIt == botIt->second.end())
        return result;

    Player* player = ObjectAccessor::FindPlayer(ObjectGuid(playerGuid));
    std::string playerName = player ? player->GetName() : "The player";

    result += SafeFormat(g_ChatHistoryHeaderTemplate, fmt::arg("player_name", playerName));
    if (!result.empty() && result.back() != '\n')
        result += '\n';

    // Config templates write a line break as "\n"; make it a real one so the
    // model reads a dialogue and not a row of backslashes.
    auto unescape = [](std::string& text)
    {
        for (size_t p; (p = text.find("\\n")) != std::string::npos; )
            text.replace(p, 2, "\n");
    };

    for (const auto& entry : playerIt->second) {
        std::string line = SafeFormat(g_ChatHistoryLineTemplate,
            fmt::arg("player_name", playerName),
            fmt::arg("player_message", entry.playerMessage),
            fmt::arg("bot_reply", entry.botReply)
        );
        unescape(line);
        result += line;
        if (!result.empty() && result.back() != '\n')
            result += '\n';
    }

    if (withFooter)
    {
        std::string footer = SafeFormat(g_ChatHistoryFooterTemplate,
            fmt::arg("player_name", playerName),
            fmt::arg("player_message", playerMessage)
        );
        unescape(footer);
        result += footer;
    }

    return result;
}

// --- Helper: Spells ---
std::string ChatHandler_GetBotSpellInfo(Player* bot)
{
    // Map to store highest rank of each spell: spell name -> (spellId, rank, costText)
    std::map<std::string, std::tuple<uint32, uint32, std::string>> uniqueSpells;
    
    for (const auto& spellPair : bot->GetSpellMap())
    {
        uint32 spellId = spellPair.first;
        const SpellInfo* spellInfo = sSpellMgr->GetSpellInfo(spellId);
        if (!spellInfo || spellInfo->Attributes & SPELL_ATTR0_PASSIVE)
            continue;
        if (spellInfo->SpellFamilyName == SPELLFAMILY_GENERIC)
            continue;
        if (bot->HasSpellCooldown(spellId))
            continue;
        
        const char* name = spellInfo->SpellName[0];
        if (!name || !*name)
            continue;
        
        std::string costText;
        if (spellInfo->ManaCost || spellInfo->ManaCostPercentage)
        {
            switch (spellInfo->PowerType)
            {
                case POWER_MANA: costText = std::to_string(spellInfo->ManaCost) + " mana"; break;
                case POWER_RAGE: costText = std::to_string(spellInfo->ManaCost) + " rage"; break;
                case POWER_FOCUS: costText = std::to_string(spellInfo->ManaCost) + " focus"; break;
                case POWER_ENERGY: costText = std::to_string(spellInfo->ManaCost) + " energy"; break;
                case POWER_RUNIC_POWER: costText = std::to_string(spellInfo->ManaCost) + " runic power"; break;
                default: costText = std::to_string(spellInfo->ManaCost) + " unknown resource"; break;
            }
        }
        else
        {
            costText = "no cost";
        }
        
        // Get base spell name (without rank)
        std::string spellName = name;
        uint32 rank = spellInfo->GetRank();
        
        // Check if we already have this spell, and if so, only keep the highest rank
        auto it = uniqueSpells.find(spellName);
        if (it == uniqueSpells.end())
        {
            // First time seeing this spell
            uniqueSpells[spellName] = std::make_tuple(spellId, rank, costText);
        }
        else
        {
            // We've seen this spell before, check if this is a higher rank
            uint32 existingRank = std::get<1>(it->second);
            if (rank > existingRank)
            {
                // Replace with higher rank
                uniqueSpells[spellName] = std::make_tuple(spellId, rank, costText);
            }
        }
    }
    
    // Cap the list. Dumping every off-cooldown spell a level 80 bot knows put
    // dozens of lines of the most concrete, most quotable text into the prompt
    // -- which is precisely why bots ended up reciting their spellbook instead
    // of talking about the world around them.
    if (g_SnapshotMaxSpells == 0)
        return "";

    std::vector<std::string> picked;
    picked.reserve(uniqueSpells.size());

    for (const auto& [spellName, spellData] : uniqueSpells)
    {
        const uint32 rank = std::get<1>(spellData);
        const std::string& costText = std::get<2>(spellData);

        std::string line = spellName;
        if (rank > 0)
            line += " (Rank " + std::to_string(rank) + ")";
        line += " - " + costText;

        picked.push_back(std::move(line));
    }

    // Shuffle so a bot that does mention a spell is not always mentioning the
    // alphabetically-first one it knows.
    if (picked.size() > g_SnapshotMaxSpells)
    {
        Acore::Containers::RandomShuffle(picked);
        picked.resize(g_SnapshotMaxSpells);
    }

    std::ostringstream spellSummary;
    for (const std::string& line : picked)
        spellSummary << line << "\n";

    return spellSummary.str();
}

// --- Helper: Group info ---
std::vector<std::string> ChatHandler_GetGroupStatus(Player* bot)
{
    std::vector<std::string> info;
    if (!bot || !bot->GetGroup()) return info;
    Group* group = bot->GetGroup();
    for (GroupReference* ref = group->GetFirstMember(); ref; ref = ref->next())
    {
        Player* member = ref->GetSource();
        if (!member || !member->GetMap()) continue;
        if(bot == member) continue;
        float dist = bot->GetDistance(member);
        std::string beingAttacked = "";
        if (Unit* attacker = member->GetVictim())
        {
            beingAttacked = " [Under Attack by " + attacker->GetName() +
                            ", Level: " + std::to_string(attacker->GetLevel()) + ", HP: " + std::to_string(attacker->GetHealth()) +
                            "/" + std::to_string(attacker->GetMaxHealth()) + ")]";
        }
        std::string className = FormatPlayerClass(member->getClass());
        std::string raceName = FormatPlayerRace(member->getRace());
        info.push_back(
            member->GetName() +
            " (Level: " + std::to_string(member->GetLevel()) +
            ", Class: " + className +
            ", Race: " + raceName +
            ", HP: " + std::to_string(member->GetHealth()) + "/" + std::to_string(member->GetMaxHealth()) +
            ", Dist: " + std::to_string(dist) + ")" + beingAttacked
        );

    }
    return info;
}

// --- Helper: Visible players ---
std::vector<std::string> ChatHandler_GetVisiblePlayers(Player* bot, float radius = 40.0f)
{
    std::vector<std::string> players;
    if (!bot || !bot->GetMap())
        return players;

    // Grid search rather than a walk of every online character on the realm.
    std::list<Player*> found;
    Acore::AnyPlayerInObjectRangeCheck check(bot, radius, false, true);
    Acore::PlayerListSearcher<Acore::AnyPlayerInObjectRangeCheck> searcher(bot, found, check);
    Cell::VisitObjects(bot, searcher, radius);

    std::vector<std::pair<float, std::string>> scored;
    for (Player* player : found)
    {
        if (!player || player == bot || !player->IsInWorld())
            continue;
        if (!bot->IsWithinLOSInMap(player))
            continue;

        const float dist = bot->GetDistance(player);
        scored.emplace_back(dist, SafeFormat(
            "Player: {} (Level {}, {} {}, {}, {:.0f} yards)",
            player->GetName(), player->GetLevel(),
            FormatPlayerRace(player->getRace()), FormatPlayerClass(player->getClass()),
            player->GetTeamId() == TEAM_ALLIANCE ? "Alliance" : "Horde", dist));
    }

    std::sort(scored.begin(), scored.end(),
              [](auto const& a, auto const& b) { return a.first < b.first; });

    uint32_t taken = 0;
    for (auto const& entry : scored)
    {
        if (g_SnapshotMaxPlayers > 0 && taken >= g_SnapshotMaxPlayers)
            break;
        players.push_back(entry.second);
        ++taken;
    }

    return players;
}

// --- Helper: Visible locations/objects (creatures and gameobjects) ---
std::vector<std::string> ChatHandler_GetVisibleLocations(Player* bot, float radius = 40.0f)
{
    std::vector<std::string> visible;
    if (!bot || !bot->GetMap())
        return visible;

    // Grid search, not a walk of every spawn on the map. The old version
    // iterated Map::GetCreatureBySpawnIdStore() -- tens of thousands of
    // entries in Northrend -- with a LOS raycast per candidate, on the map
    // thread, for every prompt built.
    std::list<Creature*> creatures;
    OllamaNearbyCreatureCheck creatureCheck(bot, radius);
    Acore::CreatureListSearcher<OllamaNearbyCreatureCheck> creatureSearcher(bot, creatures, creatureCheck);
    Cell::VisitObjects(bot, creatureSearcher, radius);

    std::vector<std::pair<float, std::string>> scored;
    scored.reserve(creatures.size());

    for (Creature* c : creatures)
    {
        if (!c || c->IsPet() || c->IsTotem())
            continue;
        if (!bot->IsWithinLOSInMap(c))
            continue;

        std::string type;
        if (c->isDead())              type = "DEAD";
        else if (c->IsHostileTo(bot)) type = "ENEMY";
        else if (c->IsFriendlyTo(bot))type = "FRIENDLY";
        else                          type = "NEUTRAL";

        const float dist = bot->GetDistance(c);
        scored.emplace_back(dist, SafeFormat("{}: {} (Level {}, HP {}/{}, {:.0f} yards)",
                                             type, c->GetName(), c->GetLevel(),
                                             c->GetHealth(), c->GetMaxHealth(), dist));
    }

    std::sort(scored.begin(), scored.end(),
              [](auto const& a, auto const& b) { return a.first < b.first; });

    uint32_t taken = 0;
    for (auto const& entry : scored)
    {
        if (g_SnapshotMaxCreatures > 0 && taken >= g_SnapshotMaxCreatures)
            break;
        visible.push_back(entry.second);
        ++taken;
    }

    std::list<GameObject*> objects;
    Acore::GameObjectInRangeCheck goCheck(bot->GetPositionX(), bot->GetPositionY(),
                                          bot->GetPositionZ(), radius);
    Acore::GameObjectListSearcher<Acore::GameObjectInRangeCheck> goSearcher(bot, objects, goCheck);
    Cell::VisitObjects(bot, goSearcher, radius);

    std::vector<std::pair<float, std::string>> goScored;
    for (GameObject* go : objects)
    {
        if (!go || go->GetName().empty())
            continue;
        if (!bot->IsWithinLOSInMap(go))
            continue;

        const float dist = bot->GetDistance(go);
        goScored.emplace_back(dist, SafeFormat("{} ({:.0f} yards)", go->GetName(), dist));
    }

    std::sort(goScored.begin(), goScored.end(),
              [](auto const& a, auto const& b) { return a.first < b.first; });

    taken = 0;
    for (auto const& entry : goScored)
    {
        if (g_SnapshotMaxObjects > 0 && taken >= g_SnapshotMaxObjects)
            break;
        visible.push_back(entry.second);
        ++taken;
    }

    return visible;
}

// --- Helper: Combat summary ---
std::string ChatHandler_GetCombatSummary(Player* bot)
{
    std::ostringstream oss;
    bool inCombat = bot->IsInCombat();
    Unit* victim = bot->GetVictim();

    // Class-specific resource reporting
    auto classId = bot->getClass();

    auto printResource = [&](std::ostringstream& oss) {
        switch (classId)
        {
            case CLASS_WARRIOR:
                oss << ", Rage: " << bot->GetPower(POWER_RAGE) << "/" << bot->GetMaxPower(POWER_RAGE);
                break;
            case CLASS_ROGUE:
                oss << ", Energy: " << bot->GetPower(POWER_ENERGY) << "/" << bot->GetMaxPower(POWER_ENERGY);
                break;
            case CLASS_DEATH_KNIGHT:
                oss << ", Runic Power: " << bot->GetPower(POWER_RUNIC_POWER) << "/" << bot->GetMaxPower(POWER_RUNIC_POWER);
                break;
            case CLASS_HUNTER:
                oss << ", Focus: " << bot->GetPower(POWER_FOCUS) << "/" << bot->GetMaxPower(POWER_FOCUS);
                break;
            default: // Mana classes
                if (bot->GetMaxPower(POWER_MANA) > 0)
                    oss << ", Mana: " << bot->GetPower(POWER_MANA) << "/" << bot->GetMaxPower(POWER_MANA);
                break;
        }
    };

    if (inCombat)
    {
        oss << "IN COMBAT: ";
        if (victim)
        {
            oss << "Target: " << victim->GetName()
                << ", Level: " << victim->GetLevel()
                << ", HP: " << victim->GetHealth() << "/" << victim->GetMaxHealth();
        }
        else
        {
            oss << "No current target";
        }
        oss << ". ";
        printResource(oss);
    }
    else
    {
        oss << "NOT IN COMBAT. ";
        printResource(oss);
    }
    return oss.str();
}


std::string GenerateBotGameStateSnapshot(Player* bot)
{
    // Prepare each section
    std::string combat = ChatHandler_GetCombatSummary(bot);

    std::string group;
    std::vector<std::string> groupInfo = ChatHandler_GetGroupStatus(bot);
    if (!groupInfo.empty()) {
        group += "Group members:\n";
        for (const auto& entry : groupInfo) group += " - " + entry + "\n";
    }

    std::string spells = g_SnapshotIncludeSpells ? ChatHandler_GetBotSpellInfo(bot) : std::string();

    std::string quests;
    for (auto const& [questId, qsd] : bot->getQuestStatusMap())
    {
        // look up the template
        Quest const* quest = sObjectMgr->GetQuestTemplate(questId);
        if (!quest)
            continue;

        // get the English title as a fallback
        std::string title = quest->GetTitle();

        // then, if we have a locale record, overwrite it
        if (auto const* locale = sObjectMgr->GetQuestLocale(questId))
        {
            int locIdx = bot->GetSession()->GetSessionDbLocaleIndex();
            if (locIdx >= 0)
                ObjectMgr::GetLocaleString(locale->Title, locIdx, title);
        }

        // Convert quest status to readable string
        std::string statusText;
        switch (qsd.Status)
        {
            case QUEST_STATUS_NONE:       statusText = "not started"; break;
            case QUEST_STATUS_COMPLETE:   statusText = "complete (ready to turn in)"; break;
            case QUEST_STATUS_INCOMPLETE: statusText = "in progress"; break;
            case QUEST_STATUS_FAILED:     statusText = "failed"; break;
            case QUEST_STATUS_REWARDED:   statusText = "completed and rewarded"; break;
            default:                      statusText = "unknown"; break;
        }

        quests += "Quest \"" + title + "\" is " + statusText + "\n";
    }

    std::string los;
    std::vector<std::string> losLocs = ChatHandler_GetVisibleLocations(bot);
    if (!losLocs.empty()) {
        for (const auto& entry : losLocs) los += " - " + entry + "\n";
    }

    std::string players;
    std::vector<std::string> nearbyPlayers = ChatHandler_GetVisiblePlayers(bot);
    if (!nearbyPlayers.empty()) {
        for (const auto& entry : nearbyPlayers) players += " - " + entry + "\n";
    }

    // Use template
    return SafeFormat(
        g_ChatBotSnapshotTemplate,
        fmt::arg("combat", combat),
        fmt::arg("group", group),
        fmt::arg("spells", spells),
        fmt::arg("quests", quests),
        fmt::arg("los", los),
        fmt::arg("players", players)
    );
}

// A character named in a message ("hey Klaus, what's up", "Klaus?"), other than the sender: any word of the message
// that is the name of someone online. Names are capitalised the way the game stores them. nullptr when nobody is named.
static Player* OllamaFindNamedOther(const std::string& message, Player* sender)
{
    if (!sender)
        return nullptr;

    // Exactly as the game stores it, anywhere in the world.
    std::string word;
    auto check = [&](std::string const& w) -> Player*
    {
        if (w.size() < 2 || w.size() > 12)
            return nullptr;
        std::string name = w;
        for (char& c : name)
            c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
        name[0] = static_cast<char>(std::toupper(static_cast<unsigned char>(name[0])));
        Player* p = ObjectAccessor::FindPlayerByName(name);
        return p && p != sender ? p : nullptr;
    };
    for (char ch : message)
    {
        if (std::isalpha(static_cast<unsigned char>(ch)) || (static_cast<unsigned char>(ch) & 0x80))
            word += ch;
        else
        {
            if (Player* p = check(word))
                return p;
            word.clear();
        }
    }
    if (Player* p = check(word))
        return p;

    // The way people type names ("klaus", "klaus dieter"), among the people in sight.
    if (!sender->IsInWorld())
        return nullptr;
    std::list<Player*> around;
    Acore::AnyPlayerInObjectRangeCheck inRange(sender, 100.0f, false, true);
    Acore::PlayerListSearcher<Acore::AnyPlayerInObjectRangeCheck> searcher(sender, around, inRange);
    Cell::VisitObjects(sender, searcher, 100.0f);
    for (Player* p : around)
        if (p && p != sender && Coa_FindName(message, p->GetName()) != std::string::npos)
            return p;
    return nullptr;
}

// The bot a person is speaking to without naming it: the one they have targeted, else the one they are in a
// conversation with (it answered them last, or they turned to it, within ConversationWindowSeconds). Only for a
// person's own lines; whispers have their own path.
static Player* OllamaFindFocusBot(Player* player, const std::vector<Player*>& candidates,
                                  ChatChannelSourceLocal source, bool senderIsBot)
{
    if (!player || senderIsBot || source == SRC_WHISPER_LOCAL)
        return nullptr;

    auto usable = [&](Player* bot) -> bool
    {
        if (!bot || (g_DisableRepliesInCombat && bot->IsInCombat()))
            return false;
        if ((source == SRC_SAY_LOCAL || source == SRC_YELL_LOCAL) && Roleplay_IsLanguageBarrier(player, bot))
            return false;
        return true;
    };

    const ObjectGuid target = player->GetTarget();
    if (target)
        for (Player* bot : candidates)
            if (bot && bot->GetGUID() == target && usable(bot))
                return bot;

    const ObjectGuid partner = Governor_GetPartner(player->GetGUID());
    if (partner)
        for (Player* bot : candidates)
            if (bot && bot->GetGUID() == partner && usable(bot))
                return bot;

    return nullptr;
}

static void SubmitBotReply(Player* bot, Player* player, ChatChannelSourceLocal sourceLocal, std::string const& channelName,
                           uint32_t channelId, uint8_t chainDepth, std::string const& scopeKey, std::string const& msg,
                           bool senderIsBot, bool directAddress);

void PlayerBotChatHandler::ProcessChat(Player* player, uint32_t /*type*/, uint32_t lang, std::string& msg, ChatChannelSourceLocal sourceLocal, Channel* channel, Player* receiver, uint8_t chainDepth)
{
    if (player == nullptr) {
        LOG_ERROR("module.ollamachat", "[Ollama Chat] ProcessChat: player is null");
        return;
    }
    if (msg.empty()) {
        return;
    }
    if (lang == LANG_ADDON) return;
    std::string chanName = (channel != nullptr) ? channel->GetName() : "Unknown";
    uint32_t channelId = (channel != nullptr) ? channel->GetChannelId() : 0;
    std::string receiverName = (receiver != nullptr) ? receiver->GetName() : "None";
    if(g_DebugEnabled)
    {
        LOG_INFO("server.loading",
                "[Ollama Chat] Player {} sent msg: '{}' | Source: {} | Channel Name: {} | Channel ID: {} | Receiver: {}",
                player->GetName(), msg, (int)sourceLocal, chanName, channelId, receiverName);
    }


    auto startsWithWord = [](const std::string& text, const std::string& word) {
        if (text.size() < word.size()) return false;
        if (text.compare(0, word.size(), word) != 0) return false;
        // If exact length match or next char is whitespace/punctuation, it's a word
        return text.size() == word.size() || !std::isalnum((unsigned char)text[word.size()]);
    };

    std::string trimmedMsg = rtrim(msg);
    for (const std::string& blacklist : g_BlacklistCommands)
    {
        if (startsWithWord(trimmedMsg, blacklist))
        {
            if (g_DebugEnabled)
                LOG_INFO("server.loading",
                         "[Ollama Chat] Message starts with '{}' (blacklisted). Skipping bot responses.",
                         blacklist);
            return;
        }
    }
    
    // Check if this channel type is disabled
    if (sourceLocal == SRC_GENERAL_LOCAL && g_DisableForCustomChannels)
    {
        if (g_DebugEnabled)
        {
            LOG_INFO("module.ollamachat", "[Ollama Chat] Custom channels are disabled, skipping");
        }
        return;
    }
    
    if ((sourceLocal == SRC_SAY_LOCAL || sourceLocal == SRC_YELL_LOCAL) && g_DisableForSayYell)
    {
        if (g_DebugEnabled)
        {
            LOG_INFO("module.ollamachat", "[Ollama Chat] Say/Yell channels are disabled, skipping");
        }
        return;
    }
    
    if ((sourceLocal == SRC_GUILD_LOCAL || sourceLocal == SRC_OFFICER_LOCAL) && g_DisableForGuild)
    {
        if (g_DebugEnabled)
        {
            LOG_INFO("module.ollamachat", "[Ollama Chat] Guild channels are disabled, skipping");
        }
        return;
    }
    
    if ((sourceLocal == SRC_PARTY_LOCAL || sourceLocal == SRC_RAID_LOCAL) && g_DisableForParty)
    {
        if (g_DebugEnabled)
        {
            LOG_INFO("module.ollamachat", "[Ollama Chat] Party/Raid channels are disabled, skipping");
        }
        return;
    }
             
    PlayerbotAI* senderAI = PlayerbotsMgr::instance().GetPlayerbotAI(player);
    bool senderIsBot = (senderAI && senderAI->IsBotAI());

    // A friendly creature in the player's target takes a said line itself; the bots leave it be.
    if (!senderIsBot && (sourceLocal == SRC_SAY_LOCAL || sourceLocal == SRC_YELL_LOCAL) && Npc_TryTalk(player, msg))
        return;

    // A goodbye ends the conversation once the bot has answered it; until then the bot stays (Conquest of Azeroth).
    if (!senderIsBot)
        Presence_NoteMessage(player, msg);

    // --- conversation governor -------------------------------------------
    // One key per conversation space so cooldowns, rate limits and repetition
    // history are tracked per channel rather than globally.
    //
    // Party and raid chat keys on the group, not the zone. Keying it on the
    // zone made two unrelated parties standing in Elwynn share one cooldown,
    // one rate limit and one repetition history -- and made a party reset all
    // three every time it walked over a zone border.
    uint32_t scopeGroupOrZone = player->GetZoneId();
    if (sourceLocal == SRC_PARTY_LOCAL || sourceLocal == SRC_RAID_LOCAL)
    {
        if (Group* senderGroup = player->GetGroup())
            scopeGroupOrZone = senderGroup->GetGUID().GetCounter();
    }

    const std::string scopeKey = Governor_MakeScopeKey(
        ChatChannelSourceLocalStr[sourceLocal],
        channel ? channel->GetChannelId() : 0,
        channel ? channel->GetName() : std::string(),
        (sourceLocal == SRC_GUILD_LOCAL || sourceLocal == SRC_OFFICER_LOCAL)
            ? player->GetGuildId() : 0,
        scopeGroupOrZone);

    if (!senderIsBot)
    {
        // A real player spoke here. This timestamp is what lets bots keep
        // talking to each other for a while afterwards.
        Governor_NoteHumanMessage(scopeKey);
    }
    else
    {
        // Bot-to-bot. Two brakes: an absolute depth ceiling, and the audience
        // rule -- bots do not hold conversations with nobody listening.
        if (!Governor_ChainDepthAllowed(chainDepth))
        {
            if (g_DebugEnabled)
                LOG_INFO("module.ollamachat",
                         "[Ollama Chat] Chain depth {} reached the limit; not continuing.",
                         chainDepth);
            return;
        }

        if (!Governor_HasRecentHuman(scopeKey))
        {
            if (g_DebugEnabled)
                LOG_INFO("module.ollamachat",
                         "[Ollama Chat] No real player has spoken in {} recently; "
                         "bots will not talk among themselves here.", scopeKey);
            return;
        }
    }
    
    // One pass over the online players, reused by every eligibility test
    // below. These questions used to be answered by a fresh full walk per
    // candidate bot, inside a loop that was itself over every online player.
    OllamaWorldSnapshot world;
    world.Build();

    std::vector<Player*> eligibleBots;
    
    // Handle different chat sources differently
    if (sourceLocal == SRC_WHISPER_LOCAL && receiver != nullptr)
    {
        // Check if whisper replies are disabled
        if (!g_EnableWhisperReplies)
        {
            if(g_DebugEnabled)
            {
                LOG_INFO("module.ollamachat", "[Ollama Chat] Whisper replies are disabled, skipping");
            }
            return;
        }
        
        if(g_DebugEnabled)
        {
            LOG_INFO("module.ollamachat", "[Ollama Chat] Processing whisper from {} to {}", 
                    player->GetName(), receiver->GetName());
        }
        
        // Skip bot-to-bot whispers to prevent Ollama responses
        if (senderIsBot)
        {
            return;
        }
        
        // For whispers, only the receiver bot can respond (if it's a bot)
        PlayerbotAI* receiverAI = PlayerbotsMgr::instance().GetPlayerbotAI(receiver);
        if (receiverAI && receiverAI->IsBotAI())
        {
            eligibleBots.push_back(receiver);
            if(g_DebugEnabled)
            {
                LOG_INFO("module.ollamachat", "[Ollama Chat] Found eligible bot {} for whisper", receiver->GetName());
            }
        }
        else if(g_DebugEnabled)
        {
            LOG_INFO("module.ollamachat", "[Ollama Chat] Whisper target {} is not a bot or has no AI", receiver->GetName());
        }
    }
    else if (channel != nullptr)
    {
        // For channel chat, find all bots that are in the same channel instance
        if(g_DebugEnabled)
        {
            LOG_INFO("module.ollamachat", "[Ollama Chat] Processing channel message in '{}' (ID: {})", 
                    channel->GetName(), channel->GetChannelId());
        }
        
        // Verify the original channel is valid before proceeding
        if (!channel)
        {
            if(g_DebugEnabled)
            {
                LOG_ERROR("module.ollamachat", "[Ollama Chat] Channel is null, cannot process channel message");
            }
            return;
        }
        
        auto const& allPlayers = ObjectAccessor::GetPlayers();

        // Hoisted out of the per-candidate loop below. This used to be a full
        // GetPlayers() walk nested inside a GetPlayers() walk -- quadratic in
        // online characters, on every single channel message.
        bool hasRealPlayerInChannel = false;
        for (auto const& playerItr : allPlayers)
        {
            Player* candidateReal = playerItr.second;
            if (!candidateReal || !OllamaIsOnChannel(channel, candidateReal->GetGUID()))
                continue;

            if (OllamaIsRealPlayer(candidateReal))
            {
                hasRealPlayerInChannel = true;
                break;
            }
        }

        if (!hasRealPlayerInChannel)
        {
            if (g_DebugEnabled)
                LOG_INFO("module.ollamachat",
                         "[Ollama Chat] No real players in channel '{}'; skipping.",
                         channel->GetName());
            return;
        }

        for (auto const& itr : allPlayers)
        {
            Player* candidate = itr.second;
            if (!candidate || candidate == player)
                continue;
                
            // Skip non-bots early
            PlayerbotAI* candidateAI = PlayerbotsMgr::instance().GetPlayerbotAI(candidate);
            if (!candidateAI || !candidateAI->IsBotAI())
                continue;
            
            // Classify by channel id, not by localized name substrings. The
            // old test looked for "General -" / "Trade -" / "LocalDefense -"
            // in the channel name, which only works on an English realm, and
            // GuildRecruitment was not handled at all -- which is why replies
            // went missing in the city channels.
            const uint32 chanId = channel->GetChannelId();

            // Zone-scoped: one instance per zone/city.
            const bool isZoneChannel = (chanId == uint32(ChatChannelId::GENERAL) ||
                                        chanId == uint32(ChatChannelId::TRADE) ||
                                        chanId == uint32(ChatChannelId::LOCAL_DEFENSE) ||
                                        chanId == uint32(ChatChannelId::GUILD_RECRUITMENT));

            // Realm-wide.
            const bool isGlobalChannel = (chanId == uint32(ChatChannelId::WORLD_DEFENSE) ||
                                          chanId == uint32(ChatChannelId::LOOKING_FOR_GROUP));

            if (isZoneChannel && candidate->GetZoneId() != player->GetZoneId())
                continue;   // wrong zone for a zone-scoped channel

            // A custom (unnumbered) channel has id 0 and no zone semantics;
            // membership alone decides, which is checked below.
            
            // CHANNEL MEMBERSHIP CHECK: Bot must actually be in the channel
            if (!OllamaIsOnChannel(channel, candidate->GetGUID()))
            {
                if(g_DebugEnabled)
                {
                    //LOG_INFO("module.ollamachat", "[Ollama Chat] Bot {} not in channel '{}', skipping", candidate->GetName(), channel->GetName());
                }
                continue;
            }
            
            // FACTION CHECK: For non-global channels, ensure same faction
            if (candidate->GetTeamId() != player->GetTeamId())
            {
                if (!isGlobalChannel)
                {
                    if(g_DebugEnabled)
                    {
                        //LOG_ERROR("module.ollamachat", "[Ollama Chat] Bot {} FAILED faction check - Bot: {}, Player: {}, Channel: '{}'", candidate->GetName(), (int)candidate->GetTeamId(), (int)player->GetTeamId(), channel->GetName());
                    }
                    continue; // SKIP this bot - wrong faction
                }
            }
            
            if (!hasRealPlayerInChannel)
            {
                if(g_DebugEnabled)
                {
                    //LOG_INFO("module.ollamachat", "[Ollama Chat] Bot {} skipped - no real players in channel '{}'", candidate->GetName(), channel->GetName());
                }
                continue;
            }
            
            // ONLY add bots that passed ALL verifications
            eligibleBots.push_back(candidate);
            if(g_DebugEnabled)
            {
                // LOG_INFO("module.ollamachat", "[Ollama Chat] VERIFIED eligible bot {} in channel '{}' - Distance: {:.2f}, Zone match: {}", candidate->GetName(), channel->GetName(), candidate->GetDistance(player), (candidate->GetZoneId() == player->GetZoneId()));
            }
        }
        
        if(g_DebugEnabled)
        {
            LOG_INFO("module.ollamachat", "[Ollama Chat] Found {} bots in channel instance '{}'", 
                    eligibleBots.size(), channel->GetName());
        }
    }
    else
    {
        // For other chat types (say, yell, guild, party, etc.), use all players and filter by eligibility
        auto const& allPlayers = ObjectAccessor::GetPlayers();
        for (auto const& itr : allPlayers)
        {
            Player* candidate = itr.second;
            if (candidate->IsInWorld() && candidate != player)
            {
                PlayerbotAI* candidateAI = PlayerbotsMgr::instance().GetPlayerbotAI(candidate);
                if (candidateAI && candidateAI->IsBotAI())
                {
                    // For Guild/Party, verify there's a real player in that guild/party
                    if (sourceLocal == SRC_GUILD_LOCAL || sourceLocal == SRC_OFFICER_LOCAL)
                    {
                        if (candidate->GetGuildId() != 0 &&
                            !world.GuildHasRealPlayer(candidate->GetGuildId()))
                        {
                            continue;   // no real players in that guild
                        }
                    }
                    else if (sourceLocal == SRC_PARTY_LOCAL || sourceLocal == SRC_RAID_LOCAL)
                    {
                        Group* group = candidate->GetGroup();
                        if (group)
                        {
                            // Check if any real player is in this group
                            bool hasRealPlayerInGroup = false;
                            for (GroupReference* ref = group->GetFirstMember(); ref; ref = ref->next())
                            {
                                if (OllamaIsRealPlayer(ref->GetSource()))
                                {
                                    hasRealPlayerInGroup = true;
                                    break;
                                }
                            }
                            if (!hasRealPlayerInGroup)
                                continue; // Skip bot - no real players in group
                        }
                    }
                    else if (sourceLocal == SRC_SAY_LOCAL || sourceLocal == SRC_YELL_LOCAL)
                    {
                        // Require a real player within hearing distance.
                        const float threshold =
                            (sourceLocal == SRC_SAY_LOCAL) ? g_SayDistance : g_YellDistance;

                        if (!world.RealPlayerWithin(candidate, threshold))
                            continue;   // nobody can hear it
                    }
                    
                    eligibleBots.push_back(candidate);
                }
            }
        }
    }
    
    std::vector<Player*> candidateBots;
    int notEligibleCount = 0;
    for (Player* bot : eligibleBots)
    {
        if (!bot)
        {
            continue;
        }
        
        // For channel messages, bots in eligibleBots have already passed STRICT channel checks
        // Only run additional eligibility checks for non-channel sources
        // EXCEPTION: If channel is nullptr but sourceLocal is a channel type (like GENERAL), 
        // treat it as a channel message (happens with bot-initiated messages)
        bool isChannelSource = (sourceLocal == SRC_GENERAL_LOCAL);
        
        if (channel != nullptr || isChannelSource)
        {
            // Channel bots have already been verified to be in EXACT same channel instance
            // OR this is a channel-type source (General) even without channel object
            candidateBots.push_back(bot);
        }
        else
        {
            // For non-channel sources (Say/Yell/Guild/Party/Whisper), run the full eligibility check
            if (IsBotEligibleForChatChannelLocal(bot, player, sourceLocal, channel, receiver))
                candidateBots.push_back(bot);
            else
                notEligibleCount++;
        }
    }
    
    if (g_DebugEnabled && notEligibleCount > 0)
    {
        LOG_INFO("module.ollamachat", "[Ollama Chat] {} bots not eligible for {} (distance/guild/party checks failed)", 
                notEligibleCount, ChatChannelSourceLocalStr[sourceLocal]);
    }
    
    // Determine reply chance based on channel type
    uint32_t chance;
    if (sourceLocal == SRC_SAY_LOCAL || sourceLocal == SRC_YELL_LOCAL)
    {
        // Say/Yell channel type
        chance = senderIsBot ? g_BotReplyChance_Say : g_PlayerReplyChance_Say;
    }
    else if (sourceLocal == SRC_PARTY_LOCAL || sourceLocal == SRC_RAID_LOCAL)
    {
        // Party/Raid channel type
        chance = senderIsBot ? g_BotReplyChance_Party : g_PlayerReplyChance_Party;
    }
    else if (sourceLocal == SRC_GUILD_LOCAL || sourceLocal == SRC_OFFICER_LOCAL)
    {
        // Guild/Officer channel type
        chance = senderIsBot ? g_BotReplyChance_Guild : g_PlayerReplyChance_Guild;
    }
    else if (sourceLocal == SRC_GENERAL_LOCAL)
    {
        // General/Trade/Custom channel type
        chance = senderIsBot ? g_BotReplyChance_Channel : g_PlayerReplyChance_Channel;
    }
    else if (sourceLocal == SRC_WHISPER_LOCAL)
    {
        // A whisper is direct address -- as explicit as being named, and the
        // bot is the only recipient. It is not subject to the ambient reply
        // chance; EnableWhisperReplies is the whole gate.
        //
        // This used to fall through to the Say chance below, so lowering
        // PlayerReplyChance.Say randomly swallowed whispers, and setting it to
        // 0 meant a whispered bot never answered at all even with
        // EnableWhisperReplies = 1.
        chance = 100;
    }
    else
    {
        // Default fallback - use Say chances
        chance = senderIsBot ? g_BotReplyChance_Say : g_PlayerReplyChance_Say;
    }
    
    // Each bot->bot hop makes the next reply less likely, so a chain runs out
    // of energy on its own well before it hits the hard depth ceiling. Never
    // applied to a whisper: bot-to-bot whispers are refused long before this,
    // so a whisper here is always a person talking to a bot directly.
    if (senderIsBot && sourceLocal != SRC_WHISPER_LOCAL)
        chance = Governor_ApplyChainDecay(chance, chainDepth);

    if(g_DebugEnabled)
    {
        LOG_INFO("module.ollamachat", "[Ollama Chat] Sender: {} ({}), Channel: {}, Depth: {}, Reply Chance: {}%, Candidate Bots: {}",
                player->GetName(), senderIsBot ? "BOT" : "PLAYER", ChatChannelSourceLocalStr[sourceLocal], chainDepth, chance, candidateBots.size());
    }

    // Not just an optimisation: this return also used to swallow the name-
    // mention path, so a channel set to 0% ignored a bot being addressed by
    // name. Direct address has its own chance, so only bail when both are off.
    if (chance == 0 && g_DirectAddressReplyChance == 0)
        return;
    
    std::vector<Player*> finalCandidates;
    
    // For whispers, handle directly - there should only be one receiver bot
    if (sourceLocal == SRC_WHISPER_LOCAL)
    {
        if (!candidateBots.empty())
        {
            Player* whisperBot = candidateBots[0]; // Should only be one bot for whispers
            if (!(g_DisableRepliesInCombat && whisperBot->IsInCombat()))
            {
                finalCandidates.push_back(whisperBot);
                if(g_DebugEnabled)
                {
                    LOG_INFO("module.ollamachat", "[Ollama Chat] Whisper: Bot {} selected to respond", whisperBot->GetName());
                }
            }
        }
    }
    else
    {
        // Handle non-whisper chats with normal multi-bot logic
        std::vector<std::pair<size_t, Player*>> mentionedBots;

        // Whole-word, case-insensitive name match; see OllamaFindBotNameMention.
        auto isBotNameMentioned = [&trimmedMsg](const std::string& botName) -> size_t {
            return OllamaFindBotNameMention(trimmedMsg, botName);
        };

        for (Player* bot : candidateBots)
        {
            if (!bot)
            {
                continue;
            }
            if (g_DisableRepliesInCombat && bot->IsInCombat())
            {
                continue;
            }

            // Cross-faction say/yell renders as gibberish on the client, so a
            // fluent reply is the most immersion-breaking thing the module can
            // do. Skipping it also saves the round trip.
            if ((sourceLocal == SRC_SAY_LOCAL || sourceLocal == SRC_YELL_LOCAL) &&
                Roleplay_IsLanguageBarrier(player, bot))
            {
                continue;
            }

            size_t pos = isBotNameMentioned(bot->GetName());
            if (pos != std::string::npos)
            {
                mentionedBots.emplace_back(pos, bot);
                if(g_DebugEnabled)
                {
                    LOG_INFO("module.ollamachat", "[Ollama Chat] Bot {} mentioned at position {} in message", bot->GetName(), pos);
                }
            }
        }

        if (!mentionedBots.empty())
        {
            // Sort by position to get the first mentioned bot
            std::sort(mentionedBots.begin(), mentionedBots.end(),
                      [](const std::pair<size_t, Player*> &a, const std::pair<size_t, Player*> &b) { return a.first < b.first; });
            Player* chosen = mentionedBots.front().second;
            if (!(g_DisableRepliesInCombat && chosen->IsInCombat()))
            {
                finalCandidates.push_back(chosen);
                if (!senderIsBot)
                    Governor_SetPartner(player->GetGUID(), chosen->GetGUID());
                if(g_DebugEnabled)
                {
                    LOG_INFO("module.ollamachat", "[Ollama Chat] Bot {} selected (mentioned first at position {})", 
                            chosen->GetName(), mentionedBots.front().first);
                }
            }
        }
        else if (Player* named = OllamaFindNamedOther(trimmedMsg, player))
        {
            // The message names someone ("hey Klaus, what's up") who is not among the bots that could answer here:
            // out of range, on the other side, or a real player. It was meant for them, so nobody else butts in.
            if (g_DebugEnabled)
                LOG_INFO("module.ollamachat", "[Ollama Chat] Message names {}, who is not a candidate here; no other bot answers.",
                         named->GetName());
        }
        else if (Player* focus = OllamaFindFocusBot(player, candidateBots, sourceLocal, senderIsBot))
        {
            // A person who targets a bot, or who is talking with one, is speaking to it: it answers, alone, without
            // being named every time.
            finalCandidates.push_back(focus);
            Governor_SetPartner(player->GetGUID(), focus->GetGUID());
            if (g_DebugEnabled)
                LOG_INFO("module.ollamachat", "[Ollama Chat] Bot {} answers: {} is talking to it (target or conversation).",
                         focus->GetName(), player->GetName());
        }
        else
        {
            for (Player* bot : candidateBots)
            {
                if (g_DisableRepliesInCombat && bot->IsInCombat())
                {
                    if(g_DebugEnabled)
                    {
                        LOG_INFO("module.ollamachat", "[Ollama Chat] Bot {} skipped - in combat", bot->GetName());
                    }
                    continue;
                }

                if ((sourceLocal == SRC_SAY_LOCAL || sourceLocal == SRC_YELL_LOCAL) &&
                    Roleplay_IsLanguageBarrier(player, bot))
                {
                    continue;
                }

                // A bot already mid-conversation with this person answers at
                // DirectAddressReplyChance rather than the ambient rate for the
                // channel. Someone who has been talking to you does not go 50/50
                // on whether to acknowledge your next sentence.
                const bool botIsAddressed =
                    OllamaIsDirectAddress(bot, player, sourceLocal, trimmedMsg, senderIsBot, scopeKey);
                const uint32_t botChance = botIsAddressed
                                               ? std::max(chance, g_DirectAddressReplyChance)
                                               : chance;

                uint32_t roll = urand(0, 99);
                if (roll < botChance)
                {
                    finalCandidates.push_back(bot);
                    if(g_DebugEnabled)
                    {
                        LOG_INFO("module.ollamachat", "[Ollama Chat] Bot {} PASSED chance roll ({} < {}%{})", bot->GetName(), roll, botChance, botIsAddressed ? ", addressed" : "");
                    }
                }
                else if(g_DebugEnabled)
                {
                    LOG_INFO("module.ollamachat", "[Ollama Chat] Bot {} FAILED chance roll ({} >= {}%{})", bot->GetName(), roll, botChance, botIsAddressed ? ", addressed" : "");
                }
            }

            // A person saying something to nobody in particular gets one answer, not a chorus.
            if (!senderIsBot && finalCandidates.size() > 1)
            {
                Player* one = finalCandidates[urand(0, static_cast<uint32>(finalCandidates.size() - 1))];
                finalCandidates.assign(1, one);
            }
        }
    }

    
    if (finalCandidates.empty())
    {
        if(g_DebugEnabled)
        {
            LOG_INFO("module.ollamachat", "[Ollama Chat] *** NO BOTS RESPONDING *** to {} from {} in {} channel. "
                    "Eligible: {}, Candidates: {}, Final: 0, Chance: {}%",
                    senderIsBot ? "BOT" : "PLAYER", player->GetName(), ChatChannelSourceLocalStr[sourceLocal],
                    eligibleBots.size(), candidateBots.size(), chance);
            LOG_INFO("module.ollamachat", "[Ollama Chat] No eligible bots found to respond to message '{}'. "
                    "Source: {}, Eligible bots: {}, Candidate bots: {}, Combat disabled: {}",
                    msg, ChatChannelSourceLocalStr[sourceLocal], eligibleBots.size(), 
                    candidateBots.size(), g_DisableRepliesInCombat);
        }
        return;
    }
    
    if (finalCandidates.size() > g_MaxBotsToPick)
    {
        std::random_device rd;
        std::mt19937 g(rd());
        std::shuffle(finalCandidates.begin(), finalCandidates.end(), g);
        uint32_t countToPick = urand(1, g_MaxBotsToPick);
        if(g_DebugEnabled)
        {
            LOG_INFO("module.ollamachat", "[Ollama Chat] Limiting {} bots to {} (MaxBotsToPick)", finalCandidates.size(), countToPick);
        }
        finalCandidates.resize(countToPick);
    }
    
    if(g_DebugEnabled && !finalCandidates.empty())
    {
        std::string botNames;
        for (Player* bot : finalCandidates)
        {
            if (!botNames.empty()) botNames += ", ";
            botNames += bot->GetName();
        }
        LOG_INFO("module.ollamachat", "[Ollama Chat] *** {} BOTS RESPONDING *** to {} from {} in {}: [{}]",
                finalCandidates.size(), senderIsBot ? "BOT" : "PLAYER", player->GetName(),
                ChatChannelSourceLocalStr[sourceLocal], botNames);
    }
    
    const uint64_t senderGuid = player->GetGUID().GetRawValue();
    const std::string channelName = channel ? channel->GetName() : std::string();

    for (Player* bot : finalCandidates)
    {
        if (!bot)
            continue;

        // A line aimed at this bot is owed an answer, so it skips the pacing
        // cooldowns. The global messages-per-minute ceiling still applies.
        const bool directAddress =
            OllamaIsDirectAddress(bot, player, sourceLocal, trimmedMsg, senderIsBot, scopeKey);

        // A bot without its roleplay sheet writes it first, so its answer already knows who it is.
        if (!senderIsBot && directAddress)
        {
            const uint64_t botGuid = bot->GetGUID().GetRawValue();
            if (Rp_SheetFirst(bot, [=]()
                {
                    Player* b = ObjectAccessor::FindConnectedPlayer(ObjectGuid(botGuid));
                    Player* p = ObjectAccessor::FindConnectedPlayer(ObjectGuid(senderGuid));
                    if (b && p && b->IsInWorld() && p->IsInWorld())
                        SubmitBotReply(b, p, sourceLocal, channelName, channelId, chainDepth, scopeKey, msg, senderIsBot, directAddress);
                }))
                continue;
        }
        SubmitBotReply(bot, player, sourceLocal, channelName, channelId, chainDepth, scopeKey, msg, senderIsBot, directAddress);
    }
}

// World thread: build this bot's prompt and hand it to the dispatcher.
static void SubmitBotReply(Player* bot, Player* player, ChatChannelSourceLocal sourceLocal, std::string const& channelName,
                           uint32_t channelId, uint8_t chainDepth, std::string const& scopeKey, std::string const& msg,
                           bool senderIsBot, bool directAddress)
{
    const uint64_t senderGuid = player->GetGUID().GetRawValue();
    {
        if (!Governor_CanSend(bot->GetGUID(), scopeKey, directAddress))
        {
            if (g_DebugEnabled)
                LOG_INFO("module.ollamachat",
                         "[Ollama Chat] Bot {} skipped: cooldown or rate limit.", bot->GetName());
            return;
        }

        BotPromptParts parts = GenerateBotPromptParts(bot, msg, player);
        if (parts.Full().empty())
            return;

        OllamaChatRequest request;
        request.botGuid     = bot->GetGUID().GetRawValue();
        request.targetGuid  = senderGuid;
        request.source      = sourceLocal;
        request.channelName = channelName;
        request.channelId   = channelId;
        request.chainDepth  = chainDepth;
        request.directAddress = directAddress;
        request.scopeKey    = scopeKey;
        request.prompt      = parts.Full();
        request.turnPrompt  = std::move(parts.turnCompact);
        request.sessionHash = parts.staticHash;
        request.botName     = bot->GetName();
        request.originMessage = msg;
        request.kind = (g_RoleplayEnable && g_RoleplayStrictness >= 1)
                           ? OllamaRequestKind::RoleplayReply
                           : OllamaRequestKind::ChatReply;
        request.triggerBotReplies = (sourceLocal != SRC_WHISPER_LOCAL);
        request.recordHistory     = !senderIsBot;

        if (!OllamaDispatch_Submit(std::move(request)) && g_DebugEnabled)
        {
            LOG_INFO("module.ollamachat",
                     "[Ollama Chat] Bot {} reply dropped: dispatcher queue full.",
                     bot->GetName());
        }
    }
}

static bool IsBotEligibleForChatChannelLocal(Player* bot, Player* player, ChatChannelSourceLocal source, Channel* channel, Player* receiver)
{
    if (!bot || !player || bot == player)
    {
        if (g_DebugEnabled)
            LOG_INFO("module.ollamachat", "[Ollama Chat] IsBotEligible: FAILED basic check - bot={}, player={}, same={}", 
                    (void*)bot, (void*)player, (bot == player));
        return false;
    }
    if (!PlayerbotsMgr::instance().GetPlayerbotAI(bot))
    {
        if (g_DebugEnabled)
            LOG_INFO("module.ollamachat", "[Ollama Chat] IsBotEligible: Bot {} FAILED - no PlayerbotAI", bot->GetName());
        return false;
    }
        
    // For whispers, only the specific receiver should respond
    if (source == SRC_WHISPER_LOCAL)
    {
        // Don't allow bot-to-bot whisper responses
        PlayerbotAI* senderAI = PlayerbotsMgr::instance().GetPlayerbotAI(player);
        if (senderAI && senderAI->IsBotAI())
        {
            return false;
        }
        
        return (receiver && bot == receiver);
    }
    
    // Check team compatibility for non-proximity chats (except channels which can be cross-faction)
    // Say and Yell are proximity-based and don't require same faction
    bool isProximityChatSource = (source == SRC_SAY_LOCAL || source == SRC_YELL_LOCAL);
    if (!channel && !isProximityChatSource && bot->GetTeamId() != player->GetTeamId())
        return false;
    
    // For channels, check if bot is in the specific channel instance
    if (channel)
    {
        // Verify the channel is valid before proceeding
        if (!channel)
        {
            if(g_DebugEnabled)
            {
                LOG_ERROR("module.ollamachat", "[Ollama Chat] IsBotEligibleForChatChannelLocal: Channel is null");
            }
            return false;
        }
            
        // ONLY use exact channel instance check - NO Player::IsInChannel() anymore
        ChannelMgr* candidateCMgr = ChannelMgr::forTeam(bot->GetTeamId());
        if (!candidateCMgr)
            return false;
            
        Channel* candidateChannel = candidateCMgr->GetChannel(channel->GetName(), bot);
        // Verify both channels are valid and are the exact same instance
        if (!candidateChannel || candidateChannel != channel)
        {
            if(g_DebugEnabled)
            {
                LOG_INFO("module.ollamachat", "[Ollama Chat] IsBotEligibleForChatChannelLocal: Bot {} not in same channel instance '{}' - Bot team: {}, Channel ptr: {} vs {}", 
                        bot->GetName(), channel->GetName(), (int)bot->GetTeamId(),
                        (void*)candidateChannel, (void*)channel);
            }
            return false;
        }
        
        // Additional team check for cross-faction channels - only allow same faction unless it's a global channel
        if (bot->GetTeamId() != player->GetTeamId())
        {
            // Allow cross-faction only for specific global channels
            const uint32 chanId = channel->GetChannelId();
            const bool isGlobalChannel = (chanId == uint32(ChatChannelId::WORLD_DEFENSE) ||
                                          chanId == uint32(ChatChannelId::LOOKING_FOR_GROUP));
            if (!isGlobalChannel)
            {
                if(g_DebugEnabled)
                {
                    LOG_INFO("module.ollamachat", "[Ollama Chat] IsBotEligibleForChatChannelLocal: Bot {} different faction from player - Bot: {}, Player: {}, Channel: '{}'", bot->GetName(), (int)bot->GetTeamId(), (int)player->GetTeamId(), channel->GetName());
                }
                return false;
            }
        }
    }
    
    bool isInParty = (player->GetGroup() && bot->GetGroup() && (player->GetGroup() == bot->GetGroup()));
    float threshold = 0.0f;
    
    switch (source)
    {
        case SRC_SAY_LOCAL:    
            threshold = g_SayDistance;
            if (threshold > 0.0f)
            {
                if (!bot->IsInWorld() || !player->IsInWorld())
                    return false;
                    
                float distance = bot->GetDistance(player);
                return distance <= threshold;
            }
            return false;
            
        case SRC_YELL_LOCAL:   
            threshold = g_YellDistance;
            return (threshold > 0.0f && player->GetDistance(bot) <= threshold);
            
        case SRC_GUILD_LOCAL:
        case SRC_OFFICER_LOCAL:
            return (player->GetGuild() && bot->GetGuildId() == player->GetGuildId());
            
        case SRC_PARTY_LOCAL:
        case SRC_RAID_LOCAL:
            return isInParty;
            
        case SRC_WHISPER_LOCAL:
            // For whispers, the bot should only respond if it's the specific receiver
            return (receiver && bot == receiver);
            
        case SRC_GENERAL_LOCAL:
            // For channels like General, Trade, etc., no distance check - only channel membership matters
            // Channel membership was already checked above
            return true;
            
        default:
            return false;
    }
}

// What the bot is doing right now and where, in a few plain sentences.
// How long this answer may be: rolled per line so talk mixes short and long, longer when the player asks for a story.
static std::string RollReplyLength(const std::string& playerMessage)
{
    std::string m = playerMessage;
    std::transform(m.begin(), m.end(), m.begin(), [](unsigned char c) { return std::tolower(c); });
    static const char* const asksForMore[] = { "erzähl", "erzaehl", "geschichte", "erklär", "erklaer", "berichte",
                                               "tell me", "story", "explain", "what happened", "more about" };
    bool wantsMore = false;
    for (const char* w : asksForMore)
        if (m.find(w) != std::string::npos)
            wantsMore = true;

    const uint32 roll = urand(1, 100);
    if (wantsMore ? roll <= 70 : roll <= 12)
        return " This time you may tell more: up to five or six sentences, and bring the story to an end.";
    if (wantsMore || roll <= 45)
        return " Answer in two or three sentences.";
    return " Answer in one short sentence, the way people talk in passing.";
}

// Whether this reply opens with an action: a firm ask on GestureChance percent of lines, so RP gets its gestures
// without an action before every line (a soft "only when it fits" made small models drop them altogether).
static std::string RollAction()
{
    if (g_GestureChance > 0 && static_cast<int>(urand(1, 100)) <= g_GestureChance)
        return " Begin this reply with one short action between asterisks that fits this moment: a gesture, a look, "
               "something your character does with their hands or body, made up for this moment.";
    return " No action this time, only the words in double quotes.";
}

std::string OllamaDescribeSituation(Player* bot, Player* player)
{
    std::vector<std::string> parts;

    // The time of day of the realm.
    {
        time_t now = time(nullptr);
        tm local{};
#ifdef _WIN32
        localtime_s(&local, &now);
#else
        localtime_r(&now, &local);
#endif
        const int h = local.tm_hour;
        parts.push_back(h < 5 ? "It is deep in the night." : h < 11 ? "It is morning." : h < 14 ? "It is midday."
                        : h < 18 ? "It is afternoon." : h < 22 ? "It is evening." : "It is night.");
    }

    if (Map* map = bot->GetMap())
    {
        if (map->IsBattlegroundOrArena())
            parts.push_back(std::string("You are fighting in ") + map->GetMapName() + ".");
        else if (map->IsDungeon())
            parts.push_back(std::string("You are inside ") + map->GetMapName() + ".");
    }

    if (!bot->IsAlive())
        parts.push_back("You have just died and are a spirit on the way back to your body.");
    else if (bot->IsInCombat())
    {
        Unit* foe = bot->GetVictim();
        parts.push_back(foe ? "You are in the middle of a fight with " + std::string(foe->GetName()) + "."
                            : std::string("You are in the middle of a fight."));
    }
    else if (bot->IsInFlight())
        parts.push_back("You are on a flight between two towns.");
    else if (bot->IsMounted())
        parts.push_back("You are on your mount, on your way somewhere.");
    else if (bot->IsInWater())
        parts.push_back("You are swimming.");
    else if (bot->IsSitState())
        parts.push_back("You are sitting down, taking a rest.");
    else if (bot->HasPlayerFlag(PLAYER_FLAGS_RESTING))
        parts.push_back("You are resting in a town or an inn.");

    if (bot->IsAlive() && bot->GetHealthPct() < 35.0f)
        parts.push_back("You are badly wounded.");

    if (Group* group = bot->GetGroup())
    {
        std::string names;
        int n = 0;
        for (GroupReference* ref = group->GetFirstMember(); ref && n < 4; ref = ref->next())
        {
            Player* member = ref->GetSource();
            if (!member || member == bot)
                continue;
            names += (names.empty() ? "" : ", ") + member->GetName();
            ++n;
        }
        if (!names.empty())
            parts.push_back("You travel with " + names + ".");
    }

    // What the bot is out to do: up to two of its open quests.
    {
        std::string open;
        int n = 0;
        for (auto const& [questId, status] : bot->getQuestStatusMap())
        {
            if (status.Status != QUEST_STATUS_INCOMPLETE)
                continue;
            Quest const* quest = sObjectMgr->GetQuestTemplate(questId);
            if (!quest)
                continue;
            open += (open.empty() ? "" : "; ") + quest->GetTitle();
            if (++n == 2)
                break;
        }
        if (!open.empty())
            parts.push_back("Your current tasks: " + open + ".");
    }

    if (player && player != bot && player->IsInWorld() && bot->IsInWorld() && player->GetMapId() == bot->GetMapId())
    {
        const float d = player->GetDistance(bot);
        std::string who = player->GetName();
        if (d < 6.0f)
            parts.push_back(who + " is standing right in front of you.");
        else if (d < 30.0f)
            parts.push_back(who + " is a few steps away from you.");
        if (player->GetTarget() == bot->GetGUID())
            parts.push_back(who + " is looking at you.");
    }

    // Who the bot is right now, as the other modules know it (an Immersion beggar, an Auctions trader ...).
    const std::string persona = Bond_PersonaSection(bot);

    std::string out = persona.empty() ? "Right now: " : persona + " Right now: ";
    for (size_t i = 0; i < parts.size(); ++i)
        out += (i ? " " : "") + parts[i];
    // what the bot has been through with the person, and what is told of them here
    if (player && player != bot)
    {
        const std::string mem = Memory_Section(bot, player, "");
        if (!mem.empty())
            out += "\n" + mem;
        const std::string stand = Standing_PromptLine(player, "b" + std::to_string(bot->GetGUID().GetCounter()));
        if (!stand.empty())
            out += "\n" + stand;
    }
    return out;
}

namespace
{
    // The short version of OllamaDescribeSituation for a continued
    // conversation: time, place, what the bot is doing and how far away the
    // person is, without quests, persona or the rest of the day.
    std::string CompactSituation(Player* bot, Player* player, const std::string& area, const std::string& zone)
    {
        time_t now = time(nullptr);
        tm local{};
#ifdef _WIN32
        localtime_s(&local, &now);
#else
        localtime_r(&now, &local);
#endif

        const int h = local.tm_hour;
        std::string out = "It is ";
        out += h < 5 ? "deep in the night" : h < 11 ? "morning" : h < 14 ? "midday"
             : h < 18 ? "afternoon" : h < 22 ? "evening" : "night";
        out += ". You are in " + (area.empty() || area == "UnknownArea" ? zone : area);
        if (!zone.empty() && zone != "UnknownZone" && zone != area)
            out += ", " + zone;
        out += ".";

        if (!bot->IsAlive())
            out += " You are a spirit.";
        else if (bot->IsInCombat())
        {
            Unit* foe = bot->GetVictim();
            out += foe ? " You are fighting " + std::string(foe->GetName()) + "." : " You are fighting.";
        }
        else if (bot->IsMounted())
            out += " You are mounted.";
        else if (bot->IsSitState())
            out += " You are sitting.";

        if (player && player->IsInWorld() && bot->IsInWorld() && player->GetMapId() == bot->GetMapId())
        {
            const float d = player->GetDistance(bot);
            if (d < 6.0f)
                out += " " + player->GetName() + " is standing in front of you.";
            else if (d < 30.0f)
                out += " " + player->GetName() + " is a few steps away.";
        }
        if (player && player != bot)
        {
            const std::string stand = Standing_PromptLine(player, "b" + std::to_string(bot->GetGUID().GetCounter()));
            if (!stand.empty())
                out += " " + stand;
        }

        return out;
    }
}

BotPromptParts GenerateBotPromptParts(Player* bot, std::string playerMessage, Player* player)
{
    BotPromptParts parts;

    if (!bot || !player) {
        return parts;
    }
    PlayerbotAI* botAI = PlayerbotsMgr::instance().GetPlayerbotAI(bot);
    if (botAI == nullptr) {
        return parts;
    }
    ChatHelper* helper = botAI->GetChatHelper();
    if (helper == nullptr) {
        return parts;
    }
    if (g_ChatPromptTemplate.empty()) {
        LOG_ERROR("module.ollamachat", "[Ollama Chat] GenerateBotPrompt: template is empty");
        return parts;
    }

    AreaTableEntry const* botCurrentArea = botAI->GetCurrentArea();
    AreaTableEntry const* botCurrentZone = botAI->GetCurrentZone();

    uint64_t botGuid                = bot->GetGUID().GetRawValue();
    uint64_t playerGuid             = player->GetGUID().GetRawValue();

    std::string personality         = GetBotPersonality(bot);
    std::string personalityPrompt   = GetPersonalityPromptAddition(personality);
    std::string botName             = bot->GetName();
    uint32_t botLevel               = bot->GetLevel();
    uint8_t botGenderByte           = bot->getGender();
    std::string botAreaName         = botCurrentArea ? botAI->GetLocalizedAreaName(botCurrentArea): "UnknownArea";
    std::string botZoneName         = botCurrentZone ? botAI->GetLocalizedAreaName(botCurrentZone): "UnknownZone";
    std::string botMapName          = OllamaContinentName(bot);
    std::string botClass            = botAI->GetChatHelper()->FormatClass(bot->getClass());
    std::string botRace             = Coa_RaceName(bot->getRace());
    std::string botRole             = CleanRoleForPrompt(ChatHelper::FormatClass(bot, AiFactory::GetPlayerSpecTab(bot)));
    std::string botGender           = (botGenderByte == 0 ? "Male" : "Female");
    std::string botFaction          = (bot->GetTeamId() == TEAM_ALLIANCE ? "Alliance" : "Horde");
    std::string botGuild            = (bot->GetGuild() ? bot->GetGuild()->GetName() : "No Guild");
    std::string botGroupStatus      = (bot->GetGroup() ? "In a group" : "Solo");
    uint32_t botGold                = bot->GetMoney() / 10000;

    std::string playerName          = player->GetName();
    uint32_t playerLevel            = player->GetLevel();
    std::string playerClass         = botAI->GetChatHelper()->FormatClass(player->getClass());
    std::string playerRace          = Coa_RaceName(player->getRace());
    std::string playerRole          = CleanRoleForPrompt(ChatHelper::FormatClass(player, AiFactory::GetPlayerSpecTab(player)));
    uint8_t playerGenderByte        = player->getGender();
    std::string playerGender        = (playerGenderByte == 0 ? "Male" : "Female");
    std::string playerFaction       = Coa_PlayerFaction(player);
    if (playerFaction == "Freeborn")
        playerFaction = "Freeborn (sworn to neither Alliance nor Horde, judged by deeds alone)";
    else if (playerFaction == "Outcast")
        playerFaction = "Outcast (cast out by every people)";
    std::string playerGuild         = (player->GetGuild() ? player->GetGuild()->GetName() : "No Guild");
    std::string playerGroupStatus   = (player->GetGroup() ? "In a group" : "Solo");
    uint32_t playerGold             = player->GetMoney() / 10000;
    float playerDistance            = player->IsInWorld() && bot->IsInWorld() ? player->GetDistance(bot) : -1.0f;

    std::string chatHistory         = GetBotHistoryPrompt(botGuid, playerGuid, playerMessage, false);

    // Retrieve RAG information if enabled
    std::string ragInfo;
    if (g_EnableRAG && g_RAGSystem) {
        auto ragResults = g_RAGSystem->RetrieveRelevantInfo(playerMessage, g_RAGMaxRetrievedItems, g_RAGSimilarityThreshold);
        std::string ragContent = g_RAGSystem->GetFormattedRAGInfo(ragResults);
        if (!ragContent.empty()) {
            ragInfo = SafeFormat(g_RAGPromptTemplate, fmt::arg("rag_info", ragContent));
        }
        if (g_DebugEnabled) {
            LOG_INFO("module.ollamachat", "[Ollama Chat] RAG Debug - Enabled: {}, System: {}, Message: '{}', Results: {}, Content length: {}",
                g_EnableRAG, (void*)g_RAGSystem, playerMessage, ragResults.size(), ragContent.length());
        }
    } else if (g_DebugEnabled) {
        LOG_INFO("module.ollamachat", "[Ollama Chat] RAG Debug - Not enabled or no system - Enabled: {}, System: {}",
            g_EnableRAG, (void*)g_RAGSystem);
    }

    std::string extraInfo = SafeFormat(
        g_ChatExtraInfoTemplate,
        fmt::arg("bot_race", botRace),
        fmt::arg("bot_gender", botGender),
        fmt::arg("bot_role", botRole),
        fmt::arg("bot_faction", botFaction),
        fmt::arg("bot_guild", botGuild),
        fmt::arg("bot_group_status", botGroupStatus),
        fmt::arg("bot_gold", botGold),
        fmt::arg("player_race", playerRace),
        fmt::arg("player_gender", playerGender),
        fmt::arg("player_role", playerRole),
        fmt::arg("player_faction", playerFaction),
        fmt::arg("player_guild", playerGuild),
        fmt::arg("player_group_status", playerGroupStatus),
        fmt::arg("player_gold", playerGold),
        fmt::arg("player_distance", playerDistance),
        fmt::arg("bot_area", botAreaName),
        fmt::arg("bot_zone", botZoneName),
        fmt::arg("bot_map", botMapName)
    );

    // The static part: who this bot is, what it knows, how it speaks, its
    // roleplay sheet and the player's. A stored Ollama context keeps this, so
    // it is sent once per conversation instead of once per line.
    std::string staticPrompt = SafeFormat(
        g_ChatPromptTemplate,
        fmt::arg("bot_name", botName),
        fmt::arg("bot_level", botLevel),
        fmt::arg("bot_class", botClass),
        fmt::arg("bot_personality", personalityPrompt),
        fmt::arg("bot_personality_name", personality),
        fmt::arg("player_level", playerLevel),
        fmt::arg("player_class", playerClass),
        fmt::arg("player_name", playerName),
        fmt::arg("player_message", std::string()),
        fmt::arg("extra_info", std::string()),
        fmt::arg("chat_history", std::string()),
        fmt::arg("sentiment_info", std::string())
    );

    // What the bot knows of its own people, calling, place and the other
    // person's people. What the current message names goes in the turn.
    staticPrompt += Lore_BuildStaticSection(bot, player);

    // Race and class as a voice rather than as a stat line.
    staticPrompt += Roleplay_BuildVoicePrompt(bot);

    // The bot's roleplay sheet, and what the player wrote on theirs (AFKRoleplay).
    staticPrompt += Rp_PromptSection(bot, player);

    parts.staticPrompt = std::move(staticPrompt);
    parts.history      = chatHistory.empty() ? std::string() : ("\n" + chatHistory);
    parts.staticHash   = std::hash<std::string>{}(parts.staticPrompt);

    // The turn: what is true right now, what this message brought up, and the
    // new line. None of this belongs in the static prefix.
    std::string turn;
    turn += "\nRight now: " + extraInfo;

    // Where the bot is and what it is doing, so it can talk from inside its own day.
    turn += " " + OllamaDescribeSituation(bot, player);

    // What this message names.
    turn += Lore_BuildTopicSection(bot, player, playerMessage);

    // Add RAG information to the prompt if available
    if (!ragInfo.empty()) {
        turn += ragInfo + "\n";
    }

    if (g_EnableChatBotSnapshotTemplate)
        turn += GenerateBotGameStateSnapshot(bot);

    // Anything the bot does is a text emote (/em ...), never words in the speech.
    // Quote the speech: everything outside the quotes is treated as an action,
    // whatever its wording, so this does not depend on a list of verbs.
    // No example action: small models copy any example into every line (the old one, grins wickedly, flooded chat).
    turn += " Write everything your character says inside double quotes. An action goes first, between asterisks, "
            "in the third person and starting with a verb; it is shown as an emote and is never spoken. "
            "Never repeat an action you used earlier in this conversation. Never put an action inside the quotes, never write stage directions like 'leans forward' or 'sighs' inside the spoken words, "
            "and never write speech tags like 'she says' or 'he asks' outside the quotes: the quotation marks alone "
            "show that the words are spoken. Finish every sentence you begin; do not trail off with '...'. Never "
            "describe the other person's looks or feelings for them. Ignore any earlier rule against quotes: your "
            "speech goes in double quotes. Never ask the other person to do a task, chore or errand for you or with you "
            "(no fetching, carrying, guarding or helping in a cellar): talk, tell, ask and share, but give no jobs.";

    // The new line comes last: small models answer what they read last, and a message
    // buried in the middle of the prompt is how a conversation loses its thread.
    turn += "\n" + SafeFormat(g_ChatHistoryFooterTemplate, fmt::arg("player_name", playerName),
                              fmt::arg("player_message", playerMessage));

    // Answering comes first: small models otherwise act out the persona and the sheets in every line (2026-11-12).
    turn += "\nAnswer " + playerName + " as " + botName + ", continuing the conversation. First of all, respond to "
            "what " + playerName + " just said: answer the question, take up the suggestion, and chat back about small "
            "things the way people do. Everything above is background: your temperament, your past and how you feel "
            "about " + playerName + " colour your tone, but not every line has to be about you or about " + playerName +
            "'s past; bring those up only when the talk turns to them. If " + playerName + " calls you by your name, "
            "race, class or a title, they mean you. Keep to the topic and do not greet again if you are already talking.";
    const std::string length = RollReplyLength(playerMessage) + RollAction();
    turn += length;

    parts.turn = std::move(turn);

    // A continued conversation already has the sheet, lore, voice, roleplay
    // sheets and history in Ollama's context. Only the current situation, one
    // short piece of message-named lore and the new line are still needed;
    // everything else would make the turn long again and cost seconds on a
    // CPU-only server.
    std::string compact;
    compact += "\nRight now: " + CompactSituation(bot, player, botAreaName, botZoneName);
    // Who is who, every turn: a long talk otherwise drifts to whatever race the model guesses (a Tauren called an orc).
    compact += " You are a " + botRace + " " + botClass + ". " + playerName + " is a " +
               (playerGenderByte == 0 ? "male " : "female ") + playerRace + " " + playerClass + " of the " +
               playerFaction + ". Speak the way your people and your calling speak, as your background above says.";
    compact += Lore_BuildTopicSectionShort(bot, player, playerMessage, 1);
    compact += " Words in double quotes. An *action* goes first, never one used earlier. No action and no speech tags like 'she says' inside "
               "or around the quotes. Finish every sentence you begin; do not trail off with '...'.";
    compact += "\n" + SafeFormat(g_ChatHistoryFooterTemplate, fmt::arg("player_name", playerName),
                                 fmt::arg("player_message", playerMessage));
    compact += "\nAnswer " + playerName + " as " + botName + ", continuing the conversation; keep to the topic.";
    compact += length;
    parts.turnCompact = std::move(compact);

    // Debug logging for full prompt including RAG information
    if (g_DebugEnabled && g_DebugShowFullPrompt) {
        LOG_INFO("module.ollamachat", "[Ollama Chat] Full prompt sent to bot {} for player {}: {}",
                 botName, playerName, parts.Full());
        LOG_INFO("module.ollamachat", "[Ollama Chat] Continued turn prompt sent to bot {} for player {}: {}",
                 botName, playerName, parts.turnCompact);
    }

    return parts;
}

std::string GenerateBotPrompt(Player* bot, std::string playerMessage, Player* player)
{
    return GenerateBotPromptParts(bot, std::move(playerMessage), player).Full();
}

// --------------------------------------------------------------------------
// Emote reactions
// --------------------------------------------------------------------------

std::string BuildEmoteReactionPrompt(Player* bot, Player* player, uint32_t textEmote)
{
    if (!bot || !player)
        return "";

    PlayerbotAI* botAI = PlayerbotsMgr::instance().GetPlayerbotAI(bot);
    if (!botAI || !botAI->GetChatHelper())
        return "";

    std::string emoteName = LookupTextEmoteName(textEmote);
    if (emoteName.empty())
        emoteName = "gestures at";

    const std::string personality       = GetBotPersonality(bot);
    const std::string personalityPrompt = GetPersonalityPromptAddition(personality);

    std::string prompt = SafeFormat(
        g_EmoteReactionPromptTemplate,
        fmt::arg("bot_name", bot->GetName()),
        fmt::arg("bot_level", bot->GetLevel()),
        fmt::arg("bot_class", botAI->GetChatHelper()->FormatClass(bot->getClass())),
        fmt::arg("bot_race", Coa_RaceName(bot->getRace())),
        fmt::arg("bot_personality", personalityPrompt),
        fmt::arg("bot_personality_name", personality),
        fmt::arg("player_name", player->GetName()),
        fmt::arg("player_class", botAI->GetChatHelper()->FormatClass(player->getClass())),
        fmt::arg("player_race", Coa_DescribeRace(player)),
        fmt::arg("emote_name", emoteName));

    if (g_RoleplayEnable)
        prompt += Roleplay_BuildVoicePrompt(bot);

    return prompt;
}

// --------------------------------------------------------------------------
// Maintenance
// --------------------------------------------------------------------------

void OllamaChatMaintenance::OnPlayerDeleteFromDB(CharacterDatabaseTransaction trans, uint32 guid)
{
    Hygiene_OnCharacterDeleted(trans, guid);
    {
        std::lock_guard<std::mutex> lock(g_ConversationHistoryMutex);
        g_BotConversationHistory.erase(guid);
        for (auto& [bot, people] : g_BotConversationHistory)
            people.erase(guid);
    }
    OllamaDispatch_ForgetConversations(guid);
}

void OllamaChatMaintenance::OnPlayerLogout(Player* player)
{
    if (!player)
        return;

    // These maps used to grow for the lifetime of the process, and the event
    // cooldown one was keyed on a raw Player* that could be recycled by a
    // different character at the same address.
    const ObjectGuid guid = player->GetGUID();

    Governor_OnPlayerLogout(guid);
    OllamaRandomChatter_ForgetBot(guid);
    Topics_ForgetBot(guid);
    OllamaDispatch_ForgetConversations(guid.GetRawValue());
}
