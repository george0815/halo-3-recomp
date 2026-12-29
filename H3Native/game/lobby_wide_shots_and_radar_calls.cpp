// Larger functions from many places: the lobby's list of players, settings for the graphics chip, what a wide projectile hits, what AI
// characters do about grenades and close enemies, and what the motion sensor shows.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "game/game_state_layout.h"
#include "game/start_status.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/variables_network.h"
#include "types/variables_objects.h"
#include "types/speech_names.h"

#include <cstdint>
#include <initializer_list>

H3_GAME_FUNCTION(82081358, math_sine);  // the sine of f1
H3_GAME_FUNCTION(82081428, math_cosine);  // the cosine of f1
H3_GAME_FUNCTION(8208D430, crt_sort);  // sorts a list
H3_GAME_FUNCTION(820952D8, menu_session_find);
H3_GAME_FUNCTION(8209A080, object_get_origin);
H3_GAME_FUNCTION(8209B308, vector3d_normalize);
H3_GAME_FUNCTION(8209C990, teams_are_friendly);
H3_GAME_FUNCTION(8209C9F8, teams_are_enemies);
H3_GAME_FUNCTION(8209D600, collision_test_vector);  // searches for the first thing on a line
H3_GAME_FUNCTION(820AC748, object_try_and_get_and_verify_type);
H3_GAME_FUNCTION(820ADEF0, object_get_head_position);
H3_GAME_FUNCTION(820AF9F0, prop_reference_position);
H3_GAME_FUNCTION(820B3B40, cover_quality_get);
H3_GAME_FUNCTION(82132478, sphere_list_find);
H3_GAME_FUNCTION(82133E80, chud_get_radar_point);
H3_GAME_FUNCTION(823427A8, line_make_strip);
H3_GAME_FUNCTION(82342D80, hit_description_copy);  // copies what a search found
H3_GAME_FUNCTION(823A2908, session_describe_state);
H3_GAME_FUNCTION(823B08F8, life_cycle_is_matchmaking);  // network_session_is_in_squad
H3_GAME_FUNCTION(8246BEB0, network_session_get_player_unit);
H3_GAME_FUNCTION(8246C170, squad_player_is_at_host);
H3_GAME_FUNCTION(8246C1F8, group_member_get_console);
H3_GAME_FUNCTION(8246C470, network_session_has_player);
H3_GAME_FUNCTION(8246C698, network_session_get_player_entry);
H3_GAME_FUNCTION(8246C9D0, network_session_get_player);
H3_GAME_FUNCTION(8246CBE0, lobby_get_start_status);
H3_GAME_FUNCTION(8246DBB8, group_session_is_kind_2);
H3_GAME_FUNCTION(8246DC18, session_variant_is_type_1);
H3_GAME_FUNCTION(8246DD68, squad_session_is_ready);
H3_GAME_FUNCTION(82471A70, restless_mark_get_place);
H3_GAME_FUNCTION(82479DE0, session_has_teams);
H3_GAME_FUNCTION(82479F48, lobby_variant_flag);
H3_GAME_FUNCTION(824A3E58, planar_offset_toward_radius);
H3_GAME_FUNCTION(824E9028, player_list_add_entry);
H3_GAME_FUNCTION(824E9898, player_get_voice_mark);
H3_GAME_FUNCTION(824E9A48, lobby_list_add_search_lines);
H3_GAME_FUNCTION(824E9C18, duplicate_entries_fold);
H3_GAME_FUNCTION(824EA078, player_line_update_relations);
H3_GAME_FUNCTION(824EA1D8, player_list_find_best_of_consoles);
H3_GAME_FUNCTION(824EA2F0, roster_add_local_users);
H3_GAME_FUNCTION(8251B658, ground_find_along);
H3_GAME_FUNCTION(825530F0, actor_learn_about_object);
H3_GAME_FUNCTION(825538A0, actor_find_prop_of_object);
H3_GAME_FUNCTION(82564B68, actor_prop_raise_awareness);
H3_GAME_FUNCTION(82564E60, actor_say);  // makes a character say something
H3_GAME_FUNCTION(8258E090, memory_copy);  // memcpy

