// Questions about the game, its players, sounds, text and engine, and
// searches in small tables (docs/ROADMAP.md 6.3 readers; addresses 821A-
// 8222). Decompiled with H3_REPLACE_INT / _FLOAT (replace.h), one that
// copies out as H3_REPLACE_STORES. Callees are called (guest_call.h). Names
// are guesses ("name unconfirmed").

#include "cseries/data_array.h"
#include "cseries/ppc_float.h"
#include "game/game_state_layout.h"
#include "guest_call.h"
#include "objects/object_reads.h"
#include "replace.h"

#include <cmath>
#include <cstdint>
#include <optional>

PPC_EXTERN_FUNC(sub_820807A0);
PPC_EXTERN_FUNC(sub_8208A4C8);
PPC_EXTERN_FUNC(sub_82098308);
PPC_EXTERN_FUNC(sub_820A4288);
PPC_EXTERN_FUNC(sub_820A67D8);
PPC_EXTERN_FUNC(sub_8211A438);  // tangent
PPC_EXTERN_FUNC(sub_8221C388);
PPC_EXTERN_FUNC(sub_8231C7E0);  // object_try_and_get_2
PPC_EXTERN_FUNC(sub_82277EE8);

namespace
{
    namespace objects = h3::native::objects;
    namespace ppc = h3::native::cseries::ppc;
    namespace tls = h3::native::game::tls;
    using h3::native::Call;
    using objects::Load16;
    using objects::Load32;
    using objects::Load8;
    using objects::Single;

    constexpr uint32_t kNone = 0xFFFFFFFF;

    double Real(uint32_t address) { return double(objects::LoadFloat(address)); }
    int32_t Short(uint32_t address) { return int16_t(Load16(address)); }
    int32_t Byte(uint32_t address) { return int8_t(Load8(address)); }
    uint32_t Header(const PPCContext& ctx, uint32_t object)
    {
        return Load32(objects::TlsSlot(ctx, tls::kObjects) + 68) + ((object << 4) & 0x000FFFF0);
    }
    uint32_t Data(const PPCContext& ctx, uint32_t object) { return Load32(Header(ctx, object) + 12); }

    constexpr uint32_t kCache = 0x8274B898;  // lis -32139 - 18280: +8 the cache file globals

    bool BitAt(uint32_t bits, uint32_t index) { return (Load32(bits + (index >> 5) * 4) >> (index & 31) & 1) != 0; }
    uint32_t Player(const PPCContext& ctx, uint32_t player)
    {
        return Load32(objects::TlsSlot(ctx, 96) + 68) + (player & 0xFFFF) * 880;
    }
    // The game engine's globals (TLS 100) while one runs (state +81228 from
    // 1 to 10 with a definition), else 0.
    uint32_t Engine(const PPCContext& ctx)
    {
        uint32_t engine = objects::TlsSlot(ctx, 100);
        int32_t state = int32_t(Load32(engine + 81228));
        return state >= 1 && state <= 10 && Load32(0x827C5F00 + uint32_t(state) * 4) != 0 ? engine : 0;
    }
    // Whether a game goes on that isn't of type 3 in map type 3 (82211E28).
    bool GameCounts(const PPCContext& ctx)
    {
        uint32_t globals = objects::TlsSlot(ctx, 128);
        return globals != 0 && Load8(globals + 63520) != 0 && Load8(globals) == 0 && Load8(globals + 1) != 0
            && Load32(globals + 16) != 3 && Load8(globals + 21) != 3;
    }
    bool ResultIsUsable(uint32_t result)  // 821EE9B0
    {
        uint32_t handle = Load32(result + 112), state = Load32(result + 104);
        return handle != 0 && handle != kNone && (state == 1 || state == 2);
    }
    // A list's end (+128 from 0 to 15, +132 against the count at +64).
    bool SetIteratorInside(uint32_t iterator)
    {
        int32_t set = int32_t(Load32(iterator + 128));
        return set < 16 && int32_t(Load32(iterator + 132)) < int32_t(Load32(iterator + uint32_t(set + 16) * 4));
    }
    // An entry's handle in a list of 88-byte elements: the first or second
    // index of its pair (16 bytes, +20), NONE for -1.
    uint32_t PairHandle(const PPCContext& ctx, uint32_t which)
    {
        uint32_t list = Load32(ctx.r3.u32);
        int32_t index = Short(Load32(list + 20) + ctx.r4.u32 * 16 + which * 2);
        if (index == -1)
            return kNone;
        // The original takes the difference of two element addresses.
        int32_t bytes = int32_t((Load32(list + 8) - uint32_t(index)) * 88);
        return uint32_t(bytes / 88) << 16 | uint32_t(index);
    }
}

