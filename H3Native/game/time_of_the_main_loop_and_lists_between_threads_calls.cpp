// The time of the main loop, the clock of the game, and lists through which the threads give each other work. A hook of ours is around
// each of these functions (see replace_behind_hook.h).
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "cseries/atomics.h"
#include "cseries/whole_numbers.h"
#include "game/game_state_layout.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "replace_behind_hook.h"

#include <bit>
#include <cmath>
#include <cstdint>

H3_GAME_FUNCTION(82080000, button_messages_receive);
H3_GAME_FUNCTION(82080278, round_notes_hand_over);
H3_GAME_FUNCTION(82080608, system_milliseconds);
H3_GAME_FUNCTION(82080668, game_time_paused);
H3_GAME_FUNCTION(820807A0, game_is_playback);
H3_GAME_FUNCTION(82081708, wait_for_object);
H3_GAME_FUNCTION(820846A8, lock_take);
H3_GAME_FUNCTION(82088800, game_option_pair_value);
H3_GAME_FUNCTION(82088BD8, resource_list_hold);
H3_GAME_FUNCTION(82088DF8, upload_buffer_end_use);
H3_GAME_FUNCTION(8208E310, XMPGetPlaybackController);
H3_GAME_FUNCTION(82095DB8, time_get_seconds);
H3_GAME_FUNCTION(820D04C8, data_next_handle);
H3_GAME_FUNCTION(820F6A10, impact_make_effect_places);
H3_GAME_FUNCTION(820F6DD8, effect_make);
H3_GAME_FUNCTION(820F83A8, sound_start_at_place);
H3_GAME_FUNCTION(8212C610, observers_publish);
H3_GAME_FUNCTION(82142558, frame_end);
H3_GAME_FUNCTION(8219A168, pass_collect_level_numbers);
H3_GAME_FUNCTION(821A8248, display_refresh_rate_get);
H3_GAME_FUNCTION(821C1DD8, wait_list_enter);
H3_GAME_FUNCTION(821D5488, buffer_end_use);
H3_GAME_FUNCTION(821D5CF0, listeners_call_all);
H3_GAME_FUNCTION(821D5D50, buffer_queue_tell_listeners);
H3_GAME_FUNCTION(821D7098, game_time_set_speed);
H3_GAME_FUNCTION(821D7148, game_time_update_pauses);
H3_GAME_FUNCTION(821E1D88, session_ticks_left);
H3_GAME_FUNCTION(821EC7B0, data_next_index);
H3_GAME_FUNCTION(821F62D0, sound_data_load);
H3_GAME_FUNCTION(821FDA88, sound_begin);
H3_GAME_FUNCTION(82202A50, observer_add_shaking);
H3_GAME_FUNCTION(82202FA8, following_camera_update);
H3_GAME_FUNCTION(82203438, observer_take_command);
H3_GAME_FUNCTION(82203708, observer_make_curves);
H3_GAME_FUNCTION(82203950, screen_swings_step);
H3_GAME_FUNCTION(82203B00, camera_transition_update_speeds);
H3_GAME_FUNCTION(82203D10, camera_glide);
H3_GAME_FUNCTION(822041E8, camera_state_get_difference);
H3_GAME_FUNCTION(82204478, view_update_camera);
H3_GAME_FUNCTION(8220D0E0, threads_carry_out_requests);
H3_GAME_FUNCTION(823685A0, cloth_must_move);
H3_GAME_FUNCTION(82368838, cloth_delete_on_old_body);
H3_GAME_FUNCTION(82368BF8, cloth_find_normals);
H3_GAME_FUNCTION(82368E98, cloth_update_points);
H3_GAME_FUNCTION(82369298, cloth_push_out_of_balls);
H3_GAME_FUNCTION(82369CC0, cloth_apply_wind);
H3_GAME_FUNCTION(8236A418, leaf_system_is_visible);
H3_GAME_FUNCTION(8236A5D8, leaf_system_draw);
H3_GAME_FUNCTION(8239F290, simulation_world_flag_get);
H3_GAME_FUNCTION(823BD380, simulation_get_ticks_to_play);
H3_GAME_FUNCTION(8258E090, memory_copy);
H3_GAME_FUNCTION(8258E5C0, memory_fill);  // memset
H3_GAME_FUNCTION(82590950, game_rand);
H3_GAME_FUNCTION(8259F9E0, InterlockedPushEntrySList);
PPC_EXTERN_FUNC(__imp__InterlockedFlushSList);  // the console's own
PPC_EXTERN_FUNC(__imp__InterlockedPopEntrySList);  // the console's own

namespace
{
    using namespace h3::native::objects::call_helpers;
    namespace objects = h3::native::objects;
    namespace tls = h3::native::game::tls;  // the list of each thread: where the parts of the game's state are
    namespace ppc = h3::native::cseries::ppc;
    using namespace h3::native::cseries::whole_numbers;
    using namespace h3::native::cseries::atomics;
    using h3::native::Call;
    using h3::native::GuestFrame;
    using objects::Load16;
    using objects::Load32;
    using objects::Load8;
    using objects::Single;
    using objects::TlsSlot;

    // Where the addresses of some of the game's tables are in the thread's list
    // the state of the main loop: +4 the tick, +8 the milliseconds, +16 how many pictures were shown, +24 the same at the start, +32
    // when this one is due
    // {+0 how many seconds a round takes, then for each user 968 bytes, .., +3876 (byte) not to be handed on this time}

