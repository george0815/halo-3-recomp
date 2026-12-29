// Keeping the consoles of a network game together, where a unit looks from and how thick its body is, and what a player does as a short message:
// packing it into as few bits as possible and reading it again.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "cseries/vectors.h"
#include "game/game_state_layout.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/simulation_kinds.h"
#include "types/variables_network.h"

#include <cstdint>

namespace simulation = h3::native::simulation;  // how this console works together with others

H3_GAME_FUNCTION(82080608, system_milliseconds);
H3_GAME_FUNCTION(820980E8, masked_entry_next);
H3_GAME_FUNCTION(820982A8, session_has_other_peers);
H3_GAME_FUNCTION(82098818, game_has_several_coop_players);
H3_GAME_FUNCTION(8209A080, object_get_origin);
H3_GAME_FUNCTION(8209AED0, vector3d_up_perpendicular);
H3_GAME_FUNCTION(8209B308, vector3d_normalize);
H3_GAME_FUNCTION(8209D600, collision_test_vector);
H3_GAME_FUNCTION(820A1970, player_action_clear);
H3_GAME_FUNCTION(820A1B48, object_get_orientation);
H3_GAME_FUNCTION(820A2B80, real_quantize);
H3_GAME_FUNCTION(820A2C28, bitstream_write_aim_target);
H3_GAME_FUNCTION(820A31C8, real_dequantize);
H3_GAME_FUNCTION(820A3258, bitstream_read_aim_target);
H3_GAME_FUNCTION(820A33D8, player_action_is_valid);  // sound_source_valid
H3_GAME_FUNCTION(820A8208, any_player_is_new);  // any_player_has_flag_13
H3_GAME_FUNCTION(820BF368, unit_get_head_position);
H3_GAME_FUNCTION(820FCF30, object_markers_get);
H3_GAME_FUNCTION(8210AB90, biped_get_collision_pill);
H3_GAME_FUNCTION(82221398, bitstream_write_bool);
H3_GAME_FUNCTION(82221480, bitstream_write_bits);
H3_GAME_FUNCTION(82221648, bitstream_read_bool);
H3_GAME_FUNCTION(82221768, bitstream_read_bits);
H3_GAME_FUNCTION(823456F8, held_weapon_move_when_aimed_down);
H3_GAME_FUNCTION(823AF2C0, simulation_queue_add_game_event);
H3_GAME_FUNCTION(823BD860, simulation_get_steps_behind);
H3_GAME_FUNCTION(823BE920, simulation_update_joining_view);
H3_GAME_FUNCTION(823BED30, simulation_view_begin_joining);
H3_GAME_FUNCTION(823BEEB0, simulation_begin_round_for_views);
H3_GAME_FUNCTION(823C9D48, session_find_console_by_machine);
H3_GAME_FUNCTION(823CAC90, bit_vector16_first_set_4524);
H3_GAME_FUNCTION(823CACE0, bit_vector16_next_set_4524);
H3_GAME_FUNCTION(823D59A8, match_watcher_drop_consoles);

namespace
{
    using namespace h3::native::objects::call_helpers;
    using namespace h3::native::vars;
    namespace objects = h3::native::objects;
    namespace tls = h3::native::game::tls;  // the list of each thread: where the parts of the game's state are
    namespace ppc = h3::native::cseries::ppc;
    namespace game_events = h3::native::game_events;
    using h3::native::Call;
    using h3::native::GuestFrame;
    using h3::native::Whole;
    using h3::native::objects::Load16;
    using h3::native::objects::Load32;
    using h3::native::objects::Load8;
    using h3::native::objects::ShiftBit;
    using h3::native::objects::Single;
    using h3::native::objects::TlsSlot;

    using namespace h3::native::cseries::vectors;

    // The game's clock in milliseconds. It can be told to stand still
    uint32_t Now(PPCContext& ctx, uint8_t* base)
    {
        return Load8(kClockIsHeld) != 0 ? Load32(kHeldTime) : Call(ctx, base, system_milliseconds);
    }

    // The largest angles, for packing them
    constexpr uint32_t kPi = 0x82024F00, kMinusPi = 0x82000C20, kTwoPi = 0x820249C8, kMinusOne = 0x82032938;

