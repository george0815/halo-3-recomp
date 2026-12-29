// The network: what the host tells the other consoles about objects, how some of its messages are written and read as bits, what a console
// tells about loading a map, and how the network begins.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "game/game_state_layout.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/network_names.h"
#include "types/shared_things_names.h"
#include "types/simulation_kinds.h"
#include "types/variables_network.h"

#include <cstdint>

H3_GAME_FUNCTION(82080608, system_milliseconds);
H3_GAME_FUNCTION(82080618, game_in_progress);
H3_GAME_FUNCTION(820807A0, game_is_playback);
H3_GAME_FUNCTION(82081FF0, csstrstr);
H3_GAME_FUNCTION(82082070, csstrncpy);
H3_GAME_FUNCTION(820846A8, lock_take);
H3_GAME_FUNCTION(820847D0, lock_release);
H3_GAME_FUNCTION(8208AA70, network_get_cable_state);
H3_GAME_FUNCTION(8208B8A0, party_session_find);
H3_GAME_FUNCTION(8208F5E0, online_signin_update);
H3_GAME_FUNCTION(8208F688, network_get_own_address);
H3_GAME_FUNCTION(82094818, network_game_get_session);
H3_GAME_FUNCTION(8209A080, object_get_origin);
H3_GAME_FUNCTION(820A1B48, object_get_orientation);
H3_GAME_FUNCTION(820A2788, bit_stream_start);
H3_GAME_FUNCTION(820A2DC0, bitstream_write_finish);
H3_GAME_FUNCTION(820A31C8, real_dequantize);
H3_GAME_FUNCTION(820A8988, object_changed);
H3_GAME_FUNCTION(820F4228, object_is_map_variant_placed);
H3_GAME_FUNCTION(82101498, weapon_get_slot_of_owner);
H3_GAME_FUNCTION(821CE428, bitstream_initialize);
H3_GAME_FUNCTION(821E5A18, map_get_file_name);
H3_GAME_FUNCTION(821EC580, piece_store_reset);
H3_GAME_FUNCTION(821F0188, map_request_copy);
H3_GAME_FUNCTION(821F0370, map_get_ready_state);
H3_GAME_FUNCTION(822212E0, bitstream_read_raw);
H3_GAME_FUNCTION(82221398, bitstream_write_bool);
H3_GAME_FUNCTION(82221480, bitstream_write_bits);
H3_GAME_FUNCTION(82221648, bitstream_read_bool);
H3_GAME_FUNCTION(82221768, bitstream_read_bits);
H3_GAME_FUNCTION(82221888, bitstream_read_bits_64);
H3_GAME_FUNCTION(8229F810, engine_get_shared_object);
H3_GAME_FUNCTION(822AFC18, vector3d_unpack_19_bits);
H3_GAME_FUNCTION(823272C8, unit_update_held_flags);
H3_GAME_FUNCTION(823A3C30, text_get_length_200);
H3_GAME_FUNCTION(823A9638, object_get_consoles_to_tell);
H3_GAME_FUNCTION(823AA2C0, shared_objects_collect);
H3_GAME_FUNCTION(823ACC08, object_correction_forget_position);
H3_GAME_FUNCTION(823ACD80, object_correction_get);
H3_GAME_FUNCTION(823ACFF8, object_correction_set);
H3_GAME_FUNCTION(823AD0A0, object_correction_update_position);
H3_GAME_FUNCTION(823AD178, object_correction_update_directions);
H3_GAME_FUNCTION(823ADDB0, bitstream_read_point);
H3_GAME_FUNCTION(823B0ED8, session_is_led_by_this_console);
H3_GAME_FUNCTION(823B5738, dialogue_get_line_volume);
H3_GAME_FUNCTION(823B5CC0, film_choice_set);
H3_GAME_FUNCTION(823B5D90, two_numbers_choice_set);
H3_GAME_FUNCTION(823BFE40, simulation_queue_make_room);
H3_GAME_FUNCTION(823C0018, simulation_queue_add);
H3_GAME_FUNCTION(823C9C08, session_find_peer_of);
H3_GAME_FUNCTION(823D1FB0, shared_object_note_change);
H3_GAME_FUNCTION(823D2188, object_get_network_kind);
H3_GAME_FUNCTION(823D8C30, session_is_established_host);
H3_GAME_FUNCTION(823D8CA0, setting_may_be_asked_for);
H3_GAME_FUNCTION(8240A4D8, simulation_event_send);  // sends an event to the other consoles
H3_GAME_FUNCTION(8240AAC0, object_get_own_shared_thing);
H3_GAME_FUNCTION(824116C0, countdown_set_or_ask);
H3_GAME_FUNCTION(8241C560, event_make);
H3_GAME_FUNCTION(8258E090, memory_copy);  // memcpy
H3_GAME_FUNCTION(8258E5C0, memory_fill);  // memset
H3_GAME_FUNCTION(8258F280, game_strncmp);  // strncmp
PPC_EXTERN_FUNC(sub_826099C0);
H3_GAME_FUNCTION(826099D0, XNetCleanup);
PPC_EXTERN_FUNC(sub_82609C08);
H3_GAME_FUNCTION(82609C18, network_library_dispose);
H3_GAME_FUNCTION(826BD1D8, XOnlineStartup);

namespace
{
    using namespace h3::native::objects::call_helpers;
    using namespace h3::native::vars;
    namespace life_cycle = h3::native::life_cycle;  // what the console is doing in the network
    namespace objects = h3::native::objects;
    namespace tls = h3::native::game::tls;  // the list of each thread: where the parts of the game's state are
    namespace ppc = h3::native::cseries::ppc;
    namespace shared_events = h3::native::shared_events;  // the kinds of events of a match, with the names of the game
    using h3::native::Call;
    using h3::native::CallIndirect;
    using h3::native::GuestFrame;
    using objects::Load16;
    using objects::Load32;
    using objects::Load8;
    using objects::Single;
    using objects::TlsSlot;

