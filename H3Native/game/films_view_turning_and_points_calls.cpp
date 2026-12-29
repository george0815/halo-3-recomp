// Films that play in the game, how a player's camera and aim are turned and held, and the points that players of the campaign get and lose.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "game/game_state_layout.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/variables_films.h"
#include "types/variables_levels.h"
#include "types/variables_matches.h"
#include "types/variables_menus.h"

#include <atomic>
#include <bit>
#include <cmath>
#include <cstdint>

H3_GAME_FUNCTION(82084740, data_iterator_next);
H3_GAME_FUNCTION(820995C8, vector3d_from_angles);
H3_GAME_FUNCTION(8209A080, object_get_origin);
H3_GAME_FUNCTION(8209A6A8, unit_get_eye_place);
H3_GAME_FUNCTION(8209B308, vector3d_normalize);
H3_GAME_FUNCTION(8209C9F8, teams_are_enemies);
H3_GAME_FUNCTION(8209CA90, teams_are_allied);
H3_GAME_FUNCTION(8209CB80, object_get_velocities);
H3_GAME_FUNCTION(8209FBF0, matrix4x3_inverse_transform_vector);
H3_GAME_FUNCTION(8209FF18, object_early_mover_transform_point);
H3_GAME_FUNCTION(820A0738, unit_get_camera_info);
H3_GAME_FUNCTION(820A1B48, object_get_orientation);
H3_GAME_FUNCTION(820AC748, object_try_and_get_and_verify_type);
H3_GAME_FUNCTION(820AC7C0, datum_try_and_get);
H3_GAME_FUNCTION(820B5D30, unit_rider_in_seat);
H3_GAME_FUNCTION(820C1A90, vector3d_to_angles);
H3_GAME_FUNCTION(820ED598, matrix4x3_transform_vector);
H3_GAME_FUNCTION(820F0608, real_approach);
H3_GAME_FUNCTION(820F07D0, matrix4x3_from_forward_and_up);
H3_GAME_FUNCTION(8215FE58, resource_get_if_loaded);
H3_GAME_FUNCTION(821950C8, device_wait_for);
H3_GAME_FUNCTION(821E4640, main_request_menu);
H3_GAME_FUNCTION(821EBDA8, big_memory_release);
H3_GAME_FUNCTION(821F7700, player_controller_iterator_next);
H3_GAME_FUNCTION(8220F028, transfer_get_progress);
H3_GAME_FUNCTION(8220F0C0, film_player_end);
H3_GAME_FUNCTION(8220F220, movie_end);
H3_GAME_FUNCTION(8220F4B8, memory_forget_piece);
H3_GAME_FUNCTION(8220F578, movie_unpack_next_picture);
H3_GAME_FUNCTION(8220FF60, movie_skip_is_pressed);
H3_GAME_FUNCTION(82216BE8, unit_control_initialize);
H3_GAME_FUNCTION(822187F0, object_get_definition_extra);
H3_GAME_FUNCTION(82218940, special_letter_get_kind);
H3_GAME_FUNCTION(82218CE8, campaign_metagame_get_multiplier);
H3_GAME_FUNCTION(822192B0, campaign_scoring_add_points);
H3_GAME_FUNCTION(82219420, campaign_points_find_player);
H3_GAME_FUNCTION(822195D8, campaign_metagame_get_player);
H3_GAME_FUNCTION(822ABA70, sound_cache_count_needed);
H3_GAME_FUNCTION(822AC568, cache_release_unused);
H3_GAME_FUNCTION(822AC770, block_store_compact);
H3_GAME_FUNCTION(822AC808, block_store_finish);
H3_GAME_FUNCTION(822ACEB0, cache_memory_resize);
H3_GAME_FUNCTION(82327AB0, unit_find_driver_seat);
H3_GAME_FUNCTION(82327B38, unit_seat_test_flag);
H3_GAME_FUNCTION(8247A790, scoring_add_line);
H3_GAME_FUNCTION(8258E5C0, memory_fill);  // memset
H3_GAME_FUNCTION(8259F738, XEnableScreenSaver);
H3_GAME_FUNCTION(826F35C8, XMPRestoreBackgroundMusic);
H3_GAME_FUNCTION(82710578, BinkSetVolume);
H3_GAME_FUNCTION(82711240, BinkClose);

namespace
{
    using namespace h3::native::objects::call_helpers;
    using namespace h3::native::vars;
    namespace objects = h3::native::objects;
    namespace tls = h3::native::game::tls;  // the list of each thread: where the parts of the game's state are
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

    // The film that plays {(byte) is it ready, +1 (byte) is there one, .., +4 (byte) may it be skipped, .., +12 a sound's tag, +16 where
    // that sound's memory is, .., +24 a key of it, +32 bits, .., +312 the player: +1 (byte) does it fade out, +4 since when, +8 how loud,
    // +12 is it over, .., +44 the decoder}
    constexpr uint32_t kPlayer = kMovieRuns + 312;
    constexpr uint32_t kFading = kPlayer + 1, kFadeStart = kPlayer + 4, kFadeStrength = kPlayer + 8, kIsOver = kPlayer + 12;
    constexpr uint32_t kDecoder = kPlayer + 44;
    constexpr uint32_t kIsCreature = 4099;       // kinds of objects that can be killed: one bit for each