    // How the numbers of an action are packed: with so many bits between a smallest and a largest value. With a middle, 0 stays exactly 0
    struct Packing
    {
        uint32_t bits;
        bool hasMiddle;
        uint32_t smallest, largest;  // where these values are
    };
    constexpr Packing kYaw = {13, false, kZero, kTwoPi}, kPitch = {12, false, kMinusPi, kPi}, kStick = {5, true, kMinusOne, kOne},
                      kTrigger = {5, false, kZero, kOne};

    void WriteReal(PPCContext& ctx, uint8_t* base, uint32_t stream, const Packing& packing, uint32_t from)
    {
        ctx.f1.f64 = Real(from);
        ctx.f2.f64 = Real(packing.smallest);
        ctx.f3.f64 = Real(packing.largest);
        const uint32_t packed = Call(ctx, base, real_quantize, stream, 0u, 0u, packing.bits, packing.hasMiddle ? 1u : 0u, 0u);
        Call(ctx, base, bitstream_write_bits, stream, packed, packing.bits);
        Store32(stream + 48, Load32(stream + 48) + packing.bits);  // how many bits were for real numbers
    }
    void ReadReal(PPCContext& ctx, uint8_t* base, uint32_t stream, const Packing& packing, uint32_t to)
    {
        const uint32_t packed = Call(ctx, base, bitstream_read_bits, stream, packing.bits);
        ctx.f1.f64 = Real(packing.smallest);
        ctx.f2.f64 = Real(packing.largest);
        Call(ctx, base, real_dequantize, packed, 0u, 0u, packing.bits, packing.hasMiddle ? 1u : 0u);
        StoreFloat(to, ctx.f1.f64);
    }

    // What a player does in one tick {+0 1 if there is a hint, +4 the hint, +8 buttons, +12 yaw, +16 pitch, +20 and +24 left stick, +28 (bool) with
    // the two values +32 and +36, +40 zoom, +44 and +48 triggers, +52 more buttons, +54, +56, +57, +58 and +60 the chosen weapons and grenades, +64
    // kind of the thing it wants to use, +66 a part of that, +68 which one, +72 at which it aims, +76 its weapons, +112 (bool) ..}
    // Which part of a thing is told depends on the kind
    enum class PartOfThing { None, Small, Large };
    PartOfThing PartOf(uint32_t kind)
    {
        switch (kind)
        {
        case 1:
        case 9:
            return PartOfThing::Small;
        case 4:
        case 5:
        case 8:
            return PartOfThing::Large;
        default:
            return PartOfThing::None;
        }
    }
}