    constexpr uint32_t kSessionState = 0x679F8, kSessionParts = 20232;     // in a session
    constexpr uint32_t kToAll = kNone;              // an event for all other consoles

    // How this console plays, at +20 of the game's state
    uint32_t KindOfGame(const PPCContext& ctx) { return Load8(TlsSlot(ctx, kGame) + 20); }
    bool IsHost(const PPCContext& ctx) { return KindOfGame(ctx) == h3::native::simulation::kHost; }
    bool IsShared(const PPCContext& ctx) { return KindOfGame(ctx) == h3::native::simulation::kClient || KindOfGame(ctx) == h3::native::simulation::kHost; }
    bool IsPlayback(PPCContext& ctx, uint8_t* base) { return True(Call(ctx, base, game_is_playback)); }
    // The session that is open, or 0
    uint32_t OpenSession()
    {
        if (Load8(kLifeCycle) == 0)
            return 0;
        const uint32_t session = Load32(kLifeCycle + 88);
        return Load32(session + kSessionState) != 0 ? session : 0;
    }
    // Was more read or written than there is? {.., +8 how many bytes, .., +20 1 after a fault, +24 how many bits so far}
    bool IsTooLong(uint32_t stream)
    {
        return int32_t(Load32(stream + 24)) > int32_t(Load32(stream + 8) << 3) || Load8(stream + 20) != 0;
    }
}

// Ends a connection's use of the record of a server, and counts it if it wasn't on purpose.
//   In:  r3 the servers {.., +4 for each, 12 bytes, .., +68 when that was, .., +80 the counts, .., +160 16 connections, 60 bytes each};
//        r4 which connection; r5 1: on purpose
// (name unconfirmed)
H3_REPLACE_INT(823A3530, server_connection_end, {
    constexpr uint32_t kLock = 28, kConnections = 160, kConnectionBytes = 60, kMost = 16;
    const uint32_t servers = ctx.r3.u32, which = ctx.r4.u32, onPurpose = ctx.r5.u32;
    GuestFrame frame(ctx, base, 32);
    // From here on, no other thread may change it
    Call(ctx, base, lock_take, kLock);
    // A connection {1 if it is used, +4 its server, +8 which one it is, +12 a byte}
    for (uint32_t i = 0; i < kMost; ++i)
    {
        const uint32_t connection = servers + kConnections + i * kConnectionBytes;
        // Look for the record that belongs to this connection
        if (Load32(connection) == 0 || Load32(connection + 8) != which)
            continue;
        // It broke off: one more failure for the kind of server
        if (!True(onPurpose))
        {
            const uint32_t counter = servers + 80 + Load32(servers + 4 + Load32(connection + 4) * 12) * 4;
            Store32(counter, Load32(counter) + 1);
        }
        // Free for another connection. The time is noted, so that the same server isn't asked again at once
        Store32(connection, 0);
        Store32(connection + 4, kNone);
        Store32(connection + 8, kNone);
        Store8(connection + 12, 0);
        Store32(servers + 68, Call(ctx, base, system_milliseconds));
        break;
    }
    // Now the other threads may use it again
    Call(ctx, base, lock_release, kLock);
    return ctx.r3.u32;
})

// Is a name in a list of names? An empty list has all.
//   In:  r3 the name; r4 the list, its names with a sign between them
//   Out: r3 = 1 if it is
// (name unconfirmed)
H3_REPLACE_INT(823A3850, name_list_contains, {
    constexpr uint32_t kSeparator = 0x8203D3B8;  // the sign between two names
    constexpr uint32_t kMost = 200;              // letters
    const uint32_t name = ctx.r3.u32, list = ctx.r4.u32;
    GuestFrame frame(ctx, base, 464);
    const uint32_t rest = frame.Address(0), part = frame.Address(208);
    const auto Length = [&](uint32_t text) { return int32_t(Call(ctx, base, text_get_length_200, text)); };
    const auto CopyText = [&](uint32_t to, uint32_t from, uint32_t most) { Call(ctx, base, csstrncpy, to, from, most); };
    const auto IsName = [&](uint32_t text) { return Call(ctx, base, game_strncmp, text, name, kMost) == 0; };
    const auto FindSeparator = [&] { return Call(ctx, base, csstrstr, rest, kSeparator); };
    CopyText(rest, list, kMost);
    Store8(rest + kMost - 1, 0);
    Store8(part, 0);
    bool isFound = Length(list) == 0;
    while (!isFound)
    {
        // As long as there is a sign, take off what is before it
        if (Length(rest) <= 0)
            break;
        if (const uint32_t at = FindSeparator(); at == 0 || at - rest == kNone)
            break;
        int32_t before = -1;
        if (Length(rest) > 0)
            if (const uint32_t at = FindSeparator(); at != 0)
            {
                before = int32_t(at - rest);
                if (before > 0 && before <= Length(rest))
                {
                    const int32_t bytes = before + 1 <= int32_t(kMost) ? before + 1 : int32_t(kMost);
                    CopyText(part, rest, uint32_t(bytes));
                    Store8(part + uint32_t(bytes) - 1, 0);
                }
            }
        isFound = IsName(part);

        // And go on with what is behind it
        CopyText(part, rest, kMost);
        Store8(part + kMost - 1, 0);
        const int32_t behind = before + 1, left = Length(part) - before - 1;
        if (behind >= 0 && left > 0 && behind + left <= Length(part))
        {
            const int32_t bytes = left + 1 <= int32_t(kMost) ? left + 1 : int32_t(kMost);
            CopyText(rest, part + uint32_t(behind), uint32_t(bytes));
            Store8(rest + uint32_t(bytes) - 1, 0);
        }
    }
    const bool isLast = IsName(rest);
    return isLast || isFound ? 1 : 0;
})

