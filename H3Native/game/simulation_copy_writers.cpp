// Functions that copy whole records with the game's own function for copying memory: into tables, or into what is given back.
//
// H3Native/README.md explains how to read these functions; names are guesses.

#include "ai/actor_questions.h"
#include "cseries/data_array.h"
#include "cseries/ppc_float.h"
#include "game/game_state_layout.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "replace_behind_hook.h"
#include "types/behavior_names.h"
#include "types/variables_ai.h"
#include "types/variables_levels.h"

#include <algorithm>
#include <cmath>
#include <cstdint>

H3_GAME_FUNCTION(820C4968, actor_stimulus_recent);
H3_GAME_FUNCTION(8221C388, joined_table_get_by_handle);
H3_GAME_FUNCTION(8258E090, memory_copy);

namespace
{
    using namespace h3::native;
    using namespace h3::native::objects::call_helpers;
    using namespace h3::native::ai::questions;
    using objects::Load16;
    using objects::Load32;
    using objects::Load8;
    using objects::Single;
    using objects::TlsSlot;
    namespace tls = h3::native::game::tls;  // the list of each thread: where the parts of the game's state are
    namespace ppc = cseries::ppc;
    using namespace h3::native::vars;
    namespace behaviors = h3::native::behaviors;  // the numbers of what AI characters do

    constexpr uint32_t kRealPlaneEpsilon = 0x8200215C;  // 0.000244 (1 / 4096)

    // a1 * a2 + b1 * b2 + c1 * c2, rounded after each step as the original did
    double Sum(double a1, double a2, double b1, double b2, double c1, double c2)
    {
        return Single(c1 * c2 + Single(b1 * b2 + Single(a1 * a2)));
    }
}

// Works out how each part of an object looks: the model has its own numbers for "damaged", "without a helmet" and so on.
//   In:  r3 where to put it {model, +4 one byte for each part, +20 NONE}; r4 model's table, or 0 {+160 how many, +164 for each part 20 bytes
//          {+4 its place, +8 how many looks, +12 the looks, 8 bytes each}}; r5 model; r6 how it should look, one byte for each part, or 0
//   Out: r3 is a leftover
// (name unconfirmed)
H3_REPLACE_INT(8209F8F0, mapped_bytes_set, {
    const uint32_t out = ctx.r3.u32, table = ctx.r4.u32, model = ctx.r5.u32, wanted = ctx.r6.u32;
    constexpr int32_t kParts = 16;
    constexpr uint32_t kPartBytes = 20, kLookBytes = 8, kNoLook = 255;
    Store32(out, model);
    Store32(out + 20, kNone);
    // As it usually looks
    if (wanted == 0)
    {
        FillWords(out + 4, 0, 4);
        return out;
    }
    // No table: the numbers are the same
    if (table == 0)
        return Call(ctx, base, memory_copy, out + 4, wanted, kParts);
    // Nothing is chosen for any part yet
    FillWords(out + 4, kNone, 4);
    const int32_t count = std::min(int32_t(Load32(table + 160)), kParts);
    for (int32_t i = 0; i < count; i++)
    {
        // Each part says where its choice goes; one that isn't valid is left out
        const uint32_t part = Load32(table + 164) + uint32_t(i) * kPartBytes, place = Signed8(Load8(part + 4));
        const int32_t choice = Byte(wanted + uint32_t(i));
        if (place == kNone || choice < 0 || choice >= int32_t(Load32(part + 8)))
            continue;
        // The table says which look that is for the model
        const uint32_t look = Load8(Load32(part + 12) + uint32_t(choice) * kLookBytes + 5);
        if (look != kNoLook)
            Store8(out + 4 + place, look);
    }
    return out;
})