// The host of a network game looks after the other consoles: those that are ready, those for which the game waits, and those that it gives up. It
// also chooses how many steps of the game may be open at once: fewer when somebody is far behind.
//   In:  r3 the network game {session, .., +8 state, .., +20 own number, +24 stage: 3 waits, 4 plays, +28 who is ready (or when it began to wait),
//        .., +68 how long it has waited, +72 how many open steps, +76 and +80 how far that choice is and since when, .., +88 its consoles}
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82097990, network_game_host_update, {
    enum : uint32_t { kIsGone = 5 };  // a console's state
    enum : uint32_t { kWaits = 3, kPlays = 4 };  // stages
    enum : uint32_t { kNormal = 0, kSomebodyIsLate = 1, kCatchesUp = 2, kIsBack = 3 };  // choosing the number of open steps
    constexpr uint32_t kGivesUp = 1, kHasNoAnswer = 5;                                  // why a console is taken out
    constexpr uint32_t kMostOpen = 128, kNormalOpen = 32, kFewOpen = 8, kLate = 8, kSecond = 1000;
    constexpr uint32_t kConsoleCount = 16, kAlmostNoShare = 0x8273A1C4;
    const uint32_t game = ctx.r3.u32;
    GuestFrame frame(ctx, base, 160);
    const uint32_t consoleAt = frame.Address(0), search = frame.Address(8);
    ppc::FlushModeOff flushModeOff(ctx);
    const auto IsActive = [&] { return Load32(game + 8) >= 3 && Load32(game + 8) <= 6; };
    const auto SetOpenSteps = [&](uint32_t count) { Store32(game + 72, count); };
    if (Load32(game + 8) == 1 || Load32(game + 8) == 2)
    {
        SetOpenSteps(kMostOpen);
        return ctx.r3.u32;
    }

    // Which consoles are ready: this one is
    uint32_t ready = ShiftBit(Load32(game + 20));
    bool someBegin = false;
    Store32(search + 4, 0);
    Store32(search, 20);  // only certain kinds of them, one bit each
    while (True(Call(ctx, base, masked_entry_next, game, search, consoleAt)))
    {
        const uint32_t console = Load32(consoleAt);
        if (Load32(console + 44) != 0)
            continue;
        if (Load8(console + 124) != 0)
            ready |= ShiftBit(Load32(console + 32));
        else if (Load32(console + 48) != kIsGone)
        {
            if (Load32(console + 64) != 0 && Load8(console + 121) != 0)
                Call(ctx, base, simulation_update_joining_view, game, console);
            else
            {
                Call(ctx, base, simulation_view_begin_joining, game, console);
                someBegin = true;
            }
        }
    }

    const uint32_t session = Load32(game);
    if (True(Call(ctx, base, session_has_other_peers, session)) && !IsActive())
    {
        const uint32_t wanted = Load32(session + 28), missing = Load32(game + 28) & ~ready & wanted;
        bool tooManyMissing = false;
        if (missing != 0)
        {
            // Takes those out that have a player with a certain bit
            uint32_t withoutAnswer = 0;
            for (uint32_t i = 0; i < kConsoleCount; ++i)
            {
                const uint32_t bit = 1u << i, now = Load32(game);
                if ((missing & bit) == 0)
                    continue;
                uint32_t bits = 0;
                if ((Load32(now + 28) & bit) != 0)
                {
                    const uint32_t which = Call(ctx, base, session_find_console_by_machine, Load32(now + 12) + 32, now + 36 + i * 6);
                    if (which != kNone)
                    {
                        const uint32_t members = Load32(now + 12) + 32;
                        uint32_t player = Call(ctx, base, bit_vector16_first_set_4524, members);
                        while (player != kNone)
                        {
                            const uint32_t entry = members + player * 312;
                            if (Load32(entry + 0x11BC) == which)
                                bits |= Load32(entry + 0x1234);
                            player = Call(ctx, base, bit_vector16_next_set_4524, members, player);
                        }
                    }
                }
                if ((bits & 0x40) != 0)
                    withoutAnswer |= bit;
            }
            if (withoutAnswer != 0)
                Call(ctx, base, match_watcher_drop_consoles, Load32(game), withoutAnswer, kHasNoAnswer);

            // Is the share of those that are missing too large?
            uint32_t wantedCount = 0, missingCount = 0;
            for (uint32_t i = 0; i < kConsoleCount; ++i)
            {
                wantedCount += wanted >> i & 1;
                missingCount += missing >> i & 1;
            }
            const double share = Single(Single(double(missingCount)) / Single(double(wantedCount)));
            tooManyMissing = Single(share - Real(kStartMostMissing)) > Real(kAlmostNoShare);
        }
        const uint32_t stage = Load32(game + 24);
        if (tooManyMissing)
        {
            int32_t waited = int32_t(Load32(game + 68));
            if (stage == kWaits)
            {
                const uint32_t since = Load32(game + 28);
                waited = int32_t(Now(ctx, base) - since + uint32_t(waited));
            }
            if (waited >= int32_t(Load32(kStartLongestWait)))
                Call(ctx, base, match_watcher_drop_consoles, Load32(game), missing, kGivesUp);
            else
                Call(ctx, base, simulation_begin_round_for_views, game);
        }
        else if (stage == kPlays)
            Store32(game + 28, (Load32(game + 28) | ready) & wanted);
    }

    // In a campaign played together, somebody new has come and everybody plays: from now on that player isn't new any more
    if (const uint32_t state = Load32(game + 8); (state == 3 || state == 4) && !someBegin && Load32(game + 24) == kPlays &&
                                                 True(Call(ctx, base, game_has_several_coop_players))
                                                     && Load8(TlsSlot(ctx, kGame) + 20) != simulation::kClient &&
                                                 True(Call(ctx, base, any_player_is_new)))
        Call(ctx, base, simulation_queue_add_game_event, game_events::kNobodyIsNew);

    if (!IsActive())
    {
        SetOpenSteps(kMostOpen);
        return ctx.r3.u32;
    }
    // How many steps is the slowest console behind?
    const int32_t behind = int32_t(Call(ctx, base, simulation_get_steps_behind, game));
    const uint32_t choiceAt = game + 76, sinceAt = game + 80;
    uint32_t result = uint32_t(behind);
    switch (Load32(choiceAt))
    {
    case kNormal:
        if (behind > int32_t(kLate))
        {
            Store32(choiceAt, kSomebodyIsLate);
            result = Now(ctx, base);
            Store32(sinceAt, result);
        }
        SetOpenSteps(kNormalOpen);
        return result;
    case kSomebodyIsLate:
    {
        if (behind <= int32_t(kLate))
        {
            Store32(choiceAt, kNormal);
            Store32(sinceAt, kNone);
            SetOpenSteps(kNormalOpen);
            return result;
        }
        const uint32_t since = Load32(sinceAt);
        result = Now(ctx, base);
        if (int32_t(result - since) <= int32_t(kSecond))
        {
            SetOpenSteps(kNormalOpen);
            return result;
        }
        // For longer than a second: no new steps until the slowest one has caught up
        Store32(choiceAt, kCatchesUp);
        result = Now(ctx, base);
        Store32(sinceAt, result);
        SetOpenSteps(uint32_t(behind));
        return result;
    }
    case kCatchesUp:
        if (behind != 0)
        {
            SetOpenSteps(0);
            return result;
        }
        Store32(choiceAt, kIsBack);
        Store32(sinceAt, kNone);
        SetOpenSteps(kFewOpen);
        return result;
    case kIsBack:
        // Goes on with few open steps for a second
        if (behind >= int32_t(kFewOpen))
            Store32(sinceAt, kNone);
        else if (const uint32_t since = Load32(sinceAt); since == kNone)
        {
            result = Now(ctx, base);
            Store32(sinceAt, result);
        }
        else
        {
            result = Now(ctx, base);
            if (int32_t(result - since) >= int32_t(kSecond))
            {
                Store32(choiceAt, kNormal);
                Store32(sinceAt, kNone);
            }
        }
        SetOpenSteps(kFewOpen);
        return result;
    default:
        SetOpenSteps(kMostOpen);
        return result;
    }
})

