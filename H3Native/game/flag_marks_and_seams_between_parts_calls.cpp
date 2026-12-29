// The marks over bombs and their places in a match of Assault, and how the parts of a level are joined at their seams.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "game/game_state_layout.h"
#include "game/screen_marks.h"
#include "objects/call_helpers.h"
#include "replace.h"

#include <bit>
#include <cmath>
#include <cstdint>

H3_GAME_FUNCTION(8208A3C0, ustrncpy);
H3_GAME_FUNCTION(8209A080, object_get_origin);
H3_GAME_FUNCTION(82133240, keyed_record_store);
H3_GAME_FUNCTION(82187710, wide_text_print_256);
H3_GAME_FUNCTION(821B6D90, seams_get_both_sides_loaded);
H3_GAME_FUNCTION(822085C8, engine_round_counts);
H3_GAME_FUNCTION(8220A290, engine_record_find);
H3_GAME_FUNCTION(82250188, player_find_weapon_of_type);
H3_GAME_FUNCTION(82277F40, team_is_active);
H3_GAME_FUNCTION(82278110, team_get_role);
H3_GAME_FUNCTION(822A2F60, bomb_match_find_goal);
H3_GAME_FUNCTION(822E11E0, match_draw_player_marks);
H3_GAME_FUNCTION(822E5720, team_has_flag_carrier);
H3_GAME_FUNCTION(822E6C68, flag_fill_mark);
H3_GAME_FUNCTION(82351D30, area_contains_point);

namespace
{
    using namespace h3::native::objects::call_helpers;
    namespace objects = h3::native::objects;
    namespace tls = h3::native::game::tls;  // the list of each thread: where the parts of the game's state are
    namespace marks = h3::native::game::marks;  // what is where in a mark on the screen
    namespace ppc = h3::native::cseries::ppc;
    using h3::native::Call;
    using h3::native::GuestFrame;
    using objects::Load16;
    using objects::Load32;
    using objects::Load8;
    using objects::ShiftBit;
    using objects::Single;
    using objects::TlsSlot;

    // Where the addresses of some of the game's tables are in the thread's list
    // the state of the match: +57740 the places of each team, 316 bytes each, .., +63432 the team that defends, +63446 the rules, +63484
    // (2 bytes each) for how many seconds each bomb has been lying or armed, +63502 (bytes) marks for each bomb

    // Places in the game's memory
    constexpr uint32_t kNumberText = 0x82000C80;  // "%d"
    constexpr uint32_t kNearSquared = 0x82058814;  // 0.04 (0.2 multiplied with itself): how near two places are the same one
    // The rules of Assault, or 0 if another kind of match runs: +450 (2 bytes) how many seconds the fuse of a bomb burns
    constexpr uint32_t kBombRules = 0x828C429C;

    // The rules in the match's state
    enum : uint32_t { kOnlyOneAttacks = 1, kHasNeutralBomb = 2, kTeamCount = 8, kNeutral = 8, kIsArmed = 4 };
    // The areas to which bombs must be brought: for each team up to 3 of 100 bytes {the area itself, +64 the middle, .., +96 its name}
    constexpr uint32_t kTeamPlaces = 57740, kTeamPlacesSize = 316, kAreaSize = 100;

    // The fuse of an armed bomb burns: writes over it how many seconds are left
    void WriteSecondsLeft(PPCContext& ctx, uint8_t* base, uint32_t bomb, uint32_t mark, uint32_t text)
    {
        const uint32_t match = TlsSlot(ctx, tls::kGameEngineGlobals);
        if ((Load8(match + 63502 + bomb) & kIsArmed) == 0)
            return;
        Store16(text, 0);
        Call(ctx, base, wide_text_print_256, text, kNumberText,
            SignedShort(Load32(kBombRules) + 450) - SignedShort(match + 63484 + bomb * 2));
        Call(ctx, base, ustrncpy, mark + marks::kLetters, text, 4u);
    }

