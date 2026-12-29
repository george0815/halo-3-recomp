// Reading values from a text by a pattern such as "%d %f": the heart of the C library's functions scanf, fscanf and sscanf.
//
// It calls other functions of the game or changes its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "cseries/c_library.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/variables_program.h"

#include <cstdint>

H3_GAME_FUNCTION(820830E8, text_input_read_values);
H3_GAME_FUNCTION(821885A0, character_to_wide);
H3_GAME_FUNCTION(8258F820, isleadbyte);
H3_GAME_FUNCTION(82590D78, game_free);
H3_GAME_FUNCTION(82591FF8, crt_get_printf_count_output);
H3_GAME_FUNCTION(82593A98, game_isdigit);
H3_GAME_FUNCTION(82593AB8, game_isxdigit);
H3_GAME_FUNCTION(82593AD8, game_isspace);
H3_GAME_FUNCTION(82594148, game_ungetc);
H3_GAME_FUNCTION(82594328, crt_fill_file_buffer);
H3_GAME_FUNCTION(82596400, crt_make_room_for_fraction);

namespace
{
    using namespace h3::native::objects::call_helpers;
    using namespace h3::native::cseries::c_library;
    using namespace h3::native::vars;
    using h3::native::Call;
    using h3::native::CallIndirect;
    using h3::native::GuestFrame;
    using h3::native::objects::Load16;
    using h3::native::objects::Load32;
    using h3::native::objects::Load8;
    using h3::native::objects::ShiftBit;

    constexpr int32_t kEnd = -1;  // instead of a letter: the text is over

    // What stands between a % and the letter that says what kind of value it is
    struct Wish
    {
        uint32_t to = 0;           // where the value goes
        uint32_t width = 0;        // how many letters it may have
        bool hasWidth = false;
        bool isSkipped = false;    // %*d: read it, but store it nowhere
        bool has64Bits = false;
        int32_t size = 1;          // 0 for a number of 16 bits, 1 for 32; fractions: 0 float, 1 float, 2 double (h and l count down and up)
        int32_t letterSize = 0;    // more than 0: 16 bits for each letter
        uint32_t kind = 0;         // the letter, always a small one
    };
    enum class Result
    {
        kFits,     // go on behind it
        kWrong,    // the text has something else there
        kWrongAndGiveBack,  // the same, and the last letter wasn't used
        kStop      // give up because of a wrong argument
    };

    // Reads one text by one pattern
    class Reader
    {
    public:
        Reader(PPCContext& ctx, uint8_t* base, uint32_t file, uint32_t pattern, uint32_t values, const GuestFrame& frame)
            : ctx(ctx), base(base), file(file), pattern(pattern), values(values), fractionAt(frame.Address(4)), wideLetter(frame.Address(16)),
              isFractionMoved(frame.Address(20)), fractionSize(frame.Address(24)), bytes(frame.Address(40)), wanted(frame.Address(64)),
              fractionBuffer(frame.Address(96))
        {
            constexpr uint32_t kFractionBytes = 350;
            Store32(fractionAt, fractionBuffer);
            Store32(isFractionMoved, 0);
            Store16(wideLetter, 0);
            Store32(fractionSize, kFractionBytes);
        }

        uint32_t Read()
        {
            if (Load8(pattern) == 0)
                return 0;
            while (Load8(pattern) != 0)
            {
                // A space in the pattern stands for any number of spaces, also for none
                if (IsSpace(Load8(pattern)))
                {
                    GiveBack(SkipSpaces());
                    do
                        ++pattern;
                    while (IsSpace(Load8(pattern)));
                    continue;
                }
                const Result result = Load8(pattern) == '%' ? ReadValue() : ReadSameLetter();
                if (result == Result::kWrongAndGiveBack && letter != kEnd)
                    Call(ctx, base, game_ungetc, uint32_t(letter), file);
                if (result != Result::kFits)
                    break;
                // At the end of the text only %n still makes sense
                if (letter == kEnd && (Load8(pattern) != '%' || Load8(pattern + 1) != 'n'))
                    break;
            }
            if (Load32(isFractionMoved) == 1)
                Call(ctx, base, game_free, Load32(fractionAt));
            // The text ended before anything of the pattern was found
            if (letter == kEnd && found == 0 && uint8_t(matches) == 0)
                return kNone;
            return found;
        }

