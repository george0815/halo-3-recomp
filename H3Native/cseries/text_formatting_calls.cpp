// Writing texts with values in them, such as "%d points": the heart of all of the C library's printing functions. There is one for texts with
// 8 bits for each letter, and one for texts with 16 bits.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "cseries/c_library.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/variables_program.h"

#include <algorithm>
#include <cstdint>

H3_GAME_FUNCTION(82082370, text_format_values);
H3_GAME_FUNCTION(82082F00, crt_data_block_get);
H3_GAME_FUNCTION(821885A0, character_to_wide);
H3_GAME_FUNCTION(8258F820, isleadbyte);
H3_GAME_FUNCTION(82590D78, game_free);
H3_GAME_FUNCTION(82590DD8, crt_malloc);
H3_GAME_FUNCTION(82591FF8, crt_get_printf_count_output);
H3_GAME_FUNCTION(82593208, crt_write_letter);
H3_GAME_FUNCTION(82594798, game_wctomb_s);
H3_GAME_FUNCTION(82594B50, crt_write_wide_letter);
H3_GAME_FUNCTION(82597C58, crt_write_letters);
H3_GAME_FUNCTION(8259AD00, crt_wide_format_values);
H3_GAME_FUNCTION(825A0410, OutputDebugStringW);
H3_GAME_FUNCTION(825A0480, OutputDebugStringA);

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

    // Bits: how a value is written
    enum : uint32_t
    {
        kPlusSign = 0x1,        // +5
        kSpaceForPlus = 0x2,    // a space where a minus could be
        kLeft = 0x4,            // filled with spaces on the right side
        kZeros = 0x8,           // filled with zeros
        kLong = 0x10,           // 32 bits, or a text with 16 bits for each letter
        kShort = 0x20,          // 16 bits
        kSigned = 0x40,         // can be negative
        kOtherForm = 0x80,      // 0x in front of hexadecimal numbers, always a point in fractions
        kNegative = 0x100,
        kOctalZero = 0x200,     // octal numbers begin with 0
        kWideLetters = 0x800,   // 16 bits for each letter
        kLongLong = 0x1000,     // 64 bits
        k64Bits = 0x8000        // the same
    };

    // What the letter that comes now is. Which one follows depends on the letter
    enum : uint32_t { kText = 0, kPercent = 1, kFlag = 2, kWidth = 3, kPoint = 4, kDigits = 5, kSize = 6, kKind = 7 };

    constexpr uint32_t kLetterKinds = 0x82003790, kNextStates = 0x820037B0;  // for each letter from ' ' to 'x'; {next state} for each kind and state
    constexpr uint32_t kNullText = 0x820037A4, kWideNullText = 0x820037A8;   // "(null)", when a text's address is 0
    constexpr uint32_t kBufferSize = 512, kMostDigits = 163, kRoomForDigits = 349;

    // Reads the bits that begin with a letter such as + or 0 behind the %
    uint32_t FlagOf(int32_t sign)
    {
        return sign == ' ' ? kSpaceForPlus : sign == '#' ? kOtherForm : sign == '+' ? kPlusSign : sign == '-' ? kLeft : sign == '0' ? kZeros : 0;
    }
}

