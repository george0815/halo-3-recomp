// Functions around how a user controls a character, texts and streams of bits, tables, the physics' memory, and the kinds of multiplayer
// games.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "cseries/ppc_float.h"
#include "cseries/whole_numbers.h"
#include "game/game_state_layout.h"
#include "game/match_engine.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/simulation_kinds.h"
#include "types/variables_films.h"
#include "types/variables_levels.h"
#include "types/variables_matches.h"
#include "types/variables_menus.h"
#include "types/variables_network.h"
#include "types/variables_objects.h"
#include "types/variables_sound.h"

#include <algorithm>
#include <cstdint>

namespace simulation = h3::native::simulation;  // how this console works together with others

H3_GAME_FUNCTION(82082070, csstrncpy);
H3_GAME_FUNCTION(82082370, text_format_values);  // puts numbers and words into a text, as vsnprintf does
H3_GAME_FUNCTION(820AC748, object_try_and_get_and_verify_type);
H3_GAME_FUNCTION(820B5D30, unit_rider_in_seat);
H3_GAME_FUNCTION(820DB528, animation_state_initialize);
H3_GAME_FUNCTION(820DCD10, record44_reset);
H3_GAME_FUNCTION(820F6DD8, effect_make);
H3_GAME_FUNCTION(821A2F38, sound_predict_load);
H3_GAME_FUNCTION(821BAEF8, physics_world_dispose);
H3_GAME_FUNCTION(821BE640, physics_add_level);
H3_GAME_FUNCTION(821E4640, main_request_menu);
H3_GAME_FUNCTION(821EEAD0, stream_finish_reading);
H3_GAME_FUNCTION(8220F130, film_stop);
H3_GAME_FUNCTION(82211440, text_get_length_up_to_1024);  // text_get_length_1024
H3_GAME_FUNCTION(82216BE8, unit_control_initialize);
H3_GAME_FUNCTION(82216D90, player_input_start);
H3_GAME_FUNCTION(82219420, campaign_points_find_player);
H3_GAME_FUNCTION(822195D8, campaign_metagame_get_player);
H3_GAME_FUNCTION(82221888, bitstream_read_bits_64);
H3_GAME_FUNCTION(82234120, record_112_set);
H3_GAME_FUNCTION(8225BFB0, line_hits_nearby);
H3_GAME_FUNCTION(8225E680, static_heap_initialize);
H3_GAME_FUNCTION(8227F5A0, film_buffers_take);
H3_GAME_FUNCTION(822861E8, offset_list_insert);
H3_GAME_FUNCTION(8228E698, weapon_animation_start);
H3_GAME_FUNCTION(8228FF10, animation_start_by_name);
H3_GAME_FUNCTION(8229FEC0, game_event_take);
H3_GAME_FUNCTION(822AE850, resource_half_release);
H3_GAME_FUNCTION(823AA7F8, game_event_tell_players);
H3_GAME_FUNCTION(824728E0, chud_texture_cam);
H3_GAME_FUNCTION(8258E090, memory_copy);  // memcpy
H3_GAME_FUNCTION(8258E5C0, memory_fill);  // memset
H3_GAME_FUNCTION(8263AD08, havok_property_add);  // gives an object of the physics a note: a number and its value
H3_GAME_FUNCTION(8263AD98, havok_property_remove);  // takes a note away
H3_GAME_FUNCTION(8263B708, havok_body_wake);  // wakes a body of the physics

namespace
{
    using namespace h3::native;
    using namespace h3::native::objects::call_helpers;
    using h3::native::game::EngineOfMatch;
    using objects::Load16;
    using objects::Load32;
    using objects::Load8;
    using objects::Single;
    using objects::TlsSlot;
    namespace ppc = cseries::ppc;
    using namespace h3::native::objects::call_helpers;
    using namespace h3::native::cseries::whole_numbers;
    using namespace h3::native::vars;
    namespace tls = h3::native::game::tls;  // the list of each thread: where the parts of the game's state are
    using h3::native::Whole;

    constexpr uint32_t kControlSize = 236, kUnitControlSize = 104;
    constexpr uint32_t kPlayerSize = 880;
    constexpr uint32_t kBodySize = 144;

    uint32_t Control(const PPCContext& ctx, uint32_t user) { return TlsSlot(ctx, tls::kPlayerControlGlobals) + user * kControlSize + 16; }

    // Are 6 bytes the same? That is how long a console's name is
    bool IsSameConsole(uint32_t a, uint32_t b)
    {
        for (uint32_t i = 0; i < 6; ++i)
            if (Load8(a + i) != Load8(b + i))
                return false;
        return true;
    }

    // Copies a text with letters of 16 bits into a space of 16 letters. The last one is always the end
    void CopyWide16(uint32_t to, uint32_t from)
    {
        constexpr uint32_t kLetters = 16;
        for (uint32_t i = 0; i < kLetters * 2; i += 8)
            Store64(to + i, 0);
        for (uint32_t i = 0; i < kLetters; ++i)
        {
            const uint32_t letter = Load16(from + i * 2);
            Store16(to + i * 2, letter);
            if (letter == 0)
                break;
        }
        Store16(to + (kLetters - 1) * 2, 0);
    }