// Begins to use the network: the console's own services first, then all parts of the game that wait for it. If one of the services can't
// begin, those that did end again.
// (name unconfirmed)
H3_REPLACE_INT(823A74F8, network_begin, {
    constexpr uint32_t kHasBegun = kMeasuringIsReady - 1223;          // before it: this byte,
    constexpr uint32_t kCount = kMeasuringIsReady - 1220;             // how many functions are called when it has begun,
    constexpr uint32_t kFunctions = kMeasuringIsReady - 1216, kArguments = kMeasuringIsReady - 1120;  // these, and what each of them gets
    constexpr uint32_t kVersion = 2;
    GuestFrame frame(ctx, base, 528);
    const uint32_t settings = frame.Address(0), address = frame.Address(16), services = frame.Address(64);
    if (Load8(kHasBegun) != 0)
        return ctx.r3.u32;
    Store16(services, 0);
    // Begin with everything 0
    Call(ctx, base, memory_fill, services + 2, 0u, 398u);
    // Begin with everything 0
    Call(ctx, base, memory_fill, settings + 1, 0u, 12u);
    // How large its queues are, and so on
    constexpr uint8_t kSettings[] = {13, 0, 16, 24, 8, 8, 10, 40, 255};
    for (uint32_t i = 0; i < sizeof(kSettings); ++i)
        Store8(settings + i, kSettings[i]);
    Store8(settings + 11, 32);
    Call(ctx, base, network_get_cable_state);

    const bool hasFirst = Call(ctx, base, sub_826099C0, settings) == 0;
    const bool hasSecond = hasFirst && Call(ctx, base, sub_82609C08, kVersion, services) == 0;
    const bool hasThird = hasSecond && Call(ctx, base, XOnlineStartup) == 0;
    if (!hasThird)
    {
        if (hasSecond)
            Call(ctx, base, network_library_dispose);
        if (hasFirst)
            Call(ctx, base, XNetCleanup);
        return ctx.r3.u32;
    }
    for (uint32_t i = 0; i < 36; i += 4)
        Store32(address + i, 0);
    Store8(kHasBegun, 1);
    Call(ctx, base, network_get_own_address, address);
    Copy(kOwnAddress, address + 10, 4);
    Store16(kOwnAddress + 4, Load16(address + 14));
    Call(ctx, base, online_signin_update);
    if (Load8(kMeasuringIsReady) == 0)
    {
        const uint32_t store = Load32(kMeasuringIsReady + 4);
        Store8(store + 41, 1);
        Call(ctx, base, piece_store_reset, store);
        Store8(kMeasuringIsReady, 1);
    }
    for (int32_t i = 0; i < int32_t(Load32(kCount)); ++i)
        if (const uint32_t function = Load32(kFunctions + uint32_t(i) * 4); function != 0)
            CallIndirect(ctx, base, function, Load32(kArguments + uint32_t(i) * 4));
    return ctx.r3.u32;
})

// Notes on the host that what is shared about the game's rules has changed, so that the other consoles hear of it.
//   In:  r3 what has changed
// (name unconfirmed)
H3_REPLACE_INT(823A9A60, game_rules_note_change, {
    const uint32_t what = ctx.r3.u32;
    GuestFrame frame(ctx, base, 16);
    if (!IsHost(ctx) || IsPlayback(ctx, base))
        return ctx.r3.u32;
    const uint32_t rules = Call(ctx, base, engine_get_shared_object);
    if (rules == kNone)
        return ctx.r3.u32;
    if (const uint32_t shared = Load32(TlsElement(ctx, tls::kNetworkEntities, rules, 16) + 4); shared != kNone)
        Call(ctx, base, shared_object_note_change, shared, kNone, what);
    return ctx.r3.u32;
})

// Lists an object and all that hangs on it, as far as the other consoles have to know about them.
//   In:  r3 the object; r4 on what it hangs; r5 how many at most; r6 where to count them; r7 where to put their kinds; r8 and them
// (name unconfirmed)
H3_REPLACE_INT(823AA2C0, shared_objects_collect, {
    constexpr uint32_t kIsHidden = 0x10;                // in the object's entry
    constexpr uint32_t kOnlyHere = 1, kTakesPart = 26;  // bits at +214 and +4
    const uint32_t object = ctx.r3.u32, parent = ctx.r4.u32, count = ctx.r6.u32, kinds = ctx.r7.u32, objects = ctx.r8.u32;
    const int32_t most = ctx.r5.s32;
    GuestFrame frame(ctx, base, 80);
    const uint32_t entry = ObjectEntry(ctx, object), data = Load32(entry + 12);
    // The last one of all on which it hangs
    uint32_t root = kNone;
    for (uint32_t next = object; next != kNone; next = Load32(Data(ctx, next) + 16))
        root = next;
    const auto IsOnlyHere = [&](uint32_t which) { return (Load8(which + 214) >> kOnlyHere & 1) != 0; };
    if ((Load8(entry + 2) & kIsHidden) != 0 || Load32(data + 208) != kNone || IsOnlyHere(data) || IsOnlyHere(Data(ctx, root)))
        return ctx.r3.u32;
    const uint32_t kind = Call(ctx, base, object_get_network_kind, Load32(data), parent, uint32_t(Load8(data + 282)) >> 1 & 1);
    if (kind == kNone || int32_t(Load32(count)) >= most)
        return ctx.r3.u32;
    Store32(kinds + Load32(count) * 4, kind);
    Store32(objects + Load32(count) * 4, object);
    Store32(count, Load32(count) + 1);
    for (uint32_t child = Load32(data + 12); child != kNone;)
    {
        const uint32_t childData = Data(ctx, child);
        if ((Load32(childData + 4) >> kTakesPart & 1) != 0)
            Call(ctx, base, shared_objects_collect, child, object, uint32_t(most), count, kinds, objects);
        child = Load32(childData + 8);
    }
    return ctx.r3.u32;
})

