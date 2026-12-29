// How much each event and each shared thing matters to another console, writing changed values into a packet as long as there is room,
// and setting up what draws the picture for a map.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "game/game_state_layout.h"
#include "game/network_clock.h"
#include "game/state_pieces.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/variables_drawing.h"
#include "types/variables_levels.h"
#include "types/variables_network.h"
#include "types/variables_program.h"

#include <bit>
#include <cmath>
#include <cstdint>

H3_GAME_FUNCTION(82080618, game_in_progress);
H3_GAME_FUNCTION(820817B0, memory_copy_fast);
H3_GAME_FUNCTION(8209A080, object_get_origin);
H3_GAME_FUNCTION(820A15C0, multiplayer_object_get_owner_player);
H3_GAME_FUNCTION(820A24C8, player_record_find_by_console);
H3_GAME_FUNCTION(820AC748, object_try_and_get_and_verify_type);
H3_GAME_FUNCTION(820AC7C0, datum_try_and_get);
H3_GAME_FUNCTION(8214C8A8, render_target_choose);
H3_GAME_FUNCTION(8214CE18, device_set_color_write_mask_0);
H3_GAME_FUNCTION(82167BE0, device_set_texture_clamp);
H3_GAME_FUNCTION(82167CC8, texture_set_edge_mode);
H3_GAME_FUNCTION(82168258, rasterizer_set_depth_mode);
H3_GAME_FUNCTION(82168B98, device_set_blend_enable);
H3_GAME_FUNCTION(8216D528, stencil_choose_way);
H3_GAME_FUNCTION(82180618, shader_constants_reset_fog);
H3_GAME_FUNCTION(8218A1E8, default_picture_make);
H3_GAME_FUNCTION(821D6BB0, shared_buffer_clear_part);
H3_GAME_FUNCTION(821EC160, data_make);
H3_GAME_FUNCTION(82221398, bitstream_write_bool);
H3_GAME_FUNCTION(823AF138, simulation_entity_get_object);
H3_GAME_FUNCTION(823D3598, number_between_by_position);
H3_GAME_FUNCTION(823EE730, message_types_add_current);
H3_GAME_FUNCTION(8240E770, shared_thing_get_worth_near_players);
H3_GAME_FUNCTION(824461B0, web_request_begin);
H3_GAME_FUNCTION(82446288, async_request_begin_upload);
H3_GAME_FUNCTION(82446628, shared_thing_is_vehicle_of_kind_15);
H3_GAME_FUNCTION(82447330, rasterizer_reset);
H3_GAME_FUNCTION(82447A68, device_finish_drawing);
H3_GAME_FUNCTION(82447AC0, game_state_part_make_drawing);
H3_GAME_FUNCTION(82447B98, hue_saturation_memory_make);
H3_GAME_FUNCTION(82447FE0, rasterizer_device_create);
H3_GAME_FUNCTION(8244F870, targets_find_overlaps);
H3_GAME_FUNCTION(8244FA48, render_target_create);
H3_GAME_FUNCTION(82450090, render_target_release_all);
H3_GAME_FUNCTION(824512C8, loading_picture_initialize);
H3_GAME_FUNCTION(82454350, lens_curves_initialize);
H3_GAME_FUNCTION(82454CB8, letters_dispose);
H3_GAME_FUNCTION(82458F50, simple_shaders_make);
H3_GAME_FUNCTION(8245A4D8, corner_descriptions_make);
H3_GAME_FUNCTION(824606A8, particle_layout_make);
H3_GAME_FUNCTION(82460BD8, vertex_layout_make);
H3_GAME_FUNCTION(82462718, contrail_layout_make);
H3_GAME_FUNCTION(824641B8, light_volume_layout_make);
H3_GAME_FUNCTION(824656F0, beam_layout_make);
H3_GAME_FUNCTION(824677E0, circle_corners_make);
H3_GAME_FUNCTION(824678E0, rasterizer_memory_make);
H3_GAME_FUNCTION(82467D98, texture_views_reset);
H3_GAME_FUNCTION(82468158, visibility_tests_make);
H3_GAME_FUNCTION(8258E5C0, memory_fill);  // memset
H3_GAME_FUNCTION(825A31F0, D3D_SetShaderConstantB);
H3_GAME_FUNCTION(825A3DF0, D3DDevice_BlockUntilIdle);
H3_GAME_FUNCTION(825A7618, D3DResource_Release);
H3_GAME_FUNCTION(825A89F8, D3DQuery_Release);

namespace
{
    using namespace h3::native::objects::call_helpers;
    using namespace h3::native::game::state_pieces;
    using namespace h3::native::vars;
    namespace objects = h3::native::objects;
    namespace tls = h3::native::game::tls;  // the list of each thread: where the parts of the game's state are
    namespace ppc = h3::native::cseries::ppc;
    using h3::native::game::Now;
    using h3::native::Call;
    using h3::native::CallIndirect;
    using h3::native::GuestFrame;
    using objects::Load16;
    using objects::Load32;
    using objects::Load8;
    using objects::ShiftBit;
    using objects::Single;
    using objects::TlsSlot;

    // Where the addresses of some of the game's tables are in the thread's list

    // Places in the game's memory
    constexpr uint32_t kLittleMore = 0x82022838;  // 0.05
    constexpr uint32_t kNotKnown = 0x82032938;  // -1.0
    constexpr uint32_t kLittleLess = 0x82035544;  // 0.02
    constexpr uint32_t kUsualHue = 0x8273A194;  // the usual values for colors, 5 fractions
    // for each kind of event: a fixed worth, two distances, the least and the most, 20 bytes each
    constexpr uint32_t kEventDistance = 0x82808C24;
    constexpr uint32_t kEventLeast = 0x82808C28;
    constexpr uint32_t kEventMost = 0x82808C2C;
    constexpr uint32_t kVehicleMakingWorth = 0x82809468;  // the same for a special kind
    constexpr uint32_t kVehicleChangingWorth = 0x82809478;
    constexpr uint32_t kStateList = 0x8283BECC;  // 512 bytes
    constexpr uint32_t kStateIndex = 0x8283C0CC;  // 512 bytes
    constexpr uint32_t kRequestFailures = 0x8319A494;
}

