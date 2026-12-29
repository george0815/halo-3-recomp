// Larger functions from many places: a network session's next step, which objects are drawn, light shafts, saved films, and what AI
// characters do when nothing happens.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "game/game_state_layout.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/motor_names.h"
#include "types/string_names.h"
#include "types/variables_drawing.h"
#include "types/variables_films.h"
#include "types/variables_levels.h"
#include "types/variables_network.h"
#include "types/variables_objects.h"

#include <cstdint>
#include <utility>

H3_GAME_FUNCTION(820807A0, game_is_playback);  // game_globals_option_304_active
H3_GAME_FUNCTION(82084740, data_iterator_next);
H3_GAME_FUNCTION(8209A080, object_get_origin);
H3_GAME_FUNCTION(820A1CB8, vehicle_passenger_iterator_new);
H3_GAME_FUNCTION(820A1D78, object_passenger_iterator_next);
H3_GAME_FUNCTION(820A6598, file_writer_put);
H3_GAME_FUNCTION(820A67D8, stream_can_be_written);
H3_GAME_FUNCTION(820AC748, object_try_and_get_and_verify_type);
H3_GAME_FUNCTION(820B38F0, object_get_attachment_pair);
H3_GAME_FUNCTION(820BBFF0, actor_get_idle_properties);
H3_GAME_FUNCTION(820C0C60, unit_weapon_is_up);  // object_animation_channel_3_is_silent
H3_GAME_FUNCTION(820DD8D8, motor_slot_interrupt);
H3_GAME_FUNCTION(820FC560, object_delete);
H3_GAME_FUNCTION(82130D90, slots_in_use_count);
H3_GAME_FUNCTION(8214D118, device_choose_vertex_shader);
H3_GAME_FUNCTION(8214D4B8, device_choose_pixel_shader);
H3_GAME_FUNCTION(82151DF0, render_set_view_part);
H3_GAME_FUNCTION(82152178, device_set_rectangle);
H3_GAME_FUNCTION(82159590, view_should_draw_object);
H3_GAME_FUNCTION(82159710, object_get_fading);
H3_GAME_FUNCTION(82159F78, draw_list_add_object);
H3_GAME_FUNCTION(82167BE0, device_set_texture_clamp);
H3_GAME_FUNCTION(82168258, rasterizer_set_depth_mode);
H3_GAME_FUNCTION(82168B98, device_set_blend_enable);
H3_GAME_FUNCTION(8217BF18, lighting_targets_begin);
H3_GAME_FUNCTION(8217C170, object_place_flat_picture);
H3_GAME_FUNCTION(8217F900, surface_is_used);
H3_GAME_FUNCTION(8217FD48, texture_choose_surface);  // texture_set_from_draw_state
H3_GAME_FUNCTION(82195E88, texture_set_filter_mode);
H3_GAME_FUNCTION(821C21D0, data_get_hash);  // a checksum over some bytes
H3_GAME_FUNCTION(821D67A0, game_memory_before_saving);
H3_GAME_FUNCTION(821D6890, game_state_change_tell_first);
H3_GAME_FUNCTION(821E1450, film_file_test);
H3_GAME_FUNCTION(821EE750, stream_seek);
H3_GAME_FUNCTION(821EEA08, stream_flush);
H3_GAME_FUNCTION(8220ECA0, shader_set_constants);
H3_GAME_FUNCTION(8227F8C0, downloaded_file_get);
H3_GAME_FUNCTION(8227FFD0, note_list_get_free);
H3_GAME_FUNCTION(82280198, note_list_find_before);
H3_GAME_FUNCTION(822A55E0, picture_scale_get);
H3_GAME_FUNCTION(8231CB70, object_players_would_notice);
H3_GAME_FUNCTION(823559C8, unit_has_active_stimulus);
H3_GAME_FUNCTION(82355EC8, motor_find_slot_of_action);  // object_channel_find
H3_GAME_FUNCTION(823B1740, session_set_film);
H3_GAME_FUNCTION(823B4E98, network_session_get_map_ids);  // network_session_get_seeds
H3_GAME_FUNCTION(823CAC90, bit_vector16_first_set_4524);
H3_GAME_FUNCTION(823ED6C8, session_parameter_set_number);
H3_GAME_FUNCTION(82407B58, session_send_kept_messages);
H3_GAME_FUNCTION(82411610, countdown_note);
H3_GAME_FUNCTION(824116C0, countdown_set_or_ask);
H3_GAME_FUNCTION(824590A0, screen_draw_pieces);
H3_GAME_FUNCTION(824592C0, shader_set_motion_blur);  // shader_set_light_shafts
H3_GAME_FUNCTION(82516AC0, actor_make_gesture);
H3_GAME_FUNCTION(825025C8, actor_delete_with_unit);  // ai_erase_inactive
H3_GAME_FUNCTION(82554FE0, actor_clump_release);
H3_GAME_FUNCTION(8257C940, match_get_reason_not_to_start);
H3_GAME_FUNCTION(825A4E88, D3D_SetRenderState3bit);
H3_GAME_FUNCTION(8258E090, memory_copy);  // memcpy
H3_GAME_FUNCTION(8258E5C0, memory_fill);  // memset