namespace
{
    using namespace h3::native::objects::call_helpers;
    using namespace h3::native::vars;
    namespace objects = h3::native::objects;
    namespace tls = h3::native::game::tls;  // the list of each thread: where the parts of the game's state are
    namespace speech = h3::native::speech;
    namespace ppc = h3::native::cseries::ppc;
    using h3::native::Call;
    using h3::native::GuestFrame;
    using h3::native::Whole;
    using objects::Load16;
    using objects::Load32;
    using objects::Load8;
    using objects::ShiftBit;
    using objects::Single;
    using objects::TlsSlot;

    constexpr uint32_t kForward = 0x8203AACC;  // the direction (1, 0, 0)
    constexpr uint32_t kUp = 0x8203AAE4;       // the direction (0, 0, 1)
    constexpr uint32_t kPropSize = 60;         // what an AI character knows about one object

    // What a character remembers of an object that it can't see any more, or 0
    //   prop: what it knows about it {.., +20 the memory's handle}
    uint32_t MemoryOf(const PPCContext& ctx, uint32_t prop)
    {
        const uint32_t handle = Load32(prop + 20);
        if (handle == kNone)
            return 0;
        const uint32_t tracking = TlsElement(ctx, kTrackings, handle, 256);
        return tracking != 0 ? tracking + 116 : 0;
    }

    // A time in seconds as ticks of the game, rounded
    int32_t TicksIn(const PPCContext& ctx, uint32_t secondsAt)
    {
        const double ticks = Single(double(Short(TlsSlot(ctx, kGameTime) + 4)));
        return ppc::Fctiwz(Single(ticks * Real(secondsAt) + Real(kHalf)));
    }
}

