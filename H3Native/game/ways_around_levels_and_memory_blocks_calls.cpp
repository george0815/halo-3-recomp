// Functions for finding ways around things, what a group talks about, skill levels, special characters in texts, and giving memory back.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "objects/call_helpers.h"
#include "replace.h"
#include "types/variables_ai.h"
#include "types/variables_levels.h"
#include "types/variables_network.h"

#include <cstdint>

PPC_EXTERN_FUNC(__imp__NtFreeVirtualMemory);
H3_GAME_FUNCTION(820932E8, wanted_file_get_state);
H3_GAME_FUNCTION(8209B308, vector3d_normalize);
H3_GAME_FUNCTION(8209CA90, teams_are_allied);
H3_GAME_FUNCTION(820C94A0, path_find_obstacle);
H3_GAME_FUNCTION(820C9B58, ai_sector_path_test);
H3_GAME_FUNCTION(8211EFD8, path_find_corner_of_obstacle);
H3_GAME_FUNCTION(8211F8D0, circle_tangent_pair_point);
H3_GAME_FUNCTION(823ADA60, network_message_unpack);
H3_GAME_FUNCTION(8256E7F0, way_is_free_of_obstacles);
H3_GAME_FUNCTION(82575E38, path_search_add_step);
PPC_EXTERN_FUNC(sub_8258A510);
PPC_EXTERN_FUNC(sub_8258A6D0);
PPC_EXTERN_FUNC(sub_8258AE88);
H3_GAME_FUNCTION(8258F570, game_wcschr);  // wcschr
H3_GAME_FUNCTION(8258F740, game_wcsnicmp);  // compares two texts, large and small letters are the same (C's _wcsnicmp)
H3_GAME_FUNCTION(8258F848, game_iswdigit);  // is it a digit?
PPC_EXTERN_FUNC(sub_8258FE58);  // a text's number (C's wcstol)

namespace
{
    using namespace h3::native::objects::call_helpers;
    using namespace h3::native::vars;
    namespace objects = h3::native::objects;
    namespace ppc = h3::native::cseries::ppc;
    using h3::native::Call;
    using h3::native::CallIndirect;
    using h3::native::GuestFrame;
    using objects::Load16;
    using objects::Load32;
    using objects::Load8;
    using objects::Single;
    using objects::TlsSlot;

    // Half a number, signed
    uint32_t SignedHalf(uint32_t value) { return uint32_t(int32_t(int16_t(value))); }
}

// Does something that a clump (AI characters who fight together) could say fit its situation?
//   In:  r3 clump; r4 the target that it is about, or NONE; r5 the situation in which it is said, 1 to 5, or 0 for always
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(82564C58, clump_line_fits_situation, {
    constexpr uint32_t kPlayerTeam = 1, kForMany = 3, kLastSituation = 5;
    constexpr int32_t kMany = 3;  // so many characters are a large clump
    const uint32_t handle = ctx.r3.u32, which = ctx.r4.u32, situation = ctx.r5.u32;
    if (situation == 0)
        return 1;
    if (handle == kNone)
        return 0;
    const uint32_t clump = TlsElement(ctx, kActorSquads, handle, 264);  // {.., +18 (2 bytes) team, .., +60 (2 bytes) how many, .., +84 situation}
    const uint32_t target = which != kNone ? TlsElement(ctx, kTargets, which, 196) : 0;
    const uint32_t team = uint32_t(Short(clump + 18));
    const bool isPlayerSide = team == kPlayerTeam || True(Call(ctx, base, teams_are_allied, team, kPlayerTeam));
    if (Load32(clump + 84) != situation)
        return 0;
    // It has to be known well enough: the player's friends say it earlier
    if (target != 0 && !(Load8(target + 43) != 0 && (isPlayerSide || Load8(target + 45) != 0)))
        return 0;
    if (!isPlayerSide || situation > kLastSituation)
        return 1;
    // On the player's side one of them is said only by many, the others only by few
    const bool isLarge = Short(clump + 60) >= kMany;
    return isLarge == (situation == kForMany) ? 1 : 0;
})

