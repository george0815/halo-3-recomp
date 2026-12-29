// A character begins to hit with the weapon in its hand, and how well a match fits to a party that looks for one.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "cseries/four_numbers.h"
#include "game/game_state_layout.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/variables_network.h"
#include "types/variables_levels.h"
#include "types/motor_names.h"

#include <algorithm>
#include <bit>
#include <cmath>
#include <cstdint>

H3_GAME_FUNCTION(820A0538, unit_does_action);
H3_GAME_FUNCTION(820A05D8, weapon_any_trigger_is_held);
H3_GAME_FUNCTION(820E8F00, unit_state_ask_at_28);
H3_GAME_FUNCTION(82102240, object_get_definition_of_record);
H3_GAME_FUNCTION(822FC408, animation_graph_get_animation);
H3_GAME_FUNCTION(82327258, unit_get_fully_noticed_unit);
H3_GAME_FUNCTION(8233E620, motor_submit_task);
H3_GAME_FUNCTION(8234B050, weapon_stop_all);
H3_GAME_FUNCTION(82355EC8, motor_find_slot_of_action);
H3_GAME_FUNCTION(8237A0C0, unit_choose_melee_animation);
H3_GAME_FUNCTION(8237E638, unit_play_weapon_effect);
H3_GAME_FUNCTION(823ABF38, network_tell_reload);
H3_GAME_FUNCTION(823DD2E8, playlist_get_least_players);
H3_GAME_FUNCTION(823DD348, playlist_get_most_players);
H3_GAME_FUNCTION(82441C00, teams_make);
H3_GAME_FUNCTION(82473780, unit_find_first_person_animation);
H3_GAME_FUNCTION(8257B878, playlist_get_skill_distance);
H3_GAME_FUNCTION(8258E5C0, memory_fill);  // memset

namespace
{
    using namespace h3::native::objects::call_helpers;
    namespace objects = h3::native::objects;
    namespace tls = h3::native::game::tls;  // the list of each thread: where the parts of the game's state are
    namespace ppc = h3::native::cseries::ppc;
    using h3::native::Call;
    using h3::native::GuestFrame;
    using objects::Load16;
    using objects::Load32;
    using objects::Load8;
    using objects::ShiftBit;
    using objects::Single;
    using objects::TlsSlot;
    using h3::native::With;

    using namespace h3::native::vars;
    namespace actions = h3::native::actions;
    namespace motor_tasks = h3::native::motor_tasks;
    using h3::native::objects::TruncateToInt32;

    // ---- hitting ----

    // The names of the animations
    enum : uint32_t
    {
        kHit = 10, kFirstHit = 119, kFirstHitEnds = 120, kSecondHit = 121, kSecondHitEnds = 122, kThirdHit = 123,
        kLunge = 588, kLungeInAir = 589, kUnaimedLunge = 590, kUnaimedLungeInAir = 591, kDash = 604, kDashInAir = 605, kStrike1 = 637, kStrike4 = 640,
    };
    enum { kUsual = 1, kDashes = 2, kDashesUnaimed = 3 };  // kinds of hits

    struct Hit
    {
        uint32_t name;    // of the animation for the body
        uint32_t effect;  // which effect the weapon plays
        uint32_t arms;    // the name of the animation for the arms, as the player sees them. kNone = the body's
    };

    // Is the character in the air? (Its state answers that)
    bool IsInAir(PPCContext& ctx, uint8_t* base, uint32_t unit) { return True(Call(ctx, base, unit_state_ask_at_28, unit)); }