// Builds the lobby's list of players again: who is there, how each one is shown, and in which order.
//   In:  r3 the list {.., +280 the entries (360 bytes each), .., +6040 how many, +6044 which kind of list, +6048 1: always leave it as
//        it is}
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(824E9CE8, player_list_rebuild, {
    constexpr uint32_t kInfoSize = 248;
    constexpr uint32_t kEntrySize = 360, kMostPlayers = 16, kGathering = 5;
    constexpr uint32_t kOrderOffline = 0x824EA578, kOrderOnline = 0x824EA3D0;  // functions that say which of two comes first
    const uint32_t list = ctx.r3.u32;
    GuestFrame frame(ctx, base, 416);
    const uint32_t word = frame.Address(16), info = frame.Address(32);
    uint32_t result = Call(ctx, base, life_cycle_is_matchmaking);
    if (True(result))
    {
        Call(ctx, base, session_describe_state, info);
        result = Call(ctx, base, memory_copy, kSearchDescription, info, kInfoSize);
    }
    // Is there anything to do?
    bool leaveIt = Load8(list + 6048) != 0;
    if (!leaveIt)
    {
        result = Call(ctx, base, session_variant_is_type_1);
        if (!True(result))
        {
            result = Call(ctx, base, group_session_is_kind_2);
            leaveIt = !True(result);
        }
    }
    const uint32_t state = Load32(info);
    if (!leaveIt)
    {
        result = Call(ctx, base, life_cycle_is_matchmaking);
        leaveIt = True(result) && state == 0;
    }
    if (leaveIt)
        return result;

    Store32(word, 0);
    // While a party gathers, somebody at this console may have to be looked up first
    if (True(Call(ctx, base, life_cycle_is_matchmaking)) && state == kGathering && Load8(info + 104) != 0)
        for (uint32_t i = 0; i < kMostPlayers; ++i)
            if (True(Call(ctx, base, squad_player_is_at_host, i)))
            {
                Call(ctx, base, group_member_get_console, i);
                break;
            }
    Store32(list + 6040, 0);
    // What the lobby does. If a problem keeps the match from beginning, the number that comes with it says which players have it
    const uint32_t status = Call(ctx, base, lobby_get_start_status, 0u, word);
    // One bit for each player
    const uint32_t joining = Load32(info + 92), leaving = Load32(info + 96), waiting = Load32(info + 100), hasProblem = Load32(word);

    for (uint32_t i = 0; i < kMostPlayers; ++i)
    {
        if (!True(Call(ctx, base, network_session_has_player, i)))
            continue;
        // How is this one shown? (0: as usual)
        const uint32_t bit = 1u << i;
        uint32_t look = 0;
        Store32(word, 0);
        const bool isSet = True(Call(ctx, base, squad_session_is_ready, word)) && Load32(Load32(word) + 20) == 1;
        if (isSet)
            look = status == h3::native::game::start_status::kHasProblem && (bit & hasProblem) != 0 ? 1 : 0;
        else if (state == kGathering)
            look = (bit & leaving) != 0 ? 3 : (bit & joining) != 0 ? 2 : (bit & waiting) != 0 ? 4 : 0;
        // Collect what is known about them, and add them to the list
        uint32_t unit = kNone;
        if (True(Call(ctx, base, squad_player_is_at_host, i)))
            unit = Call(ctx, base, network_session_get_player_unit, i);
        const uint32_t flag = Call(ctx, base, lobby_variant_flag);
        const uint32_t place = Call(ctx, base, player_get_voice_mark, Load32(list + 6044), i);
        const uint32_t player = Call(ctx, base, network_session_get_player, i);
        const uint32_t about = Call(ctx, base, network_session_get_player_entry, i);
        Store8(frame.Address(7), flag);  // the ninth value, which has no register
        const uint32_t entry = Call(ctx, base, player_list_add_entry, list, 0u, i, about, player, unit, place, look);
        if (entry == 0)
            continue;
        if (True(Call(ctx, base, session_variant_is_type_1)))
            Call(ctx, base, player_line_update_relations, entry);
        else
        {
            Call(ctx, base, group_member_get_console, Load32(entry + 4));
            Store64(entry + 320, ctx.r3.u64);
            Store8(entry + 345, Call(ctx, base, session_has_teams));
        }
    }
    // People at this console who don't play yet, and those who were invited
    Call(ctx, base, roster_add_local_users, list);
    Call(ctx, base, lobby_list_add_search_lines, list);

    // Put them in order. In a session that is running, there are more of them to add before that, and the order is another one
    Store32(word, 0);
    const bool hasSession = True(Call(ctx, base, menu_session_find, word));
    const uint32_t session = Load32(word);
    bool isOnline = false;
    if (hasSession)
        if (const uint32_t phase = Load32(session + 424440); phase >= 4 && phase < 10)
            isOnline = Load32(session + 20) == 1;
    if (!isOnline)
        Call(ctx, base, player_list_find_best_of_consoles, list);
    Call(ctx, base, crt_sort, list + 280, Load32(list + 6040), kEntrySize, isOnline ? kOrderOnline : kOrderOffline);
    return Call(ctx, base, duplicate_entries_fold, list);
})

