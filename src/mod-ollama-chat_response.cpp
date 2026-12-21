#include "mod-ollama-chat_response.h"
#include "mod-ollama-chat_config.h"
#include "mod-ollama-chat_expression.h"

#include <algorithm>
#include <cctype>
#include <vector>

namespace
{
    inline bool IsSpace(unsigned char c)
    {
        return c == ' ' || c == '\t' || c == '\n' || c == '\r' || c == '\f' || c == '\v';
    }

    std::string Trim(const std::string& s)
    {
        size_t start = 0;
        size_t end = s.size();
        while (start < end && IsSpace(static_cast<unsigned char>(s[start])))
            ++start;
        while (end > start && IsSpace(static_cast<unsigned char>(s[end - 1])))
            --end;
        return s.substr(start, end - start);
    }

    // Decode one UTF-8 sequence at position i. Advances i past it.
    // Returns the codepoint, or 0xFFFD for malformed input (advancing by 1).
    uint32_t DecodeUtf8(const std::string& s, size_t& i, size_t& seqLen)
    {
        unsigned char c = static_cast<unsigned char>(s[i]);
        seqLen = 1;

        if (c <= 0x7F)
        {
            ++i;
            return c;
        }

        auto cont = [&](size_t off) -> bool
        {
            return i + off < s.size() &&
                   (static_cast<unsigned char>(s[i + off]) & 0xC0) == 0x80;
        };

        if ((c & 0xE0) == 0xC0 && cont(1))
        {
            uint32_t cp = ((c & 0x1Fu) << 6) |
                          (static_cast<unsigned char>(s[i + 1]) & 0x3Fu);
            i += 2;
            seqLen = 2;
            return cp;
        }
        if ((c & 0xF0) == 0xE0 && cont(1) && cont(2))
        {
            uint32_t cp = ((c & 0x0Fu) << 12) |
                          ((static_cast<unsigned char>(s[i + 1]) & 0x3Fu) << 6) |
                          (static_cast<unsigned char>(s[i + 2]) & 0x3Fu);
            i += 3;
            seqLen = 3;
            return cp;
        }
        if ((c & 0xF8) == 0xF0 && cont(1) && cont(2) && cont(3))
        {
            uint32_t cp = ((c & 0x07u) << 18) |
                          ((static_cast<unsigned char>(s[i + 1]) & 0x3Fu) << 12) |
                          ((static_cast<unsigned char>(s[i + 2]) & 0x3Fu) << 6) |
                          (static_cast<unsigned char>(s[i + 3]) & 0x3Fu);
            i += 4;
            seqLen = 4;
            return cp;
        }

        ++i;
        return 0xFFFD;
    }

    void AppendUtf8(std::string& out, uint32_t cp)
    {
        if (cp <= 0x7F)
        {
            out.push_back(static_cast<char>(cp));
        }
        else if (cp <= 0x7FF)
        {
            out.push_back(static_cast<char>(0xC0 | (cp >> 6)));
            out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
        }
        else if (cp <= 0xFFFF)
        {
            out.push_back(static_cast<char>(0xE0 | (cp >> 12)));
            out.push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3F)));
            out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
        }
        // Anything above the BMP is decoration we drop anyway.
    }
}

// --------------------------------------------------------------------------

std::string StripThinkTags(const std::string& text)
{
    // models name their reasoning differently: <think> (Qwen, DeepSeek), <thought> (Gemma), <thinking>, <reasoning>
    static const char* const tags[] = { "think", "thought", "thinking", "reasoning" };

    std::string result = text;
    for (const char* tag : tags)
    {
        const std::string openTag = std::string("<") + tag + ">";
        const std::string closeTag = std::string("</") + tag + ">";

        for (;;)
        {
            size_t open = result.find(openTag);
            if (open == std::string::npos)
                break;

            size_t close = result.find(closeTag, open);
            if (close == std::string::npos)
            {
                // Unclosed block: the model was cut off mid-reasoning; keep what came before it.
                result.erase(open);
                break;
            }

            result.erase(open, (close + closeTag.size()) - open);
        }

        // A stray closing tag with no opener means reasoning leaked in ahead of it.
        size_t orphan = result.find(closeTag);
        if (orphan != std::string::npos)
            result.erase(0, orphan + closeTag.size());
    }

    return Trim(result);
}

