// Questions about the game's state, animations, sounds and HUD widgets
// (docs/ROADMAP.md 6.3 readers; addresses 8212, 8213, 821A). Decompiled with
// H3_REPLACE_INT / _FLOAT (replace.h); they store nothing but buffers in
// their own frame. Names are guesses ("name unconfirmed").

#include "cseries/ppc_float.h"
#include "guest_call.h"
#include "objects/object_reads.h"
#include "replace.h"

#include <bit>
#include <cmath>
#include <cstdint>
#include <optional>

PPC_EXTERN_FUNC(sub_82088C60);  // tag resource lookup
PPC_EXTERN_FUNC(sub_8208DBD0);  // slot_list_find_last
PPC_EXTERN_FUNC(sub_82098C90);  // pow
PPC_EXTERN_FUNC(sub_8209B308);  // vector3d_normalize
PPC_EXTERN_FUNC(sub_820ED598);  // matrix4x3_transform_vector
PPC_EXTERN_FUNC(sub_820F9610);  // log
PPC_EXTERN_FUNC(sub_821264E8);
PPC_EXTERN_FUNC(sub_82127D60);  // vector3d_project
PPC_EXTERN_FUNC(sub_8212B7D0);  // vectors_are_perpendicular_units
PPC_EXTERN_FUNC(sub_8212B8F8);  // vector3d_in_world_bounds
PPC_EXTERN_FUNC(sub_82205AF8);  // vector3d_is_finite
PPC_EXTERN_FUNC(sub_823CFC80);
PPC_EXTERN_FUNC(sub_824E43E8);  // hud_animation_position_get

namespace
{
    namespace objects = h3::native::objects;
    namespace ppc = h3::native::cseries::ppc;
    using h3::native::Call;
    using h3::native::GuestFrame;
    using objects::Load16;
    using objects::Load32;
    using objects::Load8;
    using objects::Single;

    constexpr uint32_t kNone = 0xFFFFFFFF;
    constexpr uint32_t kRealZero = 0x8202251C;         // 0.0
    constexpr uint32_t kRealOne = 0x820221FC;          // 1.0
    constexpr uint32_t kSmallest = 0x8203AA78;         // 0.001
    constexpr uint32_t kSoundGlobals = 0x827D1F10;     // -> listeners, 80 bytes each
    constexpr uint32_t kObjects = 168;                 // TLS

    double Real(uint32_t address) { return double(objects::LoadFloat(address)); }
    void StoreReal(uint32_t address, double value) { h3::GuestRef<uint32_t>(address) = objects::SingleBits(value); }
    bool Finite(uint32_t address) { return (Load32(address) & 0x7F800000) != 0x7F800000; }
    uint32_t ObjectData(const PPCContext& ctx, uint32_t object)
    {
        return Load32(Load32(objects::TlsSlot(ctx, kObjects) + 68) + ((object << 4) & 0x000FFFF0) + 12);
    }

    // A finite value in [least, most].
    bool FiniteWithin(uint32_t address, double least, double most)
    {
        return Finite(address) && Real(address) >= least && Real(address) <= most;
    }

    // A widget collection's source (+8 set: +12).
    uint32_t WidgetSource(uint32_t holder) { return Load32(holder + 8) != 0 ? Load32(holder + 12) : 0; }

    // The index of the widget state's slot (84 bytes, key at +20) for the key, 5 for none.
    uint32_t WidgetSlot(uint32_t state, uint32_t key)
    {
        uint32_t i = 0;
        while (i < 5 && Load32(state + 20 + i * 84) != key)
            i++;
        return i;
    }
}