// Takes a unit away from the player on another console who controls it.
//   In:  r3 the unit
// (name unconfirmed)
H3_REPLACE_INT(823AA5D0, unit_release_from_player, {
    constexpr uint32_t kControlBytes = 144, kControls = 2708;  // in the network's state {the unit, +4, +8}
    constexpr uint32_t kPlayerChanged = 16384;
    const uint32_t unit = ctx.r3.u32;
    GuestFrame frame(ctx, base, 16);
    // Only when several consoles play together, and only if somebody controls the unit
    if (!IsShared(ctx))
        return ctx.r3.u32;
    const uint32_t data = Data(ctx, unit), player = Load32(data + 368);
    if (player == kNone)
        return ctx.r3.u32;
    // Nobody moves it any more: neither in what the network keeps for this player, nor in the unit itself
    const uint32_t control = Load32(kSimulation + 20) + player * kControlBytes + kControls;
    Store32(control, kNone);
    Store32(control + 4, kNone);
    Store32(control + 8, 0);
    Store32(data + 368, kNone);
    // The keys that were held count as released. The other consoles must hear about it
    Call(ctx, base, unit_update_held_flags, unit, 0u);
    Call(ctx, base, object_changed, unit, kPlayerChanged);
    return ctx.r3.u32;
})

// The host tells the other consoles how a part of an object answers to damage (the event "damage section response"): it breaks off,
// explodes or the like. Some answers come later; then the effect that is seen until that moment is told first.
//   In:  r3 the object; r4 which part; r5 which of its answers; r6 isOnlyBefore: only the effect until then, 0: the answer itself
// (name unconfirmed)
H3_REPLACE_INT(823AAFC0, object_tell_damage_answer, {
    constexpr uint32_t kEventBytes = 12, kLongestWait = kNetworkSettings + 1164;
    const uint32_t object = ctx.r3.u32, part = ctx.r4.u32, answer = ctx.r5.u32, isOnlyBefore = ctx.r6.u32;
    GuestFrame frame(ctx, base, 80);
    const uint32_t objects = frame.Address(0), event = frame.Address(8);
    // Not in a film, and only about things that the other consoles know, too
    if (!IsHost(ctx) || IsPlayback(ctx, base) || Call(ctx, base, object_get_own_shared_thing, object, 0u) == kNone)
        return ctx.r3.u32;
    Store32(objects, object);
    Store32(event, part);
    Store32(event + 4, answer);
    Store32(event + 8, isOnlyBefore);
    Call(ctx, base, simulation_event_send, shared_events::kDamageSectionResponse, 1u, objects, kToAll,
        kEventBytes, event, Load32(kLongestWait));
    return ctx.r3.u32;
})

// The host tells the other consoles how a projectile detonated, and what it hit.
//   In:  r3 the projectile; r4 bits: 4 it hit something; r5 the material; r6 where it hit; r7 {the node or -1, +1 the part}; r8 1: in any
//        case
// (name unconfirmed)
H3_REPLACE_INT(823AB290, network_tell_detonation, {
    constexpr uint32_t kHasHit = 4;                                  // one of the bits
    constexpr uint32_t kDetonation = 4, kEventBytes = 56;
    constexpr int32_t kSender = 65536 - 20312;                       // in what the network's state points to
    const uint32_t projectile = ctx.r3.u32, bits = ctx.r4.u32, material = ctx.r5.u32, place = ctx.r6.u32, part = ctx.r7.u32;
    const uint32_t always = ctx.r8.u32;
    GuestFrame frame(ctx, base, 112);
    const uint32_t up = frame.Address(0), event = frame.Address(16);
    if (!IsHost(ctx) || IsPlayback(ctx, base))
        return ctx.r3.u32;
    const uint32_t data = Data(ctx, projectile);
    if (Load32(data + 208) == kNone && !True(always))
        return ctx.r3.u32;
    // {which tag, +4 where, +16 how it is turned, +28 the bits, +32 where it hit, +44 material, +48 1 if a node, +52 which part}
    for (uint32_t i = 0; i < kEventBytes; i += 4)
        Store32(event + i, 0);
    Store32(event, Load32(data));
    Call(ctx, base, object_get_origin, projectile, event + 4);
    Call(ctx, base, object_get_orientation, projectile, event + 16, up);
    Store32(event + 28, bits);
    if ((bits & kHasHit) != 0)
    {
        const bool hasNode = Byte(part) != -1;
        Copy(event + 32, place, 12);
        Store32(event + 44, uint32_t(Short(material)));
        Store8(event + 48, hasNode ? 1 : 0);
        if (hasNode)
            Store32(event + 52, Load8(part + 1));
    }
    const uint32_t network = Load32(kSimulation + 20), state = Load32(network + 8);
    if (state == 7 || state == 8)
        Call(ctx, base, event_make, Load32(network + 4) + uint32_t(kSender), kDetonation, 0u, 0u, kToAll, kEventBytes, event,
             Load32(kNetworkSettings + 1224));
    return ctx.r3.u32;
})

// The host tells the other consoles that a unit gets out of its seat.
//   In:  r3 the unit
// (name unconfirmed)
H3_REPLACE_INT(823AB968, unit_tell_seat_exit, {
    constexpr uint32_t kEventBytes = 8, kLongestWait = kNetworkSettings + 1384;
    const uint32_t unit = ctx.r3.u32;
    GuestFrame frame(ctx, base, 32);
    const uint32_t event = frame.Address(0), objects = frame.Address(8);
    if (!IsHost(ctx) || IsPlayback(ctx, base))
        return ctx.r3.u32;
    // In which vehicle, and in which of its seats? Both must be known
    const uint32_t data = Data(ctx, unit), vehicle = Load32(data + 16);
    const int32_t seat = Short(data + 582);
    if (vehicle == kNone || seat == -1)
        return ctx.r3.u32;
    Store32(event, uint32_t(seat));
    Store32(event + 4, 0);
    // Two things belong to the event: the unit and its vehicle
    Store32(objects, unit);
    Store32(objects + 4, vehicle);
    Call(ctx, base, simulation_event_send, shared_events::kUnitExitVehicle, 2u, objects, kToAll, kEventBytes,
        event, Load32(kLongestWait));
    return ctx.r3.u32;
})

