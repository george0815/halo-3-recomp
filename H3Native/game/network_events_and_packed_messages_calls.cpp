// Functions that tell the other consoles of a network game what happens, that correct the places of characters, and that write numbers
// into messages.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "cseries/whole_numbers.h"
#include "cseries/bit_streams.h"
#include "game/forge.h"
#include "game/game_state_layout.h"
#include "game/state_pieces.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/shared_things_names.h"
#include "types/simulation_kinds.h"
#include "types/variables_levels.h"
#include "types/variables_network.h"
#include "types/variables_program.h"

#include <bit>
#include <cmath>
#include <cstdint>

H3_GAME_FUNCTION(820807A0, game_is_playback);
H3_GAME_FUNCTION(82085528, datum_delete);
H3_GAME_FUNCTION(8209A080, object_get_origin);
H3_GAME_FUNCTION(8209BC18, bsp3d_find_leaf);
H3_GAME_FUNCTION(8209D0D0, matrix3x3_from_quaternion);
H3_GAME_FUNCTION(820A2B80, real_quantize);
H3_GAME_FUNCTION(820ADE58, matrix4x3_transform_point);
H3_GAME_FUNCTION(820DB610, matrix3x3_to_quaternion);
H3_GAME_FUNCTION(820F25A0, matrix4x3_inverse);
H3_GAME_FUNCTION(820F26B0, quaternion_get_axis_angle);
H3_GAME_FUNCTION(8210FCB0, quaternion_interpolate);
H3_GAME_FUNCTION(8210FD50, quaternion_normalize);
H3_GAME_FUNCTION(82122D10, structure_bsp_get_resources);
H3_GAME_FUNCTION(82183EF0, crc_checksum_buffer);
H3_GAME_FUNCTION(8219E068, point_pack);
H3_GAME_FUNCTION(8219E0F0, point_unpack);
H3_GAME_FUNCTION(8219E158, box_grow_by_box);
H3_GAME_FUNCTION(8219F058, sha1_make);
H3_GAME_FUNCTION(8219F1D0, signature_is_right);
H3_GAME_FUNCTION(821D6BB0, shared_buffer_clear_part);
H3_GAME_FUNCTION(82220D10, fractions_are_same_when_packed);
H3_GAME_FUNCTION(82220E68, velocities_are_same_when_packed);
H3_GAME_FUNCTION(82221228, bitstream_write_memory);
H3_GAME_FUNCTION(82221398, bitstream_write_bool);
H3_GAME_FUNCTION(82221480, bitstream_write_bits);
H3_GAME_FUNCTION(82221768, bitstream_read_bits);
H3_GAME_FUNCTION(8229F810, engine_get_shared_object);
H3_GAME_FUNCTION(8229F860, engine_get_shared_player_object);
H3_GAME_FUNCTION(822A01F8, game_event_find_receivers);
H3_GAME_FUNCTION(822AFB18, vector3d_pack_19_bits);
H3_GAME_FUNCTION(823A94C8, object_player_is_here_on_client);
H3_GAME_FUNCTION(823A9638, object_get_consoles_to_tell);
H3_GAME_FUNCTION(823ACD80, object_correction_get);
H3_GAME_FUNCTION(823ACFF8, object_correction_set);
H3_GAME_FUNCTION(823ADBD8, bitstream_write_point);
H3_GAME_FUNCTION(823AE060, player_controls_are_nearly_equal);
H3_GAME_FUNCTION(823AEE70, level_get_box);
H3_GAME_FUNCTION(823AEF18, point_is_inside_level);
H3_GAME_FUNCTION(823AF0D0, table384_new);
H3_GAME_FUNCTION(823AF138, simulation_entity_get_object);
H3_GAME_FUNCTION(823C8638, bitstream_write_player_properties);
H3_GAME_FUNCTION(823C8C80, bitstream_write_player_choices);
H3_GAME_FUNCTION(823D1EC8, shared_thing_make_for_entry);
H3_GAME_FUNCTION(823D2050, shared_thing_tell_change);
H3_GAME_FUNCTION(823D20F0, shared_object_release);
H3_GAME_FUNCTION(823D6A00, update_messages_are_equal);
H3_GAME_FUNCTION(82409838, shared_object_set_up);
H3_GAME_FUNCTION(8240A4D8, simulation_event_send);
H3_GAME_FUNCTION(8240A6C8, network_event_send_to_player);
H3_GAME_FUNCTION(8240A800, network_event_send_to_players);
H3_GAME_FUNCTION(8240FF80, player_motions_are_equal);
H3_GAME_FUNCTION(8241C560, event_make);
H3_GAME_FUNCTION(8258E090, memory_copy);
H3_GAME_FUNCTION(8258E5C0, memory_fill);  // memset

namespace
{
    using namespace h3::native::objects::call_helpers;
    using namespace h3::native::game::state_pieces;
    using namespace h3::native::cseries::bit_streams;
    namespace world_kinds = h3::native::simulation_world;
    namespace simulation = h3::native::simulation;
    using namespace h3::native::cseries::whole_numbers;
    using namespace h3::native::vars;
    namespace objects = h3::native::objects;
    namespace forge = h3::native::game::forge;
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

    // Where the addresses of some of the game's tables are in the thread's list

    // Places in the game's memory
    constexpr uint32_t kMinusHalfTurn = 0x82000C20;  // -3.14159
    constexpr uint32_t kPositionIsNear = 0x82022838;  // 0.05: nearer than this (15 cm), the place counts as reached
    constexpr uint32_t kMostSpeed = 0x82022BBC;  // the fastest one, 15
    constexpr uint32_t kAngleIsNear = 0x8202490C;  // 0.0001: a smaller difference counts as reached
    constexpr uint32_t kFullTurn = 0x820249C8;  // a full turn in radians, 6.28319
    constexpr uint32_t kHalfTurn = 0x82024F00;  // 3.14159
    constexpr uint32_t kFixedBoxes = 0x820270D0;  // some boxes of fixed sizes (24 bytes each)
    constexpr uint32_t kPositionNewPart = 0x820271B8;  // 0.45: how much of the right place goes into each step ..
    constexpr uint32_t kDirectionPart = 0x820271BC;  // 0.35: how far the directions turn in each step
    constexpr uint32_t kMinusOne = 0x82032938;  // -1.0
    constexpr uint32_t kLeastSpeed = 0x820334A8;  // the slowest speed that is packed, 0.01
    constexpr uint32_t kPositionOldPart = 0x8205866C;  // 0.55: .. and how much of the shown one stays
    constexpr uint32_t kEmptyBox = 0x827C5D34;  // a box with nothing in it
    constexpr uint32_t kNeighborSteps = 0x827C6060;  // fourteen small steps to the sides, up and down (12 bytes each)
    constexpr uint32_t kWaitOfAttached = 0x82808C5C;  // how long the event "projectile-attached" (3) may wait until it is dropped; 20 bytes for each
    constexpr uint32_t kWaitOfImpact = 0x82808C84;  // the same for "projectile-impact-effect" (5)
    constexpr uint32_t kWaitOfObjectImpact = 0x82808C98;  // the same for "projectile-object-impact-effect" (6)
    constexpr uint32_t kWaitOfGameEngine = 0x82808CAC;  // the same for "game-engine" (7)
    constexpr uint32_t kWaitOfBoarding = 0x82808CC0;  // the same for "unit-board-vehicle" (8)
    constexpr uint32_t kWaitOfPickup = 0x82808CD4;  // the same for "unit-pickup" (9)
    constexpr uint32_t kWaitOfWeaponEffect = 0x82808CE8;  // the same for "weapon-effect" (10)
    constexpr uint32_t kWaitOfMeleeBegin = 0x82808D60;  // the same for "unit-melee-initiate" (16)
    constexpr uint32_t kWaitOfWeaponPickup = 0x82808D74;  // the same for "weapon-pickup" (17)
    constexpr uint32_t kWaitOfMeleeDamage = 0x82808E00;  // the same for "unit-melee-damage" (24)
    constexpr uint32_t kWaitOfMeleeClang = 0x82808E14;  // the same for "unit-melee-clang" (25)
    constexpr uint32_t kWaitOfRespawnWish = 0x82808E50;  // the same for "player-respawn-request" (28)
    constexpr uint32_t kWaitOfEditorWish = 0x82808EB4;  // the same for "player-editor-request" (33)
}

// At the start of a match on a network: creates the thing with which the points of all players are shared with the other consoles.
//   Out: r3 = a leftover
// (name unconfirmed)
H3_REPLACE_INT(823A9970, game_statistics_share, {
    GuestFrame frame(ctx, base, 16);
    const uint32_t gameKind = Load8(TlsSlot(ctx, kGame) + 20);
    // How the consoles work together: 4 and 5 are a client and the host of a multiplayer game over the network. Only the host goes on
    if (Signed8(gameKind) == 2 || Signed8(gameKind) == 4)
        return ctx.r3.u32;
    if (!((Signed8(gameKind) - 4) <= 1))
        return ctx.r3.u32;
    // Everything that is shared has an entry of 16 bytes: {.., +4 the number that the network gives it, +8 the object, or -1}
    const uint32_t thing = Call(ctx, base, table384_new);
    Store32(TlsSlot(ctx, tls::kGameEngineGlobals) + 48, thing);
    Store32(TlsElement(ctx, tls::kNetworkEntities, thing, 16) + 8, kNone);
    const uint32_t isFilm = Call(ctx, base, game_is_playback);
    // In a film nobody else listens, so the entry is enough
    if (True(isFilm))
        return isFilm;
    // 11 is the kind "statistics"
    const uint32_t shared = Call(ctx, base, shared_thing_make_for_entry, 11u, 0u, thing);
    if (shared == kNone)
        return shared;
    return Call(ctx, base, shared_object_set_up, Load32(Load32(kSimulationWorld) + 4) + 4248, shared);
})

// At the end of a match on a network: deletes the thing with which the points were shared.
//   Out: r3 = a leftover
// (name unconfirmed)
H3_REPLACE_INT(823A9B20, game_statistics_stop_sharing, {
    GuestFrame frame(ctx, base, 32);
    const uint32_t gameKind = Load8(TlsSlot(ctx, kGame) + 20);
    // Only the host of a multiplayer game over the network (5) has shared anything
    if (Signed8(gameKind) == 2 || Signed8(gameKind) == 4)
        return ctx.r3.u32;
    if (!((Signed8(gameKind) - 4) <= 1))
        return ctx.r3.u32;
    const uint32_t thing = Call(ctx, base, engine_get_shared_object);
    uint32_t left = thing;
    if (thing != kNone)
    {
        const uint32_t isFilm = Call(ctx, base, game_is_playback);
        // First take it away from the network, then delete the entry. In a film it was never given to the network
        if (!True(isFilm))
        {
            const uint32_t shared = Load32(TlsElement(ctx, tls::kNetworkEntities, thing, 16) + 4);
            if (shared != kNone)
                Call(ctx, base, shared_object_release, shared);
        }
        left = Call(ctx, base, datum_delete, TlsSlot(ctx, tls::kNetworkEntities), thing);
    }
    // +48 is where the match notes the entry
    Store32(TlsSlot(ctx, tls::kGameEngineGlobals) + 48, kNone);
    return left;
})