// character_is_wide(r3 character) -> bool: Hangul, CJK and full-width
// ranges.
H3_REPLACE_INT(821AB5C0, character_is_wide, {
    int32_t c = ctx.r3.s32;
    return (c >= 0x1100 && c <= 0x11FF) || (c >= 0x3000 && c <= 0xD7AF) || (c >= 0xF900 && c <= 0xFAFF)
            || ctx.r3.u32 - 0xFF00 <= 220
        ? 1u
        : 0u;
})

// sound_playback_data_get(r3 playback) -> its 'play' entry's data (+12), or
// its own's (+40).
H3_REPLACE_INT(821B1B68, sound_playback_data_get, {
    uint32_t table = Load32(ctx.r3.u32 + 36), entries = Load32(table + 12), list = Load32(table + 20), found = kNone;
    for (int32_t i = 0; i < int32_t(Load32(table + 16)); i++)
        if (Load32(list + uint32_t(i) * 8) == 0x706C6179)
            found = Load32(list + uint32_t(i) * 8 + 4);
    uint32_t data = found != kNone ? Load32(entries + uint32_t(int32_t(int16_t(uint16_t(found))) * 8) + 4) : 0;
    return data != 0 ? data + 12 : Load32(entries + uint32_t(Short(ctx.r3.u32 + 42) * 8) + 4) + 40;
})

// cache_resource_is_locked(r3 cache, r5 u16 index) / cache_resource_is_ready
// -> its bit in the set at +164496; that clear and the one at +168592 set.
H3_REPLACE_INT(821B2790, cache_resource_is_locked, { return BitAt(ctx.r3.u32 + 164496, ctx.r5.u32 & 0xFFFF) ? 1u : 0u; })
H3_REPLACE_INT(821B27C8, cache_resource_is_ready, {
    uint32_t index = ctx.r5.u32 & 0xFFFF;
    return !BitAt(ctx.r3.u32 + 164496, index) && BitAt(ctx.r3.u32 + 168592, index) ? 1u : 0u;
})

// cache_list_first_get(r3 cache, r4 list) -> the element (28 bytes, array
// +176336) of one of four list heads (+176316; NONE the first, the next
// after one given) or of the last (+80; for -2 and past them).
H3_REPLACE_INT(821B3368, cache_list_first_get, {
    uint32_t cache = ctx.r3.u32, list = ctx.r4.u32 + 1;
    uint32_t handle = ctx.r4.u32 == uint32_t(-2) || list == 4 ? Load32(cache + 80) : Load32(cache + (list + 44079) * 4);
    return Load32(Load32(cache + 176336) + 68) + (handle & 0xFFFF) * 28;
})

// cache_resource_location_get(r3 cache, r4 resource, r5 out 64 bytes) ->
// bool: of one with flag 1 (+2) without a shared file (u16 +86).
H3_REPLACE_STORES(821B3498, cache_resource_location_get, {
    uint32_t out = ctx.r5.u32, resource = Call(ctx, base, sub_8221C388, Load32(ctx.r3.u32 + 4), ctx.r4.u32);
    if (Load16(resource + 86) != 0xFFFF || (Load8(resource + 2) & 1) == 0)
        return 0;
    for (uint32_t i = 0; i < 64; i += 4)
        stores.Store32(out + i, Load32(resource + 20 + i));
    return 1;
})

// tag_resource_is_loaded(r3 handle) -> its bit in the cache globals'
// (+172692).
H3_REPLACE_INT(821B4308, tag_resource_is_loaded, {
    return ctx.r3.u32 != kNone && BitAt(Load32(kCache + 8) + 172692, ctx.r3.u32 & 0xFFFF) ? 1u : 0u;
})

// ray_plane_intersection(r3 point, r4 direction, r5 plane) -> f1: how far
// along the direction, 0.0 for one along the plane.
H3_REPLACE_FLOAT(821B6F48, ray_plane_intersection, {
    ppc::FlushModeOff flushModeOff(ctx);
    uint32_t point = ctx.r3.u32, direction = ctx.r4.u32, plane = ctx.r5.u32;
    auto dot = [&](uint32_t v) {
        return Single(Real(v) * Real(plane) + Single(Real(v + 4) * Real(plane + 4) + Single(Real(v + 8) * Real(plane + 8))));
    };
    double along = dot(direction);
    if (along == 0.0)
        return 0.0f;
    double far = -Single(Single(dot(point) - Real(plane + 12)) / along);
    if (std::isnan(far))
        return std::nullopt;  // its sign depends on which NaN wins
    return float(far);
})