// Notes a mark over a player or an object in a table with 20 places: over the old one, or in place of the oldest. (A hook in
// H3Recomp/hooks/event_payload_init.cpp sets the unused letters of the mark's name to 0 first.) A mistake of the original: when all 20
// were made in this same moment, it finds no oldest one and writes in front of its table. So do we.
//   In:  r3 table {20 marks of 112 bytes {for whom, +44 in use, +48 when, ..}, +2240 the special one, +2288 its number}; r4 mark (44 bytes)
//   Out: r3 = where it is now
// (name unconfirmed)
H3_REPLACE_BEHIND_HOOK_INT(82133240, keyed_record_store, {
    const uint32_t table = ctx.r3.u32, mark = ctx.r4.u32;
    constexpr int32_t kPlaces = 20;
    constexpr uint32_t kPlaceBytes = 112, kMarkBytes = 44;
    GuestFrame frame(ctx, base, 32);
    // There is one for the same already: write over it
    for (int32_t i = 0; i < kPlaces; i++)
    {
        const uint32_t place = table + uint32_t(i) * kPlaceBytes;
        if (Load8(place + 44) == 0 || Load32(place) != Load32(mark))
            continue;
        Call(ctx, base, memory_copy, place, mark, kMarkBytes);
        Store32(place + 48, Load32(TlsSlot(ctx, tls::kGameTimeGlobals) + 12));
        return place;
    }
    // Else take the first free place, or the oldest. (Were all 20 made just now, none is older; then the original writes in front of the
    // table, and so do we)
    const uint32_t time = TlsSlot(ctx, tls::kGameTimeGlobals) + 12;
    int32_t oldest = int32_t(Load32(time)), chosen = -1;
    bool isFree = false;
    for (int32_t i = 0; i < kPlaces && !isFree; i++)
    {
        const uint32_t place = table + uint32_t(i) * kPlaceBytes;
        const int32_t since = int32_t(Load32(place + 48));
        isFree = Load8(place + 44) == 0;
        if (isFree || since < oldest)
        {
            chosen = i;
            oldest = since;
        }
    }
    // That one was picked out as something special: not any more
    if (!isFree && chosen == int32_t(Load32(table + 2288)))
    {
        Store32(table + 2240, kNone);
        Store32(table + 2288, kNone);
    }
    // Copy the mark there, and note that it is used, and since when
    const uint32_t place = table + uint32_t(chosen) * kPlaceBytes;
    Call(ctx, base, memory_copy, place, mark, kMarkBytes);
    Store32(place + 100, kNone);
    Store8(place + 44, 1);
    Store32(place + 104, 0);
    Store32(place + 48, Load32(time));
    return place;
})

// Gives where a part of a tag's data (a "resource") is in the level's file, and how to check it.
//   In:  r3 the file {+4 its tables}; r4 which part; r5 where to put it {0, +4 a word, +8 and +12 how it is packed, +16 whether it has a
//          checksum, +17 the checksum}
//   Out: r3 = 1
// (name unconfirmed)
H3_REPLACE_INT(82141B80, definition_summary_get, {
    const uint32_t file = ctx.r3.u32, which = ctx.r4.u32, out = ctx.r5.u32;
    constexpr uint32_t kChecksumBytes = 20, kHasChecksum = 0x21, kNoOwnWay = 0xFFFF, kOwnWay = 0x80000000;
    GuestFrame frame(ctx, base, 32);
    const uint32_t part = Call(ctx, base, joined_table_get_by_handle, Load32(file + 4), which);
    Store32(out, 0);
    Store32(out + 4, Load32(part + 12));
    const bool hasChecksum = (Load8(part + 2) & kHasChecksum) != 0;
    if (hasChecksum)
        Call(ctx, base, memory_copy, out + 17, part + 24, kChecksumBytes);
    Store8(out + 16, hasChecksum);
    // How is it packed? In one of the game's ways, which have numbers; NONE stays NONE
    if (Load16(part + 86) == kNoOwnWay)
    {
        Store32(out + 8, Load32(part + 16));
        const uint32_t way = Signed8(Load8(part + 3));
        Store32(out + 12, way == kNone ? kNone : way & ~kOwnWay);
        return 1;
    }
    // Or in a way that the file itself describes (16 bytes for each). The highest bit tells the two apart
    Store32(out + 8, Load32(Load32(Load32(Load32(file + 4)) + 4) + SignedShort(part + 86) * 16));
    Store32(out + 12, SignedShort(part + 86) | kOwnWay);
    return 1;
})