// A request for a file has ended: notes the result, tells the one who has asked, and does it once more if it has failed.
//   In:  r3 request: +0 its functions, +4 flags, +6 options, +10 what is being done (1 or 2), +12 what was done, +14 the result, +16 how
//          many bytes, +24 where
//        r4 status: the result: 1 good
// (name unconfirmed)
H3_REPLACE_INT(82446308, async_request_note_end, {
    const uint32_t request = ctx.r3.u32, status = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 32);
    enum Action : uint32_t { kDownload = 1, kUpload = 2 };
    enum Flag : uint32_t { kIsDone = 2, kIsBrokenOff = 4, kMayGoOn = 8 };
    // It isn't under way any more: note how it ended, and what it was
    const uint32_t action = Load16(request + 10), flags = Load16(request + 4);
    Store16(request + 10, 0);
    Store16(request + 14, status);
    Store32(request + 32, kNone);
    Store16(request + 12, action);
    // Begins again where it stopped
    const auto BeginAgain = [&](uint32_t what, uint32_t otherwise) -> uint32_t
    {
        const uint32_t size = Load32(request + 16), options = Load16(request + 6);
        const h3::native::Whole position{Load64(request + 24)};
        if (what == kDownload)
            return Call(ctx, base, web_request_begin, request, size, position, options);
        return what == kUpload ? Call(ctx, base, async_request_begin_upload, request, size, position, options) : otherwise;
    };
    uint32_t answer = request;
    bool isGood = status == 1;
    if (isGood && action == kUpload)
        Store16(request + 4, flags & ~0x14u);
    else if (isGood && action == kDownload)
        Store16(request + 4, (flags & ~0x1Eu) | kIsDone);
    else if (action == kDownload && status == 6)
        Store16(request + 4, flags | kIsBrokenOff);
    else if (status == 7 && (Load16(request + 6) & 1) == 0)
        answer = BeginAgain(action, request);

    // Tell the one who has asked. An upload and a download each have their own function to call
    if (const uint32_t functions = Load32(request); functions != 0)
    {
        const uint32_t last = Load16(request + 12), flagsNow = Load16(request + 4);
        const uint32_t tell = last == kUpload ? Load32(functions + 20) : last == kDownload ? Load32(functions + 24) : 0;
        if (tell != 0)
        {
            answer = CallIndirect(ctx, base, tell, request);
            if (!True(answer))
            {
                Store16(request + 4, (flagsNow & kIsBrokenOff) | flags);
                isGood = false;
            }
        }
    }
    if (isGood || (Load16(request + 6) & 2) != 0)
        return answer;

    // It has failed. The request can have a function of its own for errors: when it says 1, the matter is settled
    uint32_t isSettled = 0;
    if (const uint32_t functions = Load32(request); functions != 0 && Load32(functions + 16) != 0)
    {
        isSettled = CallIndirect(ctx, base, Load32(functions + 16), request);
        const uint32_t flagsNow = Load16(request + 4), marks = kIsDone | kMayGoOn;
        Store16(request + 4, True(isSettled) ? flagsNow | marks : flagsNow & ~marks);
    }
    if (True(isSettled))
        return isSettled;
    // Otherwise once more, and count the failure
    Store32(kRequestFailures, Load32(kRequestFailures) + 1);
    return BeginAgain(Load16(request + 12), isSettled);
})

// Tells how much an event matters to a console: a fixed worth, or more the nearer it is to one of its players.
//   In:  r3 kind: the functions of its kind
//        r4 event: +4 which kind, +24 its bytes
// (name unconfirmed)
H3_REPLACE_DOUBLE(82446548, event_get_worth, {
    const uint32_t kind = ctx.r3.u32, event = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 48);
    const uint32_t kindNumber = Load32(event + 4);
    // 20 bytes for each kind of event: {a fixed worth, or 0, .., what the distance means, the least and the most}
    const uint32_t kindOffset = kindNumber * 20;
    const double fixed = Real(kEventWorth + kindOffset);
    const double zero = Real(kZero);
    double worth = fixed;
    // No fixed one: by the distance
    if (!(fixed > zero))
    {
        const double most = Real(kEventMost + kindOffset);
        const double least = Real(kEventLeast + kindOffset);
        double nearness = zero;
        const double range = Single(most - least);
        if (range > zero)
        {
            ctx.f1.f64 = Real(kEventDistance + kindOffset);
            CallMethod(ctx, base, kind, 28);
            nearness = ctx.f1.f64;
        }
        worth = Single(nearness * range + Real(kEventLeast + kindOffset));
    }
    // One kind matters a little less, if its first byte is set
    if (Load32(event + 4) != 14)
        return worth;
    if (Load8(Load32(event + 24)) == 0)
        return worth;
    const double less = Real(kLittleLess);
    const double worthLess = Single(worth - less);
    if (worthLess > zero)
        return worthLess;
    return zero;
})

// Tells whether a shared thing of kind 15 stands for an object of kind 3.
//   In:  r3 entry: the entry of the shared thing, +4 its kind, +12 what stands for it
//   Out: r3 = 1 if it does
// (name unconfirmed)
H3_REPLACE_INT(82446628, shared_thing_is_vehicle_of_kind_15, {
    const uint32_t entry = ctx.r3.u32;
    GuestFrame frame(ctx, base, 16);
    if (Load32(entry + 4) == 15)
    {
        const uint32_t part = Load32(entry + 12);
        if (part != kNone)
        {
            // Of which kind is its object?
            const uint32_t object = Call(ctx, base, simulation_entity_get_object, part);
            if (object != kNone && Load8(ObjectEntry(ctx, object) + 3) == 3)
                return 1;
        }
    }
    return 0;
})