// Gives where one of an object's markers (named places on its model) is, or where the object itself is when it doesn't have that one.
//   In:  r3 object, or -1; r4 which of the markers in the model's tag, or -1; r5 where to put the place
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82099F30, object_get_marker_position, {
    constexpr uint32_t kMarkerSize = 32, kMostMarkers = 2, kPosition = 96;
    const uint32_t object = ctx.r3.u32, marker = ctx.r4.u32, out = ctx.r5.u32;
    GuestFrame frame(ctx, base, 256);
    const uint32_t found = frame.Address(0);  // 112 bytes each {.., +96 where it is, ..}
    Copy(out, kZeroVector, 12);
    // A marker without an object is nowhere
    if (marker != kNone && object == kNone)
        return ctx.r3.u32;
    if (marker != kNone)
    {
        const uint32_t model = Load32(TagData(Load32(Data(ctx, object))) + 64);
        if (model != kNone)
        {
            // The model tells its name, and by that it is found
            const uint32_t name = Load32(Load32(TagData(model) + 152) + marker * kMarkerSize);
            if (int16_t(Call(ctx, base, object_markers_get, object, name, found, kMostMarkers, 0u)) > 0)
            {
                Copy(out, found + kPosition, 12);
                return ctx.r3.u32;
            }
        }
    }
    if (object != kNone)
        Call(ctx, base, object_get_origin, object, out);
    return ctx.r3.u32;
})