// Tells the graphics chip about changed settings for the depth of the picture. A picture that is drawn in pieces needs them once for each
// piece, as each has its depths at another place.
//   In:  r3 the device; r4 one bit for each changed setting (64 bits); r5 where the depths are, and in which form
//   Out: r3 the bits that are left to do (64 bits)
// (name unconfirmed)
H3_REPLACE_INT64(82169B30, device_send_depth_settings, {
    constexpr uint32_t kSetPieces = 0xC0006000, kSetVisible = 0xC0006100;  // commands: for which pieces the next ones count
    constexpr uint32_t kSetOne = 0xC0012D01;                              // command: change one setting
    constexpr uint32_t kDepth = 0x00040203, kSurface = 0x00040000, kWindow = 0x00040104;
    constexpr uint64_t kDepthBit = 0x100, kSurfaceBit = uint64_t(1) << 57, kWindowBit = uint64_t(1) << 37;
    const uint32_t device = ctx.r3.u32;
    uint64_t changed = ctx.r4.u64;
    uint32_t depth = ctx.r5.u32;
    GuestFrame frame(ctx, base, 112);
    uint32_t at = CommandPlace(ctx, base, device);
    const auto Put = [&](std::initializer_list<uint32_t> words) {
        for (const uint32_t word : words)
            Store32(at += 4, word);
    };
    // What has to be sent again at the end (all bits set: nothing)
    uint32_t depthLater = kNone, surfaceLater = kNone, windowLater = kNone;

    if ((changed & kDepthBit) != 0)
    {
        // May the chip skip what an earlier pass found hidden? Only if the five things that this depends on are still the same
        const uint32_t bits = Load8(device + 10940);
        const auto AllSame = [&] {
            for (uint32_t i = 0; i < 20; i += 4)
                if (const uint32_t now = Load32(device + 12432 + i); Load32(device + 12720 + i) != now && now != 0)
                    return false;
            return true;
        };
        const bool inPieces = (Load8(device + 10943) & 0x20) != 0 && ((bits & 0x10) != 0 || ((bits & 0x20) != 0 && AllSame()));
        if (inPieces)
        {
            Put({kSetVisible, 0});
            // Without any piece, this is whatever was on the stack, as in the original
            uint32_t last = Load32(frame.Address(0));
            for (int32_t piece = int32_t(Load32(device + 12740)) - 1; piece >= 0; --piece)
            {
                // Its own place for the depths, in the upper 15 bits
                const uint32_t mode = Load32(device + 11844) >> 17 & 7, own = Load32(device + (uint32_t(piece) + 3276) * 4);
                depth = (own << 17) | (depth & 0x1FFFF);
                last = depth;
                // Bit 0: the coarse picture of the depths, which finds hidden things faster. Not in every mode
                if (mode == 0 || (mode == 2 && (piece != 0 || (Load8(device + 10943) & 0x10) == 0)))
                    last &= ~1u;
                const uint32_t shift = uint32_t(piece) * 2 & 63;
                Put({kSetPieces, shift > 31 ? 0u : 3u << shift, kSetOne, kDepth, last});
                Store32(device + 48, at);
                if (at > Load32(device + 56))
                    at = Call(ctx, base, sub_82147618, device);
            }
            if (last != depth && (Load8(device + 10940) & 0x40) != 0)
                Put({kSetPieces, 1, kSetOne, kDepth, depth});
            Put({kSetPieces, Load32(device + 12700), kSetVisible, Load32(device + 12704)});
        }
        else
        {
            const uint32_t now = (Load32(device + 11844) & 0x000E0000) == 0 ? depth & ~1u : depth;
            Put({0x2203, now});
            if (now != depth && (Load8(device + 10940) & 0x40) != 0)
                depthLater = depth;
        }
        changed &= ~kDepthBit;
    }
    // Two more settings that belong to it
    const uint64_t wanted = Load64(device + 40) & changed;
    if ((wanted & kSurfaceBit) != 0)
    {
        const uint32_t surface = Load32(device + 10368);
        Put({0x2000, surface});
        surfaceLater = (surface & 0xFFFFC000) | (Load32(device + 13168) & 0x3FFF);
        changed &= ~kSurfaceBit;
    }
    if ((wanted & kWindowBit) != 0)
    {
        Put({0x2104, Load32(device + 10460)});
        windowLater = 0;
        changed &= ~kWindowBit;
    }
    // Some must be different in the first pass over the picture
    if ((windowLater & surfaceLater & depthLater) != kNone)
    {
        Put({kSetVisible, 0, kSetPieces, 0x15555555});
        if (depthLater != kNone)
            Put({kSetOne, kDepth, depthLater});
        if (surfaceLater != kNone)
            Put({kSetOne, kSurface, surfaceLater});
        if (windowLater != kNone)
            Put({kSetOne, kWindow, windowLater});
        Put({kSetPieces, Load32(device + 12700), kSetVisible, Load32(device + 12704)});
    }
    Store32(device + 48, at);
    return changed;
})