    // Which hit comes next? last: the one that goes on now, or kNone. Gives false if none can follow
    bool ChooseHit(PPCContext& ctx, uint8_t* base, uint32_t unit, uint32_t last, uint32_t kind, uint32_t weapon, bool isBiped, Hit& hit)
    {
        if (last == kFirstHit)
        {
            hit = kind == kUsual ? Hit{kSecondHit, 31, kSecondHit} : Hit{kFirstHitEnds, 30, kNone};
            return true;
        }
        if (last == kSecondHit)
        {
            hit = kind == kUsual ? Hit{kThirdHit, 33, kThirdHit} : Hit{kSecondHitEnds, 32, kNone};
            return true;
        }
        // It has reached its target
        if (last == kDash || last == kDashInAir)
        {
            hit = last == kDash ? Hit{kLunge, 39, kLunge} : Hit{kLungeInAir, 41, kLungeInAir};
            return true;
        }
        if (last != kNone && (int32_t(last) < int32_t(kStrike1) || int32_t(last) > int32_t(kStrike4)))
            return false;

        switch (kind)
        {
        case kDashes:
            hit = isBiped && IsInAir(ctx, base, unit) ? Hit{kDashInAir, 40, kDashInAir} : Hit{kDash, 38, kDash};
            return true;
        case kDashesUnaimed:
            hit = isBiped && IsInAir(ctx, base, unit) ? Hit{kUnaimedLungeInAir, 43, kUnaimedLungeInAir} : Hit{kUnaimedLunge, 42, kUnaimedLunge};
            return true;
        case kUsual:
            if (weapon != kNone)
            {
                // Some weapons have several hits, and one is chosen by chance
                if (const uint32_t entry = Call(ctx, base, unit_choose_melee_animation, weapon); entry != 0 && Load32(entry) != kNone)
                {
                    hit = {Load32(entry), Load32(entry + 4), Load32(entry + 8)};
                    return true;
                }
                if (Call(ctx, base, unit_find_first_person_animation, weapon, uint32_t(kFirstHit)) != 0)
                {
                    hit = {kFirstHit, 29, kFirstHit};
                    return true;
                }
            }
            hit = {kHit, 17, kHit};
            return true;
        default:
            return false;
        }
    }

    // Starts the animation, or the usual one if it hasn't got that one. wish: room for what is wanted
    bool StartHit(PPCContext& ctx, uint8_t* base, uint32_t unit, uint32_t name, uint32_t wish)
    {
        // {(byte) 1, +1 (byte), .., +4 the task, +8 the action, +12 the animation, .., +24 and +25 (bytes)}
        const auto Start = [&](uint32_t animation) {
            Store8(wish, 1);
            Store8(wish + 1, 0);
            Store32(wish + 4, motor_tasks::kMelee);
            Store32(wish + 8, actions::kMeleePlayer);
            Store32(wish + 12, animation);
            Store8(wish + 24, 0);
            Store8(wish + 25, 0);
            return Call(ctx, base, motor_submit_task, unit, wish) != 0;
        };
        if (Start(name))
            return true;
        const bool isOneOfSeveral = name == kFirstHit || name == kSecondHit || name == kThirdHit || (name >= kStrike1 && name <= kStrike4);
        if (!isOneOfSeveral)
            return false;
        return (name != kStrike1 && Start(kStrike1)) || Start(kHit);
    }

    // Lets the character dash at its target on the way. landsAt: when the blow lands, or kNone; isLong: (bool) it was farther away
    void DashAt(PPCContext& ctx, uint8_t* base, uint32_t unit, uint32_t target, uint32_t landsAt, uint32_t isLong, uint32_t wish)
    {
        Store8(wish, 1);
        Store8(wish + 1, 0);
        Store32(wish + 4, motor_tasks::kBipedGroundDash);
        Store32(wish + 8, kNone);
        Store32(wish + 12, target);
        Store32(wish + 16, landsAt);
        Store8(wish + 20, isLong);
        Call(ctx, base, motor_submit_task, unit, wish);
    }

    // The animation that is played: that of the arms, or else that of the body. 0 if there is none
    uint32_t FindAnimation(PPCContext& ctx, uint8_t* base, uint32_t unit, uint32_t weapon, uint32_t arms)
    {
        if (weapon != kNone && arms != kNone)
            if (const uint32_t animation = Call(ctx, base, unit_find_first_person_animation, weapon, arms); animation != 0)
                return animation;
        const uint32_t slot = Call(ctx, base, motor_find_slot_of_action, unit, uint32_t(actions::kMeleePlayer));
        if (slot == 0)
            return 0;
        // {the tag with the animations, .., +8 which one, +10 (2 bytes) its second half}
        const uint32_t record = Call(ctx, base, object_get_definition_of_record, unit, slot);
        if (record == 0 || Load16(record + 10) >= 0x8000)
            return 0;
        return Call(ctx, base, animation_graph_get_animation, TagData(Load32(record)), Load32(record + 8));
    }

    // The weapon in one of its hands, or kNone
    uint32_t WeaponIn(uint32_t data, uint32_t hand)
    {
        constexpr uint32_t kHands = 602, kWeapons = 608;
        const uint32_t which = Signed8(Load8(data + kHands + hand));
        return which != kNone ? Load32(data + kWeapons + which * 4) : kNone;
    }