// Works out from where a unit looks: above its place, by its height standing or crouching (or at its head). If something is between that point and
// the one where its weapon is held, the camera goes in front of that.
//   In:  r3 unit; r4 how: 0 as it stands now, 1 standing, 2 crouching, 3 with a given offset, 4 standing and 5 crouching at its head; r5 (bool) look
//        for walls; r6 where the unit is, for all but 0; r7 which way is up, or 0: as the unit has it; r8 forward and r9 the offset, for 3
//        r10 where to put the point
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8209A938, unit_get_camera_position, {
    enum : int32_t { kNow = 0, kStanding = 1, kCrouching = 2, kOffset = 3, kStandingHead = 4, kCrouchingHead = 5 };
    constexpr uint32_t kStandingHeight = 824, kCrouchingHeight = 828;  // in the tag
    constexpr uint32_t kCrouch = 880, kScale = 144;                    // in the unit: how far it crouches, 0 to 1; its size
    constexpr uint32_t kTraceBits = 0x82F03B7C, kMinusQuarter = 0x820009E0, kNotAllTheWay = 0x820265BC, kSmallStep = 0x82022838;
    const uint32_t unit = ctx.r3.u32, place = ctx.r6.u32, forward = ctx.r8.u32, offset = ctx.r9.u32, out = ctx.r10.u32;
    const int32_t how = ctx.r4.s16;
    const bool looksForWalls = True(ctx.r5.u32);
    GuestFrame frame(ctx, base, 352);
    ppc::FlushModeOff flushModeOff(ctx);
    const uint32_t data = Data(ctx, unit), tag = TagData(Load32(data));
    const double zero = Real(kZero), one = Real(kOne);

    // Some ways of moving (on walls and ceilings) have their own direction for up
    uint32_t up = ctx.r7.u32;
    if (up == 0)
        if (const uint32_t movement = Load32(data + uint32_t(Short(data + 358))); movement == 7 || movement == 8)
            up = data + 108;
    if (how == kNow)
        Call(ctx, base, object_get_origin, unit, out);
    else
        Copy(out, place, 12);

    double crouch = zero;
    if (how == kCrouching || how == kCrouchingHead)
        crouch = one;
    else if (how == kNow)
    {
        const uint32_t now = Data(ctx, unit);
        const bool isHeldUp = Load8(now + 1218) == 6 && (Load32(now + 1224) >> 4 & 1) != 0;
        crouch = isHeldUp ? zero : Real(data + kCrouch);
    }

    // How high is it above the unit's place?
    double height = 0;
    const uint32_t head = frame.Address(32);
    if (how == kOffset)
    {
        const double ahead = Real(offset), side = Real(offset + 4);
        for (uint32_t axis = 0; axis < 12; axis += 4)
            StoreFloat(out + axis, Single(Real(forward + axis) * ahead + Real(out + axis)));
        const double z = Single(side * zero + Real(out + 8));
        const double x = Single(side * -Real(forward + 4) + Real(out));
        StoreFloat(out + 4, Single(side * Real(forward) + Real(out + 4)));
        StoreFloat(out, x);
        StoreFloat(out + 8, z);
        StoreFloat(out + 8, Single(Real(offset + 8) + z));
    }
    else
    {
        if (uint32_t(how) > uint32_t(kOffset) && True(Call(ctx, base, unit_get_head_position, unit, head)))
        {
            const uint32_t origin = frame.Address(16), unitUp = frame.Address(0);
            Call(ctx, base, object_get_origin, unit, origin);
            Call(ctx, base, object_get_orientation, unit, frame.Address(192), unitUp);
            const double whole = Single(Real(tag + kStandingHeight) - Real(tag + kCrouchingHeight));
            const double toStanding = Single(whole * Single(Real(data + kCrouch) - crouch));
            const double x = Single(Real(head) - Real(origin)), y = Single(Real(head + 4) - Real(origin + 4)),
                         z = Single(Real(head + 8) - Real(origin + 8));
            const double headHeight = Single(x * Real(unitUp) + Single(Real(unitUp + 8) * z + Single(Real(unitUp + 4) * y)));
            height = Single(toStanding * Real(data + kScale) + headHeight);
        }
        else
            height = Single(Single(Single(one - crouch) * Real(tag + kStandingHeight) + Single(Real(tag + kCrouchingHeight) * crouch)) *
                            Real(data + kScale));
        if (height != zero)
        {
            if (up != 0)
                for (uint32_t axis = 0; axis < 12; axis += 4)
                    StoreFloat(out + axis, Single(Real(up + axis) * height + Real(out + axis)));
            else
                StoreFloat(out + 8, Single(height + Real(out + 8)));
        }
    }
    // That is all, if walls don't matter
    if (!looksForWalls)
        return ctx.r3.u32;

    // Where would it be when the weapon is held to aim? For that it needs the direction in which the unit looks, and what is up for that
    const uint32_t held = frame.Address(0), looks = frame.Address(16), lookUp = frame.Address(32), hit = frame.Address(96);
    Store16(hit + 32, 0xFFFF);
    Copy(held, out, 12);
    Copy(looks, data + 424, 12);
    bool hasUp = false;
    if (up != 0)
    {
        const Vector f = ReadVector(looks), u = ReadVector(up);
        const Vector side = {Single(u.y * f.z - Single(u.z * f.y)), Single(u.z * f.x - Single(u.x * f.z)), Single(u.x * f.y - Single(u.y * f.x))};
        const double sideZX = Single(side.z * f.x), sideYZ = Single(side.y * f.z);
        StoreFloat(lookUp + 8, Single(side.y * f.x - Single(f.y * side.x)));
        StoreFloat(lookUp + 4, Single(f.z * side.x - sideZX));
        StoreFloat(lookUp, Single(side.z * f.y - sideYZ));
        Call(ctx, base, vector3d_normalize, lookUp);
        hasUp = ctx.f1.f64 != zero;
    }
    if (!hasUp)
        Call(ctx, base, vector3d_up_perpendicular, looks, lookUp);
    Call(ctx, base, held_weapon_move_when_aimed_down, unit, held, looks, lookUp);
    const Vector heldAt = ReadVector(held), from = ReadVector(out);
    const uint32_t way = frame.Address(48), start = frame.Address(64), back = frame.Address(80);
    // From the eyes to where the weapon is held
    WriteVector(way, {Single(heldAt.x - from.x), Single(heldAt.y - from.y), Single(heldAt.z - from.z)});
    Call(ctx, base, vector3d_normalize, way);
    if (!(ctx.f1.f64 > zero))
        return ctx.r3.u32;

    // Looks along the line between both points, from a little behind the first one, but not from behind a wall
    const auto FindWall = [&](uint32_t origin, uint32_t line) {
        return True(Call(ctx, base, collision_test_vector, h3::native::Whole{Load64(kTraceBits)}, 0u, origin, line, kNone, kNone, kNone,
            hit));
    };
    for (uint32_t axis = 0; axis < 12; axis += 4)
        StoreFloat(back + axis, Single(Real(way + axis) * Real(kMinusQuarter)));
    if (FindWall(out, back))
    {
        const double part = Single(Real(hit + 4) * Real(kNotAllTheWay));
        for (uint32_t axis = 0; axis < 12; axis += 4)
            StoreFloat(start + axis, Single(Real(back + axis) * part + Real(out + axis)));
    }
    else
        Copy(start, hit + 8, 12);
    if (FindWall(start, way))
    {
        const Vector wall = ReadVector(hit + 8), first = ReadVector(start), line = ReadVector(way);
        const auto Along = [&](const Vector& to) {
            return Single(Single(to.x - first.x) * line.x + Single(Single(to.z - first.z) * line.z + Single(Single(to.y - first.y) * line.y)));
        };
        const double step = Real(kSmallStep);
        if (Along(wall) < Single(Along(heldAt) + step))
        {
            WriteVector(out, {Single(-(line.x * step - wall.x)), Single(-(line.y * step - wall.y)), Single(-(line.z * step - wall.z))});
            return ctx.r3.u32;
        }
    }
    // No wall in the way
    Copy(out, held, 12);
    return ctx.r3.u32;
})

