// Larger functions from many places: animations of a character's hands and body, new effects, commands for the graphics chip,
// the lists that players see in menus, objects that the level's maker placed, and what AI characters notice.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "objects/call_helpers.h"
#include "replace.h"
#include "types/string_names.h"
#include "types/motor_names.h"

#include <atomic>
#include <cmath>
#include <cstdint>

namespace names = h3::native::names;  // the game's own names for parts, animations and values
namespace motor_tasks = h3::native::motor_tasks;

PPC_EXTERN_FUNC(sub_82080608);  // system_milliseconds
PPC_EXTERN_FUNC(sub_820807A0);  // game_is_playback
PPC_EXTERN_FUNC(sub_82081358);
PPC_EXTERN_FUNC(sub_82081428);
PPC_EXTERN_FUNC(sub_82081E90);  // map_get_load_state
PPC_EXTERN_FUNC(sub_82084740);  // data_iterator_next
PPC_EXTERN_FUNC(sub_82085528);  // datum_delete
PPC_EXTERN_FUNC(sub_8208B0E8);  // signed_in_user_find
PPC_EXTERN_FUNC(sub_8208B418);  // output_user_count_clamped
PPC_EXTERN_FUNC(sub_8208D430);
PPC_EXTERN_FUNC(sub_8208DB10);  // pending_count_timed_out
PPC_EXTERN_FUNC(sub_8208DBD0);  // slot_list_find_last
PPC_EXTERN_FUNC(sub_820932E8);
PPC_EXTERN_FUNC(sub_8209A080);  // object_get_origin
PPC_EXTERN_FUNC(sub_8209A6A8);
PPC_EXTERN_FUNC(sub_8209A938);
PPC_EXTERN_FUNC(sub_8209B150);  // transition_function_evaluate
PPC_EXTERN_FUNC(sub_8209B278);  // vector3d_rotate_about_axis
PPC_EXTERN_FUNC(sub_8209C9F8);  // teams_are_enemies
PPC_EXTERN_FUNC(sub_820A1B48);  // object_get_orientation
PPC_EXTERN_FUNC(sub_820A2B80);  // real_quantize
PPC_EXTERN_FUNC(sub_820A79F8);
PPC_EXTERN_FUNC(sub_820AAE70);  // datum_new
PPC_EXTERN_FUNC(sub_820AC7C0);  // datum_try_and_get
PPC_EXTERN_FUNC(sub_820ADD38);  // object_look_state_get
PPC_EXTERN_FUNC(sub_820ADEF0);  // object_get_head_position
PPC_EXTERN_FUNC(sub_820AF9F0);  // prop_reference_position
PPC_EXTERN_FUNC(sub_820B19D8);
PPC_EXTERN_FUNC(sub_820B36B8);  // pathfinding_sector_reference_valid
PPC_EXTERN_FUNC(sub_820B4F70);  // actor_key_slot_set
PPC_EXTERN_FUNC(sub_820B50A0);  // actor_look_request_wins
PPC_EXTERN_FUNC(sub_820B6938);
PPC_EXTERN_FUNC(sub_820BAB88);
PPC_EXTERN_FUNC(sub_820BF570);  // unit_get_overlay_animation_name
PPC_EXTERN_FUNC(sub_820C04A8);
PPC_EXTERN_FUNC(sub_820CB800);  // squad_get_task_state_word
PPC_EXTERN_FUNC(sub_820CC3B8);  // shared_buffer_take
PPC_EXTERN_FUNC(sub_820CD828);  // ai_point_distance_squared
PPC_EXTERN_FUNC(sub_820D2188);
PPC_EXTERN_FUNC(sub_820D76B8);
PPC_EXTERN_FUNC(sub_820DB528);  // animation_state_initialize
PPC_EXTERN_FUNC(sub_820DC250);  // record36_initialize
PPC_EXTERN_FUNC(sub_820DC840);
PPC_EXTERN_FUNC(sub_820DCD10);  // record44_reset
PPC_EXTERN_FUNC(sub_820DD5B0);
PPC_EXTERN_FUNC(sub_820DD7A8);  // motor_slot_begin
PPC_EXTERN_FUNC(sub_820E12A8);
PPC_EXTERN_FUNC(sub_820E6C18);
PPC_EXTERN_FUNC(sub_820E8C70);
PPC_EXTERN_FUNC(sub_820E8FE8);
PPC_EXTERN_FUNC(sub_820ED108);  // linked_flag_set
PPC_EXTERN_FUNC(sub_820F0D58);  // unit_update_boosting_flag
PPC_EXTERN_FUNC(sub_820F0E68);
PPC_EXTERN_FUNC(sub_820F5268);  // game_engine_is_running
PPC_EXTERN_FUNC(sub_82102AC0);  // animation_state_seconds_get
PPC_EXTERN_FUNC(sub_8211AD78);
PPC_EXTERN_FUNC(sub_82122330);
PPC_EXTERN_FUNC(sub_8212ABB8);
PPC_EXTERN_FUNC(sub_8212AC48);  // string_id_entry_find
PPC_EXTERN_FUNC(sub_82146438);
PPC_EXTERN_FUNC(sub_821538E0);
PPC_EXTERN_FUNC(sub_82163B78);
PPC_EXTERN_FUNC(sub_82167BE0);  // device_set_texture_clamp
PPC_EXTERN_FUNC(sub_8216FF90);
PPC_EXTERN_FUNC(sub_82173228);
PPC_EXTERN_FUNC(sub_82192B70);  // device_submit_frame_marker
PPC_EXTERN_FUNC(sub_82192C50);
PPC_EXTERN_FUNC(sub_82192DC0);  // d3d_write_cache_flush
PPC_EXTERN_FUNC(sub_82195E88);
PPC_EXTERN_FUNC(sub_821CE478);
PPC_EXTERN_FUNC(sub_821D91D0);
PPC_EXTERN_FUNC(sub_821D9C98);
PPC_EXTERN_FUNC(sub_821F35F8);
PPC_EXTERN_FUNC(sub_821F46E8);  // map_copy_failure_find
PPC_EXTERN_FUNC(sub_821F4778);
PPC_EXTERN_FUNC(sub_821F4848);
PPC_EXTERN_FUNC(sub_821F5828);
PPC_EXTERN_FUNC(sub_821F5970);
PPC_EXTERN_FUNC(sub_82201E60);
PPC_EXTERN_FUNC(sub_82220790);
PPC_EXTERN_FUNC(sub_82221398);  // bitstream_write_bool
PPC_EXTERN_FUNC(sub_82221480);  // bitstream_write_bits
PPC_EXTERN_FUNC(sub_822735E8);
PPC_EXTERN_FUNC(sub_8228EB20);  // animation_get_marker
PPC_EXTERN_FUNC(sub_8228F1A8);
PPC_EXTERN_FUNC(sub_8228FF10);  // animation_start_by_name
PPC_EXTERN_FUNC(sub_822B7290);
PPC_EXTERN_FUNC(sub_822DE920);  // object_collision_setup
PPC_EXTERN_FUNC(sub_822FD128);
PPC_EXTERN_FUNC(sub_823195B0);
PPC_EXTERN_FUNC(sub_823272C8);  // unit_update_held_flags
PPC_EXTERN_FUNC(sub_82331088);
PPC_EXTERN_FUNC(sub_82337350);
PPC_EXTERN_FUNC(sub_82349560);
PPC_EXTERN_FUNC(sub_8234E188);
PPC_EXTERN_FUNC(sub_8234EA98);  // weapon_reset
PPC_EXTERN_FUNC(sub_823503E8);
PPC_EXTERN_FUNC(sub_82355E10);  // unit_request_animation
PPC_EXTERN_FUNC(sub_82357BB0);
PPC_EXTERN_FUNC(sub_82358270);
PPC_EXTERN_FUNC(sub_82363660);  // point_list_nearest_squared
PPC_EXTERN_FUNC(sub_823637D8);  // player_head_positions_get
PPC_EXTERN_FUNC(sub_82373E80);  // vehicle_trick_in_progress
PPC_EXTERN_FUNC(sub_823846F8);
PPC_EXTERN_FUNC(sub_8238A788);  // biped_update_lean
PPC_EXTERN_FUNC(sub_8238A968);  // unit_choose_next_state
PPC_EXTERN_FUNC(sub_823926B0);
PPC_EXTERN_FUNC(sub_823929A8);
PPC_EXTERN_FUNC(sub_8239E7B8);
PPC_EXTERN_FUNC(sub_8239F1C8);
PPC_EXTERN_FUNC(sub_823A9430);  // tag_is_unavailable
PPC_EXTERN_FUNC(sub_823AA190);  // game_mode_objects_attach
PPC_EXTERN_FUNC(sub_823AA5D0);
PPC_EXTERN_FUNC(sub_823ADA60);
PPC_EXTERN_FUNC(sub_823BF000);
PPC_EXTERN_FUNC(sub_823C0648);
PPC_EXTERN_FUNC(sub_82404620);
PPC_EXTERN_FUNC(sub_824050B8);
PPC_EXTERN_FUNC(sub_82421E88);
PPC_EXTERN_FUNC(sub_82422070);
PPC_EXTERN_FUNC(sub_8244D308);
PPC_EXTERN_FUNC(sub_82469228);  // object_is_watched
PPC_EXTERN_FUNC(sub_82469290);
PPC_EXTERN_FUNC(sub_8247ADA8);
PPC_EXTERN_FUNC(sub_82482250);
PPC_EXTERN_FUNC(sub_82482B68);
PPC_EXTERN_FUNC(sub_82483240);  // online_task_construct
PPC_EXTERN_FUNC(sub_82483428);
PPC_EXTERN_FUNC(sub_82484E90);
PPC_EXTERN_FUNC(sub_8248B098);
PPC_EXTERN_FUNC(sub_8248B648);  // widget_find_text_child
PPC_EXTERN_FUNC(sub_8248C258);  // widget_set_shown
PPC_EXTERN_FUNC(sub_82494920);
PPC_EXTERN_FUNC(sub_82505260);  // ranged_record_initialize
PPC_EXTERN_FUNC(sub_825052D0);  // ai_find_nearby_actor
PPC_EXTERN_FUNC(sub_8250C960);  // speech_slot_release
PPC_EXTERN_FUNC(sub_82514898);
PPC_EXTERN_FUNC(sub_82521488);
PPC_EXTERN_FUNC(sub_82522430);
PPC_EXTERN_FUNC(sub_82526B00);  // ai_object_record_from_object
PPC_EXTERN_FUNC(sub_8252A618);
PPC_EXTERN_FUNC(sub_82530CF0);
PPC_EXTERN_FUNC(sub_8254FD10);  // actor_idle_long_enough
PPC_EXTERN_FUNC(sub_825530F0);
PPC_EXTERN_FUNC(sub_82562330);  // actor_recent_value_add
PPC_EXTERN_FUNC(sub_82564E60);
PPC_EXTERN_FUNC(sub_8258E090);
PPC_EXTERN_FUNC(sub_8258E5C0);

namespace
{
    using namespace h3::native::objects::call_helpers;
    namespace game = h3::native::game;
    namespace objects = h3::native::objects;
    namespace ppc = h3::native::cseries::ppc;
    using h3::native::Call;
    using h3::native::GuestFrame;
    using objects::Load16;
    using objects::Load32;
    using objects::Load8;
    using objects::ShiftBit;
    using objects::Single;
    using objects::TlsSlot;
    using objects::TruncateToInt32;

    constexpr uint32_t kScenario = 0x827CFF08;  // where the address of the level's own data is
    constexpr uint32_t kThread = 116;           // the slot with the number of this thread's half of some data

    // Does this console only take part in a multiplayer game, while another one decides what happens?
    bool IsNetworkClient(const PPCContext& ctx) { return Load8(TlsSlot(ctx, kGame) + 20) == 4; }

    // Three numbers multiplied with three others and added up, in the order in which the original does it
    double Dot(uint32_t a, uint32_t b)
    {
        const double z = Single(Real(a + 8) * Real(b + 8));
        return Single(Real(a) * Real(b) + Single(Real(a + 4) * Real(b + 4) + z));
    }

    // Do all that carry an object (a vehicle, what that stands on, ...) let it move freely?
    bool CarriersLetItMove(const PPCContext& ctx, uint32_t data)
    {
        for (uint32_t i = Load32(data + 16); i != kNone;)
        {
            const uint32_t its = Data(ctx, i);
            if ((Load32(its + 4) >> 26 & 1) == 0)
                return false;
            i = Load32(its + 16);
        }
        return true;
    }