// Shares one part of a level that was changed in Forge with the other consoles. Such a level is told in 80 parts, because it is too large for
// one message.
//   In:  r3 part: the number of the part
//   Out: r3 = a leftover
// (name unconfirmed)
H3_REPLACE_INT(823A9C10, map_variant_share_part, {
    const uint32_t part = ctx.r3.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t thing = Call(ctx, base, table384_new);
    // The match notes the 80 entries from +0xDFC4 on; each entry knows at +8 which part it is
    Store32(((part + 0x37F1) << 2) + TlsSlot(ctx, tls::kGameEngineGlobals), thing);
    Store32(TlsElement(ctx, tls::kNetworkEntities, thing, 16) + 8, part);
    const uint32_t isFilm = Call(ctx, base, game_is_playback);
    // In a film nobody else listens
    if (True(isFilm))
        return isFilm;
    // 13 is the kind "map-variant"
    const uint32_t shared = Call(ctx, base, shared_thing_make_for_entry, 13u, 0u, thing);
    if (shared == kNone)
        return shared;
    return Call(ctx, base, shared_object_set_up, Load32(Load32(kSimulationWorld) + 4) + 4248, shared);
})

// At the end of a match on a network: deletes all things with which a changed level was shared.
//   In:  r3 leftover: only returned
//   Out: r3 = a leftover
// (name unconfirmed)
H3_REPLACE_INT(823A9DD0, map_variant_stop_sharing, {
    const uint32_t leftover = ctx.r3.u32;
    GuestFrame frame(ctx, base, 64);
    constexpr uint32_t kParts = 80, kPartsInGlobals = 0xDFC4;
    // Only the host of a multiplayer game over the network has shared anything
    if (Load8(TlsSlot(ctx, kGame) + 20) != simulation::kHost)
        return leftover;
    uint32_t last = leftover;
    for (uint32_t i = 0; i < kParts; ++i)
    {
        const uint32_t thing = Load32(TlsSlot(ctx, tls::kGameEngineGlobals) + kPartsInGlobals + i * 4);
        if (thing != kNone)
        {
            // First take it away from the network, then delete the entry. In a film it was never given to the network
            if (!True(Call(ctx, base, game_is_playback)))
                if (const uint32_t shared = Load32(TlsElement(ctx, tls::kNetworkEntities, thing, 16) + 4); shared != kNone)
                    Call(ctx, base, shared_object_release, shared);
            last = Call(ctx, base, datum_delete, TlsSlot(ctx, tls::kNetworkEntities), thing);
        }
        Store32(TlsSlot(ctx, tls::kGameEngineGlobals) + kPartsInGlobals + i * 4, kNone);
    }
    return last;
})

// At the start of a match on a network: creates the thing with which the state of one player in the match (the team, whether they live ..) is
// shared with the other consoles.
//   In:  r3 part: the number of the player
//   Out: r3 = a leftover
// (name unconfirmed)
H3_REPLACE_INT(823A9ED0, game_player_state_share, {
    const uint32_t part = ctx.r3.u32;
    GuestFrame frame(ctx, base, 32);
    const uint32_t gameKind = Load8(TlsSlot(ctx, kGame) + 20);
    // Only the host of a multiplayer game over the network (5) shares it
    if (Signed8(gameKind) == 2 || Signed8(gameKind) == 4)
        return part;
    if (!((Signed8(gameKind) - 4) <= 1))
        return part;
    const uint32_t thing = Call(ctx, base, table384_new);
    // The match notes the entries of its players from +52 on
    Store32(((Signed16(part) + 13) << 2) + TlsSlot(ctx, tls::kGameEngineGlobals), thing);
    Store32(TlsElement(ctx, tls::kNetworkEntities, thing, 16) + 8, kNone);
    const uint32_t isFilm = Call(ctx, base, game_is_playback);
    // In a film nobody else listens
    if (True(isFilm))
        return isFilm;
    // 10 is the kind "game-engine-player"
    const uint32_t shared = Call(ctx, base, shared_thing_make_for_entry, 10u, 0u, thing);
    if (shared == kNone)
        return shared;
    return Call(ctx, base, shared_object_set_up, Load32(Load32(kSimulationWorld) + 4) + 4248, shared);
})

// At the end of a match on a network: deletes the thing with which the state of one player in the match was shared.
//   In:  r3 part: the number of the player
//   Out: r3 = a leftover
// (name unconfirmed)
H3_REPLACE_INT(823AA0A0, game_player_state_stop_sharing, {
    const uint32_t part = ctx.r3.u32;
    GuestFrame frame(ctx, base, 32);
    const uint32_t gameKind = Load8(TlsSlot(ctx, kGame) + 20);
    // Only the host of a multiplayer game over the network (5) has shared anything
    if (Signed8(gameKind) == 2 || Signed8(gameKind) == 4)
        return part;
    if (!((Signed8(gameKind) - 4) <= 1))
        return part;
    const uint32_t thing = Call(ctx, base, engine_get_shared_player_object, part);
    uint32_t left = thing;
    if (thing != kNone)
    {
        const uint32_t isFilm = Call(ctx, base, game_is_playback);
        // First take it away from the network, then delete the entry. In a film it was never given to the network
        if (!True(isFilm))
        {
            const uint32_t shared = Load32(TlsElement(ctx, tls::kNetworkEntities, thing, 16) + 4);
            if (shared != kNone)
                Call(ctx, base, shared_object_release, shared);
        }
        left = Call(ctx, base, datum_delete, TlsSlot(ctx, tls::kNetworkEntities), thing);
    }
    // The match notes the entries of its players from +52 on
    Store32(((Signed16(part) + 13) << 2) + TlsSlot(ctx, tls::kGameEngineGlobals), kNone);
    return left;
})

// Tells the other consoles about one kind of change of an object, if the object is shared with them.
//   In:  r3 the object
//   Out: r3 = a leftover
// (name unconfirmed)
H3_REPLACE_INT(823AA418, object_tell_change_kind_2, {
    const uint32_t object = ctx.r3.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t gameKind = Load8(TlsSlot(ctx, kGame) + 20);
    // Only the host of a multiplayer game over the network (5) tells the others
    if (!((Signed8(gameKind) - 4) <= 1))
        return object;
    if (Signed8(gameKind) == 2 || Signed8(gameKind) == 4)
        return object;
    const uint32_t isFilm = Call(ctx, base, game_is_playback);
    if (True(isFilm))
        return isFilm;
    // +208 is the object's entry among the shared things; without one, the other consoles don't know the object
    const uint32_t thing = Load32(Data(ctx, object) + 208);
    if (thing == kNone)
        return isFilm;
    const uint32_t shared = Load32(TlsElement(ctx, tls::kNetworkEntities, thing, 16) + 4);
    if (shared == kNone)
        return shared;
    // The changes are one bit each; this one is bit 1. What it stands for depends on the kind of object
    return Call(ctx, base, shared_thing_tell_change, shared, 0u, 2u);
})

// Sends an event of the match, such as "a player got a point", to all consoles that shall show it.
//   In:  r3 event: the event (40 bytes)
//   Out: r3 = a leftover
H3_REPLACE_INT(823AA7F8, game_event_tell_players, {
    const uint32_t event = ctx.r3.u32;
    GuestFrame frame(ctx, base, 144);
    constexpr uint32_t kEventBytes = 40, kGameEngineEvent = 7;
    // Only the host of a multiplayer game over the network tells the others
    if (Load8(TlsSlot(ctx, kGame) + 20) != simulation::kHost)
        return event;
    const uint32_t isFilm = Call(ctx, base, game_is_playback);
    if (True(isFilm))
        return isFilm;
    // Send a copy, because some of its numbers must be changed
    const uint32_t countAt = frame.Address(0), copy = frame.Address(16), receivers = frame.Address(64);
    Copy(copy, event, kEventBytes);
    // +12, +16 and +24 are players. Only their places are sent: the upper half of the number counts how often a place was used
    // again, and that may be different on the other consoles
    for (const uint32_t at : {12u, 16u, 24u})
        if (const uint32_t player = Load32(copy + at); player != kNone)
            Store32(copy + at, player & 0xFFFF);
    // Who must hear of it? Some events are only for one team or one player
    Store32(countAt, 0);
    const uint32_t last = Call(ctx, base, game_event_find_receivers, event, receivers, 0u, countAt);
    const uint32_t count = Load32(countAt);
    if (int32_t(count) <= 0)
        return last;
    return Call(ctx, base, network_event_send_to_players, kGameEngineEvent, 0u, 0u, receivers, count, 0u, copy, Load32(kWaitOfGameEngine));
})

// Tells the other consoles to show an effect of a weapon at a place, for example at a flag that goes home (the event "weapon-effect").
//   In:  r3 object: the weapon or flag
//        r4 position: the place
//        r5 number: which effect; the flag gives 1 when it goes home by itself
//   Out: r3 = a leftover
// (name unconfirmed)
H3_REPLACE_INT(823AAE90, weapon_tell_effect_at_place, {
    const uint32_t object = ctx.r3.u32, position = ctx.r4.u32, number = ctx.r5.u32;
    GuestFrame frame(ctx, base, 80);
    const uint32_t gameKind = Load8(TlsSlot(ctx, kGame) + 20);
    // Only the host of a multiplayer game over the network (5) tells the others
    if (!((Signed8(gameKind) - 4) <= 1))
        return object;
    if (Signed8(gameKind) == 2 || Signed8(gameKind) == 4)
        return object;
    const uint32_t isFilm = Call(ctx, base, game_is_playback);
    if (True(isFilm))
        return isFilm;
    const uint32_t data = Data(ctx, object);
    // +208 is the object's entry among the shared things; without one, the other consoles don't know it
    if (Load32(data + 208) == kNone)
        return isFilm;
    // Only weapons whose tag says so at +1028 (what the number means isn't known)
    if (Load16(TagData(Load32(data)) + 1028) != 1)
        return isFilm;
    // The event: {which effect, the place}
    Store32(frame.Address(0), object);
    Store32(frame.Address(20), 0);
    Store32(frame.Address(24), 0);
    Store32(frame.Address(28), 0);
    const uint32_t x = Load32(position);
    const uint32_t importance = Load32(kWaitOfWeaponEffect);
    Store32(frame.Address(16), number);
    Store32(frame.Address(20), x);
    Store32(frame.Address(24), Load32(position + 4));
    Store32(frame.Address(28), Load32(position + 8));
    return Call(ctx, base, simulation_event_send, 10u, 1u, frame.Address(0), kNone, 16u, frame.Address(16), importance);
})