namespace
{
    // The file in which this part is, as the game notes it (28 bytes) {+12 the file, +20 where its parts begin}
    uint32_t FileOf(uint32_t files, uint32_t part)
    {
        constexpr uint32_t kFileBytes = 28, kShared = 0x2B0A8, kOpenFiles = 0x2B0BC;
        // -1 is the level's own file, -2 and 3 a special one, the others are shared between levels
        const int32_t which = Short(part + 4);
        const bool isSpecial = which == -2 || which == 3;
        const uint32_t number = Load32(isSpecial ? files + 60 : files + kShared + uint32_t(which + 1) * 4);
        return Element(Load32(files + kOpenFiles), number, kFileBytes);
    }
}

// Gives in which file and where in it a part of a tag's data is.
//   In:  r3 the files that are open; r4 which part; r5 where to put it {file, place, size}
//   Out: r3 = 1
// (name unconfirmed)
H3_REPLACE_INT(821019E0, definition_reference_get, {
    const uint32_t files = ctx.r3.u32, which = ctx.r4.u32, out = ctx.r5.u32;
    constexpr uint32_t kTables = 0x2ACB4;
    GuestFrame frame(ctx, base, 16);
    // The part's entry: {.., +4 in which file, +8 where in it, +12 how large}
    const uint32_t part = Call(ctx, base, joined_table_get_by_handle, Load32(files + kTables), which);
    Store32(out, Load32(FileOf(files, part) + 12));
    Store32(out + 4, Load32(FileOf(files, part) + 20) + Load32(part + 8));
    Store32(out + 8, Load32(part + 12));
    return 1;
})

// Notes for the physics that two things touch each other, unless it is known already. 128 at most.
//   In:  r3 table {+8 how many, +12 the contacts, 124 bytes each {with what, +4 the record}}; r4 with what; r5 record (48 bytes)
//   Out: r3 = 1 when it is new, else 0
// (name unconfirmed)
H3_REPLACE_INT(8222E550, keyed_table_append, {
    const uint32_t table = ctx.r3.u32, other = ctx.r4.u32, contact = ctx.r5.u32;
    constexpr uint32_t kMost = 128, kContactBytes = 124, kRecordBytes = 48;
    GuestFrame frame(ctx, base, 16);
    const uint32_t count = Load32(table + 8);
    if (count >= kMost)
        return 0;
    // Is this one in there already? The first and the third word together say which contact it is
    for (uint32_t i = 0; i < count; i++)
    {
        const uint32_t known = table + 12 + i * kContactBytes + 4;
        if (Load32(known + 8) == Load32(contact + 8) && Load32(known) == Load32(contact))
            return 0;
    }
    // A new one at the end: what it touches, and then the record
    const uint32_t place = table + 12 + count * kContactBytes;
    Store32(table + 8, count + 1);
    Store32(place, other);
    Call(ctx, base, memory_copy, place + 4, contact, kRecordBytes);
    return 1;
})