    // Places in the game's memory
    constexpr uint32_t kTen = 0x82022850;  // 10
    constexpr uint32_t kFive = 0x82024264;  // 5
    constexpr uint32_t kTwo = 0x820242D8;  // 2
    constexpr uint32_t kNobody = 0x82029720;  // a description of who has done something, 12 bytes: nobody
    constexpr uint32_t kSlowest = 0x820334A8;  // 0.01
    // what loads the data of the level: {.., +40 -1 = nothing is loaded, .., +176236 and +176244 what each thread holds, +176252 a lock,
    // +176260 the list}
    constexpr uint32_t kDataLoader = 0x8274B8A0;
    constexpr uint32_t kMapTrees = 0x827CF608;  // for both threads 64 addresses: how to search in each piece of the level
    constexpr uint32_t kSoundsFadeAtStart = 0x827E3631;  // (byte) 1 if the classes of sounds have to get loud slowly at the start of a map
    // {.., +68 the pieces of data for sounds, 40 bytes each: +2 how many use it, .., +28 what has become of it: 0 failed, 1 there, 2 on
    // its way}
    constexpr uint32_t kSoundPieces = 0x827E3634;
    // {.., +68 the present round, .., +112 the pages: 24 bytes each, +20 when it was used last}
    constexpr uint32_t kSoundPageCache = 0x827E363C;
    constexpr uint32_t kSimulation = 0x82808560;  // (byte) 1 while the simulation is there
    // what this console knows about all consoles of the game: {.., +8 its kind, 0 = only this console}
    constexpr uint32_t kSimulationWorld = 0x82808574;
    constexpr uint32_t kChipUser = 0x82948F68;  // who may use the graphics chip: 0 nobody has it, 1 the main thread, 2 always the main one
    constexpr uint32_t kPictureWasShown = 0x8294A370;  // a signal of the system for that
    // states that one thread writes and another one reads, 3208 bytes each: {.., +88 the buffer with the newest one}
    constexpr uint32_t kHeldStates = 0x8294A504;
    constexpr uint32_t kFilmSpeed = 0x8295E5AC;  // how fast a saved film plays
    constexpr uint32_t kSoundsToStart = 0x829E6C40;  // a list for several threads: sounds that wait to be started
    constexpr uint32_t kSoundsToStartFree = 0x829E6C48;  // .. and its entries that aren't used
    constexpr uint32_t kHitNotes = 0x82A33F60;  // a list for several threads: hits that wait for their effects
    constexpr uint32_t kHitNotesFree = 0x82A33F68;  // .. and its entries that aren't used
    constexpr uint32_t kDeviceThread = 0x830E9FD4;  // which thread may use the graphics device now, or -1
    constexpr uint32_t kPicturesShown = 0x830EA118;  // how many pictures the television has shown, 64 bits

    // Does a level run, which isn't being taken away?
    bool GameRuns(PPCContext& ctx, uint8_t* base)
    {
        const uint32_t game = TlsSlot(ctx, kGame);
        return game != 0 && Load8(game + 63520) != 0 && Load8(game) == 0 && Load8(game + 1) != 0;
    }

    struct TicksToPlay
    {
        uint32_t most;     // no more than so many
        bool followsHost;  // another console leads the game, and this one must keep up with it
    };

    // How many ticks can be played, if the clock doesn't decide that alone: in a game with other consoles, and in a saved film
    TicksToPlay FindTicksToPlay(PPCContext& ctx, uint8_t* base, GuestFrame& frame)
    {
        const uint32_t follows = frame.Address(0), ticksOfFilm = frame.Address(8);
        TicksToPlay answer{ 0x7FFFFFFF, false };
        Store8(follows, 0);
        const uint32_t world = Load32(kSimulationWorld);
        if (Load8(kSimulation) != 0 && Load32(world + 8) != 0)
        {
            answer.most = 0;
            if (!True(Call(ctx, base, simulation_world_flag_get, world)))
            {
                answer.most = Call(ctx, base, simulation_get_ticks_to_play, world, follows, 0u);
                answer.followsHost = Load8(follows) != 0;
            }
        }
        Store32(ticksOfFilm, 0);
        if (True(Call(ctx, base, session_ticks_left, ticksOfFilm)) && int32_t(answer.most) > int32_t(Load32(ticksOfFilm)))
            answer.most = Load32(ticksOfFilm);
        return answer;
    }

    // Takes everything out of a list to which other threads add. The newest entry is the first one there, but the oldest has to be dealt
    // with first: this turns the order around. Each entry begins with the address of the next one.
    uint32_t TakeAllOldestFirst(PPCContext& ctx, uint8_t* base, uint32_t list)
    {
        uint32_t entry = Call(ctx, base, __imp__InterlockedFlushSList, list), oldest = 0;
        Barrier();
        while (entry != 0)
        {
            const uint32_t next = Load32(entry);
            Store32(entry, oldest);
            oldest = entry;
            entry = next;
        }
        return oldest;
    }

    // The handle of the next element that is in use in a table, or kNone after the last one
    uint32_t NextHandle(PPCContext& ctx, uint8_t* base, uint32_t table, uint32_t handle)
    {
        constexpr uint32_t kElementSize = 36, kElements = 68;
        const uint32_t index = Call(ctx, base, data_next_index, table, uint32_t(uint16_t(handle + 1)));
        return index == kNone ? kNone : Load16(Load32(table + kElements) + Load32(table + kElementSize) * index) << 16 | index;
    }
}