namespace
{
    std::string Lower(std::string s)
    {
        std::transform(s.begin(), s.end(), s.begin(), [](unsigned char c) { return std::tolower(c); });
        return s;
    }

    // a reasoning block in any of the tag names models use
    std::string StripTagBlocks(std::string s)
    {
        static char const* const names[] = { "thought", "thinking", "reasoning", "analysis" };
        for (char const* n : names)
        {
            std::string const open = std::string("<") + n + ">", close = std::string("</") + n + ">";
            for (;;)
            {
                std::string const low = Lower(s);
                size_t a = low.find(open);
                if (a == std::string::npos)
                    break;
                size_t b = low.find(close, a);
                s.erase(a, b == std::string::npos ? std::string::npos : b + close.size() - a);
            }
            size_t orphan = Lower(s).find(close);
            if (orphan != std::string::npos)
                s.erase(0, orphan + close.size());
        }
        return s;
    }

    bool IsCountWord(std::string const& w)
    {
        static char const* const words[] = { "one", "two", "three", "four", "five", "six", "a", "single" };
        if (!w.empty() && std::all_of(w.begin(), w.end(), [](unsigned char c) { return std::isdigit(c); }))
            return true;
        for (char const* x : words)
            if (w == x)
                return true;
        return false;
    }

    // "(2 sentences)", "[two sentences]", "- 2 sentences.", "2 sentences okay": a model ticking off the rules
    bool IsRuleNote(std::string const& inner)
    {
        std::string low = Lower(inner);
        std::string words;
        for (char c : low)
            words += (std::isalnum(static_cast<unsigned char>(c)) || c == ' ') ? c : ' ';
        std::vector<std::string> w;
        for (size_t i = 0; i < words.size();)
        {
            size_t j = words.find(' ', i);
            if (j == std::string::npos) j = words.size();
            if (j > i) w.push_back(words.substr(i, j - i));
            i = j + 1;
        }
        if (w.empty() || w.size() > 6)
            return false;
        for (size_t i = 0; i + 1 < w.size(); ++i)
            if (IsCountWord(w[i]) && (w[i + 1].rfind("sentence", 0) == 0 || w[i + 1].rfind("word", 0) == 0 ||
                                      w[i + 1].rfind("line", 0) == 0))
                return true;
        return w[0] == "word" && w.size() >= 2 && w[1] == "count";
    }
}

std::string StripModelChatter(const std::string& text)
{
    std::string s = StripTagBlocks(text);

    // Gemma ticks its rules off after the answer: "... undead. - OK. Check constraints: No game mechanics? Yes."
    {
        std::string low = Lower(s);
        for (char const* tail : { "check constraints", "constraint check", "checking constraints", "self-check", "check the rules" })
        {
            size_t at = low.find(tail);
            if (at != std::string::npos)
            {
                s.erase(at);
                low.erase(at);
            }
        }
        for (char const* tick : { " - OK.", " - Ok.", " - ok.", " -OK.", " - OK", " – OK." })
            for (size_t at; (at = s.find(tick)) != std::string::npos;)
                s.erase(at, std::string(tick).size());
    }

    // bracketed rule notes anywhere
    for (char const* pair : { "()", "[]" })
        for (size_t a = 0; (a = s.find(pair[0], a)) != std::string::npos;)
        {
            size_t b = s.find(pair[1], a + 1);
            if (b != std::string::npos && b - a < 48 && IsRuleNote(s.substr(a + 1, b - a - 1)))
                s.erase(a, b - a + 1);
            else
                ++a;
        }

    // a trailing note after the last sentence: "... gone. 2 sentences okay" / "... gone. - Two sentences."
    for (int round = 0; round < 2; ++round)
    {
        std::string t = Trim(s);
        size_t cut = t.find_last_of(".!?", t.size() >= 2 ? t.size() - 2 : 0);
        if (cut != std::string::npos && IsRuleNote(t.substr(cut + 1)))
            s = t.substr(0, cut + 1);
    }

    // an opener addressed to the prompt, not to the reader
    {
        std::string t = Trim(s);
        std::string low = Lower(t);
        static char const* const openers[] = { "okay, here", "ok, here", "sure, here", "here is", "here's", "alright, here" };
        for (char const* o : openers)
            if (low.rfind(o, 0) == 0)
            {
                size_t colon = t.find(':');
                if (colon != std::string::npos && colon < 80)
                    s = t.substr(colon + 1);
                break;
            }
        t = Trim(s);
        low = Lower(t);
        for (char const* o : { "okay. ", "okay, ", "ok. ", "sure. ", "sure! ", "alright. " })
            if (low.rfind(o, 0) == 0 && t.size() > 20)
            {
                s = t.substr(std::string(o).size());
                break;
            }
    }

    // sentences glued together: "gone.The" -> "gone. The" (not "3.5" and not "e.g.")
    std::string out;
    out.reserve(s.size() + 8);
    for (size_t i = 0; i < s.size(); ++i)
    {
        out += s[i];
        if ((s[i] == '.' || s[i] == '!' || s[i] == '?') && i + 1 < s.size() && i > 1 &&
            std::isupper(static_cast<unsigned char>(s[i + 1])) && std::islower(static_cast<unsigned char>(s[i - 1])) &&
            std::islower(static_cast<unsigned char>(s[i - 2])))
            out += ' ';
    }
    return Trim(out);
}