// sound_definition_is_looping(r3 definition) -> sub_8208A4C8, or flag 4.
H3_REPLACE_INT(821B7030, sound_definition_is_looping, {
    uint32_t definition = ctx.r3.u32;
    return (Call(ctx, base, sub_8208A4C8, definition) & 0xFF) != 0 || (Load16(definition) & 4) != 0 ? 1u : 0u;
})

// list_selected_index_get(r3 list) -> s8 +12 when below the count (+36),
// else NONE.
H3_REPLACE_INT(821BA838, list_selected_index_get, {
    int32_t index = Byte(ctx.r3.u32 + 12);
    return index >= 0 && index < int32_t(Load32(ctx.r3.u32 + 36)) ? uint32_t(index) : kNone;
})

// string_table_find(r3 {entries, text, count}, r4 id, r5 first, r6 how
// many) -> the text of the entry ({id, offset}) with the id, or an empty
// one.
H3_REPLACE_INT(821BFDB0, string_table_find, {
    uint32_t table = ctx.r3.u32;
    int32_t end = int32_t(ctx.r5.u32 + ctx.r6.u32);
    for (int32_t i = ctx.r5.s32; i < end; i++)
        if (i >= 0 && i < int32_t(Load32(table + 8)) && Load32(Load32(table) + uint32_t(i) * 8) == ctx.r4.u32)
            return Load32(table + 4) + Load32(Load32(table) + uint32_t(i) * 8 + 4);
    return 0x820009C0;  // lis -32256 + 2496
})

// users_any_signed(no arguments) -> bool: bytes +152 / +153 of TLS 124.
H3_REPLACE_INT(821DC410, users_any_signed, { return Load16(objects::TlsSlot(ctx, 124) + 152) != 0xFFFF ? 1u : 0u; })

// reference_object_is_type(r4 type bits, r5 reference) -> bool: its object
// (+4) exists and is of one.
H3_REPLACE_INT(821DDD78, reference_object_is_type, {
    uint32_t object = Load32(ctx.r5.u32 + 4), types = ctx.r4.u32;
    if (Call(ctx, base, sub_8231C7E0, object, kNone) == 0)
        return 0;
    return (objects::ShiftBit(Load8(Header(ctx, object) + 3)) & types) != 0 ? 1u : 0u;
})

// saved_film_handle_get() / saved_film_is_at_end(): the film playback's
// state (+66940 of 0x827833D8; 0x8294E3B0).
H3_REPLACE_INT(821E1E68, saved_film_handle_get, {
    return (Call(ctx, base, sub_820A4288, ctx.r3.u32) & 0xFF) != 0 ? Load32(0x827833D8 + 0x1057C) : 0u;
})
H3_REPLACE_INT(821E2A68, saved_film_is_at_end, {
    constexpr uint32_t kFilm = 0x8294E3B0;  // lis -32107 - 7248
    int32_t tick = int32_t(Load32(kFilm - 4));
    if (Load8(kFilm + 0x10202) != 0 || (Call(ctx, base, sub_82098308, ctx.r3.u32) & 0xFF) == 0)
        return 0;
    uint32_t end = Load32(kFilm + 0x10208);
    return (end != kNone && int32_t(end) <= tick) || Load32(kFilm + 0x10210) != 0 || Load32(kFilm + 0x10214) != kNone ? 1u : 0u;
})

// allocation_is_live(r3 allocation) -> bool: its kind's (0 to 3, 40 bytes)
// record isn't marked free (0xCACACACA).
H3_REPLACE_INT(821E5090, allocation_is_live, {
    uint32_t kind = Load32(ctx.r3.u32);
    return kind <= 3 && Load32(0x82F03A58 + kind * 40 + 4) != 0xCACACACA ? 1u : 0u;
})

// session_result_is_usable(r3 result) / session_result_get(r3) -> its +120,
// NONE unless it is (or sub_820A67D8 says so) and the state (0x82949AD8)
// isn't 1.
H3_REPLACE_INT(821EE9B0, session_result_is_usable, { return ResultIsUsable(ctx.r3.u32) ? 1u : 0u; })
H3_REPLACE_INT(821EE928, session_result_get, {
    uint32_t result = ctx.r3.u32;
    if (Load32(0x82949ACC + 12) == 1)
        return kNone;
    return (Call(ctx, base, sub_820A67D8, result) & 0xFF) != 0 || ResultIsUsable(result) ? Load32(result + 120) : kNone;
})