// Writes a text to a file (or into memory that is used like one). Parts of the pattern that begin with % are replaced by the values, for example
// %5.2f by a fraction with 5 letters, 2 of them behind the point.
//   In:  r3 the file {.., +12 bits, ..}; r4 the pattern; r5 not used here; r6 the values, 8 bytes each
//   Out: r3 = how many letters were written, or -1 for an error
// (name unconfirmed)
H3_REPLACE_INT(82082380, text_output_formatted, {
    const uint32_t file = ctx.r3.u32;
    uint32_t pattern = ctx.r4.u32, values = ctx.r6.u32;
    GuestFrame frame(ctx, base, 1248);
    if (file == 0)
        return WrongArgument(ctx, base);
    if (IsSpecialFile(ctx, base, file) || pattern == 0)
        return WrongArgument(ctx, base);

    // The two files that would be shown in a window: a console has none, so they go to whoever looks for faults
    if (file == Call(ctx, base, crt_data_block_get) + 32 || file == Call(ctx, base, crt_data_block_get) + 64)
    {
        const uint32_t text = frame.Address(576);
        uint32_t length = Call(ctx, base, text_format_values, text, kBufferSize, pattern, values);
        if (length == kNone)
        {
            length = kBufferSize - 1;
            Store8(text + length, 0);
        }
        Call(ctx, base, OutputDebugStringA, text);
        return length;
    }

    const uint32_t countAt = frame.Address(0), lengthAt = frame.Address(4), prefix = frame.Address(8);
    const uint32_t letterLength = frame.Address(32), letter = frame.Address(36), fraction = frame.Address(48), buffer = frame.Address(64);
    const uint32_t bufferLast = buffer + kBufferSize - 1;
    Store32(countAt, 0);  // how many letters so far, -1 after an error
    Store32(lengthAt, 0);
    const auto Count = [&] { return int32_t(Load32(countAt)); };
    const auto WriteLetter = [&](uint32_t what) { Call(ctx, base, crt_write_letter, what, file, countAt); };
    const auto WriteText = [&](uint32_t text, uint32_t length) { Call(ctx, base, crt_write_letters, text, length, file, countAt); };
    const auto Fill = [&](uint32_t what, int32_t times) {
        for (; times > 0; --times)
        {
            WriteLetter(what);
            if (Count() == -1)
                break;
        }
    };
    // Every value takes 8 bytes; numbers with 32 bits are in the second half
    const auto NextValue = [&] {
        values = ((values + 7) & ~7u) + 8;
        return values - 8;
    };
    const auto TextLength = [](uint32_t text) {
        uint32_t length = 0;
        while (Load8(text + length) != 0)
            ++length;
        return length;
    };

    uint32_t state = kText, bits = 0, prefixLength = 0, text = 0, memory = 0, hexLetters = 0;
    int32_t width = 0, digits = 0;
    bool hasNoOutput = false, isWide = false;
    for (uint32_t now = Load8(pattern); now != 0; now = Load8(pattern))
    {
        const int32_t sign = int8_t(now);
        ++pattern;
        if (Count() < 0)
            break;
        const uint32_t kind = sign >= ' ' && sign <= 'x' ? Load8(kLetterKinds + uint32_t(sign)) & 0xF : 0;
        state = uint32_t(int32_t(int8_t(Load8(kNextStates + kind * 8 + state))) >> 4);

        if (state == kSize)
        {
            // How large the value is
            const uint32_t next = Load8(pattern), afterNext = next != 0 ? Load8(pattern + 1) : 0;
            if (sign == 'h')
                bits |= kShort;
            else if (sign == 'w')
                bits |= kWideLetters;
            else if (sign == 'l')
            {
                if (next == 'l')
                    ++pattern;
                bits |= next == 'l' ? kLongLong : kLong;
            }
            else if (sign == 'I')
            {
                if ((next == '6' && afterNext == '4') || (next == '3' && afterNext == '2'))
                {
                    pattern += 2;
                    bits = next == '6' ? bits | k64Bits : bits & ~k64Bits;
                }
                else if (next != 'd' && next != 'i' && next != 'o' && next != 'u' && next != 'x' && next != 'X')
                    state = kText;  // it means nothing, so it is written as it is
            }
            if (state == kSize)
                continue;
        }

        switch (state)
        {
        case kText:
            isWide = false;
            if (Call(ctx, base, isleadbyte, now) != 0)
            {
                // The first half of a letter with two bytes
                WriteLetter(now);
                now = Load8(pattern++);
                if (now == 0)
                    return WrongArgument(ctx, base);
            }
            WriteLetter(now);
            continue;
        case kPercent:
            bits = prefixLength = 0;
            digits = -1;
            width = 0;
            hasNoOutput = isWide = false;
            continue;
        case kFlag:
            bits |= FlagOf(sign);
            continue;
        case kWidth:
            // A * means that the number is one of the values
            width = sign == '*' ? int32_t(Load32(NextValue() + 4)) : int32_t(uint32_t(width) * 10 + uint32_t(sign - '0'));
            if (sign == '*' && width < 0)
            {
                bits |= kLeft;
                width = int32_t(0u - uint32_t(width));
            }
            continue;
        case kPoint:
            digits = 0;
            continue;
        case kDigits:
            digits = sign == '*' ? int32_t(Load32(NextValue() + 4)) : int32_t(uint32_t(digits) * 10 + uint32_t(sign - '0'));
            if (sign == '*' && digits < 0)
                digits = -1;
            continue;
        case kKind:
            break;
        default:
            continue;
        }

        // The last letter says what kind of value it is
        int32_t radix = 0;
        switch (sign)
        {
        case 'C':
        case 'c':
        {
            // A single letter
            if (sign == 'C' && (bits & (kWideLetters | kShort | kLong)) == 0)
                bits |= kWideLetters;
            const uint32_t value = NextValue();
            text = buffer;
            if ((bits & (kWideLetters | kLong)) != 0)
                hasNoOutput |= Call(ctx, base, game_wctomb_s, lengthAt, buffer, kBufferSize, uint32_t(Load16(value + 6))) != 0;
            else
            {
                const uint32_t what = Load32(value + 4);
                Store32(lengthAt, 1);
                Store8(buffer, what);
            }
            break;
        }
        case 'Z':
        {
            // A text that comes with its length {(short) how many bytes, .., +4 the text}
            const uint32_t counted = Load32(NextValue() + 4);
            if (counted == 0 || Load32(counted + 4) == 0)
            {
                text = Load32(kNullText);
                Store32(lengthAt, TextLength(text));
                break;
            }
            text = Load32(counted + 4);
            isWide = (bits & kWideLetters) != 0;
            Store32(lengthAt, uint32_t(isWide ? Short(counted) / 2 : Short(counted)));
            break;
        }
        case 'S':
        case 's':
        {
            // A text; at most as many letters as given behind the point
            if (sign == 'S' && (bits & (kWideLetters | kShort | kLong)) == 0)
                bits |= kWideLetters;
            const uint32_t most = digits == -1 ? 0x7FFFFFFF : uint32_t(digits);
            text = Load32(NextValue() + 4);
            const bool isLong = (bits & (kWideLetters | kLong)) != 0;
            if (text == 0)
                text = Load32(isLong ? kWideNullText : kNullText);
            uint32_t length = 0;
            if (isLong)
            {
                isWide = true;
                while (length != most && Load16(text + length * 2) != 0)
                    ++length;
            }
            else
                while (length != most && Load8(text + length) != 0)
                    ++length;
            Store32(lengthAt, length);
            break;
        }
        case 'n':
        {
            // Nothing is written; instead the value is an address where to put how many letters there are so far
            const uint32_t where = Load32(NextValue() + 4);
            if (Call(ctx, base, crt_get_printf_count_output) == 0)
                return WrongArgument(ctx, base);
            if ((bits & kShort) != 0)
                Store16(where, uint32_t(Count()) & 0xFFFF);
            else
                Store32(where, uint32_t(Count()));
            hasNoOutput = true;
            break;
        }
        case 'A':
        case 'E':
        case 'G':
        case 'a':
        case 'e':
        case 'f':
        case 'g':
        {
            // A fraction. The form with a capital letter also writes its own letters large
            const bool isLarge = sign < 'a';
            const uint32_t form = uint32_t(isLarge ? sign + 32 : sign);
            bits |= kSigned;
            text = buffer;
            uint32_t size = kBufferSize;
            if (digits < 0)
                digits = 6;
            else if (digits == 0)
                digits = form == 'g' ? 1 : 0;
            else
            {
                digits = std::min(digits, int32_t(kBufferSize));
                if (digits > int32_t(kMostDigits))
                {
                    // The buffer could be too small for so many
                    const uint32_t wanted = uint32_t(digits) + kRoomForDigits;
                    memory = Call(ctx, base, crt_malloc, wanted);
                    if (memory != 0)
                    {
                        text = memory;
                        size = wanted;
                    }
                    else
                        digits = kMostDigits;
                }
            }
            Store64(fraction, Load64(NextValue()));
            const auto Function = [&](uint32_t place) { return Load32(kFractionFunctions + place); };
            CallIndirect(ctx, base, Function(24), fraction, text, size, form, uint32_t(digits), isLarge ? 1u : 0u, kLibraryLanguage);
            if ((bits & kOtherForm) != 0 && digits == 0)
                CallIndirect(ctx, base, Function(36), text, kLibraryLanguage);  // adds the point
            if (form == 'g' && (bits & kOtherForm) == 0)
                CallIndirect(ctx, base, Function(32), text, kLibraryLanguage);  // removes zeros at the end
            if (Load8(text) == '-')
            {
                bits |= kNegative;
                ++text;
            }
            Store32(lengthAt, TextLength(text));
            break;
        }
        case 'd':
        case 'i':
            bits |= kSigned;
            radix = 10;
            break;
        case 'u':
            radix = 10;
            break;
        case 'p':
        case 'X':
        case 'x':
            // Hexadecimal: what must be added so that "A" or "a" follows on "9"
            if (sign == 'p')
                digits = 8;
            hexLetters = sign == 'x' ? 39 : 7;
            radix = 16;
            if ((bits & kOtherForm) != 0)
            {
                Store8(prefix + 1, 'X' - 7 + hexLetters);
                Store8(prefix, '0');
                prefixLength = 2;
            }
            break;
        case 'o':
            radix = 8;
            if ((bits & kOtherForm) != 0)
                bits |= kOctalZero;
            break;
        default:
            break;
        }

        if (radix != 0)
        {
            // A whole number
            const uint32_t value = NextValue();
            const bool isSigned = (bits & kSigned) != 0, has64Bits = (bits & (k64Bits | kLongLong)) != 0;
            uint64_t number = 0;
            if (has64Bits)
                number = Load64(value);
            else if ((bits & kShort) != 0)
                number = isSigned ? uint64_t(int64_t(int16_t(Load16(value + 6)))) : Load16(value + 6);
            else
                number = isSigned ? uint64_t(int64_t(int32_t(Load32(value + 4)))) : Load32(value + 4);
            if (isSigned && int64_t(number) < 0)
            {
                number = 0 - number;
                bits |= kNegative;
            }
            if (!has64Bits)
                number &= 0xFFFFFFFF;
            if (digits < 0)
                digits = 1;
            else
            {
                bits &= ~kZeros;
                digits = std::min(digits, int32_t(kBufferSize));
            }
            if (number == 0)
                prefixLength = 0;

            // From the last digit to the first
            uint32_t at = bufferLast;
            for (; digits > 0 || number != 0; --digits, --at)
            {
                uint32_t digit = uint32_t(number % uint32_t(radix)) + '0';
                if (digit > '9')
                    digit += hexLetters;
                Store8(at, digit);
                number /= uint32_t(radix);
            }
            --digits;
            uint32_t length = bufferLast - at;
            text = at + 1;
            if ((bits & kOctalZero) != 0 && (length == 0 || Load8(text) != '0'))
            {
                --text;
                Store8(text, '0');
                ++length;
            }
            Store32(lengthAt, length);
        }

        if (!hasNoOutput)
        {
            if ((bits & kSigned) != 0 && (bits & (kNegative | kPlusSign | kSpaceForPlus)) != 0)
            {
                Store8(prefix, (bits & kNegative) != 0 ? '-' : (bits & kPlusSign) != 0 ? '+' : ' ');
                prefixLength = 1;
            }
            // Spaces, sign, zeros, the value, spaces
            const int32_t missing = int32_t(uint32_t(width) - Load32(lengthAt) - prefixLength);
            if ((bits & (kLeft | kZeros)) == 0)
                Fill(' ', missing);
            WriteText(prefix, prefixLength);
            if ((bits & kZeros) != 0 && (bits & kLeft) == 0)
                Fill('0', missing);
            const int32_t length = int32_t(Load32(lengthAt));
            if (isWide && length > 0)
            {
                for (int32_t i = 0; i < length; ++i)
                {
                    constexpr uint32_t kLongestLetter = 6;
                    const uint32_t what = Load16(text + uint32_t(i) * 2);
                    if (Call(ctx, base, game_wctomb_s, letterLength, letter, kLongestLetter, what) != 0 || Load32(letterLength) == 0)
                    {
                        Store32(countAt, kNone);
                        break;
                    }
                    WriteText(letter, Load32(letterLength));
                }
            }
            else
                WriteText(text, uint32_t(length));
            if (Count() >= 0 && (bits & kLeft) != 0)
                Fill(' ', missing);
        }
        if (memory != 0)
        {
            Call(ctx, base, game_free, memory);
            memory = 0;
        }
    }
    return uint32_t(Count());
})