    // The last part of every movement of a character: puts what was gathered in the frame together and starts the animation.
    // The frame is the caller's: +16 the wish, +64 the state, +80 and +124 two parts of it
    bool FinishMotion(PPCContext& ctx, uint8_t* base, const GuestFrame& frame, uint32_t unit)
    {
        const uint32_t speed = frame.Address(0), wish = frame.Address(16), state = frame.Address(64);
        Call(ctx, base, sub_820DCD10, frame.Address(80));
        Call(ctx, base, sub_820DCD10, frame.Address(124));
        Store16(frame.Address(168), 0);
        for (uint32_t i = 0; i < 12; i += 4)
            Store32(speed + i, 0);
        Call(ctx, base, sub_820DC840, unit, wish, speed, state);
        return Call(ctx, base, sub_82358270, unit, 0u, kNone, state, 1u, uint32_t(Load8(wish + 8))) != 0;
    }

    // Makes an effect that belongs to a place, with all the parts that its tag lists.
    //   slot and size: its table and how large an entry is; limits: where that table's limits are; places: the table of places;
    //   parts: the table of parts; full: a byte for each type, 0 = no room left; make: makes one part
    template <typename Make>
    uint32_t NewEffect(PPCContext& ctx, uint8_t* base, uint32_t slot, uint32_t size, uint32_t limits, uint32_t places,
                       uint32_t parts, uint32_t full, Make&& make)
    {
        const uint32_t which = ctx.r3.u32, type = which & 0xFF, place = ctx.r4.u32, from = ctx.r5.u32, seed = ctx.r6.u32;
        const uint32_t table = TlsSlot(ctx, slot), limit = Load32(Load32(Load32(0x828C43A8) + 4) + limits) + type * 16;
        if (Load32(table + 60) + 1 > Load32(limit + 12))
        {
            Store8(full + type, 0);
            return kNone;
        }
        const uint32_t made = Call(ctx, base, sub_820AAE70, table), entry = TlsElement(ctx, slot, made, size);
        Store32(entry + 4, kNone);
        Store32(entry + 8, place);
        Store32(entry + 12, kNone);
        // Where it is and which way it points
        Copy(entry + 20, from + 40, 12);
        Copy(entry + 32, from + 4, 12);
        // Its parts become a chain: the effect knows the first one, and each part the next
        const uint32_t tag = TagData(Load32(TlsElement(ctx, places, place, 44) + 16));
        uint32_t last = 0;
        for (int32_t i = 0; i < int32_t(Load32(tag)); ++i)
        {
            const uint32_t part = make(which, made, uint32_t(i), seed);
            if (part == kNone)
                continue;
            Store32(last != 0 ? last + 4 : entry + 12, part);
            last = TlsElement(ctx, parts, part, 52);
        }
        Store8(full + type, 1);
        return made;
    }
}

// Works out who can hear whom: for each of the 16 players that speak, to which of the 16 their voice is sent.
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82421840, voice_choose_listeners, {
    // A player's entry has 36 bytes; its bits: 1 has a place in the game, 2 is at this console, 8 has something to say
    constexpr uint32_t kState = 0x82809E78, kPlayers16 = kState + 192, kIsOn = kState + 953, kVoice = 0x830909F0, kHeard = 836;
    GuestFrame frame(ctx, base, 304);
    const uint32_t list = frame.Address(0);  // {player, how to reach it} for all 16
    uint32_t heard = 0, result = ctx.r3.u32;
    Store32(kVoice + kHeard, 0);
    for (uint32_t speaker = 0; speaker < 16; ++speaker)
    {
        const bool on = Load8(kIsOn) != 0;
        const uint32_t speakerBits = kPlayers16 + speaker * 36;
        const auto Bits = [&](uint32_t at) { return on ? uint32_t(Load8(at)) : 0; };
        // Only those at other consoles who have something to say
        if ((Bits(speakerBits) & 2) != 0 || (Bits(speakerBits) & 8) == 0)
            continue;
        Store32(list, 0);
        Call(ctx, base, sub_8258E5C0, list + 4, 0u, 188u);
        const uint32_t mode = Load32(kState + 16);
        for (uint32_t listener = 0; listener < 16; ++listener)
        {
            const uint32_t bits = kPlayers16 + listener * 36;
            uint32_t way = 0;
            if ((Bits(bits) & 2) != 0)
            {
                // During a game (mode 4) the rules decide who may hear whom, for example only the own team
                bool may = true;
                if (mode == 4)
                    may = (Load8(bits) & 1) != 0 && (Load8(speakerBits) & 1) != 0 &&
                          True(Call(ctx, base, sub_823C0648, listener, speaker));
                way = Call(ctx, base, sub_82421E88, kVoice, listener, speaker, may ? 1u : 0u);
                if (way != 0)
                {
                    heard |= 1u << speaker;
                    Store32(kVoice + kHeard, heard);
                }
            }
            Store32(list + listener * 12 + 4, way);
            Store32(list + listener * 12, listener);
        }
        // Hand over the list: this speaker's voice goes to these
        result = Call(ctx, base, sub_82422070, kVoice, speaker, list, 16u);
        heard = Load32(kVoice + kHeard);
    }
    return result;
})

// An AI character has noticed what happened to another one: it may say something about it, depending on whose friend it was
// and how close.
//   In:  r3 actor; r4 what it knows about whoever did it (prop), or kNone; r5 the other actor
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82514ED8, actor_notice_other, {
    constexpr uint32_t kCloseSquared = 0x82058810;
    const uint32_t handle = ctx.r3.u32, prop = ctx.r4.u32, other = ctx.r5.u32;
    const uint32_t actor = Actor(ctx, handle), its = Actor(ctx, other);
    ppc::FlushModeOff flushModeOff(ctx);
    // Not for an enemy
    uint32_t result = Call(ctx, base, sub_8209C9F8, uint32_t(Short(actor + 32)), uint32_t(Short(its + 32)));
    if (True(result))
        return result;
    if (prop != kNone)
    {
        // Look there for a second
        const double ticks = double(Short(TlsSlot(ctx, kGameTime) + 4));
        const uint32_t time = uint32_t(int32_t(int16_t(TruncateToInt32(Single(ticks + Real(kHalf))))));
        result = Call(ctx, base, sub_825530F0, handle, Load32(TlsElement(ctx, kProps, prop, 60) + 16), 3u, 1u, time, kNone, kNone,
                      kNone);
    }
    // How far apart are the two?
    const double x = Single(Real(actor + 856) - Real(its + 856)), z = Single(Real(actor + 864) - Real(its + 864));
    const double y = Single(Real(actor + 860) - Real(its + 860));
    const bool sameGroup = Load16(its + 4) == Load16(actor + 4);
    if (Single(y * y + Single(x * x + Single(z * z))) < Real(kCloseSquared))
    {
        // Close by. 4: the other one leads it; 5: it is one of the same kind
        uint32_t what = sameGroup ? 5 : 0;
        if (const uint32_t squad = Load32(actor + 48); squad != kNone)
        {
            result = Call(ctx, base, sub_820CB800, uint32_t(int32_t(int16_t(squad))));
            if (result == other)
                what = 4;
        }
        if (what != 0)
            result = Call(ctx, base, sub_820B4F70, handle, what, 1u, 3u);
    }
    // One of the same kind: it says something in any case
    if (Load16(its + 4) == Load16(actor + 4))
        result = Call(ctx, base, sub_820B4F70, handle, 6u, 1u, 3u);
    return result;
})

// Lets an AI character look for a new target, and begin to fight it.
//   In:  r3 actor; r4 the state of its fight {.., +36 bits, .., +44 the phase}
//   Out: r3 (bool) it has one
// (name unconfirmed)
H3_REPLACE_INT(82530F30, actor_find_new_target, {
    constexpr uint32_t kNoTarget = 0x8272D274, kSome = 0x82022850, kMore = 0x820242D4;
    const uint32_t handle = ctx.r3.u32, fight = ctx.r4.u32, actor = Actor(ctx, handle);
    GuestFrame frame(ctx, base, 6176);
    const uint32_t mark = frame.Address(0), memoryAt = frame.Address(4), number = frame.Address(8), details = frame.Address(16);
    const uint32_t choice = frame.Address(160);
    // Room for the search, from the store for such things
    const uint32_t memory = Call(ctx, base, sub_820CC3B8, 0x000281DCu);
    Store32(memoryAt, memory);
    // How to choose: kind 2, and four switches on
    Call(ctx, base, sub_8258E5C0, choice, 0u, 5924u);
    Store16(choice, 2);
    for (const uint32_t at : {2269u, 70u, 21u, 92u})
        Store8(choice + at, 1);
    StoreFloat(choice + 72, Real(kSome));
    StoreFloat(choice + 76, Real(kMore));
    if (const uint32_t target = Load32(actor + 1488); target != Load32(kNoTarget))
    {
        if ((Load16(fight + 36) & 2) != 0)
            Call(ctx, base, sub_82562330, handle, target, 0u);  // forget the old one
        else
        {
            // Any but the old one
            Store8(choice + 1932, 1);
            Store8(choice + 1933, 1);
            Store32(choice + 1934, Load32(actor + 1488));
        }
    }
    // Search. The best one is in `found`, or "no target"
    const uint32_t found = Call(ctx, base, sub_8211AD78, handle, choice, details, number, memory, mark);
    uint32_t result = 1;
    // Another one than before, or none: the fight begins anew
    if (found != Load32(actor + 1488) || found == Load32(kNoTarget))
    {
        Store16(fight + 36, Load16(fight + 36) & ~4u);
        if (Load16(fight + 44) == 2)
            Store16(fight + 44, 1);
        if (found == Load32(kNoTarget))
        {
            Store8(Actor(ctx, handle) + 60, 0);
            result = 0;
        }
        else
            result = Call(ctx, base, sub_82530CF0, handle, found, details, fight, memory, uint32_t(Load8(mark)), Load32(number));
    }
    // Give the room back
    Call(ctx, base, sub_8250C960, memoryAt);
    return result;
})

// The console's window with the list of friends was closed: takes over which friend's game was chosen there.
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82095FC8, friend_choice_take, {
    // {.., +10552 the chosen one, 64 bits, +10560 (byte) it waits, .., +10570 how the window was closed, .., +10580 a list of
    // 196 bytes each, .., +30180 how many, +30184 the game to join}
    constexpr uint32_t kState = 0x82F09D08, kFriends = kState + 10580, kFriend = 196, kThisGame = 0x4D5307E6;
    if (Load8(kState + 10560) == 0)
        return ctx.r3.u32;
    const int32_t closed = Short(kState + 10570);
    if (closed == 5)
    {
        // Nothing was chosen
        Store8(kState + 10560, 0);
        return Call(ctx, base, sub_8239E7B8, 1u, 0u);
    }
    if (closed != 4)
        return ctx.r3.u32;
    GuestFrame frame(ctx, base, 256);
    const uint32_t chosen = frame.Address(16);  // {.., +24 bits, +28 the game's number, 64 bits, +36 which program}
    Call(ctx, base, sub_8258E5C0, chosen, 0u, kFriend);
    // Look for the chosen friend in the list
    bool found = false, joins = false;
    for (uint32_t i = 0; i < Load32(kState + 30180) && !found; ++i)
        if (Load64(kFriends + i * kFriend) == Load64(kState + 10552))
        {
            Call(ctx, base, sub_8258E090, chosen, kFriends + i * kFriend, kFriend);
            found = true;
        }
    Store8(kState + 10560, 0);
    if (found)
    {
        // Online (bit 0), in this game, and not marked as away or busy (the two highest bits)?
        const uint32_t bits = Load32(chosen + 24);
        const uint64_t session = Load64(chosen + 28);
        if ((bits & 1) != 0 && Load32(chosen + 36) == kThisGame && (bits & 0xC0000000) == 0 && session != 0)
        {
            Store64(kState + 30184, session);
            joins = true;
        }
    }
    // Tell the menus how it ended
    const bool can = joins && True(Call(ctx, base, sub_8239F1C8));
    return Call(ctx, base, sub_8239E7B8, 1u, can ? 1u : 0u);
})