// object_list_item_at(r3 object, r4 s16 index) -> item index (from 1) of the
// object's list (TLS 460: 12 bytes each, +8 the first link; links in the data
// array of TLS 620: +4 the item, +8 the next), NONE past its end.
H3_REPLACE_INT(82120488, object_list_item_at, {
    uint32_t object = ctx.r3.u32;
    if (object == kNone)
        return kNone;
    uint32_t link = Load32(Load32(objects::TlsSlot(ctx, 460) + 68) + (object & 0xFFFF) * 12 + 8), item = kNone;
    uint32_t links = objects::TlsSlot(ctx, 620);
    int32_t left = int16_t(ctx.r4.u32);
    do
    {
        item = kNone;
        if (link != kNone)
        {
            uint32_t entry = Load32(links + 68) + (link & 0xFFFF) * Load32(links + 36);
            item = Load32(entry + 4);
            link = Load32(entry + 8);
        }
    } while (left-- > 0 && item != kNone);
    return item;
})

// network_session_busy() -> sub_821264E8, or 1 while the state (+472) is 1 or
// 3 with a pending word (+476).
H3_REPLACE_INT(82126490, network_session_busy, {
    constexpr uint32_t kState = 0x8280A6B8;  // lis -32127 - 22856
    uint32_t active = Call(ctx, base, sub_821264E8, ctx.r3.u32);
    if ((active & 0xFF) != 0)
        return active;
    uint32_t state = Load32(kState + 472);
    return (state == 1 || state == 3) && Load32(kState + 476) != 0 ? 1u : active;
})

// network_sessions_active() -> whether one of the three sessions is in use:
// the third's state set, the first's not 0 or 4 to 9, or sub_823CFC80 of it.
H3_REPLACE_INT(821264E8, network_sessions_active, {
    constexpr uint32_t kSessions = 0x82F11308;  // byte 0 ready, +88 / +92 / +96 sessions
    constexpr uint32_t kStateOffset = 0x679F8;
    bool ready = Load8(kSessions) != 0;
    uint32_t squad = ready ? Load32(kSessions + 88) : 0, target = ready ? Load32(kSessions + 92) : 0;
    uint32_t group = ready ? Load32(kSessions + 96) : 0;
    if (Load32(target + kStateOffset) != 0)
        return 1;
    uint32_t state = Load32(group + kStateOffset);
    if (state != 0 && (state < 4 || state >= 10 || (Call(ctx, base, sub_823CFC80, group) & 0xFF) != 0))
        return 1;
    return Load32(squad + kStateOffset) != 0 && (Call(ctx, base, sub_823CFC80, squad) & 0xFF) != 0 ? 1u : 0u;
})

// channel_next_used(r3 channel or 0) -> the first used (+2672) channel (4328
// bytes) after it, or of all with 0; 0 for none.
H3_REPLACE_INT(82126A50, channel_next_used, {
    constexpr uint32_t kReady = 0x827FC4F8;
    constexpr uint32_t kChannels = 0x82F28D88;
    constexpr uint32_t kBytes = 4328;
    constexpr uint32_t kEnd = kChannels + 0x20000 + 11800;
    uint32_t channel = ctx.r3.u32;
    if (Load8(kReady) == 0)
        return 0;
    for (channel = channel == 0 ? kChannels + 4376 : channel + kBytes; channel < kEnd; channel += kBytes)
        if (Load32(channel + 2672) != 0)
            return channel;
    return 0;
})

// packed_entry_byte(r3 tables, r4 set, r5 bit, r6 offset) -> the signed byte
// of the entry (84 bytes) whose index is the number of the set's mask bits
// (+12) below the bit.
H3_REPLACE_INT(821274C8, packed_entry_byte, {
    uint32_t tables = ctx.r3.u32, set = Load32(tables + 88) + ctx.r4.u32 * 36;
    uint32_t index = uint32_t(std::popcount(Load32(set + 12) & (objects::ShiftBit(ctx.r5.u32) - 1)));
    uint32_t entries = Load32(Load32(tables + 64) + Load32(set + 4) * 44 + 24);
    return uint32_t(objects::LoadS8(Load32(entries + index * 84 + 40) + ctx.r6.u32));
})