// The same for a pattern with 16 bits for each letter: writes a text to a file (or into memory that is used like one), and replaces the parts
// that begin with % by the values. "%s" is a text with 16 bits for each letter here, "%hs" and "%S" one with 8 bits.
//   In:  r3 the file {.., +8 where its memory is, or 0, +12 bits, ..}; r4 the pattern; r5 not used here; r6 the values, 8 bytes each
//   Out: r3 = how many letters were written, or -1 for an error
// (name unconfirmed)
H3_REPLACE_INT(821885E8, text_output_formatted_wide, {
    constexpr uint32_t kLongestLetter = 172;  // in the language: how many bytes a letter can have
    const uint32_t file = ctx.r3.u32;
    uint32_t pattern = ctx.r4.u32, values = ctx.r6.u32;
    GuestFrame frame(ctx, base, 2336 - 80);
    if (file == 0 || pattern == 0)
        return WrongArgument(ctx, base);

    // The two files that would be shown in a window: a console has none, so they go to whoever looks for faults
    if (file == Call(ctx, base, crt_data_block_get) + 32 || file == Call(ctx, base, crt_data_block_get) + 64)
    {
        const uint32_t text = frame.Address(1072);
        uint32_t length = Call(ctx, base, crt_wide_format_values, text, kBufferSize, pattern, values);
        if (length == kNone)
        {
            length = kBufferSize - 1;
            Store16(text + length * 2, 0);
        }
        Call(ctx, base, OutputDebugStringW, text);
        return length;
    }

    const uint32_t countAt = frame.Address(0), letter = frame.Address(4), oneByte = frame.Address(6), prefix = frame.Address(8);
    const uint32_t fraction = frame.Address(32), buffer = frame.Address(48), bufferLast = buffer + kBufferSize - 1;
    Store32(countAt, 0);  // how many letters so far, -1 after an error
    const auto Count = [&] { return int32_t(Load32(countAt)); };
    const auto WriteLetter = [&](uint32_t what) { Call(ctx, base, crt_write_wide_letter, what, file, countAt); };
    const auto Fill = [&](uint32_t what, int32_t times) {
        for (; times > 0; --times)
        {
            WriteLetter(what);
            if (Count() == -1)
                break;
        }
    };
    const auto WriteText = [&](uint32_t text, int32_t length) {
        // A file in memory without any memory only counts the letters
        if ((Load32(file + in_file::kBits) & in_file::kIsMemory) != 0 && Load32(file + in_file::kMemory) == 0)
        {
            Store32(countAt, Load32(countAt) + uint32_t(length));
            return;
        }
        constexpr uint32_t kNoSuchLetter = 42;  // the number of the error for a letter that the file's language doesn't have
        for (; length > 0; --length, text += 2)
        {
            WriteLetter(Load16(text));
            if (Count() == -1)
            {
                if (Load32(Call(ctx, base, crt_errno_address)) != kNoSuchLetter)
                    break;
                WriteLetter('?');
            }
        }
    };
    // Makes a letter with 16 bits from one of a text with 8 bits. Gives how many bytes it took, or less than 0 if it isn't one
    const auto Widen = [&](uint32_t to, uint32_t from) {
        return int32_t(Call(ctx, base, character_to_wide, to, from, Load32(Load32(kLibraryLanguage) + kLongestLetter)));
    };
    // Every value takes 8 bytes; numbers with 32 bits are in the second half
    const auto NextValue = [&] {
        values = ((values + 7) & ~7u) + 8;
        return values - 8;
    };
    const auto TextLength = [](uint32_t text) {
        uint32_t length = 0;
        while (Load8(text + length) != 0)
            ++length;
        return length;
    };

    uint32_t state = kText, bits = 0, prefixLength = 0, text = 0, length = 0, memory = 0, hexLetters = 0;
    int32_t width = 0, digits = 0;
    bool hasNoOutput = false, isWide = false;
    for (uint32_t sign = Load16(pattern); sign != 0; sign = Load16(pattern))
    {
        pattern += 2;
        if (Count() < 0)
            break;
        const uint32_t kind = sign >= ' ' && sign <= 'x' ? Load8(kLetterKinds + sign) & 0xF : 0;
        state = uint32_t(int32_t(int8_t(Load8(kNextStates + kind * 8 + state))) >> 4);

        if (state == kSize)
        {
            // How large the value is
            const uint32_t next = sign == 'l' || sign == 'I' ? Load16(pattern) : 0;
            if (sign == 'h')
                bits |= kShort;
            else if (sign == 'w')
                bits |= kWideLetters;
            else if (sign == 'l')
            {
                if (next == 'l')
                    pattern += 2;
                bits |= next == 'l' ? kLongLong : kLong;
            }
            else if (sign == 'I')
            {
                if ((next == '6' && Load16(pattern + 2) == '4') || (next == '3' && Load16(pattern + 2) == '2'))
                {
                    pattern += 4;
                    bits = next == '6' ? bits | k64Bits : bits & ~k64Bits;
                }
                else if (next != 'd' && next != 'i' && next != 'o' && next != 'u' && next != 'x' && next != 'X')
                    state = kText;  // it means nothing, so it is written as it is
            }
            if (state == kSize)
                continue;
        }

        switch (state)
        {
        case kText:
            isWide = true;
            WriteLetter(sign);
            continue;
        case kPercent:
            bits = prefixLength = 0;
            digits = -1;
            width = 0;
            hasNoOutput = isWide = false;
            continue;
        case kFlag:
            bits |= FlagOf(int32_t(sign));
            continue;
        case kWidth:
            // A * means that the number is one of the values
            width = sign == '*' ? int32_t(Load32(NextValue() + 4)) : int32_t(uint32_t(width) * 10 + (sign - '0'));
            if (sign == '*' && width < 0)
            {
                bits |= kLeft;
                width = int32_t(0u - uint32_t(width));
            }
            continue;
        case kPoint:
            digits = 0;
            continue;
        case kDigits:
            digits = sign == '*' ? int32_t(Load32(NextValue() + 4)) : int32_t(uint32_t(digits) * 10 + (sign - '0'));
            if (sign == '*' && digits < 0)
                digits = -1;
            continue;
        case kKind:
            break;
        default:
            continue;
        }

        // The last letter says what kind of value it is
        int32_t radix = 0;
        switch (sign)
        {
        case 'C':
        case 'c':
        {
            // A single letter
            if (sign == 'C' && (bits & (kWideLetters | kShort | kLong)) == 0)
                bits |= kShort;
            const uint32_t what = Load16(NextValue() + 6);
            length = 1;
            isWide = true;
            text = buffer;
            Store16(letter, what);
            if ((bits & kShort) != 0)
            {
                Store8(oneByte, what);
                Store8(oneByte + 1, 0);
                hasNoOutput |= Widen(buffer, oneByte) < 0;
            }
            else
                Store16(buffer, what);
            break;
        }
        case 'Z':
        {
            // A text that comes with its length {(short) how many bytes, .., +4 the text}
            const uint32_t counted = Load32(NextValue() + 4), itsText = counted != 0 ? Load32(counted + 4) : 0;
            if (itsText == 0)
            {
                text = Load32(kNullText);
                length = TextLength(text);
                break;
            }
            text = itsText;
            isWide = (bits & kWideLetters) != 0;
            length = uint32_t(isWide ? Short(counted) / 2 : Short(counted));
            break;
        }
        case 'S':
        case 's':
        {
            // A text; at most as many letters as given behind the point
            if (sign == 'S' && (bits & (kWideLetters | kShort | kLong)) == 0)
                bits |= kShort;
            const int32_t most = digits == -1 ? 0x7FFFFFFF : digits;
            text = Load32(NextValue() + 4);
            length = 0;
            if ((bits & kShort) != 0)
            {
                // Some letters take two bytes
                if (text == 0)
                    text = Load32(kNullText);
                for (uint32_t at = text; int32_t(length) < most; ++length, ++at)
                {
                    const uint32_t what = Load8(at);
                    if (what == 0)
                        break;
                    if (Call(ctx, base, isleadbyte, what) != 0)
                        ++at;
                }
                break;
            }
            if (text == 0)
                text = Load32(kWideNullText);
            isWide = true;
            while (length != uint32_t(most) && Load16(text + length * 2) != 0)
                ++length;
            break;
        }
        case 'n':
        {
            // Nothing is written; instead the value is an address where to put how many letters there are so far
            const uint32_t where = Load32(NextValue() + 4);
            if (Call(ctx, base, crt_get_printf_count_output) == 0)
                return WrongArgument(ctx, base);
            if ((bits & kShort) != 0)
                Store16(where, uint32_t(Count()) & 0xFFFF);
            else
                Store32(where, uint32_t(Count()));
            hasNoOutput = true;
            break;
        }
        case 'A':
        case 'E':
        case 'G':
        case 'a':
        case 'e':
        case 'f':
        case 'g':
        {
            // A fraction. The form with a capital letter also writes its own letters large. It is written with 8 bits for each letter
            const bool isLarge = sign < 'a';
            const uint32_t form = isLarge ? sign + 32 : sign;
            bits |= kSigned;
            text = buffer;
            uint32_t size = kBufferSize;
            if (digits < 0)
                digits = 6;
            else if (digits == 0)
                digits = form == 'g' ? 1 : 0;
            else
            {
                digits = std::min(digits, int32_t(kBufferSize));
                if (digits > int32_t(kMostDigits))
                {
                    // The buffer could be too small for so many
                    const uint32_t wanted = uint32_t(digits) + kRoomForDigits;
                    memory = Call(ctx, base, crt_malloc, wanted);
                    if (memory != 0)
                    {
                        text = memory;
                        size = wanted;
                    }
                    else
                        digits = kMostDigits;
                }
            }
            const uint32_t write = Load32(kFractionFunctions + 24);
            Store64(fraction, Load64(NextValue()));
            CallIndirect(ctx, base, write, fraction, text, size, form, uint32_t(digits), isLarge ? 1u : 0u, kLibraryLanguage);
            if ((bits & kOtherForm) != 0 && digits == 0)
                CallIndirect(ctx, base, Load32(kFractionFunctions + 36), text, kLibraryLanguage);  // adds the point
            if (form == 'g' && (bits & kOtherForm) == 0)
                CallIndirect(ctx, base, Load32(kFractionFunctions + 32), text, kLibraryLanguage);  // removes zeros at the end
            if (Load8(text) == '-')
            {
                bits |= kNegative;
                ++text;
            }
            length = TextLength(text);
            break;
        }
        case 'd':
        case 'i':
            bits |= kSigned;
            radix = 10;
            break;
        case 'u':
            radix = 10;
            break;
        case 'p':
        case 'X':
        case 'x':
            // Hexadecimal: what must be added so that "A" or "a" follows on "9"
            if (sign == 'p')
                digits = 8;
            hexLetters = sign == 'x' ? 39 : 7;
            radix = 16;
            if ((bits & kOtherForm) != 0)
            {
                Store16(prefix + 2, 'X' - 7 + hexLetters);
                Store16(prefix, '0');
                prefixLength = 2;
            }
            break;
        case 'o':
            radix = 8;
            if ((bits & kOtherForm) != 0)
                bits |= kOctalZero;
            break;
        default:
            break;
        }

        if (radix != 0)
        {
            // A whole number
            const uint32_t value = NextValue();
            const bool isSigned = (bits & kSigned) != 0, has64Bits = (bits & (k64Bits | kLongLong)) != 0;
            uint64_t number = 0;
            if (has64Bits)
                number = Load64(value);
            else if ((bits & kShort) != 0)
                number = isSigned ? uint64_t(int64_t(int16_t(Load16(value + 6)))) : Load16(value + 6);
            else
                number = isSigned ? uint64_t(int64_t(int32_t(Load32(value + 4)))) : Load32(value + 4);
            if (isSigned && int64_t(number) < 0)
            {
                number = 0 - number;
                bits |= kNegative;
            }
            if (!has64Bits)
                number &= 0xFFFFFFFF;
            if (digits < 0)
                digits = 1;
            else
            {
                bits &= ~kZeros;
                digits = std::min(digits, int32_t(kBufferSize));
            }
            if (number == 0)
                prefixLength = 0;

            // From the last digit to the first, with 8 bits for each
            uint32_t at = bufferLast;
            for (; digits > 0 || number != 0; --digits, --at)
            {
                uint32_t digit = uint32_t(number % uint32_t(radix)) + '0';
                if (digit > '9')
                    digit += hexLetters;
                Store8(at, digit);
                number /= uint32_t(radix);
            }
            --digits;
            length = bufferLast - at;
            text = at + 1;
            if ((bits & kOctalZero) != 0 && (length == 0 || Load8(text) != '0'))
            {
                --text;
                Store8(text, '0');
                ++length;
            }
        }

        if (!hasNoOutput)
        {
            if ((bits & kSigned) != 0 && (bits & (kNegative | kPlusSign | kSpaceForPlus)) != 0)
            {
                Store16(prefix, (bits & kNegative) != 0 ? '-' : (bits & kPlusSign) != 0 ? '+' : ' ');
                prefixLength = 1;
            }
            // Spaces, sign, zeros, the value, spaces
            const int32_t missing = int32_t(uint32_t(width) - length - prefixLength);
            if ((bits & (kLeft | kZeros)) == 0)
                Fill(' ', missing);
            WriteText(prefix, int32_t(prefixLength));
            if ((bits & kZeros) != 0 && (bits & kLeft) == 0)
                Fill('0', missing);
            if (!isWide && int32_t(length) > 0)
            {
                uint32_t at = text;
                for (uint32_t left = length; int32_t(left) > 0; --left)
                {
                    const int32_t bytes = Widen(letter, at);
                    if (bytes <= 0)
                    {
                        Store32(countAt, kNone);
                        break;
                    }
                    WriteLetter(Load16(letter));
                    at += uint32_t(bytes);
                }
            }
            else
                WriteText(text, int32_t(length));
            if (Count() >= 0 && (bits & kLeft) != 0)
                Fill(' ', missing);
        }
        if (memory != 0)
        {
            Call(ctx, base, game_free, memory);
            memory = 0;
        }
    }
    return uint32_t(Count());
})