// Tells the other consoles that a thrown thing, such as a sticky grenade, is stuck to something. The place is given relative to the part
// to which it sticks.
//   In:  r3 projectile: the thrown thing
//        r4 target: what it sticks to, or kNone
//        r5 node: which part of it
//        r6 position: the place
//        r7 direction: its direction, or 0
//   Out: r3 = a leftover
H3_REPLACE_INT(823AB0A8, projectile_tell_stick, {
    const uint32_t projectile = ctx.r3.u32, target = ctx.r4.u32, node = ctx.r5.u32, position = ctx.r6.u32, direction = ctx.r7.u32;
    GuestFrame frame(ctx, base, 128);
    constexpr uint32_t kProjectileAttached = 3, kEventSize = 28;
    // Only the host of a network game tells the others
    if (Load8(TlsSlot(ctx, kGame) + 20) != simulation::kHost)
        return projectile;
    const uint32_t isFilm = Call(ctx, base, game_is_playback);
    if (True(isFilm) || Load32(Data(ctx, projectile) + 208) == kNone)
        return isFilm;
    const uint32_t things = frame.Address(0), event = frame.Address(16), inverse = frame.Address(48);
    // {+0 (byte) it sticks to an object, +4 which part of it, +8 0, +12 the place, +24 the direction, or -1}
    SetToZero(event + 4, 24);
    uint32_t knownThing = target;
    uint32_t knownNode = node;
    if (target != kNone)
    {
        const uint32_t data = Data(ctx, target);
        // The other consoles don't know this thing: take the character who carries it
        if (Load32(data + 208) == kNone)
        {
            const uint32_t carrier = Load32(data + 16);
            if (carrier != kNone && Load8(ObjectEntry(ctx, carrier) + 3) == 0)
            {
                knownThing = carrier;
                knownNode = Signed8(Load8(data + 20));
            }
        }
    }
    Store32(things, projectile);
    Store32(things + 4, knownThing);
    Store32(event + 4, Signed16(knownNode));
    Store8(event, knownThing != kNone ? 1 : 0);
    if (knownThing != kNone)
    {
        // The place as seen from the part of the target
        const uint32_t data = Data(ctx, knownThing);
        Call(ctx, base, matrix4x3_inverse, data + SignedShort(data + 316) + Signed16(knownNode) * 52, inverse);
        Call(ctx, base, matrix4x3_transform_point, inverse, position, event + 12);
        Store32(event + 8, 0);
    }
    else
    {
        // It sticks to the level: the place as it is
        Copy(event + 12, position, 12);
    }
    Store32(event + 24, direction != 0 ? Load32(direction) : kNone);
    return Call(ctx, base, simulation_event_send, kProjectileAttached, 2u, things, kNone, kEventSize, event, Load32(kWaitOfAttached));
})

// Tells the other consoles that a shot has hit something, so that they show the same effect.
//   In:  r3 isSpecial: a number that is handed on
//        r4 projectile: the shot
//        r7 direction: the direction of the shot
//        r8 hit: what it has hit: +0 the kind, +8 the place, +60 the object, +66 the part of it
//        r9 kind: a number that is handed on
//   Out: r3 = a leftover
// (name unconfirmed)
H3_REPLACE_INT(823AB458, weapon_tell_projectile_hit, {
    const double fraction2 = ctx.f2.f64;
    const double fraction1 = ctx.f1.f64;
    const uint32_t isSpecial = ctx.r3.u32, projectile = ctx.r4.u32, direction = ctx.r7.u32, hit = ctx.r8.u32, kind = ctx.r9.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 224);
    constexpr uint32_t kProjectileHitsObject = 6, kProjectileHitsLevel = 5, kObject = 4, kObjectSize = 68, kLevelSize = 56;
    // Only the host of a network game tells the others
    if (Load8(TlsSlot(ctx, kGame) + 20) != simulation::kHost)
        return isSpecial;
    const uint32_t isFilm = Call(ctx, base, game_is_playback), data = Data(ctx, projectile);
    if (True(isFilm) || Load32(data + 208) == kNone)
        return isFilm;
    // The event: {the shot's tag, two fractions, +12 its direction, +24 the place, +36 the surface, +48 its material, +52 (byte) kind}, and only
    // for an object {+56 (byte) special, +60 the part that was hit, +64 whether it is a character}
    const auto Describe = [&](uint32_t event, uint32_t size)
    {
        Call(ctx, base, memory_fill, event + 4, 0u, size - 4);
        Store32(event, Load32(data));
        StoreFloat(event + 4, fraction1);
        StoreFloat(event + 8, fraction2);
        Copy(event + 12, direction, 12);
        Copy(event + 36, hit + 36, 12);
        Store32(event + 48, SignedShort(hit + 32));
        Store8(event + 52, kind);
    };
    const uint32_t target = Load32(hit + 60);
    // Was it an object that the others know?
    if (Load32(hit) == kObject && target != kNone && Load32(Data(ctx, target) + 208) != kNone)
    {
        const uint32_t targetAt = frame.Address(0), inverse = frame.Address(16), event = frame.Address(80);
        const uint32_t part = SignedShort(hit + 66), targetData = Data(ctx, target);
        Describe(event, kObjectSize);
        Store32(targetAt, target);
        Store8(event + 56, isSpecial);
        Store32(event + 60, part);
        Store32(event + 64, Load8(ObjectEntry(ctx, target) + 3) == 0 ? 1 : 0);
        // The place as seen from the part that was hit. Each part has a matrix of 52 bytes; turned around, it leads from the level into the part
        Call(ctx, base, matrix4x3_inverse, targetData + SignedShort(targetData + 316) + part * 52, inverse);
        Call(ctx, base, matrix4x3_transform_point, inverse, hit + 8, event + 24);
        return Call(ctx, base, simulation_event_send, kProjectileHitsObject, 1u, targetAt, kNone, kObjectSize, event, Load32(kWaitOfObjectImpact));
    }
    // Otherwise the place in the level
    const uint32_t event = frame.Address(16), world = Load32(kSimulationWorld), worldKind = Load32(world + 8);
    Describe(event, kLevelSize);
    Copy(event + 24, hit + 8, 12);
    // There are shared events only in a match over the network
    if (!h3::native::simulation_world::IsDistributed(worldKind))
        return event + 4;
    return Call(ctx, base, event_make, Load32(world + 4) + 0xB0A8, kProjectileHitsLevel, 0u, 0u, kNone, kLevelSize, event, Load32(kWaitOfImpact));
})

// Tells the console of a player that the character has picked up a grenade, so that the message appears there.
//   In:  r3 unit: the player's character
//        r4 tag: the kind of grenade
//   Out: r3 = a leftover
H3_REPLACE_INT(823AB838, player_tell_picked_up_grenade, {
    const uint32_t unit = ctx.r3.u32, tag = ctx.r4.u32;
    GuestFrame frame(ctx, base, 64);
    if (unit == kNone)
        return unit;
    if (tag == kNone)
        return unit;
    const uint32_t player = Load32(Data(ctx, unit) + 380);
    // +380 is the player who plays this character; the computer's characters get no message
    if (player == kNone)
        return unit;
    // The event "unit-pickup": {+0 (2 bytes) what it is, 2 a grenade, +4 its tag}
    Store32(frame.Address(0), unit);
    Store32(frame.Address(12), 0);
    Store32(frame.Address(16), 0);
    const uint32_t importance = Load32(kWaitOfPickup);
    Store32(frame.Address(12), tag);
    Store16(frame.Address(8), 2);
    return Call(ctx, base, network_event_send_to_player, 9u, 0u, frame.Address(0), player, 0u, frame.Address(8), importance);
})

// Tells the console of a player that the character has picked up a piece of equipment, so that the message appears there.
//   In:  r3 unit: the player's character
//        r4 tag: the kind of equipment
//   Out: r3 = a leftover
H3_REPLACE_INT(823AB8D0, player_tell_picked_up_equipment, {
    const uint32_t unit = ctx.r3.u32, tag = ctx.r4.u32;
    GuestFrame frame(ctx, base, 64);
    if (unit == kNone)
        return unit;
    if (tag == kNone)
        return unit;
    const uint32_t player = Load32(Data(ctx, unit) + 380);
    // +380 is the player who plays this character; the computer's characters get no message
    if (player == kNone)
        return unit;
    // The event "unit-pickup": {+0 (2 bytes) what it is, 3 equipment, +4 its tag}
    Store32(frame.Address(0), unit);
    Store32(frame.Address(12), 0);
    Store32(frame.Address(16), 0);
    const uint32_t importance = Load32(kWaitOfPickup);
    Store32(frame.Address(12), tag);
    Store16(frame.Address(8), 3);
    return Call(ctx, base, network_event_send_to_player, 9u, 0u, frame.Address(0), player, 0u, frame.Address(8), importance);
})

// Tells the other consoles that a character begins to throw out the driver of a vehicle.
//   In:  r3 unit: the character
//   Out: r3 = a leftover
H3_REPLACE_INT(823ABA70, unit_tell_boarding, {
    const uint32_t unit = ctx.r3.u32;
    GuestFrame frame(ctx, base, 48);
    const uint32_t gameKind = Load8(TlsSlot(ctx, kGame) + 20);
    // Only the host of a multiplayer game over the network (5) tells the others
    if (!((Signed8(gameKind) - 4) <= 1))
        return unit;
    if (Signed8(gameKind) == 2 || Signed8(gameKind) == 4)
        return unit;
    const uint32_t isFilm = Call(ctx, base, game_is_playback);
    if (True(isFilm))
        return isFilm;
    const uint32_t data = Data(ctx, unit);
    // +16 is what the character sits in, +582 which seat
    const uint32_t vehicle = Load32(data + 16);
    if (vehicle == kNone)
        return isFilm;
    const uint32_t seat = SignedShort(data + 582);
    if (seat == kNone)
        return isFilm;
    // The event 8, "unit-board-vehicle", has two objects and the seat
    Store32(frame.Address(8), unit);
    Store32(frame.Address(12), vehicle);
    Store32(frame.Address(0), seat);
    return Call(ctx, base, simulation_event_send, 8u, 2u, frame.Address(8), kNone, 4u, frame.Address(0), Load32(kWaitOfBoarding));
})