// Finds out what a projectile hits on its way in this tick. Some are wide: for those, a few lines beside each other are searched.
//   In:  r3 the projectile; r4 where it wants to be; r5 where to put what it hits {.., +4 after which part of the way, +8 the place, ..}
//   Out: r3 = 1 if it hits something
// (name unconfirmed)
H3_REPLACE_INT(823429E8, projectile_find_hit, {
    constexpr uint32_t kWhatToHitBeside = 0x82F03B2C;  // two words of bits each
    const uint32_t object = ctx.r3.u32, target = ctx.r4.u32, out = ctx.r5.u32, data = Data(ctx, object), place = data + 84;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 592);
    const uint32_t reach = frame.Address(72), ends = frame.Address(96);
    const uint32_t definition = TagData(Load32(data));
    // (Read anew each time, as the original does)
    const auto Width = [&] { return Real(definition + 256); };
    // One line. It doesn't hit who shot it (+372), nor another object that is set (+376)
    const auto Search = [&](uint32_t what, uint32_t from, uint32_t way, uint32_t self, uint32_t hit) {
        return True(Call(ctx, base, collision_test_vector, Whole{Load64(what)}, 1u, from, way, Load32(data + 372), Load32(data + 376), self,
            hit));
    };
    const auto StoreWay = [&](uint32_t way, uint32_t to, uint32_t from) {
        for (uint32_t i = 0; i < 12; i += 4)
            StoreFloat(way + i, Single(Real(to + i) - Real(from + i)));
    };
    // Makes lines beside each other, from its place to the target
    const auto MakeLines = [&](uint32_t count, uint32_t from) {
        ctx.f1.f64 = Width();
        Call(ctx, base, line_make_strip, place, target, 0u, count, from, ends);  // the third place stays empty for f1
    };

    // First the middle
    StoreWay(reach, target, place);
    const bool hitsMiddle = Search(kLineTestShot, place, reach, object, out);
    if ((Load32(definition + 248) >> 11 & 1) != 0)
    {
        // A wide one: four lines more. The nearest hit counts
        const uint32_t starts = frame.Address(144), way = frame.Address(56), hit = frame.Address(192), best = frame.Address(384);
        MakeLines(4, starts);
        double nearest = Real(hitsMiddle ? out + 4 : kLargest);
        bool found = false;
        Store16(best + 32, kNone);
        for (uint32_t line = 0; line < 48; line += 12)
        {
            Store16(hit + 32, kNone);
            StoreWay(way, ends + line, starts + line);
            if (Search(kWhatToHitBeside, starts + line, way, object, hit) && Real(hit + 4) < nearest)
            {
                Call(ctx, base, hit_description_copy, best, hit);
                nearest = Real(hit + 4);
                found = true;
            }
        }
        if (!found)
            return hitsMiddle ? 1 : 0;
        // The projectile itself stays in the middle, and stops as far along its way
        Call(ctx, base, hit_description_copy, out, best);
        const double part = Real(out + 4);
        double stop[3];
        for (uint32_t i = 0; i < 3; ++i)
            stop[i] = Single(Single(Real(target + i * 4) - Real(place + i * 4)) * part + Real(place + i * 4));
        for (uint32_t i = 0; i < 3; ++i)
            StoreFloat(out + 8 + i * 4, stop[i]);
        return 1;
    }
    if (hitsMiddle)
        return 1;
    // A thin one that missed. If it has a width at all and was made with an effect of its own (+192), try both edges
    if (Width() < Real(kAlmostNothing) || Load32(data + 192) == kNone)
        return 0;
    const uint32_t starts = frame.Address(0), hit = frame.Address(288);
    MakeLines(2, starts);
    Store16(hit + 32, kNone);
    for (uint32_t line = 0; line < 2; ++line)
    {
        const uint32_t way = frame.Address(24 + line * 16);
        StoreWay(way, ends + line * 12, starts + line * 12);
        if (Search(kWhatToHitBeside, starts + line * 12, way, kNone, hit))
        {
            Call(ctx, base, hit_description_copy, out, hit);
            return 1;
        }
    }
    return 0;
})