namespace
{
    using namespace h3::native::objects::call_helpers;
    using namespace h3::native::vars;
    namespace vars = h3::native::vars;
    namespace objects = h3::native::objects;
    namespace tls = h3::native::game::tls;  // the list of each thread: where the parts of the game's state are
    namespace ppc = h3::native::cseries::ppc;
    using h3::native::Call;
    using h3::native::GuestFrame;
    using objects::Load16;
    using objects::Load32;
    using objects::Load8;
    using objects::Single;
    using objects::TlsSlot;

    // Sessions share some values between their computers. Each such value is {.., +40 bit 0: it is there, +44 the value itself}
    bool IsThere(uint32_t shared) { return (Load32(shared + 40) & 1) != 0; }
    // Where the value is, or 0
    uint32_t ValueOf(uint32_t shared) { return IsThere(shared) ? shared + 44 : 0; }

    // How many ticks the game has in a second, as a number to calculate with
    double Ticks(const PPCContext& ctx) { return Single(double(Short(TlsSlot(ctx, kGameTime) + 4))); }
}

// The host of a session decides what happens next in the lobby: start to load a map, or go back when that isn't possible any more.
//   In:  r3 the state {.., +12 {.., +80 the session's manager}}
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(823DF6B0, session_advance_start, {
    constexpr uint32_t kMessageSize = 536, kMessageKind = 6;
    constexpr uint32_t kMembers = 4524, kMemberSize = 312;  // from +4524 on: one bit for each of them, then the members themselves
    const uint32_t manager = Load32(Load32(ctx.r3.u32 + 12) + 80), session = manager + 32, shared = manager + 20232;
    const uint32_t countdown = shared + 0x60000 + 2172, start = shared + 0x60000 + 2104, mode = shared + 11180;
    GuestFrame frame(ctx, base, 640);
    uint32_t result = ctx.r3.u32;
    bool isOver = false;  // the countdown's result is used up

    // Has the countdown ended, and how? (-1: not yet)
    uint32_t ended = kNone;
    if (IsThere(countdown) && Load8(countdown + 64) != 0)
        ended = Load32(countdown + 44);
    if (ended != kNone)
    {
        // Only while the session still waits for that ...
        if (const uint32_t value = ValueOf(start); value == 0 || Load32(value + 4) != 0 || Load32(value) == 7)
            isOver = true;
        // ... and if a kind of game is chosen
        else if (const uint32_t chosen = ValueOf(mode); chosen == 0 || Load32(chosen) == 0)
            isOver = true;
    }
    if (!isOver && ended == 0)
    {
        const uint32_t kind = Load32(ValueOf(mode));
        uint32_t next = 0;  // the lobby's next state, or 0
        if (kind == 1)
        {
            // A game that others can join. If this console leads both the session and its own party, and somebody has to be moved to
            // the front ...
            const uint32_t first = frame.Address(0), second = frame.Address(4);
            next = 2;
            Store32(first, kNone);
            Store32(second, kNone);
            const bool leads = Load32(session + 8) != kNone && Load32(session + 16) != kNone &&
                Load32(session + 16) == Load32(session + 19060);
            if (leads && Load32(session + 4520) == 1)
            {
                result = Call(ctx, base, network_session_get_map_ids, first, second);
                if (True(result) && Load32(first) != kNone && (Load32(session + kMembers) & 1) == 0)
                {
                    // ... then the first member that is there gets the first place, which is empty
                    const uint32_t from = Call(ctx, base, bit_vector16_first_set_4524, session), firstPlace = session + kMembers + 4;
                    const uint32_t place = firstPlace + from * kMemberSize;
                    Call(ctx, base, memory_copy, firstPlace, place, kMemberSize);
                    Call(ctx, base, memory_fill, place, 0u, kMemberSize);
                    const uint32_t bits = session + kMembers + uint32_t(int32_t(from) >> 5) * 4;
                    Store32(bits, Load32(bits) & ~(1u << (from & 31)));
                    Store32(session + kMembers, Load32(session + kMembers) | 1);
                    // It isn't noted at its old place any more
                    const uint32_t note = Load32(firstPlace + 12) * 70 + Load32(firstPlace + 16) + 75;
                    Store32(session + note * 4, 0);
                }
            }
        }
        else if (kind == 2)
        {
            // A saved film: start the countdown again, and look if all of them have it
            result = Call(ctx, base, countdown_note, countdown, 0u, 0u, 0u, 0u);
            if (Load32(manager + 24) == 2)
            {
                const uint32_t film = shared + 0x60000 + 7296;
                const uint32_t which = IsThere(film) ? uint32_t(Load16(ValueOf(film))) : kNone;
                result = Call(ctx, base, match_get_reason_not_to_start, which, 1u, 1u, session, 0u);
                if (result == 0)
                    next = 6;
            }
        }
        else
        {
            // Another kind: is its map here?
            const uint32_t map = ValueOf(shared + 0x30000 + 784);
            if (True(Call(ctx, base, film_file_test, Load32(map + 528), map + 16)))
            {
                // Yes: stop what is being fetched
                next = 2;
                if (const uint32_t file = Load32(kJoiningState + 472); file != 0)
                {
                    Call(ctx, base, session_send_kept_messages);
                    Store32(kJoiningState + 472, 0);
                }
            }
            else
            {
                // No: say so
                const uint32_t message = frame.Address(16);
                Call(ctx, base, memory_fill, message, 0u, kMessageSize);
                Store32(message + 12, 1);
                Store32(message + 528, kNone);
                Store32(message, kMessageKind);
                result = Call(ctx, base, session_set_film, message);
                isOver = true;
            }
        }
        if (next != 0)
            result = Call(ctx, base, session_parameter_set_number, shared, next);
    }
    if (isOver)
        result = Call(ctx, base, countdown_set_or_ask, countdown, 0u, 0u, 0u, 0u);
    return result;
})