// Writes a player's weapon state into a message, with as few bits as possible.
//   In:  r3 the message {.., +48 how many bits it has}; r4 the state {+0, +4 and +8 three numbers or kNone, +12 and +16 from 0 to
//        1, +20 a point, +32 bits}
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(820A2C28, weapon_state_write, {
    constexpr uint32_t kPointLimits = 0x82040934, kPointStep = 0x820334A8, kPointRange = 0x82022BBC;
    const uint32_t message = ctx.r3.u32, state = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    const auto WriteBit = [&](bool bit) { return Call(ctx, base, sub_82221398, message, bit ? 1u : 0u); };
    const auto Write = [&](uint32_t value, uint32_t bits) { return Call(ctx, base, sub_82221480, message, value, bits); };
    // A number from 0 to 1 in four bits
    const auto WriteUnit = [&](double value) {
        ctx.f1.f64 = value;
        ctx.f2.f64 = Real(kZero);
        ctx.f3.f64 = Real(kOne);
        const uint32_t step = Call(ctx, base, sub_820A2B80, ctx.r3.u32, ctx.r4.u32, ctx.r5.u32, 4u, 0u, 0u);
        Write(step, 4);
        Store32(message + 48, Load32(message + 48) + 4);
    };
    // One bit says whether the first half follows at all
    if ((Load32(state + 32) & 2) == 0 && Load32(state + 4) == kNone)
        WriteBit(false);
    else
    {
        WriteBit(true);
        const double zero = Real(kZero), first = Real(state + 12);
        double second = 0;
        ctx.f1.f64 = first > zero ? first : zero;
        // The second one is read before the first is written
        second = Real(state + 16) > zero ? Real(state + 16) : zero;
        WriteUnit(ctx.f1.f64);
        WriteUnit(second);
        Write(Load32(state + 32), 3);
        if ((Load32(state + 32) & 4) != 0)
        {
            ctx.f1.f64 = Real(kPointStep);
            ctx.f2.f64 = Real(kPointRange);
            Call(ctx, base, sub_82220790, message, kPointLimits, state + 20, ctx.r6.u32, ctx.r7.u32, 8u);
        }
        Write(Load32(state + 4), 32);
        if (Load32(state + 4) != kNone)
        {
            WriteBit(Load32(state + 8) != kNone);
            if (Load32(state + 8) != kNone)
                Write(Load32(state + 8), 5);
        }
    }
    // At last the first number, if there is one
    const uint32_t result = WriteBit(Load32(state) != kNone);
    return Load32(state) != kNone ? Write(Load32(state) & 0xFFFF, 4) : result;
})

// An AI character sees something that it was waiting for: it says so once, if that is close enough.
//   In:  r3 actor; r4 what it knows about it (prop)
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(820AF858, actor_comment_on_target, {
    constexpr uint32_t kFar = 0x820242D4, kMiddle = 0x82022850, kForPlayer = 0x82022BBC, kSay = 93;
    const uint32_t handle = ctx.r3.u32;
    // It has no body, so it can't speak
    if (Load32(Actor(ctx, handle) + 20) == kNone)
        return handle;
    const uint32_t prop = TlsElement(ctx, kProps, ctx.r4.u32, 60), target = TlsElement(ctx, kTargets, Load32(prop + 12), 196);
    const uint32_t result = Call(ctx, base, sub_820AF9F0, prop);
    // Bit 0x40: has not said it yet
    if (Load8(result + 100) != 0 || Load8(target + 44) == 0 || (Load16(target + 48) & 0x40) == 0)
        return result;
    uint32_t tracking = 0;
    if (const uint32_t handleOfIt = Load32(prop + 20); handleOfIt != kNone)
        if (const uint32_t entry = TlsElement(ctx, kTrackings, handleOfIt, 256); entry != 0)
            tracking = entry + 116;
    // How close must it be? A player is worth a comment from farther away
    const bool isPlayer = Load8(target + 43) != 0;
    const double most = Real(isPlayer ? kForPlayer : (tracking != 0 && Byte(tracking + 52) <= 2 ? kMiddle : kFar));
    if (!(Real(prop + 52) < most) && !(isPlayer && Load8(prop + 6) == 3))
        return result;
    const uint32_t said = Call(ctx, base, sub_82564E60, handle, kSay, Load32(target + 8), 0u);
    Store16(target + 48, Load16(target + 48) & ~0x40u);
    return said;
})

// Adds an object's drawing to the lists of what must be drawn, part after part, until there is no more of it or no more room.
//   In:  r3 which object of the renderer; r4 how many parts; r5 and r6 how to draw it; r7 for the called functions
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(821639E0, draw_list_add_object_parts, {
    constexpr uint32_t kObjects = 0x82764560, kDrawLists = 740, kBusy = 0x3C008, kNumber = 0x3C004, kCount = 16384;
    uint32_t which = ctx.r3.u32, left = ctx.r4.u32;
    const uint32_t how = ctx.r5.u32, extra = ctx.r7.u32, first = kObjects + which * 88;
    // Something that is fixed to the level (state 4) gets a bit of its own
    const uint32_t state = Load8(Data(ctx, Load32(first + 76)) + 155);
    const uint32_t bits = state == 4 ? ctx.r6.u32 | 64 : ctx.r6.u32 & ~64u;
    uint32_t result = which;
    if (int32_t(left) <= 0)
        return result;
    GuestFrame frame(ctx, base, 128);
    const uint32_t whichAt = frame.Address(0), leftAt = frame.Address(4), moreAt = frame.Address(8);
    const uint32_t lists = TlsSlot(ctx, kDrawLists);
    while (int32_t(left) > 0)
    {
        Store32(whichAt, which);
        Store32(leftAt, left);
        Store32(moreAt, 0);
        // Mark the lists as in use while they are changed
        const uint32_t model = Load32(kObjects + 72 + which * 88) + 16;
        Store8(lists + kBusy, 1);
        // A new entry of 16 bytes {number, bit 0, +4 how, +8 the model, +12}
        uint32_t entry = kNone;
        if (const uint32_t count = Load32(lists + kCount); int32_t(count) < 1024)
        {
            const uint32_t place = lists + count * 16;
            Store16(place, Load32(lists + kNumber));
            Store32(place + 8, 0);
            Store32(place + 12, 0);
            Store32(place, Load32(place) & 0xFFFF0001);
            entry = Load32(lists + kCount);
            Store32(lists + kCount, entry + 1);
        }
        // No room for more: leave it out
        if (entry == kNone)
        {
            Store8(lists + kBusy, 0);
            return result;
        }
        // Fill it in. A mirrored object has its corners the other way round, which the graphics chip has to know
        const uint32_t place = lists + entry * 16;
        Store32(place + 8, model);
        Store32(place + 4, how);
        const uint32_t mirrored = Call(ctx, base, sub_82469228, Load32(first + 76));
        Store32(place, (Load32(place) & ~1u) | (mirrored & 1));
        // This moves on to the next part, and counts down what is left
        result = Call(ctx, base, sub_82163B78, whichAt, leftAt, bits, place, 0u, extra, moreAt);
        Store8(lists + kBusy, 0);
        // Not all fitted in there: collect it again from the start, in the other way
        if (Load32(moreAt) != 0)
        {
            Store32(whichAt, which);
            Store32(leftAt, left);
            result = Call(ctx, base, sub_82469290, whichAt, leftAt, bits, model, how, 0u, 0u, extra);
        }
        which = Load32(whichAt);
        left = Load32(leftAt);
    }
    return result;
})

// Sets a picture that shaders read (a texture) to one of the plain ones that the game always has, such as all black.
//   In:  r3 the chip's state, or 0 for the usual one; r4 for the called function; r5 which picture; r6 which of the chip's places
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8217A4D8, texture_set_plain, {
    constexpr uint32_t kAddressing = 0x8273A1C8, kFilters = 0x827C6178, kGlobals = 0x827CF604;
    const uint32_t device = ctx.r3.u32, extra = ctx.r4.u32, picture = ctx.r5.u32, place = ctx.r6.u32;
    bool setFilter = true;
    if (device != 0)
    {
        // What a shader gets beside the picture's edge, in all three directions: the same setting. Each change is marked with a
        // bit, so that it is sent to the chip later
        const uint32_t settings = device + (place + 48) * 24, by = (place + 32) & 0x7F;
        const uint64_t changed = by > 63 ? 0 : uint64_t(1) << 63 >> by;
        for (uint32_t shift = 10; shift <= 16; shift += 3)
        {
            const uint32_t mask = 7u << shift;
            Store32(settings, (Load32(settings) & ~mask) | (Load32(kAddressing + 4) << shift & mask));
            Store64(device + 24, Load64(device + 24) | changed);
        }
    }
    else
    {
        Call(ctx, base, sub_82167BE0, place, 1u, 1u, 1u);
        // The filter is only sent if it isn't set yet
        setFilter = Load32(kFilters + place * 4) != 2;
        if (setFilter && place < 26)
            Store32(kFilters + place * 4, 2);
    }
    if (setFilter)
        Call(ctx, base, sub_82195E88, device != 0 ? device : Load32(kDevice), place, 2u, 2u);
    // Find the plain picture among the game's own ones
    const uint32_t globals = Load32(Load32(kGlobals) + 1272);
    const uint32_t pictures = Load32((globals != kNone ? TagData(globals) : 0) + 16);
    const uint32_t tag = Load32(pictures + (picture == 24 ? 12 : (picture == 25 ? 44 : 28)));
    if (device != 0)
        return Call(ctx, base, sub_82173228, device, extra, place, tag, 0u);
    return Call(ctx, base, sub_8216FF90, place, tag, 0u);
})

// A new crate, or any other thing that can be pushed around: does it need an update each tick, and when does it come back?
//   In:  r3 object; r4 what it is made from {its tag, ..}
//   Out: r3 (bool) it has regions that can break
// (named after its place in the game's table of what objects consist of; see types/object_parts.md)
H3_REPLACE_INT(8235D258, crate_new, {
    constexpr uint32_t kObjectPlacement = 164;
    const uint32_t object = ctx.r3.u32, tag = Load32(ctx.r4.u32), data = Data(ctx, object);
    GuestFrame frame(ctx, base, 160);
    Store32(data + 352, 0);
    Store32(data + 356, kNone);
    if (tag != kNone)
    {
        const uint32_t settings = TagData(tag);
        if ((Load16(settings + 248) & 1) != 0)
            Store32(data + 352, 2);
        if ((Load16(settings + 248) & 2) != 0)
        {
            const uint32_t placement = TlsSlot(ctx, kObjectPlacement);
            Store8(placement, 1);
            Store32(placement + 4, 0);
            Call(ctx, base, sub_8244D308, object, 0u);
            Store32(placement + 16, 4);
        }
        // Does the physics move any part of its model by itself? If not, it needs no update
        const uint32_t model = Load32(settings + 64), physics = model != kNone ? Load32(TagData(model) + 60) : kNone;
        if (physics != kNone)
        {
            const uint32_t bodies = TagData(physics);
            bool moves = false;
            for (int32_t i = 0; i < int32_t(Load32(bodies + 88)); ++i)
                if (const int32_t kind = Short(Load32(bodies + 92) + uint32_t(i) * 176 + 30); kind != 1 && kind != 2)
                    moves = true;
            if (!moves)
                Store32(data + 352, Load32(data + 352) | 2);
        }
        // Seconds to ticks
        if (const int32_t seconds = int32_t(Load32(settings + 264)); seconds > 0)
            Store32(data + 356, uint32_t(Short(TlsSlot(ctx, kGameTime) + 4) * seconds));
    }
    // Can any region of its model break?
    const uint32_t found = frame.Address(0);
    if (!True(Call(ctx, base, sub_822DE920, found, object)))
        return 0;
    return int32_t(Load32(Load32(found + 72) + 88)) > 0 ? 1 : 0;
})