// An AI character notices a grenade or another shot: it becomes careful, and guesses from where the shot came.
//   In:  r3 the character's handle; r4 what it knows about the shot (handle)
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82514268, actor_notice_shot, {
    constexpr uint32_t kThrown = 3, kShot = 5, kUsualCare = 0x82022518, kMinusOne = 0x82032938;  // object types; 0.3; -1
    const uint32_t handle = ctx.r3.u32, shotProp = ctx.r4.u32, actor = Actor(ctx, handle);
    const uint32_t shotKnown = TlsElement(ctx, kProps, shotProp, kPropSize), shot = Load32(shotKnown + 16);
    const uint32_t entry = ObjectEntry(ctx, shot), type = Load8(entry + 3), data = Load32(entry + 12);
    if (type != kShot && type != kThrown)
        return handle;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 224);
    const auto Team = [&] { return uint32_t(Byte(data + 200)); };
    const auto OwnTeam = [&] { return uint32_t(Short(actor + 32)); };
    uint32_t result = handle;

    // It has seen the shot (the upper 4 bits of +30 say how well): be careful, unless it is from a friend
    if (Byte(shotKnown + 30) >> 4 > 0)
    {
        bool isFriend = false;
        if (Team() != kNone)
        {
            result = Call(ctx, base, teams_are_friendly, OwnTeam(), Team());
            isFriend = True(result);
        }
        if (!isFriend)
        {
            ctx.f1.f64 = Real(kUsualCare);
            result = Call(ctx, base, actor_prop_raise_awareness, handle, shotProp, 5u, kNone);
        }
    }
    // Who shot? Only an enemy counts, and only one that this character doesn't see well now
    const uint32_t shooter = Load32(data + 196);
    if (shooter == kNone)
        return result;
    result = Call(ctx, base, object_try_and_get_and_verify_type, shooter, kNone);
    if (result == 0)
        return result;
    result = Call(ctx, base, teams_are_enemies, OwnTeam(), Team());
    if (!True(result))
        return result;
    const uint32_t prop = Call(ctx, base, actor_find_prop_of_object, handle, shooter, 0u, 0u);
    if (prop == kNone)
        return prop;
    const uint32_t known = TlsElement(ctx, kProps, prop, kPropSize);
    uint32_t memory = MemoryOf(ctx, known);
    bool isUnsure = Byte(known + 28) < 1;
    if (!isUnsure && memory != 0)
    {
        // The last time was more than three seconds ago
        const uint32_t time = TlsSlot(ctx, kGameTime);
        isUnsure = int32_t(uint32_t(Short(time + 4)) * 3 + Load32(memory + 12)) < int32_t(Load32(time + 12));
    }
    if (!isUnsure)
        return prop;
    result = Call(ctx, base, actor_learn_about_object, handle, shooter, 1u, kNone, 0u, prop, kNone, kNone);
    if (!True(result))
        return result;

    // It now believes that the shooter is where the shot is
    const uint32_t place = Call(ctx, base, prop_reference_position, known);
    result = place;
    memory = MemoryOf(ctx, known);
    if (place != 0)
    {
        const uint32_t origin = frame.Address(0), ground = frame.Address(16), hit = frame.Address(32);
        Call(ctx, base, object_get_origin, shot, origin);
        Copy(place + 56, origin, 12);
        Copy(place + 4, origin, 12);
        // In which part of the level that is: the outermost object knows
        uint32_t outer = kNone;
        for (uint32_t i = shot; i != kNone; i = Load32(Data(ctx, i) + 16))
            outer = i;
        const uint32_t part = Data(ctx, outer) + 28;
        Store16(place + 52, Load16(part));
        Store16(place + 54, Load16(part + 2));
        // And on which piece of ground
        Store16(hit + 32, kNone);
        ctx.f1.f64 = Real(kHalf);
        result = Call(ctx, base, ground_find_along, origin, kUp, ground, hit);
        Store32(place + 72, result);
        Copy(place + 76, ground, 16);
    }
    if (memory == 0 || Load32(data + 16) != kNone)
        return result;
    // The shooter must be looking this way: against the direction in which the shot flies
    for (uint32_t i = 0; i < 12; i += 4)
        StoreFloat(memory + 108 + i, Single(Real(data + 120 + i) * Real(kMinusOne)));
    StoreFloat(memory + 116, Real(kZero));
    return Call(ctx, base, vector3d_normalize, memory + 108);
})