// disc_distance(r3 structure, r4 disc: plane index +4, center +8, radius +20;
// r5 point) -> the point's distance from the disc on its plane.
H3_REPLACE_FLOAT(82127C50, disc_distance, {
    uint32_t resource = ctx.r3.u32 + 880, disc = ctx.r4.u32, point = ctx.r5.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    uint32_t data = Load32(resource + 20) != 0 ? Call(ctx, base, sub_82088C60, resource + 12, disc, point) : Load32(resource + 4);
    uint32_t plane = Load32(Load32(data + 4) + 16) + Load32(disc + 4) * 16;
    GuestFrame frame(ctx, base, 144 - 80);
    uint32_t offset = frame.Address(0), across = frame.Address(16), along = frame.Address(32);
    for (uint32_t i = 0; i < 12; i += 4)
        StoreReal(offset + i, Single(Real(point + i) - Real(disc + 8 + i)));
    Call(ctx, base, sub_82127D60, offset, plane, along, across);
    double radius = Real(disc + 20);
    double square = Single(Real(across + 8) * Real(across + 8));
    square = Single(Real(across + 4) * Real(across + 4) + square);
    square = Single(Real(across) * Real(across) + square);
    double height = Single(Real(plane + 8) * Real(along + 8));
    height = Single(Real(plane + 4) * Real(along + 4) + height);
    height = Single(Real(plane) * Real(along) + height);
    if (!(square > Single(radius * radius)))
        return float(ppc::Abs(height));
    double beyond = Single(Single(std::sqrt(square)) - radius);
    return float(std::sqrt(Single(beyond * beyond + Single(height * height))));
})

// sound_doppler_pitch(r3 listener, r4 source: position +0, velocity +28) ->
// the pitch change in cents from both speeds along the line between them
// (ratio held in 0.125 to 4, times 1731.23).
H3_REPLACE_FLOAT(82129E48, sound_doppler_pitch, {
    constexpr uint32_t kSpeedOfSound = 0x8203AA68, kLeastRatio = 0x82029C6C, kMostRatio = 0x8202A1A4;
    constexpr uint32_t kMostRatioDouble = 0x82058960, kLeastRatioDouble = 0x82058958;
    constexpr uint32_t kCentsPerLog = 0x82000D10;
    uint32_t source = ctx.r4.u32, listener = Load32(kSoundGlobals) + ctx.r3.u32 * 80 + 172;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 144 - 80);
    uint32_t line = frame.Address(0), velocity = frame.Address(16);
    for (uint32_t i = 0; i < 12; i += 4)
        StoreReal(line + i, Single(Real(source + i) - Real(listener + 52 + i)));
    Call(ctx, base, sub_8209B308, line);
    Call(ctx, base, sub_820ED598, listener + 12, listener + 64, velocity);
    double x = Real(line), y = Real(line + 4), z = Real(line + 8);
    double toward = Single(Real(velocity + 8) * z + Single(Real(velocity) * x));
    toward = Single(-(Real(velocity + 4) * y + toward));
    double away = Single(Real(source + 36) * z + Single(Real(source + 32) * y));
    away = Single(Real(source + 28) * x + away);
    double sound = Real(kSpeedOfSound), least = Real(kSmallest);
    double speed = Single(away + sound);
    if (!(speed > least))
        speed = least;
    double ratio = Single(Single(sound - toward) / speed);
    if (!(ratio > Real(kLeastRatio)))
        ratio = ppc::LoadDouble(kLeastRatioDouble);
    else if (!(ratio < Real(kMostRatio)))
        ratio = ppc::LoadDouble(kMostRatioDouble);
    ctx.f1.f64 = Single(ratio);
    sub_820F9610(ctx, base);
    return float(Single(ctx.f1.f64) * Real(kCentsPerLog));
})

// string_id_entry_find(r3 slot) -> its last entry with key 0x100CB, else 0x100CC.
H3_REPLACE_INT(8212AC48, string_id_entry_find, {
    constexpr uint32_t kLists = 0x83142940;
    uint32_t slot = ctx.r3.u32;
    uint32_t entry = Call(ctx, base, sub_8208DBD0, kLists, slot, 0x100CBu);
    return entry != 0 ? entry : Call(ctx, base, sub_8208DBD0, kLists, slot, 0x100CCu);
})

