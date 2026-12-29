// Parts that several of the C library's functions have in common.

#pragma once

#include "objects/call_helpers.h"
#include "replace.h"
#include "types/variables_program.h"

#include <cstdint>

H3_GAME_FUNCTION(82187790, crt_errno_address);
H3_GAME_FUNCTION(825932B0, invalid_parameter);
H3_GAME_FUNCTION(825944F0, game_fileno);

namespace h3::native::cseries::c_library
{
    // A file of the library: {where the next byte is, +4 how many bytes are left in memory, +8 where its memory is, +12 bits, ..}
    namespace in_file
    {
        enum : uint32_t { kNext = 0, kLeft = 4, kMemory = 8, kBits = 12 };
        constexpr uint32_t kIsMemory = 0x40;  // bit: a text in memory that is used like a file
    }

    // A wrong argument: sets the number of the last error, tells the one who wants to know, and gives what the function gives back then
    inline uint32_t WrongArgument(PPCContext& ctx, uint8_t* base)
    {
        constexpr uint32_t kInvalid = 22;
        objects::call_helpers::Store32(Call(ctx, base, crt_errno_address), kInvalid);
        Call(ctx, base, invalid_parameter, 0u, 0u, 0u, 0u, 0u);
        return objects::call_helpers::kNone;
    }

    // Is a file read and written in a special way, for example with 16 bits for each letter? Functions for ordinary texts can't use it
    inline bool IsSpecialFile(PPCContext& ctx, uint8_t* base, uint32_t which)
    {
        constexpr uint32_t kOpenFileSize = 44, kWay = 40, kUsualFile = 0x82721264;
        if ((objects::Load32(which + in_file::kBits) & in_file::kIsMemory) != 0)
            return false;
        const auto NumberOf = [&] { return Call(ctx, base, game_fileno, which); };
        const auto OpenFile = [&]() -> uint32_t {
            if (NumberOf() == uint32_t(-1) || NumberOf() == uint32_t(-2))
                return kUsualFile;
            const uint32_t group = uint32_t(int32_t(NumberOf()) >> 5);
            const uint32_t place = NumberOf() & 31;
            return objects::Load32(vars::kLibraryFiles + group * 4) + place * kOpenFileSize;
        };
        return (objects::Load8(OpenFile() + kWay) & 0xFE) != 0 || (objects::Load8(OpenFile() + kWay) & 1) != 0;
    }
}