// Waits until the next picture may be calculated, and gives how many seconds have passed since the last time. The seconds are counted in
// pictures that the television has shown, not with a clock. Our hook (tick_rate.cpp) gives always the length of one tick when films are
// compared, so that they don't depend on the speed of the PC.
//   Out: f1 = how many seconds, 0 to 10
// (name unconfirmed)
H3_REPLACE_BEHIND_HOOK_DOUBLE(82088640, main_loop_wait_for_picture, {
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 112);
    // The console counts milliseconds with 32 bits, which begin again after 49 days. The loop keeps 64 of them
    const uint32_t clock = Call(ctx, base, system_milliseconds);
    const uint64_t before = Load64(TlsSlot(ctx, tls::kMainTiming) + 8);
    uint64_t milliseconds = (before >> 32) << 32 | clock;
    if (int64_t(milliseconds) < int64_t(before))
        milliseconds += uint64_t(1) << 32;
    const uint64_t shownAtStart = Load64(kPicturesShown);
    Barrier();
    const uint32_t tick = GameRuns(ctx, base) ? Load32(TlsSlot(ctx, kGameTime) + 12) : 0;

    // Wait until the television has shown another picture since the last round, unless a setting says not to wait
    const uint64_t shownLast = Load64(TlsSlot(ctx, tls::kMainTiming) + 16);
    uint64_t shown = shownAtStart;
    while (True(Call(ctx, base, game_option_pair_value)) && int64_t(shown) < int64_t(shownLast + 1))
    {
        Call(ctx, base, round_notes_hand_over);
        const uint32_t signal = Load32(kPictureWasShown);
        if (signal != 0)
            Call(ctx, base, wait_for_object, signal, kNone, 0u);
        shown = Load64(kPicturesShown);
        Barrier();
    }
    const uint64_t due = shown + (Load32(kChipUser) == 0 ? 2 : 4);

    // Never less than 0 seconds, and no more than 10: after a long stop the game shouldn't run ahead
    const uint64_t passed = shown - Load64(TlsSlot(ctx, tls::kMainTiming) + 16);
    const uint32_t perSecond = Call(ctx, base, display_refresh_rate_get);
    // The television shows a fixed number of pictures in each second: so many have passed, so much time was it
    const double seconds = Single(Single(double(int64_t(passed))) / ToReal(perSecond));
    double answer = 0;
    if (seconds > answer)
        answer = seconds < Real(kTen) ? seconds : Real(kTen);

    // Keep the times for the next round
    const uint32_t state = TlsSlot(ctx, tls::kMainTiming);
    Store32(state + 4, tick);
    Store64(state + 8, milliseconds);
    Store64(state + 16, shown);
    Store64(state + 32, due);
    Store64(state + 24, shownAtStart);
    return answer;
})

// Moves the clock of the game on, once in each round of the main loop: says how many ticks have to be played now. What is left over of a
// tick is kept for the next round. In a game with other consoles, and in a saved film, there can only be as many ticks as have arrived.
// Our hook (tick_rate.cpp) is the place where a round of the main loop begins for the tests, and makes each round exactly one tick long
// when films are compared.
//   In:  f1 seconds: how much time has passed
//        r4 secondsOut: gets how much time passes in the game, or 0 if that isn't wanted
//        r5 ticksOut: gets how many ticks have to be played, or 0 if that isn't wanted
//   Out: r3 = 1 if the game goes on, 0 if it stands still
// (name unconfirmed)
H3_REPLACE_BEHIND_HOOK_INT(820983E0, game_time_update, {
    const double seconds = ctx.f1.f64;
    const uint32_t secondsOut = ctx.r4.u32, ticksOut = ctx.r5.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 128);
    Call(ctx, base, game_time_update_pauses);
    if (True(Call(ctx, base, game_is_playback)))
        StoreFloat(TlsSlot(ctx, kGameTime) + 16, Real(kFilmSpeed));
    const uint32_t time = TlsSlot(ctx, kGameTime);

    // The speed of the game may be on its way to another one: +24 for how long already, +28 how long that takes, +32 from, +36 to
    if (GameRuns(ctx, base) && Real(time + 28) > 0)
    {
        const double since = Single(Real(time + 24) + seconds);
        StoreFloat(time + 24, since);
        const double takes = Real(time + 28);
        if (since < takes)
        {
            const double part = Single(since / takes);
            ctx.f1.f64 = Single(Single(1 - part) * Real(time + 32) + Single(Real(time + 36) * part));
            Call(ctx, base, game_time_set_speed);
        }
        else
        {
            ctx.f1.f64 = Real(time + 36);
            Call(ctx, base, game_time_set_speed);
            StoreFloat(time + 28, 0);
        }
    }

    uint32_t ticks = 0;
    double leftOver = 0, gameSeconds = 0;
    const bool goesOn = GameRuns(ctx, base) && !True(Call(ctx, base, game_time_paused)) && Real(time + 16) > 0;
    if (goesOn)
    {
        const uint32_t scene = TlsSlot(ctx, tls::kCinematics);
        const bool isFilmScene = scene != 0 && Load8(scene + 5) != 0;
        // At most as many ticks as five seconds have. In a game that several consoles play (kinds 2 to 5) and in films it depends on what
        // is there
        TicksToPlay toPlay{ SignedShort(time + 4) * 5, false };
        const uint32_t kind = Signed8(Load8(TlsSlot(ctx, kGame) + 20));
        if (kind - 2 <= 3 || True(Call(ctx, base, game_is_playback)))
            toPlay = FindTicksToPlay(ctx, base, frame);
        // A slow console doesn't try to catch up everything at once: two ticks, or more if the game runs faster than usual
        if (!toPlay.followsHost && !isFilmScene)
        {
            const double speed = Real(time + 16);
            double atMost = 1;
            if (speed > atMost)
                atMost = speed < Real(kFive) ? speed : Real(kFive);
            const uint32_t limit = ToWhole(Single(atMost * Real(kTwo) + Real(kHalf)));
            if (int32_t(toPlay.most) > int32_t(limit))
                toPlay.most = limit;
        }

        // As many whole ticks as fit into the time
        gameSeconds = Single(Real(time + 16) * seconds);
        const double exactTicks = Single(ToReal(SignedShort(time + 4)) * gameSeconds + Real(time + 20));
        ticks = ToWhole(exactTicks);
        // Too many, or not in step with the host (which should be one tick ahead): then the other number counts, and nothing is left over
        const bool isOther = toPlay.followsHost ? int64_t(int32_t(ticks)) + 1 != int32_t(toPlay.most)
            : int32_t(ticks) > int32_t(toPlay.most);
        if (isOther)
        {
            ticks = toPlay.most;
            gameSeconds = Single(Real(time + 8) * ToReal(ticks));
        }
        else
            leftOver = Single(exactTicks - ToReal(ticks));
    }
    StoreFloat(TlsSlot(ctx, kGameTime) + 20, leftOver);
    if (secondsOut != 0)
        StoreFloat(secondsOut, gameSeconds);
    if (ticksOut != 0)
        Store32(ticksOut, ticks);
    return goesOn ? 1u : 0u;
})