// key_compare_range(r3 key, r4 {first, last}) -> -1 below, 0 in, 1 above.
H3_REPLACE_INT(821F2650, key_compare_range, {
    return ctx.r3.u32 < Load32(ctx.r4.u32) ? kNone : ctx.r3.u32 > Load32(ctx.r4.u32 + 4) ? 1u : 0u;
})

// sound_system_is_paused() -> bool, by three bytes of its globals.
H3_REPLACE_INT(821F39B8, sound_system_is_paused, {
    constexpr uint32_t kFlags = 0x828A1EAF;  // lis -32118 + 7855
    return Load8(kFlags + 199) != 0 || (Load8(kFlags) != 0 && Load8(kFlags - 2) == 0) ? 1u : 0u;
})

// async_task_is_done(r4 task) -> bool: canceled or failed (bytes +2 / +3 of
// its 40), or in state 2 (+28).
H3_REPLACE_INT(821F6230, async_task_is_done, {
    uint32_t task = Load32(Load32(0x827E3634) + 68) + (ctx.r4.u32 & 0xFFFF) * 40;
    return Load16(task + 2) != 0 || Load32(task + 28) == 2 ? 1u : 0u;
})

// user_next_active_get(r3 after or NONE) -> the next of TLS 216's four
// users (+4) there is, or NONE.
H3_REPLACE_INT(821F7410, user_next_active_get, {
    for (int32_t i = ctx.r3.u32 == kNone ? 0 : ctx.r3.s32 + 1; i < 4; i++)
        if (Load32(objects::TlsSlot(ctx, 216) + uint32_t(i + 1) * 4) != kNone)
            return uint32_t(i);
    return kNone;
})

// playing_sound_find(r3 source, r4 sound) / effect_link_find(r3 owner) ->
// the handle, or NONE: 292-byte elements {+4, +8}; TLS 4's 28 with flag
// 0x20 (u16 +4) of the owner (+12).
H3_REPLACE_INT(821F9C00, playing_sound_find, {
    uint32_t array = Load32(0x827E3650), handle = kNone;  // lis -32130 + 13904
    while ((handle = h3::native::cseries::DataNextHandle(array, handle)) != kNone)
    {
        uint32_t sound = Load32(array + 68) + (handle & 0xFFFF) * 292;
        if (Load32(sound + 4) == ctx.r3.u32 && Load32(sound + 8) == ctx.r4.u32)
            break;
    }
    return handle;
})
H3_REPLACE_INT(82200528, effect_link_find, {
    uint32_t array = objects::TlsSlot(ctx, 4), handle = kNone;
    while ((handle = h3::native::cseries::DataNextHandle(array, handle)) != kNone)
    {
        uint32_t link = Load32(array + 68) + (handle & 0xFFFF) * 28;
        if (Load32(link + 12) == ctx.r3.u32 && (Load16(link + 4) & 0x20) != 0)
            break;
    }
    return handle;
})

// object_root_is_flagged_machine(r3 object) -> bool: what it hangs on is of
// type 6 with flag 4 (+352).
H3_REPLACE_INT(82200498, object_root_is_flagged_machine, {
    uint32_t object = ctx.r3.u32, root = object;
    if (object == kNone)
        return std::nullopt;
    for (uint32_t steps = 0; object != kNone; steps++)
    {
        if (steps > 256)
            return std::nullopt;
        root = object;
        object = Load32(Data(ctx, object) + 16);
    }
    return Load8(Header(ctx, root) + 3) == 6 && (Load32(Data(ctx, root) + 352) & 4) != 0 ? 1u : 0u;
})

// player_get_team_screen(r3 player) -> its +312 while sub_82277EE8 and not
// sub_820807A0, else NONE.
H3_REPLACE_INT(82201440, player_get_team_screen, {
    uint32_t player = ctx.r3.u32;
    if ((Call(ctx, base, sub_820807A0, player) & 0xFF) != 0 || (Call(ctx, base, sub_82277EE8) & 0xFF) == 0 || player == kNone)
        return kNone;
    return Load32(Player(ctx, player) + 312);
})

// frustum_corner_distance(f1, f2 fields of view) -> f1: how far its corner
// is at the near plane.
H3_REPLACE_FLOAT(822043F0, frustum_corner_distance, {
    ppc::FlushModeOff flushModeOff(ctx);
    double other = ctx.f1.f64;
    auto tangent = [&](double angle) {
        ctx.f1.f64 = Single(angle * 0.5);
        Call(ctx, base, sub_8211A438, ctx.r3.u32);
        return Single(ctx.f1.f64);
    };
    double b = tangent(ctx.f2.f64), a = tangent(other);
    double square = Single(Single(a * a + Single(b * b)) + 1.0);
    return float(Single(Single(std::sqrt(square)) * Real(0x8273A240)));  // lis -32140 - 24000
})