// Decides if an object is drawn in this view, and in which way. Several views can see an object in the same frame (split screen, shadows):
// the first one puts it on the list of things to draw, the others only add a bit.
//   In:  r3 the view; r4 the object; r5 which part of the picture; r6 about the object {+0 how near, +1 bits, .., +4 its place, ..,
//        +16 size}
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(821591F0, view_add_object_once, {
    constexpr uint32_t kSeenSize = 16392;
    constexpr uint32_t kParts = 0x82781018;  // and bits: in which parts it is
    constexpr uint32_t kIsShadow = 0x20000 + 64612;            // in the view's settings
    const uint32_t view = ctx.r3.u32, object = ctx.r4.u32, part = ctx.r5.u32, about = ctx.r6.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 144);
    const uint32_t index = object & 0xFFFF, seen = kObjectSearches + (TlsSlot(ctx, tls::kThreadIndex) - 1) * kSeenSize;
    // The answers of view_should_draw_object: four yes or no
    const uint32_t a = frame.Address(32), b = frame.Address(33), c = frame.Address(34), d = frame.Address(35);
    // Where it is on the list; the last three bytes are how strong it is drawn while it appears or fades
    const uint32_t entryAt = frame.Address(36);
    const auto Settings = [&] { return Load32(view); };
    const auto IsShadow = [&] { return Load32(Settings() + kIsShadow) != 0; };

    if (Load32(seen + (index + 2) * 4) != Load32(seen + 4))
    {
        // The first view that asks about it in this frame
        const uint32_t noFade = ~uint32_t(Load8(about + 1)) >> 1 & 1;
        for (const uint32_t answer : {c, a, b, d})
            Store8(answer, 1);
        for (uint32_t i = 1; i <= 2; ++i)
            Store8(entryAt + i, 255);
        Store8(entryAt, 255);
        uint32_t draws = Call(ctx, base, view_should_draw_object, view, object, part, c, a, b, d, about);
        const uint32_t data = Data(ctx, object), bits = Load8(about + 1), inA = Load8(a);
        // Works out how strong it is drawn, by how far away it is. (The third place stays empty for f1)
        const auto GetFade = [&] {
            const uint32_t now = Load8(about + 1), kind = uint32_t(Byte(about));
            ctx.f1.f64 = Real(about + 16);
            return Call(ctx, base, object_get_fading, object, about + 4, 0u, kind, now >> 2 & 1, noFade, entryAt);
        };
        uint32_t inC;
        if ((bits & 2) == 0 && !IsShadow() && !True(draws) && inA != 0 && Load8(b) != 0)
        {
            // It isn't seen itself, but perhaps its shadow or its light is
            GetFade();
            draws = Load8(entryAt + 2) != 0 && True(Call(ctx, base, object_place_flat_picture, object, 0u, 0u)) ? 1 : 0;
            inC = 0;
        }
        else
            inC = Load8(c);
        if (!True(draws))
            return draws;
        uint32_t result = draws;
        if (!IsShadow() && inC != 0)
            result = GetFade();
        if (Load8(entryAt) == 0)
            return result;  // it has faded out
        const uint32_t settings = Settings(), shadow = Load32(settings + kIsShadow);
        if (shadow != 0 && Load8(data + 155) == 4)
            return result;  // a thing in the sky (+155 is 4) has no shadow
        // Put it on the list. The function has more values than registers; the rest go over the stack
        const uint32_t mask = Load32(settings + 0x20000 + 64580), which = Load32(settings + 0x20000 + 64584);
        ctx.f1.f64 = Real(about + 16);
        Store8(frame.Address(23), 1);
        Store32(frame.Address(4), Load32(entryAt));
        Store8(frame.Address(15), shadow == 0 ? 1 : 0);
        Store32(frame.Address(28), mask);
        return Call(ctx, base, draw_list_add_object, object, about + 4, 0u, which, inC, inA, uint32_t(Load8(d)));
    }

    // It is on the list already
    const uint32_t entry = kRenderEntries + Load32(seen + (index + 2050) * 4) * 16;
    if ((Load16(entry) & 4) == 0 && Load16(entry + 2) != 0xFFFF)
    {
        const int32_t wanted = int16_t(part);
        const uint32_t word = kParts + (uint32_t(Short(entry + 2)) * 4 + uint32_t(wanted >> 5)) * 4;
        Store32(word, 1u << (wanted & 31) | Load32(word));
    }
    if (IsShadow() || (Load16(entry) & 1) != 0)
        return view;
    // It is only there for its shadow or its light so far. Perhaps this view sees the object itself
    for (const uint32_t answer : {b, c, a, d})
        Store8(answer, 1);
    const uint32_t draws = Call(ctx, base, view_should_draw_object, view, object, part, b, c, a, d, about);
    if (!True(draws))
        return draws;
    Store16(entry, (Load8(d) != 0 ? 4 : 0) | (Load8(c) != 0 ? 2 : 0) | (Load8(b) != 0 ? 1 : 0));
    return draws;
})