    // Does an armed bomb lie in this area?
    bool HasArmedBomb(PPCContext& ctx, uint8_t* base, uint32_t area, uint32_t place)
    {
        for (uint32_t i = 0; i < kTeamCount; i++)
        {
            const uint32_t bomb = Call(ctx, base, engine_record_find, i);
            if (bomb == 0 || (Load8(TlsSlot(ctx, tls::kGameEngineGlobals) + 63502 + SignedShort(bomb + 4)) & kIsArmed) == 0)
                continue;
            Call(ctx, base, object_get_origin, Load32(bomb), place);
            if (True(Call(ctx, base, area_contains_point, place, area)))
                return true;
        }
        return false;
    }

    // Marks the areas of a team, to which the others bring their bombs.  mark: 44 bytes, place: 12 bytes, both free
    void MarkPlaces(PPCContext& ctx, uint8_t* base, uint32_t team, bool isOwn, uint32_t player, uint32_t screen, uint32_t mark,
        uint32_t place)
    {
        const uint32_t owner = Call(ctx, base, team_get_role, team);
        if (owner == kNone)
            return;
        const uint32_t places = TlsSlot(ctx, tls::kGameEngineGlobals) + kTeamPlaces + owner * kTeamPlacesSize, count = places + 300;
        for (uint32_t area = places; area != places + Load32(count) * kAreaSize; area += kAreaSize)
        {
            const uint32_t x = Load32(area + 64), y = Load32(area + 68), z = Load32(area + 72);
            // The team's own places aren't marked while an armed bomb lies there: the bomb has its own mark
            if (isOwn && HasArmedBomb(ctx, base, area, place))
                continue;
            Store32(mark + marks::kBits, 193);
            Store32(mark + marks::kKind, marks::kThingOrPlace);
            Store32(mark + marks::kObject, Load32(area + 96));
            Store32(mark + marks::kPicture, kNone);
            // Another color for somebody who carries a bomb
            const uint32_t carried = Call(ctx, base, player_find_weapon_of_type, player, 1u);
            StoreFloat(mark + marks::kHowClear, Real(kOne));
            Store16(mark + marks::kLetters, 0);
            Store32(mark + marks::kPlace, x);
            Store32(mark + marks::kPlace + 4, y);
            Store32(mark + marks::kPlace + 8, z);
            Store32(mark + marks::kWhose, carried == kNone ? marks::kNobodys : marks::kOwn);
            marks::ShowMark(ctx, base, screen, mark);
        }
    }

    // How the parts of a level are joined: up to 64 seams, each {(byte) and +1 (byte) the parts on both sides, +2 (2 bytes) how many
    // openings, +4 the openings, 16 bytes each {the middle, +12 and +13 (bytes) the room on each side, +14 and +15 (bytes) which opening
    // it is there}}
    constexpr uint32_t kSeamSize = 516, kMostOpenings = 32, kOpeningSize = 16;
    // The same in a part's tag: {.., +12 how many seams, +16 the seams, 40 bytes each {its name, 16 bytes, .., +28 how many openings, +32
    // those, 16 bytes each {the room, +4 the middle}}}
    constexpr uint32_t kTagSeamSize = 40, kNameSize = 16;

    uint32_t SeamsOfPart(uint32_t level, uint32_t part) { return TagData(Load32(Load32(TagData(level) + 24) + part * 108 + 12)); }

    // Whether both tags mean the same seam, by its name. A name of only zeros is none
    bool IsSameSeam(uint32_t name, uint32_t otherName)
    {
        bool isEmpty = true;
        for (uint32_t i = 0; i < kNameSize; i++)
            isEmpty = isEmpty && Load8(name + i) == 0;
        return !isEmpty && CompareBytes(name, otherName, kNameSize) == 0;
    }