// Tells how much it matters to a console that a thing is made there: the nearer the more, and most of all a shot of its own player.
//   In:  r3 entry: the entry of the shared thing, +4 its kind, +12 what stands for it
//        r4 the console, +12 how many players it has, +16 the players
//        r5 nearnessAt: how near it is goes here, or 0
// (name unconfirmed)
H3_REPLACE_DOUBLE(82446698, shared_thing_get_making_worth, {
    const uint32_t entry = ctx.r3.u32, console = ctx.r4.u32, nearnessAt = ctx.r5.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 64);
    if (nearnessAt != 0)
        StoreFloat(nearnessAt, Real(kNotKnown));
    const uint32_t kindNumber = Load32(entry + 4);
    const uint32_t isSpecial = Call(ctx, base, shared_thing_is_vehicle_of_kind_15, entry);
    // 76 bytes for each kind of thing: {a fixed worth, or 0, +4 what the distance means, +8 the least, +12 the most, ..}
    const uint32_t worthEntry = True(isSpecial) ? kVehicleMakingWorth : kindNumber * 76 + kMakingWorth;
    const double fixed = Real(worthEntry);
    double worth = fixed;
    // No fixed one: by the distance
    if (!(fixed > Real(kZero)))
    {
        // The distance counts between the lowest and the highest worth of this kind
        const double most = Real(worthEntry + 12);
        const double least = Real(worthEntry + 8);
        ctx.f1.f64 = Real(worthEntry + 4);
        Call(ctx, base, shared_thing_get_worth_near_players, 1u, entry, 0u, console, 0u);
        const double nearness = ctx.f1.f64;
        if (nearnessAt != 0)
            StoreFloat(nearnessAt, nearness);
        worth = Single(Single(most - least) * nearness + Real(worthEntry + 8));
    }
    // Only for a shot (kind 19) it goes on: does it still belong to an object, and did a player fire it?
    if (kindNumber != 19)
        return worth;
    const uint32_t part = Load32(entry + 12);
    if (part == kNone)
        return worth;
    const uint32_t object = Call(ctx, base, simulation_entity_get_object, part);
    if (object == kNone)
        return worth;
    if (Load8(ObjectEntry(ctx, object) + 3) != 5)
        return worth;
    // Who has fired it
    const uint32_t player = Load32(Data(ctx, object) + 192);
    if (player == kNone)
        return worth;
    const uint32_t playerCount = Load32(console + 12);
    // A shot: is it one of its own players who fired it?
    if (int32_t(playerCount) <= 0)
        return worth;
    for (uint32_t playerIndex = 0; int32_t(playerIndex) < int32_t(playerCount); ++playerIndex)
    {
        const uint32_t playerNow = console + 16 + playerIndex * 36;
        if (Load32(playerNow) == uint32_t(uint16_t(player)))
            return Single(Real(worthEntry + 12) + Real(kLittleMore));
    }
    return worth;
})

// Tells how much it matters to a console that it hears about the changes of a thing: the nearer the more, and the longer ago the last
// time was.
//   In:  r3 entry: the entry of the shared thing, +4 its kind, +12 what stands for it
//        r4 changes: +0 which values, +4 when the last ones were sent, +8 the console
//        r5 nearnessAt: how near it is goes here, or 0
//        r6 pauseAt: how long to wait between two packets goes here, or 0
// (name unconfirmed)
H3_REPLACE_DOUBLE(82446800, shared_thing_get_changing_worth, {
    const uint32_t entry = ctx.r3.u32, changes = ctx.r4.u32, nearnessAt = ctx.r5.u32, pauseAt = ctx.r6.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 96);
    enum Kind : uint32_t
    {
        kFirstObject = 14,
        kLastObject = 21,
        kCharacter = 14,
        kWeapon = 18
    };
    // Nothing is known so far
    if (nearnessAt != 0)
        StoreFloat(nearnessAt, Real(kNotKnown));
    if (pauseAt != 0)
        Store32(pauseAt, kNone);
    // The table has 76 bytes for each kind; one special vehicle has a line of its own
    const uint32_t kind = Load32(entry + 4);
    const uint32_t worths = True(Call(ctx, base, shared_thing_is_vehicle_of_kind_15, entry)) ? kVehicleChangingWorth : kChangingWorth + kind * 76;
    // Some kinds are always worth the same
    if (const double always = Real(worths); always > Real(kZero))
        return always;
    // By the distance: the kind has its own range
    const uint32_t changed = Load32(changes), isOwnAt = frame.Address(0);
    Store8(isOwnAt, 0);
    ctx.f1.f64 = Real(worths + 4);
    Call(ctx, base, shared_thing_get_worth_near_players, 1u, entry, 0u, Load32(changes + 8), isOwnAt);
    const double nearness = ctx.f1.f64;
    if (nearnessAt != 0)
        StoreFloat(nearnessAt, nearness);
    // The character of one of that console's own players, or a change that matters more
    if (kind == kCharacter && Load8(isOwnAt) != 0)
        return Real(worths + 48);
    if (kind == kCharacter && (changed & 1) != 0)
        return Real(worths + 52);
    // A thing that somebody owns
    if (kind >= kFirstObject && kind <= kLastObject)
    {
        const uint32_t object = Call(ctx, base, simulation_entity_get_object, Load32(entry + 12));
        if (True(Call(ctx, base, multiplayer_object_get_owner_player, object, 0u)))
            return Real(worths + 44);
    }
    if (kind == 11 && True(Call(ctx, base, game_in_progress)) && Load8(TlsSlot(ctx, kGame) + 63528) != 0)
        return Single(Real(worths + 44) + Real(kLittleMore));
    // The nearer, the shorter is the pause between two packets
    ctx.f1.f64 = nearness;
    ctx.f2.f64 = Real(worths + 12);
    ctx.f3.f64 = Real(worths + 8);
    const uint32_t pause = Call(ctx, base, number_between_by_position, 0u, 0u, 0u, Load32(worths + 16), Load32(worths + 20));
    if (pauseAt != 0)
        Store32(pauseAt, pause);
    // Too soon, soon, or long ago? The first two have a range each, by the distance
    const int32_t age = int32_t(Now(ctx, base) - Load32(changes + 4));
    const auto ByNearness = [&](uint32_t range)
    {
        const double least = Real(worths + range), most = Real(worths + range + 4);
        return Single(Single(most - least) * nearness + least);
    };
    const double worth = age < int32_t(pause) ? ByNearness(24) : age < int32_t(Load32(worths + 32)) ? ByNearness(36) : Real(worths + 44);
    // A weapon that somebody has
    if (const uint32_t shared = Load32(entry + 12); kind == kWeapon && shared != kNone)
    {
        const uint32_t weapon = Call(ctx, base, simulation_entity_get_object, shared);
        if (weapon != kNone && Load32(Data(ctx, weapon) + 664) != kNone)
            return Single(Real(worths + 56) + worth);
    }
    return worth;
})