std::string UnwrapQuotedReply(const std::string& text)
{
    std::string s = Trim(text);
    if (s.size() < 2)
        return s;

    const char first = s.front();
    const char last  = s.back();

    const bool doubleQuoted = (first == '"' && last == '"');
    const bool singleQuoted = (first == '\'' && last == '\'');

    if (!doubleQuoted && !singleQuoted)
        return s;

    // Only unwrap when the quotes actually bracket the whole line -- if the
    // same quote character appears in between, this is dialogue, not wrapping.
    std::string inner = s.substr(1, s.size() - 2);
    if (inner.find(first) != std::string::npos)
        return s;

    return Trim(inner);
}

std::string StripSpeakerPrefix(const std::string& text, const std::string& botName)
{
    std::string s = Trim(text);
    if (s.empty())
        return s;

    auto lower = [](std::string v)
    {
        for (char& c : v)
            c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
        return v;
    };

    // "<Name> msg" and "[Name] msg"
    if (s.front() == '<' || s.front() == '[')
    {
        const char closer = (s.front() == '<') ? '>' : ']';
        size_t end = s.find(closer);
        if (end != std::string::npos && end <= botName.size() + 2)
        {
            std::string inner = Trim(s.substr(1, end - 1));
            if (!botName.empty() && lower(inner) == lower(botName))
                return Trim(s.substr(end + 1));
        }
    }

    // "Name: msg" -- only strip when the name matches this bot, so a reply
    // that legitimately opens with "Warning: ..." survives.
    if (!botName.empty() && s.size() > botName.size())
    {
        if (lower(s.substr(0, botName.size())) == lower(botName))
        {
            size_t p = botName.size();
            while (p < s.size() && IsSpace(static_cast<unsigned char>(s[p])))
                ++p;
            if (p < s.size() && (s[p] == ':' || s[p] == '-'))
                return Trim(s.substr(p + 1));
        }
    }

    return s;
}

std::string CollapseWhitespace(const std::string& text)
{
    std::string out;
    out.reserve(text.size());

    bool pendingSpace = false;
    for (char ch : text)
    {
        if (IsSpace(static_cast<unsigned char>(ch)))
        {
            pendingSpace = !out.empty();
            continue;
        }
        if (pendingSpace)
        {
            out.push_back(' ');
            pendingSpace = false;
        }
        out.push_back(ch);
    }

    return out;
}

std::string StripMarkdown(const std::string& text)
{
    std::string s = text;

    // Fenced code blocks first, so their contents don't get partially eaten.
    for (;;)
    {
        size_t open = s.find("```");
        if (open == std::string::npos)
            break;
        size_t close = s.find("```", open + 3);
        if (close == std::string::npos)
        {
            s.erase(open);
            break;
        }
        s.erase(open, (close + 3) - open);
    }

    std::string out;
    out.reserve(s.size());

    bool atLineStart = true;
    for (size_t i = 0; i < s.size(); ++i)
    {
        const char c = s[i];

        if (atLineStart)
        {
            // Leading heading markers, blockquotes and bullets.
            if (c == '#' || c == '>')
                continue;
            if ((c == '-' || c == '*' || c == '+') &&
                i + 1 < s.size() && s[i + 1] == ' ')
            {
                ++i; // also swallow the space
                continue;
            }
            if (!IsSpace(static_cast<unsigned char>(c)))
                atLineStart = false;
        }

        if (c == '\n')
        {
            atLineStart = true;
            out.push_back(c);
            continue;
        }

        // Emphasis and inline code markers.
        if (c == '*' || c == '_' || c == '`' || c == '~')
            continue;

        out.push_back(c);
    }

    return out;
}