// Gives the simple shape that stands for a creature's body when things run into it: a line with a thickness (a pill). It lies between two bones of
// the creature if its tag names them, and stands upright otherwise.
//   In:  r3 creature; r4 where to put the first end; r5 where to put the way to the other end; r6 where to put the thickness
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8209D3C8, creature_get_body_shape, {
    constexpr uint32_t kFirstBone = 884, kSecondBone = 886, kBits = 908, kThickness = 860;  // in the tag
    constexpr uint32_t kIsRound = 2, kBones = 316, kBoneSize = 52, kPosition = 40;
    const uint32_t creature = ctx.r3.u32, start = ctx.r4.u32, way = ctx.r5.u32, thicknessOut = ctx.r6.u32;
    GuestFrame frame(ctx, base, 48);
    ppc::FlushModeOff flushModeOff(ctx);
    const uint32_t data = Data(ctx, creature), tag = TagData(Load32(data));
    const int32_t first = Short(tag + kFirstBone), second = Short(tag + kSecondBone);
    if (first == -1 || second == -1)
    {
        // From the creature's pill along z: its start moves up by half the height, and so long is the way
        const uint32_t height = frame.Address(0);
        Call(ctx, base, biped_get_collision_pill, creature, start, height, frame.Address(4));
        const double half = Single(Real(height) * Real(kHalf)), none = Single(half * Real(kZero));
        StoreFloat(start + 8, Single(Real(start + 8) + half));
        StoreFloat(way + 8, half);
        StoreFloat(way, none);
        StoreFloat(way + 4, none);
    }
    else
    {
        const uint32_t bones = data + uint32_t(Short(data + kBones)) + kPosition;
        const uint32_t a = bones + uint32_t(first) * kBoneSize, b = bones + uint32_t(second) * kBoneSize;
        if ((Load32(tag + kBits) & kIsRound) != 0)
        {
            // A ball in the middle between both
            for (uint32_t axis = 0; axis < 12; axis += 4)
                StoreFloat(start + axis, Single(Single(Real(b + axis) + Real(a + axis)) * Real(kHalf)));
            Copy(way, kZeroVector, 12);
        }
        else
        {
            Copy(start, a, 12);
            for (uint32_t axis = 0; axis < 12; axis += 4)
                StoreFloat(way + axis, Single(Real(b + axis) - Real(a + axis)));
        }
    }
    StoreFloat(thicknessOut, Real(tag + kThickness));
    return ctx.r3.u32;
})