// Draws the light shafts (the rays of the sun through trees, dust or clouds) over the picture.
//   In:  r3 which part of the picture (four short numbers: top, left, bottom, right); then three matrices of 64 bytes and one byte,
//        which the caller gives as they are: the first 56 bytes in r4 to r10, the rest on the stack. The byte: 1 to use the matrices and
//        draw anyway
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(824595B0, light_shafts_draw, {
    constexpr uint32_t kSource = 52;
    const uint32_t area = ctx.r3.u32, matrices = ctx.r1.u32 + 32;
    // Put the first 56 bytes in front of the rest, so that the shader gets the matrices in one piece
    const PPCRegister* const given[7] = {&ctx.r4, &ctx.r5, &ctx.r6, &ctx.r7, &ctx.r8, &ctx.r9, &ctx.r10};
    for (uint32_t i = 0; i < 7; ++i)
        Store64(matrices + i * 8, given[i]->u64);
    const bool withMatrices = Load8(ctx.r1.u32 + 231) != 0;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 128);
    // Nothing to draw if there is no picture of the shafts
    if (const uint32_t isThere = Call(ctx, base, surface_is_used, kSource); !True(isThere) && !withMatrices)
        return isThere;

    // The three pictures that it reads: which one, whether it is repeated at the edges, and how it is smoothed
    const auto UsePicture = [&](uint32_t sampler, uint32_t picture, uint32_t filter) {
        Call(ctx, base, texture_choose_surface, sampler, picture);
        Call(ctx, base, device_set_texture_clamp, sampler, 1u, 1u, 1u);
        if (Load32(kSamplerSettings + sampler * 4) != filter)
        {
            const uint32_t device = Load32(kDevice);
            Store32(kSamplerSettings + sampler * 4, filter);
            Call(ctx, base, texture_set_filter_mode, device, sampler, filter, filter);
        }
    };
    Call(ctx, base, surface_is_used, kSource);
    UsePicture(0, kSource, 2);
    Store8(kTargetsAreSplit, 0);
    UsePicture(1, 13, 2);
    if (withMatrices)
    {
        UsePicture(3, 3, 1);
        Call(ctx, base, shader_set_motion_blur);
    }
    if (Load32(kBlendWay) != 0)
    {
        const uint32_t device = Load32(kDevice);
        Store32(kBlendWay, 0);
        Call(ctx, base, device_set_blend_enable, device, 0u);
    }
    Call(ctx, base, rasterizer_set_depth_mode, 2u);
    Call(ctx, base, lighting_targets_begin, 1u, 0u);

    // The two shaders. The level's graphics tag has them in a list (32 bytes for each kind of drawing)
    const uint32_t graphics = Load32(Load32(kGameGlobalsTag) + 1272), tag = graphics == kNone ? 0 : TagData(graphics);
    const uint32_t shaders = Load32(tag + 60) + (withMatrices ? 81 : 37) * 32;
    Call(ctx, base, device_choose_vertex_shader, TagData(Load32(shaders + 12)), 7u, 0u, 0u);
    Call(ctx, base, device_choose_pixel_shader, TagData(Load32(shaders + 28)), 0u);

    // Draw to the whole picture
    const double zero = Real(kZero), one = Real(kOne);
    const uint32_t whole = frame.Address(0), size = frame.Address(16), scaleX = frame.Address(24), scaleY = frame.Address(28);
    const uint32_t corners = frame.Address(32);
    const auto SetTarget = [&](uint32_t target) {
        ctx.f1.f64 = zero;
        ctx.f2.f64 = one;
        Call(ctx, base, render_set_view_part, target);
    };
    Store16(whole, 0);
    Store16(whole + 2, 0);
    Store16(whole + 4, Load32(kScreenWidth + 4));
    Store16(whole + 6, Load32(kScreenWidth));
    SetTarget(whole);
    // The shader's numbers: how large one point is, and which part of the pictures to use (all)
    StoreFloat(size, zero);
    for (uint32_t i = 4; i <= 12; i += 4)
        Store32(size + i, 0);
    const auto OneOf = [&](uint32_t from, uint32_t to) { return Single(one / Single(double(Short(area + to) - Short(area + from)))); };
    StoreFloat(size, OneOf(2, 6));
    StoreFloat(size + 4, OneOf(0, 4));
    Call(ctx, base, picture_scale_get, scaleX, scaleY);
    Call(ctx, base, shader_set_constants, 203u, 1u, size);
    StoreFloat(corners, zero);
    StoreFloat(corners + 4, zero);
    StoreFloat(corners + 8, one);
    StoreFloat(corners + 12, one);
    Call(ctx, base, shader_set_constants, 204u, 1u, corners);
    if (withMatrices)
        for (uint32_t i = 0; i < 3; ++i)
            Call(ctx, base, shader_set_constants, 160 + i * 4, 4u, matrices + i * 64);
    Call(ctx, base, screen_draw_pieces);
    // Put back what the others expect
    Call(ctx, base, rasterizer_set_depth_mode, 1u);
    Call(ctx, base, D3D_SetRenderState3bit, Load32(kDevice), 2u);
    SetTarget(kDrawnArea + 8);
    return Call(ctx, base, device_set_rectangle, kDrawnArea);
})