// Starts the clock of the game for a new map: no tick yet, and the usual speed. How many ticks a second has comes from the options of
// the game. Our hook (tick_rate.cpp) puts the number there that the user has chosen, 60 for example, while this runs.
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_BEHIND_HOOK_INT(821D6F30, game_time_begin, {
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 32);
    // Begin with everything 0
    Call(ctx, base, memory_fill, TlsSlot(ctx, kGameTime), 0u, 44u);
    const uint32_t time = TlsSlot(ctx, kGameTime), ticksPerSecond = Load16(TlsSlot(ctx, kGame) + 22);
    Store16(time + 4, ticksPerSecond);
    StoreFloat(time + 8, Single(1 / ToReal(Signed16(ticksPerSecond))));
    StoreFloat(time + 16, 1);
    Store8(time, 1);
    return time;
})

// Lets the game run slower or faster. A tick then stands for another part of a second: with half the speed there are twice as many ticks
// in each. The speed that comes out is noted, because only whole ticks are possible. Our hook (tick_rate.cpp) puts the number of ticks
// there that the user has chosen while this runs.
//   In:  f1 speed: 1 is the usual one; at least 0.01
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_BEHIND_HOOK_INT(821D7098, game_time_set_speed, {
    const double speed = ctx.f1.f64;
    ppc::FlushModeOff flushModeOff(ctx);
    // Not slower than a hundredth of the usual speed
    const double chosen = speed > Real(kSlowest) ? speed : Real(kSlowest);
    const uint32_t time = TlsSlot(ctx, kGameTime);
    const double usualTicks = ToReal(SignedShort(TlsSlot(ctx, kGame) + 22));
    // How many ticks that is in a second. The half makes it the nearest whole number
    const uint32_t wholeTicks = ToWhole(Single(Single(usualTicks / chosen) + Real(kHalf)));
    Store16(time + 4, wholeTicks);
    // Keep how long a tick is now, and which speed came out
    const double ticks = ToReal(wholeTicks);
    StoreFloat(time + 8, Single(1 / ticks));
    StoreFloat(time + 16, Single(usualTicks / ticks));
    return ctx.r3.u32;
})

// Makes a number that is different each time, to begin a row of random numbers with: out of the clock, the date and the usual random
// numbers. Our hook (random_seed.cpp) can give numbers instead that are the same in each run, for tests.
//   Out: r3 = the number
// (name unconfirmed)
H3_REPLACE_BEHIND_HOOK_INT(821F6C58, random_seed_make, {
    GuestFrame frame(ctx, base, 32);
    const uint32_t milliseconds = Call(ctx, base, system_milliseconds);
    const uint32_t date = Call(ctx, base, time_get_seconds, 0u);
    return Call(ctx, base, game_rand) ^ date ^ milliseconds;
})