std::string StripDecorativeUnicode(const std::string& text)
{
    std::string out;
    out.reserve(text.size());

    size_t i = 0;
    while (i < text.size())
    {
        size_t seqLen = 1;
        uint32_t cp = DecodeUtf8(text, i, seqLen);

        // Fold smart punctuation the model likes to emit down to ASCII.
        switch (cp)
        {
            case 0x2018: case 0x2019: case 0x201B:
                out.push_back('\'');
                continue;
            case 0x201C: case 0x201D: case 0x201F:
                out.push_back('"');
                continue;
            case 0x2013: case 0x2014: case 0x2212:
                out.push_back('-');
                continue;
            case 0x2026:
                out.append("...");
                continue;
            case 0x00A0: case 0x2007: case 0x202F:
                out.push_back(' ');
                continue;
            default:
                break;
        }

        if (cp == 0xFFFD)
            continue;

        // Keep ASCII and the Latin-1 / Latin Extended-A range so accented
        // names survive; drop arrows, dingbats, emoji and CJK.
        if (cp <= 0x7F || (cp >= 0xA0 && cp <= 0x24F))
        {
            AppendUtf8(out, cp);
            continue;
        }

        // Everything else is decoration the 3.3.5 client renders as boxes.
    }

    return out;
}

std::string ClampReplyLength(const std::string& text, uint32_t maxLen)
{
    if (maxLen == 0 || text.size() <= maxLen)
        return text;

    // Back off to a UTF-8 boundary at or before maxLen.
    size_t cut = maxLen;
    while (cut > 0 && (static_cast<unsigned char>(text[cut]) & 0xC0) == 0x80)
        --cut;

    std::string head = text.substr(0, cut);

    // Prefer ending on a complete sentence if one lands in the last third.
    const size_t minSentence = head.size() > 40 ? head.size() * 2 / 3 : 0;
    size_t bestSentence = std::string::npos;
    for (size_t i = head.size(); i > minSentence; --i)
    {
        const char c = head[i - 1];
        if (c == '.' || c == '!' || c == '?')
        {
            bestSentence = i;
            break;
        }
    }
    if (bestSentence != std::string::npos)
        return Trim(head.substr(0, bestSentence));

    // Otherwise cut at the last word boundary so we never truncate mid-word.
    size_t lastSpace = head.find_last_of(' ');
    if (lastSpace != std::string::npos && lastSpace > head.size() / 2)
        head.erase(lastSpace);

    return Trim(head);
}

// --------------------------------------------------------------------------

std::string ProcessLlmResponse(const std::string& raw,
                               const std::string& botName,
                               uint32_t* outEmoteId)
{
    if (outEmoteId)
        *outEmoteId = 0;

    if (raw.empty())
        return "";

    std::string s = raw;

    s = StripThinkTags(s);
    s = StripModelChatter(s);
    if (s.empty())
        return "";

    // Before StripMarkdown, not after. StripMarkdown removes every '*', so by
    // the time this used to run the "*waves*" gesture form could never match --
    // only [emote:name] and /wave survived. ExtractEmoteTag leaves the words of
    // a non-gesture asterisk span in place, so emphasis still reads correctly
    // once StripMarkdown takes the markers off below.
    {
        uint32_t emote = ExtractEmoteTag(s);
        if (outEmoteId)
            *outEmoteId = emote;
    }

    if (g_ResponseStripMarkdown)
        s = StripMarkdown(s);

    s = CollapseWhitespace(s);
    s = UnwrapQuotedReply(s);
    s = StripSpeakerPrefix(s, botName);

    if (g_ResponseStripDecorativeUnicode)
        s = StripDecorativeUnicode(s);

    // Unwrap again: stripping a prefix or a tag can expose wrapping quotes
    // that were not on the outside before.
    s = UnwrapQuotedReply(s);
    s = CollapseWhitespace(s);
    s = ClampReplyLength(s, g_MaxReplyLength);

    return Trim(s);
}