// Finds what is kept for one player of another console.
//   In:  r3 a list {.., +148 for 16 players 160 bytes each {-1 if there is none, +4 player, ..}}; r4 the console's address in the network, 6 bytes;
//        r5 which controller of that console
//   Out: r3 = the entry, or 0
// (name unconfirmed)
H3_REPLACE_INT(820A24C8, player_record_find_by_console, {
    constexpr uint32_t kAddressSize = 6;  // slot: {.., +8 which ones there are, one bit each, +12 their addresses}
    constexpr uint32_t kPlayerSize = 880, kRecords = 148, kRecordSize = 160, kRecordCount = 16;
    const uint32_t records = ctx.r3.u32 + kRecords, controller = ctx.r5.u32;
    const auto AddressAt = [](uint32_t at) { return Load64(at) >> 16; };  // the upper 6 of 8 bytes
    const uint64_t wanted = AddressAt(ctx.r4.u32);

    const uint32_t consoles = TlsSlot(ctx, tls::kPlayersGlobals);
    uint32_t console = 0;
    for (int32_t there = int32_t(Load32(consoles + 8));; there >>= 1, ++console)
    {
        if (there == 0)
            return 0;
        if ((there & 1) != 0 && AddressAt(consoles + 12 + console * kAddressSize) == wanted)
            break;
    }
    for (uint32_t i = 0; i < kRecordCount; ++i)
    {
        const uint32_t record = records + i * kRecordSize;
        if (Load32(record) == kNone)
            continue;
        const uint32_t player = TlsElement(ctx, h3::native::objects::call_helpers::kPlayers, Load32(record + 4), kPlayerSize);
        if (Short(player + 26) == int32_t(console) && uint32_t(Short(player + 28)) == controller)
            return record;
    }
    return 0;
})