    uint32_t KindBit(const PPCContext& ctx, uint32_t object) { return ShiftBit(Load8(ObjectEntry(ctx, object) + 3)); }

    // The object that carries all others: goes from each one to what it is attached to
    uint32_t Outermost(const PPCContext& ctx, uint32_t object)
    {
        uint32_t last = kNone;
        for (; object != kNone; object = Load32(Data(ctx, object) + 16))
            last = object;
        return last;
    }

    // The settings for points, or 0 if this isn't a level of the campaign with points {kind, +4 factors, .., +52 .., +56 points}
    uint32_t PointSettings()
    {
        const uint32_t globals = Load32(kGameGlobalsTag);
        return globals != 0 && Load32(globals + 432) == 1 ? Load32(globals + 436) : 0;
    }
    bool IsCampaign(const PPCContext& ctx) { return Load32(TlsSlot(ctx, kGame) + 16) == 1; }
    bool ArePointsOff(const PPCContext& ctx) { return (Load32(TlsSlot(ctx, tls::kCampaignScore) + 9260) & 1) != 0; }
    void CountUp(uint32_t address) { Store32(address, Load32(address) + 1); }
}

// Ends what decodes a film, and gives its memory back.
//   In:  r3 the player {.., +44 the decoder, .., +260 two pictures, 216 bytes each {memory, +4 (byte) is there one}, .., +604 two sounds}
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8220F0C0, film_player_end, {
    const uint32_t player = ctx.r3.u32;
    GuestFrame frame(ctx, base, 48);
    // No film is open
    if (Load32(player + 44) == 0)
        return player;
    // The two pictures: the chip that draws must be done with them
    for (uint32_t i = 0; i < 2; ++i)
    {
        const uint32_t picture = player + 260 + i * 216;
        if (Load8(picture + 4) != 0)
            Call(ctx, base, device_wait_for, Load32(picture));
        Call(ctx, base, memory_forget_piece, Load32(player + 604 + i * 4));
    }
    Call(ctx, base, BinkClose, Load32(player + 44));
    Store32(player + 44, 0);
    return ctx.r3.u32;
})

// Stops the film: waits for the thread that reads it, and gives everything back.
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8220F130, film_stop, {
    constexpr uint32_t kThreadWorks = kMovieRuns + 336, kThreadIsDone = kMovieRuns + 340, kMemory = kMovieRuns + 1228, kHasMemory = kMovieRuns + 1232;
    constexpr uint32_t kBuffer = kMovieRuns + 1236;
    GuestFrame frame(ctx, base, 16);
    if (Load8(kMovieRuns + 1) != 0)
    {
        // Wait for the thread
        if (Load32(kThreadWorks) != 0)
            while (Load32(kThreadIsDone) == 0)
                std::atomic_thread_fence(std::memory_order_acquire);
        // Forget everything about the film, close it, and give back its memory
        Store8(kFading, 0);
        for (const uint32_t at : {340, 336, 324, 328, 332, 344, 348, 352})
            Store32(kMovieRuns + at, 0);
        Call(ctx, base, film_player_end, kPlayer);
        Store32(kMovieRuns + 296, 0);
        if (Load32(kBuffer) != 0)
        {
            Store32(kBuffer, 0);
            Store32(kBuffer + 8, 0);
            if (Load32(kHasMemory) != 0)
            {
                Call(ctx, base, big_memory_release, 1u, Load32(kMemory));
                Store32(kMemory, 0);
                Store32(kHasMemory, 0);
            }
        }
        Store32(kMovieRuns + 32, 0);
        Store8(kMovieRuns, 0);
    }
    // The user's own music may play again
    Call(ctx, base, XMPRestoreBackgroundMusic);
    // From now on the console may darken the screen again
    return Call(ctx, base, XEnableScreenSaver, 1u);
})

