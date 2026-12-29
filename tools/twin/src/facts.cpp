// Reads what facts.py has found out about the game's functions (originals.txt), and what the natives call (natives.txt). Each line begins with a
// word that says what is in it, and then the address of the function. prepare.py writes both files.
#include "twin.h"

#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <sstream>
#include <unordered_set>

// All originals; the arrays are in stand_ins.cpp, which prepare.py writes
extern PPCFunc* const g_originals[];
extern const uint32_t g_originalAddresses[];
extern const size_t g_originalCount;

namespace twin
{
    namespace
    {
        std::unordered_map<uint32_t, Facts> g_facts;
        std::unordered_map<uint32_t, uint16_t> g_beforeCalls;
        std::unordered_map<uint32_t, PPCFunc*> g_originalsByAddress;
        std::unordered_set<uint32_t> g_variables;
        uint32_t g_countOfWays;

        // "function 820B36B8 18 0 0 31u 24": arguments, fractions, arguments of 8 bytes, a letter for each other fact, room for registers
        void ReadFunction(std::istream& line, Facts& facts)
        {
            std::string letters;
            line >> facts.arguments >> facts.fractions >> facts.wholeArguments >> letters >> std::dec >> facts.roomForRegisters;
            const auto Has = [&](char letter) { return letters.find(letter) != std::string::npos; };
            facts.changesR3 = Has('3');
            facts.changesF1 = Has('1');
            facts.hasWholeAnswer = Has('w');
            facts.answersWithFraction = Has('f');
            facts.isQuiet = Has('q');
            facts.isHarmless = Has('h');
            facts.answer = Has('u') ? Answer::kUnused : Has('?') ? Answer::kUnclear : Answer::kUsed;
        }

        // "r3:16:4" reads 4 bytes at r3 + 16; "w4:0:4f!" writes a fraction at r4 + 0, and in any case (!)
        void ReadPlaces(std::istream& line, Facts& facts)
        {
            std::string word;
            while (line >> word)
            {
                char how, more[3] = "";
                int argument, offset, size;
                if (sscanf(word.c_str(), "%c%d:%d:%d%2s", &how, &argument, &offset, &size, more) < 4)
                    continue;
                const bool isFraction = strchr(more, 'f') != nullptr, isAlways = strchr(more, '!') != nullptr;
                (how == 'w' ? facts.writes : facts.reads).push_back({ uint8_t(argument), uint8_t(size), isFraction, isAlways, int16_t(offset) });
            }
        }

        // "82081234:510:2": the branch at this address has the ways 510 and 511; "s" at the end: a switch
        void ReadBranches(std::istream& line, Facts& facts)
        {
            std::string word;
            while (line >> word)
            {
                Branch branch{};
                char more = 0;
                if (sscanf(word.c_str(), "%x:%u:%u%c", &branch.address, &branch.firstWay, &branch.ways, &more) < 3)
                    continue;
                branch.isSwitch = more == 's';
                facts.branches.push_back(branch);
            }
        }

        std::vector<uint32_t> ReadNumbers(std::istream& line)
        {
            std::vector<uint32_t> numbers;
            for (uint32_t number; line >> number;)
                numbers.push_back(number);
            return numbers;
        }

        void ReadFile(const char* name)
        {
            std::ifstream file(name);
            if (!file)
            {
                fprintf(stderr, "%s isn't there: run tools/twin/compare.sh, which makes it\n", name);
                exit(1);
            }
            for (std::string text, what; std::getline(file, text);)
            {
                std::istringstream line(text);
                uint32_t address;
                line >> what >> std::hex >> address;
                if (what == "function")
                    ReadFunction(line, g_facts[address]);
                else if (what == "places")
                    ReadPlaces(line, g_facts[address]);
                else if (what == "tables")
                    g_facts[address].tablePlaces = ReadNumbers(line);
                else if (what == "branches")
                    ReadBranches(line, g_facts[address]);
                else if (what == "numbers")
                    g_facts[address].numbers = ReadNumbers(line);
                else if (what == "hidden")
                    g_facts[address].hiddenNumbers = ReadNumbers(line);
                else if (what == "native")
                    g_facts[address].callsOfNative = ReadNumbers(line);
                else if (what == "before")
                    line >> g_beforeCalls[address];
                else if (what == "variable")
                    g_variables.insert(address);
                else if (what == "ways")
                    g_countOfWays = address;
            }
        }
    }

    const Facts* FindFacts(uint32_t address)
    {
        const auto found = g_facts.find(address);
        return found == g_facts.end() ? nullptr : &found->second;
    }

    bool IsVariable(uint32_t address)
    {
        return g_variables.count(address & ~3u) != 0;
    }

    uint16_t RegistersBeforeCall(uint32_t back)
    {
        const auto found = g_beforeCalls.find(back);
        return found == g_beforeCalls.end() ? 0 : found->second;
    }

    uint32_t CountWays()
    {
        return g_countOfWays;
    }

    PPCFunc* FindOriginal(uint32_t address)
    {
        const auto found = g_originalsByAddress.find(address);
        return found == g_originalsByAddress.end() ? nullptr : found->second;
    }

    std::vector<Native>& Natives()
    {
        static std::vector<Native> natives;
        return natives;
    }

    Registration::Registration(uint32_t address, const char* name, Body body, int kind, const char* file)
    {
        Natives().push_back({ address, name, body, kind, file });
    }

    void ReadFacts()
    {
        ReadFile("originals.txt");
        ReadFile("natives.txt");
        for (size_t i = 0; i < g_originalCount; ++i)
            g_originalsByAddress[g_originalAddresses[i]] = g_originals[i];
    }
}