// Moves the cameras of all users who play here, once in each round of the main loop. Our hook (tick_rate.cpp) clears what is left of a
// camera's last way when a level begins and films are compared.
//   In:  f1 seconds: how much time has passed
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_BEHIND_HOOK_INT(8212BCE0, observers_update, {
    const double seconds = ctx.f1.f64;
    constexpr uint32_t kUsers = 4, kCameraSize = 968;
    constexpr uint32_t kIsUpdated = 248, kCommand = 8, kWaysLeft = 204, kWays = 6, kStandsStill = 0x80;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 128);
    StoreFloat(TlsSlot(ctx, tls::kObservers), seconds);
    for (uint32_t user = 0; user < kUsers; user++)
    {
        if (Load32(TlsSlot(ctx, tls::kPlayerMappingGlobals) + 184 + user * 4) == kNone)
            continue;  // nobody plays there
        const uint32_t camera = TlsSlot(ctx, tls::kObservers) + user * kCameraSize;
        Store8(camera + kIsUpdated, 1);
        Call(ctx, base, observer_take_command, user);
        if (Real(TlsSlot(ctx, tls::kObservers)) != 0 && (Load32(Load32(camera + kCommand)) & kStandsStill) == 0)
        {
            // How far is it to where the camera should be? It goes there on a smooth curve
            Call(ctx, base, camera_state_get_difference, camera + 384, camera + 16, camera + 916);
            Call(ctx, base, observer_make_curves, user);
            Call(ctx, base, screen_swings_step, user);
            Call(ctx, base, camera_transition_update_speeds, user);
            Call(ctx, base, camera_glide, user);
            // The time that each of its values still needs
            for (uint32_t way = 0; way < kWays; way++)
            {
                const double left = Single(Real(camera + kWaysLeft + way * 4) - Real(TlsSlot(ctx, tls::kObservers)));
                StoreFloat(camera + kWaysLeft + way * 4, left > 0 ? left : 0);
            }
        }
        Call(ctx, base, view_update_camera, user, frame.Address(0));
        Call(ctx, base, observer_add_shaking, user);
        ctx.f1.f64 = seconds;
        Call(ctx, base, following_camera_update, user, frame.Address(0));
    }
    if (Load8(TlsSlot(ctx, tls::kObservers) + 3876) == 0)
        Call(ctx, base, observers_publish);
    Store8(TlsSlot(ctx, tls::kObservers) + 3876, 0);
    return ctx.r3.u32;
})

// Empties a queue to which several threads add. Our hook (tick_rate.cpp) also clears the old entries when films are compared.
//   In:  r3 queue: {how many entries, then 64 bytes of bits that say which entries are ready}
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_BEHIND_HOOK_INT(8223CB20, shared_queue_make_empty, {
    const uint32_t queue = ctx.r3.u32;
    constexpr uint32_t kWordsOfBits = 16;
    Barrier();
    // Each word is changed in one step, because other threads may look at the queue at the same time
    Exchange(base, queue, 0u);
    for (uint32_t i = 0; i < kWordsOfBits; i++)
    {
        Barrier();
        Exchange(base, queue + 4 + i * 4, 0u);
    }
    return ctx.r3.u32;
})

// Asks the console's system whether the game may play its own music, or whether the player hears their own from the console's menu.
// Our hook (tick_rate.cpp) is not about music: the sounds come through here at the right moment, and it holds back how they get louder at
// the start of a level when films are compared.
//   In:  r3 out: gets 1 if nobody else has taken over the music, else 0. It stays as it is after an error
//   Out: r3 = 0, or the number of the error
// (name unconfirmed)
H3_REPLACE_BEHIND_HOOK_INT(8208E2A8, music_game_may_play, {
    const uint32_t out = ctx.r3.u32;
    GuestFrame frame(ctx, base, 32);
    const uint32_t error = Call(ctx, base, XMPGetPlaybackController, 2u, frame.Address(0), frame.Address(4));
    if (error == 0)
        Store32(out, Load32(frame.Address(0)) == 0 && Load32(frame.Address(4)) == 0 ? 1 : 0);
    return error;
})

// Begins to play a sound at a place. Only one thread may do that. The others leave a note, and the sound begins when that thread looks
// at the notes (sound_start_waiting_ones). Our hook (effect_requests.cpp) can make this late, for tests.
//   In:  r3 sound: which sound
//        r4 place: where, and how it moves, 44 bytes
//        f1 loudness: how loud
//   Out: r3 = the playing sound, or kNone
// (name unconfirmed)
H3_REPLACE_BEHIND_HOOK_INT(820F83A8, sound_start_at_place, {
    const uint32_t sound = ctx.r3.u32, place = ctx.r4.u32;
    const double loudness = ctx.f1.f64;
    constexpr uint32_t kPlaceSize = 44;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 160);
    // How to play it (see sound_begin): the bits, 17 = it comes from a place, how loud, the place; no object, no filter, nobody who gave it
    const uint32_t how = frame.Address(0);
    Store32(how + 96, 0);
    Store8(how + 2, 0);
    Store16(how, 0);
    Call(ctx, base, memory_copy, how + 12, place, kPlaceSize);
    StoreFloat(how + 4, loudness);
    Store32(how + 8, 0);
    Store32(how + 88, 0);
    Store32(how + 84, 0);
    Store32(how + 92, 0);
    Store32(how + 80, kNone);
    Store8(how + 3, 17);
    Store32(how + 76, kNone);
    if (TlsSlot(ctx, tls::kSharedState) != 0)
        // This thread may play sounds itself
        return Call(ctx, base, sound_begin, sound, how);

    // Another thread: a note {next, +4 the sound, +8 the place, +52 how loud}. If no note is free, nothing will be heard
    const uint32_t note = Call(ctx, base, __imp__InterlockedPopEntrySList, kSoundsToStartFree);
    Barrier();
    if (note != 0)
    {
        Store32(note + 4, sound);
        Call(ctx, base, memory_copy, note + 8, place, kPlaceSize);
        StoreFloat(note + 52, loudness);
        Barrier();
        Call(ctx, base, InterlockedPushEntrySList, kSoundsToStart, note);
    }
    return kNone;
})