// The film's step: shows the next picture when it is time, lets the player skip it (then it fades out), and stops it at the end.
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82210730, film_step, {
    // The film's bits
    constexpr uint32_t kRepeats = 1, kCanSkip = 2, kOnlyLater = 0x80, kStays = 0x100, kGameTimeCounts = 0x200, kNoButtons = 0x400;
    constexpr uint32_t kHasSound = 0x1000, kEndsLevel = 0x2000;
    constexpr uint32_t kFadeSpeed = 0x82000A0C, kLoudest = 0x8203364C, kSoonest = 0x82024264;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 128);
    // No film, or it is over
    if (Load8(kMovieRuns + 1) == 0 || Load8(kMovieRuns) == 0 || Load32(kIsOver) != 0)
        return ctx.r3.u32;
    uint32_t bits = Load32(kMovieRuns + 32);
    // Its sound must be in memory. It can have been moved since the last time: then the decoder has to know the new place
    const auto SoundIsReady = [&] {
        const uint32_t tag = Load32(kMovieRuns + 12);
        const uint32_t data = tag == kNone ? 0 : TagData(tag);
        if (data == 0)
            return false;
        // What this thread can see of the memory {.., +4 a key for each piece, 8 bytes each, .., +20 where each one is}
        const auto Seen = [&] { return Load32(Load32(Load32(kResourceStore + 8) + 0x2B074) + TlsSlot(ctx, tls::kThreadIndex) * 4); };
        const uint32_t handleAt = data + 4, handle = Load32(handleAt), seen = Seen();
        if (seen == 0 || handle == kNone || Load32(Load32(seen + 20) + (handle & 0xFFFF) * 4) == kNone)
            return false;
        const uint32_t piece = Call(ctx, base, resource_get_if_loaded, handleAt);
        if (piece == 0)
            return true;
        const uint64_t key = Load64(kMovieRuns + 24);
        if (Load64(Load32(seen + 4) + (uint32_t(key >> 15) & 0x7FFF) * 8) == key)
            return true;
        const uint32_t decoder = Load32(kDecoder), moved = Load32(piece + 12) - Load32(kMovieRuns + 16);
        for (const uint32_t at : {228, 584, 588, 592, 232, 236})
            Store32(decoder + at, Load32(decoder + at) + moved);
        Store32(kMovieRuns + 16, Load32(piece + 12));
        Store64(kMovieRuns + 24, Load64(Load32(Seen() + 4) + (Load32(handleAt) & 0xFFFF) * 8));
        bits = Load32(kMovieRuns + 32);
        return true;
    };
    if ((bits & kHasSound) != 0 && !SoundIsReady())
        return Call(ctx, base, movie_end);

    // How many pictures have gone by: counted, or taken from the game's time
    const uint32_t time = kMovieRuns + 940;
    Store32(time, ((bits & kGameTimeCounts) != 0 ? Load32(TlsSlot(ctx, kGameTime) + 12) - Load32(kMovieRuns + 8) : Load32(time)) + 1);
    const auto Seconds = [&] {
        Call(ctx, base, transfer_get_progress);
        return ctx.f1.f64;
    };
    bool isFading = Load8(kFading) != 0;
    uint32_t decoder = Load32(kDecoder);
    if (isFading)
    {
        // Quieter and darker, until nothing is left
        const double since = Single(Seconds() - Real(kFadeStart));
        const double strength = ClampToUnit(Single(-(since * Real(kFadeSpeed) - Real(kOne))));
        decoder = Load32(kDecoder);
        if (decoder != 0)
        {
            const uint32_t loudness = ToWhole(Single(strength * Real(kLoudest)));
            for (uint32_t channel = 0; channel < 3; ++channel)
            {
                Call(ctx, base, BinkSetVolume, decoder, channel, loudness);
                decoder = Load32(kDecoder);
            }
            isFading = Load8(kFading) != 0;
            bits = Load32(kMovieRuns + 32);
        }
        StoreFloat(kFadeStrength, strength);
        if (!(strength > Real(kZero)))
            Store32(kIsOver, 1);
    }
    // Does the player want to skip it?
    const auto IsSkipped = [&] {
        if ((bits & kCanSkip) == 0)
            return false;
        if ((bits & kOnlyLater) != 0 && (Load8(kMovieRuns + 4) == 0 || !(Seconds() > Real(kSoonest))))
            return false;
        if (True(Call(ctx, base, movie_skip_is_pressed)))
            return true;
        return Load8(kMenuMessages + 204) != 0 && (bits & kNoButtons) == 0;
    };
    if (IsSkipped() && !isFading)
    {
        Store8(kFading, 1);
        StoreFloat(kFadeStart, Seconds());
        if ((bits & kEndsLevel) != 0)
        {
            Call(ctx, base, main_request_menu);
            bits = Load32(kMovieRuns + 32);
        }
    }
    else if ((decoder == 0 || Load32(decoder + 12) == Load32(decoder + 8)) && (bits & kRepeats) == 0)
        Store32(kIsOver, 1);  // that was the last picture
    else
    {
        Call(ctx, base, movie_unpack_next_picture, kPlayer);
        bits = Load32(kMovieRuns + 32);
    }
    // It is over. Some films keep their last picture on the screen
    if ((bits & kStays) == 0 && Load8(kMovieRuns + 1) != 0 && Load8(kMovieRuns) != 0 && Load32(kIsOver) != 0)
        Call(ctx, base, movie_end);
    return ctx.r3.u32;
})