// Steers a Banshee (a vehicle of the kind "alien fighter"), also during its tricks: a roll to the side, for example.
//   In:  r3 its state {.., +8, +12, +16 numbers, .., +24 (byte) does a trick: 1 or 2 for the direction}; r4 vehicle
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(823729E8, alien_fighter_update_steering, {
    constexpr uint32_t kTrickRight = 0x8203AAD8, kTrickLeft = 0x8203AB0C;
    const uint32_t movement = ctx.r3.u32, vehicle = ctx.r4.u32, data = Data(ctx, vehicle);
    const uint32_t settings = Load32(TagData(Load32(data)) + 836);
    GuestFrame frame(ctx, base, 64);
    ppc::FlushModeOff flushModeOff(ctx);
    const uint32_t controlled = Call(ctx, base, sub_82373E80, movement, vehicle, movement, settings, data);
    const double zero = Real(kZero);
    // Somebody drives it
    if (Real(data + 684) != zero)
    {
        // Its speed forward, at least as much as its kind always has
        const double speed = Real(data + 496), least = Real(settings + 92);
        if (!(speed < zero) && !(speed > least))
            StoreFloat(data + 496, least);
        if (True(Call(ctx, base, sub_820F0D58, vehicle, controlled)) && True(controlled))
        {
            // A trick: full speed ahead, and turn all the way to one side
            const int32_t trick = Byte(movement + 24);
            if (trick == 1 || trick == 2)
            {
                Copy(data + 496, trick == 1 ? kTrickRight : kTrickLeft, 12);
                double turn = Real(settings + (trick == 1 ? 36 : 40));
                if (turn < zero)
                    turn = -turn;
                StoreFloat(movement + 16, trick == 1 ? turn : -turn);
            }
        }
    }
    // Now move it by what is wanted
    ctx.f1.f64 = Real(data + 496);
    ctx.f2.f64 = Real(data + 500);
    Store32(frame.Address(44), movement + 16);
    Store32(frame.Address(36), movement + 8);
    Store32(frame.Address(28), movement + 12);
    Store32(frame.Address(4), settings + 36);
    Store8(frame.Address(23), 0);
    Store8(frame.Address(15), 0);
    return Call(ctx, base, sub_820F0E68, vehicle, data + 96, data + 108, settings, data, settings, settings + 8, settings + 20);
})

// Lets a vehicle open: a Phantom its doors, for example.
//   In:  r3 the vehicle; r4 how {.., +1 (byte), +8 action, +12 (byte) at once, +13 (byte) others may follow immediately}
//   Out: r3 0 it can't, 1 it is open, 2 it is opening
// (the game's own name for it, except for the last word; see types/motor_names.h)
H3_REPLACE_INT(8238F058, motor_task_vehicle_open_begin, {
    constexpr uint32_t kOpening = 96;  // the name of the animation for it
    const uint32_t unit = ctx.r3.u32, how = ctx.r4.u32, data = Data(ctx, unit), phaseAt = data + uint32_t(Short(data + 358)) + 8;
    if (Load16(phaseAt) == 3)
        return 1;  // is open already
    // Begin the animation for opening. Without one it can't
    if (!True(Call(ctx, base, sub_82357BB0, unit, motor_tasks::kVehicleOpen, Load32(how + 8), kOpening, uint32_t(Load8(how + 1)))))
        return 0;
    if (Load8(how + 12) == 1)
    {
        // At once: end the animation, for it and for everything that it carries
        const auto End = [&](uint32_t object) {
            const uint32_t its = Data(ctx, object);
            if (Load16(its + 336) == 0xFFFF)
                return;
            const uint32_t animation = its + uint32_t(Short(its + 336));
            if (Load32(animation + 144) == kOpening)
                Call(ctx, base, sub_8228F1A8, animation);
        };
        if (unit != kNone)
            End(unit);
        for (uint32_t i = Load32(data + 12); i != kNone; i = Load32(Data(ctx, i) + 8))
            End(i);
        Store16(phaseAt, 3);
        return 1;
    }
    // 2 it is opening, 3 it is open
    const uint32_t animation = data + uint32_t(Short(data + 336));
    if (Load8(how + 13) == 1)
    {
        Store16(phaseAt, 3);
        Call(ctx, base, sub_820ED108, animation, 1u);
    }
    else
    {
        Call(ctx, base, sub_820ED108, animation, 0u);
        Store16(phaseAt, 2);
    }
    return 2;
})

// Is the place still good that an AI character stands at or goes to? Looks once a tick and remembers the answer.
//   In:  r3 which place {.., +2 its kind, +4 the object that it is about, .., +12 a point, +28 and +40 two directions, .., +56
//        (byte) the answer, .., +60 when it was found}
//   Out: r3 (bool)
// (name unconfirmed)
H3_REPLACE_INT(8255A020, place_is_still_good, {
    constexpr uint32_t kPlaces = 408, kSameForward = 0x820265BC, kSameUp = 0x82028BEC, kNear = 0x82000CF8, kFar = 0x82058814;
    const uint32_t place = TlsElement(ctx, kPlaces, ctx.r3.u32, 1412);
    // Looked at in this tick already
    if (int32_t(Load32(TlsSlot(ctx, kGameTime) + 12)) <= int32_t(Load32(place + 60)))
        return Load8(place + 56);
    GuestFrame frame(ctx, base, 96);
    ppc::FlushModeOff flushModeOff(ctx);
    const uint32_t ground = frame.Address(0), forward = frame.Address(8), up = frame.Address(32), object = Load32(place + 4);
    Store8(place + 56, 0);
    const auto IsGood = [&] {
        if (object == kNone)
            return false;
        Call(ctx, base, sub_820A1B48, object, up, forward);
        // A place on an object (kind 1): has that turned too far since then?
        const bool onObject = Short(place + 2) == 1;
        if (onObject && (Dot(place + 28, forward) < Real(kSameForward) || Dot(place + 40, up) < Real(kSameUp)))
            return false;
        // Or has it moved too far?
        const double most = Real(onObject ? kNear : kFar);
        Call(ctx, base, sub_820B19D8, object, ground, up);
        if (!True(Call(ctx, base, sub_820B36B8, ground)))
            return false;
        Call(ctx, base, sub_820CD828, up, place + 12);
        return !(ctx.f1.f64 > most);
    };
    const bool good = IsGood();
    if (good)
        Store8(place + 56, 1);
    Store32(place + 60, Load32(TlsSlot(ctx, kGameTime) + 12));
    return good ? 1 : 0;
})

// Makes a new effect of the first kind at a place, with all its parts.
//   In:  r3 type; r4 the place; r5 where it is and points; r6 where its random numbers begin
//   Out: r3 the effect, or kNone
// (name unconfirmed)
H3_REPLACE_INT(82146298, place_effect_new, {
    return NewEffect(ctx, base, 500, 44, 372, 400, 532, 0x8319A44C, [&](uint32_t which, uint32_t made, uint32_t i, uint32_t seed) {
        return Call(ctx, base, sub_82146438, which, made, i, seed);
    });
})

// Makes a new effect of the second kind at a place, with all its parts.
//   In:  r3 type; r4 the place; r5 where it is and points; r6 where its random numbers begin
//   Out: r3 the effect, or kNone
// (name unconfirmed)
H3_REPLACE_INT(822B7010, place_effect_new2, {
    return NewEffect(ctx, base, 504, 48, 132, 404, 536, 0x8319A458, [&](uint32_t which, uint32_t made, uint32_t i, uint32_t seed) {
        return Call(ctx, base, sub_822B7290, which, made, i, seed);
    });
})

// Collects a color or so of each of the level's skies or light groups that are in use, for one of the renderer's passes.
//   In:  r3 which pass
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8219A168, pass_collect_level_numbers, {
    // For each pass 256 bytes: 16 words, then 16 times three
    constexpr uint32_t kPasses = 0x827CF608, kInUse = 0x828A1ECC, kChanging = 0x8274B8A0, kTags = 0x827CFF0C;
    const uint32_t numbers = kPasses + ctx.r3.u32 * 256;
    Call(ctx, base, sub_8258E5C0, numbers, 0u, 256u);
    const uint32_t scenario = Load32(kScenario), inUse = Load32(kInUse), changing = Load32(kChanging), tags = Load32(kTags);
    for (uint32_t i = 0; i < 16; ++i)
    {
        // This piece of the level isn't loaded
        if ((inUse >> i & 1) == 0)
            continue;
        const uint32_t tag = TagData(Load32(Load32(scenario + 24) + i * 108 + 12));
        // Numbers that change while the game runs are kept somewhere else, twice: one for each thread
        const auto Values = [&]() -> uint32_t {
            if (Load32(tag + 900) == 0)
                return Load32(tag + 884);
            const uint32_t store = changing + 0x2AD00 != 0 ? changing + 0x2AD00 + 800 : 0;
            const uint32_t half = Load32(Load32(store + 84) + TlsSlot(ctx, kThread) * 4);
            return Load32(Load32(half + 12) + (Load32(tag + 892) & 0xFFFF) * 4);
        };
        Store32(numbers + i * 4, Load32(Values() + 4));
        Copy(numbers + 64 + i * 12, Values() + 12, 12);
    }
    return tags;
})

// Makes an object that the level's maker placed.
//   In:  r3 and r4 which kind and which one; r5 its placement {tag, +2 its name, ..}; r6 for the called function; r7 the tag to use
//        instead, or kNone; r8 (bool) only if the rules of the match allow it; r9 and r10 for the called function
//   Out: r3 the object, or kNone
// (name unconfirmed)
H3_REPLACE_INT(8231FDA0, placed_object_make, {
    constexpr uint32_t kNamedObjects = 560;
    const uint32_t kind = ctx.r3.u32, which = ctx.r4.u32, placement = ctx.r5.u32, tags = ctx.r6.u32, instead = ctx.r7.u32;
    const uint32_t checked = ctx.r8.u32, a = ctx.r9.u32, b = ctx.r10.u32;
    // The place has no kind of object
    if (Load16(placement) == 0xFFFF)
        return kNone;
    // An object with a name only exists once
    if (const int32_t name = Short(placement + 2);
        name >= 0 && name < 2048 && Load32(TlsSlot(ctx, kNamedObjects) + uint32_t(name) * 4) != kNone)
        return kNone;
    // Describe it, then make it
    GuestFrame frame(ctx, base, 448);
    const uint32_t description = frame.Address(0);
    Store16(description + 340, 0);
    Store8(description + 347, 0);
    if (!True(Call(ctx, base, sub_82331088, kind, uint32_t(int32_t(int16_t(which))), placement, tags, a, b, description)))
        return kNone;
    if (True(checked) && !True(Call(ctx, base, sub_823A9430, description)))
        return kNone;
    // Another kind of object than the level's maker chose, such as another weapon
    if (instead != kNone)
        Store32(description, instead);
    const uint32_t made = Call(ctx, base, sub_823195B0, description);
    if (made == kNone)
        return kNone;
    Call(ctx, base, sub_82349560, made, placement);
    // Now the name is taken
    if (const uint32_t name = Load16(placement + 2); name != 0xFFFF)
    {
        const uint32_t at = TlsSlot(ctx, kNamedObjects) + uint32_t(int32_t(int16_t(name))) * 4;
        if (Load32(at) == kNone)
        {
            Store32(at, made);
            Store16(Data(ctx, made) + 156, name);
        }
    }
    // In a match on several consoles, the others must hear of it
    if (!IsNetworkClient(ctx) && Load32(TlsSlot(ctx, kGame) + 16) == 2 && True(Call(ctx, base, sub_820F5268)))
        Call(ctx, base, sub_821CE478, made, kNone, 1u);
    // And these always get to know it
    Call(ctx, base, sub_822735E8, made);
    Call(ctx, base, sub_823AA190, made);
    return made;
})

// On a console that only takes part in a network game: brings together who should control a character, as the host says, and who does. That is a player or
// an AI character.
//   In:  r3 the character {.., +368 its AI character, .., +380 its player, .., +804 and +808 the same as it should be}
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8232D940, unit_update_controller, {
    constexpr uint32_t kSimulation = 0x82808574;
    const uint32_t unit = ctx.r3.u32;
    uint32_t result = unit;
    // Only when another console decides
    if (!IsNetworkClient(ctx))
        return result;
    const uint32_t data = Data(ctx, unit);
    // The player
    if (const uint32_t now = Load32(data + 380); now != Load32(data + 804))
    {
        if (now != kNone)
            result = Call(ctx, base, sub_821D9C98, now);  // the old player lets go
        if (const uint32_t wanted = Load32(data + 804); wanted != kNone)
        {
            const uint32_t players = TlsSlot(ctx, kPlayers);
            result = Call(ctx, base, sub_820AC7C0, players, wanted);
            // The player must be there, and must not have another body
            if (const uint32_t player = Element(players, wanted, 880);
                result != 0 && (Load32(player + 4) & 2) == 0 && Load32(player + 40) == kNone)
            {
                if (Load32(Data(ctx, unit) + 368) != kNone)
                    Call(ctx, base, sub_823AA5D0, unit);  // no AI any more
                Call(ctx, base, sub_821D91D0, wanted, unit);
                result = Call(ctx, base, sub_820A79F8, wanted, 0u, 0u);
            }
        }
    }
    // The AI character
    if (const uint32_t now = Load32(data + 368); now != Load32(data + 808))
    {
        if (now != kNone)
            result = Call(ctx, base, sub_823AA5D0, unit);
        const uint32_t wanted = Load32(data + 808);
        if (wanted == kNone)
            return result;
        const uint32_t its = Data(ctx, unit);
        if (Load32(its + 380) != kNone)
            return result;
        const uint32_t simulation = Load32(kSimulation);
        if (Load32(simulation + wanted * 144 + 2708) != kNone)
            return simulation;
        const uint32_t actor = Call(ctx, base, sub_823BF000, simulation, wanted, unit);
        Store32(its + 368, actor);
        result = Call(ctx, base, sub_823272C8, unit, 1u);
    }
    return result;
})