    // Gives an object of the physics a note, instead of the one that it has already with that number
    //   object {.., +76 its notes, 16 bytes each {number, .., value}, +80 how many}
    uint32_t SetPhysicsNote(PPCContext& ctx, uint8_t* base, uint32_t object, uint32_t number, uint32_t value)
    {
        GuestFrame frame(ctx, base, 32);
        for (int32_t i = 0; i < int32_t(Load32(object + 80)); ++i)
            if (Load32(Load32(object + 76) + uint32_t(i) * 16) == number)
            {
                Call(ctx, base, havok_property_remove, frame.Address(0), object, number);
                break;
            }
        return Call(ctx, base, havok_property_add, object, number, Whole{ uint64_t(int64_t(int32_t(value))) });
    }
}

// Ends the short film (movie) that runs, such as the one before a mission. After some films the game goes back to the menu.
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8220F220, movie_end, {
    // {(byte) one runs, (byte) the part for short films has begun, .., +6 (byte) it is over, .., +32 how to play it}
    constexpr uint32_t kThenMenu = 0x20;
    uint32_t result = ctx.r3.u32;
    // None runs: only forget that one was over
    if (Load8(kMovieRuns + 1) == 0 || Load8(kMovieRuns) == 0)
    {
        Store8(kMovieRuns + 6, 0);
        return result;
    }
    GuestFrame frame(ctx, base, 32);
    const uint32_t bits = Load32(kMovieRuns + 32);
    result = Call(ctx, base, film_stop);
    if ((bits & kThenMenu) != 0)
        result = Call(ctx, base, main_request_menu);
    const uint32_t menu = TlsSlot(ctx, tls::kTextureCamera);
    Store32(kLastInputTime, Load32(kMenuTime));
    if (Load8(menu + 1) != 0)
    {
        result = Call(ctx, base, chud_texture_cam, 0u);
        Store8(menu, 0);
        Store8(menu + 1, 0);
    }
    Store8(kMovieRuns + 6, 0);
    return result;
})

// Gives something a text.
//   In:  r3 {.., +613 the text, 1024 bytes}; r4 the text, or 0
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82210CB8, text_1024_set, {
    constexpr uint32_t kSpace = 1024;
    const uint32_t to = ctx.r3.u32 + 613, text = ctx.r4.u32;
    // Without a text it becomes empty
    if (text == 0)
    {
        Store8(to, 0);
        return ctx.r3.u32;
    }
    GuestFrame frame(ctx, base, 16);
    const uint32_t result = Call(ctx, base, csstrncpy, to, text, kSpace);
    // A text that is too long is cut off here
    Store8(to + kSpace - 1, 0);
    return result;
})

// Puts numbers and words behind a text, as printf does.
//   In:  r3 the text, in a space of 1024 bytes; r4 the text with places for them; r5 and all others are what goes there
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_INT(822113D0, text_append_print_1024, {
    constexpr uint32_t kSpace = 1024;
    const uint32_t text = ctx.r3.u32, format = ctx.r4.u32, list = StoreArgumentList(ctx, 2);
    GuestFrame frame(ctx, base, 48);
    // Write behind the end of the text, as far as there is room
    const uint32_t length = Call(ctx, base, text_get_length_up_to_1024, text);
    Store32(frame.Address(0), list);
    Call(ctx, base, text_format_values, text + length, kSpace - length - 1, format, list);
    Store8(text + kSpace - 1, 0);
    return text;
})

// Which milestone of an online career has somebody reached? The game shows a message for each new one, and the last three also bring an
// achievement.
//   In:  r3 {the rank, its grade, +8 probably the best skill, or NONE, +12 the experience, +16 probably the matches of the basic training}
//   Out: r3 = 0 none yet, 1 has begun, 2 the basic training is over, 3 the rank 5, 4 the rank 7 and enough skill
// (name unconfirmed)
H3_REPLACE_INT(822114B0, statistics_get_step, {
    constexpr uint32_t kForFourth = 0x82809CA8;  // the limit
    const uint32_t numbers = ctx.r3.u32;
    const auto Number = [&](uint32_t at) { return int32_t(Load32(numbers + at)); };
    const int32_t reached = Number(0);
    // Without the network settings the limits aren't known; and somebody who has never played online has no numbers
    if (Number(8) == -1 || Load8(kNetworkSettingsAreMissing) != 0 || Load8(kHasNetworkSettings) == 0)
        return 0;
    // From the highest one down. The basic training is over after enough matches of it, or with enough experience from others
    if (reached >= 7 && Number(8) >= int32_t(Load32(kForFourth)))
        return 4;
    if (reached >= 5)
        return 3;
    if (Number(16) >= int32_t(Load32(kStatisticsForThird)) || Number(12) >= int32_t(Load32(kStatisticsForSecond)))
        return 2;
    return reached >= 1 || Number(12) > 0 ? 1 : 0;
})