    // ---- how well a match fits ----

    // Parts of what is known about a group of players
    enum : uint32_t
    {
        kPlayerCount = 4,       // how many
        kWhich = 8,             // which of the 16 places are taken, one bit each
        kPlayer = 12,           // 8 bytes for each player: {.., +4 the number of their party}
        kAverageA = 140, kAverageB = 152, kAverageC = 156,  // averages of what is known about their games; B is a fraction
        kHighest = 144, kLowest = 148,                      // their skill
        kBestSizes = 160, kGoodSizes = 164,                 // parties of which size complete the match, and which can come: one bit each
        kHosts = 168,           // how many consoles are good enough to lead a match
        kWorstRouter = 172,     // how hard it is to reach the worst of the consoles: 1 to 3
        kNumberA = 176, kNumberB = 184,  // two numbers of the leading console
        kRouter = 188,          // how hard it is to reach that one
        kNotes = 192,           // (byte) 1 somebody has left too many matches, 4 mustn't be mixed with others
    };
    enum { kDoesNotFit = 0, kNotNow = 1, kFits = 2 };
    // Kinds of search
    enum { kSkillInRange = 1, kFastLine = 2, kSameNumber = 3 };
    // Kinds of playlists: each player alone or teams, and whether they count for the skill
    enum { kCounts = 1, kTeams = 2, kTeamsCount = 3 };

    uint32_t Setting(uint32_t offset) { return Load32(kNetworkSettings + offset); }
    int32_t Signed(uint32_t address) { return int32_t(Load32(address)); }

    // May players with these skills play together? How far they can be apart depends on the skill
    bool CanPlayTogether(PPCContext& ctx, uint8_t* base, uint32_t lowest, uint32_t highest)
    {
        constexpr uint32_t kFirstLevel = 0x82025B54, kLastLevel = 0x82025B58;  // 1 and 50
        const auto InLimits = [](uint32_t skill) {
            return int32_t(skill) <= 1 ? Load32(kFirstLevel) : int32_t(skill) < 50 ? skill : Load32(kLastLevel);
        };
        const uint32_t from = InLimits(highest - Call(ctx, base, playlist_get_skill_distance, highest));
        const uint32_t to = InLimits(lowest + Call(ctx, base, playlist_get_skill_distance, lowest));
        return int32_t(lowest) >= int32_t(from) && int32_t(highest) <= int32_t(to);
    }

    // Can all parties be put into teams? there and coming: the two groups; entries: room for 16 players, 12 bytes each {the party, .., +8 the
    // skill}
    bool CanMakeTeams(PPCContext& ctx, uint8_t* base, uint32_t playlist, uint32_t there, uint32_t coming, uint32_t count, uint32_t entries)
    {
        constexpr uint32_t kRoomSize = 192, kTeamCount = 576, kTeamSize = 584, kMayBeUneven = 588, kAnyDifference = 15;
        Call(ctx, base, memory_fill, entries, 0u, kRoomSize);
        // Nobody's skill matters here, so all have the same
        uint32_t entry = entries, lastParty = 0;
        const auto AddPlayers = [&](uint32_t group, uint32_t firstParty) {
            for (uint32_t i = 0; i < 16; ++i)
            {
                if ((Load32(group + kWhich) >> i & 1) == 0)
                    continue;
                const uint32_t party = Load32(group + kPlayer + i * 8 + 4) + firstParty;
                Store32(entry + 8, 1);
                Store32(entry + 4, Load32(group + kPlayer + i * 8));
                Store32(entry, party);
                entry += 12;
                if (group == there && int32_t(lastParty) <= int32_t(party))
                    lastParty = party;
            }
        };
        AddPlayers(there, 0);
        // The parties of the others get the numbers after those
        AddPlayers(coming, lastParty + 1);

        const bool counts = Load32(playlist + 60) == kTeamsCount;
        const uint32_t difference = counts ? Load32(playlist + kMayBeUneven) : Load8(playlist + kMayBeUneven) != 0 ? kAnyDifference : 0;
        const uint32_t home = ctx.r1.u32;  // the last arguments are on the stack
        Store32(home + 84, count);
        Store32(home + 92, entries);
        Store32(home + 100, 0);
        Store32(home + 108, 0);
        return True(Call(ctx, base, teams_make, Load32(playlist + kTeamCount), 0u, Load32(playlist + kTeamSize), difference,
            counts ? 1u : 0u, 0u, 0u, 0u));
    }