// Writes down where the players of a console are and where they look, so that it can be worked out what matters to it.
//   In:  r3 view: +0 the console, filled in here: +4 itself, +8 whether it can be sent to, +12 a number, +16 how many players, +20 the
//          players, 36 bytes each
//   Out: r3 = where the filled in part begins
// (name unconfirmed)
H3_REPLACE_INT(82446A90, console_note_view, {
    const uint32_t view = ctx.r3.u32;
    GuestFrame frame(ctx, base, 80);
    const uint32_t console = Load32(view);
    // Its address: six bytes, and a number
    const uint32_t address = frame.Address(0);
    for (uint32_t index = 0; index < 6; ++index)
        Store8(address + index, Load8(console + 24 + index));
    const uint32_t addressNumber = Load32(console + 16);
    Store32(view + 4, view);
    Store32(view + 16, 0);
    // The console isn't in the match (its state is neither 2 nor 4): it looks at nothing
    if ((ShiftBit(Load32(console + 4)) & (ShiftBit(2) | ShiftBit(4))) == 0)
    {
        Store8(view + 8, 0);
        Store32(view + 12, kNone);
        return view + 4;
    }
    Store8(view + 8, Load8(console + 124) == 0 ? 1 : 0);
    Store32(view + 12, Load32(console + 128));
    // No match is running yet
    if (!True(Call(ctx, base, game_in_progress)))
        return view + 4;
    // One of its four players after the other
    const auto IsThere = [&](uint32_t body) { return body != kNone && Call(ctx, base, object_try_and_get_and_verify_type, body,
        4099u) != 0; };
    for (uint32_t controller = 0; controller < 4; ++controller)
    {
        const uint32_t record = Call(ctx, base, player_record_find_by_console, addressNumber, address, controller);
        if (record == 0)
            continue;
        const uint32_t playerHandle = Load32(record + 4), player = TlsElement(ctx, kPlayers, playerHandle, 880);
        uint32_t body = Load32(player + 40);
        if (body == kNone)
        {
            // The player has no body: take the dead one if that is still there, or better the one of the friend who is watched (or that
            // one's dead body)
            const uint32_t deadBody = Load32(player + 44);
            if (IsThere(deadBody))
                body = deadBody;
            const uint32_t watched = Load32(player + 760);
            const uint32_t friendData = watched != kNone ? Call(ctx, base, datum_try_and_get, TlsSlot(ctx, kPlayers), watched) : 0;
            if (friendData != 0)
            {
                const uint32_t friendBody = Load32(friendData + 40);
                if (friendBody != kNone)
                    body = friendBody;
                else if (const uint32_t friendDeadBody = Load32(friendData + 44); IsThere(friendDeadBody))
                    body = friendDeadBody;
            }
        }
        if (body == kNone)
            continue;
        // Their entry: {who it is, +4 what stands for the body in the network, +8 where it is, +20 where they look, +32 how far they zoom}
        const auto Entry = [&] { return view + 20 + Load32(view + 16) * 36; };
        const uint32_t data = Data(ctx, body), thing = Load32(data + 208);
        Store32(Entry() + 4, thing != kNone ? Load32(TlsElement(ctx, tls::kNetworkEntities, thing, 16) + 4) : kNone);
        Call(ctx, base, object_get_origin, body, Entry() + 8);
        const uint32_t direction = Entry() + 20;
        Store32(direction, Load32(data + 412));
        Store32(direction + 4, Load32(data + 416));
        Store32(direction + 8, Load32(data + 420));
        Store8(Entry() + 32, Load8(data + 657));
        Store32(Entry(), uint32_t(uint16_t(playerHandle)));
        Store32(view + 16, Load32(view + 16) + 1);
    }
    return view + 4;
})