    private:
        // ---- Letters ----

        // The next letter of the text, or kEnd
        int32_t Next()
        {
            ++used;
            const uint32_t left = Load32(file + in_file::kLeft) - 1;
            Store32(file + in_file::kLeft, left);
            if (int32_t(left) < 0)
                return int32_t(Call(ctx, base, crt_fill_file_buffer, file));
            const uint32_t at = Load32(file + in_file::kNext), what = Load8(at);
            Store32(file + in_file::kNext, at + 1);
            return int32_t(what);
        }
        void GiveBack(int32_t what)
        {
            --used;
            if (what != kEnd)
                Call(ctx, base, game_ungetc, uint32_t(what), file);
        }
        bool IsSpace(uint32_t what) { return Call(ctx, base, game_isspace, what) != 0; }
        bool IsDigit(int32_t what) { return Call(ctx, base, game_isdigit, uint32_t(what) & 0xFF) != 0; }
        bool IsLeadByte(int32_t what) { return Call(ctx, base, isleadbyte, uint32_t(what) & 0xFF) != 0; }
        // Gives the first letter that isn't a space
        int32_t SkipSpaces()
        {
            int32_t what = 0;
            do
                what = Next();
            while (what != kEnd && IsSpace(uint32_t(what) & 0xFF));
            return what;
        }

        // An ordinary letter of the pattern: the text must have the same one
        Result ReadSameLetter()
        {
            letter = Next();
            if (int32_t(Load8(pattern++)) != letter)
                return Result::kWrongAndGiveBack;
            if (!IsLeadByte(letter))
                return Result::kFits;
            // It has two bytes
            const int32_t second = Next();
            if (int32_t(Load8(pattern++)) != second)
            {
                if (second != kEnd)
                    Call(ctx, base, game_ungetc, uint32_t(second), file);
                return Result::kWrongAndGiveBack;
            }
            --used;
            return Result::kFits;
        }

        // ---- What comes behind a % ----

        // Reads the pattern up to the letter for the kind
        Wish ReadWish()
        {
            Wish wish;
            int8_t skips = 0, size = 1, letterSize = 0;
            for (bool isDone = false; !isDone;)
            {
                const uint32_t now = Load8(++pattern);
                if (Call(ctx, base, game_isdigit, now) != 0)
                {
                    wish.hasWidth = true;
                    wish.width = wish.width * 10 + now - '0';
                    continue;
                }
                switch (now)
                {
                case 'F':  // these two have no meaning any more
                case 'N':
                    break;
                case '*':
                    ++skips;
                    break;
                case 'h':
                    --size;
                    --letterSize;
                    break;
                case 'L':
                    ++size;
                    break;
                case 'l':
                    if (Load8(pattern + 1) == 'l')
                    {
                        ++pattern;
                        wish.has64Bits = true;
                        break;
                    }
                    ++size;
                    ++letterSize;
                    break;
                case 'w':
                    ++letterSize;
                    break;
                case 'I':
                {
                    // I64 and I32; a single I before a whole number has no meaning
                    const uint32_t next = Load8(pattern + 1);
                    if ((next == '6' && Load8(pattern + 2) == '4') || (next == '3' && Load8(pattern + 2) == '2'))
                    {
                        pattern += 2;
                        wish.has64Bits |= next == '6';
                    }
                    else
                        isDone = next != 'd' && next != 'i' && next != 'o' && next != 'x' && next != 'X';
                    break;
                }
                default:
                    isDone = true;
                    break;
                }
            }
            wish.isSkipped = skips != 0;
            wish.size = size;
            // The place where the value goes is the next one in the list: 8 bytes each, the address in the second half
            valuesBefore = values;
            if (!wish.isSkipped)
            {
                values = ((values + 7) & ~7u) + 8;
                wish.to = Load32(values - 4);
            }
            // %S and %C are texts with 16 bits for each letter
            const uint32_t kind = Load8(pattern);
            wish.letterSize = letterSize != 0 ? letterSize : kind == 'S' || kind == 'C' ? 1 : -1;
            wish.kind = kind | 0x20;
            return wish;
        }

