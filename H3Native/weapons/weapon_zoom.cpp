// How far a weapon's scope zooms, and which parts of an object are too far away to be drawn in full: that depends on the
// zoom, too.
//
// H3Native/README.md explains how to read these functions; names are guesses.

#include "cseries/ppc_float.h"
#include "game/game_state_layout.h"
#include "game_function.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/variables_drawing.h"
#include "types/variables_levels.h"

#include <cstdint>

H3_GAME_FUNCTION(82099D70, unit_get_aiming_object);
H3_GAME_FUNCTION(8209A130, weapon_get_magnification_zoom);
H3_GAME_FUNCTION(820A05D8, weapon_any_trigger_is_held);
H3_GAME_FUNCTION(820C7F60, object_or_parent_is_hidden);
H3_GAME_FUNCTION(8212BA38, unit_get_zoom_magnification);
H3_GAME_FUNCTION(8212BB80, weapon_get_next_zoom_level);
H3_GAME_FUNCTION(822FFCE0, object_get_variant_permutations);
H3_GAME_FUNCTION(822FFFC8, lod_distance_visible);
H3_GAME_FUNCTION(8234CF10, weapon_trigger_is_held);

namespace
{
    using namespace h3::native;
    using namespace h3::native::objects::call_helpers;
    using objects::Load16;
    using objects::Load32;
    using objects::Load8;
    using objects::Single;
    using objects::TlsSlot;
    using objects::LoadS8;
    namespace ppc = cseries::ppc;
    using namespace h3::native::vars;
    namespace tls = h3::native::game::tls;  // the list of each thread: where the parts of the game's state are

    constexpr uint32_t kViewDistanceScale = 0x828368E8;  // how much narrower than usual the picture is, probably
    constexpr uint32_t kDeadDistanceScale = 0x820021A8;  // 1.7
}

// Is any of a weapon's triggers being held, and how long already?
//   In:  r3 weapon; r4 which trigger, or -1 for any; r5 where to put how long (2 bytes, 0xFFFF when that isn't known), or 0
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(820A05D8, weapon_any_trigger_is_held, {
    const uint32_t weapon = ctx.r3.u32, which = ctx.r4.u32, timeOut = ctx.r5.u32;
    GuestFrame frame(ctx, base, 64);
    const uint32_t timeAt = frame.Address(0), triggers = Load32(TagData(Load32(Data(ctx, weapon))) + 1092);
    // Ask for one after the other, until one is held
    Store16(timeAt, 0xFFFF);
    bool isHeld = false;
    for (uint32_t i = 0; int32_t(i) < int32_t(triggers) && !isHeld; ++i)
        if (which == kNone || which == i)
            isHeld = True(Call(ctx, base, weapon_trigger_is_held, weapon, Signed16(i), timeAt));
    if (timeOut != 0)
        Store16(timeOut, Load16(timeAt));
    return isHeld ? 1 : 0;
})

// Gives how far a weapon zooms after the button is pressed once more.
//   In:  r3 weapon; r4 its present level, -1 for not at all
//   Out: r3 = the next level, or -1
// (name unconfirmed)
H3_REPLACE_INT(8212BB80, weapon_get_next_zoom_level, {
    const uint32_t weapon = ctx.r3.u32, level = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    const uint32_t definition = TagData(Load32(Data(ctx, weapon)));
    // While its trigger is held nothing changes
    if (True(Call(ctx, base, weapon_any_trigger_is_held, weapon, kNone, 0u)))
        return level;
    // One more, up to the last one; after that it doesn't zoom
    const int32_t now = Signed16(level), last = Short(definition + 830) - 1;
    if (now >= 0 && now < last)
        return Signed16(now + 1);
    return now == last ? kNone : 0;
})

// Gives how many times larger a unit sees things now.
//   In:  r3 unit; r4 level, -1 for not zoomed
//   Out: f1 = 1 for normal
// (name unconfirmed)
H3_REPLACE_FLOAT(8212BA38, unit_get_zoom_magnification, {
    const uint32_t unit = ctx.r3.u32, level = ctx.r4.u32;
    constexpr uint32_t kNeverZooms = 1;
    GuestFrame frame(ctx, base, 64);
    ppc::FlushModeOff flushModeOff(ctx);
    // {.., +602 (byte) which weapon is in the right hand, .., +608 the four weapons}
    const double one = Real(kOne);
    const uint32_t data = Data(ctx, unit);
    const int32_t slot = Byte(data + 602);
    const uint32_t weapon = slot != -1 ? Load32(data + 608 + uint32_t(slot) * 4) : kNone;
    if (weapon != kNone && Signed16(Call(ctx, base, weapon_get_next_zoom_level, weapon, kNone)) != kNone)
    {
        ctx.f1.f64 = one;
        Call(ctx, base, weapon_get_magnification_zoom, weapon, level);
        return float(ctx.f1.f64);
    }
    if (weapon != kNone && (Load16(TagData(Load32(Data(ctx, weapon))) + 428) & kNeverZooms) != 0)
        return float(one);
    // The weapon has no scope: binoculars. The game's globals say how far they zoom {.., +132 how many levels, +136 the least, +140 the most}
    const uint32_t binoculars = Load32(Load32(kGameGlobalsTag) + 348), step = Signed16(level);
    if (step == kNone)
        return float(one);
    double part = one;
    if (const uint32_t levels = Load32(binoculars + 132); levels != 1)
    {
        // The original converts both numbers on its stack
        Store64(frame.Address(0), uint64_t(int64_t(int32_t(step))));
        Store64(frame.Address(8), uint64_t(int64_t(int32_t(levels - 1))));
        part = Single(ToReal(step) / ToReal(levels - 1));
    }
    const double least = Real(binoculars + 136), span = Single(Real(binoculars + 140) - least);
    return float(Single(span * part + least));
})