    // The points: each thing that is good adds some
    uint32_t CountPoints(PPCContext& ctx, uint8_t* base, uint32_t offer, uint32_t wanted, uint32_t kind, uint32_t fullParty, uint32_t together)
    {
        const uint32_t there = offer + 16, coming = wanted + 20;
        const bool counts = kind == kCounts || kind == kTeamsCount;
        uint32_t points = Setting(716) + Setting(720) * together;
        // With them the match has as many players as the largest party
        if (Signed(there + kPlayerCount) < int32_t(fullParty) && int32_t(together) >= int32_t(fullParty))
            points += Setting(724);
        if ((Load32(there + kBestSizes) & ShiftBit(Load32(coming + kPlayerCount) - 1)) != 0)
            points += Setting(728);
        // One of them waits for long already
        if (Signed(offer) >= int32_t(Setting(732)))
            points += Setting(736);
        if (Signed(wanted) >= int32_t(Setting(740)))
            points += Setting(744);

        // The closer both groups are, the better
        const auto AddForDistance = [&](uint32_t part, uint32_t most, uint32_t forEach) {
            const int32_t difference = int32_t(Load32(there + part) - Load32(coming + part));
            const int32_t distance = difference < 0 ? int32_t(0 - uint32_t(difference)) : difference;
            if (distance <= int32_t(Setting(most)))
                points += (Setting(most) - uint32_t(distance)) * Setting(forEach);
        };
        AddForDistance(kAverageA, 748, 752);
        const double distance = std::fabs(Single(Real(there + kAverageB) - Real(coming + kAverageB))), most = Real(kNetworkSettings + 756);
        if (!(distance > most))
            points = uint32_t(TruncateToInt32(Single(std::fma(Single(most - distance), Single(double(int32_t(Setting(760)))),
                Single(double(int32_t(points)))))));
        AddForDistance(kAverageC, 764, 768);

        // Exactly one console can lead
        if (Load32(there + kHosts) + Load32(coming + kHosts) == 1)
            points += Setting(772);
        if (Load32(there + kNumberB) == Load32(coming + kNumberB))
            points += Setting(776);
        points += Setting(780);
        if (!counts)
        {
            if (Load32(there + kNumberA) == Load32(coming + kNumberA))
                points += Setting(784);
            if (((Load8(there + kNotes) ^ Load8(coming + kNotes)) & 1) == 0)
                points += Setting(788);
        }

        // A fast line between them
        const uint32_t time = Load32(wanted + 4), longest = Setting(796);
        if (int32_t(time) <= int32_t(longest))
        {
            const auto Fraction = [](uint32_t whole) { return Single(double(int32_t(whole))); };
            const double lost = Single(Fraction(time * Setting(804)) / Fraction(Setting(800)));
            points = uint32_t(TruncateToInt32(Single(Single(Fraction(longest) - lost) + Fraction(points))));
        }
        return points;
    }
}