        Result ReadValue()
        {
            Wish wish = ReadWish();
            // Spaces before a value don't count, except for single letters and for sets of letters
            if (wish.kind != 'n')
            {
                letter = wish.kind != 'c' && wish.kind != '{' ? SkipSpaces() : Next();
                if (letter == kEnd)
                    return Result::kWrong;
            }
            if (wish.hasWidth && wish.width == 0)
                return Result::kWrongAndGiveBack;

            Result result = Result::kFits;
            switch (wish.kind)
            {
            case 'c':
                if (!wish.hasWidth)
                {
                    wish.hasWidth = true;
                    ++wish.width;
                }
                result = ReadText(wish);
                break;
            case 's':
                result = ReadText(wish);
                break;
            case '{':  // (a [ in the pattern)
                ReadSet();
                result = ReadText(wish);
                break;
            case 'd':
            case 'i':
            case 'o':
            case 'p':
            case 'u':
            case 'x':
                result = ReadWhole(wish);
                break;
            case 'e':
            case 'f':
            case 'g':
                result = ReadFraction(wish);
                break;
            case 'n':
                // No value: how many letters were read so far
                if (!wish.isSkipped && Call(ctx, base, crt_get_printf_count_output) != 0)
                    StoreWhole(wish, 0, used);
                break;
            default:
                // Any other letter stands for itself, such as in %%
                if (int32_t(Load8(pattern)) != letter)
                    return Result::kWrongAndGiveBack;
                --matches;
                if (!wish.isSkipped)
                    values = valuesBefore;
                break;
            }
            if (result == Result::kFits)
            {
                ++matches;
                ++pattern;
            }
            return result;
        }

        // Which letters belong to a set such as [a-z] or [^,]: a bit for each of the 256
        void ReadSet()
        {
            ++pattern;
            isOthers = Load8(pattern) == '^';
            if (isOthers)
                ++pattern;
            for (uint32_t at = 0; at < 32; at += 8)
                Store64(wanted + at, 0);
            const auto Want = [&](uint32_t what) { Store8(wanted + (what >> 3), Load8(wanted + (what >> 3)) | 1 << (what & 7)); };

            // A ] at the beginning is a member and not the end
            uint32_t before = 0;
            if (Load8(pattern) == ']')
            {
                Store8(wanted + (']' >> 3), 1 << (']' & 7));
                before = ']';
                ++pattern;
            }
            while (Load8(pattern) != ']')
            {
                const uint32_t now = Load8(pattern++);
                if (now != '-' || before == 0 || Load8(pattern) == ']')
                {
                    before = now;
                    Want(now);
                    continue;
                }
                // From one letter to another. (If the last one is 255, the original never comes to an end)
                const uint32_t to = Load8(pattern++), first = before < to ? before : to, last = before < to ? to : before;
                for (uint32_t what = first; what <= last; what = (what + 1) & 0xFF)
                    Want(what);
                before = 0;
            }
        }

        // ---- The kinds of values ----