// An AI character checks whether somebody is very close and looks at it: it may say something, note who aims at it, and be startled.
//   In:  r3 the character's handle; r4 what it knows about the other one (handle)
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(820B51E8, actor_check_close_enemy, {
    constexpr uint32_t kClose = 0x820242D4, kNear = 0x82024448, kFourSeconds = 0x8202A1A4;  // 3, 25, 4
    const uint32_t handle = ctx.r3.u32, actor = Actor(ctx, handle);
    const uint32_t known = TlsElement(ctx, kProps, ctx.r4.u32, kPropSize);
    const uint32_t target = TlsElement(ctx, kTargets, Load32(known + 12), 196);
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 144);
    uint32_t result = handle;
    Store8(actor + 1410, 0);
    const double distance = Real(known + 52);
    // +43: it is dead. +28: how well this character sees it
    if (Load8(target + 43) == 0 && distance < Real(kClose) && Byte(known + 28) >= 1 && Byte(known + 28) <= 2)
    {
        const uint32_t object = Load32(known + 16), towards = frame.Address(0), aim = frame.Address(16);
        // How straight does the other one aim at this character? (0: exactly)
        Call(ctx, base, object_get_origin, object, aim);
        for (uint32_t i = 0; i < 12; i += 4)
            StoreFloat(towards + i, Single(Real(aim + i) - Real(actor + 856 + i)));
        const uint32_t data = Data(ctx, object);
        Copy(aim, data + 424, 12);
        Call(ctx, base, vector3d_normalize, towards);
        if (ctx.f1.f64 == Real(kZero))
            Copy(towards, kForward, 12);
        ctx.f1.f64 = distance;
        result = Call(ctx, base, cover_quality_get, towards, aim);
        const int32_t quality = int16_t(result);

        if ((Load16(target + 48) & 1) == 0)
        {
            // The first time: say something, if this character has been here for more than four seconds
            if (quality <= 2)
            {
                const int32_t since = int32_t(Load32(TlsSlot(ctx, kGameTime) + 12) - Load32(actor + 68));
                if (since > TicksIn(ctx, kFourSeconds))
                    result = Call(ctx, base, actor_say, handle, speech::kGreetsPlayer, object);
                Store16(target + 48, Load16(target + 48) | 1);
                Store16(actor + 1412, 0);
            }
        }
        else if (const uint32_t aimer = Load32(data + 380); aimer != kNone)
        {
            if (quality <= 0)
            {
                // It is aimed at. By which of the four? -1: by somebody who isn't in that list
                uint32_t which = kNone;
                for (uint32_t i = 0; i < 4 && which == kNone; ++i)
                    if (Load32(TlsSlot(ctx, tls::kAiPlayerStates) + i * 44) == aimer)
                        which = i;
                Store8(actor + 1410, 1);
                Store16(actor + 1414, which);
            }
            else
            {
                Store8(actor + 1410, 0);
                Store16(actor + 1414, kNone);
                Store16(actor + 1412, 0);
            }
        }
        // Be startled for four seconds. Only once (+1411), and only if nothing more important is going on
        if (Load8(actor + 1411) == 0)
        {
            if (Load32(actor + 904) == kNone && Short(actor + 770) <= 3 && Short(actor + 2192) <= 1)
            {
                Store16(actor + 2194, uint32_t(TicksIn(ctx, kFourSeconds)));
                Store32(actor + 2196, 7);
                Store32(actor + 2200, Load32(known + 16));
                Store16(actor + 2192, 1);
            }
            Store8(actor + 1411, 1);
        }
    }
    // Its squad remembers when it last had an enemy near
    const uint32_t squad = Load32(actor + 108);
    if (squad == kNone)
        return result;
    const uint32_t memory = MemoryOf(ctx, known);
    if (memory != 0 && Short(memory + 2) >= 5 && Real(known + 52) < Real(kNear))
        Store32(TlsElement(ctx, kActorSquads, squad, 264) + 76, Load32(TlsSlot(ctx, kGameTime) + 12));
    return result;
})