// Tells whether a console knows a shared thing already.
//   In:  r3 console: the console's list of things
//        r4 part: what stands for the thing
//   Out: r3 = 1 if it does
// (name unconfirmed)
H3_REPLACE_INT(82446E00, console_knows_shared_thing, {
    const uint32_t console = ctx.r3.u32, part = ctx.r4.u32;
    const uint32_t things = Load32(Load32(console) + 12);
    if (int32_t(part & 0x3FF) < 0)
        return 0;
    if ((part & 0x3FF) >= 1024)
        return 0;
    const uint32_t entryOffset = (part & 0x3FF) << 4;
    // What this console knows of it: 16 bytes for each of the 1024 places
    const uint32_t entries = things + 48;
    const uint32_t entry = entryOffset + entries;
    if (Load32(entry + 44) != part)
        return 0;
    const uint32_t flags = uint32_t(Load8((((part & 0x3FF) + 17) << 2) + Load32(things + 72)));
    // It is known, unless it is just being taken away
    if ((flags & 4) != 0)
    {
        return Load16(entry + 42) != 3 || (flags & 2) != 0 ? 0 : 1;
    }
    return 1;
})

// Begins to write changed values into a packet, each with a bit in front of it.
//   In:  r3 writer: filled in here, 52 bytes
//        r4 stream: the packet
//        r5 bitsToKeep: how many bits the rest of the packet needs
//        r6 first: the number of the first value
//        r7 count: how many values there are
//        r8 changes: which of them have changed, one bit for each
//   Out: r3 = 1 if there is room for the bits at least
// (name unconfirmed)
H3_REPLACE_INT(82446E88, change_writer_begin, {
    const uint32_t writer = ctx.r3.u32, stream = ctx.r4.u32, bitsToKeep = ctx.r5.u32, first = ctx.r6.u32, count = ctx.r7.u32, changes = ctx.r8.u32;
    // The writer: {stream, +4 the first value, +8 how many, +12 which have changed, .., +32 there is room, .., +44, +48}
    Store32(writer + 12, changes);
    Store32(writer, stream);
    Store32(writer + 4, first);
    Store32(writer + 8, count);
    Store32(writer + 44, bitsToKeep);
    // Nothing is written so far
    Store32(writer + 36, kNone);
    Store32(writer + 16, 0);
    Store32(writer + 20, 0);
    Store32(writer + 24, 0);
    Store32(writer + 28, 0);
    Store32(writer + 40, 0);
    const uint32_t bitsNeeded = bitsToKeep + count;
    Store32(writer + 48, bitsNeeded);
    // Is there room for them in the packet?
    const uint32_t hasRoom = int32_t((Load32(stream + 8) << 3) - Load32(stream + 40) - Load32(stream + 24)) >= int32_t(bitsNeeded) ? 1u
        : 0u;
    Store8(writer + 32, hasRoom);
    return hasRoom;
})

// Begins one value: writes the bit that says whether it is there.
//   In:  r3 writer
//        r4 index: which value
//        r5 name: its name, for the statistics
//   Out: r3 = 1 if it has changed and must be written now
// (name unconfirmed)
H3_REPLACE_INT(82446EF8, change_writer_begin_value, {
    const uint32_t writer = ctx.r3.u32, index = ctx.r4.u32, name = ctx.r5.u32;
    GuestFrame frame(ctx, base, 32);
    const uint32_t done = Load32(writer + 16);
    const uint32_t stream = Load32(writer);
    Store32(writer + 36, index);
    Store32(writer + 40, name);
    Store32(writer + 16, ShiftBit(index) | done);
    // Notes the place in the packet, to be able to go back
    Call(ctx, base, message_types_add_current, stream);
    if ((Load32(writer + 12) & ShiftBit(Load32(writer + 36))) != 0)
    {
        // Write it into the message, each number with as many bits as it needs
        Call(ctx, base, bitstream_write_bool, Load32(writer), 1u);
        Store32(writer + 20, ShiftBit(Load32(writer + 36)) | Load32(writer + 20));
        return 1;
    }
    return 0;
})

// Ends one value: if it didn't fit into the packet, it is taken out again, and only a bit says that it isn't there.
//   In:  r3 writer
// (name unconfirmed)
H3_REPLACE_INT(82446F80, change_writer_end_value, {
    const uint32_t writer = ctx.r3.u32;
    GuestFrame frame(ctx, base, 32);
    const uint32_t stream = Load32(writer), bit = ShiftBit(Load32(writer + 36));
    bool mustGoBack = false;
    // Has this value been written at all? Then it stays if there is still enough room behind it for what must come
    if ((Load32(writer + 20) & bit) != 0)
    {
        mustGoBack = (Load32(writer + 24) & bit) != 0;
        const uint32_t room = Load32(stream + 8) * 8 - Load32(stream + 40) - Load32(stream + 24);
        if (!mustGoBack && int32_t(room) < int32_t(Load32(writer + 48)))
        {
            // Note that it was left out
            Store32(writer + 28, bit | Load32(writer + 28));
            mustGoBack = true;
        }
    }
    const uint32_t savedPlaces = Load32(stream + 52) - 1;
    Store32(stream + 52, savedPlaces);
    uint32_t answer = writer;
    if (mustGoBack)
    {
        // Back to where it began
        Store32(writer + 20, Load32(writer + 20) & ~bit);
        answer = Call(ctx, base, memory_copy_fast, stream + 24, stream + 56 + savedPlaces * 24, 24u);
    }
    // It isn't there: a 0
    if ((Load32(writer + 20) & ShiftBit(Load32(writer + 36))) == 0)
    {
        answer = Load32(writer);
        Call(ctx, base, bitstream_write_bool, answer, 0u);
    }
    Store32(writer + 36, kNone);
    Store32(writer + 48, Load32(writer + 48) - 1);
    Store32(writer + 40, 0);
    return answer;
})