        // A text without spaces, a given number of letters, or letters of a set
        Result ReadText(Wish wish)
        {
            const bool isWide = wish.letterSize > 0;
            uint32_t to = wish.to, letters = 0;
            GiveBack(letter);
            while (!wish.hasWidth || wish.width-- != 0)
            {
                letter = Next();
                const auto IsWanted = [&] {
                    if (wish.kind == 'c')
                        return true;
                    if (wish.kind == 's')
                        return (letter < '\t' || letter > '\r') && letter != ' ';
                    const uint32_t bits = Load8(wanted + uint32_t(letter >> 3)) ^ (isOthers ? 0xFF : 0);
                    return (bits & ShiftBit(uint32_t(letter) & 7)) != 0;
                };
                if (letter == kEnd || !IsWanted())
                {
                    GiveBack(letter);
                    break;
                }
                ++letters;
                if (wish.isSkipped)
                    continue;
                if (!isWide)
                {
                    Store8(to++, uint32_t(letter));
                    continue;
                }
                Store8(bytes, uint32_t(letter));
                if (IsLeadByte(letter))
                    Store8(bytes + 1, uint32_t(Next()));
                constexpr uint32_t kLongestLetter = 172;  // in the language: how many bytes a letter can have
                Store16(wideLetter, '?');
                Call(ctx, base, character_to_wide, wideLetter, bytes, Load32(Load32(kLibraryLanguage) + kLongestLetter));
                Store16(to, Load16(wideLetter));
                to += 2;
            }
            if (letters == 0)
                return Result::kWrong;
            if (wish.isSkipped)
                return Result::kFits;
            ++found;
            if (wish.kind != 'c')
            {
                if (isWide)
                    Store16(to, 0);
                else
                    Store8(to, 0);
            }
            return Result::kFits;
        }

        void StoreWhole(const Wish& wish, uint64_t large, uint32_t number)
        {
            if (wish.has64Bits)
                Store64(wish.to, large);
            else if (wish.size != 0)
                Store32(wish.to, number);
            else
                Store16(wish.to, number);
        }

        // Reads the next letter, unless the value may not have more of them. Then it gives false
        bool NextOfValue(Wish& wish)
        {
            if (--wish.width == 0 && wish.hasWidth)
                return false;
            letter = Next();
            return true;
        }

        // A whole number: decimal, octal or hexadecimal
        Result ReadWhole(Wish wish)
        {
            if (wish.kind == 'p')
                wish.size = 1;
            uint32_t kind = wish.kind == 'i' ? uint32_t('d') : wish.kind;
            bool isDone = false, hasDigits = false;
            const bool isNegative = letter == '-';
            if (isNegative || letter == '+')
                isDone = !NextOfValue(wish);
            // The beginning can say what kind of number it is: 0x10 hexadecimal, 010 octal
            if ((wish.kind == 'i' || wish.kind == 'x') && letter == '0')
            {
                letter = Next();
                if (int8_t(letter) == 'x' || int8_t(letter) == 'X')
                {
                    letter = Next();
                    if (wish.hasWidth)
                    {
                        wish.width -= 2;
                        isDone |= int32_t(wish.width) < 1;
                    }
                    kind = 'x';
                }
                else
                {
                    hasDigits = true;
                    if (kind != 'x')
                    {
                        if (wish.hasWidth && --wish.width == 0)
                            isDone = true;
                        kind = 'o';
                    }
                    else
                    {
                        GiveBack(letter);
                        letter = '0';
                    }
                }
            }

            uint64_t large = 0;
            uint32_t number = 0;
            while (!isDone)
            {
                // One digit more. "A" to "F" are made to follow on "9"
                uint32_t radix = 0;
                if (kind == 'x' || kind == 'p')
                {
                    if (Call(ctx, base, game_isxdigit, uint32_t(letter) & 0xFF) != 0)
                    {
                        radix = 16;
                        if (!IsDigit(letter))
                            letter = (letter & ~0x20) - ('A' - '9' - 1);
                    }
                }
                else if (IsDigit(letter))
                    radix = kind != 'o' ? 10 : letter < '8' ? 8 : 0;
                if (radix == 0)
                {
                    GiveBack(letter);
                    break;
                }
                hasDigits = true;
                large = large * radix + uint64_t(int64_t(letter - '0'));
                number = number * radix + uint32_t(letter - '0');
                if (wish.hasWidth && --wish.width == 0)
                    isDone = true;
                else
                    letter = Next();
            }
            if (!hasDigits)
                return Result::kWrong;
            if (!wish.isSkipped)
            {
                ++found;
                StoreWhole(wish, isNegative ? 0 - large : large, isNegative ? 0 - number : number);
            }
            return Result::kFits;
        }