// Collects what a player's motion sensor shows: people, special places, and spots that the game marked. The last ten pictures are kept, so
// that things leave a trail.
//   In:  r3 the sensor {20 things of 12 bytes {object, .., +8 for how long}, +240 ten pictures of 260 bytes {how many, then 16 bytes
//        for each point}, .., +2840 up to 20 places, .., +3160 how large each is, .., +3244 how many, +3248 whose it is, +3252 the newest
//        picture}; r4 20 places of the level (112 bytes each, from +16 on)
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82133AE8, motion_sensor_update, {
    constexpr uint32_t kQuarterTurn = 0x82000A90;  // 1.5707964
    constexpr int32_t kMostPoints = 16, kMostPlaces = 20;
    const uint32_t sensor = ctx.r3.u32, places = ctx.r4.u32, user = Load32(sensor + 3248);
    uint32_t unit = kNone;
    if (user != kNone)
        unit = Load32(TlsSlot(ctx, tls::kPlayerMappingGlobals) + (user + 50) * 4);
    if (unit == kNone)
        return unit;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 144);
    const uint32_t head = frame.Address(0), spot = frame.Address(16);
    Call(ctx, base, object_get_head_position, unit, head);
    // The next picture takes the place of the oldest one
    const int32_t picture = int32_t(Load32(sensor + 3252) + 1) % 10;
    // The sensor turns with the player's view, so that what is in front of them is at the top
    const double turn = -Single(Real(TlsSlot(ctx, tls::kPlayerControlGlobals) + (user + 9) * 108) + Real(kQuarterTurn));
    ctx.f1.f64 = turn;
    Call(ctx, base, math_sine);
    const double sine = Single(ctx.f1.f64);
    ctx.f1.f64 = turn;
    uint32_t result = Call(ctx, base, math_cosine);
    const double cosine = Single(ctx.f1.f64);
    const auto SetTurn = [&] {
        ctx.f1.f64 = sine;
        ctx.f2.f64 = cosine;
    };
    // Nothing is in it yet, and the list of special places is made again too
    const uint32_t points = sensor + uint32_t(picture) * 260 + 240;
    Store32(points, 0);
    Store32(sensor + 3244, 0);

    // Special places, such as the hill
    for (uint32_t i = 0; i < uint32_t(kMostPlaces); ++i)
    {
        const uint32_t place = places + 16 + i * 112;
        const uint32_t count = Load32(sensor + 3244);
        if (Load8(place + 28) == 0 || (Load32(place) & 0x40) == 0 || int32_t(count) < 0 || int32_t(count) >= kMostPlaces)
            continue;
        SetTurn();
        result = Call(ctx, base, planar_offset_toward_radius, sensor, place + 16, sensor + count * 16 + 2840, head);
        if (True(result))
        {
            StoreFloat(sensor + (Load32(sensor + 3244) + 790) * 4, Real(place + 4));
            Store32(sensor + 3244, Load32(sensor + 3244) + 1);
        }
    }

    // Adds a point: one of the sensor's 20 things, or (-1) a marked spot
    const auto AddPoint = [&](uint32_t thing, uint32_t at) {
        SetTurn();
        result = Call(ctx, base, chud_get_radar_point, sensor, thing, points + Load32(points) * 16 + 4, head, at);
        if (!True(result))
            return false;
        Store32(points, Load32(points) + 1);
        return true;
    };
    const auto HasRoom = [&] { return int32_t(Load32(points)) < kMostPoints; };
    for (uint32_t i = 0; i < 20; ++i)
    {
        // People and other things that move, but no equipment that lies around (type 3)
        const uint32_t thing = sensor + i * 12, object = Load32(thing);
        if (object != kNone && Byte(Data(ctx, object) + 154) == 3)
            continue;
        if (!HasRoom() || !AddPoint(i, 0) || !HasRoom())
            continue;
        // Every sixth tick, the same point once more, in the form that spreads out
        const int32_t since = int32_t(Load32(thing + 8));
        if (since <= 0 || since % 6 != 0)
            continue;
        const uint32_t next = points + Load32(points) * 16;
        Store32(next + 4, Load32(next - 12));
        const uint32_t second = Load32(next - 8);
        Store8(next + 16, 7);
        Store32(next + 8, second);
        const uint32_t color = Load8(next + 1);
        Store8(next + 18, 3);
        Store8(next + 17, color);
        Store32(points, Load32(points) + 1);
    }
    // The spots that the game marked near the player
    const uint32_t marked = TlsSlot(ctx, tls::kChudGlobalData);
    const uint32_t group = Call(ctx, base, sphere_list_find, marked, head, 0u);
    result = group;
    if (group != kNone)
    {
        const int32_t count = int32_t(Load32(marked + group * 40 + 36));
        for (int32_t i = 0; i < count; ++i)
        {
            result = Call(ctx, base, restless_mark_get_place, marked, group, uint32_t(i), spot);
            if (HasRoom())
                AddPoint(kNone, spot);
        }
    }
    Store32(sensor + 3252, uint32_t(picture));
    return result;
})