// Tells the other consoles that a character hits with the weapon.
//   In:  r3 unit: the character
//        r4 target
//        r5 animation: which animation
//        r6 how: the kind of hit, 0 to 2
//   Out: r3 is a leftover, which nobody uses
H3_REPLACE_INT(823ABC40, unit_tell_melee, {
    const uint32_t unit = ctx.r3.u32, target = ctx.r4.u32, animation = ctx.r5.u32, how = ctx.r6.u32;
    constexpr uint32_t kLastOfHost = 1, kLastKind = 2, kEventSize = 4;
    GuestFrame frame(ctx, base, 64);
    // Only in a game over the network in which the host decides, and not in a film
    const uint32_t role = Load8(TlsSlot(ctx, kGame) + 20);
    if (role != simulation::kClient && role != simulation::kHost)
        return unit;
    const uint32_t isFilm = Call(ctx, base, game_is_playback);
    if (True(isFilm))
        return isFilm;
    // Who must hear about it?
    const uint32_t consolesAt = frame.Address(0), event = frame.Address(0), things = frame.Address(8);
    const uint32_t mustTell = Call(ctx, base, object_get_consoles_to_tell, unit, 1u, consolesAt);
    if (!True(mustTell) || how > kLastKind)
        return mustTell;
    const uint32_t consoles = Load32(consolesAt);
    Store32(things, unit);
    Store32(things + 4, target);
    // {(2 bytes) which animation, +2 (2 bytes) 2, or 0 for the last kind of hit when a client tells it}
    Store16(event, animation);
    Store16(event + 2, how <= kLastOfHost || role != simulation::kClient ? 2 : 0);
    return Call(ctx, base, simulation_event_send, uint32_t(h3::native::shared_events::kUnitMeleeInitiate), 2u, things, consoles,
        uint32_t(kEventSize), event, Load32(kWaitOfMeleeBegin));
})

// Two characters have hit each other at the same time: the host tells the other consoles, so that they show the clash, too.
//   In:  r3 the effect; r4 the place; r5 the direction
//   Out: r3 = a leftover
// (name unconfirmed)
H3_REPLACE_INT(823ABD38, melee_tell_clash, {
    constexpr uint32_t kClashEvent = 25, kSize = 28;
    const uint32_t effect = ctx.r3.u32, place = ctx.r4.u32, direction = ctx.r5.u32;
    if (Load8(TlsSlot(ctx, kGame) + 20) != simulation::kHost)
        return effect;
    GuestFrame frame(ctx, base, 48);
    // Nothing is told while a film plays
    if (const uint32_t isFilm = Call(ctx, base, game_is_playback); True(isFilm))
        return isFilm;
    // The message {the effect, the place, the direction}
    const uint32_t message = frame.Address(0), world = Load32(kSimulationWorld), worldKind = Load32(world + 8);
    Store32(message, effect);
    Copy(message + 4, place, 12);
    Copy(message + 16, direction, 12);
    if (!h3::native::simulation_world::IsDistributed(worldKind))
        return ctx.r3.u32;
    return Call(ctx, base, event_make, Load32(world + 4) + 0xB0A8, kClashEvent, 0u, 0u, kNone, kSize, message, Load32(kWaitOfMeleeClang));
})

// Tells the host that a player on this console takes a weapon (the event "weapon-pickup").
//   In:  r3 unit: the player's character
//        r4 the weapon
//        r5 how: in which way
//   Out: r3 = a leftover
H3_REPLACE_INT(823AC110, player_tell_weapon_pickup, {
    const uint32_t unit = ctx.r3.u32, weapon = ctx.r4.u32, how = ctx.r5.u32;
    GuestFrame frame(ctx, base, 48);
    const uint32_t mustTell = Call(ctx, base, object_player_is_here_on_client, unit, 1u);
    // Only a client whose own player this is; the host needs no message
    if (!True(mustTell))
        return mustTell;
    // Two objects belong to it, then what the unit has at +600 and in which way it takes the weapon
    Store32(frame.Address(0), unit);
    Store32(frame.Address(4), weapon);
    Store32(frame.Address(12), how);
    const uint32_t importance = Load32(kWaitOfWeaponPickup);
    Store32(frame.Address(8), Load32(Data(ctx, unit) + 600));
    return Call(ctx, base, simulation_event_send, 17u, 2u, frame.Address(0), kNone, 8u, frame.Address(8), importance);
})

// Tells the host that a player on this console has hit something with a melee attack (the event "unit-melee-damage"). Without facts, nothing was
// hit, and the direction is where the character looks.
//   In:  r3 unit: the character who hits
//        r4 tag: the damage effect of the blow, or kNone
//        r5 secondDamage: a second damage effect, or kNone
//        r6 facts: what was hit, or 0: {the place, +12 the direction, +28 the object, +32 what was hit of the level, +44 which part, +48,
//        +52, +56 (byte)}
//   Out: r3 = a leftover
// (name unconfirmed)
H3_REPLACE_INT(823AC530, unit_tell_melee_damage, {
    const uint32_t unit = ctx.r3.u32, tag = ctx.r4.u32, secondDamage = ctx.r5.u32, facts = ctx.r6.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 128);
    constexpr uint32_t kUnitMeleeDamage = 24, kEventSize = 60, kNoKind = 12, kNodes = 32;
    // Only a client whose own player this is; the host works out its own hits
    const uint32_t mustTell = Call(ctx, base, object_player_is_here_on_client, unit, 1u);
    if (!True(mustTell))
        return mustTell;
    const uint32_t things = frame.Address(0), event = frame.Address(16), data = Data(ctx, unit);
    Store32(things, unit);
    Store32(things + 4, kNone);
    SetToZero(event, kEventSize);
    // As long as nothing is known: the place of the character, and the opposite of the direction of its look
    Call(ctx, base, object_get_origin, unit, event);
    for (uint32_t i = 0; i < 12; i += 4)
        StoreFloat(event + 12 + i, -Real(data + 424 + i));
    Store32(event + 24, tag);
    Store32(event + 28, secondDamage);
    // Nothing was hit yet: nothing of the level (+32 to +40), no part of the body (+44, +48)
    Store16(event + 34, kNone);
    Store16(event + 32, kNone);
    for (uint32_t at = event + 36; at <= event + 48; at += 4)
        Store32(at, kNone);
    Store8(event + 56, kNoKind);
    if (facts != 0)
    {
        // The place and the direction of the hit
        Copy(event, facts, 24);
        Store32(event + 44, SignedShort(facts + 48));
        StoreFloat(event + 52, Real(facts + 52));
        Store8(event + 56, Load8(facts + 56));
        if (const uint32_t node = Load32(facts + 44); node < kNodes)
            Store32(event + 48, node);
        const uint32_t target = Load32(facts + 28);
        if (target != kNone)
        {
            // The host can't be told about an object that isn't shared
            if (Load32(Data(ctx, target) + 208) != kNone)
                Store32(things + 4, target);
        }
        else if (Load16(facts + 34) != 0xFFFF)
        {
            // Something of the level, for example a part of it that can break; it is given with four numbers
            Store16(event + 34, Load16(facts + 34));
            Store16(event + 32, Load16(facts + 32));
            Store32(event + 40, Load32(facts + 40));
            Store32(event + 36, Load32(facts + 36));
        }
    }
    return Call(ctx, base, simulation_event_send, kUnitMeleeDamage, 2u, things, kNone, kEventSize, event, Load32(kWaitOfMeleeDamage));
})

// Asks the host for something that a player wants to do with the level while it is built in Forge (the event "player-editor-request").
//   In:  r3 wish: what the player wants, 120 bytes: +4 (2 bytes) the player
//   Out: r3 = a leftover
// (name unconfirmed)
H3_REPLACE_INT(823AC700, player_ask_host_for_change, {
    const uint32_t wish = ctx.r3.u32;
    // The wish has only the player's place; the table knows the upper half of the number
    const uint32_t playerNumber = SignedShort(wish + 4);
    const uint32_t player = playerNumber != kNone
        ? std::rotl(uint32_t(Load16(Load32(TlsSlot(ctx, kPlayers) + 36) * playerNumber + Load32(TlsSlot(ctx, kPlayers) + 68))),
        16) | playerNumber : kNone;
    // +40 is the player's body in the level: without one there is nothing to build with
    if (Load32(TlsElement(ctx, kPlayers, player, 880) + 40) == kNone)
        return wish;
    const uint32_t world = Load32(kSimulationWorld);
    const uint32_t worldKind = Load32(world + 8);
    // Only as the host (7) or a client (8) of a multiplayer game over the network
    if (!h3::native::simulation_world::IsDistributed(worldKind))
        return wish;
    return Call(ctx, base, event_make, Load32(world + 4) + 0xB0A8, 33u, 0u, 0u, kNone, 120u, wish, Load32(kWaitOfEditorWish));
})

// Does nothing.
H3_REPLACE_INT(823AC7D0, unused_function_823ac7d0, {
    return ctx.r3.u32;
})

// Asks the host for one kind of change while building a level (Forge): the player wants to hold a thing.
//   In:  r3 the player
//        r6 number: the number of the thing
//   Out: r3 = a leftover
// (name unconfirmed)
H3_REPLACE_INT(823AC7D8, player_ask_host_for_number, {
    namespace request = forge::request;
    const uint32_t player = ctx.r3.u32, number = ctx.r6.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 128);
    // Without a body in the level there is nothing to build with
    if (Load32(TlsElement(ctx, kPlayers, player, 880) + 40) == kNone)
        return player;
    // (Unlike the other requests this one isn't emptied before: what it doesn't use goes to the host as it is)
    const uint32_t wish = frame.Address(0), settings = wish + request::kSettings;
    Store32(wish + request::kKind, request::kHold);
    Store16(wish + request::kPlayer, player);
    Store32(wish + request::kNumber, number);
    Store8(wish + request::kBuilds, 1);
    // The usual settings of a thing
    Store16(settings, 0);
    Store8(settings + 2, 12);
    Store8(settings + 3, 9);
    Store32(settings + 4, 0);
    for (uint32_t i = 8; i < 24; i += 4)
        StoreFloat(settings + i, Real(kZero));
    // Only as the host (7) or a client (8) of a multiplayer game over the network
    const uint32_t world = Load32(kSimulationWorld), worldKind = Load32(world + 8);
    if (!h3::native::simulation_world::IsDistributed(worldKind))
        return player;
    return Call(ctx, base, event_make, Load32(world + 4) + 0xB0A8, 33u, 0u, 0u, kNone, request::kSize, wish, Load32(kWaitOfEditorWish));
})

