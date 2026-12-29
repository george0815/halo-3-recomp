// Four functions that collect what others need to know: which sounds come from the rooms beside this one, where a sound comes from, which
// player a controller belongs to, and the points of a campaign game.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "cseries/whole_numbers.h"
#include "game/game_state_layout.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/variables_levels.h"
#include "types/variables_matches.h"
#include "types/variables_menus.h"
#include "types/variables_players.h"

#include <cstdint>

H3_GAME_FUNCTION(820807A0, game_is_playback);  // game_globals_option_304_active
H3_GAME_FUNCTION(82084740, data_iterator_next);
H3_GAME_FUNCTION(820A94D0, object_get_root_location);
H3_GAME_FUNCTION(820AC748, object_try_and_get_and_verify_type);
H3_GAME_FUNCTION(820BAB88, cluster_reference_from_point);  // pvs_set_camera
H3_GAME_FUNCTION(820DB610, matrix3x3_to_quaternion);
H3_GAME_FUNCTION(820E4140, object_get_function_value);
H3_GAME_FUNCTION(820F8248, node_rotation_from_direction);
H3_GAME_FUNCTION(820FCF30, object_markers_get);
H3_GAME_FUNCTION(820FE0B0, object_get_total_velocity);
H3_GAME_FUNCTION(8210FF20, object_get_attachment_marker);
H3_GAME_FUNCTION(82115A00, sort_values);
H3_GAME_FUNCTION(82127B38, structure_cluster_pair_audibility);
H3_GAME_FUNCTION(82127C50, disc_distance);
H3_GAME_FUNCTION(821F7568, controller_set_player);
H3_GAME_FUNCTION(821FBE50, scale_to_16_bits);
H3_GAME_FUNCTION(82200498, object_root_is_flagged_machine);
H3_GAME_FUNCTION(822008F0, player_controller_claim);
H3_GAME_FUNCTION(82217E98, campaign_scoring_is_allowed);
H3_GAME_FUNCTION(82218A58, level_get_value_for_time);
H3_GAME_FUNCTION(82218CE8, campaign_metagame_get_multiplier);
H3_GAME_FUNCTION(82219420, campaign_points_find_player);
H3_GAME_FUNCTION(822195D8, campaign_metagame_get_player);
H3_GAME_FUNCTION(8223B668, effect_system_get_location);
H3_GAME_FUNCTION(82249FE0, contact_sound_get_place);
H3_GAME_FUNCTION(8247AB18, list_of_four_get_place);
H3_GAME_FUNCTION(824A3F58, list_limit_line);
H3_GAME_FUNCTION(8258E5C0, memory_fill);  // memset

namespace
{
    using namespace h3::native::objects::call_helpers;
    using namespace h3::native::cseries::whole_numbers;
    using namespace h3::native::vars;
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
}