// Turns a player's view by what the stick says, and holds it where it may be: a seat only lets the player look to some sides, a weapon
// only up and down so far, and the game can turn it to a point.
//   In:  r3 whose, 0 to 3; f1 how far to the side; f2 how far up; f3 how much of the seat's own turning counts
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82215568, player_turn_view, {
    constexpr uint32_t kViewSize = 236, kSeatSize = 228;
    constexpr uint32_t kLowest = 0x820018E4, kHighest = 0x82000AB4;                         // how far up and down at all
    constexpr uint32_t kHalfTurn = 0x827614E0, kWholeTurn = 0x827614DC, kTurn = 0x820249C8;  // (the last two are the same number)
    constexpr uint32_t kDegrees = 0x82024FD4, kPerRight = 0x82000AD0, kUsualShare = 0x82000AD8;
    const uint32_t views = TlsSlot(ctx, tls::kPlayerControlGlobals), view = views + ctx.r3.u32 * kViewSize + 16;
    const uint32_t yawAt = view + 12, pitchAt = view + 16, lowAt = view + 184, highAt = view + 188;
    double side = ctx.f1.f64, up = ctx.f2.f64;
    const double seatShare = ctx.f3.f64;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 352);
    const uint32_t settings = Load32(Load32(kGameGlobalsTag) + 264);
    const double zero = Real(kZero), one = Real(kOne), lowest = Real(kLowest), highest = Real(kHighest), turn = Real(kTurn);
    double low = lowest, high = highest;
    // Who is seen {the object, +4 its seat, 16 bits, +8 how it aims, or 0, +12 where the eyes are, +24 what it holds}
    const uint32_t seen = frame.Address(32), angles = frame.Address(0), direction = frame.Address(16);
    const uint32_t eyes = frame.Address(64), forward = frame.Address(80), matrix = frame.Address(96);
    Call(ctx, base, unit_get_camera_info, Load32(view), seen);

    const auto Hold = [&](double value) { return !(value > lowest) ? lowest : value < highest ? value : highest; };
    const auto HoldBetween = [](double value, double least, double most) {
        const double atLeast = value > least ? value : least;
        return atLeast < most ? atLeast : most;
    };
    // The short way around between two angles
    const auto Shorter = [&](double angle) {
        const double half = Real(kHalfTurn), whole = Real(kWholeTurn);
        if (!(angle < half))
            angle = Single(angle - whole);
        if (!(angle > -half))
            angle = Single(angle + whole);
        return angle;
    };
    // Moves an angle nearer to another one, by a step at most
    const auto Approach = [&](uint32_t at, double to, double step) {
        ctx.f1.f64 = to;
        ctx.f2.f64 = step;
        Call(ctx, base, real_approach, at);
    };
    const uint32_t gameTime = TlsSlot(ctx, kGameTime);

    if (Load8(view + 216) != 0)
    {
        // The game turns the view to a point (+220), and the stick doesn't count
        constexpr uint32_t kMore = 0x82022B14, kLess = 0x82033BC0, kPerAngle = 0x820008D4, kFar = 0x82000A90;
        constexpr uint32_t kNear = 0x82029244, kPerRest = 0x82058918;
        side = up = zero;
        Copy(eyes, seen + 12, 12);
        Call(ctx, base, unit_get_eye_place, Load32(seen), eyes);
        for (uint32_t axis = 0; axis < 12; axis += 4)
            StoreFloat(direction + axis, Single(Real(view + 220 + axis) - Real(eyes + axis)));
        Call(ctx, base, vector3d_normalize, direction);
        if (!(std::fabs(ctx.f1.f64) < Real(kAlmostNothing)))
        {
            Call(ctx, base, vector3d_to_angles, angles, direction);
            const double sideLeft = Shorter(Single(Real(angles) - Real(yawAt)));
            const double upLeft = Shorter(Single(Real(angles + 4) - Real(pitchAt)));
            const double sideSize = std::fabs(sideLeft), upSize = std::fabs(upLeft);
            // Faster if there is far to go. Up and down only when it is almost there
            const double speed = Real(view + 232), more = Single(speed * Real(kMore)), less = Single(speed * Real(kLess));
            const double fastestSide = Single(Single(sideSize * Real(kPerAngle)) * more + less);
            double fastestUp = Single(Single(upSize * Real(kPerAngle)) * more + less);
            if (sideSize > Real(kFar))
                fastestUp = zero;
            else if (sideSize > Real(kNear))
                fastestUp = Single(ClampToUnit(Single(Single(sideSize - Real(kNear)) * Real(kPerRest))) * fastestUp);
            const double least = Real(kAlmostNothing), step = Real(gameTime + 8) > least ? Real(gameTime + 8) : least;
            const double perSecond = Single(one / step);
            const auto AtMost = [](double value, double most) { return value > most ? most : value; };
            side = Single(AtMost(Single(perSecond * sideSize), fastestSide) * step);
            up = Single(AtMost(Single(perSecond * upSize), fastestUp) * step);
            if (!(upLeft > zero))
                up = ppc::Neg(up);
            if (!(sideLeft > zero))
                side = ppc::Neg(side);
        }
    }
    StoreFloat(yawAt, Single(Real(yawAt) + side));

    // A seat {bits, .., +88 how many seconds, .., +180 and +184 how far to both sides}
    const uint32_t object = Load32(seen);
    const int32_t seatIndex = Short(seen + 4);
    const auto Seat = [&] {
        return Load32(TagData(Load32(Data(ctx, Load32(seen)))) + 676) + uint32_t(seatIndex) * kSeatSize;
    };
    if (seatIndex != -1)
        if (const uint32_t seat = Seat(); Real(seat + 180) != zero || Real(seat + 184) != zero)
        {
            // Measured from where the vehicle looks, or, for some seats, the part of it with the seat
            uint32_t carrier = Data(ctx, object);
            if (Load32(carrier + 16) == kNone || Load8(carrier + 20) == 0xFF || (Load32(seat) >> 26 & 1) == 0)
                carrier = Data(ctx, Outermost(ctx, object));
            Call(ctx, base, vector3d_to_angles, angles, carrier + uint32_t(Short(carrier + 316)) + 4);
            const double middle = Real(angles), last = Single(Real(seat + 184) + middle), first = Single(Real(seat + 180) + middle);
            const double yaw = Real(yawAt);
            double range = Shorter(Single(last - first));
            const double toLast = Shorter(Single(last - yaw)), fromFirst = Shorter(Single(yaw - first));
            if (range < zero)
                range = Single(range + turn);
            const auto IsInside = [&](double angle) { return !(angle < zero) && angle < range; };
            if (!IsInside(toLast) && !IsInside(fromFirst))
                StoreFloat(yawAt, std::fabs(fromFirst) < std::fabs(toLast) ? first : last);  // outside: to the nearer end
        }
    while (Real(yawAt) < zero)
        StoreFloat(yawAt, Single(Real(yawAt) + turn));
    while (Real(yawAt) > turn)
        StoreFloat(yawAt, Single(Real(yawAt) - turn));

    // How far up and down: what the seat says {bits, .., +12 where the view goes back to, +16 lowest, +20 highest, .., +36 and +40 how much
    // before the ends it is slowed, +44 how much}
    const double perRight = Real(kPerRight);
    const auto Aim = [&] { return Load32(seen + 8); };
    if (const uint32_t aim = Aim(); aim != 0)
    {
        const double rest = Real(aim + 12);
        if (Real(aim + 20) != zero || Real(aim + 16) != zero)
        {
            low = Hold(Real(aim + 16));
            high = Hold(Real(aim + 20));
        }
        if (rest != zero || Load8(view + 108) != 0)
        {
            // Back to its rest, the faster the vehicle is
            constexpr uint32_t kFastest = 0x820242D4, kPerSpeed = 0x82000B98;
            const double distance = Single(std::fabs(Single(Real(pitchAt) - rest)) * perRight);
            Call(ctx, base, object_get_origin, object, forward);
            Call(ctx, base, object_get_velocities, object, direction, 0u);
            const bool isCarried = True(Call(ctx, base, object_early_mover_transform_point, Load32(seen), forward, angles,
                frame.Address(152), 0u, 0u));
            double speed[3];
            for (uint32_t axis = 0; axis < 3; ++axis)
            {
                speed[axis] = Real(direction + axis * 4);
                if (isCarried)
                    speed[axis] = Single(speed[axis] - Real(angles + axis * 4));
            }
            double fast = Single(speed[2] * speed[2] + Single(speed[1] * speed[1]));
            fast = Single(std::sqrt(Single(speed[0] * speed[0] + fast)));
            fast = Single((fast < Real(kFastest) ? fast : Real(kFastest)) * seatShare);
            if (rest != zero)
                Approach(pitchAt, rest, Single(Single(fast * distance) * Real(kPerSpeed)));
            else
                Approach(pitchAt, rest, Single(Single(Real(settings + 92) * fast) * distance));
        }
    }
    const double degrees = Real(kDegrees);
    if (const uint32_t held = Load32(seen + 24); held != kNone)
        if (const uint32_t tag = Load32(Data(ctx, held)); tag != kNone)
            if (const uint32_t weapon = TagData(tag); Real(weapon + 1260) != zero || Real(weapon + 1264) != zero)
            {
                // The weapon narrows it
                const double weaponLow = Single(Real(weapon + 1260) * degrees), weaponHigh = Single(Real(weapon + 1264) * degrees);
                low = Hold(low > weaponLow ? low : weaponLow);
                high = Hold(high > weaponHigh ? weaponHigh : high);
            }
    if ((Load32(views) & 0x600000) != 0)
    {
        // A script says it
        low = Hold(Single(Real(views + 1408) * degrees));
        high = Hold(Single(Real(views + 1412) * degrees));
    }
    // New ends don't come at once
    double share = Real(kUsualShare);
    if (seatIndex != -1)
    {
        const double steps = Single(Real(Seat() + 88) * Single(double(Short(gameTime + 4))) + Real(kHalf));
        if (const int32_t count = int32_t(ppc::Fctiwz(steps)); count > 0)
            share = Single(one / Single(double(count)));
    }
    const double most = Single(share * turn), least = ppc::Neg(most);
    StoreFloat(lowAt, Single(HoldBetween(Single(low - Real(lowAt)), least, most) + Real(lowAt)));
    StoreFloat(highAt, Single(HoldBetween(Single(high - Real(highAt)), least, most) + Real(highAt)));
    const double wanted = Single(up + Real(pitchAt));
    StoreFloat(pitchAt, wanted);
    StoreFloat(pitchAt, HoldBetween(wanted, Real(lowAt), Real(highAt)));

    const auto IsStill = [&] { return up == zero; };
    if (IsStill() && Aim() != 0)
    {
        // Nobody moves it: drift back out of the last part before both ends
        const double from = Single(Real(Aim() + 36) + low), to = Single(high - Real(Aim() + 40));
        const auto Drift = [&](double end) {
            const double speed = Single(Real(gameTime + 8) * Real(Aim() + 44));
            Approach(pitchAt, end, Single(Single(std::fabs(Single(Real(pitchAt) - end)) * perRight) * speed));
        };
        if (Real(pitchAt) < from)
            Drift(from);
        if (Real(pitchAt) > to)
            Drift(to);
    }
    if (const uint32_t aim = Aim(); aim != 0 && (Load16(aim) & 1) == 0 && Load32(view) != Load32(seen) &&
                                    (Real(aim + 20) != zero || Real(aim + 16) != zero))
    {
        // In a vehicle, up and down are meant as seen from the vehicle: turn the view into its space, hold it there, and turn it back
        Call(ctx, base, object_get_orientation, Load32(seen), angles, forward);
        Call(ctx, base, vector3d_from_angles, direction, yawAt);
        Call(ctx, base, matrix4x3_from_forward_and_up, matrix, angles, forward);
        Copy(matrix + 40, kZeroVector, 12);
        Call(ctx, base, matrix4x3_inverse_transform_vector, matrix, direction, direction);
        Call(ctx, base, vector3d_to_angles, angles, direction);
        const double pitch = Real(angles + 4), lowHere = Real(Aim() + 16), highHere = Real(Aim() + 20);
        if (pitch > highHere || pitch < lowHere)
        {
            StoreFloat(angles + 4, HoldBetween(pitch, lowHere, highHere));
            Call(ctx, base, vector3d_from_angles, direction, angles);
            Call(ctx, base, matrix4x3_transform_vector, matrix, direction, direction);
            Call(ctx, base, vector3d_to_angles, yawAt, direction);
            if (Real(yawAt) < zero)
                StoreFloat(yawAt, Single(Real(yawAt) + turn));
            StoreFloat(pitchAt, Hold(Real(pitchAt)));
        }
    }
    // A shot pushes the view up for a few steps
    if (const int32_t left = int32_t(Load32(view + 212)); left > 0)
    {
        StoreFloat(pitchAt, Single(Real(view + 208) + Real(pitchAt)));
        Store32(view + 212, uint32_t(left - 1));
        StoreFloat(pitchAt, Hold(Real(pitchAt)));
    }
    return ctx.r3.u32;
})