// A dead player wants to come back next to another player: asks the host for it (the event "player-respawn-request").
//   In:  r3 player: the dead player
//        r4 watched: the player to come back at, or kNone
//   Out: r3 = a leftover
H3_REPLACE_INT(823AC8E8, player_ask_host_for_respawn, {
    const uint32_t player = ctx.r3.u32, watched = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    // +40 is the player's body, -1 while they are dead: the one who asks must be dead, the other one alive
    uint32_t isAllowed = 1;
    if (Load32(TlsElement(ctx, kPlayers, player, 880) + 40) != kNone)
        isAllowed = 0;
    if (watched != kNone && Load32(TlsElement(ctx, kPlayers, watched, 880) + 40) == kNone)
        isAllowed = 0;
    if (!True(isAllowed))
        return player;
    Store16(frame.Address(0), player);
    Store16(frame.Address(2), watched);
    const uint32_t world = Load32(kSimulationWorld);
    const uint32_t worldKind = Load32(world + 8);
    // Only as the host (7) or a client (8) of a multiplayer game over the network
    if (!h3::native::simulation_world::IsDistributed(worldKind))
        return player;
    return Call(ctx, base, event_make, Load32(world + 4) + 0xB0A8, 28u, 0u, 0u, kNone, 4u, frame.Address(0), Load32(kWaitOfRespawnWish));
})

// Takes the note away that the picture of an object goes softly to its corrected place.
//   In:  r3 the object
// (name unconfirmed)
H3_REPLACE_INT(823ACC08, object_correction_forget_position, {
    const uint32_t object = ctx.r3.u32;
    GuestFrame frame(ctx, base, 64);
    const uint32_t data = Data(ctx, object);
    // +214, bit 0: the picture is still on its way to the right place
    if ((uint32_t(Load8(data + 214)) & 1) == 0)
        return object;
    Store32(frame.Address(0), 0);
    // {+0 what is still being corrected: 1 the place, 2 the directions; +4 the shown place, +16 up, +28 forward}
    SetToZero(frame.Address(4), 36);
    Call(ctx, base, object_correction_get, object, frame.Address(0));
    // Nothing is left to correct
    const uint32_t bits = Load8(data + 214);
    Store32(frame.Address(0), 0);
    Store8(data + 214, bits & ~1u);
    Call(ctx, base, object_correction_set, object, frame.Address(0));
    return object;
})

// A character was corrected by the host: remembers its old directions, so that the picture goes softly to the right ones.
//   In:  r3 object: the character
//        r4 forward: the direction to the front
//        r5 up: the direction up
//   Out: r3 = a leftover
H3_REPLACE_INT(823ACCA8, object_correction_begin, {
    const uint32_t object = ctx.r3.u32, forward = ctx.r4.u32, up = ctx.r5.u32;
    GuestFrame frame(ctx, base, 64);
    Store32(frame.Address(0), 0);
    // {+0 what is still being corrected: 1 the place, 2 the directions; +4 the shown place, +16 up, +28 forward}
    SetToZero(frame.Address(4), 36);
    const uint32_t isFound = Call(ctx, base, object_correction_get, object, frame.Address(0));
    // Only shared characters on a network have such a state
    if (!True(isFound))
        return isFound;
    // From now on the old directions are shown, and turned a little further to the right ones in each step
    Store32(frame.Address(0), Load32(frame.Address(0)) | 2);
    const uint32_t data = Data(ctx, object);
    Store8(data + 214, uint32_t(Load8(data + 214)) | 1);
    Store32(frame.Address(28), Load32(forward));
    Store32(frame.Address(32), Load32(forward + 4));
    Store32(frame.Address(36), Load32(forward + 8));
    Store32(frame.Address(16), Load32(up));
    Store32(frame.Address(20), Load32(up + 4));
    Store32(frame.Address(24), Load32(up + 8));
    Call(ctx, base, object_correction_set, object, frame.Address(0));
    return object;
})

// Gets the state of the soft correction of a character: 40 bytes, with bit 1 for the place and bit 2 for the directions.
//   In:  r3 object: the character
//        r4 correction: gets the state
//   Out: r3 = 1, or 0 if there is none
H3_REPLACE_INT(823ACD80, object_correction_get, {
    const uint32_t object = ctx.r3.u32, correction = ctx.r4.u32;
    // Only for characters (kind of object 0) that are shared in a multiplayer game over the network
    if (!((Signed8(Load8(TlsSlot(ctx, kGame) + 20)) - 4) <= 1))
        return 0;
    if (Load8(ObjectEntry(ctx, object) + 3) != 0)
        return 0;
    const uint32_t data = Data(ctx, object);
    if (Load32(data + 208) == kNone)
        return 0;
    if (Short(data + 1344) <= 0)
        return 0;
    // The object keeps it behind its data: +1344 (2 bytes) how large, +1346 where
    Copy(correction, SignedShort(data + 1346) + data, 40);
    return 1;
})

// Gets the place at which a character is shown while it goes softly to its corrected place.
//   In:  r3 object: the character
//        r4 position: gets the place
//   Out: r3 = 1, or 0 if there is no correction
H3_REPLACE_INT(823ACE30, object_correction_get_position, {
    const uint32_t object = ctx.r3.u32, position = ctx.r4.u32;
    GuestFrame frame(ctx, base, 48);
    const uint32_t data = Data(ctx, object);
    // Not for something that hangs on another object (+16). +214, bit 0: a correction runs
    if (Load32(data + 16) != kNone || (uint32_t(Load8(data + 214)) & 1) == 0)
        return 0;
    Store32(frame.Address(0), 0);
    SetToZero(frame.Address(4), 36);
    const uint32_t isFound = Call(ctx, base, object_correction_get, object, frame.Address(0));
    // Bit 0 of the state: the place is being corrected
    if (!True(isFound) || (Load32(frame.Address(0)) & 1) == 0)
        return 0;
    const uint32_t y = Load32(frame.Address(8));
    const uint32_t z = Load32(frame.Address(12));
    Store32(position, Load32(frame.Address(4)));
    Store32(position + 4, y);
    Store32(position + 8, z);
    return 1;
})

// Gets the directions in which a character is shown while it goes softly to its corrected ones.
//   In:  r3 object: the character
//        r4 forward: gets the direction to the front
//        r5 up: gets the direction up
//   Out: r3 = 1, or 0 if there is no correction
H3_REPLACE_INT(823ACF00, object_correction_get_directions, {
    const uint32_t object = ctx.r3.u32, forward = ctx.r4.u32, up = ctx.r5.u32;
    GuestFrame frame(ctx, base, 64);
    const uint32_t data = Data(ctx, object);
    // Not for something that hangs on another object (+16). +214, bit 0: a correction runs
    if (Load32(data + 16) != kNone || (uint32_t(Load8(data + 214)) & 1) == 0)
        return 0;
    // {+0 what is still being corrected: 1 the place, 2 the directions; +4 the shown place, +16 up, +28 forward}
    Store32(frame.Address(0), 0);
    SetToZero(frame.Address(4), 36);
    const uint32_t isFound = Call(ctx, base, object_correction_get, object, frame.Address(0));
    // Bit 1 of the state: the directions are being corrected
    if (!True(isFound) || (Load32(frame.Address(0)) & 2) == 0)
        return 0;
    const uint32_t forwardY = Load32(frame.Address(32));
    const uint32_t forwardZ = Load32(frame.Address(36));
    const uint32_t upX = Load32(frame.Address(16));
    const uint32_t upY = Load32(frame.Address(20));
    const uint32_t upZ = Load32(frame.Address(24));
    Store32(forward, Load32(frame.Address(28)));
    Store32(forward + 4, forwardY);
    Store32(forward + 8, forwardZ);
    Store32(up, upX);
    Store32(up + 4, upY);
    Store32(up + 8, upZ);
    return 1;
})

// Sets the state of the soft correction of a character.
//   In:  r3 object: the character
//        r4 correction: the state (40 bytes)
H3_REPLACE_INT(823ACFF8, object_correction_set, {
    const uint32_t object = ctx.r3.u32, correction = ctx.r4.u32;
    // Only for characters (kind of object 0) that are shared in a multiplayer game over the network
    if (!((Signed8(Load8(TlsSlot(ctx, kGame) + 20)) - 4) <= 1))
        return ctx.r3.u32;
    if (Load8(ObjectEntry(ctx, object) + 3) != 0)
        return ctx.r3.u32;
    const uint32_t data = Data(ctx, object);
    if (Load32(data + 208) == kNone)
        return ctx.r3.u32;
    if (Short(data + 1344) <= 0)
        return ctx.r3.u32;
    // The object keeps it behind its data: +1344 (2 bytes) how large, +1346 where
    Copy(SignedShort(data + 1346) + data, correction, 40);
    return ctx.r3.u32;
})

// Lets the shown place of a character go 45 percent of the way to the right one. When it is nearer than 0.05, the correction is done.
//   In:  r3 object: the character
//        r4 correction: the state: +4 the place
H3_REPLACE_INT(823AD0A0, object_correction_update_position, {
    const uint32_t object = ctx.r3.u32, correction = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    // +84 is where the object really is
    const double shownY = Real(correction + 8);
    const double shownZ = Real(correction + 12);
    const double shownX = Real(correction + 4);
    const uint32_t data = Data(ctx, object);
    const double y = Real(data + 88);
    const double z = Real(data + 92);
    const double x = Real(data + 84);
    const double dx = Single(x - shownX);
    const double dz = Single(z - shownZ);
    const double dy = Single(y - shownY);
    // Still farther away than 0.05 (15 cm): 45 percent of the way in this step, and again in the next one
    if (Single(std::sqrt(Single(dx * dx + Single(dz * dz + Single(dy * dy))))) > Real(kPositionIsNear))
    {
        const double newPart = Real(kPositionNewPart);
        const double oldPart = Real(kPositionOldPart);
        StoreFloat(correction + 4, Single(Real(correction + 4) * oldPart + Single(x * newPart)));
        StoreFloat(correction + 8, Single(Real(data + 88) * newPart + Single(Real(correction + 8) * oldPart)));
        StoreFloat(correction + 12, Single(Real(data + 92) * newPart + Single(Real(correction + 12) * oldPart)));
        return ctx.r3.u32;
    }
    // Near enough: show the right place, and take away the mark for it (bit 0)
    const uint32_t bits = Load32(correction);
    Store32(correction + 4, Load32(data + 84));
    Store32(correction + 8, Load32(data + 88));
    const uint32_t zNow = Load32(data + 92);
    Store32(correction, bits & ~1u);
    Store32(correction + 12, zNow);
    return ctx.r3.u32;
})