// Gives back all pictures and textures of the graphics device.
//   Out: r3 = 1 if all went well
// (name unconfirmed)
H3_REPLACE_INT(82447140, rasterizer_release_all, {
    constexpr uint32_t kTargetBytes = 80, kGroups = 4, kGroupBytes = 9220, kTests = 256, kTestBytes = 32;
    GuestFrame frame(ctx, base, 64);
    // Nothing may be in use any more: wait for the graphics chip, and draw into nothing
    Call(ctx, base, D3DDevice_BlockUntilIdle, Load32(kGraphicsDevice));
    Call(ctx, base, device_finish_drawing, 1u);
    Call(ctx, base, render_target_choose, 0u, 0u);
    // The pictures into which is drawn
    uint32_t anyTarget = 0;
    for (uint32_t target = kDrawTargets; target < kLoadingPicture; target += kTargetBytes)
        anyTarget |= Call(ctx, base, render_target_release_all, target);
    Store8(kShadersAreReady, 0);
    // The descriptions of all kinds of corners
    bool isGood = true;
    for (uint32_t at = kCornerDescriptions; at < kLensFlares; at += 4)
        if (const uint32_t description = Load32(at); description != 0)
        {
            isGood = int32_t(Call(ctx, base, D3DResource_Release, description)) >= 0 && isGood;
            Store32(at, 0);
        }
    // The pictures that views inside the game are drawn into: they are made anew when they are needed
    if (const uint32_t list = Load32(kViewTextureList); list != 0)
        Store8(list + 41, 0);
    for (const uint32_t at : {kViewTextures, kViewTextureThird})
        if (Load32(at) != 0 && Load32(at) != kNone)
            Store32(at, kNone);
    // The questions whether something can be seen, four groups: {how many are in use, .., +20 256 questions of 32 bytes, +8196 a list, 512
    // bytes, +8708 its index (512 bytes, -1 for none)}
    for (uint32_t i = 0; i < kGroups; ++i)
    {
        const uint32_t index = kVisibilityTests + i * kGroupBytes, group = index - 8708;
        for (uint32_t test = 0; test < kTests; ++test)
            if (const uint32_t at = group + 20 + test * kTestBytes; Load32(at) != 0)
            {
                Call(ctx, base, D3DQuery_Release, Load32(at));
                Store32(at, 0);
            }
        Store32(group, 0);
        Call(ctx, base, memory_fill, group + 8196, 0u, 512u);
        Call(ctx, base, memory_fill, index, 0xFFFFu, 512u);
    }
    return anyTarget != 0 && isGood ? 1u : 0u;
})

// Sets the graphics device to the state with which each map begins, and makes the pictures into which is drawn.
//   Out: r3 = 1 if all went well
// (name unconfirmed)
H3_REPLACE_INT(82447330, rasterizer_reset, {
    GuestFrame frame(ctx, base, 80);
    constexpr uint32_t kTargetDescriptions = 0x82738D20, kColorTargetThird = 0x828C46A4, kColorTargetFourth = 0x828C46A8, kEdgeModes = 0x830E9FE0;
    constexpr uint32_t kTargets = 68, kTargetBytes = 80, kDescriptionBytes = 72, kSamplers = 26, kSamplerBytes = 12, kAllColors = 15;
    Store32(frame.Address(0), 1);
    Call(ctx, base, D3D_SetShaderConstantB, Load32(kGraphicsDevice), 0u, frame.Address(0), 1u);
    SetToZero(kTargetsInUse, 28);
    // One picture after the other. Did each of them get its memory?
    bool isGood = true;
    for (uint32_t i = 0; i < kTargets; ++i)
        if (int32_t(Call(ctx, base, render_target_create, kDrawTargets + i * kTargetBytes, kTargetDescriptions + i * kDescriptionBytes, i)) < 0)
            isGood = false;
    // Some of them share the same memory: find out which
    Call(ctx, base, targets_find_overlaps);
    Store8(kShadersAreReady, 1);
    const uint32_t cornersAreReady = Call(ctx, base, corner_descriptions_make);
    // The settings begin as usual: nothing is mixed, no special mode
    Store32(kBlendWay, 0);
    Call(ctx, base, device_set_blend_enable, Load32(kGraphicsDevice), 0u);
    Store32(kDepthWay, 1);
    Store8(kDepthWasReversed, Load8(kDepthIsReversed) == 0 ? 1 : 0);
    Call(ctx, base, rasterizer_set_depth_mode, 2u);
    Store32(kDepthTarget, 0);
    Store32(kStencilWay, kNone);
    Call(ctx, base, stencil_choose_way, 0u);
    // Nothing is remembered of an earlier map
    Store32(kColorTargets, 0);
    Store32(kColorTargetSecond, 0);
    Store32(kColorTargetThird, 0);
    Store32(kColorTargetFourth, 0);
    Call(ctx, base, device_set_color_write_mask_0, Load32(kGraphicsDevice), kAllColors);
    // All textures: no repetition at the edges
    for (uint32_t i = 0; i < kSamplers; ++i)
    {
        Store32(kEdgeModes + i * kSamplerBytes, 1);
        Store32(kEdgeModes + i * kSamplerBytes + 4, 1);
        Call(ctx, base, device_set_texture_clamp, i, 0u, 0u, 0u);
        Call(ctx, base, texture_set_edge_mode, i, 0u);
    }
    Call(ctx, base, texture_views_reset);
    Call(ctx, base, visibility_tests_make);
    return isGood ? cornersAreReady & 1 : 0;
})