// Finds out which two effects of the rooms around a place (such as echoes) are heard there: that of the room itself, and the nearest one
// that comes through a door. structure_get_background_sounds does the same for the background sounds.
//   In:  r3 scenario tag; r4 the room {BSP (s8), number (u8)}; r5 {.., +40 the place}; r8 where to put the two; r10 where to put the doors
//        through which they come, or 0; ninth value: where to put the rooms, or 0; tenth: where to put how many, or 0 (then the rest is
//        filled with NONE)
//   Out: r3 = the tenth value
// (name unconfirmed)
H3_REPLACE_INT(82127DF0, structure_get_room_effects, {
    constexpr uint32_t kBspSize = 108, kRoomSize = 220, kDoorSize = 40, kEffectSize = 84;
    constexpr int32_t kMost = 2;
    constexpr uint32_t kIsNearer = 0x8228E050;  // the function that compares two of them when they are sorted
    const uint32_t scenario = ctx.r3.u32, where = ctx.r4.u32, place = ctx.r5.u32 + 40, out = ctx.r8.u32, doorsOut = ctx.r10.u32,
                   roomsOut = Load32(ctx.r1.u32 + 84), countOut = Load32(ctx.r1.u32 + 92);
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 1200);
    const double endless = Real(kLargest);
    const uint32_t room = Load8(where + 1);
    const uint32_t structure = TagData(Load32(Load32(TagData(scenario) + 24) + uint32_t(int32_t(int8_t(Load8(where)))) * kBspSize + 12));
    const auto Room = [&](uint32_t which) { return Load32(structure + 184) + which * kRoomSize; };

    // For each one: has it been found (one bit), how far away it is, through which door and from which room it comes
    const uint32_t foundBits = frame.Address(0), distances = frame.Address(16), doors = frame.Address(272), order = frame.Address(528),
                   rooms = frame.Address(784);
    const auto IsFound = [&](uint32_t which) { return (Load32(foundBits + uint32_t(int32_t(which) >> 5) * 4) & ShiftBit(which & 31)) != 0; };
    const auto Found = [&](uint32_t which, double distance, uint32_t door, uint32_t from) {
        const uint32_t word = foundBits + uint32_t(int32_t(which) >> 5) * 4;
        StoreFloat(distances + which * 4, distance);
        Store32(doors + which * 4, door);
        Store32(rooms + which * 4, from);
        Store32(word, Load32(word) | ShiftBit(which & 31));
    };
    Store64(foundBits, 0);
    const uint32_t own = uint32_t(int32_t(Short(Room(room) + 28)));
    // That of the room itself is the nearest one of all
    if (own != kNone)
        Found(own, Real(kZero), kNone, room);

    // Every door from which one comes to this room
    const uint32_t nearDoors = Load32(structure + 592) + uint32_t(int32_t(Short(Room(room) + 30))) * 28;
    double nearest = endless;
    for (int32_t i = 0; i < int32_t(Load32(nearDoors + 4)); ++i)
    {
        enum : uint32_t { kIsClosed = 8, kIsNoDoor = 32 };  // names unconfirmed
        const uint32_t number = Load16(Load32(nearDoors + 8) + uint32_t(i) * 2), door = number & 0x7FFF,
                       data = Load32(structure + 112) + door * kDoorSize;
        const uint32_t other = uint32_t(int32_t(Short(data + ((number & 0x8000) != 0 ? 2 : 0)))), bits = Load32(data + 24);
        const uint32_t which = uint32_t(int32_t(Short(Room(other) + 28)));
        if ((bits & (kIsClosed | kIsNoDoor)) != 0 || which == own)
            continue;
        Call(ctx, base, structure_cluster_pair_audibility, structure, room, other);
        const double around = ctx.f1.f64;
        Call(ctx, base, disc_distance, structure, data, place);
        const double distance = Single(ctx.f1.f64 + around);
        if (!(distance > nearest) && own != kNone)
        {
            nearest = distance;
            Store32(doors + own * 4, door);
        }
        if (which == kNone)
            continue;
        // It must be nearer than through the doors before, and near enough at all
        const double range = Real(Load32(structure + 268) + which * kEffectSize + 20);
        if (around > range || distance > (IsFound(which) ? Real(distances + which * 4) : range))
            continue;
        Found(which, distance, door, other);
    }

    // Sorts them, the nearest first, and gives the first two
    for (uint32_t i = 0; int32_t(i) < int32_t(Load32(structure + 264)); ++i)
    {
        Store32(order + i * 4, i);
        if (!IsFound(i))
            StoreFloat(distances + i * 4, endless);
    }
    if (const uint32_t count = Load32(structure + 264); count >= 2)
        Call(ctx, base, sort_values, order, count, kIsNearer, distances);
    if (countOut != 0)
        Store32(countOut, 0);
    const int32_t all = int32_t(Load32(structure + 264)), count = all < kMost ? all : kMost;
    for (int32_t i = 0; i < count; ++i)
    {
        const uint32_t at = uint32_t(i) * 4, which = Load32(order + at);
        const bool isFound = IsFound(which);
        // Who asks for the number gets only those that were found
        if (!isFound && countOut != 0)
            break;
        Store32(out + at, isFound ? which : kNone);
        if (doorsOut != 0)
            Store32(doorsOut + at, isFound ? Load32(doors + which * 4) : kNone);
        if (roomsOut != 0)
            Store32(roomsOut + at, isFound ? Load32(rooms + which * 4) : kNone);
        if (countOut != 0)
            Store32(countOut, Load32(countOut) + 1);
    }
    return countOut;
})