// Packs what a player does in one tick into as few bits as possible, for films and for other consoles. See the list above.
//   In:  r3 the stream of bits {.., +48 how many bits were for real numbers}; r4 what the player does
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(820A2810, player_action_write, {
    const uint32_t stream = ctx.r3.u32, action = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    const auto Write = [&](uint32_t value, uint32_t bits) { Call(ctx, base, bitstream_write_bits, stream, value, bits); };
    const auto WriteSwitch = [&](uint32_t value) { Call(ctx, base, bitstream_write_bool, stream, value); };
    const auto Pack = [&](const Packing& packing, uint32_t at) { WriteReal(ctx, base, stream, packing, action + at); };
    Write(Load32(action), 1);
    if (Load32(action) == 1)
        Write(Load8(action + 4), 4);
    Write(Load32(action + 8), 32);
    Write(Load16(action + 52), 14);
    Pack(kYaw, 12);
    Pack(kPitch, 16);
    Pack(kStick, 20);
    Pack(kStick, 24);
    WriteSwitch(Load8(action + 28));
    // A second pair, only sent if there is one
    if (Load8(action + 28) != 0)
    {
        Pack(kStick, 32);
        Pack(kStick, 36);
    }
    Write(Load16(action + 40), 2);
    Pack(kTrigger, 44);
    Pack(kTrigger, 48);

    // Here -1 means none. With one more it can be written
    Write(uint32_t(Short(action + 54) + 1), 5);
    Write(uint32_t(int8_t(Load8(action + 56)) + 1), 3);
    Write(uint32_t(int8_t(Load8(action + 57)) + 1), 3);
    Write(uint32_t(Short(action + 58) + 1), 3);
    Write(uint32_t(Short(action + 60) + 1), 2);
    Write(Load16(action + 64), 4);
    if (Load16(action + 64) != 0)
    {
        Write(Load32(action + 68), 32);
        const PartOfThing part = PartOf(Load16(action + 64));
        if (part == PartOfThing::Large)
            Write(uint32_t(Short(action + 66)), 6);
        else if (part == PartOfThing::Small)
            Write(Load8(action + 66), 4);
    }
    // Mostly there is none, so one bit has to say that
    WriteSwitch(Load32(action + 72) != kNone ? 1 : 0);
    if (Load32(action + 72) != kNone)
        Write(Load32(action + 72), 32);
    // What they aim at, which helps the weapon
    Call(ctx, base, bitstream_write_aim_target, stream, action + 76);
    WriteSwitch(Load8(action + 112));
    return ctx.r3.u32;
})

// Reads what a player does in one tick, as player_action_write (820A2810) packed it.
//   In:  r3 the stream of bits; r4 where to put it
//   Out: r3 (bool) all values are possible ones
// (name unconfirmed)
H3_REPLACE_INT(820A2EB0, player_action_read, {
    const uint32_t stream = ctx.r3.u32, action = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    const auto Read = [&](uint32_t bits) { return Call(ctx, base, bitstream_read_bits, stream, bits); };
    const auto ReadSwitch = [&] { return Call(ctx, base, bitstream_read_bool, stream); };
    const auto Unpack = [&](const Packing& packing, uint32_t at) { ReadReal(ctx, base, stream, packing, action + at); };
    Call(ctx, base, player_action_clear, action);
    // In the same order as it was written
    Store32(action, Read(1));
    if (Load32(action) == 1)
        Store8(action + 4, Read(4));
    Store32(action + 8, Read(32));
    Store16(action + 52, Read(14));
    Unpack(kYaw, 12);
    Unpack(kPitch, 16);
    Unpack(kStick, 20);
    Unpack(kStick, 24);
    Store8(action + 28, ReadSwitch());
    if (Load8(action + 28) != 0)
    {
        Unpack(kStick, 32);
        Unpack(kStick, 36);
    }
    Store16(action + 40, Read(2));
    Unpack(kTrigger, 44);
    Unpack(kTrigger, 48);

    // Here -1 means none. It was written as one more
    Store16(action + 54, Read(5) - 1);
    Store8(action + 56, Read(3) - 1);
    Store8(action + 57, Read(3) - 1);
    Store16(action + 58, Read(3) - 1);
    Store16(action + 60, Read(2) - 1);
    Store16(action + 64, Read(4));
    // Is there a possible action, such as taking a weapon? Then the object and which part of it
    if (Load16(action + 64) != 0)
    {
        Store32(action + 68, Read(32));
        const PartOfThing part = PartOf(Load16(action + 64));
        if (part == PartOfThing::Large)
            Store16(action + 66, Read(6));
        else if (part == PartOfThing::Small)
            Store8(action + 66, Read(4));
    }
    else
        Store32(action + 68, kNone);
    Store32(action + 72, True(ReadSwitch()) ? Read(32) : kNone);
    Call(ctx, base, bitstream_read_aim_target, stream, action + 76);
    Store8(action + 112, ReadSwitch());
    // Another console or a damaged film can say anything, so all is checked
    return True(Call(ctx, base, player_action_is_valid, action)) ? 1 : 0;
})