    // Notes an opening of the part on one side.  If the other part has noted it already, both belong together
    //   side: 0 or 1; hasOther: is the part on the other side there?
    void JoinOpening(uint32_t seam, uint32_t side, bool hasOther, uint32_t opening, uint32_t number)
    {
        bool isJoined = false;
        for (int32_t i = 0; hasOther && i < Short(seam + 2); i++)
        {
            const uint32_t its = seam + 4 + uint32_t(i) * kOpeningSize;
            if (Load8(its + 12 + side) != 255)
                continue;
            const double y = Single(Real(opening + 8) - Real(its + 4)), x = Single(Real(opening + 4) - Real(its)),
                z = Single(Real(opening + 12) - Real(its + 8));
            if (Single(z * z + Single(x * x + Single(y * y))) < Real(kNearSquared))
            {
                const uint32_t room = Load32(opening);
                Store8(its + 14 + side, number);
                Store8(its + 12 + side, room);
                isJoined = true;
            }
        }
        if (isJoined || SignedShort(seam + 2) == kMostOpenings)
            return;
        // A new one, of which only this side is known
        const uint32_t its = seam + 4 + SignedShort(seam + 2) * kOpeningSize;
        Copy(its, opening + 4, 12);
        Store8(its + 12 + side, Load32(opening));
        Store8(its + 14 + side, number);
        Store16(seam + 2, Load16(seam + 2) + 1);
    }

    // Joins one seam of a part.  tagSeam: the seam in the part's tag; number: which one
    void JoinSeam(uint32_t level, uint32_t part, uint32_t seam, uint32_t tagSeam, uint32_t number)
    {
        for (int32_t i = 0; i < int32_t(Load32(tagSeam + 28)); i++)
        {
            const uint32_t opening = Load32(tagSeam + 32) + uint32_t(i) * kOpeningSize;
            // Take the side that is free
            if (Signed8(Load8(seam)) != part && Signed8(Load8(seam + 1)) != part)
            {
                if (Signed8(Load8(seam)) == kNone)
                    Store8(seam, part);
                else if (Signed8(Load8(seam + 1)) == kNone)
                    Store8(seam + 1, part);
                else
                    return;
            }
            const uint32_t side = Signed8(Load8(seam + 1)) == part ? 1 : 0, other = Signed8(Load8(seam + 1 - side));
            if (other != kNone)
            {
                // The part on the other side must know the seam, too
                const uint32_t otherSeams = SeamsOfPart(level, other);
                if (int32_t(number) >= int32_t(Load32(otherSeams + 12))
                    || !IsSameSeam(Load32(otherSeams + 16) + number * kTagSeamSize, tagSeam))
                {
                    Store8(seam + side, kNone);
                    return;
                }
            }
            JoinOpening(seam, side, other != kNone, opening, uint32_t(i));
        }
    }
}