// While a saved film plays, saves the whole state of the game every ten seconds of it, so that a viewer can jump back to there.
//   In:  r3 1: there is no time for that now
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(820A4320, film_save_state, {
    // {file, +4 the saved states: +8 16 entries of 24 bytes, .., +388 how long, .., +396 switched off}
    constexpr uint32_t kTicksBetween = 300, kEntries = 16, kEntrySize = 24, kLock = 256;
    constexpr uint32_t kHeadSize = 0x10000, kStateSize = 0x7E0000;
    const uint32_t noTime = ctx.r3.u32, game = TlsSlot(ctx, kGame);
    // Only in a film that is really playing
    if (game == 0 || Load8(game + 63520) == 0 || Load8(game) != 0 || Load8(game + 1) == 0 || Load32(game + 16) != 2)
        return noTime;
    GuestFrame frame(ctx, base, 80);
    if (int32_t(Load32(Load32(kSimulation + 20) + 40)) % int32_t(kTicksBetween) != 0 || Load8(kFilmStates + 396) != 0)
        return noTime;
    int32_t tick = int32_t(Load32(kFilmTick));
    if (tick > 0)
        ++tick;
    const bool isOn = True(Call(ctx, base, game_is_playback));
    // Is there a state of this tick already?
    bool hasIt = false;
    if (isOn)
        for (uint32_t i = 0; i < kEntries; ++i)
            if (const uint32_t entry = kFilmStates + 8 + i * kEntrySize; Load8(entry + 19) != 0 && int32_t(Load32(entry)) == tick)
                hasIt = true;
    if (hasIt || True(noTime) || !isOn)
    {
        // Take the lock and give it back at once: that waits for whoever has it
        Call(ctx, base, game_memory_before_saving, kLock);
        return Call(ctx, base, game_state_change_tell_first, kLock);
    }

    if (Load32(kFilmStates) == 0)
        Store32(kFilmStates, Call(ctx, base, downloaded_file_get));
    uint32_t result = Call(ctx, base, stream_can_be_written, Load32(kFilmStates));
    bool isSaved = false;
    if (True(result))
    {
        // Is this one worth a place of its own? Yes, if the one before it is more than a ninth of the film away
        bool isNew = true;
        if (Call(ctx, base, slots_in_use_count, kFilmStates + 4) != 0)
        {
            const uint32_t before = Call(ctx, base, note_list_find_before, kFilmStates + 4, uint32_t(tick), 1u);
            const int32_t since = int32_t(uint32_t(tick) - Load32(kFilmStates + 8 + before * kEntrySize));
            isNew = since >= int32_t(Load32(kFilmStates + 388)) / 9;
        }
        const uint32_t entry = Call(ctx, base, note_list_get_free, kFilmStates + 4, isNew ? 1u : 0u);
        Call(ctx, base, stream_seek, Load32(kFilmStates), Load32(entry + 8));
        Call(ctx, base, game_memory_before_saving, kLock);
        // A checksum over four samples of the state tells later if it was read back well
        const uint32_t state = Load32(kSavedGames + 0x10000 + 62280), written = frame.Address(0);
        Store32(written, 0);
        uint32_t sum = kNone;
        for (const uint32_t at : {0u, 0x200000u - 0x8000u, 0x3F0000u, kStateSize - 4})
            sum = Call(ctx, base, data_get_hash, sum, state + at, 4u);
        Store32(entry + 16, sum);
        // Write its head, then all of it
        const auto Write = [&](uint32_t size) {
            Call(ctx, base, file_writer_put, Load32(kFilmStates), state, size, written);
            return Load32(written) == size;
        };
        isSaved = Write(kHeadSize) && Write(kStateSize) && True(Call(ctx, base, stream_flush, Load32(kFilmStates)));
        result = Call(ctx, base, game_state_change_tell_first, kLock);
    }
    // It didn't work: tell the player, once
    if (!isSaved && Load8(vars::kFilm + 0x10000 + 584) == 0)
    {
        Store8(vars::kFilm + 0x10000 + 584, 1);
        Store32(vars::kFilm + 0x10000 + 588, 10);
    }
    return result;
})