// Moves the eyes of somebody who leans to the side, and tilts them.
//   In:  r3 the character {.., +1172 how far it leans, from -1 to 1}; r4 where the eyes are; r5 and r6 two of their directions
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8209AFA8, eyes_lean, {
    constexpr uint32_t kTiltMost = 0x8279DBB8, kSideMost = 0x8279DBB4, kTiltBack = 0x82000988, kNeck = 0x8273D02C;
    const uint32_t eyes = ctx.r4.u32, a = ctx.r5.u32, b = ctx.r6.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    const double lean = Real(Data(ctx, ctx.r3.u32) + 1172), zero = Real(kZero);
    const double side = lean == zero ? 0.0 : (lean < zero ? -1.0 : 1.0);
    // It begins and ends softly
    ctx.f1.f64 = std::fabs(lean);
    Call(ctx, base, sub_8209B150, 1u);
    const double much = Single(ctx.f1.f64 * side);
    const double tilt = Single(Real(kTiltMost) * much), aside = Single(Real(kSideMost) * much);
    const double back = Single(aside * Real(kTiltBack));
    // Turns two directions around the third one
    const auto Turn = [&](uint32_t one, uint32_t other, double angle) {
        ctx.f1.f64 = angle;
        Call(ctx, base, sub_82081428);
        const double cosine = Single(ctx.f1.f64);
        ctx.f1.f64 = angle;
        Call(ctx, base, sub_82081358);
        ctx.f1.f64 = Single(ctx.f1.f64);
        ctx.f2.f64 = cosine;
        return Call(ctx, base, sub_8209B278, one, other);
    };
    Turn(a, b, tilt);
    // Move the eyes as if the head turned around a point below them: go down to the neck, turn, and go up again
    double neck[3];
    for (uint32_t i = 0; i < 3; ++i)
        neck[i] = Single(-(Real(b + i * 4) * Real(kNeck) - Real(eyes + i * 4)));
    Turn(b, a, aside);
    for (uint32_t i = 0; i < 3; ++i)
        StoreFloat(eyes + i * 4, Single(Real(b + i * 4) * Real(kNeck) + neck[i]));
    // The head itself stays more upright
    return Turn(b, a, back);
})

// Prepares a request to read a piece of a file, so that the piece can't be removed while it is read.
//   In:  r3 which {bits, +4 up to eight pieces, .., +20 where to begin}; r4 the request to fill in
//   Out: r3 = 1
// (name unconfirmed)
H3_REPLACE_INT(8213E3B0, file_piece_request, {
    constexpr uint32_t kPiecesAt = 0x827E3634, kMemoryAt = 0x827E3638, kCacheAt = 0x827E363C, kFreeList = 0x827613C8;
    const uint32_t which = ctx.r3.u32, out = ctx.r4.u32;
    // Three bits, from 3 on, say which piece, from -4 to 3
    const int32_t index = int32_t(uint32_t(Load16(which)) << 26) >> 29;
    const uint32_t piece = Load32(which + uint32_t(index + 1) * 4);  // {.., +4 size and bits, +8 handle, +12 from, +16 to}
    // One more uses it
    const uint32_t users = Element(Load32(kPiecesAt), Load32(piece + 8), 40) + 3;
    if (Load8(users) < 255)
        Store8(users, Load8(users) + 1);
    // Where in the memory does it go?
    const uint32_t handle = Load32(piece + 8), cache = Load32(kCacheAt), memory = Load32(kMemoryAt);
    const uint32_t blocks = Load32(cache + 112), shift = Load32(cache + 60) & 63, size = Load32(piece + 4) & 0x03FFFFFF;
    const uint32_t block = Load32(Element(blocks, handle, 24) + 8), to = (shift > 31 ? 0 : block << shift) + memory;
    // A small record that is told when the reading is done
    const uint32_t record = Call(ctx, base, __imp__InterlockedPopEntrySList, kFreeList);
    std::atomic_thread_fence(std::memory_order_seq_cst);
    if (record != 0)
        Store32(record + 16, piece);
    // The highest bit: it is only a part, or is read in several steps
    const uint32_t bits = Load32(piece + 4);
    if ((bits >> 31) == 0)
    {
        // All of it, in one go
        Store32(out, 0);
        Store32(out + 4, to);
        Store32(out + 88, record);
        Store32(out + 8, size);
        Store32(out + 12, 0);
        return 1;
    }
    const uint32_t from = (bits >> 29 & 1) != 0 ? Load32(piece + 12) : 0, until = (bits >> 30 & 1) != 0 ? Load32(piece + 16) : 0;
    const uint32_t length = Load32(piece + 16) - Load32(piece + 12);
    Store32(out + 4, to);
    Store32(out + 32, record);
    Store32(out, 1);
    Store32(out + 8, size);
    Store32(out + 12, 0);
    // Begin where it was left, but not behind the last 128 bytes; always at a multiple of 128
    const int32_t wanted = int32_t(Load32(which + 20));
    uint32_t begin = wanted > 0 ? uint32_t(wanted) : 0;
    if (begin >= length - 128)
        begin = length - 128;
    Store32(out + 28, until);
    Store32(out + 24, (begin & 0xFFFFFF80) + from);
    return 1;
})

// Starts a new view of something that is drawn with several matrices (an object with its nodes), and chooses how it is lit.
//   In:  r3 where the address of the view is; r4 bits; r5 a tag; r6 the lights; r7 how many lights; r8 two bytes; f1 a distance;
//        r10 a point; the ninth and tenth value on the stack are kept
//   Out: r3 how it is lit: 0 to 2
// (name unconfirmed)
H3_REPLACE_INT(82154960, view_begin_object, {
    constexpr uint32_t kPart = 0x2FC40, kCurrent = 0x82745D38, kFar = 0x820242D4;
    const uint32_t viewAt = ctx.r3.u32, bits = ctx.r4.u32, tag = ctx.r5.u32, lights = ctx.r6.u32, count = ctx.r7.u32;
    const uint32_t bytes = ctx.r8.u32, point = ctx.r10.u32, first = Load32(ctx.r1.u32 + 92), second = Load32(ctx.r1.u32 + 100);
    const double distance = ctx.f1.f64;
    Store16(ctx.r1.u32 + 62, bytes);  // the caller's place for this value
    GuestFrame frame(ctx, base, 96);
    ppc::FlushModeOff flushModeOff(ctx);
    // {two bytes, +4, +8, +12 bits, +16 how many lights, +20 the point, +32 the distance, +36 the tag, +40 how it is lit, +44}
    const auto Part = [&] { return Load32(viewAt) + kPart; };
    // Fill in everything that the drawing needs later
    Store16(Part(), bytes);
    Store32(Part() + 36, tag);
    Store32(Part() + 4, first);
    Store32(Part() + 8, second);
    Store32(Part() + 12, bits);
    Store16(Part() + 16, count);
    Copy(Part() + 20, point, 12);
    StoreFloat(Part() + 32, distance);
    Store32(Part() + 44, Load32(kCurrent));
    // Copy the lights, 560 bytes each
    if (const uint32_t its = Load32(viewAt) + 16; lights != its)
        Call(ctx, base, sub_8258E090, its, lights, count * 560);
    Store16(Load32(viewAt), count);
    if ((bytes >> 8 & 0xFF) == 0xFF)
    {
        // Not said which part of the level it is in: look that up
        const uint32_t place = frame.Address(0);
        Call(ctx, base, sub_820BAB88, place, point);
        Store16(Part(), Load16(place));
    }
    // How is it lit? 1 is the usual way
    uint32_t how = 1;
    if (Load32(Part() + 36) == 0 && (Load32(Part() + 12) & 0x40) != 0)
        how = 2;
    else if (count != 0 && (!(distance < Real(kFar)) || (Load32(Part() + 12) & 0x80) != 0))
        how = 0;
    Store32(Part() + 40, how);
    return how;
})

// Tells the graphics chip which parts of the picture to draw now, when it is drawn in several pieces; and whether it is known
// which ones can be skipped.
//   In:  r3 the chip's state
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8218F778, device_update_pieces, {
    const uint32_t device = ctx.r3.u32;
    return SendPieces(ctx, base, device, (Load8(device + 12179) - 1) & 0xFF);
})

// Lets a character that stood still for a while move a little (look around, shift its weight).
//   In:  r3 the character
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82384780, unit_update_idle, {
    constexpr uint32_t kIdleTime = 0x82022DBC, kByteToUnit = 0x82000D68;
    const uint32_t unit = ctx.r3.u32, data = Data(ctx, unit), idle = data + uint32_t(Short(data + 358));
    ppc::FlushModeOff flushModeOff(ctx);
    // {.., +10 (byte) 0 stands still, 1 just stopped, .., +38 (byte) for how many ticks}
    bool longEnough = false, ended = false;
    uint32_t result = unit;
    // Count for how long it has stood still
    if (Load8(idle + 10) == 1)
        Store8(idle + 38, 1);
    else if (Load8(idle + 10) == 0 && Byte(idle + 38) > 0)
    {
        const int32_t ticks = int8_t(Byte(idle + 38) + 1);
        Store8(idle + 38, uint32_t(ticks));
        if (Single(Real(TlsSlot(ctx, kGameTime) + 8) * double(ticks)) > Real(kIdleTime))
        {
            longEnough = true;
            Store8(idle + 38, 0);
        }
    }
    else if (Load8(idle + 10) != 0)
        Store8(idle + 38, 0);  // it does something else
    if (!longEnough)
    {
        // Or did one of these little movements (15 and 16) just end?
        const uint32_t animation = data + uint32_t(Short(data + 336)), which = Load32(animation + 144);
        result = animation;
        if (which == 15 || which == 16)
        {
            result = Call(ctx, base, sub_82102AC0, animation);
            ended = ctx.f1.f64 == Real(kZero);
        }
        if (!ended)
            return result;
    }
    // How strong the movement is
    ctx.f1.f64 = longEnough ? ClampToUnit(Single(double(Byte(data + 1171)) * Real(kByteToUnit))) : Real(kOne);
    result = Call(ctx, base, sub_82122330, unit, 3u, 2u);
    Store8(data + 1171, 0);
    return result;
})

// Each tick while something from outside decides how a character holds its body: moves it.
//   In:  r3 the character
//   Out: r3 (bool) it still moves
// (name unconfirmed)
H3_REPLACE_INT(8238EB08, motor_external_move, {
    const uint32_t unit = ctx.r3.u32;
    GuestFrame frame(ctx, base, 592);
    const uint32_t wish = frame.Address(16), state = frame.Address(64), physics = frame.Address(176);
    Call(ctx, base, sub_820DC250, wish);
    const uint32_t data = Data(ctx, unit);
    bool moves = false;
    if (Load32(data + 160) != kNone && CarriersLetItMove(ctx, data))
    {
        ctx.f1.f64 = Real(kZero);
        Store16(state + 192, 0xFFFF);
        Store16(state + 194, 0xFFFF);
        // Where do the physics want it to be?
        if (True(Call(ctx, base, sub_820E6C18, unit, physics, state, 0u, 0u, ctx.r8.u32, 0u, 0u)))
        {
            const uint32_t part = data + uint32_t(Short(data + 358));
            Store8(wish + 8, 0);
            Store32(wish + 4, 12);
            Store32(wish, 226);
            if ((Load32(state) & 4) != 0)
            {
                // It touches the ground. An AI character may then stand up again, if it wants to
                const uint32_t actor = Load32(data + 364);
                if (actor == kNone || True(Call(ctx, base, sub_8254FD10, actor)))
                    Store8(part + 8, 1);
            }
            Call(ctx, base, sub_820E8C70, unit, physics, state, wish + 9);
            moves = true;
        }
    }
    // Let the animation go on, or begin the wished one
    const bool animated = FinishMotion(ctx, base, frame, unit);
    return animated || moves ? 1 : 0;
})