// Works out the marks for one screen in a match of Assault: those over the players, the bombs that lie somewhere, and the places to which they
// must be brought.
//   In:  r3 rules: the rules of the match
//        r4 screen: which screen, 0 to 3
//        r5 ownPlayer: the player whose view it is
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(822A0DA0, bomb_match_draw_marks, {
    const uint32_t rules = ctx.r3.u32, screen = ctx.r4.u32, ownPlayer = ctx.r5.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 1328);
    Call(ctx, base, match_draw_player_marks, rules, screen, ownPlayer);
    if (!True(Call(ctx, base, engine_round_counts)))
        return ctx.r3.u32;
    const uint32_t player = screen != kNone ? Load32(TlsSlot(ctx, tls::kPlayerMappingGlobals) + (screen + 46) * 4) : kNone;
    const uint32_t data = TlsElement(ctx, kPlayers, player, 880), team = Load32(data + 312), match = TlsSlot(ctx, tls::kGameEngineGlobals),
        rulesAt = match + 63446;
    const bool defends = (Load16(rulesAt) & kOnlyOneAttacks) != 0 && Load32(match + 63432) == team;
    const bool carries = True(Call(ctx, base, team_has_flag_carrier, team)), onlyOneAttacks = (Load16(rulesAt) & kOnlyOneAttacks) != 0;
    for (uint32_t other = 0; other < kTeamCount; other++)
    {
        if (!True(Call(ctx, base, team_is_active, other)))
            continue;
        const uint32_t bomb = Call(ctx, base, engine_record_find, other);
        const bool isOwn = Load32(data + 312) == other;
        // The own places while the team defends them; those of the others while somebody of the own team carries a bomb
        if (isOwn ? defends : carries && (!onlyOneAttacks || Load32(match + 63432) == other))
            MarkPlaces(ctx, base, other, isOwn, player, screen, frame.Address(32), frame.Address(80));
        // The team's bomb, if nobody carries it
        const uint32_t mark = frame.Address(96);
        if (bomb == 0 || Load32(bomb + 12) != kNone
            || !True(Call(ctx, base, flag_fill_mark, mark, Load32(bomb), 0u, Load32(data + 312) != other ? 1u : 0u, 0u)))
            continue;
        WriteSecondsLeft(ctx, base, other, mark, frame.Address(144));
        marks::ShowMark(ctx, base, screen, mark);
    }
    if ((Load16(rulesAt) & kHasNeutralBomb) == 0)
        return ctx.r3.u32;
    // The bomb that belongs to nobody
    const uint32_t bomb = Call(ctx, base, engine_record_find, kNeutral), mark = frame.Address(32);
    if (bomb == 0 || Load32(bomb + 12) != kNone || !True(Call(ctx, base, flag_fill_mark, mark, Load32(bomb), 0u, 0u, 0u)))
        return ctx.r3.u32;
    Store32(mark + marks::kWhose, marks::kNobodys);
    // If it lies armed in the own team's place, the others have brought it there
    constexpr uint32_t kNoPlace = 9;
    const uint32_t goal = Call(ctx, base, bomb_match_find_goal, Load32(bomb), 0u);
    if (goal != kNoPlace)
        Store32(mark + marks::kWhose, SignedShort(match + 16 + goal * 2) == Load32(data + 312) ? marks::kOfOthers : marks::kOwn);
    WriteSecondsLeft(ctx, base, kNeutral, mark, frame.Address(656));
    marks::ShowMark(ctx, base, screen, mark);
    return ctx.r3.u32;
})

// Joins a part of the level that was just loaded with the parts next to it: notes which rooms lie on both sides of each opening in its
// seams.
//   In:  r3 level: the level's tag
//        r4 part: which part
//   Out: r3 = nothing of use
H3_REPLACE_INT(821B66C8, structure_seams_join_part, {
    const uint32_t level = ctx.r3.u32, part = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 144);
    const uint32_t bit = ShiftBit(part), joinedParts = 34056, bothLoaded = 34048;
    // Was it joined already?
    if ((Load32(TlsSlot(ctx, tls::kStructureSeams) + joinedParts) & bit) != 0)
        return level;
    // One seam after the other. The tag has {.., +12 how many, +16 the seams}
    const uint32_t definition = SeamsOfPart(level, part);
    for (int32_t i = 0; i < int32_t(Load32(definition + 12)); i++)
        JoinSeam(level, part, TlsSlot(ctx, tls::kStructureSeams) + 1024 + uint32_t(i) * kSeamSize,
            Load32(definition + 16) + uint32_t(i) * kTagSeamSize,
            uint32_t(i));
    // Note which seams can be used now
    const uint32_t bits = frame.Address(0);
    Call(ctx, base, seams_get_both_sides_loaded, bits);
    Copy(TlsSlot(ctx, tls::kStructureSeams) + bothLoaded, bits, 8);
    Store32(TlsSlot(ctx, tls::kStructureSeams) + joinedParts, bit | Load32(TlsSlot(ctx, tls::kStructureSeams) + joinedParts));
    return bits;
})