// Moves an effect that is already there: new place, speed and strength.
//   In:  r3 effect; r6 matrix for its places, or 0; r7 speed, or 0; r8 two more numbers, or 0; r9 plane that it must stay in front of, or 0;
//        f1 and f2 how strong
//   Out: r3 = 1, or 0 when the effect is gone
// (name unconfirmed)
H3_REPLACE_INT(8223B1E0, source_points_update, {
    const uint32_t effectId = ctx.r3.u32, matrix = ctx.r6.u32, speed = ctx.r7.u32, pair = ctx.r8.u32, plane = ctx.r9.u32;
    constexpr uint32_t kDefinitionChanges = 0x20, kWasMoved = 0x200, kPlaceBytes = 64, kMatrixBytes = 52;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 96);
    const uint32_t effect = cseries::DatumTryAndGet(TlsSlot(ctx, tls::kEffects), effectId);
    if (effect == 0)
        return 0;
    const uint32_t definition = TagData(Load32(effect + 8));
    if ((Load32(effect + 4) & kDefinitionChanges) == 0)
        Store32(effect + 4, Load32(effect + 4) | kWasMoved);
    if (speed != 0)
        Copy(effect + 36, speed, 12);
    if (pair != 0)
    {
        // Read both first; they could be in the same place
        const uint32_t first = Load32(pair), second = Load32(pair + 4);
        Store32(effect + 84, first);
        Store32(effect + 88, second);
    }
    StoreFloat(effect + 76, ctx.f1.f64);
    StoreFloat(effect + 80, ctx.f2.f64);
    if (matrix == 0)
        return 1;
    // For each place that the definition names, the effect has a chain of places in the world
    for (int32_t i = 0; i < int32_t(Load32(definition + 32)); i++)
    {
        for (uint32_t next = Load32(effect + 92 + uint32_t(i) * 4); next != kNone;)
        {
            // It takes over the matrix, but always with the size 1
            const uint32_t place = TlsElement(ctx, tls::kEffectLocations, next, kPlaceBytes), position = place + 52;
            Call(ctx, base, memory_copy, place + 12, matrix, kMatrixBytes);
            next = Load32(place + 8);
            StoreFloat(place + 12, Real(kOne));
            if (plane == 0)
                continue;
            // How far in front of the plane is it?
            const double x = Real(plane), y = Real(plane + 4), z = Real(plane + 8);
            const double along = Sum(Real(position + 8), z, Real(position + 4), y, Real(position), x), distance = Single(along - Real(plane + 12));
            if (!(distance < Real(kRealPlaneEpsilon)))
                continue;
            // Behind it: move it straight to the plane, and then a tiny bit in front of it. The plane's direction may have any length, so
            // divide by the square of that
            const double length = Sum(z, z, y, y, x, x), back = length == 0.0 ? 0.0 : ppc::Neg(Single(distance / length));
            for (uint32_t axis = 0; axis < 12; axis += 4)
                StoreFloat(position + axis, Single(Real(plane + axis) * back + Real(position + axis)));
            for (uint32_t axis = 0; axis < 12; axis += 4)
                StoreFloat(position + axis, Single(Real(plane + axis) * Real(kRealPlaneEpsilon) + Real(position + axis)));
        }
    }
    return 1;
})

// Whether an actor stays in cover, or looks out of it for a moment.
//   In:  r3 actor; r4 the behavior's state (60 bytes) {+36 flags: 4 it may look out, 8 it is time, 64 it looks out}; r5 where the next one's
//          state goes
//   Out: r3 = 68 (cover_peek), -2 (go on) or -1 (over)
// (name from the game's own list of behaviors: "cover")
H3_REPLACE_INT(820CAD60, behavior_cover_check, {
    const uint32_t actorId = ctx.r3.u32, state = ctx.r4.u32, next = ctx.r5.u32;
    constexpr uint32_t kMayLookOut = 4, kIsTime = 8, kLooksOut = 0x40, kStateBytes = 60, kEntryBytes = 12;
    constexpr uint32_t kGoOn = uint32_t(-2), kIsOver = uint32_t(-1);
    GuestFrame frame(ctx, base, 32);
    if ((Load16(state + 36) & kIsTime) == 0)
        return kGoOn;
    // Note that it was looked at in this round
    Store32(Load32(kBehaviorTable + behaviors::kCover * kEntryBytes) + 8, Load32(kBehaviorRound));
    // It can't look out when it is about to come out together with others, or may not
    if (!True(Call(ctx, base, actor_stimulus_recent, actorId, behaviors::kGroupEmerge)) && (Load16(state + 36) & kMayLookOut) != 0
        && !WasTriedInThisRound(behaviors::kCoverPeek) && IsBehaviorAllowed(behaviors::kCoverPeek))
    {
        // It begins with the same state
        Call(ctx, base, memory_copy, next, state, kStateBytes);
        Store16(state + 36, Load16(state + 36) | kLooksOut);
        return behaviors::kCoverPeek;
    }
    Store16(state + 36, Load16(state + 36) & ~kLooksOut);
    return kIsOver;
})