// Begins the sounds for which other threads have left a note (see sound_start_at_place), in the order in which they came. Before the
// hook (effect_requests.cpp) comes here it waits for the thread that draws when films are compared, so that each sound begins in the
// same tick.
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_BEHIND_HOOK_INT(821A83E8, sound_start_waiting_ones, {
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 32);
    // The buttons that other threads have noticed are heard of here, too; why at this place isn't known
    Call(ctx, base, button_messages_receive);
    // Take the whole list at once, so that others can begin a new one. Then play each sound, and give its note back
    uint32_t note = TakeAllOldestFirst(ctx, base, kSoundsToStart);
    while (note != 0)
    {
        ctx.f1.f64 = Real(note + 52);
        Call(ctx, base, sound_start_at_place, Load32(note + 4), note + 8);
        const uint32_t next = Load32(note);
        Barrier();
        Call(ctx, base, InterlockedPushEntrySList, kSoundsToStartFree, note);
        note = next;
    }
    return ctx.r3.u32;
})

// Makes the effects for hits that other threads have noted (see hit_note_add): particles that hit something, for example. The oldest
// note comes first. Before the hook (effect_requests.cpp) comes here it waits for the thread that draws when films are compared, so that
// each effect begins in the same tick.
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_BEHIND_HOOK_INT(82116310, hit_notes_make_effects, {
    // A note {next, +8 the effect's tag, +12 which object, +16 and +17 which part of it, +20 the place, +32 the way, +44 the direction of
    // the surface, +56 and +60 how strong and how large, +64 where in the level}
    constexpr uint32_t kPlaces = 7, kKnownPlaces = 112, kDescriptionSize = 112;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 384);
    uint32_t note = TakeAllOldestFirst(ctx, base, kHitNotes);
    while (note != 0)
    {
        // Seven directions that the effect can ask for: away from the surface, back to where it came from, ..
        Call(ctx, base, impact_make_effect_places, note + 20, note + 32, note + 44, frame.Address(kKnownPlaces));

        // What is wanted (see effect_make): nothing at first, and nobody has done it
        const uint32_t wanted = frame.Address(0), object = Load32(note + 12);
        for (uint32_t at = 0; at < kDescriptionSize; at += 8)
            Store64(wanted + at, 0);
        Store32(wanted + 4, Load32(note + 8));
        Store32(wanted + 8, kNone);
        Copy(wanted + 12, kNobody, 12);
        Store32(wanted + 28, object);
        Store16(wanted + 32, kNone);
        Store16(wanted + 34, kNone);
        Store32(wanted + 40, frame.Address(kKnownPlaces));
        Store32(wanted + 44, kPlaces);
        StoreFloat(wanted + 76, Real(note + 56));
        StoreFloat(wanted + 80, Real(note + 60));
        Store32(wanted + 96, kNone);
        Store32(wanted + 100, Load32(note + 64));
        if (object != kNone)
        {
            Store8(wanted + 64, Load8(note + 16));
            Store8(wanted + 68, Load8(note + 17));
        }
        Call(ctx, base, effect_make, wanted);

        const uint32_t next = Load32(note);
        Barrier();
        Call(ctx, base, InterlockedPushEntrySList, kHitNotesFree, note);
        note = next;
    }
    return ctx.r3.u32;
})

// Adds the time that has passed in the main loop to what the drawing knows, and ends a picture. Our hook (cloth_wind.cpp) can write down
// who calls this and when, for tests.
//   In:  r3 showsPicture: 1 if a picture was drawn, which shall be shown now
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_BEHIND_HOOK_INT(821A8480, draw_times_update, {
    const uint32_t showsPicture = ctx.r3.u32;
    // Both tables: {which tick, +4, +8 and +12 seconds, counted in three ways, +16 ..}
    ppc::FlushModeOff flushModeOff(ctx);
    const uint32_t all = TlsSlot(ctx, tls::kRenderTiming), now = TlsSlot(ctx, tls::kGameStateTiming);
    const double first = Real(all + 4), second = Real(all + 8), third = Real(all + 12);
    Store32(all, Load32(now));
    StoreFloat(all + 4, Single(Real(now + 4) + first));
    StoreFloat(all + 8, Single(Real(now + 8) + second));
    StoreFloat(all + 12, Single(Real(now + 12) + third));
    Store32(all + 16, Load32(now + 16));
    // Only the thread that has the graphics device can show a picture
    if (True(showsPicture) && Load32(kDeviceThread) == TlsSlot(ctx, tls::kThreadIndex))
        return Call(ctx, base, frame_end);
    return Call(ctx, base, threads_carry_out_requests);
})

// Before a picture is drawn: this thread takes hold of the loaded data of the level, so that nothing of it is given up while it is
// needed. Our hook (effect_requests.cpp) counts the pictures that are being drawn.
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_BEHIND_HOOK_INT(821B4220, picture_begin_body, {
    GuestFrame frame(ctx, base, 32);
    const uint32_t loader = Load32(kDataLoader);
    // Only if a level is loaded at all
    if (Load32(loader + 40) != kNone)
    {
        Call(ctx, base, wait_list_enter, Load32(loader + 176252));
        // Note for this thread what it holds, so that it can be let go after the picture
        const uint32_t heldByThreads = Load32(loader + 176244);
        const uint32_t held = Call(ctx, base, resource_list_hold, Load32(loader + 176260));
        const uint32_t thread = TlsSlot(ctx, tls::kThreadIndex);
        Store32(heldByThreads + thread * 4, held);
        Store32(Load32(loader + 176236) + thread * 4, 1);
    }
    return Call(ctx, base, pass_collect_level_numbers, TlsSlot(ctx, tls::kThreadIndex));
})