// Gives how wide a unit's view is when it zooms.
//   In:  r3 unit; r5 level; f1 the angle without zoom
//   Out: f1 = the angle
// (name unconfirmed)
H3_REPLACE_FLOAT(8212B9D0, unit_get_zoomed_field_of_view, {
    const uint32_t unit = ctx.r3.u32, level = ctx.r5.u32;
    constexpr uint32_t kLeastAngle = 0x820587D4, kMostAngle = 0x820587D0;  // 0.03141593 and 3.110177: almost nothing, and almost 180 degrees
    GuestFrame frame(ctx, base, 16);
    ppc::FlushModeOff flushModeOff(ctx);
    const double angle = ctx.f1.f64;
    Call(ctx, base, unit_get_zoom_magnification, unit, level);
    const double zoom = ctx.f1.f64;
    if (zoom == Real(kOne))
        return float(angle);
    // An angle that can't be drawn stays as it was
    const double zoomed = Single(angle / zoom);
    return float(zoomed > Real(kLeastAngle) && zoomed < Real(kMostAngle) ? zoomed : angle);
})

// Whether something is near enough to be drawn in full (LOD: "level of detail").
//   In:  r5 {+12 up to which distance, +32 what is drawn instead, or NONE}; r7 1 when it is drawn in full now, 0 when
//        not; f1 how far away it is
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(822FFFC8, lod_distance_visible, {
    const uint32_t lod = ctx.r5.u32, wasFull = ctx.r7.u32;
    constexpr uint32_t kPlayerBytes = 880, kControlBytes = 108;
    GuestFrame frame(ctx, base, 64);
    ppc::FlushModeOff flushModeOff(ctx);
    // In a cinematic everything is drawn in full
    const auto IsInCinematic = [&] {
        const uint32_t cinematics = TlsSlot(ctx, tls::kCinematics);
        return cinematics != 0 && Load8(cinematics + 5) != 0;
    };
    // With a narrow picture things look nearer
    double distance = ctx.f1.f64;
    if (!IsInCinematic() && Load8(TlsSlot(ctx, tls::kPlayersGlobals) + 216) == 0)
        if (const double scale = Real(kViewDistanceScale); scale > Real(kAlmostNothing))
            distance = Single(distance / scale);
    // Whose view is drawn now? Through a scope things look nearer, too
    double zoom = Real(kOne);
    const uint32_t user = Load32(Load32(kViewNow) + 10688);
    const uint32_t player = user != kNone ? Load32(TlsSlot(ctx, tls::kPlayerMappingGlobals) + 184 + user * 4) : kNone;
    const uint32_t playerAt = player != kNone ? TlsElement(ctx, tls::kPlayers, player, kPlayerBytes) : 0;
    if (const uint32_t unit = playerAt != 0 ? Load32(playerAt + 40) : kNone; unit != kNone)
        if (const uint32_t watcher = Call(ctx, base, unit_get_aiming_object, unit); watcher != kNone)
        {
            const uint32_t level = Load16(TlsSlot(ctx, tls::kPlayerControlGlobals) + user * kControlBytes + 1002);
            Call(ctx, base, unit_get_zoom_magnification, watcher, level);
            zoom = ctx.f1.f64;
        }
    // Without something simpler to draw instead, and without a limit, it is always drawn in full
    const double limit = Single(Real(lod + 12) * zoom);
    if (Load32(lod + 32) == kNone || IsInCinematic() || limit == Real(kZero))
        return 1;
    // Whatever it is now, it stays for half a unit more: otherwise it could flicker back and forth
    if (Signed8(wasFull) == 0)
        distance = Single(distance + Real(kHalf));
    else if (Signed8(wasFull) == 1)
        distance = Single(distance - Real(kHalf));
    return distance > limit ? 0 : 1;
})

// Works out how an object is drawn: in full or simpler, and which version of each part.
//   In:  r3 object; r5 passed on; r6 where to put the versions; r7 (byte) 1 when it is drawn in full now, 0 when not; r8 where to put whether
//          it is (byte); f1 how far away it is
//   Out: r3 = 1 when it was asked whether it is near enough, else 0
// (name unconfirmed)
H3_REPLACE_INT(822FFBB8, object_get_lod_permutations, {
    const uint32_t object = ctx.r3.u32, versionsOut = ctx.r6.u32, wasFull = ctx.r7.u32, isFullOut = ctx.r8.u32;
    constexpr uint32_t kIsAlwaysFull = 0x80000, kIsDead = 4;
    GuestFrame frame(ctx, base, 48);
    ppc::FlushModeOff flushModeOff(ctx);
    const double distance = ctx.f1.f64;
    if (True(Call(ctx, base, object_or_parent_is_hidden, object)))
        return 0;
    // Without a model there is nothing to choose
    const uint32_t data = Data(ctx, object), modelTag = Load32(TagData(Load32(data)) + 64);
    if (modelTag == kNone)
        return 0;
    uint32_t result = 0;
    if ((Load32(data + 4) & kIsAlwaysFull) == 0)
    {
        // A dead character counts as farther away
        ctx.f1.f64 = (Load32(data + 276) & kIsDead) != 0 ? Single(distance * Real(kDeadDistanceScale)) : distance;
        const uint32_t isFull = Signed8(Call(ctx, base, lod_distance_visible, object, 0u, TagData(modelTag) + 64, 1u, wasFull));
        Store8(isFullOut, int32_t(isFull) > 0 ? 1 : 0);
        result = isFull != kNone ? 1 : 0;
    }
    Call(ctx, base, object_get_variant_permutations, object, modelTag, versionsOut);
    return result;
})