// Sets up what draws the picture: the graphics device, its shaders, its pictures and its memory. Only the first time.
//   In:  r3 firstGiven: only handed on or given back
// (name unconfirmed)
H3_REPLACE_INT(824474F0, rasterizer_create, {
    constexpr uint32_t kTextRasterizerGameStates = 0x82049EF4, kTextHueSaturationControl = 0x82049F0C, kTextDynamicRenderTargets = 0x8204BA64;
    // The parts of the memory that a saved game keeps: {its functions, +4 its number, +8 its thread}
    constexpr uint32_t kGameStatesPart = 0x827BB560, kHuePart = 0x827BB56C;
    // The shaders get the numbers of small things from tables: one for all, and two further ones with other corners. Each kind of thing has
    // its own number for the layout of its corners
    enum : uint32_t { kParticleLayout = 10, kContrailLayout = 11, kLightVolumeLayout = 12, kBeamLayout = 21 };
    constexpr uint32_t kParticleTablesToo = 0x8313D0C0, kParticleTableBytes = 1072;
    constexpr uint32_t kContrailTables = 0x8313E330, kContrailCorners = 0x827BE978, kContrailTablesToo = 0x8313DC80, kContrailTableBytes = 848;
    // Six values, of which these are known: +4 how high the part is that a screenshot draws, +16 into which picture (name unconfirmed)
    constexpr uint32_t kScreenshotNotes = 0x828652DC, kRenderHeapBytes = 0x29000;
    const uint32_t firstGiven = ctx.r3.u32;
    GuestFrame frame(ctx, base, 48);
    if (Load8(kRasterizerIsReady) != 0)
        return firstGiven;
    if (True(Call(ctx, base, rasterizer_device_create)))
    {
        if (Load32(kGraphicsDevice) != 0)
        {
            Call(ctx, base, particle_layout_make, kParticleTables, kParticleLayout, kParticleCorners);
            Call(ctx, base, particle_layout_make, kParticleTables, 3u, kParticleCorners);
            for (uint32_t i = 0; i < 2; ++i)
            {
                const uint32_t tables = kParticleTablesToo + i * kParticleTableBytes;
                Call(ctx, base, particle_layout_make, tables, kParticleLayout, tables + 944);
                Call(ctx, base, vertex_layout_make, tables + 848, kParticleLayout, tables + 1004);
            }
            Call(ctx, base, contrail_layout_make, kContrailTables, kContrailLayout, kContrailCorners);
            for (uint32_t i = 0; i < 2; ++i)
            {
                const uint32_t tables = kContrailTablesToo + i * kContrailTableBytes;
                Call(ctx, base, contrail_layout_make, tables, kContrailLayout, tables + 720);
                Call(ctx, base, vertex_layout_make, tables + 624, kContrailLayout, tables + 780);
            }
            Call(ctx, base, light_volume_layout_make);
            Call(ctx, base, beam_layout_make);
            // The pictures that are made when they are needed: a table for 6 of them, 40 bytes each
            Store32(kViewTextureList, Call(ctx, base, data_make, kTextDynamicRenderTargets, 6u, 40u, 0u, kMainMemory));
            Call(ctx, base, rasterizer_reset);
            // Nothing is used of the memory for one picture, there are no lens flares, and no screenshot is made
            Store32(kRenderHeapUsed, 0);
            Store32(kScreenshotNotes, 0);
            Store32(kScreenshotNotes + 4, 0);
            Call(ctx, base, memory_fill, kRenderHeapMemory, 0u, kRenderHeapBytes);
            Store32(kLensFlares, 0);
            Store8(kScreenshotNotes + 8, 0);
            Store32(kScreenshotNotes + 12, 0);
            Store32(kScreenshotNotes + 16, 0);
            Store32(kScreenshotNotes + 20, 0);
            Store8(kRenderHeap, 1);
            Call(ctx, base, memory_fill, kStateList, 0u, 512u);
            Call(ctx, base, memory_fill, kStateIndex, 0xFFFFu, 512u);
            Store32(kRenderHeap - 4, 0);
        }
        Store8(kRasterizerIsReady, 1);
    }
    // What a saved game also keeps: four switches for what is drawn (+1 the fog of the air), and the colors of the whole picture
    const uint32_t gameStates = Call(ctx, base, game_state_part_make_drawing, kGameStatesPart, kTextRasterizerGameStates, 0u, 520u);
    for (uint32_t i = 0; i < 4; ++i)
        Store8(gameStates + i, 1);
    Store8(gameStates + 4, 0);
    Store32(Load32(ctx.r13.u32) + tls::kRasterizerGameStates, gameStates);
    const uint32_t hueControl = Call(ctx, base, hue_saturation_memory_make, kHuePart, kTextHueSaturationControl, 0u, 20u);
    Store32(Load32(ctx.r13.u32) + tls::kHueSaturation, hueControl);
    Copy(hueControl, kUsualHue, 20);
    return hueControl;
})

// Sets up the drawing when the game starts.
H3_REPLACE_INT(824477B0, rasterizer_initialize, {
    constexpr uint32_t kTextImplicitGeometryData = 0x8204BA38, kTextRasterizer = 0x8204BA50, kShapesPart = 0x827BF760, kLoadingThread = 0x82833FD0,
        kLoadingRing = 0x82833FFC, kLensCurves = 0x8283673C;
    GuestFrame frame(ctx, base, 16);
    Call(ctx, base, default_picture_make);
    // Memory for shapes that are worked out while drawing
    const uint32_t geometryData = Call(ctx, base, rasterizer_memory_make, kShapesPart, kTextRasterizer, kTextImplicitGeometryData, 8452u);
    Store32(tls::kImplicitGeometry + Load32(ctx.r13.u32), geometryData);
    // Begin with everything 0
    Call(ctx, base, memory_fill, geometryData, 0u, 8452u);
    // Shapes and pictures that every map needs. Nobody draws the loading picture at the moment (its thread: -1)
    Call(ctx, base, circle_corners_make);
    Call(ctx, base, loading_picture_initialize, kLoadingRing);
    Call(ctx, base, lens_curves_initialize, kLensCurves);
    Store8(kLoadingPicture, 0);
    Store32(kLoadingThread, kNone);
    return Call(ctx, base, simple_shaders_make);
})