// Tells whether an actor can fly from a place straight to a point of a flight way. Remembers the answer in the list.
//   In:  r3 the place
//        r4 ignored: an object that doesn't count
//        r5: number in the list (2 bytes)
//        r6: the list, 8 bytes for each point: {.., +2 which way, +4 which point, +6 the answer: 0 not known yet, 1 free, 2 something is
//          there}, 2 bytes each
//   Out: r3 = the answer, 1 or 2
// (name unconfirmed)
H3_REPLACE_INT(8256E9F8, flight_way_point_is_in_sight, {
    constexpr uint32_t kFree = 1, kBlocked = 2;
    const uint32_t place = ctx.r3.u32, ignored = ctx.r4.u32, entry = ctx.r6.u32 + SignedHalf(ctx.r5.u32) * 8;
    // Somebody has asked for this one already
    if (const uint32_t known = Load16(entry + 6); known != 0)
        return known;
    const uint32_t level = Load32(kScenario);
    // The level's data for actors: {.., +64 the flight ways {how many points, +4 the points}, 12 bytes each}
    const uint32_t ways = int32_t(Load32(level + 968)) > 0 ? Load32(level + 972) : 0;
    uint32_t answer = kBlocked;
    if (ways != 0)
    {
        const uint32_t way = Load32(ways + 64) + uint32_t(Short(entry + 2)) * 12;
        const uint32_t point = Load32(way + 4) + uint32_t(Short(entry + 4)) * 12;
        if (True(Call(ctx, base, way_is_free_of_obstacles, place, point, ignored, kNone)))
            answer = kFree;
    }
    Store16(entry + 6, answer);
    return answer;
})

// The search for a path goes around something: tries the place where one has to turn, and adds it as a step if the way there is free.
//   In:  r3 search {how wide it is, +4 (byte) and +8 passed on, .., +40 (2 bytes) and +42 (byte) which way is up, +44 (byte), .., +48 the
//        steps}; r4 number of the step from which it goes; r5 to where; r6 which BSP; r7 (2 bytes) the edge at which it is; r8 on which
//        side; r9 passed on
//   Out: r3 = 1 when a step was added, else 0
// (name unconfirmed)
H3_REPLACE_INT(82576438, path_search_try_corner, {
    constexpr uint32_t kToFlat = 0x8203AB54;    // for each way that is up: which of x, y and z come first, second and third on the map (3 x 2 bytes)
    constexpr uint32_t kFromFlat = 0x8203AB30;  // and back
    const uint32_t search = ctx.r3.u32, stepNumber = ctx.r4.u32, goal = ctx.r5.u32, bsp = ctx.r6.u32, edge = ctx.r7.u32 & 0xFFFF;
    const uint32_t side = ctx.r8.u32, passedOn = ctx.r9.u32, axis = Load16(search + 40), isFlipped = Load8(search + 42);
    const uint32_t step = search + 48 + SignedHalf(stepNumber) * 56;  // {place, +12 sector, .., +24 to the goal, .., +40 the way so far, ..}
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 320);
    const uint32_t direction = frame.Address(64), corner = frame.Address(88), start = frame.Address(104), found = frame.Address(128);
    const uint32_t way = corner;  // the corner's place is used again for the direction
    Store32(frame.Address(4), corner);
    ctx.f1.f64 = Real(search);
    if (!True(Call(ctx, base, path_find_corner_of_obstacle, bsp, step, goal, edge, side, axis, isFlipped)))
        return 0;
    Call(ctx, base, circle_tangent_pair_point, step, corner, goal, 0u, side, axis, isFlipped, corner);
    StoreFloat(direction, Single(Real(corner) - Real(step)));
    StoreFloat(direction + 4, Single(Real(corner + 4) - Real(step + 4)));
    StoreFloat(direction + 8, Real(kZero));
    Call(ctx, base, vector3d_normalize, direction);
    const double length = ctx.f1.f64;
    if (!(length > Real(kZero)))
        return 0;

    // Turn both so that the map's third number is up
    const uint32_t order = (SignedHalf(axis) * 2 + isFlipped) * 6;
    const auto Part = [&](uint32_t table, uint32_t i) { return uint32_t(Short(table + order + i * 2)) * 4; };
    for (uint32_t i = 0; i < 3; ++i)
    {
        Copy(start + i * 4, step + Part(kToFlat, i), 4);
        Copy(way + i * 4, direction + Part(kToFlat, i), 4);
    }

    // Where does one come to on the map? {(byte) something is in the way, +4 place, +16 sector}
    ctx.f1.f64 = length;
    Call(ctx, base, ai_sector_path_test, start, Load32(step + 12), Load32(kUsualPathSettings), way, 0u, 0u, found);
    const uint32_t place = found + 4, x = Load32(place + Part(kFromFlat, 0)), y = Load32(place + Part(kFromFlat, 1)),
        z = Load32(place + Part(kFromFlat, 2));
    Store32(place, x);
    Store32(place + 4, y);
    Store32(place + 8, z);
    if (Load8(found) != 0)
        return 0;

    // Is an obstacle in the way?
    Store32(frame.Address(4), way);
    Store8(frame.Address(31), 1);
    Store8(frame.Address(39), 0);
    Store8(frame.Address(47), Load8(search + 44));
    Store32(frame.Address(52), 0);
    Store32(frame.Address(60), direction);
    ctx.f1.f64 = Real(search);
    ctx.f2.f64 = length;
    if (True(Call(ctx, base, path_find_obstacle, uint32_t(Load8(search + 4)), Load32(search + 8), kNone, axis, isFlipped, start,
                  Load32(step + 12), Load32(kUsualPathSettings))))
        return 0;
    Store16(frame.Address(6), stepNumber);
    ctx.f1.f64 = Single(Single(Real(step + 40) - Real(step + 24)) + length);
    const uint32_t added = Call(ctx, base, path_search_add_step, search, place, Load32(found + 16), kNone, passedOn, 1u, kNone);
    return int16_t(added) != -1 ? 1 : 0;
})