// Lets an AI character play small idle movements (stretch, look around, scratch) now and then while nothing happens.
//   In:  r3 the character's handle
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82515BD0, actor_update_idle_movement, {
    constexpr uint32_t kIdle = h3::native::names::kPosing, kWasIdle = 0x80;
    const uint32_t handle = ctx.r3.u32, actor = Actor(ctx, handle);
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 128);
    // How long it waits between them: from +4 to +8 seconds
    const uint32_t times = Call(ctx, base, actor_get_idle_properties, handle);
    uint32_t result = times, mayBeIdle = 0;
    if (Load8(actor + 7) == 0 && times != 0)
    {
        const uint32_t bits = Load32(actor + 1720), unit = Load32(actor + 20);
        const bool wasIdle = (bits & kWasIdle) != 0;
        // Does it play such a movement now?
        bool isPlaying = false;
        if (wasIdle)
        {
            const uint32_t name = frame.Address(0);
            result = Call(ctx, base, object_get_attachment_pair, unit, frame.Address(8), name);
            isPlaying = True(result) && Load32(name) == kIdle;
        }
        // All that speaks against it: it does something else, it has an enemy, somebody talks to it, it was just startled, ...
        const auto MayBeIdle = [&]() -> uint32_t {
            const int32_t alarm = Short(actor + 770);
            if (Load32(actor + 2688) != kNone || alarm >= 6)
                return 0;
            const uint32_t pose = Load32(actor + 2596);
            const auto HasStimulus = [&] {
                result = Call(ctx, base, unit_has_active_stimulus, unit);
                return True(result);
            };
            if (pose == 138)
            {
                result = Call(ctx, base, unit_weapon_is_up, unit);
                if (True(result) && !HasStimulus())
                    return 0;
            }
            if (pose == 136 || (!isPlaying && HasStimulus()) || Load32(actor + 1672) != 0)
                return 0;
            if ((!isPlaying && Short(actor + 2194) > 0) || Load8(actor + 1629) != 0 || Load8(actor + 1628) != 0)
                return 0;
            const bool isBusy = (bits & 1) != 0 || (bits & 0x08000000) != 0;
            const bool isFree = alarm > 1 ? !isBusy : isPlaying || !isBusy;
            return isFree ? Load8(actor + 1625) & 1 : 0;
        };
        mayBeIdle = MayBeIdle();

        // By chance, from the shortest time to the longest
        const auto RandomTime = [&] {
            const double shortest = Real(times + 4), longest = Real(times + 8);
            return Single(NextRandomUnit(TlsSlot(ctx, kRandomSeed)) * Single(longest - shortest) + shortest);
        };
        const auto Wait = [&](double seconds) {
            Store32(actor + 2268, ToWhole(Single(seconds * Ticks(ctx) + Real(kHalf))));
        };
        if (isPlaying)
        {
            // Something happened: stop the movement
            if (mayBeIdle == 0)
            {
                result = Call(ctx, base, motor_find_slot_of_action, unit, h3::native::actions::kAiImpulse);
                if (result != 0)
                    result = Call(ctx, base, motor_slot_interrupt, unit, result, 1u);
            }
        }
        else
        {
            if (!wasIdle && mayBeIdle != 0)
                Wait(RandomTime());
            if (mayBeIdle != 0)
            {
                const int32_t left = int32_t(Load32(actor + 2268) - 1);
                Store32(actor + 2268, uint32_t(left));
                if (left <= 0)
                {
                    // It is time for the next one
                    const double next = RandomTime();
                    result = Call(ctx, base, actor_make_gesture, handle, kIdle, 1u, 0u);
                    Wait(next);
                }
            }
        }
    }
    const uint32_t now = Load32(actor + 1720);
    Store32(actor + 1720, mayBeIdle != 0 ? now | kWasIdle : now & ~kWasIdle);
    return result;
})