// camera_observer_valid(r3 command) -> bool: unused (+0 bit 0 clear), or
// perpendicular axes, positions in the world, a finite velocity, distance in
// [0, 50000], field of view in [1, 150] degrees and time in [0, 3600].
H3_REPLACE_INT(8212B648, camera_observer_valid, {
    uint32_t command = ctx.r3.u32;
    if (command == 0)
        return 0;
    if ((Load32(command) & 1) == 0)
        return 1;
    if ((Call(ctx, base, sub_8212B7D0, command + 44, command + 56) & 0xFF) == 0
        || (Call(ctx, base, sub_8212B8F8, command + 4) & 0xFF) == 0 || (Call(ctx, base, sub_8212B8F8, command + 16) & 0xFF) == 0
        || (Call(ctx, base, sub_82205AF8, command + 68) & 0xFF) == 0)
        return 0;
    constexpr uint32_t kMostDistance = 0x82761478, kLeastView = 0x82761458, kMostView = 0x8276145C, kMostTime = 0x82035D9C;
    return FiniteWithin(command + 36, Real(kRealZero), Real(kMostDistance))
            && FiniteWithin(command + 40, Real(kLeastView), Real(kMostView))
            && FiniteWithin(command + 148, Real(kRealZero), Real(kMostTime))
        ? 1u
        : 0u;
})

// hud_intro_scale_get() -> the first value of the running HUD animation (TLS
// 248: tag +0, time +8; the tag's block +80 / +84), 1.0 without one.
H3_REPLACE_FLOAT(8212BC50, hud_intro_scale_get, {
    uint32_t playing = objects::TlsSlot(ctx, 248), tag = Load32(playing);
    float one = objects::LoadFloat(kRealOne);
    if (tag == kNone)
        return one;
    uint32_t definition = objects::RawTagAddress(tag);
    if (Load32(definition + 80) == 0)
        return one;
    uint32_t block = Load32(definition + 84);
    if (block == 0 || Load32(block) == 0)
        return one;
    GuestFrame frame(ctx, base, 112 - 80);
    Call(ctx, base, sub_824E43E8, Load32(block + 4), Load32(playing + 8), frame.Address(0), frame.Address(8), frame.Address(8));
    return objects::LoadFloat(frame.Address(0));
})

// weapon_ammo_total(r3 weapon, r4 magazine, r5 only its own) -> the rounds
// (s16 +570, 24 bytes per magazine), with those of the holder's (+364) other
// weapons (four at +608) of the same definition.
H3_REPLACE_INT(82130378, weapon_ammo_total, {
    uint32_t weapon = ctx.r3.u32, offset = ctx.r4.u32 * 24 + 570;
    uint32_t data = ObjectData(ctx, weapon), holder = Load32(data + 364);
    uint32_t rounds = uint32_t(objects::LoadS16(data + offset));
    if (holder == kNone || (ctx.r5.u32 & 0xFF) != 0)
        return rounds;
    uint32_t carried = ObjectData(ctx, holder) + 608;
    for (uint32_t i = 0; i < 4; i++)
    {
        uint32_t other = Load32(carried + i * 4);
        if (other == kNone || other == weapon)
            continue;
        uint32_t otherData = ObjectData(ctx, other);
        if (Load32(otherData) == Load32(data))
            rounds += uint32_t(objects::LoadS16(otherData + offset));
    }
    return rounds;
})

// slots_in_use_count(r3 slots) -> how many of 16 (24 bytes) have bytes +23
// and +20 set.
H3_REPLACE_INT(82130D90, slots_in_use_count, {
    uint32_t count = 0;
    for (uint32_t i = 0, slot = ctx.r3.u32; i < 16; i++, slot += 24)
        if (Load8(slot + 23) != 0 && Load8(slot + 20) != 0)
            count++;
    return count;
})