// Starts a player's input new, so that it fits to what the body does now.
//   In:  r3 the body, or -1; r4 the input {.., +8 where the player looks, two angles, .., +32 which weapons, +36 which grenades, +38 ..}
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82216D90, player_input_start, {
    constexpr uint32_t kTurn = 0x820249C8;
    const uint32_t unit = ctx.r3.u32, input = ctx.r4.u32, angles = input + 8;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 32);
    Call(ctx, base, unit_control_initialize, input);
    if (unit == kNone)
        return ctx.r3.u32;
    const uint32_t data = Data(ctx, unit);
    Call(ctx, base, vector3d_to_angles, angles, data + 412);
    // From 0 to a full turn
    if (Real(angles) < Real(kZero))
        StoreFloat(angles, Single(Real(angles) + Real(kTurn)));
    // Weapons and grenades as the body has them
    Store16(input + 32, Load16(data + 604));
    Store16(input + 34, Load16(data + 606));
    Store16(input + 36, uint32_t(Byte(data + 651)));
    Store16(input + 38, uint32_t(Byte(data + 657)));
    return ctx.r3.u32;
})

// Going back to the last saved game costs points, in a campaign with points: for each player who is still alive, as much as a death.
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82217EE8, points_for_going_back, {
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 80);
    const uint32_t settings = PointSettings();
    if (!IsCampaign(ctx) || ArePointsOff(ctx) || settings == 0)
        return ctx.r3.u32;
    const uint32_t playerAt = frame.Address(16), search = frame.Address(20);
    BeginTableSearch(search, TlsSlot(ctx, kPlayers));
    while (true)
    {
        const uint32_t player = Call(ctx, base, data_iterator_next, search);
        Store32(playerAt, player);
        if (player == 0)
            return 0;
        // Bit 2 (4) of the unit: dead
        const uint32_t unit = Load32(player + 40);
        if (unit == kNone || (Load32(Data(ctx, unit) + 276) & 4) != 0)
            continue;
        const uint32_t handle = Load32(search + 4);
        const uint32_t ofPlayer = Call(ctx, base, campaign_metagame_get_player, kCampaignTotalPoints, handle);
        // The points of a death from the tag, more with a higher difficulty. And one more death is counted
        Call(ctx, base, campaign_metagame_get_multiplier);  // how much points count at this difficulty, in f1
        ctx.f1.f64 = Single(ctx.f1.f64 * ToReal(Load32(settings + 52)));
        Call(ctx, base, campaign_scoring_add_points, handle);
        CountUp(ofPlayer + 8);
    }
})