// Begins to control a character: nothing is pressed, and one looks where the character looks.
//   In:  r3 user, or NONE; r4 the character, or NONE
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(822153B8, player_control_begin, {
    constexpr uint32_t kIsRunning = 1419, kFirst = 0x820018E4, kSecond = 0x82000AB4;
    const uint32_t user = ctx.r3.u32, unit = ctx.r4.u32;
    if (user == kNone)
        return user;
    const uint32_t control = Control(ctx, user);
    // The user does that already
    if (Load8(TlsSlot(ctx, tls::kPlayerControlGlobals) + kIsRunning) != 0 && Load32(control) == unit)
        return user;
    GuestFrame frame(ctx, base, 32);
    // Begin with everything 0
    Call(ctx, base, memory_fill, control, 0u, kControlSize);
    Store32(control, unit);
    Call(ctx, base, unit_control_initialize, control + 4);
    // How far up and down one can look: 85.5 degrees each way
    StoreFloat(control + 188, Real(kSecond));
    Store32(control + 168, kNone);
    StoreFloat(control + 184, Real(kFirst));
    return Call(ctx, base, player_input_start, Load32(control), control + 4);
})

// Empties the record that says what a character should do: no button, no other weapon or grenade, nothing aimed at.
//   In:  r3 the record, 104 bytes
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_INT(82216BE8, unit_control_initialize, {
    const uint32_t record = ctx.r3.u32;
    GuestFrame frame(ctx, base, 16);
    // Begin with everything 0
    Call(ctx, base, memory_fill, record, 0u, kUnitControlSize);
    Store16(record + 32, 0xFFFF);  // weapons and grenades
    Store8(record + 34, 0xFF);
    Store8(record + 35, 0xFF);
    Store16(record + 36, 0xFFFF);
    Store16(record + 38, 0xFFFF);
    Store32(record + 44, kNone);
    Store32(record + 48, kNone);
    for (uint32_t i = 52; i <= 60; i += 4)  // what is aimed at
        Store32(record + i, kNone);
    return record;
})

// Hands what a user wants on to that user's character.
//   In:  r3 user
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82216E40, player_control_apply, {
    constexpr uint32_t kUnits = 960, kUnitSize = 108;  // {the character, +4 its record}, four of them
    const uint32_t control = Control(ctx, ctx.r3.u32), units = TlsSlot(ctx, tls::kPlayerControlGlobals) + kUnits;
    uint32_t result = ctx.r3.u32;
    if (Load32(control) == kNone)
        return result;
    GuestFrame frame(ctx, base, 32);
    for (uint32_t i = 0; i < 4; ++i)
        if (const uint32_t unit = units + i * kUnitSize; Load32(unit) == Load32(control))
            result = Call(ctx, base, memory_copy, unit + 4, control + 4, kUnitControlSize);
    return result;
})

// May points be counted in this game of the campaign?
//   Out: r3 = 1 if so
// (name unconfirmed)
H3_REPLACE_INT(82217E98, campaign_scoring_is_allowed, {
    constexpr uint32_t kIsOn = 338, kBits = 9260, kEnded = 0x30;  // slot: {.., +9260 bits}
    return Load8(TlsSlot(ctx, kGame) + kIsOn) != 0 && (Load32(TlsSlot(ctx, tls::kCampaignScore) + kBits) & kEnded) == 0 ? 1 : 0;
})

// Gives a player more points, but not more than were made in all.
//   In:  r3 player; f1 how many
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(822192B0, campaign_scoring_add_points, {
    constexpr uint32_t kShown = 0x82808720;  // slot; and the copy that is shown {.., +20 the points}
    const uint32_t player = ctx.r3.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 32);
    const uint32_t all = Call(ctx, base, campaign_points_find_player, TlsSlot(ctx, tls::kCampaignScore), player, 0u);
    const uint32_t shown = Call(ctx, base, campaign_metagame_get_player, kShown, player);
    const int32_t most = int32_t(Load32(all + 20) + Load32(all + 12));
    const int32_t toAdd = ppc::Fctiwz(Single(ctx.f1.f64 + Real(kHalf)));
    Store32(shown + 20, uint32_t(std::min(int32_t(uint32_t(toAdd) + Load32(shown + 20)), most)));
    return shown;
})

// Lets go of one half of a resource, and notes that it isn't loaded.
//   In:  r3 the cache for resources {.., +108 its control {.., +36 one bit for each half}, .., +208 the tables for the users}; r4 the half
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8221D948, resource_half_delete, {
    const uint32_t cache = ctx.r3.u32, half = ctx.r4.u32, control = cache + 108;
    GuestFrame frame(ctx, base, 32);
    const uint32_t result = Call(ctx, base, resource_half_release, control, half, cache + 208);
    const uint32_t word = Load32(control + 36) + ((half & 0xFFFF) >> 5) * 4;
    Store32(word, Load32(word) & ~(1u << (half & 31)));
    return result;
})