// Each tick while a character flies (a drone): moves it, and lets its animation go on.
//   In:  r3 the character
//   Out: r3 (bool, but also other bits) it moves
// (name unconfirmed)
H3_REPLACE_INT(8238AA60, motor_flying_move, {
    const uint32_t unit = ctx.r3.u32;
    GuestFrame frame(ctx, base, 592);
    const uint32_t wish = frame.Address(16), state = frame.Address(64), physics = frame.Address(176);
    Call(ctx, base, sub_820DC250, wish);
    const uint32_t data = Data(ctx, unit);
    const uint32_t animation = data + uint32_t(Short(data + 336)), part = data + uint32_t(Short(data + 358));
    uint32_t moves = 0;
    if (Load32(data + 160) != kNone && CarriersLetItMove(ctx, data))
    {
        Store16(state + 192, 0xFFFF);
        Store16(state + 194, 0xFFFF);
        // How does it walk at the moment, and what does whoever controls it want?
        Store8(part + 10, Call(ctx, base, sub_823846F8, animation, Load32(animation + 144)));
        moves = (Call(ctx, base, sub_8238A788, unit, wish) & 0xFF) | 1;
        ctx.f1.f64 = Real(part + 16);
        if (True(Call(ctx, base, sub_820E6C18, unit, physics, state, 0u, 1u, ctx.r8.u32, 0u, 0u)))
        {
            Call(ctx, base, sub_8238A968, unit, wish, physics, state);
            Call(ctx, base, sub_820E8C70, unit, physics, state, wish + 9);
        }
    }
    // Let the animation go on, or begin the wished one
    const uint32_t result = (FinishMotion(ctx, base, frame, unit) ? 1u : 0u) | moves;
    Call(ctx, base, sub_820E8FE8, unit);
    return result;
})

// Moves a creature (such as an infection form) in this tick.
//   In:  r3 the creature
//   Out: r3 (bool) it moves
// (name unconfirmed)
H3_REPLACE_INT(82392AB8, motor_creature_ground_move, {
    const uint32_t creature = ctx.r3.u32;
    GuestFrame frame(ctx, base, 576);
    const uint32_t wish = frame.Address(16), state = frame.Address(64), physics = frame.Address(176);
    Call(ctx, base, sub_820DC250, wish);
    const uint32_t data = Data(ctx, creature);
    bool moves = false;
    if (Load32(data + 160) != kNone)
    {
        // 226: no animation wished
        const uint32_t part = data + uint32_t(Short(data + 358)), animation = data + uint32_t(Short(data + 336));
        Store32(wish, 226);
        Store32(wish + 4, 226);
        Store8(part + 8, 0);
        // It lives: whatever controls it chooses the animation
        if ((Load32(data + 276) >> 2 & 1) == 0)
        {
            const uint32_t bits = Load16(data + 384);
            Store32(wish, Load32(data + 376));
            Store32(wish + 4, Load32(data + 380));
            moves = true;
            if ((bits & 1) != 0)
                Store16(data + 364, Load16(data + 364) | 2);
            else if ((Load16(data + 364) & 2) != 0 && (bits & 4) == 0)
                Store32(wish + 4, Load32(animation + 144));  // go on with the one that plays
            else
                Store8(part + 8, 1);
        }
        // It isn't attached to anything any more
        if (Load32(data + 16) == kNone)
            Call(ctx, base, sub_823926B0, creature);
        Store16(state + 192, 0xFFFF);
        Store16(state + 194, 0xFFFF);
        if (True(Call(ctx, base, sub_820E12A8, creature, physics, state)))
            Call(ctx, base, sub_823929A8, creature, wish, Load32(state + 4));
    }
    // Let the animation go on, or begin the wished one
    const bool animated = FinishMotion(ctx, base, frame, creature);
    return animated || moves ? 1 : 0;
})

// Finds the target that a weapon's aim should be pulled to: the one that is best by angle and distance.
//   In:  r3 the player's aim; r4 what to look for {.., +40 the weapon's owner, +44 its settings, +48 a team or 0, .., +56 an object
//        to leave out}; r5 for the called function; r6 and r8 (bool) two switches; r9, r10 and two more values: where to put more
//   Out: r3 the target, or kNone
// (name unconfirmed)
H3_REPLACE_INT(825227A0, aim_find_target, {
    constexpr uint32_t kRadius = 0x82022BBC;
    const uint32_t aim = ctx.r3.u32, query = ctx.r4.u32, extra = ctx.r5.u32, all = ctx.r6.u32, sameTeam = ctx.r8.u32;
    const uint32_t placeOut = ctx.r9.u32, nodeOut = ctx.r10.u32;
    const uint32_t strengthOut = Load32(ctx.r1.u32 + 84), weightOut = Load32(ctx.r1.u32 + 92);
    GuestFrame frame(ctx, base, 256);
    ppc::FlushModeOff flushModeOff(ctx);
    const uint32_t strengthAt = frame.Address(0), placeAt = frame.Address(4), origin = frame.Address(8), search = frame.Address(32);
    const double zero = Real(kZero);
    double best = zero, bestStrength = zero, bestWeight = zero;
    uint32_t target = kNone, place = kNone, node = kNone;
    // Go through all targets near the owner
    Call(ctx, base, sub_8209A080, Load32(query + 40), origin);
    ctx.f1.f64 = Real(kRadius);
    Call(ctx, base, sub_82505260, search, origin, ctx.r5.u32, uint32_t(int32_t(int16_t(Load32(Load32(query + 44) + 376)))),
         True(all) ? 0u : 1u);
    while (const uint32_t one = Call(ctx, base, sub_825052D0, search))
    {
        const uint32_t object = Load32(one + 20), team = Load32(query + 48);
        // Not the owner itself, nor the one to leave out, nor its own side if that isn't wanted
        if (object == Load32(query + 40) || object == Load32(query + 56) || object == kNone)
            continue;
        if (team != 0 && True(sameTeam) && Load16(one + 4) != Load16(team + 4))
            continue;
        // How well does the player aim at this one, and at which part of it?
        const uint32_t which = Call(ctx, base, sub_82521488, aim, query, extra, object, placeAt, strengthAt);
        if (int16_t(which) == -1)
            continue;
        const double strength = Real(strengthAt);
        if (!(strength > zero))
            continue;
        // Some targets count for more than others
        Call(ctx, base, sub_82522430, Load32(one + 20));
        const double weight = ctx.f1.f64, value = Single(weight * strength);
        if (!(value > best))
            continue;
        target = Load32(one + 20);
        best = value;
        place = Load32(placeAt);
        node = which;
        bestStrength = strength;
        bestWeight = weight;
    }
    // Everything about the best one
    Store32(placeOut, place);
    Store16(nodeOut, node);
    StoreFloat(strengthOut, bestStrength);
    StoreFloat(weightOut, bestWeight);
    return target;
})

// Should an AI character get out of the way of something that it sees coming (somebody who strikes at it, for example)?
//   In:  r3 actor; r4 what it knows about the thing (prop)
//   Out: r3 (bool) it does
// (name unconfirmed)
H3_REPLACE_INT(825630A0, actor_consider_evading, {
    constexpr uint32_t kNear = 0x82000B70, kHowLong = 0x82026484;
    const uint32_t handle = ctx.r3.u32, prop = TlsElement(ctx, kProps, ctx.r4.u32, 60), actor = Actor(ctx, handle);
    ctx.f1.f64 = Real(prop + 52);
    // It can't see it, or it is too far away
    if (Byte(prop + 28) < 1 || !(ctx.f1.f64 < Real(kNear)))
        return 0;
    // Does its kind do so? One setting for somebody whose animation is "landing_dead", one for a blow ("melee")
    const uint32_t object = Load32(prop + 16), data = Data(ctx, object), tag = TagData(Load32(data));
    const uint32_t animation = data + uint32_t(Short(data + 336));
    uint32_t does = 0;
    if ((Load16(animation + 128) >> 6 & 1) != 0 && Load32(animation + 144) == 80)  // "landing_dead"
        does = Load32(tag + 248) >> 1 & 1;
    else if (Call(ctx, base, sub_820BF570, object) == 10)  // "melee"
        does = Load32(tag + 248) >> 8 & 1;
    if (does == 0 || !True(Call(ctx, base, sub_820B50A0, handle, Load32(prop + 16), does, 1u)))
        return 0;
    // Note what it gets out of the way of
    const uint32_t target = TlsElement(ctx, kTargets, Load32(prop + 12), 196), evading = actor + 1220;
    Call(ctx, base, sub_8258E5C0, evading, 0u, 88u);
    Store16(evading, 1);
    StoreFloat(evading + 20, Real(kHowLong));
    Store32(evading + 8, Load32(prop + 16));
    Store32(evading + 16, kNone);
    Store16(evading + 2, Load8(target + 43) == 0 ? 1 : 0);
    Call(ctx, base, sub_82514898, handle, Load32(prop + 16));
    return 1;
})

// One step of what the game reads from the network about its own settings: asks again when they are too old.
//   In:  r3 the state {+0 when they get too old, +4 what is being read, +8 (byte) it failed, .., +524 the request, .., +17228
//        32 answers of 108 bytes each}
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82095C10, online_settings_step, {
    constexpr uint32_t kLastVersion = 0x831DB09C, kVersion = 0x8273A8FC, kAnswers = 0x827B0ECC, kTagText = 0x6F6E666D;
    constexpr uint32_t kQuarterHour = 900000;  // milliseconds
    const uint32_t state = ctx.r3.u32;
    GuestFrame frame(ctx, base, 64);
    uint32_t result = Call(ctx, base, sub_82080608);
    const uint32_t now = result;
    // Too old, or for another version of the game: forget everything
    bool forget = Load32(state) != 0 && int32_t(now) > int32_t(Load32(state));
    if (!forget && Load32(kLastVersion) != Load32(kVersion))
    {
        Store32(kLastVersion, Load32(kVersion));
        forget = true;
    }
    if (forget)
        result = Call(ctx, base, sub_82404620, state);
    if (Load32(state + 4) == 0)
    {
        // Nothing is there yet: look how far the request is (1 it runs, 2 it is done)
        const uint32_t request = state + 524, textAt = frame.Address(0), sizeAt = frame.Address(4), read = request + 16696;
        Store32(sizeAt, 0);
        Store32(textAt, 0);
        const uint32_t phase = result = Call(ctx, base, sub_820932E8, request, textAt, sizeAt);
        if (const uint32_t text = Load32(textAt); phase == 2 && text != 0)
        {
            if (Load32(request + 16692) != Load32(request + 1676))
            {
                result = Call(ctx, base, sub_823ADA60, text, Load32(sizeAt), kTagText, 1u, 0u, read + 4);
                Store32(read, result);
            }
        }
        else
        {
            Store32(read, 0);
            Store32(read + 4, 0);
        }
        const uint32_t settings = Load32(read);
        if (phase == 2 && settings != 0)
        {
            Store32(state + 4, settings);
            Store8(state + 8, 0);
            Store32(state, now + kQuarterHour);
        }
        else if (phase != 1)
            Store8(state + 8, 1);
    }
    // Answers that are done (2 or 3) and too old are cleared
    uint32_t answer = state + 17228;
    for (uint32_t i = 0; i < 32; ++i, answer += 108)
    {
        const uint32_t phase = Load32(answer), until = Load32(answer + 104);
        if ((phase != 2 && phase != 3) || until == kNone || int32_t(now) <= int32_t(until))
            continue;
        Call(ctx, base, sub_824050B8, kAnswers, answer + 4);
        result = Call(ctx, base, sub_8258E5C0, answer, 0u, 108u);
    }
    return result;
})