// sphere_list_find(r3 spheres, r4 point, r5 use the second radius) -> the
// first used one of 8 (40 bytes: center +16, radii +28 / +32) around the
// point, else NONE.
H3_REPLACE_INT(82132478, sphere_list_find, {
    uint32_t sphere = ctx.r3.u32, point = ctx.r4.u32, radiusAt = (ctx.r5.u32 & 0xFF) != 0 ? 32 : 28;
    ppc::FlushModeOff flushModeOff(ctx);
    for (uint32_t i = 0; i < 8; i++, sphere += 40)
    {
        if (Load8(sphere) == 0)
            continue;
        double radius = Real(sphere + radiusAt);
        double x = Single(Real(sphere + 16) - Real(point)), y = Single(Real(sphere + 20) - Real(point + 4));
        double z = Single(Real(sphere + 24) - Real(point + 8));
        if (Single(y * y + Single(x * x + Single(z * z))) < Single(radius * radius))
            return i;
    }
    return kNone;
})

// widget_flags_any(r3 state, r4 / r5 sources, r6 slot key or NONE) -> whether
// one of the sources' flags is set: u16 +32 in the state's (+1052), u16 +34 in
// the slot's (+36).
H3_REPLACE_INT(82135D90, widget_flags_any, {
    uint32_t state = ctx.r3.u32;
    uint32_t slot = ctx.r6.u32 == kNone ? 5 : WidgetSlot(state, ctx.r6.u32);
    for (uint32_t source : { WidgetSource(ctx.r5.u32), WidgetSource(ctx.r4.u32) })
        if (source != 0
            && ((Load32(state + 1052) & Load16(source + 32)) != 0
                || (slot < 5 && (Load16(state + slot * 84 + 36) & Load16(source + 34)) != 0)))
            return 1;
    return 0;
})

// response_curve_value(r3 curve: +4, +8; f1 exponent, f2 input) -> the input
// moved toward 1 by the curve, held in [0, 1], to the power 1 / exponent; 0.0
// for small values.
H3_REPLACE_FLOAT(821A65F8, response_curve_value, {
    uint32_t curve = ctx.r3.u32;
    double exponent = ctx.f1.f64, input = ctx.f2.f64;
    double one = Real(kRealZero - 800), least = Real(kSmallest);
    ppc::FlushModeOff flushModeOff(ctx);
    double share = Single(one - Real(curve + 8));
    share = Single(ppc::Fnmsub(share, Single(one - Real(curve + 4)), one));
    double value = Single(share * Single(one - input) + input);
    if (!(exponent > least) || !(value > least))
        return objects::LoadFloat(kRealZero);
    if (!(value > 0.0))
        value = 0.0;
    else if (!(value < one))
        value = one;
    ctx.f2.f64 = Single(one / exponent);
    ctx.f1.f64 = value;
    sub_82098C90(ctx, base);
    return float(ctx.f1.f64);
})

// string_length_256(r3 string) -> its length, at most 256.
H3_REPLACE_INT(821AAF98, string_length_256, {
    uint32_t length = 0;
    while (length < 256 && Load8(ctx.r3.u32 + length) != 0)
        length++;
    return length;
})

// character_is_space(r3 u16 character) -> whether one of the 12 sorted ranges
// (u16 first, last) has it.
H3_REPLACE_INT(821AB328, character_is_space, {
    constexpr uint32_t kRanges = 0x8203B548;
    uint32_t character = ctx.r3.u32 & 0xFFFF;
    for (int32_t low = 0, high = 11; low <= high;)
    {
        int32_t middle = (low + high) / 2;
        uint32_t range = kRanges + uint32_t(middle) * 4;
        if (character < Load16(range))
            high = middle - 1;
        else if (character > Load16(range + 2))
            low = middle + 1;
        else
            return 1;
    }
    return 0;
})