// Makes something for a key ready, unless it is there already.
//   In:  r3 the store (functions: 0 finds a place, 4 is it filled, 8 begins, 12 ends, 20 fills it); r4 the key
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8221FDB0, store_fill_if_needed, {
    const uint32_t store = ctx.r3.u32, key = ctx.r4.u32;
    const auto Function = [&](uint32_t at) { return Load32(Load32(store) + at); };
    GuestFrame frame(ctx, base, 32);
    // Which place belongs to the key, and is it filled already?
    const uint32_t place = CallIndirect(ctx, base, Function(0), store, key, 17u, 0u);
    const uint32_t isFilled = CallIndirect(ctx, base, Function(4), store, place);
    if (True(isFilled))
        return isFilled;
    // Begin, fill it, and end
    CallIndirect(ctx, base, Function(8), store, place);
    CallIndirect(ctx, base, Function(20), store, key);
    return CallIndirect(ctx, base, Function(12), store);
})

// Reads any number of bits from a stream.
//   In:  r3 the stream; r4 where to put them; r5 how many
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(822212E0, bitstream_read_raw, {
    const uint32_t stream = ctx.r3.u32;
    uint32_t to = ctx.r4.u32, bits = ctx.r5.u32, result = stream;
    GuestFrame frame(ctx, base, 48);
    // 64 at once, as long as there are so many
    for (; bits >= 64; bits -= 64)
    {
        result = Call(ctx, base, bitstream_read_bits_64, stream, 64u);
        Store64(to, ctx.r3.u64);
        to += 8;
    }
    if (bits == 0)
        return result;
    // The rest goes to the upper end, and is stored byte by byte
    result = Call(ctx, base, bitstream_read_bits_64, stream, bits);
    uint64_t rest = ctx.r3.u64 << (64 - bits);
    for (uint32_t left = (bits + 7) / 8; left != 0; --left)
    {
        Store8(to++, uint32_t(rest >> 56));
        rest <<= 8;
    }
    return result;
})

// How fast does the game run now? A script can make a level of the campaign slower.
//   Out: f1 = 1: as usual
// (name unconfirmed)
H3_REPLACE_FLOAT(822262C8, game_get_script_speed, {
    constexpr uint32_t kMultiplayer = 2;  // slot: {.., +28 the speed}
    return Load32(TlsSlot(ctx, kGame) + 16) == kMultiplayer ? Real(kOne) : Real(TlsSlot(ctx, tls::kPhysicsConstants) + 28);
})

// Starts an effect on an object, with a given strength.
//   In:  r3 the effect; r5 the object; f1 how strong; r7 to r10 and one more on the stack are passed on
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82234268, effect_start_on_object_with_strength, {
    const uint32_t effect = ctx.r3.u32, object = ctx.r5.u32, a = ctx.r7.u32, b = ctx.r8.u32, c = ctx.r9.u32, d = ctx.r10.u32;
    const uint32_t kind = Load32(ctx.r1.u32 + 92);
    const double strength = ctx.f1.f64;
    GuestFrame frame(ctx, base, 144);
    const uint32_t record = frame.Address(0);
    // The order for the effect {bits, .., +8 object, .., +76 and +80 how strong}
    Store32(record, 0);
    Call(ctx, base, record_112_set, record, effect, a, b, c, d, kind);
    StoreFloat(record + 76, strength);
    Store32(record + 8, object);
    StoreFloat(record + 80, strength);
    return Call(ctx, base, effect_make, record);
})

// The same at a place, or without one.
//   In:  r3 the effect; r4 the place, or 0; r5 (byte) is noted with it; r6 to r10 are passed on
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(822342D8, effect_start_at_place, {
    const uint32_t effect = ctx.r3.u32, place = ctx.r4.u32, note = ctx.r5.u32;
    const uint32_t a = ctx.r6.u32, b = ctx.r7.u32, c = ctx.r8.u32, d = ctx.r9.u32, kind = ctx.r10.u32;
    GuestFrame frame(ctx, base, 144);
    const uint32_t record = frame.Address(0);
    // The order for the effect {bits, .., +12 the place, +24 (byte) the note}
    Store32(record, 0);
    Call(ctx, base, record_112_set, record, effect, a, b, c, d, kind);
    if (place != 0)
        Copy(record + 12, place, 12);
    Store8(record + 24, note);
    return Call(ctx, base, effect_make, record);
})

// Calls a function for each thing in a queue that is complete.
//   In:  r3 {how many, +4 one bit for each that is complete, .., +68 the things, 92 bytes each}; r4 the function
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8223CC18, queue_for_each_complete, {
    const uint32_t queue = ctx.r3.u32, function = ctx.r4.u32;
    const int32_t count = int32_t(Load32(queue));
    uint32_t result = queue;
    GuestFrame frame(ctx, base, 64);
    for (uint32_t i = 0; int32_t(i) < count; ++i)
        // Other threads may still be writing into the others
        if ((Load32(queue + 4 + (i >> 5) * 4) >> (i & 31) & 1) != 0)
            result = CallIndirect(ctx, base, function, queue + 68 + i * 92, 0u);
    return result;
})