// Gives everything back that the drawing has, when the game ends.
H3_REPLACE_INT(82447848, rasterizer_dispose, {
    GuestFrame frame(ctx, base, 32);
    Call(ctx, base, letters_dispose);
    // The simple shaders for the menus: those for the points, then those for the corners
    for (uint32_t at = kMenuPixelShaders; at < kCornerDescriptions; at += 4)
        if (const uint32_t shader = Load32(at); shader != 0)
        {
            Call(ctx, base, D3DResource_Release, shader);
            Store32(at, 0);
        }
    return Call(ctx, base, device_finish_drawing, 1u);
})

// Sets the drawing back to the usual values for a new map.
H3_REPLACE_INT(824478C8, rasterizer_initialize_for_new_map, {
    GuestFrame frame(ctx, base, 16);
    Store32(kLensFlares, 0);
    // Begin with everything 0
    Call(ctx, base, memory_fill, kStateList, 0u, 512u);
    Call(ctx, base, memory_fill, kStateIndex, 0xFFFFu, 512u);
    if (TlsSlot(ctx, tls::kRasterizerGameStates) != 0)
    {
        Store8(TlsSlot(ctx, tls::kRasterizerGameStates), 1);
        Store8(TlsSlot(ctx, tls::kRasterizerGameStates) + 1, 1);
        Store8(TlsSlot(ctx, tls::kRasterizerGameStates) + 2, 1);
        Store8(TlsSlot(ctx, tls::kRasterizerGameStates) + 3, 1);
        Store8(TlsSlot(ctx, tls::kRasterizerGameStates) + 4, 0);
    }
    if (TlsSlot(ctx, tls::kHueSaturation) == 0)
        return kStateIndex;
    // The usual colors
    Copy(TlsSlot(ctx, tls::kHueSaturation), kUsualHue, 20);
    return kStateIndex;
})

// Gives back what the drawing had for the last map, and sets fog and colors back to the usual values.
//   In:  r3 firstGiven: only handed on or given back
H3_REPLACE_INT(82447988, rasterizer_dispose_from_old_map, {
    constexpr uint32_t kLevelNote = 0x82865314, kLevelNoteSecond = 0x82865318, kRenderPostprocessSaturation = 0x830F5C84,
        kRenderPostprocessRedFilter = 0x830F5C88, kRenderPostprocessGreenFilter = 0x830F5C8C, kRenderPostprocessBlueFilter = 0x830F5C90;
    const uint32_t firstGiven = ctx.r3.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 16);
    if (Load8(kLevelIsKept) != 0)
        return firstGiven;
    Call(ctx, base, device_finish_drawing, 1u);
    // Not if the map stays
    if (Load8(kLevelIsKept) == 0)
    {
        Store32(kLevelNoteSecond, 0);
        Store32(kLevelNote, 0);
    }
    Store32(kLensFlares, 0);
    // Nothing is left of the last map: no lens flares, no list of states (0, its index -1), and no fog
    Call(ctx, base, memory_fill, kStateList, 0u, 512u);
    Call(ctx, base, memory_fill, kStateIndex, 0xFFFFu, 512u);
    Call(ctx, base, shader_constants_reset_fog);
    StoreFloat(kScreenColorsKept, Real(kZero));
    const double wholeOne = Real(kOne);
    // The colors as they are: all of the saturation, and all of red, green and blue
    StoreFloat(kRenderPostprocessSaturation, wholeOne);
    StoreFloat(kRenderPostprocessRedFilter, wholeOne);
    StoreFloat(kRenderPostprocessGreenFilter, wholeOne);
    StoreFloat(kRenderPostprocessBlueFilter, wholeOne);
    Store32(TlsSlot(ctx, tls::kImplicitGeometry), 0);
    return kStateIndex;
})

// Waits until everything is drawn, before a part of the map goes away.
H3_REPLACE_INT(82447A60, rasterizer_dispose_from_old_structure_bsp, {
    return Call(ctx, base, device_finish_drawing, 1u);
})

// Makes a part of the memory that a saved game keeps, for the state of the drawing.
//   In:  r3 owner: gets which piece, and which thread took it
//        r4 name: the name of the piece
//        r5 a second name
//        r6 bytes: how many bytes
//   Out: r3 = where this thread sees it
// (name unconfirmed)
H3_REPLACE_INT(82447AC0, game_state_part_make_drawing, {
    constexpr uint32_t kGameStateSetTls284 = 0x824470B0;
    const uint32_t owner = ctx.r3.u32, name = ctx.r4.u32, secondName = ctx.r5.u32, bytes = ctx.r6.u32;
    GuestFrame frame(ctx, base, 32);
    return TakeStatePiece(ctx, base, kGameBlock, owner, name, secondName, bytes, tls::kRasterizerGameStates, kGameStateSetTls284);
})

// Makes a part of the memory that a saved game keeps, for the state of the drawing, without a name.
//   In:  r3 part: filled in here
//        r4 size: how many bytes
//        r5 name
// (name unconfirmed)
H3_REPLACE_INT(82447B60, game_state_part_make_drawing_by_size, {
    constexpr uint32_t kNoText = 0x820009C0;
    const uint32_t part = ctx.r3.u32, size = ctx.r4.u32, name = ctx.r5.u32;
    return Call(ctx, base, game_state_part_make_drawing, part, name, kNoText, size);
})

// Gives back the part of the memory that a saved game keeps for the state of the drawing.
//   In:  r3 part: +4 its number
// (name unconfirmed)
H3_REPLACE_INT(82447B78, game_state_part_clear_drawing, {
    const uint32_t part = ctx.r3.u32;
    const uint32_t partNumber = Load32(part + 4);
    Store32(tls::kRasterizerGameStates + Load32(ctx.r13.u32), 0);
    return Call(ctx, base, shared_buffer_clear_part, 3u, partNumber);
})