// Chooses the next step of one of the up to eight things that an AI character does at the same time.
//   In:  r3 actor; r4 which of the eight; r5 for the called function
//   Out: r3 the choice, or kNone
// (name unconfirmed)
H3_REPLACE_INT(820D2AA8, actor_choose_next_step, {
    // For each kind of character and each behavior {where its steps begin, +2 (byte) how many}
    constexpr uint32_t kBehaviors = 0x8289CE70, kSteps = 0x82897E70;
    const uint32_t handle = ctx.r3.u32, extra = ctx.r5.u32, which = ctx.r4.u32, actor = Actor(ctx, handle);
    const int32_t index = int16_t(which);
    if (index < 0 || index >= 8)
        return kNone;
    GuestFrame frame(ctx, base, 96);
    const uint32_t chosen = frame.Address(16), second = frame.Address(18);
    Store16(second, 0);
    Store16(chosen, 0xFFFF);
    const uint32_t thing = actor + uint32_t(Short(actor + uint32_t(index + 314) * 2)) + 116;  // {behavior, +2 its step now}
    if (thing == 0)
        return kNone;
    const uint32_t before = Load16(thing + 2);
    // Does it simply stay with its step?
    uint32_t result = Call(ctx, base, sub_820B6938, handle, which, extra, frame.Address(20));
    // -3: no step at all, -1: the behavior doesn't say, so look for one
    if (int16_t(result) == -3)
        return kNone;
    if (int16_t(result) != -1)
        return result;
    const uint32_t behavior = kBehaviors + uint32_t(Short(actor + 4) + Short(thing) * 25) * 4;
    const uint32_t steps = kSteps + uint32_t(Short(behavior)) * 4;
    const int32_t count = Byte(behavior + 2), step = int16_t(before);
    const auto TryFrom = [&](int32_t first, uint32_t end) {
        Store32(frame.Address(4), chosen);
        return Call(ctx, base, sub_8252A618, handle, steps, uint32_t(int32_t(int16_t(first))), end, thing, extra, kNone, second);
    };
    // First the steps behind the one now, then those before it
    if (step < count - 1)
        result = TryFrom(step == -1 ? 0 : step + 1, uint32_t(count));
    if (int16_t(result) == -1 && step > 0)
        result = TryFrom(0, before);
    if (int16_t(result) != -1)
        Store16(thing + 2, Load16(chosen));
    return result;
})

// Finds where somebody's eyes, hands or the like would be if they stood at another place.
//   In:  r3 the character; r4 what: 1 or 2 the eyes, 3 the hand with the weapon, others the middle; r5 the other place; r6, r7 and
//        r8 for the called function; r9 where to put it
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8211E598, unit_point_at_place, {
    const uint32_t unit = ctx.r3.u32, what = ctx.r4.u32, place = ctx.r5.u32, a = ctx.r6.u32, b = ctx.r7.u32, c = ctx.r8.u32;
    const uint32_t out = ctx.r9.u32, data = Data(ctx, unit), carrier = Load32(data + 16);
    // The simple case: a character that stands on its own feet
    if (carrier == kNone && (Load32(data + 276) >> 2 & 1) == 0 && Load8(data + 154) == 0)
        return Call(ctx, base, sub_8209A938, unit, what, a == 0 ? 1u : 0u, place, a, b, c, out);
    // Otherwise work it out from where everything is now
    GuestFrame frame(ctx, base, 80);
    ppc::FlushModeOff flushModeOff(ctx);
    const uint32_t driver = frame.Address(0), now = frame.Address(8);
    // In a vehicle (type 1) that somebody drives, the vehicle's place counts
    bool found = false;
    if (Load8(data + 154) == 0 && carrier != kNone && Load8(Data(ctx, carrier) + 154) == 1)
    {
        Call(ctx, base, sub_820D2188, carrier, 0u, driver, 0u, now, 0u, 0u);
        found = Load32(driver) != kNone;
    }
    if (!found)
        Call(ctx, base, sub_8209A080, unit, now);
    // Where is it at the moment?
    uint32_t result;
    const int32_t kind = int16_t(what);
    if (kind == 1 || kind == 2)
        result = Call(ctx, base, sub_820ADEF0, unit, out);
    else if (kind == 3)
    {
        result = Call(ctx, base, sub_820C04A8, unit, 1u, out);
        if (!True(result))
            result = Call(ctx, base, sub_820ADEF0, unit, out);
    }
    else
        result = Call(ctx, base, sub_8209A6A8, unit, out);
    // And as much further as the other place is away
    double moved[3];
    for (uint32_t i = 0; i < 3; ++i)
        moved[i] = Single(Real(out + i * 4) + Single(Real(place + i * 4) - Real(now + i * 4)));
    for (uint32_t i = 0; i < 3; ++i)
        StoreFloat(out + i * 4, moved[i]);
    return result;
})

// Sets the text of one of a list's lines (up to 95 letters).
//   In:  r3 the list; r4 the text; r5 kept with it; r7 which line
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82134490, list_line_set_text, {
    const uint32_t line = ctx.r3.u32 + ctx.r7.u32 * 224 + 1304, text = ctx.r4.u32, value = ctx.r5.u32;
    uint32_t result = ctx.r3.u32;
    // Does it already move across the screen? Then only the letters change
    bool moves = false;
    if (Load8(line + 208) != 0)
    {
        result = Call(ctx, base, sub_8247ADA8, line);
        moves = True(result);
    }
    // Copy the letters, 16 bits each, up to the end of the text
    for (uint32_t i = 0; i < 96; ++i)
    {
        const uint32_t letter = Load16(text + i * 2);
        Store16(line + i * 2, letter);
        if (letter == 0)
            break;
    }
    Store16(line + 190, 0);
    // A new text begins to move from the start
    if (!moves)
    {
        Store8(line + 200, 0);
        Store32(line + 196, value);
        Store8(line + 208, Load16(line) != 0 ? 1 : 0);
    }
    return result;
})

// Shows or hides the small window that asks a player to sign in, when that is needed.
//   In:  r3 the menu {.., +320 which controller, .., +328 (byte) it was closed}
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(822020D8, sign_in_window_update, {
    constexpr uint32_t kProfiles = 0x83142928, kWindow = 0x82050A8C, kAlone = 0x100CB, kSeveral = 0x100CC, kKind = 0x1000D;
    const uint32_t menu = ctx.r3.u32, gameState = TlsSlot(ctx, kGame);
    // In the campaign, when the game itself has stopped: not now
    if (Load32(gameState + 16) != 2 && Load8(gameState + 63521) != 0)
        return Call(ctx, base, sub_8212ABB8, menu);
    const uint32_t controller = Load32(menu + 320);
    uint32_t who = Call(ctx, base, sub_8208B0E8, controller);
    // Nobody uses this controller
    if (who == kNone)
        return Call(ctx, base, sub_82201E60, menu);
    uint32_t result = Call(ctx, base, sub_8212AC48, Load32(kProfiles + who * 4));
    if (result == 0)
    {
        // It isn't open: make it
        const bool several = int32_t(Call(ctx, base, sub_8208B418)) > 1;
        who = result = Call(ctx, base, sub_8208B0E8, controller);
        if (who != kNone)
        {
            result = Call(ctx, base, sub_82484E90, 64u, 0u, 0u);
            if (result != 0)
            {
                const uint32_t window = Call(ctx, base, sub_82483240, result, several ? kSeveral : kAlone, who,
                                             Load32(kProfiles + who * 4), kKind);
                Store32(window + 60, controller);
                Store32(window, kWindow);
                result = Call(ctx, base, sub_82482B68, window);
            }
        }
        Store8(menu + 328, 0);
        return result;
    }
    // It is just closing
    if (Load8(menu + 328) != 0)
        return Call(ctx, base, sub_82201E60, menu);
    // It is open, but not needed: let it disappear
    bool closed = false;
    who = result = Call(ctx, base, sub_8208B0E8, controller);
    if (who != kNone)
    {
        const uint32_t window = result = Call(ctx, base, sub_8212AC48, Load32(kProfiles + who * 4));
        if (window != 0)
        {
            const bool online = True(Call(ctx, base, sub_820807A0, window));
            Call(ctx, base, sub_8248C258, window, online ? 0u : 1u);
            result = Call(ctx, base, sub_8248B098, window, online ? 31u : 30u, 0u, 1u);
            closed = true;
        }
    }
    Store8(menu + 328, closed ? 1 : 0);
    return result;
})

// Chooses another set of animations for a character, for example because it holds another weapon now.
//   In:  r3 its animations; r4 the tag of the new set; r5 the tag of the model, or kNone; r6 (bool) kept as a bit
//   Out: r3 (bool) it could: the set must fit the model
// (name unconfirmed)
H3_REPLACE_INT(8228E1A8, animations_choose_set, {
    constexpr uint32_t kBlends = 0x8279D458;
    const uint32_t animations = ctx.r3.u32, set = ctx.r4.u32, model = ctx.r5.u32, option = ctx.r6.u32, bitsAt = animations + 128;
    const bool fits = model == kNone ||
                      (set != kNone && Load32(TagData(model) + 172) == uint32_t(int32_t(int16_t(Load32(TagData(set) + 20)))));
    if (!fits)
    {
        Store16(bitsAt, Load16(bitsAt) & 0xFFBF);
        return 0;
    }
    ppc::FlushModeOff flushModeOff(ctx);
    Store16(bitsAt, True(option) ? Load16(bitsAt) | 2 : Load16(bitsAt) & 0xFFFD);
    // What played until now is remembered, and nothing plays
    const uint32_t before[4] = {Load32(animations + 132), Load32(animations + 136), Load32(animations + 140),
                                Load32(animations + 144)};
    Store32(animations + 124, set);
    for (uint32_t i = 0; i < 4; ++i)
    {
        Store32(animations + 132 + i * 4, kNone);
        Store32(animations + 148 + i * 4, before[i]);
    }
    Call(ctx, base, sub_820DB528, animations);
    Call(ctx, base, sub_820DB528, animations + 52);
    // Go over softly from the old pose to the new one
    if (const uint32_t blend = Load32(animations + 116); blend <= 2)
        Call(ctx, base, sub_822FD128, animations, animations + 176, kBlends + blend * 300);
    // Begin with the usual animation, just standing there
    Call(ctx, base, sub_8228FF10, animations, 1u, 1u, 1u, 1u, 2839u, 31u);
    Store16(animations + 114, 0);
    StoreFloat(animations + 104, Real(kZero));
    StoreFloat(animations + 108, Real(kZero));
    Store16(animations + 130, 0);
    Store16(animations + 112, 1);
    Store16(bitsAt, Load16(bitsAt) | 64);
    return 1;
})

// A character comes back to life or appears: gives it its health, and makes it safe for a short time.
//   In:  r3 the character; r4 (bool) keep its health; r5 (bool) without the safe time
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8234A6D8, unit_appear, {
    const uint32_t unit = ctx.r3.u32, keep = ctx.r4.u32, plain = ctx.r5.u32, data = Data(ctx, unit), tag = TagData(Load32(data));
    ppc::FlushModeOff flushModeOff(ctx);
    Call(ctx, base, sub_8234EA98, unit);
    uint32_t result = Call(ctx, base, sub_823503E8, unit, 9u, 1u);
    // Full health, with the effect that belongs to it
    if (!True(keep))
    {
        ctx.f1.f64 = Real(kZero);
        ctx.f2.f64 = Real(kZero);
        Call(ctx, base, sub_8234E188, unit, kNone, Load32(tag + 464));
        result = Call(ctx, base, sub_82337350, unit, Load32(tag + 480));
    }
    // No safe time
    if (True(plain))
    {
        Store16(data + 386, 0);
        return result;
    }
    // Seconds to ticks, at most 255 because a byte holds them
    const uint32_t time = TlsSlot(ctx, kGameTime);
    const auto Ticks = [&](uint32_t seconds) {
        const int32_t ticks = TruncateToInt32(Single(Real(seconds) * double(Short(time + 4)) + Real(kHalf)));
        return uint32_t(ticks < 255 ? ticks : 255);
    };
    // For how long nothing can hurt it, and for how long it can hardly be seen
    Store16(data + 372, Load16(data + 372) & 0xFFDF);
    Store8(data + 394, Ticks(tag + 444));
    Store16(data + 372, Load16(data + 372) & 0xFEFF);
    Store8(data + 395, Ticks(tag + 1272));
    result = Call(ctx, base, sub_821538E0, unit, 38u, 1u);
    Store16(data + 386, result);
    return result;
})