// Gives the object that a record is about, if it is about one that still exists.
//   In:  r3 the record {.., +2 (byte) 1: about an object, .., +24 the object}
//   Out: r3 = the object, or NONE
// (name unconfirmed)
H3_REPLACE_INT(8223D6F8, record_get_object, {
    const uint32_t record = ctx.r3.u32, object = Load32(record + 24);
    if (Load8(record + 2) != 1)
        return kNone;
    GuestFrame frame(ctx, base, 16);
    return Call(ctx, base, object_try_and_get_and_verify_type, object, kNone) != 0 ? object : kNone;
})

// Has the sounds loaded that a film scene needs during a piece of time.
//   In:  r3 the scenes {.., +72 how many shots, +76 each, 164 bytes}; r4 which shot; r5 from; r6 to (pictures)
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8223FF48, cinematic_shot_prepare_sounds, {
    const uint32_t scene = ctx.r3.u32, which = ctx.r4.u32;
    const int32_t from = int32_t(ctx.r5.u32), to = int32_t(ctx.r6.u32);
    uint32_t result = scene;
    if (scene == 0 || int32_t(which) < 0 || int32_t(which) >= int32_t(Load32(scene + 72)))
        return result;
    GuestFrame frame(ctx, base, 48);
    const uint32_t shot = Load32(scene + 76) + which * 164;  // {.., +56 how many sounds, +60 each: {.., +12 the tag, +16 when}}
    for (int32_t i = 0; i < int32_t(Load32(shot + 56)); ++i)
    {
        const uint32_t sound = Load32(shot + 60) + uint32_t(i) * 36;
        // Only the sounds that begin within these pictures
        if (const int32_t when = int32_t(Load32(sound + 16)); when >= from && when < to)
            result = Call(ctx, base, sound_predict_load, Load32(sound + 12));
    }
    return result;
})

// How far are the black bars of a film scene, a third of a second after it began?
//   Out: f1 = 0 to 1
// (name unconfirmed)
H3_REPLACE_FLOAT(8223FFE8, cinematic_get_bars, {
    constexpr uint32_t kPerTick = 0x82022DBC;  // slot: {.., +52 when it began}; 0.1
    ppc::FlushModeOff flushModeOff(ctx);
    const uint32_t ticks = Load32(TlsSlot(ctx, kGameTime) + 12) - Load32(TlsSlot(ctx, tls::kCinematics) + 52);
    return ClampToUnit(Single(ToReal(ticks) * Real(kPerTick)));
})

// Pushes a body of the physics, after waking it.
//   In:  r3 the body {.., +160 how it moves {its functions, ..}}; r4 the push
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82242868, physics_body_push, {
    constexpr uint32_t kFunction = 64;
    const uint32_t body = ctx.r3.u32, push = ctx.r4.u32, motion = body + 160;
    GuestFrame frame(ctx, base, 32);
    Call(ctx, base, havok_body_wake, body);
    return CallMethod(ctx, base, motion, kFunction, push);
})

// Gives a body of the physics a speed, after waking it.
//   In:  r3 the body; r4 the speed
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(822429D8, physics_body_set_speed, {
    constexpr uint32_t kFunction = 60;
    const uint32_t body = ctx.r3.u32, speed = ctx.r4.u32, motion = body + 160;
    GuestFrame frame(ctx, base, 32);
    Call(ctx, base, havok_body_wake, body);
    return CallMethod(ctx, base, motion, kFunction, speed);
})

// Finds a console among those that play together.
//   In:  r3 the session {.., +0xEFF0 for each of 16: its name, 6 bytes, (byte) in use, ..}; r4 the name
//   Out: r3 = which one, or NONE
// (name unconfirmed)
H3_REPLACE_INT(82247028, session_find_console, {
    const uint32_t consoles = ctx.r3.u32 + 0xEFF0;
    for (uint32_t i = 0; i < 16; ++i)
        if (const uint32_t console = consoles + i * 22; Load8(console + 6) != 0 && IsSameConsole(console, ctx.r4.u32))
            return i;
    return kNone;
})

// Is a session in one of the states in which others can join or play?
//   In:  r3 the session {.., +0x679F8 its state}
//   Out: r3 = 1 if so
// (name unconfirmed)
H3_REPLACE_INT(8224A688, session_is_established, {
    const uint32_t state = Load32(ctx.r3.u32 + 0x679F8);
    return state >= 4 && state < 10 ? 1 : 0;
})

// Sends a message about the game (such as who killed whom) to all, with the next number.
//   In:  r3 the message {.., +8 its number, 0 to 63}
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8224FC40, game_event_send, {
    constexpr uint32_t kNext = 0x14BE4;
    const uint32_t message = ctx.r3.u32;
    if (Load8(TlsSlot(ctx, kGame) + 20) == simulation::kClient)
        return message;
    GuestFrame frame(ctx, base, 16);
    // The numbers go round: after 63 comes 0. A console that only follows doesn't send any
    const uint32_t next = TlsSlot(ctx, tls::kGameEngineGlobals) + kNext;
    Store32(message + 8, Load32(next));
    Store32(next, uint32_t(int32_t(Load32(next) + 1) % 64));
    Call(ctx, base, game_event_tell_players, message);
    return Call(ctx, base, game_event_take, message, 1u);
})