// Collects what the sound system has to know about where a sound comes from: from an object, an effect, two things that touch, or a fixed
// place.
//   In:  r3 the sound that goes on, a handle; r4 where to put it {+0 bits (u16), +2 .., +3 which player hears it from inside (upper four
//        bits), +4 how strong, +8 .., +12 place, +24 rotation, +40 speed, +52 in which part of the level, +56 to +72 numbers that some
//        objects set}
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82128430, sound_source_get, {
    constexpr uint32_t kSoundSize = 28, kEffectSize = 156, kImpactSize = 180;
    constexpr uint32_t kUp = 0x8203AAE4, kNoRoom = 0x82035F08;
    enum : int32_t { kOfPlace = 0, kOfObject = 1, kOfImpact = 2, kOfEffect = 3 };                   // what makes the sound
    enum : uint32_t { kHasOwnStrength = 1, kHasEnded = 2, kIsMarked = 64 };                         // bits of the sound; names unconfirmed
    enum : uint32_t { kIsInside = 1, kHasNoPlace = 2, kIsMachine = 0x2000, kHasRoom = 0x1000, kIsMarkedOut = 0x400 };  // bits of the answer
    const uint32_t out = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 224);
    // {.., +3 what makes it, +4 bits, +6 which place on the object, +8 how strong, +12 tag, .., +20 object, effect or impact, +24 name or
    // room}
    const uint32_t sound = TlsElement(ctx, tls::kLoopingSounds, ctx.r3.u32, kSoundSize), definition = TagData(Load32(sound + 12));
    const uint32_t bits = Load16(sound + 4), owner = Load32(sound + 20), place = out + 12, room = out + 52;
    const auto Set = [&](uint32_t bit) { Store16(out, Load16(out) | bit); };
    const auto SetPlayer = [&](uint32_t player) { Store8(out + 3, (Load8(out + 3) & 15) | player << 4); };
    const auto Finish = [&] {
        const uint32_t player = Load8(out + 3) >> 4;  // the lower four bits are the same as the upper ones
        Store8(out + 3, player << 4 | player);
        return ctx.r3.u32;
    };
    Store16(out, 0);
    Store32(out + 8, Load32(Load8(sound + 3) == 0 ? sound + 20 : kNoRoom));
    Store8(out + 2, 0);
    const int32_t kind = int8_t(Load8(sound + 3));

    if (kind == kOfEffect || kind == kOfImpact)
    {
        SetPlayer(1);
        if ((bits & kHasEnded) == 0)
        {
            if (kind == kOfImpact)
            {
                Call(ctx, base, contact_sound_get_place, TlsElement(ctx, tls::kImpacts, owner, kImpactSize), place, out + 4);
                return Finish();
            }
            const uint32_t direction = frame.Address(8);
            if (True(Call(ctx, base, effect_system_get_location, owner, place, direction, out + 4)))
            {
                Call(ctx, base, node_rotation_from_direction, place, direction);
                Copy(out + 40, TlsElement(ctx, tls::kEffects, owner, kEffectSize) + 36, 12);
                Call(ctx, base, cluster_reference_from_point, room, place);
                return Finish();
            }
        }
        // It is over, so it comes from nowhere
        StoreFloat(out + 4, Real(kZero));
        Set(kHasNoPlace);
        Call(ctx, base, memory_fill, place, 0u, 44u);
        Call(ctx, base, cluster_reference_from_point, room, kZeroVector);
        Call(ctx, base, node_rotation_from_direction, place, kUp);
        return Finish();
    }
    if (kind == kOfPlace && Load8(sound + 24) != 255)
    {
        Store8(room, Load8(sound + 24));
        Store8(room + 1, Load8(sound + 25));
        Store16(room + 2, 0xFFFF);
        Set(kHasRoom);
    }

    if ((bits & kHasOwnStrength) != 0)
        StoreFloat(out + 4, Real(sound + 8));
    else
    {
        // Some objects are there only to make sounds, and can change them
        constexpr uint32_t kSceneryOfSounds = 0x200;
        const uint32_t object = kind == kOfObject ? owner : kNone;
        if ((ShiftBit(Load8(ObjectEntry(ctx, object) + 3)) & kSceneryOfSounds) != 0)
        {
            const uint32_t data = Data(ctx, owner);
            const double zero = Real(kZero);
            Store8(out + 2, Load32(data + 352));
            StoreFloat(out + 56, Real(data + 356));
            if (Real(data + 360) > zero)
            {
                Set(4);
                StoreFloat(out + 60, Real(data + 360));
            }
            if (Real(data + 364) > zero)
            {
                Set(8);
                StoreFloat(out + 64, Real(data + 364));
            }
            const auto SetShort = [&](uint32_t bit, uint32_t from, uint32_t to) {
                if (!(Real(from) > zero))
                    return;
                Set(bit);
                ctx.f1.f64 = Real(from);
                Store16(to, Call(ctx, base, scale_to_16_bits));
            };
            SetShort(16, data + 368, out + 68);
            SetShort(32, data + 372, out + 70);
            if (Real(data + 376) < zero)
            {
                Set(64);
                Store32(out + 72, Load32(data + 376));
            }
        }
        // Its strength comes from a function of the object, by name
        uint32_t tag = kNone;
        if (kind == kOfObject)
            if (const uint32_t data = Call(ctx, base, object_try_and_get_and_verify_type, owner, kNone); data != 0)
                tag = Load32(data);
        Call(ctx, base, object_get_function_value, object, Load32(sound + 24), tag, out + 4, frame.Address(0));
    }

    if (kind == kOfObject)
    {
        const uint32_t marker = frame.Address(32), player = frame.Address(0), attachment = Load16(sound + 6);
        const uint32_t name = attachment != 0xFFFF ? Call(ctx, base, object_get_attachment_marker, owner, attachment) : 0;
        Call(ctx, base, object_markers_get, owner, name, marker, 1u, 0u);
        Copy(place, marker + 96, 12);
        Call(ctx, base, matrix3x3_to_quaternion, marker + 60, out + 24);
        Call(ctx, base, object_get_total_velocity, owner, out + 40);
        Call(ctx, base, object_get_root_location, owner, room);
        Store8(player, 1);
        Call(ctx, base, player_controller_claim, owner, player, 0u);
        SetPlayer(Load8(player));
        constexpr uint32_t kIsHeardInside = 8;
        if ((Load32(definition) & kIsHeardInside) != 0 && (Load8(out + 3) & 0xF0) == 0)
        {
            Set(kIsInside);
            SetPlayer(1);
        }
        if (True(Call(ctx, base, object_root_is_flagged_machine, owner)))
            Set(kIsMachine);
    }
    else
        SetPlayer(0);
    if ((bits & kIsMarked) != 0)
        Set(kIsMarkedOut);
    return Finish();
})