// Tells the other consoles that the trigger of an empty weapon was pulled, so that its click is heard there, too. (The event "weapon empty
// click")
//   In:  r3 the weapon
// (name unconfirmed)
H3_REPLACE_INT(823AC000, weapon_tell_empty_click, {
    constexpr uint32_t kEventBytes = 8, kLongestWait = kNetworkSettings + 1464;
    const uint32_t weapon = ctx.r3.u32;
    GuestFrame frame(ctx, base, 48);
    const uint32_t consoles = frame.Address(0), objects = frame.Address(4), event = frame.Address(8);
    // Only in a real match with several consoles
    if (!IsShared(ctx) || IsPlayback(ctx, base))
        return ctx.r3.u32;
    // Whose weapon is it? One that lies on the ground can't click
    const uint32_t data = Data(ctx, weapon), holder = Load8(data + 353) != 0 ? Load32(data + 364) : kNone;
    Store32(objects, holder);
    if (holder == kNone)
        return ctx.r3.u32;
    // Which of the owner's weapons, and who must hear about it?
    const uint32_t slot = Call(ctx, base, weapon_get_slot_of_owner, weapon);
    if (slot == kNone || !True(Call(ctx, base, object_get_consoles_to_tell, holder, 1u, consoles)))
        return ctx.r3.u32;
    Store32(event, slot);
    Store32(event + 4, Load32(data));
    // How long it may wait comes from the setting of another event (16, a blow begins). The original does so, too
    Call(ctx, base, simulation_event_send, shared_events::kWeaponEmptyClick, 1u, objects, Load32(consoles), kEventBytes, event,
        Load32(kLongestWait));
    return ctx.r3.u32;
})

// For a console that only follows, when its player wants to take something: asks the host where the thing really is (the event "object
// refresh"), if the host's last news are old enough and the thing has moved away from there since.
//   In:  r3 object: the thing: {.., +216 when the host told about it last, or -1, +220 where it was then}
// (name unconfirmed)
H3_REPLACE_INT(823AC9D8, object_ask_for_refresh, {
    constexpr uint32_t kEventBytes = 4, kLongestWait = kNetworkSettings + 1784;
    const uint32_t object = ctx.r3.u32;
    const uint32_t objects = ctx.r1.u32 + 20;  // the first argument's own place on the stack
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 48);
    const uint32_t place = frame.Address(0);
    Store32(objects, object);
    // Only things that belong to the map
    if (!True(Call(ctx, base, object_is_map_variant_placed, object)))
        return ctx.r3.u32;
    const uint32_t data = Data(ctx, object), since = Load32(data + 216), time = TlsSlot(ctx, kGameTime);
    if (since == kNone)
        return ctx.r3.u32;
    // Not too soon after the last news (the time is counted in seconds)
    if (Single(ToReal(Load32(time + 12) - since) * Real(time + 8)) < Real(kNetworkSettings + 3508))
        return ctx.r3.u32;
    // Is it far enough away from the place that the host told? The squares are compared, which saves a root
    const double least = Real(kNetworkSettings + 3512);
    Call(ctx, base, object_get_origin, object, place);
    const double x = Single(Real(place) - Real(data + 220)), z = Single(Real(place + 8) - Real(data + 228));
    const double y = Single(Real(place + 4) - Real(data + 224));
    if (Single(y * y + Single(z * z + Single(x * x))) > Single(least * least))
    {
        // Ask, and don't ask again at once
        Store32(place, 0);
        Call(ctx, base, simulation_event_send, shared_events::kObjectRefresh, 1u, objects, kToAll, kEventBytes, place,
            Load32(kLongestWait));
        Store32(data + 216, Load32(TlsSlot(ctx, kGameTime) + 12));
    }
    return ctx.r3.u32;
})

// Moves an object a bit further toward where the host says that it is, until it is there.
//   In:  r3 the object
// (name unconfirmed)
H3_REPLACE_INT(823ACAF0, object_correct_from_host, {
    constexpr uint32_t kIsCorrected = 1;                 // a bit at +214
    constexpr uint32_t kPlace = 1, kTurn = 2;            // what differs
    const uint32_t object = ctx.r3.u32, data = Data(ctx, object);
    GuestFrame frame(ctx, base, 64);
    const uint32_t difference = frame.Address(0);        // {which parts differ, +4 where the host has it, and how it is turned there}
    if ((Load8(data + 214) & kIsCorrected) == 0)
        return ctx.r3.u32;
    if (Load32(data + 16) != kNone)
    {
        Call(ctx, base, object_correction_forget_position, object);  // it hangs on another one
        return ctx.r3.u32;
    }
    for (uint32_t i = 0; i < 40; i += 4)
        Store32(difference + i, 0);
    Call(ctx, base, object_correction_get, object, difference);
    bool isChanged = false;
    if ((Load32(difference) & kPlace) != 0)
    {
        Call(ctx, base, object_correction_update_position, object, difference);
        isChanged = true;
    }
    if ((Load32(difference) & kTurn) != 0)
    {
        Call(ctx, base, object_correction_update_directions, object, difference);
        isChanged = true;
    }
    if (isChanged)
    {
        Call(ctx, base, object_correction_set, object, difference);
        if (Load32(difference) != 0)
            return ctx.r3.u32;
    }
    Store8(data + 214, Load8(data + 214) & ~kIsCorrected);
    return ctx.r3.u32;
})