// Somebody was killed: gives the points for it, in a campaign with points. The driver gets those of somebody who sits in the same vehicle
// and shoots. Killing friends and dying costs points.
//   In:  r3 who was killed; r4 the player who did it, or -1; r5 the object that did it, or -1; r7 (byte) how
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(822180E8, points_for_kill, {
    constexpr uint32_t kCanCount = 6147, kIsBox = 0x800, kDriver = 11, kKindWanted = 8;  // (two are bits of kinds of objects)
    constexpr uint32_t kEvents = 4136, kEventCount = 9256, kMostEvents = 256, kEventSize = 20, kSpecialMedal = 7;
    // In an object's data
    constexpr uint32_t kActor = 364, kBoxTeam = 366, kTeam = 376, kPlayer = 380;
    const uint32_t victim = ctx.r3.u32, killerObject = ctx.r5.u32, how = ctx.r7.u32;
    uint32_t killer = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 160);
    const uint32_t settings = PointSettings();
    if (!IsCampaign(ctx) || settings == 0 || Load32(settings) != kKindWanted || ArePointsOff(ctx))
        return ctx.r3.u32;
    const double zero = Real(kZero), one = Real(kOne);

    // Did an ally of the game do it, in the vehicle of a player who is its friend?
    const auto FindDriver = [&] {
        if (killerObject == kNone || Call(ctx, base, object_try_and_get_and_verify_type, killerObject, kIsCreature) == 0)
            return;
        const uint32_t shooter = Data(ctx, killerObject), seat = Load16(shooter + 582), vehicle = Load32(shooter + 16);
        if (Load32(shooter + kActor) == kNone || seat == 0xFFFF || vehicle == kNone ||
            True(Call(ctx, base, unit_seat_test_flag, vehicle, seat, kDriver)))
            return;
        const uint32_t outermost = Outermost(ctx, vehicle);
        if ((KindBit(ctx, outermost) & kIsCreature) == 0)
            return;
        const int32_t driverSeat = int16_t(Call(ctx, base, unit_find_driver_seat, outermost));
        if (driverSeat == -1)
            return;
        const uint32_t driver = Call(ctx, base, unit_rider_in_seat, outermost, driverSeat);
        if (driver == kNone || (KindBit(ctx, driver) & kIsCreature) == 0)
            return;
        const uint32_t data = Data(ctx, driver);
        if (Load32(data + kPlayer) != kNone && True(Call(ctx, base, teams_are_allied, Load32(data + kTeam), Load32(shooter + kTeam))))
            killer = Load32(data + kPlayer);
    };
    FindDriver();

    const auto PlayerPoints = [&](uint32_t player) { return Call(ctx, base, campaign_metagame_get_player, kCampaignTotalPoints, player); };
    const auto LevelPoints = [&](uint32_t player) { return Call(ctx, base, campaign_points_find_player, TlsSlot(ctx, tls::kCampaignScore), player,
        1u); };
    const auto Difficulty = [&] {
        Call(ctx, base, campaign_metagame_get_multiplier);
        return ctx.f1.f64;
    };
    // The factor for a way to kill; 0 and "no special way" count as 1
    const auto Factor = [&](uint32_t way) {
        const double factor = way == kNone ? one : Real(Load32(settings + 4) + way * 4);
        return factor == zero ? one : factor;
    };
    // Shows the number for two seconds, and adds it
    const auto Give = [&](uint32_t player, uint32_t shownAt, double points) {
        Store32(shownAt + 960, ToWhole(points));
        Store32(shownAt + 964, points > zero ? uint32_t(Short(TlsSlot(ctx, kGameTime) + 4) * 2) : 0);
        ctx.f1.f64 = points;
        Call(ctx, base, campaign_scoring_add_points, player);
    };
    const auto IsCreature = [&] { return (KindBit(ctx, victim) & kIsCreature) != 0; };
    const auto ForKiller = [&] {
        const uint32_t player = killer == kNone ? 0 : Call(ctx, base, datum_try_and_get, TlsSlot(ctx, kPlayers), killer);
        if (player == 0 || Load32(player + 40) == kNone || (KindBit(ctx, victim) & kCanCount) == 0)
            return;
        const uint32_t unit = Data(ctx, Load32(player + 40));
        uint32_t team = kNone;
        if (IsCreature())
            team = Load32(Data(ctx, victim) + kTeam);
        else if ((KindBit(ctx, victim) & kIsBox) != 0)
            team = uint32_t(Short(Data(ctx, victim) + kBoxTeam));
        const bool isEnemy = True(Call(ctx, base, teams_are_enemies, Load32(unit + kTeam), team)) &&
                             !True(Call(ctx, base, teams_are_allied, Load32(unit + kTeam), team));
        const uint32_t way = Call(ctx, base, special_letter_get_kind, how);
        if (!isEnemy)
        {
            if (IsCreature())
            {
                const uint32_t data = Data(ctx, victim), killed = Load32(data + kPlayer), actor = Load32(data + kActor);
                if (killed != kNone)
                {
                    // Another player: counts as a death there, and costs the killer
                    const uint32_t shownAt = LevelPoints(killer), ofKiller = PlayerPoints(killer);
                    const double factor = Factor(way), each = Single(Difficulty() * factor);
                    CountUp(PlayerPoints(killed) + 8);
                    if (killed != killer)
                    {
                        Give(killer, shownAt, Single(ToReal(Load32(settings + 56)) * each));
                        CountUp(ofKiller + 12);
                    }
                }
                else if (actor != kNone)
                {
                    // An ally of the game: costs what it would be worth as an enemy
                    const uint32_t shownAt = LevelPoints(killer);
                    CountUp(shownAt + 952);
                    if (const uint32_t worth = Call(ctx, base, object_get_definition_extra, victim); worth != 0)
                    {
                        const double difficulty = Difficulty();
                        const int32_t points = Short(worth + 4);
                        const double size = Single(Single(double(points < 0 ? -points : points)) + Real(kHalf));
                        Give(killer, shownAt, Single(difficulty * ToReal(ppc::Fctiwz(size))));
                    }
                }
            }
            if (team != kNone)
                return;
        }
        // An enemy: note it, the points are given later, when it is known how many were killed at once
        const uint32_t worth = Call(ctx, base, object_get_definition_extra, victim);
        if (worth == 0 || ((Load8(worth) & 1) != 0 && team == kNone))
            return;
        const uint32_t level = TlsSlot(ctx, tls::kCampaignScore);
        const int32_t count = int32_t(Load32(level + kEventCount));
        if (count >= int32_t(kMostEvents))
            return;
        // {what it is worth, 8 bytes, +8 when, +12 who, +16 (byte) how, .., +18 (byte) a special one}
        const uint32_t event = level + kEvents + uint32_t(count) * kEventSize;
        Store32(level + kEventCount, uint32_t(count + 1));
        for (uint32_t i = 0; i < 8; i += 2)
            Store16(event + i, Load16(worth + i));
        Store32(event + 12, killer);
        Store8(event + 16, way);
        Store32(event + 8, Load32(TlsSlot(ctx, kGameTime) + 12));
        Store8(event + 18, IsCreature() && Load16(Data(ctx, victim) + 876) != 0 ? 1 : 0);
        // For everybody who sits at this console and is that player: medals and goals of the profile
        const uint32_t walk = frame.Address(0);  // {the player, +4 which controller}
        Store32(walk, killer);
        Store32(walk + 4, kNone);
        while (True(Call(ctx, base, player_controller_iterator_next, walk)))
        {
            const uint32_t controller = Load32(walk + 4);
            if (int32_t(controller) < 0)
                continue;
            if (way != kNone)
                Call(ctx, base, scoring_add_line, controller, way);
            if (Load8(event + 18) != 0)
                Call(ctx, base, scoring_add_line, controller, kSpecialMedal);
        }
    };
    ForKiller();

    // A player who died without another player's help loses points
    if (!IsCreature())
        return ctx.r3.u32;
    const uint32_t data = Data(ctx, victim), way = Call(ctx, base, special_letter_get_kind, how), killed = Load32(data + kPlayer);
    if (killed == kNone || (killer != kNone && killer != killed))
        return ctx.r3.u32;
    const uint32_t shownAt = LevelPoints(killed), ofPlayer = PlayerPoints(Load32(data + kPlayer));
    const double factor = Factor(way), each = Single(Difficulty() * factor);
    Give(Load32(data + kPlayer), shownAt, Single(each * ToReal(Load32(settings + 52))));
    CountUp(ofPlayer + 8);
    return ctx.r3.u32;
})