// Notes to which player a camera belongs.
//   In:  r3 the camera {.., +320 which one, +324 player}; r4 player, or NONE
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8212AA90, observer_set_player, {
    const uint32_t camera = ctx.r3.u32, player = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    const uint32_t which = Load32(camera + 320);
    Store32(camera + 324, player);
    if (player == kNone)
        return camera;
    // In a film, the controller belongs to that player, too
    if (True(Call(ctx, base, game_is_playback)))
        Call(ctx, base, controller_set_player, which, player);
    Store32(kWatchedPlayers + which * 4, Load32(camera + 324));
    return ctx.r3.u32;
})

// Collects what the display of the points in the campaign shows: the points of each player, and for the one who looks, the time, the bonus
// and the rest.
//   In:  r3 which user, or NONE; r4 where to put it {+0 how many players, +4 their points, +20 .., +24 their names (8 bytes each), +56
//        their colors (16 bits each), +64 the time in minutes, +68 and +72 .., +76 .., +80 to +88 ..}
//   Out: r3 (bool) there is something to show
// (name unconfirmed)
H3_REPLACE_INT(82130610, campaign_scoring_get_display, {
    constexpr uint32_t kPlayerSize = 880, kIsTest = 0x828C29C5;
    constexpr uint32_t kFirstName = 24, kNameSize = 8, kFirstColor = 56;
    const uint32_t user = ctx.r3.u32, out = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 144);
    const uint32_t looks = user == kNone ? kNone : Load32(TlsSlot(ctx, tls::kPlayerMappingGlobals) + (user + 46) * 4);
    const uint32_t globals = Load32(kGameGlobalsTag), rules = globals != 0 && Load32(globals + 432) == 1 ? Load32(globals + 436) : 0;
    const double zero = Real(kZero);
    Call(ctx, base, memory_fill, out, 0u, 92u);
    const uint32_t game = TlsSlot(ctx, kGame);
    // Are points counted, does the display show them, and does this user play?
    if (Load8(game + 338) != 0 && (Load32(TlsSlot(ctx, tls::kCampaignScore) + 9260) & 0x30) == 0 && looks != kNone)
    {
        constexpr uint32_t kRightVersion = 8, kPerMinute = 0x820586BC;
        Store32(out, 1);
        if (Load32(game + 16) == 1 && rules != 0 && Load32(rules) == kRightVersion)
        {
            const uint32_t iterator = frame.Address(20), statistics = TlsSlot(ctx, tls::kCampaignScore);
            Store32(iterator + 8, kNone);
            Store32(iterator + 4, kNone);
            Store32(iterator, TlsSlot(ctx, kPlayers));
            for (uint32_t player = Call(ctx, base, data_iterator_next, iterator); player != 0; player = Call(ctx, base, data_iterator_next,
                iterator))
            {
                // All points: those of the levels before, and those of this one
                const uint32_t handle = Load32(iterator + 4);
                const uint32_t now = Call(ctx, base, campaign_points_find_player, statistics, handle, 1u);
                const uint32_t before = Call(ctx, base, campaign_metagame_get_player, kCampaignTotalPoints, handle);
                // The one who looks comes first
                uint32_t place = 0;
                if (handle != looks)
                {
                    place = Load32(out);
                    Store32(out, place + 1);
                }
                const uint32_t points = Load32(now + 20) - Load32(before + 20) + Load32(now + 12);
                Copy(out + kFirstName + place * kNameSize, player + 118, kNameSize);
                Store16(out + kFirstColor + place * 2, uint32_t(int32_t(int8_t(Load8(player + 113)))));
                Store32(out + 4 + place * 4, points);
                // (What this byte says isn't known)
                Store8(out + 20 + place, 0);
                // The rest is shown only for the one who looks
                if (place != 0)
                    continue;
                const double ticks = ToReal(Load32(kCampaignTotalPoints));
                StoreFloat(out + 64, Single(Single(Real(TlsSlot(ctx, kGameTime) + 8) * ticks) * Real(kPerMinute)));
                Store32(out + 76, Load32(now + 8));
                if (int32_t(Load32(now + 972)) > 0)  // points that were just added are shown apart
                {
                    Store32(out + 76, Load32(now + 8) + Load32(now + 968));
                    Store32(out + 4, Load32(out + 4) - Load32(now + 968));
                }
                Call(ctx, base, campaign_metagame_get_multiplier);
                StoreFloat(out + 68, ctx.f1.f64);
                Call(ctx, base, level_get_value_for_time, Load32(kCampaignTotalPoints), 0u);
                StoreFloat(out + 72, ctx.f1.f64);
                Store8(out + 80, int32_t(Load32(now + 956)) > 0 ? 1 : 0);
                Store32(out + 84, Load32(now + 960));
                Store8(out + 88, int32_t(Load32(now + 964)) > 0 ? 1 : 0);
            }
            // Everybody plays for the same points: adds them up
            if (Load16(game + 336) == 1)
            {
                for (int32_t i = 1; i < int32_t(Load32(out)); ++i)
                    Store32(out + 4, Load32(out + 4) + Load32(out + 4 + uint32_t(i) * 4));
                Store32(out, 1);
            }
        }
    }

    // Something to look at for those who worked on the display
    if (Load8(kIsTest) != 0)
    {
        constexpr uint32_t kTestTime = 0x82058A0C, kThree = 0x820242D4, kCounter = 0x8319A410;
        constexpr uint8_t kTestName[6] = {5, 4, 0, 6, 7, 3};
        Store8(out + 20, 1);
        Store8(out + 21, 0);
        Store8(out + 22, 0);
        StoreFloat(out + 64, Real(kTestTime));
        Store32(out, 3);
        Store32(out + 4, 123);
        Store32(out + 8, uint32_t(-456));
        Store32(out + 12, 7890000);
        StoreFloat(out + 68, Real(kThree));
        for (uint32_t i = 0; i < 4; ++i)
            for (uint32_t j = 0; j < 6; ++j)
                Store8(out + kFirstName + i * kNameSize + j, kTestName[j]);
        for (uint32_t i = 0; i < 4; ++i)
            if (const uint32_t player = Load32(TlsSlot(ctx, tls::kPlayerMappingGlobals) + (i + 46) * 4); player != kNone)
            {
                Copy(out + kFirstName, TlsElement(ctx, kPlayers, player, kPlayerSize) + 118, kNameSize);
                break;
            }
        // Another number in each of three seconds
        const uint32_t clock = TlsSlot(ctx, kGameTime);
        const int32_t ticksPerSecond = Short(clock + 4), ticks = int32_t(Load32(clock + 12));
        const int32_t second = int32_t(Divide(Remainder(uint32_t(ticks), uint32_t(ticksPerSecond * 3)), uint32_t(ticksPerSecond)));
        if (second >= 0 && second <= 2)
            Store32(out + 76, second == 0 ? 123 : second == 1 ? 234 : 0);
        if (ticks % 70 == 0)
        {
            Store32(kCounter, Load32(kCounter) + 1);
            const int32_t which = int32_t(Load32(kCounter)) % 3;
            const uint32_t list = TlsSlot(ctx, tls::kChudUserData) + 8112;
            if ((which == 0 || which == 1) && True(Call(ctx, base, campaign_scoring_is_allowed)) &&
                True(Call(ctx, base, list_limit_line, Load32(kDisplaySettings), uint32_t(which), frame.Address(0))))
            {
                const uint32_t entry = list + Call(ctx, base, list_of_four_get_place, list) * 36;
                Store32(entry + 4, uint32_t(which));
                Store8(entry, 1);
                Store8(entry + 16, 0);
                Store32(entry + 8, Load32(clock + 12));
                StoreFloat(entry + 24, zero);
                StoreFloat(entry + 20, zero);
            }
        }
    }
    return int32_t(Load32(out)) > 0 ? 1 : 0;
})