// Turns two numbers about a player into one between 1 and 100, by two curves of straight lines that come with the list of games.
//   In:  r3: the first number (its curve goes from 0 to 150 in steps of 50)
//        r4: the second one (0 to 50 in steps of 10)
//   Out: r3 = both curves' values in percent, multiplied
// (name unconfirmed)
H3_REPLACE_INT(8257BB58, skill_values_to_percent, {
    constexpr uint32_t kFirstCurve = 500, kSecondCurve = 516;
    const uint32_t table = Load32(kOnlineSettings);
    // The value of a curve at a place: look for the piece in which it is, and go along the straight line there
    const auto Curve = [&](uint32_t values, int32_t at, int32_t step, int32_t last) -> int32_t {
        int32_t piece = 0;
        while (piece < last && at >= (piece + 1) * step)
            ++piece;
        const uint32_t from = Load32(table + values + uint32_t(piece) * 4);
        if (piece == last)
            return int32_t(from);
        const uint32_t rise = Load32(table + values + uint32_t(piece + 1) * 4) - from;
        return int32_t(uint32_t(int32_t(rise * (uint32_t(at) - uint32_t(piece * step))) / step) + from);
    };
    const auto ToPercent = [](int32_t value) { return value <= 0 ? 1 : value > 100 ? 100 : value; };
    // Each one between 1 and 100, and so is both together
    const int32_t first = ToPercent(Curve(kFirstCurve, int32_t(ctx.r3.u32), 50, 3));
    const int32_t second = ToPercent(Curve(kSecondCurve, int32_t(ctx.r4.u32), 10, 5));
    return uint32_t(ToPercent(first * second / 100));
})

// Gives the file with the list of games that can be found online, when it has been downloaded. Unpacks it again only when a new one has
// come.
//   In:  r3 files: the online files: {.., +1676 number of the download, .., +23496 number of the one unpacked, +23500 its content, +23504
//          its size}
//        r4 contentAt: where to put the content's address, or 0
//        r5 sizeAt: where to put its size, or 0
//   Out: r3 = state of the download: 2 it is there
// (name unconfirmed)
H3_REPLACE_INT(8257E478, online_files_get_game_list, {
    constexpr uint32_t kIsThere = 2, kKind = 0x6D686366, kVersion = 11;  // 'mhcf'
    const uint32_t files = ctx.r3.u32, contentAt = ctx.r4.u32, sizeAt = ctx.r5.u32, content = files + 23500, size = files + 23504;
    GuestFrame frame(ctx, base, 64);
    const uint32_t messageAt = frame.Address(0), messageSizeAt = frame.Address(4);
    Store32(messageSizeAt, 0);
    Store32(messageAt, 0);
    const uint32_t state = Call(ctx, base, wanted_file_get_state, files, messageAt, messageSizeAt);
    if (const uint32_t message = Load32(messageAt); state != kIsThere || message == 0)
    {
        Store32(content, 0);
        Store32(size, 0);
    }
    else if (Load32(files + 23496) != Load32(files + 1676))
        Store32(content, Call(ctx, base, network_message_unpack, message, Load32(messageSizeAt), kKind, kVersion, 0u, size));
    // Tell the caller, as far as they want to know it
    if (contentAt != 0)
        Store32(contentAt, Load32(content));
    if (sizeAt != 0)
        Store32(sizeAt, Load32(content) != 0 ? Load32(size) : 0);
    return state;
})