// Makes room in the network game's memory for what comes next, and throws old parts out if there isn't enough.
//   In:  r3 the memory {.., +4 which part is old, +8 the parts, +12 the pages, .., +201 (byte) .., +203 (byte) is there room, .., +770 to
//        +776 (bytes) what may be done, .., +784 how much is needed}; r4 (byte) 1: in any case
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8221CF58, stream_memory_make_room, {
    constexpr uint32_t kIsUrgent = 201, kHasRoom = 203, kHasRules = 770, kMayDrop = 773, kWorked = 774, kIsReady = 775, kIsNew = 776;
    const uint32_t memory = ctx.r3.u32, parts = memory + 8, pages = memory + 12;
    const bool always = True(ctx.r4.u32);
    GuestFrame frame(ctx, base, 80);
    const uint32_t firstAt = frame.Address(4), secondAt = frame.Address(0);
    const auto Is = [&](uint32_t which) { return Load8(memory + which) != 0; };
    Store32(firstAt, 0);
    Store32(secondAt, 0);
    // How much is needed at least, and how much more would be good
    Call(ctx, base, sound_cache_count_needed, parts, firstAt, secondAt);
    const bool withSecond = Is(kHasRules) ? Is(kMayDrop) && (Is(kIsUrgent) || always || Is(kIsNew)) : always;
    const uint32_t second = withSecond ? Load32(secondAt) : 0, first = Load32(firstAt);
    const auto MakeRoom = [&](uint32_t keep, uint32_t bytes, uint32_t readyAt) {
        return Call(ctx, base, cache_memory_resize, pages, first, keep, bytes, uint32_t(Load8(memory + kIsUrgent)), readyAt);
    };
    const uint32_t works = MakeRoom(second, Load32(memory + 784), memory + kIsReady);
    Store8(memory + kWorked, works);
    // Not enough room: throw out what nobody uses, push the rest together, and try again
    if (!True(works) && Is(kMayDrop))
    {
        Store8(memory + kIsReady, 0);
        Call(ctx, base, block_store_finish, parts, memory + 4);
        Call(ctx, base, cache_release_unused, parts);
        Call(ctx, base, block_store_compact, parts);
        MakeRoom(0, 0, 0);
    }
    // Is there room now? It only counts in some cases
    const bool counts = always || (!Is(kIsUrgent) && Is(kIsNew));
    Store8(memory + kHasRoom, Is(kIsReady) && counts ? 1 : 0);
    return ctx.r3.u32;
})

// Fills in what a search needs, and empties its two lists.
//   In:  r3 what is filled in; r4 what is searched; r5 the first list, 4096 bytes, or 0; r6 a number; r7 the second list, 2500 bytes, or
//        0; r8 (byte) a mode
//   Out: r3 the same
// (name unconfirmed)
H3_REPLACE_INT(8221FF58, stream_search_begin, {
    constexpr uint32_t kFirstSize = 4096, kSecondSize = 2500;
    const uint32_t search = ctx.r3.u32, first = ctx.r5.u32;
    GuestFrame frame(ctx, base, 16);
    Store32(search, ctx.r4.u32);
    Store32(search + 4, first);
    Store32(search + 8, ctx.r6.u32);
    Store32(search + 12, ctx.r7.u32);
    // {what is searched, +4 first list, +8 a number, +12 second list, +16 mode}
    Store8(search + 16, ctx.r8.u32);
    if (first != 0)
        // Begin with everything 0
        Call(ctx, base, memory_fill, first, 0u, kFirstSize);
    if (const uint32_t second = Load32(search + 12); second != 0)
        Call(ctx, base, memory_fill, second, 0u, kSecondSize);
    return search;
})
