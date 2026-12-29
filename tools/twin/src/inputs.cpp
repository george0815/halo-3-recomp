// Made-up numbers, and the inputs that are made of them.
//
// A function that expects the address of a player does nothing interesting with a number such as 0x9E3779B9. So the random numbers here look
// like those of the game: many small ones, -1 ("none"), addresses, fractions such as 0.5, and the numbers that the tested function
// itself works with.
#include "twin.h"

#include <algorithm>
#include <cstdio>
#include <cstdlib>

namespace twin
{
    static const Input g_noInput;
    const Input* g_input = &g_noInput;

    uint64_t Mix(uint64_t x)
    {
        // The well-known "splitmix64": neighbouring numbers give results that have nothing to do with each other
        x += 0x9E3779B97F4A7C15ull;
        x = (x ^ (x >> 30)) * 0xBF58476D1CE4E5B9ull;
        x = (x ^ (x >> 27)) * 0x94D049BB133111EBull;
        return x ^ (x >> 31);
    }

    uint32_t BitsOf(float value)
    {
        uint32_t bits;
        memcpy(&bits, &value, 4);
        return bits;
    }
    float FloatOf(uint32_t bits)
    {
        float value;
        memcpy(&value, &bits, 4);
        return value;
    }
    double DoubleOf(uint64_t bits)
    {
        double value;
        memcpy(&value, &bits, 8);
        return value;
    }

    // Two of three are numbers that are common in the game; the others lie between -20 and 20
    uint32_t RandomFraction(Random& random)
    {
        static const float usual[] = { 0, 1, -1, .5f, 2, 1.5f, -0.25f, 30, 0.1f };
        const uint64_t dice = random();
        return BitsOf(dice % 3 ? usual[(dice >> 8) % 9] : float(int32_t(dice >> 16) % 20000) / 997.f);
    }

    // A number of 8, 16 or 32 bits
    uint32_t RandomSmall(Random& random, int bits)
    {
        const uint64_t dice = random();
        const uint32_t mask = bits == 32 ? ~0u : (1u << bits) - 1;
        if (dice % 10 < 4)
            return (dice >> 8) % 4;
        if (dice % 10 < 5)
            return mask;  // -1
        // One of the tested function's own numbers, now and then the next one after it
        const std::vector<uint32_t>& numbers = g_tested->numbers;
        if (dice % 10 < 8 && !numbers.empty())
            return (numbers[(dice >> 8) % numbers.size()] + ((dice >> 40) % 8 == 0 ? 1 : 0)) & mask;
        return (dice >> 16) & mask;
    }

    // Ordinary inputs have all their things within half a megabyte: then records overlap now and then, and a native that keeps a number while
    // it changes in memory is caught. Tame inputs have them far apart, as in the game
    uint32_t RandomPointer(Random& random)
    {
        const bool isEven = (g_input->seed & kEven) != 0;
        if (g_options.isTame)
            return kThings + uint32_t(random() & (isEven ? 0xFFFFF0 : 0xFFFFFC));
        return kThings + uint32_t(random() & (isEven ? 0x7FFF0 : 0x7FFFC));
    }

    uint32_t RandomWord(Random& random)
    {
        const uint32_t dice = random() % 100;
        if (dice < 18)
            return random() % 4;
        if (dice < 26)
            return ~0u;
        // Tame inputs need more pointers, because each number that isn't one ends the run when it is used as one
        if (dice < (g_options.isTame ? 40 : 48) || (g_options.isTame && dice >= 86))
            return RandomPointer(random);
        // The game's handles: a salt in the upper half, a number in the lower one. ("Salt": something that is different for each new thing that gets
        // the same number)
        if (dice < 54)
            return uint32_t(random() % 0x10000) << 16 | uint32_t(random() % 64);
        if (dice < 66)
            return RandomFraction(random);
        if (dice < 76)
            return RandomSmall(random, 32);
        // Two numbers of 16 bits, or four of 8 bits
        if (dice < 86)
            return RandomSmall(random, 16) << 16 | RandomSmall(random, 16);
        if (dice < 97)
            return RandomSmall(random, 8) << 24 | RandomSmall(random, 8) << 16 | RandomSmall(random, 8) << 8 | RandomSmall(random, 8);
        return uint32_t(random());
    }

    // ---- numbers that are put in by hand
    // The call in the upper 16 bits, then 3 bits for the argument and 13 for the offset, which can be negative
    uint32_t CodeOf(size_t call, int argument, int offset)
    {
        return uint32_t(call) << 16 | uint32_t(argument - 3) << 13 | (uint32_t(offset + 2048) & 0x1FFF);
    }
    int ArgumentOf(uint32_t code)
    {
        return int(code >> 13 & 7) + 3;
    }
    int OffsetOf(uint32_t code)
    {
        return int(code & 0x1FFF) - 2048;
    }

    const Put* FindPut(char kind, uint32_t where)
    {
        for (const Put& put : g_input->puts)
            if (put.kind == kind && put.where == where)
                return &put;
        return nullptr;
    }

    void AddPut(Input& input, const Put& put)
    {
        // Places that only overlap keep both numbers, and the later one wins
        for (Put& other : input.puts)
            if (other.kind == put.kind && other.where == put.where && other.size == put.size && other.call == put.call)
            {
                other.value = put.value;
                return;
            }
        input.puts.push_back(put);
    }

    // ---- an input as text, for the results and for -v: "34952819112/mA5021F40.4=3/a2.4=0/c82A01230.2=1:4"
    //   the seed twice, plus 1 if called functions change numbers; "t" behind it: tame
    //   then for each number: its kind, where.how many bytes=the number, and for the kind c also the call
    std::string TextOf(const Input& input)
    {
        std::string text = std::to_string(input.seed << 1 | (input.changes ? 1 : 0)) + (g_options.isTame ? "t" : "");
        for (const Put& put : input.puts)
        {
            char part[64];
            snprintf(part, sizeof part, "/%c%X.%d=%llX", put.kind, put.where, put.size, static_cast<unsigned long long>(put.value));
            text += part;
            if (put.kind == kChanged)
                text += ":" + std::to_string(put.call);
        }
        return text;
    }

    Input ReadInput(const char* text)
    {
        Input input;
        char* rest;
        const uint64_t first = strtoull(text, &rest, 10);
        input.seed = first >> 1;
        input.changes = (first & 1) != 0;
        if (*rest == 't')
        {
            g_options.isTame = true;
            ++rest;
        }
        while (*rest == '/')
        {
            Put put;
            put.kind = rest[1];
            put.where = uint32_t(strtoul(rest + 2, &rest, 16));
            put.size = uint8_t(strtoul(rest + 1, &rest, 10));
            put.value = strtoull(rest + 1, &rest, 16);
            if (*rest == ':')
                put.call = uint32_t(strtoul(rest + 1, &rest, 10));
            input.puts.push_back(put);
        }
        return input;
    }

    std::string Hex(uint32_t value)
    {
        char text[16];
        snprintf(text, sizeof text, "%08X", value);
        return text;
    }
}