// After a picture was drawn: this thread doesn't need the loaded data of the level any more. Our hook (effect_requests.cpp) counts the
// pictures that are being drawn.
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_BEHIND_HOOK_INT(821B4298, picture_end_body, {
    constexpr uint32_t kTreesBytes = 256;
    GuestFrame frame(ctx, base, 16);
    // Begin with everything 0
    Call(ctx, base, memory_fill, kMapTrees + TlsSlot(ctx, tls::kThreadIndex) * kTreesBytes, 0u, kTreesBytes);
    const uint32_t loader = Load32(kDataLoader);
    if (Load32(loader + 40) == kNone)
        return 0;
    return Call(ctx, base, upload_buffer_end_use, loader + 176160, 1u);
})

// Takes the next buffer out of a queue that another thread fills: for pictures that wait to be drawn, for example. Whoever takes it
// holds the lock of the buffer. Our hook (effect_requests.cpp) counts the pictures that the drawing thread has taken but not finished.
//   In:  r3 queue: {1 while somebody takes, .., +12 the places, 16 bytes each: {1 = it is full, .., +8 the buffer}, .., +72 how many
//          were taken, +76 where to read next, .., +108 how many places}
//   Out: r3 = the data in the buffer, or 0 if nothing is ready
// (name unconfirmed)
H3_REPLACE_BEHIND_HOOK_INT(821D5A08, buffer_queue_take, {
    const uint32_t queue = ctx.r3.u32;
    GuestFrame frame(ctx, base, 48);
    const uint32_t place = queue + 12 + Remainder(Load32(queue + 76), Load32(queue + 108)) * 16;
    const uint32_t buffer = Load32(place + 8), lock = Load32(buffer + 8);
    if (lock != kNone)
        // From here on, no other thread may change it
        Call(ctx, base, lock_take, lock);
    const uint32_t data = Load32(buffer + 12);
    Store32(buffer + 20, TlsSlot(ctx, tls::kThreadIndex));
    if (data == 0)
        return data;
    Exchange(base, queue, 1u);
    Barrier();
    if (Exchange(base, place, 0u) == 0)
    {
        // Nobody has filled it yet: give it back
        Exchange(base, queue, 0u);
        Call(ctx, base, buffer_end_use, Load32(place + 8));
        return 0;
    }
    Add(base, queue + 72, 1);
    Barrier();
    Exchange(base, place, 0u);
    Call(ctx, base, listeners_call_all, queue, data);
    return data;
})

// Takes hold of the newest copy of a state that another thread writes, so that this thread can read it. The address of the copy comes
// into the list of this thread. Our hook (effect_requests.cpp) sees here that the drawing thread is done with a picture.
//   In:  r3 which: which state
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_BEHIND_HOOK_INT(821D6C70, restricted_region_lock, {
    const uint32_t which = ctx.r3.u32;
    constexpr uint32_t kStateSize = 3208, kFirstSlot = 48;
    GuestFrame frame(ctx, base, 48);
    const uint32_t state = kHeldStates + which * kStateSize;
    const uint32_t buffer = Load32(state + 88), lock = Load32(buffer + 8);
    if (lock != kNone)
        // From here on, no other thread may change it
        Call(ctx, base, lock_take, lock);
    const uint32_t data = Load32(buffer + 12);
    Store32(buffer + 20, TlsSlot(ctx, tls::kThreadIndex));
    Call(ctx, base, listeners_call_all, state, data);
    Store32(Load32(ctx.r13.u32) + kFirstSlot + which * 4, data);
    return ctx.r3.u32;
})

// Lets go of a state that this thread has held (see restricted_region_lock). Our hook (effect_requests.cpp) sees here that the drawing thread
// is done with a picture.
//   In:  r3 which: which state
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_BEHIND_HOOK_INT(821D6D48, restricted_region_unlock, {
    const uint32_t which = ctx.r3.u32;
    constexpr uint32_t kStateSize = 3208, kFirstSlot = 48;
    GuestFrame frame(ctx, base, 16);
    Store32(Load32(ctx.r13.u32) + kFirstSlot + which * 4, 0);
    const uint32_t state = kHeldStates + which * kStateSize;
    Call(ctx, base, buffer_queue_tell_listeners, state);
    return Call(ctx, base, buffer_end_use, Load32(state + 88));
})