// Reads the addresses of up to 16 consoles from a message: a bit for each one that is there, then 6 bytes for each of those.
//   In:  r3 the message's bits; r4 where to put them {the bits, +4 the addresses}
//   Out: r3 = 1 if the message was long enough
// (name unconfirmed)
H3_REPLACE_INT(823AE670, message_read_addresses, {
    constexpr uint32_t kMost = 16, kAddressBytes = 6;
    const uint32_t stream = ctx.r3.u32, out = ctx.r4.u32;
    GuestFrame frame(ctx, base, 64);
    // Read it from the message, each number with as many bits as it was written with
    Store32(out, Call(ctx, base, bitstream_read_bits, stream, kMost));
    for (uint32_t i = 0; i < kMost; ++i)
    {
        // A console that isn't there gets an address of 0
        uint64_t address = 0;
        if ((Load32(out) >> i & 1) != 0)
        {
            Call(ctx, base, bitstream_read_bits_64, stream, kAddressBytes * 8);
            address = ctx.r3.u64;
        }
        // The highest of the 6 bytes comes first
        for (uint32_t byte = 0; byte < kAddressBytes; ++byte)
            Store8(out + 4 + i * kAddressBytes + byte, uint32_t(address >> (40 - byte * 8)) & 0xFF);
    }
    return IsTooLong(stream) ? 0 : 1;
})

// Reads from a message what a console wants to do in the vote or the choice of a team.
//   In:  r3 the message's bits; r4 where to put it {the kind, +4 which player, +8 a name, +20 12 bytes, +32 a byte}
//   Out: r3 = 1 if it makes sense
// (name unconfirmed)
H3_REPLACE_INT(823AE7F8, message_read_player_request, {
    constexpr int32_t kMostPlayers = 16, kKinds = 3, kHasName = 2;
    const uint32_t stream = ctx.r3.u32, out = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    // Read it from the message, each number with as many bits as it was written with
    const uint32_t kind = Call(ctx, base, bitstream_read_bits, stream, 2u);
    Store32(out, kind);
    // Kind 0 is "nothing". For the others: which player it is about (5 bits, one less, so that -1 can be said, too)
    if (kind != 0)
    {
        Store32(out + 4, Call(ctx, base, bitstream_read_bits, stream, 5u) - 1);
        if (Load32(out) == kHasName)
        {
            Call(ctx, base, bitstream_read_point, stream, out + 8, 16u, 0u);
            Call(ctx, base, bitstream_read_raw, stream, out + 20, 96u);
            Store8(out + 32, Call(ctx, base, bitstream_read_bool, stream));
        }
        const int32_t player = int32_t(Load32(out + 4));
        // What comes from another console is never trusted: numbers outside of the tables are refused
        if (player < -1 || player >= kMostPlayers)
            return 0;
    }
    // Was more read than the message has?
    if (IsTooLong(stream))
        return 0;
    const int32_t given = int32_t(Load32(out));
    return given >= 0 && given < kKinds ? 1 : 0;
})

// Reads from a message where a player is and looks, and what that player has.
//   In:  r3 the message's bits; r4 where to put it (124 bytes)
//   Out: r3 = 1 if the message was long enough
// (name unconfirmed)
H3_REPLACE_INT(823AEC78, message_read_player_state, {
    constexpr uint32_t kBits = 20, kDirectionBits = 19;  // of a number and of a direction
    const uint32_t stream = ctx.r3.u32, out = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 32);
    // Read it from the message, each number with as many bits as it was written with
    const auto Read = [&](uint32_t bits) { return Call(ctx, base, bitstream_read_bits, stream, bits); };
    Store32(out, Read(32));
    Store16(out + 4, Read(32));
    Store16(out + 6, Read(32));
    Call(ctx, base, bitstream_read_bits_64, stream, 16u);
    Store8(out + 8, uint32_t(ctx.r3.u64 >> 8) & 0xFF);
    Store8(out + 9, uint32_t(ctx.r3.u64) & 0xFF);
    Store16(out + 10, Read(32));
    Store16(out + 12, Read(32));
    Store32(out + 16, Read(32));
    // Numbers between a lowest one and 1
    const double one = Real(kOne);
    const auto ReadNumber = [&](uint32_t to, double lowest) {
        const uint32_t steps = Read(kBits);
        ctx.f1.f64 = lowest;
        ctx.f2.f64 = one;
        Call(ctx, base, real_dequantize, steps, 0u, 0u, kBits, 1u);
        StoreFloat(out + to, ctx.f1.f64);
    };
    ReadNumber(32, Real(kZero));
    ReadNumber(36, Real(kZero));
    const double minus = Real(0x82032938);  // -1
    ReadNumber(20, minus);
    ReadNumber(24, minus);
    ReadNumber(28, minus);
    for (uint32_t to = 40; to <= 64; to += 12)
        // Three directions, each packed into 19 bits
        Call(ctx, base, vector3d_unpack_19_bits, Read(kDirectionBits), out + to);
    Call(ctx, base, bitstream_read_point, stream, out + 76, 16u, 0u);
    Call(ctx, base, bitstream_read_raw, stream, out + 88, 288u);
    return IsTooLong(stream) ? 0 : 1;
})

// Sends the host what a player here asks for, such as another team.
//   In:  r3 the kind; r4 which player; r5 what: a byte for kind 0, or +4 a number
// (name unconfirmed)
H3_REPLACE_INT(823AF800, network_send_player_request, {
    constexpr uint32_t kRequest = 8, kMostBytes = 128;  // the kind of message
    const uint32_t kind = ctx.r3.u32, player = ctx.r4.u32, what = ctx.r5.u32;
    GuestFrame frame(ctx, base, 336);
    const uint32_t messageAt = frame.Address(0), stream = frame.Address(16), buffer = frame.Address(176);
    // Not in a film, and not where the host only gets the controls of this console
    if (IsPlayback(ctx, base) || KindOfGame(ctx) == h3::native::simulation::kSynchronousClient)
        return ctx.r3.u32;
    Call(ctx, base, bitstream_initialize, stream, buffer, kMostBytes);
    Call(ctx, base, bit_stream_start, stream, 1u);
    // Write it into the message, each number with as many bits as it needs
    Call(ctx, base, bitstream_write_bits, stream, kind, 2u);
    // Write it into the message, each number with as many bits as it needs
    Call(ctx, base, bitstream_write_bits, stream, player & 0xFFFF, 4u);
    if (kind != 0)
        Call(ctx, base, bitstream_write_bits, stream, Load32(what + 4) + 1, 5u);
    else
        Call(ctx, base, bitstream_write_bool, stream, Load8(what));
    Call(ctx, base, bitstream_write_finish, stream);
    const int32_t bits = int32_t(Load32(stream + 24) + Load32(stream + 40)), bytes = int32_t(uint32_t(bits) + 7) / 8;
    if (IsTooLong(stream))
        return ctx.r3.u32;
    // A new message with that {.., +12 where its bytes are}
    const uint32_t network = Load32(kSimulation + 20);
    Store32(messageAt, 0);
    Call(ctx, base, simulation_queue_make_room, network, kRequest, uint32_t(bytes), messageAt);
    const uint32_t message = Load32(messageAt);
    if (message == 0)
        return ctx.r3.u32;
    Call(ctx, base, memory_copy, Load32(message + 12), buffer, uint32_t(bytes));
    Call(ctx, base, simulation_queue_add, network, message);
    return ctx.r3.u32;
})