// Lets the shown directions of a character go 35 percent of the way to the right ones. When they are nearly the same, the correction is
// done.
//   In:  r3 object: the character
//        r4 correction: the state: +16 the direction up, +28 the direction to the front
//   Out: r3 = a leftover
H3_REPLACE_INT(823AD178, object_correction_update_directions, {
    constexpr uint32_t kForward = 28, kUp = 16;  // the directions that are shown, in the correction ..
    constexpr uint32_t kRightForward = 96, kRightUp = 108;  // .. and the right ones, in the character
    constexpr uint32_t kDirectionsAreShown = 2;  // a bit of the correction: these two aren't right yet
    const uint32_t object = ctx.r3.u32, correction = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 192);
    const uint32_t shownAngle = frame.Address(0), rightAngle = frame.Address(4), axis = frame.Address(16), between = frame.Address(16);
    const uint32_t rightTurn = frame.Address(32), shownTurn = frame.Address(48);
    const uint32_t shownMatrix = frame.Address(64), rightMatrix = frame.Address(112);
    StoreFloat(shownAngle, Real(kZero));
    StoreFloat(rightAngle, Real(kZero));

    // Only forward and up are kept. The third direction stands at a right angle to both (their cross product); with it they are a whole
    // matrix {forward, +12 left, +24 up}
    const auto BuildMatrix = [&](uint32_t matrix, uint32_t forward, uint32_t up) {
        const double forwardX = Real(forward), forwardY = Real(forward + 4), forwardZ = Real(forward + 8);
        const double upX = Real(up), upY = Real(up + 4), upZ = Real(up + 8);
        StoreFloat(matrix + 12, Single(upY * forwardZ - Single(upZ * forwardY)));
        StoreFloat(matrix + 16, Single(forwardX * upZ - Single(upX * forwardZ)));
        StoreFloat(matrix + 20, Single(upX * forwardY - Single(forwardX * upY)));
        Copy(matrix, forward, 12);
        Copy(matrix + 24, up, 12);
    };
    const uint32_t data = Data(ctx, object);
    BuildMatrix(shownMatrix, correction + kForward, correction + kUp);
    BuildMatrix(rightMatrix, data + kRightForward, data + kRightUp);

    // As quaternions, that is, an axis and an angle around it. How far do the two angles differ?
    Call(ctx, base, matrix3x3_to_quaternion, shownMatrix, shownTurn);
    Call(ctx, base, matrix3x3_to_quaternion, rightMatrix, rightTurn);
    Call(ctx, base, quaternion_get_axis_angle, shownTurn, shownAngle, axis);
    const uint32_t answer = Call(ctx, base, quaternion_get_axis_angle, rightTurn, rightAngle, axis);
    if (Single(Real(rightAngle) - Real(shownAngle)) > Real(kAngleIsNear))
    {
        // More than 0.0001: go 35 percent of the way between the two, and keep the result for the next step
        ctx.f1.f64 = Real(kDirectionPart);
        Call(ctx, base, quaternion_interpolate, shownTurn, rightTurn, 0u, between);
        Call(ctx, base, quaternion_normalize, between);
        Call(ctx, base, matrix3x3_from_quaternion, rightMatrix, between);
        Copy(correction + kForward, rightMatrix, 12);
        Copy(correction + kUp, rightMatrix + 24, 12);
        return rightMatrix;
    }
    // Near enough: show the right directions, and take the mark away
    const uint32_t bits = Load32(correction);
    Copy(correction + kForward, data + kRightForward, 12);
    Copy(correction + kUp, data + kRightUp, 12);
    Store32(correction, bits & ~kDirectionsAreShown);
    return answer;
})

// Begins the block with the author of a file that is stored ("athr", 80 bytes), empty.
//   In:  r3 the block
H3_REPLACE_INT(823AD388, file_write_author_block, {
    const uint32_t block = ctx.r3.u32;
    GuestFrame frame(ctx, base, 16);
    Store32(block, 0x61746872);
    Store32(block + 4, 80);
    Store16(block + 8, 3);
    Store16(block + 10, 1);
    // Begin with everything 0
    Call(ctx, base, memory_fill, block + 12, 0u, 16u);
    Store64(block + 28, 0);
    Call(ctx, base, memory_fill, block + 36, 0u, 28u);
    Call(ctx, base, memory_fill, block + 64, 0u, 16u);
    return block;
})

// Begins the block that describes the content of a file that is stored ("chdr", 264 bytes), empty.
//   In:  r3 the block
H3_REPLACE_INT(823AD410, file_write_content_block, {
    const uint32_t block = ctx.r3.u32;
    // Each block begins with {its name in 4 letters, +4 its size, +8 and +10 its version}
    Store32(block + 4, 264);
    Store16(block + 8, 9);
    Store32(block, 0x63686472);
    Store16(block + 10, 2);
    // 0x2E4F is the number of this version of the game (11855); the level's check number tells later whether the file fits to it
    const uint32_t scenario = Load32(kScenario);
    Store16(block + 12, 0x2E4F);
    const uint32_t version = scenario != 0 ? Load32(kLevelChecksum) : kNone;
    // The rest is empty until the caller fills it in: the texts at +24, +56 and +184, and some numbers
    Store32(block + 200, kNone);
    Store32(block + 240, kNone);
    Store16(block + 14, version);
    Store16(block + 24, 0);
    Store8(block + 56, 0);
    Store8(block + 184, 0);
    Store64(block + 224, 0);
    Store32(block + 232, 0);
    Store32(block + 244, 0);
    return ctx.r3.u32;
})

// Tests the first block of a file. From the order of its bytes it finds whether the file was written on another kind of computer.
//   In:  r3 data: the block {"_blf", +4 its size, +8 (2 bytes) version, .., +12 (2 bytes) a mark for the order of the bytes, ..}
//        r4 size: how many bytes there are
//        r5 isSwappedAt: gets (byte) 1 if the bytes are the other way round, or 0
//        r6 sizeAt: gets the size of the block, or 0
//   Out: r3 = 1 if it is right
H3_REPLACE_INT(823AD490, file_read_header_block, {
    const uint32_t data = ctx.r3.u32, size = ctx.r4.u32, isSwappedAt = ctx.r5.u32, sizeAt = ctx.r6.u32;
    constexpr uint32_t kName = 0x5F626C66, kVersion = 1, kLeastBytes = 48;  // "_blf"
    constexpr uint32_t kThisOrder = 0xFFFE, kOtherOrder = 0xFEFF;
    if (sizeAt != 0)
        Store32(sizeAt, 0);
    if (size < kLeastBytes)
        return 0;
    const uint32_t order = Load16(data + 12);
    if (order != kThisOrder && order != kOtherOrder)
        return 0;
    // Written on another kind of computer: turn the bytes of all numbers around
    const bool isSwapped = order == kOtherOrder;
    const uint32_t nameRead = Load32(data), sizeRead = Load32(data + 4), versionRead = Load16(data + 8);
    const uint32_t name = isSwapped ? __builtin_bswap32(nameRead) : nameRead;
    const uint32_t blockSize = isSwapped ? __builtin_bswap32(sizeRead) : sizeRead;
    const uint32_t version = isSwapped ? __builtin_bswap16(uint16_t(versionRead)) : versionRead;
    if (isSwappedAt != 0)
        Store8(isSwappedAt, isSwapped);
    if (name != kName || version != kVersion || blockSize < kLeastBytes)
        return 0;
    if (sizeAt != 0)
        Store32(sizeAt, blockSize);
    return 1;
})

// Reads the head of the next block of a file: its name, its size and its version. Says whether it is the wanted one, or the last
// ("_eof").
//   In:  r3 data: the bytes
//        r4 size: how many are left
//        r5 isSwapped: 1 if the bytes are the other way round
//        r6 wantedName: the four letters of the wanted block
//        r7 wantedVersion: its version
//        r8 blockSizeAt: gets the size of the block
//        r9 contentAt: gets the place of its content, or 0
//        r10 contentSizeAt: gets the size of its content, or 0
//   Out: r3 = 1 if the head is right
H3_REPLACE_INT(823AD5A0, file_read_block, {
    constexpr uint32_t kEndOfFile = 0x5F656F66, kHeadSize = 12, kLeastEndSize = 17;  // "_eof"
    const uint32_t data = ctx.r3.u32, size = ctx.r4.u32, wantedName = ctx.r6.u32, wantedVersion = ctx.r7.u32;
    const uint32_t blockSizeAt = ctx.r8.u32, contentAt = ctx.r9.u32, contentSizeAt = ctx.r10.u32;
    const uint32_t isLastAt = Load32(ctx.r1.u32 + 92);  // gets 1 if this is the end of the file, or 0
    const bool isSwapped = True(ctx.r5.u32);            // files from other machines have their bytes in another order
    Store32(blockSizeAt, 0);
    if (contentAt != 0)
        Store32(contentAt, 0);
    if (contentSizeAt != 0)
        Store32(contentSizeAt, 0);
    if (isLastAt != 0)
        Store8(isLastAt, 0);
    if (size < kHeadSize)
        return 0;

    // The head {name (four letters), size with the head, version (2 bytes), a second part of the version (2 bytes)}
    const auto Word = [&](uint32_t at) { return isSwapped ? __builtin_bswap32(Load32(at)) : Load32(at); };
    const auto Half = [&](uint32_t at) { return int16_t(isSwapped ? __builtin_bswap16(uint16_t(Load16(at))) : Load16(at)); };
    const uint32_t name = Word(data), blockSize = Word(data + 4);
    const int16_t version = Half(data + 8), second = Half(data + 10);
    if (blockSize < kHeadSize || int32_t(blockSize) > int32_t(size) || version < 0 || second < 0)
        return 0;
    Store32(blockSizeAt, blockSize);
    const bool isWanted = name == wantedName && version == int16_t(wantedVersion);
    if (isWanted)
    {
        if (contentAt != 0)
            Store32(contentAt, data + kHeadSize);
        if (contentSizeAt != 0)
            Store32(contentSizeAt, blockSize - kHeadSize);
    }
    const bool isEnd = name == kEndOfFile, isWholeEnd = isEnd && blockSize >= kLeastEndSize && size >= kLeastEndSize;
    if (isWholeEnd && isLastAt != 0)
        Store8(isLastAt, 1);
    // Another block than the wanted one is right, too: the caller goes on behind it
    return isWanted || !isEnd || isWholeEnd ? 1 : 0;
})