        // A fraction such as -1.5e10. Its letters are collected first, another function works out the value
        Result ReadFraction(Wish wish)
        {
            uint32_t length = 0;
            bool hasDigits = false;
            const auto Collect = [&](uint32_t what) {
                Store8(Load32(fractionAt) + length, what);
                ++length;
                return Call(ctx, base, crt_make_room_for_fraction, length, fractionSize, fractionAt, fractionBuffer, isFractionMoved) != 0;
            };
            const auto CollectDigits = [&] {
                while (IsDigit(letter) && wish.width-- != 0)
                {
                    hasDigits = true;
                    if (!Collect(uint32_t(letter) & 0xFF))
                        return false;
                    letter = Next();
                }
                return true;
            };

            if (letter == '-')
                Store8(Load32(fractionAt) + length++, '-');
            if (letter == '-' || letter == '+')
            {
                --wish.width;
                letter = Next();
            }
            if (!wish.hasWidth)
                wish.width = kNone;
            if (!CollectDigits())
                return Result::kWrong;
            // The sign between whole and fraction depends on the language
            constexpr uint32_t kNumberSigns = 188;
            const uint32_t point = Load8(Load32(Load32(Load32(kLibraryLanguage) + kNumberSigns)));
            if (int8_t(point) == int8_t(letter) && wish.width-- != 0)
            {
                letter = Next();
                if (!Collect(point) || !CollectDigits())
                    return Result::kWrong;
            }
            if (hasDigits && (letter == 'e' || letter == 'E') && wish.width-- != 0)
            {
                if (!Collect('e'))
                    return Result::kWrong;
                letter = Next();
                if (letter == '-' && !Collect('-'))
                    return Result::kWrong;
                if (letter == '-' || letter == '+')
                {
                    if (wish.width != 0)
                    {
                        --wish.width;
                        letter = Next();
                    }
                }
                if (!CollectDigits())
                    return Result::kWrong;
            }
            GiveBack(letter);
            if (!hasDigits)
                return Result::kWrong;
            if (!wish.isSkipped)
            {
                constexpr uint32_t kFromText = 28;
                ++found;
                const uint32_t text = Load32(fractionAt);
                Store8(text + length, 0);
                CallIndirect(ctx, base, Load32(kFractionFunctions + kFromText), uint32_t(wish.size - 1), wish.to, text, kLibraryLanguage);
            }
            return Result::kFits;
        }

        PPCContext& ctx;
        uint8_t* base;
        const uint32_t file;
        uint32_t pattern, values;
        uint32_t valuesBefore = 0;     // before the last value was taken from the list
        int32_t letter = 0;            // the last letter that was read, or kEnd
        uint32_t used = 0;             // how many letters were read
        uint32_t found = 0;            // how many values were stored
        uint32_t matches = 0;          // how many parts of the pattern fit
        bool isOthers = false;         // a set: all letters that are not in "wanted"

        // On the game's stack
        const uint32_t fractionAt;       // where the letters of a fraction are: the buffer below, or memory if that is too small
        const uint32_t wideLetter;
        const uint32_t isFractionMoved;  // 1: it is memory that must be given back
        const uint32_t fractionSize;     // how many letters there is room for
        const uint32_t bytes;            // the one or two bytes of a letter
        const uint32_t wanted;           // 32 bytes, see ReadSet
        const uint32_t fractionBuffer;
    };
}

// Reads values from a text by a pattern. Parts of the pattern that begin with % stand for values, for example "%d,%f" reads "3,1.5".
//   In:  r3 the file that the text comes from (or memory that is used like one); r4 the pattern; r5 not used here
//        r6 values: where the values go, 8 bytes for each, with an address in the second half
//   Out: r3 = how many values were stored, or -1 for an error, also if the text ended before the first one
// (name unconfirmed)
H3_REPLACE_INT(820830E8, text_input_read_values, {
    const uint32_t file = ctx.r3.u32, pattern = ctx.r4.u32, values = ctx.r6.u32;
    GuestFrame frame(ctx, base, 688 - 80);
    if (pattern == 0 || file == 0 || IsSpecialFile(ctx, base, file))
        return WrongArgument(ctx, base);
    return Reader(ctx, base, file, pattern, values, frame).Read();
})