// Sets, or asks the host for, one of the session's parts: which console something is about, and how it is there.
//   In:  r3 the new value; r4 which console, or -1 for this one
//   Out: r3 = 1 if it is set or on its way
// (name unconfirmed)
H3_REPLACE_INT(823B0CF0, session_set_peer_value, {
    constexpr uint32_t kPart = 6 * 65536 + 10552, kIsAsked = 2;
    const uint32_t value = ctx.r3.u32, console = ctx.r4.u32, session = OpenSession();
    GuestFrame frame(ctx, base, 48);
    const uint32_t request = frame.Address(0);
    if (session == 0 || Load32(session + kSessionState) < 4)
        return 0;
    const uint32_t peers = session + 32, part = session + kSessionParts + kPart;
    uint32_t peer = kNone;
    if (console != kNone)
        peer = Call(ctx, base, session_find_peer_of, peers, console);
    Store32(request, value);
    if (peer == kNone)
        peer = Load32(peers + 19060);
    Store32(request + 4, peer);
    // This console is the host: it sets it itself
    if (True(Call(ctx, base, session_is_established_host, part)))
        return Call(ctx, base, two_numbers_choice_set, part, request);
    if (!True(Call(ctx, base, setting_may_be_asked_for, part)))
        return 0;
    // Otherwise the part notes what to ask for
    const uint32_t bits = Load32(part + 40), functions = Load32(part);
    Store64(part + 52, Load64(request));
    Store32(part + 40, bits | kIsAsked);
    CallIndirect(ctx, base, Load32(functions + 4), part);
    return 1;
})

// Sets the film that the session shows, or asks the host for it.
//   In:  r3 the film (536 bytes)
//   Out: r3 = 1 if it is set or on its way
// (name unconfirmed)
H3_REPLACE_INT(823B1740, session_set_film, {
    // Two of the shared settings of a session: the film that is shown, and the countdown to the start
    constexpr uint32_t kSavedFilm = 3 * 65536 + 784, kCountdown = 6 * 65536 + 2172, kIsAsked = 2;
    constexpr uint32_t kFilmBytes = 536;
    const uint32_t film = ctx.r3.u32;
    GuestFrame frame(ctx, base, 48);
    if (!True(Call(ctx, base, session_is_led_by_this_console)))
        return 0;
    const uint32_t settings = OpenSession() + kSessionParts, setting = settings + kSavedFilm;
    uint32_t isSet = 0;
    if (True(Call(ctx, base, session_is_established_host, setting)))
        isSet = Call(ctx, base, film_choice_set, setting, film);
    else if (True(Call(ctx, base, setting_may_be_asked_for, setting)))
    {
        // Another console is the host: note the wish, and send it there
        Call(ctx, base, memory_copy, setting + 580, film, kFilmBytes);
        const uint32_t bits = Load32(setting + 40), functions = Load32(setting);
        Store32(setting + 40, bits | kIsAsked);
        CallIndirect(ctx, base, Load32(functions + 4), setting);
        isSet = 1;
    }
    // Something else is shown: a countdown to the start that runs is stopped
    const uint32_t isStopped = Call(ctx, base, countdown_set_or_ask, settings + kCountdown, 0u, 0u, 0u, 0u);
    return isStopped & isSet & 0xFF;
})