// A character begins to hit with what it has in its hand: chooses the animation, starts it, and notes when the blow lands. After a first
// and a second hit another one can follow. From farther away it dashes at its target first.
//   In:  r3 unit
//        r4 kind: 1 a usual hit, 2 it dashes at its target, 3 the same without a target
//        r5 target: who is to be hit, or kNone
//        r6 isTargetSure: (byte) 1: don't look for a better target
//        r7 isFromOther: a number that belongs to the action; it is only kept
//   Out: r3 = 1 if it hits
H3_REPLACE_INT(8237A1A0, unit_begin_melee, {
    ppc::FlushModeOff flushModeOff(ctx);
    constexpr uint32_t kMelee = 362, kType = 154, kWeaponBits = 432, kIsHeldBack = 1 << 2, kUnitTypes = 1 << 0 | 1 << 1 | 1 << 12;
    // What is kept about the hit
    enum : uint32_t { kName = 60, kIsFromOther = 64, kSpeed = 65, kLandsAt = 67, kNextFrom = 68, kEndsAt = 69 };
    enum { kLands = 0, kNextCanBegin = 1 };                 // events of an animation
    constexpr uint32_t kFrameTime = 0x8202AED4, kNearlyOne = 0x820265BC, kLongestDash = 0x820242D8;
    const uint32_t unit = ctx.r3.u32, kind = ctx.r4.u32, isFromOther = ctx.r7.u32;
    const bool isTargetSure = True(ctx.r6.u32);
    uint32_t target = ctx.r5.u32;
    GuestFrame frame(ctx, base, 464 - 80);
    const uint32_t data = Data(ctx, unit), melee = data + SignedShort(data + kMelee), weapon = WeaponIn(data, 0);
    // Some weapons don't let their owner dash
    const bool isHeldBack = weapon != kNone && (Load32(TagData(Load32(Data(ctx, weapon))) + kWeaponBits) & kIsHeldBack) != 0;
    const bool isBiped = (ShiftBit(Signed8(Load8(data + kType))) & 1) != 0;

    // Which hit, and does it begin?
    Hit hit;
    const uint32_t last = True(Call(ctx, base, unit_does_action, unit, uint32_t(actions::kMeleePlayer))) ? Load32(melee + kName)
        : kNone;
    if (!ChooseHit(ctx, base, unit, last, kind, weapon, isBiped, hit) || !StartHit(ctx, base, unit, hit.name, frame.Address(32)))
        return 0;

    const auto TicksASecond = [&] { return Single(double(Short(TlsSlot(ctx, tls::kGameTimeGlobals) + 4))); };
    if (hit.name == kDash || hit.name == kDashInAir)
    {
        // The dash lasts for up to two seconds, and the blow comes at its end
        if (isBiped)
        {
            if (!isTargetSure)
                if (const uint32_t noticed = Call(ctx, base, unit_get_fully_noticed_unit, unit); noticed != kNone)
                    target = noticed;
            if (target != kNone && target != unit)
                DashAt(ctx, base, unit, target, kNone, 1, frame.Address(160));
        }
        Store8(melee + kLandsAt, kNone);
        Store8(melee + kNextFrom, kNone);
        Store8(melee + kEndsAt, uint32_t(TruncateToInt32(Single(std::fma(TicksASecond(), Real(kLongestDash), Real(kHalf))))));
    }
    else
    {
        const uint32_t animation = FindAnimation(ctx, base, unit, weapon, hit.arms);
        if (animation == 0)
            return 0;
        // In which picture of the animation something happens; -1 = never. {.., +44 how many events, +48 the events: (2 bytes) which, (2
        // bytes) when}
        const auto FindEvent = [&](uint32_t which) {
            const uint32_t events = Load32(animation + 48);
            for (uint32_t i = 0; int32_t(i) < int32_t(Load32(animation + 44)); ++i)
                if (Load16(events + i * 4) == which)
                    return Short(events + i * 4 + 2);
            return -1;
        };
        // An animation has 30 pictures a second, the game 60 ticks
        const auto TickOf = [&](int32_t picture) {
            return uint32_t(TruncateToInt32(Single(std::fma(Single(TicksASecond() * Single(double(picture))), Real(kFrameTime),
                Real(kHalf)))));
        };
        const int32_t lands = FindEvent(kLands), nextCanBegin = FindEvent(kNextCanBegin);
        Store8(melee + kLandsAt, lands != -1 ? TickOf(lands) : kNone);
        Store8(melee + kNextFrom, nextCanBegin != -1 ? TickOf(nextCanBegin) : kNone);
        Store8(melee + kEndsAt, TickOf(Short(animation + 16)));
        if (isBiped && target != kNone && target != unit && !isHeldBack)
            DashAt(ctx, base, unit, target, Signed8(Load8(melee + kLandsAt)), 0, frame.Address(96));
    }

    Store32(melee + kName, hit.name);
    Store8(melee + kSpeed, 0);
    Store8(melee + 66, 0);
    Store8(melee + 70, 0);
    Store8(melee + kIsFromOther, isFromOther);
    Store8(melee + 71, 0);
    // Whoever runs fast, or is in the air, hits harder
    if (const double fastest = Real(Load32(Load32(kGameGlobalsTag) + 348) + 4); fastest > Real(kZero))
    {
        const auto Part = [&](uint32_t offset) { return Real(data + offset); };
        const double ahead = Single(std::fma(Part(96), Part(120), Single(std::fma(Part(104), Part(128), Single(Part(100) * Part(124))))));
        if (Single(ahead / fastest) > Real(kNearlyOne))
            Store8(melee + kSpeed, 127);
    }
    if (Load8(data + kType) == 0 && IsInAir(ctx, base, unit))
        Store8(melee + kSpeed, 255);

    // Its weapons stop shooting, and the other consoles hear that
    if ((ShiftBit(Signed8(Load8(data + kType))) & kUnitTypes) != 0)
    {
        const uint32_t dataNow = Data(ctx, unit), right = WeaponIn(dataNow, 0), left = WeaponIn(dataNow, 1);
        const auto Stop = [&](uint32_t which) {
            if (which == kNone || !True(Call(ctx, base, weapon_any_trigger_is_held, which, kNone, 0u)))
                return 0u;
            Call(ctx, base, weapon_stop_all, which, 0u);
            return 1u;
        };
        const uint32_t stoppedRight = Stop(right), stoppedLeft = Stop(left);
        if (stoppedRight != 0 || stoppedLeft != 0)
            Call(ctx, base, network_tell_reload, unit, stoppedRight, stoppedLeft);
    }
    Call(ctx, base, unit_play_weapon_effect, unit, hit.effect);
    return 1;
})