// Removes AI characters that aren't needed any more, when no player is near enough to notice, and then the groups that are empty.
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82554A20, actor_groups_remove_left_over, {
    constexpr uint32_t kTenSeconds = 0x82022850, kNearSquared = 0x820588B8;  // 10; 225 = 15 * 15
    uint32_t result = ctx.r3.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 1280);
    const uint32_t groups = frame.Address(36), players = frame.Address(20), place = frame.Address(56), riders = frame.Address(80);
    const uint32_t members = frame.Address(112);
    const auto AiIsOn = [&] { return Load8(TlsSlot(ctx, tls::kAiGlobals) + 1) != 0; };
    if (AiIsOn())
        BeginTableSearch(groups, TlsSlot(ctx, kActorSquads));

    // Is a player within 15 units of the character?
    const auto PlayerIsNear = [&](uint32_t actor) {
        BeginTableSearch(players, TlsSlot(ctx, kPlayers));
        while (const uint32_t player = Call(ctx, base, data_iterator_next, players))
        {
            const uint32_t unit = Load32(player + 40);
            if (unit == kNone)
                continue;
            Call(ctx, base, object_get_origin, unit, place);
            const double x = Single(Real(place) - Real(actor + 856)), y = Single(Real(place + 4) - Real(actor + 860));
            const double z = Single(Real(place + 8) - Real(actor + 864));
            if (Single(y * y + Single(z * z + Single(x * x))) < Real(kNearSquared))
                return true;
        }
        return false;
    };
    // The vehicle that the character leaves behind goes, too, unless somebody (a biped: type 0) still sits in it
    const auto RemoveVehicle = [&](uint32_t vehicle) {
        result = Call(ctx, base, object_try_and_get_and_verify_type, vehicle, kNone);
        if (result == 0)
            return;
        Call(ctx, base, vehicle_passenger_iterator_new, riders, vehicle);
        while (True(result = Call(ctx, base, object_passenger_iterator_next, riders)))
            if (Load8(Data(ctx, Load32(riders + 16)) + 154) == 0)
                return;
        result = Call(ctx, base, object_delete, vehicle);
    };

    while (AiIsOn())
    {
        const uint32_t group = Call(ctx, base, data_iterator_next, groups);
        result = group;
        if (group == 0)
            break;
        const uint32_t groupHandle = Load32(groups + 4);
        // +80: something may have to be removed. +76: when an enemy was near for the last time; not within ten seconds after that
        const uint32_t time = TlsSlot(ctx, kGameTime), lastNear = Load32(group + 76);
        const bool isTooSoon = lastNear != kNone &&
            int32_t(ToWhole(Single(Ticks(ctx) * Real(kTenSeconds) + Real(kHalf))) + lastNear) >= int32_t(Load32(time + 12));
        if (Load8(group + 80) != 0 && !isTooSoon)
        {
            Store8(group + 80, 0);
            // Copy the list of its characters first, as removing one changes it
            int32_t count = 0;
            for (uint32_t i = Load32(group + 32); i != kNone; i = Load32(Actor(ctx, i) + 112))
                Store32(members + uint32_t(count++) * 4, i);
            for (int32_t i = 0; i < count; ++i)
            {
                // Is it still there? (The upper half of a handle must be the same as in the table)
                const uint32_t member = Load32(members + uint32_t(i) * 4), table = TlsSlot(ctx, kActors);
                if (member == kNone || int32_t(member & 0xFFFF) >= int32_t(Load32(table + 56)))
                    continue;
                const uint32_t actor = Load32(table + 68) + Load32(table + 36) * (member & 0xFFFF);
                const int32_t salt = Short(actor);
                if (salt == 0 || salt != int32_t(member) >> 16 || Load8(actor + 12) == 0)
                    continue;  // +12: it may be removed
                if (Load8(actor + 9) != 0)
                {
                    bool isNoticed = PlayerIsNear(actor);
                    if (!isNoticed && Load32(actor + 20) != kNone)
                        isNoticed = True(Call(ctx, base, object_players_would_notice, Load32(actor + 20)));
                    if (isNoticed)
                    {
                        Store8(group + 80, 1);  // try again later
                        continue;
                    }
                }
                uint32_t vehicle = Load32(actor + 904);
                if (vehicle == Load32(actor + 20))
                    vehicle = kNone;
                Call(ctx, base, actor_delete_with_unit, member, 1u);
                if (vehicle != kNone)
                    RemoveVehicle(vehicle);
            }
        }
        if (Load16(group + 16) == 0)
            result = Call(ctx, base, actor_clump_release, groupHandle);
    }
    return result;
})