// Reads a small number from a table with a row for each kind.
//   In:  r3 the table; r4 which row, or NONE: the common one behind all others; r5 which number
//   Out: r3 = the number
// (name unconfirmed)
H3_REPLACE_INT(82250408, byte_table_get, {
    constexpr uint32_t kRow = 68, kCommon = 17412;
    const uint32_t table = ctx.r3.u32, row = ctx.r4.u32;
    return uint32_t(Byte(table + (row == kNone ? kCommon : row * kRow + 4) + ctx.r5.u32));
})

// Notes in a body of the physics to which object of the game it belongs.
//   In:  r3 the body; r4 the number
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82250980, physics_body_set_note_1, { return SetPhysicsNote(ctx, base, ctx.r3.u32, 8193, ctx.r4.u32); })

// The same for a second number.
//   In:  r3 the body; r4 the number
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82250AC0, physics_body_set_note_2, { return SetPhysicsNote(ctx, base, ctx.r3.u32, 8194, ctx.r4.u32); })

// Does a box of the level touch the invisible shape of a body?
//   In:  r3 which body, or NONE; r4 the box
//   Out: r3 = what the called function answers, or 0
// (name unconfirmed)
H3_REPLACE_INT(8225BF50, physics_body_test_box, {
    constexpr uint32_t kHasShape = 8;
    const uint32_t body = ctx.r3.u32;
    if (body == kNone)
        return 0;
    const uint32_t entry = Element(Load32(kPhysicsBodies), body, kBodySize), shape = Load32(entry + 136);
    if ((Load32(entry + 4) & kHasShape) == 0 || shape == 0)
        return 0;
    return Call(ctx, base, line_hits_nearby, shape, ctx.r4.u32, kNone);
})

// Starts the physics anew, such as after a saved game was loaded.
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8225E8D8, physics_restart, {
    GuestFrame frame(ctx, base, 32);
    const bool hadHeap = Load32(kPhysicsStoreThird) != 0;
    Call(ctx, base, physics_world_dispose);
    uint32_t result = Call(ctx, base, physics_add_level, 0u);
    // It begins now; if its heap got lost on the way, make a new one
    Store32(TlsSlot(ctx, tls::kPhysicsGameState) + 4, Load32(TlsSlot(ctx, kGameTime) + 12));
    if (hadHeap && Load32(kPhysicsStoreThird) == 0)
        result = Call(ctx, base, static_heap_initialize);
    return result;
})

// Gives a piece of the physics' memory back.
//   In:  r3 the memory; r4 how large; r5 what it was used for
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8225EE68, physics_memory_release, {
    constexpr uint32_t kRelease = 16;
    return CallMethod(ctx, base, kPhysicsMemoryManager, kRelease, ctx.r3.u32, ctx.r4.u32, ctx.r5.u32);
})

// Gets a piece of the physics' memory.
//   In:  r3 how large; r4 what for
//   Out: r3 = the memory
// (name unconfirmed)
H3_REPLACE_INT(8225EE90, physics_memory_get_piece, {
    constexpr uint32_t kGet = 12;
    return CallMethod(ctx, base, kPhysicsMemoryManager, kGet, ctx.r3.u32, ctx.r4.u32);
})

// To which of five groups does a kind of shape in the physics belong?
//   In:  r3 the kind
//   Out: r3 = 0 to 4
// (name unconfirmed)
H3_REPLACE_INT(8225EEB8, physics_shape_get_group, {
    constexpr uint8_t kGroups[] = { 3, 4, 3, 4, 4, 4, 0, 0, 1, 2, 2, 2, 3, 3, 0, 0, 0, 3, 4 };  // for kinds 3 to 21
    const uint32_t kind = ctx.r3.u32 - 3;
    return kind < sizeof(kGroups) ? kGroups[kind] : 0;
})

// Gives something a name.
//   In:  r3 {.., +16 the name, 16 letters of 16 bits}; r4 the name
//   Out: r3 as it came
// (name unconfirmed)
H3_REPLACE_INT(822659A8, record_set_wide_name, {
    CopyWide16(ctx.r3.u32 + 16, ctx.r4.u32);
    return ctx.r3.u32;
})

// Gives something a description.
//   In:  r3 {.., +48 the description, 128 bytes}; r4 the text
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82265A38, record_set_description, {
    constexpr uint32_t kSpace = 128;
    const uint32_t to = ctx.r3.u32 + 48, text = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    // Begin with everything 0
    Call(ctx, base, memory_fill, to, 0u, kSpace);
    const uint32_t result = Call(ctx, base, csstrncpy, to, text, kSpace);
    Store8(to + kSpace - 1, 0);
    return result;
})