// How well does a match fit to a party that looks for one? They must fit in number, skill and connection. Points tell which of several
// matches is the best.
//   In:  r3 offer: the match {for how many seconds it is looked for, +4 the kind of search, +8 and +12 from which to which skill, +16
//          the players that are there, 196 bytes}
//        r4 wanted: the party {.., +4 how long the way there and back takes, +8 the kind of search, +12 and +16 from which to which
//          skill, +20 its players}
//        r5 pointsAt: gets the points
//   Out: r3 = 0 = doesn't fit, 1 = not now, 2 = fits
H3_REPLACE_INT(824231F8, match_rate_for_party, {
    ppc::FlushModeOff flushModeOff(ctx);
    constexpr uint32_t kLongestWay = 852, kKind = 60, kSplitsGuests = 600;  // in the settings and in the playlist
    const uint32_t offer = ctx.r3.u32, wanted = ctx.r4.u32, pointsAt = ctx.r5.u32, there = offer + 16, coming = wanted + 20;
    GuestFrame frame(ctx, base, 464 - 80);
    // Can a party of this size come at all?
    const uint32_t players = Load32(coming + kPlayerCount);
    if ((Load32(there + kGoodSizes) & ShiftBit(players - 1)) == 0)
        return kNotNow;

    // What both of them look for
    const uint32_t searchOne = Load32(offer + 4), searchOther = Load32(wanted + 8);
    const auto IsInRange = [](uint32_t group, uint32_t range) {
        return Signed(group + kLowest) >= Signed(range) && Signed(group + kHighest) <= Signed(range + 4);
    };
    bool fits = true;
    if (searchOne == kSkillInRange && !IsInRange(coming, offer + 8))
        fits = false;
    if (searchOther == kSkillInRange && !IsInRange(there, wanted + 12))
        fits = false;
    if ((searchOne == kFastLine || searchOther == kFastLine) && Signed(wanted + 4) > int32_t(Setting(kLongestWay)))
        fits = false;
    if ((searchOne == kSameNumber || searchOther == kSameNumber) && Load32(there + kNumberB) != Load32(coming + kNumberB))
        fits = false;
    if (!fits)
        return kDoesNotFit;

    // Is there room for all?
    const uint32_t playlist = Load32(kOnlineSettings), fullParty = Call(ctx, base, playlist_get_least_players, playlist);
    const uint32_t together = Load32(there + kPlayerCount) + players;
    if (int32_t(together) > int32_t(Call(ctx, base, playlist_get_most_players, playlist)))
        return kNotNow;
    const uint32_t lowest = uint32_t(std::min(Signed(there + kLowest), Signed(coming + kLowest)));
    const uint32_t highest = uint32_t(std::max(Signed(there + kHighest), Signed(coming + kHighest)));
    if (!CanPlayTogether(ctx, base, lowest, highest))
        return kDoesNotFit;
    const uint32_t kind = Load32(playlist + kKind);
    if (kind == kTeamsCount && Load8(playlist + kSplitsGuests) != 0 && ((Load8(there + kNotes) ^ Load8(coming + kNotes)) & 4) != 0)
        return kNotNow;
    // A console that is hard to reach can only play with one that is easy to reach
    const uint32_t router = Load32(coming + kWorstRouter);
    if (Signed(there + kRouter) > (router == 1 ? 3 : router == 2 ? 2 : 1))
        return kDoesNotFit;
    if ((kind == kTeams || kind == kTeamsCount) && !CanMakeTeams(ctx, base, playlist, there, coming, together, frame.Address(80)))
        return kNotNow;
    Store32(pointsAt, CountPoints(ctx, base, offer, wanted, kind, fullParty, together));
    return kFits;
})