// Tests the check number in the last block of a file. There are four kinds: none, a CRC, a hash (SHA-1), and a signed hash.
//   In:  r3 data: the whole file
//        r4 size: its size
//        r5 isSwapped: 1 if the bytes are the other way round
//        r6 block: the last block
//        r7 wantedKind: which kind it must have
//   Out: r3 = 1 if it is right
H3_REPLACE_INT(823AD858, file_test_end_block, {
    const uint32_t data = ctx.r3.u32, size = ctx.r4.u32, isSwapped = ctx.r5.u32, block = ctx.r6.u32, wantedKind = ctx.r7.u32;
    GuestFrame frame(ctx, base, 320);
    enum : uint32_t { kNothing = 0, kCrc = 1, kHash = 2, kSignedHash = 3 };
    constexpr uint32_t kHead = 17, kHashBytes = 20, kSignatureBytes = 256;
    const auto Number = [&](uint32_t at) { return True(isSwapped) ? __builtin_bswap32(Load32(at)) : Load32(at); };
    // The block: {.., +12 how large the file was when it was written, +16 the kind of the check number, +17 the check number itself}
    const uint32_t noted = Number(block + 12), kind = Load8(block + 16), check = block + kHead;
    // Somebody could replace a signed block by a weaker kind, so it must be the one that is expected
    if (wantedKind != kind || kind > kSignedHash)
        return 0;
    if (kind == kNothing)
        return 1;
    // The check number is that of all bytes in front of the block, and the note of the size must be right
    const uint32_t blockSize = kHead + (kind == kCrc ? 4 : kSignatureBytes), length = block - data;
    if (size < blockSize || noted != size - blockSize || int32_t(length) < 1 || length > size - blockSize)
        return 0;
    if (kind == kCrc)
    {
        const uint32_t checksum = Call(ctx, base, crc_checksum_buffer, kNone, data, length);
        return Number(check) == checksum ? 1 : 0;
    }
    const uint32_t hash = frame.Address(0), signature = frame.Address(32);
    if (!True(Call(ctx, base, sha1_make, data, length, 0u, hash)))
        return 0;
    if (kind == kHash)
        return CompareBytes(hash, check, kHashBytes) == 0 ? 1 : 0;
    // The hash is signed with a key, so that nobody else can make one
    Call(ctx, base, memory_copy, signature, check, kSignatureBytes);
    return True(Call(ctx, base, signature_is_right, hash, signature)) ? 1 : 0;
})

// Writes a point into a message with few bits for each number. If the point would come out of the level by this, a neighbor of it that
// is inside is taken.
//   In:  r3 stream: the message
//        r4 the point
//        r5 bits: how many bits for each number
//        r6 staysInside: 1 to keep it inside of the level
//        r7 box: the box in which the point is, or 0 for the whole level
//   Out: r3 = a leftover
H3_REPLACE_INT(823ADBD8, bitstream_write_point, {
    const uint32_t stream = ctx.r3.u32, point = ctx.r4.u32, bits = ctx.r5.u32, staysInside = ctx.r6.u32, box = ctx.r7.u32;
    GuestFrame frame(ctx, base, 128);
    constexpr uint32_t kNeighbors = 14;
    const uint32_t packed = frame.Address(0), moved = frame.Address(16), unpacked = frame.Address(32), area = frame.Address(48);
    // Pack each part of the place as a number of so many bits, for a box around the level or the one that was given
    if (box == 0)
        Call(ctx, base, level_get_box, area);
    else
        Copy(area, box, 24);
    Call(ctx, base, point_pack, point, area, bits, packed);
    // The numbers are rounded, so the point may lie outside of the level now. If it was inside before, take the first of the fourteen
    // neighbors that is
    const auto IsInside = [&](uint32_t numbers)
    {
        Call(ctx, base, point_unpack, numbers, area, bits, unpacked);
        return True(Call(ctx, base, point_is_inside_level, unpacked));
    };
    const uint32_t levels = Load32(Load32(kDataLoader) + 176236);  // what each thread knows about the level
    if (True(staysInside) && Load32(levels + TlsSlot(ctx, tls::kThreadIndex) * 4) != 0 && !IsInside(packed)
        && True(Call(ctx, base, point_is_inside_level, point)))
    {
        for (uint32_t i = 0; i < kNeighbors; ++i)
        {
            bool isAllowed = true;
            for (uint32_t j = 0; j < 12 && isAllowed; j += 4)
            {
                const uint32_t number = Load32(packed + j) + Load32(kNeighborSteps + i * 12 + j);
                Store32(moved + j, number);
                isAllowed = int32_t(number) >= 0 && int32_t(number) < int32_t(ShiftBit(bits));
            }
            if (isAllowed && IsInside(moved))
            {
                Copy(packed, moved, 12);
                break;
            }
        }
    }
    for (uint32_t i = 0; i < 12; i += 4)
    {
        Call(ctx, base, bitstream_write_bits, stream, Load32(packed + i), bits);
        Store32(stream + 48, bits + Load32(stream + 48));
    }
    return stream;
})

// Reads a point from a message.
//   In:  r3 stream: the message
//        r4 point: gets the point
//        r5 bits: how many bits for each number
//        r6 box: the box in which the point is, or 0 for the whole level
//   Out: r3 = what the called function leaves
H3_REPLACE_INT(823ADDB0, bitstream_read_point, {
    const uint32_t stream = ctx.r3.u32, point = ctx.r4.u32, bits = ctx.r5.u32, givenBox = ctx.r6.u32;
    constexpr uint32_t kBoxSize = 24;
    GuestFrame frame(ctx, base, 96);
    // The box is {least and largest x, y, z}. Both sides must use the same one, or the point comes out somewhere else
    const uint32_t steps = frame.Address(0), box = frame.Address(16);
    if (givenBox != 0)
        Copy(box, givenBox, kBoxSize);
    else
        Call(ctx, base, level_get_box, box);
    // Three whole numbers: how far along each side of the box, in equal steps
    for (uint32_t axis = 0; axis < 3; ++axis)
        Store32(steps + axis * 4, Call(ctx, base, bitstream_read_bits, stream, bits));
    return Call(ctx, base, point_unpack, steps, box, bits, point);
})

// Writes a point into a message; the point is in a box of fixed size.
//   In:  r3 stream: the message
//        r4 the point
//        r5 box: the number of the box
//        r6 bits: how many bits for each number
H3_REPLACE_INT(823ADF70, bitstream_write_point_in_fixed_box, {
    const uint32_t stream = ctx.r3.u32, point = ctx.r4.u32, box = ctx.r5.u32, bits = ctx.r6.u32;
    constexpr uint32_t kBoxSize = 24, kShortened = 48;  // the last one: in the stream, counts the bits of numbers that were made shorter
    GuestFrame frame(ctx, base, 64);
    // Three whole numbers: how far along each side of the box, in equal steps. Inside of a small box, few bits are enough for an exact place
    const uint32_t steps = frame.Address(0);
    Call(ctx, base, point_pack, point, kFixedBoxes + box * kBoxSize, bits, steps);
    for (uint32_t axis = 0; axis < 3; ++axis)
    {
        Call(ctx, base, bitstream_write_bits, stream, Load32(steps + axis * 4), bits);
        Store32(stream + kShortened, Load32(stream + kShortened) + bits);
    }
    return ctx.r3.u32;
})

// Reads a point from a message; the point is in a box of fixed size.
//   In:  r3 stream: the message
//        r4 point: gets the point
//        r5 box: the number of the box
//        r6 bits: how many bits for each number
//   Out: r3 = what the called function leaves
H3_REPLACE_INT(823ADFF0, bitstream_read_point_in_fixed_box, {
    const uint32_t stream = ctx.r3.u32, point = ctx.r4.u32, box = ctx.r5.u32, bits = ctx.r6.u32;
    constexpr uint32_t kBoxSize = 24;
    GuestFrame frame(ctx, base, 64);
    // Three whole numbers: how far along each side of the box, in equal steps
    const uint32_t steps = frame.Address(0);
    for (uint32_t axis = 0; axis < 3; ++axis)
        Store32(steps + axis * 4, Call(ctx, base, bitstream_read_bits, stream, bits));
    return Call(ctx, base, point_unpack, steps, kFixedBoxes + box * kBoxSize, bits, point);
})

// Compares what a player does with the controller in two messages. Small differences come from packing the numbers; then the second one
// gets the exact numbers of the first.
//   In:  r3 first: the first one
//        r4 second: the second one
//   Out: r3 = 1 if they are nearly the same
H3_REPLACE_INT(823AE060, player_controls_are_nearly_equal, {
    const uint32_t first = ctx.r3.u32, second = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 48);
    const double zero = Real(kZero), one = Real(kOne);
    // Would both numbers be the same once they are packed into this many bits?
    const auto IsSame = [&](uint32_t offset, double lowest, double highest, uint32_t bits, uint32_t hasMiddle, uint32_t isRound) {
        ctx.f1.f64 = Real(first + offset);
        ctx.f2.f64 = Real(second + offset);
        ctx.f3.f64 = lowest;
        ctx.f4.f64 = highest;
        return True(Call(ctx, base, fractions_are_same_when_packed, 0u, 0u, 0u, 0u, bits, hasMiddle, isRound));
    };
    const auto IsSameDirection = [&](uint32_t offset) {
        ctx.f1.f64 = Real(kLeastSpeed);
        ctx.f2.f64 = Real(kMostSpeed);
        return True(Call(ctx, base, velocities_are_same_when_packed, first + offset, second + offset, 0u, 0u, 8u));
    };
    const bool isSame = IsSame(12, zero, Real(kFullTurn), 13, 0, 1)                    // where they look: around ..
        && IsSame(16, Real(kMinusHalfTurn), Real(kHalfTurn), 12, 0, 0)            // .. and up or down
        && IsSame(20, Real(kMinusOne), one, 5, 1, 0) && IsSame(24, Real(kMinusOne), one, 5, 1, 0)  // the stick for walking
        && IsSame(44, zero, one, 5, 0, 0) && IsSame(48, zero, one, 5, 0, 0)                 // the triggers
        && IsSame(88, zero, one, 4, 0, 0) && IsSame(92, zero, one, 4, 0, 0)                 // how well the help for aiming fits
        && IsSameDirection(96);                                                             // the speed of what they aim at
    if (!isSame)
        return 0;
    // Take over the exact numbers
    Copy(second + 12, first + 12, 16);
    Copy(second + 44, first + 44, 8);
    Copy(second + 88, first + 88, 20);
    return 1;
})

// Writes into a message that a player comes, goes, or changes something.
//   In:  r3 stream: the message
//        r4 change: what changes: +0 the player's place, +4 the player's number (8 bytes), +12 the kind
H3_REPLACE_INT(823AE320, bitstream_write_player_change, {
    const uint32_t stream = ctx.r3.u32, change = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    // Which of the 16 players, the player's number (8 bytes), and what happens
    Call(ctx, base, bitstream_write_bits, stream, Load32(change), 4u);
    Call(ctx, base, bitstream_write_memory, stream, change + 4, 64u);
    Call(ctx, base, bitstream_write_bits, stream, Load32(change + 12), 3u);
    // 3: a new player, with everything that the others must know. If +32 (byte) is 0, the address of the player's
    // console follows (6 bytes), and two small numbers
    if (Load32(change + 12) == 3)
    {
        Call(ctx, base, bitstream_write_bool, stream, uint32_t(Load8(change + 32)));
        Call(ctx, base, bitstream_write_bool, stream, uint32_t(Load8(change + 33)));
        if (Load8(change + 32) == 0)
        {
            Call(ctx, base, bitstream_write_memory, stream, change + 16, 48u);
            Call(ctx, base, bitstream_write_bits, stream, Load32(change + 24), 2u);
            Call(ctx, base, bitstream_write_bits, stream, Load32(change + 28), 2u);
        }
    }
    const uint32_t kind = Load32(change + 12);
    // Also when only something about the player has changed: the look and name (+40), and the choices (+240)
    if (kind == 3 || kind == 4)
    {
        Call(ctx, base, bitstream_write_player_properties, stream, change + 40, 0u);
        Call(ctx, base, bitstream_write_player_choices, stream, change + 240, 0u);
    }
    // Kind 1 has a second player with a number at the end
    if (Load32(change + 12) != 1)
        return stream;
    Call(ctx, base, bitstream_write_bits, stream, Load32(change + 312), 4u);
    Call(ctx, base, bitstream_write_memory, stream, change + 316, 64u);
    return stream;
})