// Tells how far a player's motion sensor reaches by the rules of a match: seven distances from 10 to 150 meters.
//   In:  r3 a player's rules for it {.., +2 (short) which distance, 1 to 7}
//   Out: f1 = the distance in meters, or 0
// (name unconfirmed)
H3_REPLACE_FLOAT(82266908, motion_sensor_get_range, {
    constexpr uint32_t kSizes[] = { 0x82022850, 0x82022BBC, 0x82024448, 0x82033B90, 0x82000A5C, 0x82022BA4, 0x82000A58 };
    const uint32_t which = Load16(ctx.r3.u32 + 2) - 1u;
    return Real(which < 7 ? kSizes[which] : kZero);
})

// Gives the player to whom an object belongs in a multiplayer game.
//   In:  r3 object {.., +24 (short) a player's number that all consoles know}
//   Out: r3 = the player, or NONE
// (name unconfirmed)
H3_REPLACE_INT(8226D250, object_get_rules_player, {
    constexpr uint32_t kNumbers = 0xE198, kMost = 16;  // in the rules: the number of each player
    const uint32_t object = ctx.r3.u32;
    if (object == kNone)
        return kNone;
    const uint32_t data = Data(ctx, object);
    if (data == 0 || Short(data + 24) == -1)
        return kNone;
    const uint32_t numbers = TlsSlot(ctx, tls::kGameEngineGlobals) + kNumbers, players = TlsSlot(ctx, kPlayers);
    for (uint32_t i = 0; i < kMost; ++i)
        if (int32_t(Load32(numbers + i * 4)) == Short(data + 24))
            // A handle: the place, and a number that says which one of those that were there
            return uint32_t(Load16(Load32(players + 68) + Load32(players + 36) * i)) << 16 | i;
    return kNone;
})

// Does anybody sit in a vehicle?
//   In:  r3 vehicle
//   Out: r3 = 1 if so
// (name unconfirmed)
H3_REPLACE_INT(822754E0, vehicle_has_rider, {
    const uint32_t vehicle = ctx.r3.u32, seats = Load32(TagData(Load32(Data(ctx, vehicle))) + 672);
    GuestFrame frame(ctx, base, 16);
    uint32_t seat = 0;
    while (int32_t(seat) < int32_t(seats) && Call(ctx, base, unit_rider_in_seat, vehicle, uint32_t(int32_t(int16_t(seat)))) == kNone)
        ++seat;
    return seat != seats ? 1 : 0;
})

// Tells the kind of multiplayer game something about a player.
//   In:  r3 player
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82276F88, game_engine_player_event_44, {
    const uint32_t player = ctx.r3.u32, engine = EngineOfMatch(ctx);
    return engine == 0 ? player : CallMethod(ctx, base, engine, 44, player);
})

// Asks the kind of multiplayer game whether two teams are enemies.
//   In:  r3, r4 the teams
//   Out: r3 = its answer, or 0 when no such game is played
// (name unconfirmed)
H3_REPLACE_INT(82278020, game_engine_teams_are_enemies, {
    const uint32_t a = ctx.r3.u32, b = ctx.r4.u32, engine = EngineOfMatch(ctx);
    return engine == 0 ? 0 : CallMethod(ctx, base, engine, 180, a, b);
})

// Gives the map that was loaded from the network or the disk. If it isn't there, both places are read again first.
//   Out: r3 = its data, or 0
// (name unconfirmed)
H3_REPLACE_INT(8227F8C0, downloaded_file_get, {
    constexpr uint32_t kPlaces = 28, kPlaceSize = 152;
    GuestFrame frame(ctx, base, 32);
    uint32_t found = Call(ctx, base, film_buffers_take, kFilmBuffers, 0u);
    if (found != 0)
        return found + 16;
    // Wait for both places, and look again
    for (uint32_t i = 0; i < 2; ++i)
        Call(ctx, base, stream_finish_reading, kFilmBuffers + kPlaces + i * kPlaceSize);
    found = Call(ctx, base, film_buffers_take, kFilmBuffers, 0u);
    return found == 0 ? 0 : found + 16;
})

// Finds the last entry of a list of 16 that is in use.
//   In:  r3 the list, 24 bytes each {.., +22 (byte) in use}
//   Out: r3 = which one, or NONE when the list is empty
// (name unconfirmed)
H3_REPLACE_INT(82280130, list16_find_last_used, {
    uint32_t found = kNone;
    // Go over all of them: a later one takes the place of an earlier one
    for (uint32_t i = 0; i < 16; ++i)
        if (Load8(ctx.r3.u32 + i * 24 + 22) != 0)
            found = i;
    return found;
})

// How long is a text with letters of 16 bits?
//   In:  r3 the text
//   Out: r3 = how many letters, 16 at most
// (name unconfirmed)
H3_REPLACE_INT(82281DB0, wide_text_get_length_16, {
    uint32_t length = 0;
    while (length < 16 && Load16(ctx.r3.u32 + length * 2) != 0)
        ++length;
    return length;
})