// Reads a special character that is written as in a web page: "&lt;", "&gt;", "&amp;", "&quot;", "&nbsp;", "&copy;" or "&#" with two or
// three digits.
//   In:  r3 text: the text (2 bytes for each character)
//        r4 lengthAt: where to put how many characters it took
//   Out: r3 = the character (signed, one byte), or 0 when it is none of these; then the length is 0, too
// (name unconfirmed)
H3_REPLACE_INT(8257F8F8, text_read_special_character, {
    struct Name
    {
        uint32_t text, length;
        int32_t character;
    };
    // The names' texts in the game's data
    static constexpr Name kNames[] = { { 0x82002180, 4, '<' },  { 0x82058498, 4, '>' },  { 0x820584A4, 5, '&' },
                                       { 0x820584B0, 6, '"' },  { 0x820584C0, 6, ' ' },  { 0x820584D0, 6, -87 } };
    constexpr uint32_t kLargest = 255;
    const uint32_t text = ctx.r3.u32, lengthAt = ctx.r4.u32;
    Store32(lengthAt, 0);
    if (Load16(text) != '&')
        return 0;
    GuestFrame frame(ctx, base, 144);
    // Capitals or not, that doesn't matter
    for (const Name& name : kNames)
        if (Call(ctx, base, game_wcsnicmp, text, name.text, name.length) == 0)
        {
            Store32(lengthAt, name.length);
            return uint32_t(name.character);
        }

    // "&#34;": the character's number
    const uint32_t digits = frame.Address(0);
    const auto TakeDigit = [&](uint32_t i) {
        const uint32_t character = Load16(text + 4 + i * 2);
        Store16(digits + i * 2, character);
        return Call(ctx, base, game_iswdigit, character) != 0;
    };
    Store32(digits, 0);
    Store32(digits + 4, 0);
    if (Load16(text + 2) != '#' || !TakeDigit(0) || !TakeDigit(1))
        return 0;
    if (Load16(text + 8) != ';' && (!TakeDigit(2) || Load16(text + 10) != ';'))
        return 0;
    const uint32_t end = Call(ctx, base, game_wcschr, text, uint32_t(';'));
    const uint32_t number = Call(ctx, base, sub_8258FE58, digits, 0u, 10u);
    if (number > kLargest)
        return 0;
    Store32(lengthAt, uint32_t((int32_t(end - text) >> 1) + 1));
    return uint32_t(int32_t(int8_t(number)));
})