// Lists the groups of things that lie around (bodies, dropped weapons; the game calls these tables "recycling_group"), so that the
// game can clean up. The groups with the most things come first, and among equal ones those that are farthest from all players.
//   In:  r3 where to put them {.., +4 how many, +8 each: 32 bytes {two halves: how many things, how far
//        away; +4 its handle, ..}}
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(823638B8, recycling_groups_collect_sorted, {
    constexpr uint32_t kGroups = 240, kScale = 0x82022BA4, kMost = 0x820330B0, kComesFirst = 0x82363638;
    const uint32_t out = ctx.r3.u32, countAt = out + 4;
    GuestFrame frame(ctx, base, 304);
    ppc::FlushModeOff flushModeOff(ctx);
    const uint32_t search = frame.Address(20), heads = frame.Address(48);
    Store32(countAt, 0);
    // Go through all groups, 128 at most. First, where are the heads of all players?
    BeginTableSearch(search, TlsSlot(ctx, kGroups));
    const uint32_t headCount = Call(ctx, base, sub_823637D8, heads, 16u);
    uint32_t place = Call(ctx, base, sub_82084740, search);
    uint32_t result = place;
    const double zero = Real(kZero), most = Real(kMost);
    while (place != 0 && int32_t(Load32(countAt)) < 128)
    {
        if (Short(place + 2) > 0)
        {
            // How many things are in it counts most (the upper half), then how far the nearest player is (the lower half)
            const uint32_t index = Load32(countAt);
            Call(ctx, base, sub_82363660, place + 8, heads, headCount);
            double far = Single(Single(double(TruncateToInt32(ctx.f1.f64))) * Real(kScale));
            far = !(far > zero) ? zero : (far < most ? far : most);
            Store32(out + index * 32 + 12, Load32(search + 4));
            Store32(out + Load32(countAt) * 32 + 8, (uint32_t(Load16(place + 2)) << 16) + uint32_t(TruncateToInt32(far)));
            Store32(countAt, Load32(countAt) + 1);
        }
        else
            Call(ctx, base, sub_82085528, TlsSlot(ctx, kGroups), Load32(search + 4));  // it is empty: free it
        place = result = Call(ctx, base, sub_82084740, search);
    }
    // Sort them by that number, the largest first
    if (const uint32_t count = Load32(countAt); int32_t(count) > 1)
        result = Call(ctx, base, sub_8208D430, out + 8, count, 32u, kComesFirst);
    return result;
})

// Opens the menu that belongs to the state of the network (searching, connecting, ...), or closes it when it isn't needed.
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8247A4E8, network_menu_update, {
    constexpr uint32_t kState = 0x82897588, kWindows = 0x83142940, kSounds = 0x83143B50, kLayer = 4, kMenu = 0x100B3;
    uint32_t title = 0, text = 0, result = ctx.r3.u32;
    const auto Set = [&](uint32_t number) { title = number, text = number + 1; };
    // What is going on? The number says which title and which text
    if (Load8(kState + 8) != 0)
        Set(0x100CF);
    else if (Load8(kState + 16) != 0)
        Set(0x100D1);
    else if (result = Call(ctx, base, sub_8208DB10); True(result))
        Set(0x100D5);
    const uint32_t open = result = Call(ctx, base, sub_8208DBD0, kWindows, kLayer, kMenu);
    if (title != 0)
    {
        // It is open already
        if (open != 0)
            return result;
        // The first one ends a sound that still waits
        if (title == 0x100CF && Load32(kState + 12) != kNone)
        {
            Call(ctx, base, sub_82494920, kSounds, Load32(kState + 12), 255u, 0u);
            Store32(kState + 12, kNone);
        }
        // Make the menu, and put it on its layer
        result = Call(ctx, base, sub_82484E90, 72u, 0u, 0u);
        if (result != 0)
            result = Call(ctx, base, sub_82483428, result, 255u, kLayer, title, text);
        return result != 0 ? Call(ctx, base, sub_82482B68, result) : result;
    }
    // Nothing to show: close it, unless it is just closing or shows something else inside it
    if (open == 0 || Load8(open + 6788) != 0 || Load8(open + 6800) != 0)
        return result;
    result = Call(ctx, base, sub_8248B648, open);
    if (result != 0)
    {
        result = Call(ctx, base, sub_8248B648, open);
        if (result != open)
            return result;
    }
    return Call(ctx, base, sub_82482250, kWindows, open);
})

// Finds the middle of a flock, and sets what its leader (an AI character) knows about its own place.
//   In:  r3 the flock {.., +4 the leader, +8 the middle, +20 how many, .., +24 the first animal}
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82526B80, flock_update_middle, {
    constexpr uint32_t kFlocks = 292;
    const uint32_t flock = TlsElement(ctx, kFlocks, ctx.r3.u32, 52), middle = flock + 8;
    // It has no leader
    if (Load32(flock + 4) == kNone)
        return ctx.r3.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    const uint32_t leader = Actor(ctx, Load32(flock + 4));
    Copy(middle, kZeroVector, 12);
    Store16(flock + 20, 0);
    // Add up where all of them are
    for (uint32_t i = Load32(flock + 24); i != kNone;)
    {
        const uint32_t data = Data(ctx, i), animal = data + uint32_t(Short(data + 374));
        if (Load32(data + 368) != 0 || animal == 0)
            break;
        Call(ctx, base, sub_82526B00, i, animal);
        for (uint32_t k = 0; k < 12; k += 4)
            StoreFloat(middle + k, Single(Real(animal + 20 + k) + Real(middle + k)));
        Store16(flock + 20, Load16(flock + 20) + 1);
        i = Load32(animal + 12);
    }
    // The middle is the sum divided by how many there are
    if (const int32_t count = Short(flock + 20); count > 0)
    {
        const double part = Single(Real(kOne) / double(count));
        for (uint32_t k = 0; k < 12; k += 4)
            StoreFloat(middle + k, Single(Real(middle + k) * part));
    }
    // What the leader knows is found anew
    const uint32_t place = leader + 844;
    Call(ctx, base, sub_8258E5C0, place, 0u, 184u);
    Store32(leader + 904, kNone);
    Store32(leader + 912, kNone);
    Store16(leader + 936, 0xFFFF);
    Store16(leader + 938, 0xFFFF);
    Store8(leader + 917, 0);
    return Call(ctx, base, sub_820ADD38, Load32(flock + 4), Load32(flock + 24), place);
})

// Lets the game load the level that was asked for in the background, or stops that when it isn't allowed now.
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82081AC8, level_load_ahead_step, {
    constexpr uint32_t kSwitches = 0x828A1EAF, kNotNow = 0x828A1EAD, kLoading = 0x829DC200, kWanted = kLoading + 12876;
    // {+0 the copy that is used, +4 one that must stay, +8 the one that is made, +12 how important that is}
    constexpr uint32_t kCopies = 0x829AE8C0 + 0x2D0F0;
    // Not allowed at the moment: stop what is running
    if (Load8(kSwitches + 199) == 0 && (Load8(kSwitches) == 0 || Load8(kNotNow) != 0))
    {
        const uint32_t running = Load32(kLoading + 12328);
        std::atomic_thread_fence(std::memory_order_acquire);
        return running != 0 ? Call(ctx, base, sub_821F4848) : ctx.r3.u32;
    }
    // No level was asked for
    if (Load8(kWanted) == 0)
        return ctx.r3.u32;
    const auto Begin = [&] {
        // Is it there already, or almost?
        const uint32_t known = Call(ctx, base, sub_821F46E8, kWanted);
        if ((known != 0 && int32_t(Load32(known + 260)) >= 3) || Call(ctx, base, sub_82081E90, kWanted) == 3)
            return;
        const uint32_t important = Load32(kLoading + 13132), making = Load32(kCopies + 8);
        if (Load32(kCopies) != making && making != kNone)
        {
            // Another one is being made. Is this one more important?
            if (making == Load32(kCopies + 4) || int32_t(Load32(kCopies + 12)) > int32_t(important))
                return;
            Call(ctx, base, sub_821F5970, making);
        }
        if (Load32(kCopies) == making || making != kNone)
        {
            Store32(kCopies + 8, kNone);
            Store32(kCopies + 12, kNone);
        }
        // Take the copy that is free, and begin to fill it
        const uint32_t copy = Call(ctx, base, sub_821F5828, 0u, 1u);
        if (True(Call(ctx, base, sub_821F35F8, copy, kWanted)))
        {
            Store32(kCopies + 8, copy);
            Store32(kCopies + 12, important);
        }
        else
            Call(ctx, base, sub_821F4778, kWanted, important);
    };
    Begin();
    // The wish is done
    return Call(ctx, base, sub_8258E5C0, kWanted, 0u, 260u);
})

// Lets the graphics chip begin a picture that is drawn in several pieces.
//   In:  r3 the chip's state; r4 bits for the chip, 0 if it should first wait until the last picture is finished
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(821929C8, device_begin_pieces, {
    constexpr uint32_t kWaitFor = 0xC0043C00, kWhenDone = 0x825A95B8;
    const uint32_t device = ctx.r3.u32, bits = ctx.r4.u32;
    GuestFrame frame(ctx, base, 48);
    Call(ctx, base, sub_82192B70, device, 1u);
    Call(ctx, base, sub_82192C50, device, 0u);
    uint32_t place = CommandPlace(ctx, base, device);
    const auto Write = [&](uint32_t word) { Store32(place += 4, word); };
    // Waits until the word that both share has a certain value
    const auto Wait = [&](uint32_t value) {
        for (const uint32_t word : {kWaitFor, 19u, ChipPlace(Load32(device + 10900) + 4) | 2, value, kNone, 256u})
            Write(word);
    };
    // Let the chip wait until the last picture is done
    if (bits == 0)
    {
        Write(1401);
        Write(1);
        Wait(1);
    }
    // How often the television shows a picture before the next one may come
    const uint32_t interval = Load32(device + 13580);
    uint32_t pictures = Load32(frame.Address(0));  // whatever lies there, as in the original
    if (interval == 0 || interval == 1)
        pictures = 1;
    else if (interval == 2)
        pictures = 2;
    else if (interval == 4)
        pictures = 3;
    else if (interval == 0x80000000)
        pictures = 0;
    place = Call(ctx, base, sub_82192DC0, device, place, 0u, kWhenDone, (Load32(device + 11844) >> 23 & 0x7F) | pictures << 8 | bits);
    if (bits == 0)
        Wait(0);
    // All commands up to here are complete
    Store32(device + 48, place);
    const uint32_t result = Call(ctx, base, sub_82192B70, device, 0u);
    Store8(device + 10941, Load8(device + 10941) | 16);
    return result;
})

// Lets a unit flinch, because it was hit ("ping"): begins the animation for its whole body, or only for one part of it.
//   In:  r3 the unit; r5 the action (a hard, a usual or a soft ping); r6 which of its four slots; r7 and r8 the animation for the
//        whole
//        body, or kNone; r9 for a part of it, or kNone; r10 and three values on the stack are passed on
//   Out: r3 = the slot, or 0 if it didn't begin
// (name unconfirmed)
H3_REPLACE_INT(82357CA0, unit_start_ping_animation, {
    const uint32_t unit = ctx.r3.u32, action = ctx.r5.u32, slot = ctx.r6.u32, part = ctx.r7.u32, whole = ctx.r8.u32;
    const uint32_t hands = ctx.r9.u32, extra = ctx.r10.u32, stack = ctx.r1.u32;
    const uint32_t option1 = Load16(stack + 86), option2 = Load32(stack + 92), option3 = Load32(stack + 100);
    const uint32_t data = Data(ctx, unit), animation = data + uint32_t(Short(data + 336)), slotBit = ShiftBit(slot);
    const auto Half = [](uint32_t value) { return uint32_t(int32_t(int16_t(value))); };
    GuestFrame frame(ctx, base, 160);
    // Is it busy with something that doesn't give way to this?
    if (!True(Call(ctx, base, sub_820DD5B0, unit, action, Half(slotBit))))
        return 0;
    bool started = false;
    uint32_t playing = 0, blocked = 0;  // one bit for each slot
    // An animation for the whole body
    if (part != kNone && whole != kNone)
    {
        Store8(frame.Address(7), 0);
        ctx.f1.f64 = Real(kZero);
        if (True(Call(ctx, base, sub_82355E10, unit, whole, names::kCurrent, names::kCurrent, part, ctx.r8.u32, hands == kNone ? 2u : 14u, 29u)))
        {
            // The whole body moves: no other slot can do anything
            blocked = 15;
            playing = 1;
            started = true;
        }
    }
    // One for a part of the body, on top of what it does
    const uint32_t channel = Call(ctx, base, sub_820D76B8, unit, slot);
    if (True(Call(ctx, base, sub_8228EB20, animation, channel, names::kCurrent, hands, extra, option1, option2, option3)))
    {
        // Slot 1 of a character: its left hand lets go of the weapon in the right one
        if ((ShiftBit(Load8(ObjectEntry(ctx, unit) + 3)) & 0x1003) != 0 && slot == 1)
        {
            const uint32_t bitsAt = data + uint32_t(Short(data + 1018));
            Store16(bitsAt, Load16(bitsAt) | 512);
        }
        blocked = Half(blocked | slotBit);
        playing = Half(playing | slotBit);
        started = true;
    }
    if (!started)
        return 0;
    // Remember in the slot what it does
    return Call(ctx, base, sub_820DD7A8, unit, slot, playing, blocked, motor_tasks::kPing, action);
})