// Asks whether the data of a sound is loaded, and begins to load it if that is wanted. Our hook (resource_wait.cpp) can wait for the
// data here, for tests, so that a sound begins in the same tick each time.
//   In:  r3 tag: the sound's tag, or kNone
//        r4 entry: which data {where in the file, or kNone, .., +8 its place in the store, or kNone}
//        r5 how: bits: 1 load it if it isn't there, 2 it is needed from now on, so keep it
//   Out: r3 = bits: 1 it isn't there yet, 2 it is there, 4 it is kept, 8 it couldn't be loaded
// (name unconfirmed)
H3_REPLACE_BEHIND_HOOK_INT(820FAA18, sound_data_request, {
    const uint32_t tag = ctx.r3.u32, entry = ctx.r4.u32, how = ctx.r5.u32;
    enum : uint32_t { kLoadIt = 1, kKeepIt = 2 };
    enum : uint32_t { kNotYet = 1, kIsThere = 2, kIsKept = 4, kHasFailed = 8 };
    GuestFrame frame(ctx, base, 48);
    const uint32_t failed = frame.Address(0);
    Store8(failed, 0);
    if (Load32(entry) != kNone && Load32(entry + 8) == kNone && tag != kNone && (how & kLoadIt) != 0)
        Call(ctx, base, sound_data_load, tag, entry, failed);
    uint32_t answer = 0;
    if (Load32(entry + 8) != kNone)
    {
        // Note that it was used in this round, so that something older has to make room first
        const auto Index = [&] { return uint32_t(uint16_t(Load32(entry + 8))); };  // without the mark that says whose place it is
        const uint32_t cache = Load32(kSoundPageCache);
        Store32(Load32(Load32(cache + 112) + 68) + Index() * 24 + 20, Load32(cache + 68));
        // What has become of it? Another thread loads it, and can change that at any time
        const uint32_t piece = Load32(Load32(kSoundPieces) + 68) + Index() * 40;
        const uint32_t state = Load32(piece + 28);
        Barrier();
        if (state == 1)
            answer |= kIsThere;
        const uint32_t stateNow = Load32(piece + 28);
        Barrier();
        if (stateNow == 0)
            answer |= kHasFailed;
        if ((how & kKeepIt) != 0)
        {
            Store8(piece + 2, Load8(piece + 2) + 1);
            answer |= kIsKept;
        }
    }
    if ((answer & (kIsThere | kHasFailed)) == 0 && Load32(entry + 8) != kNone)
        answer |= kNotYet;
    return Load8(failed) != 0 ? answer | kHasFailed : answer;
})

// Makes all classes of sounds silent for a new map; they get louder after that. Our hook (tick_rate.cpp) holds that back until the level
// starts when films are compared.
//   Out: r3 is a leftover, which nobody uses
H3_REPLACE_BEHIND_HOOK_INT(821FAFE8, sound_classes_initialize_for_new_map, {
    // For each class: five numbers of ticks, five times and five values between which it changes
    constexpr uint32_t kClasses = 54, kClassSize = 68, kValues = 5;
    ppc::FlushModeOff flushModeOff(ctx);
    Store8(kSoundsFadeAtStart, 1);
    for (uint32_t i = 0; i < kClasses; i++)
        for (uint32_t value = 0; value < kValues; value++)
        {
            const uint32_t at = TlsSlot(ctx, tls::kSoundClasses) + i * kClassSize + value * 4;
            StoreFloat(at + 40, 0);
            Store32(at + 20, 0);
            Store32(at, 0);
        }
    return ctx.r3.u32;
})

// Moves all pieces of cloth that have to move in this tick: flags and curtains. Our hook (cloth_wind.cpp) can write down when that
// happens, for tests.
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_BEHIND_HOOK_INT(82126CE0, cloths_update, {
    constexpr uint32_t kClothSize = 5892, kLastTick = 5888;
    GuestFrame frame(ctx, base, 48);
    for (uint32_t cloth = Call(ctx, base, data_next_handle, TlsSlot(ctx, tls::kCloth), kNone); cloth != kNone; )
    {
        // Cloth that is far away from all players moves only every few ticks (see cloth_must_move)
        if (True(Call(ctx, base, cloth_must_move, cloth)))
        {
            Call(ctx, base, cloth_update_points, cloth);
            Call(ctx, base, cloth_push_out_of_balls, cloth);
            Call(ctx, base, cloth_apply_wind, cloth);
            Call(ctx, base, cloth_find_normals, cloth);
            Call(ctx, base, cloth_delete_on_old_body, cloth);
            // Note when it has moved the last time
            Store32(TlsElement(ctx, tls::kCloth, cloth, kClothSize) + kLastTick, Load32(TlsSlot(ctx, kGameTime) + 12));
        }
        cloth = NextHandle(ctx, base, TlsSlot(ctx, tls::kCloth), cloth);
    }
    return ctx.r3.u32;
})

// Draws all falling leaves that can be seen, except those that belong to something else. Our hook (leaf_systems.cpp) gives them random
// numbers of their own when films are compared.
//   In:  r3 pass: which part of the drawing this is
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_BEHIND_HOOK_INT(82175230, leaf_systems_draw, {
    const uint32_t pass = ctx.r3.u32;
    constexpr uint32_t kSystemSize = 2380;
    GuestFrame frame(ctx, base, 48);
    for (uint32_t leaves = Call(ctx, base, data_next_handle, TlsSlot(ctx, tls::kLeafSystems), kNone); leaves != kNone; )
    {
        if (Load32(TlsElement(ctx, tls::kLeafSystems, leaves, kSystemSize) + 4) == kNone
            && True(Call(ctx, base, leaf_system_is_visible, leaves))) Call(ctx, base, leaf_system_draw, leaves, pass);
        leaves = NextHandle(ctx, base, TlsSlot(ctx, tls::kLeafSystems), leaves);
    }
    return ctx.r3.u32;
})