// Loads the map of the session ahead, and writes down for the other consoles how far that is.
// (name unconfirmed)
H3_REPLACE_INT(823B3190, session_update_map_loading, {
    constexpr uint32_t kHundred = 0x82022BA4;  // 100.0
    constexpr uint32_t kIsConnected = 0x10000;                                 // a bit of the report
    constexpr uint32_t kWantedMap = 0x8273A934;                                // which map the session wants
    constexpr uint32_t kIsReadyFirst = 0x828086B4, kIsReadySecond = 0x828086B5;  // 1 when the map is loaded, for each session
    constexpr uint32_t kMainMenu = 0x10231971;                                 // the number of that map
    constexpr uint32_t kMapNameBytes = 260, kVotes = 6 * 65536 + 7336;
    enum { kLoaded = 1, kLoads = 2, kWaits = 3, kPlays = 4 };                  // what the report says
    enum { kStateLoads = 1, kStateWaits = 3, kStateReady = 4 };                // what map_get_ready_state says
    constexpr uint32_t kHasSaid = 63520;                                       // in the game's state
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 400);
    const uint32_t sessionAt = frame.Address(0), ownChoice = frame.Address(16);
    double progress = Real(kZero);
    uint32_t mapNumber = kNone, loading = 0, votes = 0xFFFF, isReadyAt = 0, hasSession = 0;
    uint64_t gameNumber = ~uint64_t(0);
    Store32(sessionAt, 0);
    const uint32_t state = Load8(kLifeCycle) != 0 ? Load32(kLifeCycle + life_cycle::kState) : 0;
    const bool isConnected = Load8(kSimulation) != 0 && Load8(kSimulation + 3) != 0;
    Store32(kOwnReports + 140, (Load32(kOwnReports + 140) & ~kIsConnected) | (isConnected ? kIsConnected : 0));

    // Which session: the one of the lobby, or the one of the game
    if (state >= life_cycle::kPreGame && state <= life_cycle::kEndGameWriteStats)
    {
        hasSession = Call(ctx, base, party_session_find, sessionAt);
        isReadyAt = kIsReadyFirst;
    }
    else if (state >= life_cycle::kMatchmakingStart && state <= life_cycle::kPostMatch)
    {
        hasSession = Call(ctx, base, network_game_get_session, sessionAt);
        isReadyAt = kIsReadySecond;
    }
    const uint32_t session = Load32(sessionAt), parts = session + kSessionParts;

    // Is this the map that is played now? A choice is {which campaign or -1, +4 the map's number, +8 its name}
    const auto IsPlayed = [&](uint32_t choice) {
        if (!True(Call(ctx, base, game_in_progress)))
            return false;
        const uint32_t game = TlsSlot(ctx, kGame);
        return Load32(game + 44) == Load32(choice) && Load32(game + 48) == Load32(choice + 4) &&
            Call(ctx, base, game_strncmp, choice + 8, game + 52, kMapNameBytes) == 0;
    };
    // Loads the chosen map, or this part of the campaign's level, if it isn't there yet. False if there is nothing to load
    const auto LoadMap = [&](uint32_t choice, uint32_t level) {
        const uint32_t name = choice + 8;
        if (Load32(choice + 4) == kNone || Load8(name) == 0)
            return false;
        mapNumber = Load32(choice + 4);
        Store32(kWantedMap, mapNumber);
        if (IsPlayed(choice))
        {
            progress = Real(kOne);
            loading = kPlays;
            Store8(isReadyAt, 0);
            return false;
        }
        const uint32_t hasNoCampaign = Load32(choice) == kNone ? 1 : 0;
        const uint32_t ready = Call(ctx, base, map_get_ready_state, level, name);
        Call(ctx, base, dialogue_get_line_volume, hasNoCampaign, level, name);
        progress = ctx.f1.f64;
        Store8(isReadyAt, ready == kStateReady ? 1 : 0);
        loading = ready == kStateReady ? kLoaded : ready == kStateLoads ? kLoads : ready == kStateWaits ? kWaits : 0;
        if (ready != kStateLoads && ready != kStateWaits)
            Call(ctx, base, map_request_copy, level, name, 1u);
        return true;
    };
    // While the results of a match are reported, the main menu is loaded already; else what the session has chosen
    const auto LoadChoice = [&] {
        if ((Load32(parts + 296) & 1) == 0)
            return false;
        if (state != life_cycle::kEndGameWriteStats && state != life_cycle::kEndMatchWriteStats)
            return LoadMap(parts + 300, (Load32(parts + 11076) & 1) != 0 ? uint32_t(Load16(parts + 11080)) : kNone);
        Call(ctx, base, memory_fill, ownChoice, 0u, 256u);
        Store32(ownChoice, kNone);
        Store32(ownChoice + 4, kMainMenu);
        Call(ctx, base, map_get_file_name, kNone, kMainMenu, ownChoice + 8, 128u);
        return LoadMap(ownChoice, kNone);
    };

    const uint32_t sessionState = True(hasSession) && session != 0 ? Load32(session + kSessionState) : 0;
    if (sessionState >= 4 && sessionState < 10)
    {
        if (!LoadChoice())
        {
            Store32(kOwnReports + 1752, kNone);
            Store16(kOwnReports + 1886, 0);
        }
        if ((Load32(parts + kVotes) & 1) != 0)
            votes = Load16(parts + kVotes + 4);
    }
    // The number of the game that is played now
    if (const uint32_t game = TlsSlot(ctx, kGame); game != 0 && Load8(game + kHasSaid) != 0 && Load8(game) == 0 && Load8(game + 1) != 0)
        if (Load32(game + 16) != 3)
            gameNumber = Load64(game + 24);
    const int32_t percent = ppc::Fctiwz(Single(progress * Real(kHundred)));
    Store32(kOwnReports + 156, mapNumber);
    Store32(kOwnReports + 160, loading);
    Store32(kOwnReports + 164, uint32_t(percent));
    Store16(kOwnReports + 168, votes);
    Store64(kOwnReports + 1744, gameNumber);
    return ctx.r3.u32;
})

// Notes for one of this console's four users why they can't join the session, for the text that they see.
//   In:  r3 which user; r4 the network's reason
// (name unconfirmed)
H3_REPLACE_INT(823B37E0, user_note_join_failure, {
    constexpr uint32_t kUserBytes = 392;
    // Why a console isn't let in, as the network says it, and what the user is told (see sign_in_messages_update)
    enum Reason : uint32_t { kIsFull = 7, kTooManyAtOneConsole = 8, kMatchmaking = 18, kOnlyInvited = 20, kFilm = 28, kCampaign = 29,
                             kChangedMap = 30 };
    enum State : uint32_t { kNeedsPermission = 3, kContentForbidden = 4, kFailed = 5, kInMatchmaking = 6, kInTheater = 7, kInCampaign = 8,
                            kGameFull = 9, kNoSplitScreen = 10 };
    const uint32_t user = kOwnUsers + ctx.r3.u32 * kUserBytes;
    uint32_t state = kFailed;
    // All reasons without a text of their own count as "failed"
    switch (ctx.r4.u32)
    {
    case kIsFull: state = kGameFull; break;
    case kTooManyAtOneConsole: state = kNoSplitScreen; break;
    case kMatchmaking: state = kInMatchmaking; break;
    case kOnlyInvited: state = kNeedsPermission; break;
    case kFilm: state = kInTheater; break;
    case kCampaign: state = kInCampaign; break;
    case kChangedMap: state = kContentForbidden; break;
    default: break;
    }
    Store32(user, state);
    return ctx.r3.u32;
})