// Writes into a message what is watched while a match runs on: nothing, a player, or a place.
//   In:  r3 stream: the message
//        r4 change: +0 the kind, +4 the player, +8 the place, +20 one more thing
// (name unconfirmed)
H3_REPLACE_INT(823AE760, bitstream_write_camera_change, {
    const uint32_t stream = ctx.r3.u32, change = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    // 0: nothing is watched, and nothing more has to be sent
    Call(ctx, base, bitstream_write_bits, stream, Load32(change), 2u);
    if (Load32(change) == 0)
        return stream;
    // The player is sent with 1 added, so that -1 (nobody) becomes 0
    Call(ctx, base, bitstream_write_bits, stream, Load32(change + 4) + 1, 5u);
    // 2 is a place in the level, with 12 more bytes (probably the direction of the camera) and a switch
    if (Load32(change) != 2)
        return stream;
    Call(ctx, base, bitstream_write_point, stream, change + 8, 16u, 1u, 0u);
    Call(ctx, base, bitstream_write_memory, stream, change + 20, 96u);
    Call(ctx, base, bitstream_write_bool, stream, uint32_t(Load8(change + 32)));
    return stream;
})

// Compares two messages with what all players do in one step of the game.
//   In:  r3 first: the first one: +8 one bit for each player, +16 the players, +4028 and +4032 the characters moved by others
//        r4 second: the second one
//   Out: r3 = 1 if they are nearly the same
H3_REPLACE_INT(823AE928, synchronous_updates_are_equal, {
    const uint32_t first = ctx.r3.u32, second = ctx.r4.u32;
    GuestFrame frame(ctx, base, 64);
    constexpr uint32_t kPlaces = 16, kControlsBytes = 116, kMotionBytes = 72;
    // Do they have the same players, and do these press the same buttons?
    if (Load32(first + 8) != Load32(second + 8))
        return 0;
    uint32_t isEqual = 1;
    for (uint32_t i = 0; i < kPlaces && True(isEqual); ++i)
    {
        if ((ShiftBit(i) & Load32(first + 8)) != 0)
            isEqual = Call(ctx, base, player_controls_are_nearly_equal, first + 16 + i * kControlsBytes, second + 16 + i * kControlsBytes);
    }
    // The characters whose movement is given from outside
    if (Load32(first + 4028) != Load32(second + 4028))
        return 0;
    for (uint32_t i = 0; i < kPlaces && True(isEqual); ++i)
    {
        if ((ShiftBit(i) & Load32(first + 4028)) != 0)
            isEqual = Call(ctx, base, player_motions_are_equal, first + 4032 + i * kMotionBytes, second + 4032 + i * kMotionBytes);
    }
    // The two lists of messages that go with this step
    if (True(isEqual))
        isEqual = Call(ctx, base, update_messages_are_equal, first + 5232, second + 5232);
    if (True(isEqual))
        return Call(ctx, base, update_messages_are_equal, first + 5260, second + 5260);
    return isEqual;
})

// Writes facts about the state of the game into a message, so that another console can see whether it has the same state.
//   In:  r3 stream: the message
//        r4 the facts: +0 the step, +8 to +36 numbers, +40 to +64 directions, +76 a place, +88 a check number
//   Out: r3 = 1 if there was room for all
// (name unconfirmed)
H3_REPLACE_INT(823AEA30, bitstream_write_state_check, {
    const uint32_t stream = ctx.r3.u32, facts = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 32);
    const auto Write = [&](uint32_t value, uint32_t bits) { Call(ctx, base, bitstream_write_bits, stream, value, bits); };
    // A real number from "least" to 1, packed into 20 bits. +48 of the message counts the bits of such shortened numbers
    const auto WriteReal = [&](uint32_t at, uint32_t least)
    {
        constexpr uint32_t kBits = 20;
        ctx.f1.f64 = Real(at);
        ctx.f2.f64 = Real(least);
        ctx.f3.f64 = Real(kOne);
        Write(Call(ctx, base, real_quantize, stream, 0u, 0u, kBits, 1u, 0u), kBits);
        Store32(stream + 48, Load32(stream + 48) + kBits);
    };
    // Whole numbers first
    Write(Load32(facts), 32);
    Write(SignedShort(facts + 4), 32);
    Write(SignedShort(facts + 6), 32);
    Call(ctx, base, bitstream_write_memory, stream, facts + 8, 16u);
    Write(SignedShort(facts + 10), 32);
    Write(SignedShort(facts + 12), 32);
    Write(Load32(facts + 16), 32);
    for (uint32_t at = 32; at <= 36; at += 4)
        WriteReal(facts + at, kZero);
    for (uint32_t at = 20; at <= 28; at += 4)
        WriteReal(facts + at, kMinusOne);
    // Directions: 19 bits
    for (uint32_t at = 40; at <= 64; at += 12)
        Write(Call(ctx, base, vector3d_pack_19_bits, facts + at), 19);
    // The place in 16 bits for each direction, then 36 more bytes as they are
    Call(ctx, base, bitstream_write_point, stream, facts + 76, 16u, 0u, 0u);
    Call(ctx, base, bitstream_write_memory, stream, facts + 88, 288u);
    // +24 is how many bits were written, +8 how many bytes there is room for, +20 (byte) an earlier write had no room
    return IsBroken(stream) ? 0 : 1;
})

// Finds the box around all parts of the level that are loaded.
//   In:  r3 box: gets the box (six numbers)
//   Out: r3 = the box
H3_REPLACE_INT(823AEE70, level_get_box, {
    const uint32_t box = ctx.r3.u32;
    constexpr uint32_t kParts = 16, kPartSize = 108, kGeometry = 12, kBoxOfGeometry = 60;
    GuestFrame frame(ctx, base, 16);
    // Begin with a box that is inside out (least value larger than the largest), so that the first real one replaces it. Only the loaded parts count
    const uint32_t loadedParts = Load32(kActiveParts);
    Copy(box, kEmptyBox, 24);
    for (uint32_t part = 0; part < kParts; ++part)
        if ((loadedParts & ShiftBit(part)) != 0)
            Call(ctx, base, box_grow_by_box, box, TagData(Load32(Load32(Load32(kScenario) + 24) + part * kPartSize + kGeometry)) + kBoxOfGeometry);
    return box;
})

// Says whether a point is inside of one of the loaded parts of the level.
//   In:  r3 the point
//   Out: r3 = 1 or 0
H3_REPLACE_INT(823AEF18, point_is_inside_level, {
    const uint32_t point = ctx.r3.u32;
    GuestFrame frame(ctx, base, 48);
    const uint32_t loadedParts = Load32(kActiveParts);
    for (uint32_t part = 0; part < 16; ++part)
    {
        if ((ShiftBit(part) & loadedParts) == 0)
            continue;
        // The level is cut into cells by many planes (a BSP tree). A point in none of the cells is outside, or in a wall
        const uint32_t resources = Call(ctx, base, structure_bsp_get_resources, part);
        const uint32_t leaf = Call(ctx, base, bsp3d_find_leaf, resources, 0u, point);
        // One part of the level that has the point in it is enough
        if (leaf != kNone)
            return 1;
    }
    return 0;
})

// Gives the object that belongs to a shared thing.
//   In:  r3 entity: the shared thing
//   Out: r3 = the object, or kNone
H3_REPLACE_INT(823AF138, simulation_entity_get_object, {
    const uint32_t entity = ctx.r3.u32;
    // The lower half of the number is the place in the table
    if (entity == kNone)
        return kNone;
    if (int32_t(uint32_t(uint16_t(entity))) >= int32_t(Load32(TlsSlot(ctx, tls::kNetworkEntities) + 56)))
        return kNone;
    const uint32_t entrySize = Load32(TlsSlot(ctx, tls::kNetworkEntities) + 36);
    const uint32_t entries = Load32(TlsSlot(ctx, tls::kNetworkEntities) + 68);
    const uint32_t offset = entrySize * uint32_t(uint16_t(entity));
    const uint32_t entry = offset + entries;
    // The upper half must be the same as in the entry. If not, the place was given to another thing since then
    const uint32_t salt = SignedShort(entry);
    if (salt == 0)
        return kNone;
    if (salt != uint32_t(int32_t(entity) >> 16))
        return kNone;
    return Load32(entry + 8);
})

// Gives the object that belongs to a shared thing, if it is of a wanted kind.
//   In:  r3 entity: the shared thing
//        r4 kinds: the wanted kinds (one bit each)
//   Out: r3 = the object, or kNone
H3_REPLACE_INT(823AF198, simulation_entity_get_object_of_kind, {
    const uint32_t entity = ctx.r3.u32, kinds = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    if (entity == kNone)
        return kNone;
    const uint32_t object = Call(ctx, base, simulation_entity_get_object, entity);
    // The kind of the object is in the list of all objects (+3, a byte)
    if (object != kNone && (ShiftBit(uint32_t(Load8(ObjectEntry(ctx, object) + 3))) & kinds) != 0)
        return object;
    return kNone;
})

// Asks for memory for the list of shared things, in the block for one level.
//   In:  r3 owner: gets which piece, and which thread took it
//        r4 bytes: how many bytes
//        r5 name: the name of the piece
//   Out: r3 = where this thread sees it
H3_REPLACE_INT(823AF200, simulation_entities_allocate, {
    constexpr uint32_t kTable384Connect = 0x823AEF88;
    const uint32_t owner = ctx.r3.u32, bytes = ctx.r4.u32, name = ctx.r5.u32;
    GuestFrame frame(ctx, base, 32);
    return TakeStateTable(ctx, base, kSharedBlock, owner, name, bytes, tls::kNetworkEntities, kTable384Connect);
})

// Gives the memory for the list of shared things back.
//   In:  r3 the part: +4 its number
//   Out: r3 = what the called function leaves
H3_REPLACE_INT(823AF2A0, simulation_entities_free, {
    const uint32_t part = ctx.r3.u32;
    Store32(tls::kNetworkEntities + Load32(ctx.r13.u32), 0);
    return Call(ctx, base, shared_buffer_clear_part, 1u, Load32(part + 4));
})