// player_is_waiting(r3 player) -> bool: dead (+40) with no time to wait
// (+632), or with flag 8 (+4).
H3_REPLACE_INT(822071F0, player_is_waiting, {
    uint32_t player = Player(ctx, ctx.r3.u32);
    return (Load32(player + 40) == kNone && int32_t(Load32(player + 632)) <= 0) || (Load32(player + 4) & 8) != 0 ? 1u : 0u;
})

// Questions to the game engine: a player in state 2 (byte +734); whether a
// handle is in its list of 512 (12 bytes, +75064); whether one round counts
// (u16 +57608, in game type 4 or with +81212); its record of a kind (16
// bytes from +81236: s16 +4).
H3_REPLACE_INT(82208008, engine_player_in_state_2,
    { return Engine(ctx) != 0 && Load8(Player(ctx, ctx.r3.u32) + 734) == 2 ? 1u : 0u; })
H3_REPLACE_INT(82208550, engine_list_contains, {
    uint32_t list = objects::TlsSlot(ctx, 100) + 75064;
    for (uint32_t i = 0; ctx.r3.u32 != kNone && i < 512; i++)
        if (Load32(list + i * 12) == ctx.r3.u32)
            return 1;
    return 0;
})
H3_REPLACE_INT(822085C8, engine_round_counts, {
    uint32_t engine = Engine(ctx);
    if (engine == 0 || Load16(engine + 57608) != 1)
        return 0;
    return Load8(objects::TlsSlot(ctx, 128) + 20) == 4 || Load32(engine + 81212) == 1 ? 1u : 0u;
})
H3_REPLACE_INT(8220A290, engine_record_find, {
    uint32_t engine = Engine(ctx);
    int32_t count = engine != 0 ? int32_t(Load32(engine + 81232)) : 0;
    for (int32_t i = 0; i < count; i++)
        if (Load16(engine + 81240 + uint32_t(i) * 16) == (ctx.r3.u32 & 0xFFFF))
            return engine + 81236 + uint32_t(i) * 16;
    return 0;
})

// set_iterator_is_inside(r3 iterator) / set_iterator_is_member(r3) -> bool:
// of 16 bit sets ({bits, +64 count}); the bit it is at (+132).
H3_REPLACE_INT(8220DDF8, set_iterator_is_inside, { return SetIteratorInside(ctx.r3.u32) ? 1u : 0u; })
H3_REPLACE_INT(8220DE30, set_iterator_is_member, {
    uint32_t iterator = ctx.r3.u32, set = Load32(iterator + 128), at = Load32(iterator + 132);
    if (!SetIteratorInside(iterator) || int32_t(Load32(iterator + (set + 16) * 4)) <= 0)
        return 0;
    uint32_t word = Load32(iterator + set * 4) + uint32_t((int32_t(at) >> 5) * 4);
    return Load32(word) >> (at & 31) & 1u;
})

// game_counts() / game_counts_and_is_shown() -> bool: GameCounts; with both
// bytes +1416 / +1417 of TLS 120.
H3_REPLACE_INT(82211E28, game_counts, { return GameCounts(ctx) ? 1u : 0u; })
H3_REPLACE_INT(82215358, game_counts_and_is_shown, {
    if (!GameCounts(ctx))
        return 0;
    uint32_t globals = objects::TlsSlot(ctx, 120);
    return Load8(globals + 1416) != 0 && Load8(globals + 1417) != 0 ? 1u : 0u;
})

// vertex_stream_find(r3 record) -> which of its two streams (12 bytes, +8;
// used by bits of byte +6) is at its address, or NONE.
H3_REPLACE_INT(8221AE60, vertex_stream_find, {
    uint32_t record = ctx.r3.u32;
    for (uint32_t i = 0; i < 2; i++)
    {
        uint32_t stream = Load32(record + 8 + i * 12);
        if ((Load8(record + 6) >> i & 1) != 0 && ((stream << 17 | stream >> 15) & 0x1FFFC) == (Load32(record) & 0x1FFFC))
            return i;
    }
    return kNone;
})

// list_pair_first_get(r3 list, r4 entry) / list_pair_second_get -> a handle
// {the rest of the list, index}.
H3_REPLACE_INT(8221C490, list_pair_first_get, { return PairHandle(ctx, 0); })
H3_REPLACE_INT(8221C4F8, list_pair_second_get, { return PairHandle(ctx, 1); })