// Gives the memory of a large free block of a heap back to the system. Only whole pieces of 64 KB can go: what is left before and behind
// them stays in the heap as smaller free blocks.
//   In:  r3 the heap
//        r4 block: {its size, +2 the size of the one before (2 bytes each, in units of 16 bytes), +4 (byte) part of the heap, +5 (byte)
//          settings, .., +8 its places in the list of free blocks}
//        r5 units: its size in units of 16 bytes
//   Out: r3 = a leftover, which nobody uses
H3_REPLACE_INT(8258B980, heap_give_back_free_block, {
    constexpr uint32_t kUnit = 16, kPiece = 0x10000, kPieceUnits = 4096, kDecommit = 0x4000;
    constexpr uint32_t kLastBlock = 16, kPlaceSettings = 7;                      // settings of a block
    constexpr uint32_t kUsed = 352, kLists = 384, kListCount = 128;              // in a heap: which lists aren't empty; the lists
    const uint32_t heap = ctx.r3.u32, block = ctx.r4.u32, units = ctx.r5.u32;
    const auto KeepAll = [&] { return Call(ctx, base, sub_8258AE88, heap, block, units); };
    if (Load32(heap + 1412) != 0)
        return KeepAll();
    GuestFrame frame(ctx, base, 128);
    const uint32_t bytesAt = frame.Address(0), pagesAt = frame.Address(4);
    // {.., +24 the heap, .., +40 its first block, .., +48 how many pieces aren't there, .., +64 the last block}
    const uint32_t segment = Load32(heap + (Load8(block + 4) + 24) * 4);

    // What is left before the first whole piece. One unit alone is too small for a block
    uint32_t first = (block + kPiece - 1) & ~(kPiece - 1), before = 0;
    uint32_t headUnits = (first - block) / kUnit & 0xFFFF;
    if (headUnits == 1)
    {
        first += kPiece;
        headUnits += kPieceUnits;
    }
    else if (Load16(block + 2) != 0 && first == block)
        before = block - Load16(block + 2) * kUnit;

    // And behind the last one
    const uint32_t end = block + units * kUnit;
    uint32_t last = end & ~(kPiece - 1), behind = 0;
    uint32_t tailUnits = (end - last) / kUnit & 0xFFFF;
    if (tailUnits == 1)
    {
        last -= kPiece;
        tailUnits += kPieceUnits;
    }
    else if (tailUnits == 0 && (Load8(block + 5) & kLastBlock) == 0)
        behind = end;
    const uint32_t tail = end - tailUnits * kUnit;
    Store32(pagesAt, first);
    Store32(bytesAt, last > first ? last - first : 0);
    if (last <= first)
        return KeepAll();

    // A record of the hole {next, address, size}: it goes on the heap's list of unused records, from which the next function takes it
    const uint32_t record = Call(ctx, base, sub_8258A510, segment);
    if (record == 0)
        return KeepAll();
    const uint32_t status = Call(ctx, base, __imp__NtFreeVirtualMemory, pagesAt, bytesAt, kDecommit, 0u);
    const uint32_t unused = Load32(segment + 24) + 76;
    Store32(record, Load32(unused));
    Store32(unused, record);
    Store32(record + 4, 0);
    Store32(record + 8, 0);
    if (int32_t(status) < 0)
        return KeepAll();
    const uint32_t result = Call(ctx, base, sub_8258A6D0, segment, Load32(pagesAt), Load32(bytesAt));
    const uint32_t given = Load32(pagesAt), size = Load32(bytesAt);
    Store32(segment + 48, Load32(segment + 48) + size / kPiece);

    // Puts a block on the list for its size; the last list is for all large ones, ordered by size
    const auto Insert = [&](uint32_t free, uint32_t its) {
        Store8(free + 5, Load8(free + 5) & ~kPlaceSettings);
        uint32_t next;
        if (its < kListCount)
        {
            next = heap + kLists + its * 8;
            if (Load32(next) == next)
                Store32(heap + kUsed + its / 32 * 4, Load32(heap + kUsed + its / 32 * 4) | 1u << its % 32);
        }
        else
        {
            const uint32_t list = heap + kLists;
            next = Load32(list);
            while (next != list && its > Load16(next - 8))
                next = Load32(next);
        }
        const uint32_t previous = Load32(next + 4);
        Store32(free + 8, next);
        Store32(free + 12, previous);
        Store32(previous, free + 8);
        Store32(next + 4, free + 8);
        Store32(heap + 48, Load32(heap + 48) + its);
    };
    // The part before the hole, if there is one. In front of the hole is the last block now
    if (headUnits == 0)
    {
        if (before == 0)
        {
            if (const uint32_t lastBlock = Load32(segment + 64); lastBlock >= given && lastBlock < given + size)
                Store32(segment + 64, Load32(segment + 40));
        }
        else
        {
            Store8(before + 5, Load8(before + 5) | kLastBlock);
            Store32(segment + 64, before);
        }
    }
    else
    {
        Store16(block, headUnits);
        Store8(block + 5, kLastBlock);
        Store32(segment + 64, block);
        Insert(block, headUnits);
    }
    // And the part behind it
    if (tailUnits == 0)
    {
        if (behind != 0)
            Store16(behind + 2, 0);
    }
    else
    {
        Store16(tail + 2, 0);
        Store8(tail + 5, 0);
        Store16(tail, tailUnits);
        Store8(tail + 4, Load8(segment + 4));
        Store16(tail + tailUnits * kUnit + 2, tailUnits);
        Insert(tail, tailUnits);
    }
    return result;
})
