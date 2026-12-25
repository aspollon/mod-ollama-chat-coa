# Writes src/CoaPeopleNames.h from tools/peoples.py: python3 tools/gen_people_names.py src/CoaPeopleNames.h
import os, sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__))); from peoples import P
def arr(xs): return "{ " + ", ".join('"%s"' % ("" if x == "-" else x) for x in xs) + " }"
out = ['''// Names of every people of CoA and CoA Custom, for the random bots (patch on mod-playerbots) and for townsfolk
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
    static std::vector<People> const all = {''']
for p in P:
    out.append('        { "%s", "%s",\n          %s,\n          %s,\n          %s,\n          %s,\n          %s,\n          %s },' % (
        p['key'], p['match'], arr(p['mpre']), arr(p['msuf'] or ['-']), arr(p['fpre']), arr(p['fsuf'] or ['-']), arr(p['s1']), arr(p['s2'])))
out.append('''    };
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
''')
open(sys.argv[1], 'w').write("\n".join(out))