// Does a player play on this console?
//   In:  r3 player {.., +20 the console's name, 6 bytes}
//   Out: r3 = 1 if so
// (name unconfirmed)
H3_REPLACE_INT(82282418, player_is_on_this_console, {
    constexpr uint32_t kThisConsole = 0xE595;  // in the game's description
    return IsSameConsole(TlsElement(ctx, kPlayers, ctx.r3.u32, kPlayerSize) + 20, TlsSlot(ctx, kGame) + kThisConsole) ? 1 : 0;
})

// Gets a piece of memory from a heap, behind the last piece in use.
//   In:  r3 the heap {.., +40 how large, .., +48 where its memory begins, .., +56 the last piece, .., +63 (byte) pieces have more in front;
//        all counted from the heap itself}; r4 how much
//   Out: r3 = the record about the piece, or 0 when there is no room
// (name unconfirmed)
H3_REPLACE_INT(822862B8, heap_allocate_at_end, {
    const uint32_t heap = ctx.r3.u32, size = ctx.r4.u32, last = Load32(heap + 56);
    const uint32_t memory = Load32(heap + 48) == 0 ? 0 : heap + Load32(heap + 48);
    // Behind the last piece, or at the beginning if there is none. (Its own size stands at its beginning)
    uint32_t place = memory;
    if (last != 0)
        place = Load32(heap + last) + heap + last - (Load8(heap + 63) != 0 ? 16 : 0);
    // No room
    if (place + size > memory + Load32(heap + 40))
        return 0;
    return Call(ctx, base, offset_list_insert, heap, place, size, 0u, 0u, 0u, last == 0 ? 0 : heap + last);
})

// Finds an entry in a table by its key.
//   In:  r3 the table {.., +32 how many lists, .., +44 a function that makes a number from a key, +48 one that compares two keys, ..,
//        +64 the lists}; r4 the key
//   Out: r3 = the entry {key, +4 the key's number, +8 the next one in the list}, or 0
// (name unconfirmed)
H3_REPLACE_INT(822870A0, keyed_table_find, {
    const uint32_t table = ctx.r3.u32, key = ctx.r4.u32;
    GuestFrame frame(ctx, base, 48);
    const uint32_t number = CallIndirect(ctx, base, Load32(table + 44), key), lists = Load32(table + 32);
    for (uint32_t entry = Load32(table + 64 + RemainderUnsigned(number, lists) * 4); entry != 0; entry = Load32(entry + 8))
        if (Load32(entry + 4) == number && True(CallIndirect(ctx, base, Load32(table + 48), key, Load32(entry))))
            return entry;
    return 0;
})

// Takes an entry out of a list, and lets the ones behind it move up.
//   In:  r3 which one
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8228DBC0, list11_remove, {
    constexpr uint32_t kCount = kLoudspeakerQueue + 176, kSize = 16;
    int32_t which = int32_t(ctx.r3.u32);
    // One less, and each one behind it moves one place to the front
    Store32(kCount, Load32(kCount) - 1);
    for (; which < int32_t(Load32(kCount)); ++which)
    {
        const uint32_t to = kLoudspeakerQueue + uint32_t(which) * kSize;
        Copy(to, to + kSize, kSize);
    }
    return uint32_t(which);
})

// Starts the animation of a character that a film scene or a script asks for.
//   In:  r3 the animation state {.., +52 a second channel, .., +124 the tag with the animations}; r4, r5 which animation
//   Out: r3 = 1 when it plays, else 0
// (name unconfirmed)
H3_REPLACE_INT(8228EE88, animation_start_custom, {
    constexpr uint32_t kAny = 226, kIdle = 182;  // names (see tools/re/string_ids.py)
    const uint32_t state = ctx.r3.u32, a = ctx.r4.u32, b = ctx.r5.u32;
    GuestFrame frame(ctx, base, 80);
    // Something must play in any case
    Call(ctx, base, animation_start_by_name, state, kAny, kAny, kAny, kIdle, 4u, 29u);
    uint32_t isPlaying = 0;
    if (Load32(state + 124) != kNone)
    {
        const uint32_t which = frame.Address(0);
        Call(ctx, base, record44_reset, which);
        Store32(which + 8, a);
        Store16(which + 12, b);
        Store32(which, Load32(state + 124));
        isPlaying = Call(ctx, base, weapon_animation_start, state, state, which);
    }
    // It plays: the second channel isn't needed any more
    if (True(isPlaying))
        Call(ctx, base, animation_state_initialize, state + 52);
    return isPlaying;
})

// Tells which entry of the table of shared things stands for the rules of the match (see game_engine_share_rules).
//   Out: r3 = the entry, or kNone when there is none or no match is played
// (name unconfirmed)
H3_REPLACE_INT(8229F7C0, engine_get_shared_entry, { return EngineOfMatch(ctx) == 0 ? kNone : Load32(TlsSlot(ctx, tls::kGameEngineGlobals) + 44); })
