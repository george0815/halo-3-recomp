// Where the camera of scripts and cutscenes is and where it looks. Our hooks (cinematic_camera.cpp) are around each of these functions:
// they work out the pictures in between, because cutscenes have only 30 in a second (see replace_behind_hook.h).
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "game/game_state_layout.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "replace_behind_hook.h"

#include <algorithm>
#include <bit>
#include <cmath>
#include <cstdint>

H3_GAME_FUNCTION(82080668, game_time_paused);
H3_GAME_FUNCTION(82081228, game_atan2);  // atan2
H3_GAME_FUNCTION(82081358, math_sine);  // sin
H3_GAME_FUNCTION(82081428, math_cosine);  // cos
H3_GAME_FUNCTION(8209D068, matrix4x3_from_point_and_quaternion);
H3_GAME_FUNCTION(820AC748, object_try_and_get_and_verify_type);
H3_GAME_FUNCTION(820DB610, matrix3x3_to_quaternion);
H3_GAME_FUNCTION(820F07D0, matrix4x3_from_forward_and_up);
H3_GAME_FUNCTION(8210FD50, quaternion_normalize);
H3_GAME_FUNCTION(8211A510, atan_double);
H3_GAME_FUNCTION(8212B340, camera_observer_repair);
H3_GAME_FUNCTION(82153458, cinematic_get_object);
H3_GAME_FUNCTION(8219CE70, rotation_blend);
H3_GAME_FUNCTION(821B6F48, ray_plane_intersection);
H3_GAME_FUNCTION(822026E8, camera_wish_from_object);
H3_GAME_FUNCTION(82290D70, ease_get_share);
H3_GAME_FUNCTION(82290EE0, matrix_apply_scenario_camera_point);
H3_GAME_FUNCTION(822918D0, object_get_first_node_place);
H3_GAME_FUNCTION(82291A38, field_of_view_from_lens);
H3_GAME_FUNCTION(82291AB0, texture_camera_set_from_scripted_view);
H3_GAME_FUNCTION(82292A18, scripted_camera_get_animation_place);
H3_GAME_FUNCTION(82292D28, scripted_camera_get_picture_place);
H3_GAME_FUNCTION(82292E38, scripted_field_of_view_get);

namespace
{
    using namespace h3::native::objects::call_helpers;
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

    // Where the addresses of some of the game's tables are in the thread's list
    // {(byte) 1: a cutscene has a second picture, such as one on a screen, +1 (byte) something about it}

    // Places in the game's memory
    constexpr uint32_t kThirtieth = 0x8202AED4;  // 1 / 30: how long a picture of a cutscene is, in seconds
    constexpr uint32_t kPicturesInSecond = 0x8202AF7C;  // 30
    constexpr uint32_t kNoTurn = 0x8203AACC;  // the usual directions forward, left and up, 36 bytes
    constexpr uint32_t kGameGlobalsDatum = 0x8274B798;  // the handle of the tag with settings of the game

    // The camera that a script has taken over. What the numbers mean depends on its mode
    enum ScriptedCamera : uint32_t
    {
        kHasJumped = 1,            // (byte)
        kMode = 2,                 // (2 bytes)
        kTicksLeft = 20,           // of a way to a new place
        kFrom = 24, kFromForward = 36, kFromUp = 48,
        // At a point
        kFollows = 60,             // an object that it moves with, or -1
        kFollowsHow = 66,          // (2 bytes) 1: only its place, 2: only along a line, else also how it is turned
        kLineFrom = 68, kLineDirection = 80,
        // On a way
        kTo = 64, kToTurn = 76, kBeginTick = 92, kEase = 96,
        // In a cutscene
        kScene = 64, kShot = 68, kPicture = 72, kPicturesDone = 76, kScenarioPoint = 80, kSpecialView = 88, kHadTexture = 92,
        kBlend = 104,              // (2 bytes) 1: comes from the player's camera, 2: goes back to it
        kBlendTime = 108, kPlayersTurn = 112, kScenesTurn = 128, kPlayersPlace = 144, kScenesPlace = 156, kSpeedAtEnd = 168, kVelocity = 172
    };
    enum : uint32_t { kAtPoint = 1, kOnWay = 2, kInAnimation = 3, kAtObject = 4, kInCutscene = 5 };  // kMode

    // What the camera should do ("wish"), see camera_wish_from_object
    enum Wish : uint32_t
    {
        kWishPlace = 4, kWishShift = 16, kWishDistance = 36, kWishView = 40, kWishForward = 44, kWishUp = 56,
        kWishRelative = 80,        // it is seen from here, 52 bytes
        kWishObject = 132, kWishTime = 148, kWishKind = 188, kWishUnknown208 = 208,
        kWishFocusBits = 216, kWishFocus = 220  // what is sharp and what isn't, four numbers
    };
    // its bits
    enum : uint32_t { kHasPlace = 1, kHasView = 8, kNoDistance = 16, kIsPaused = 0x80, kIsRelative = 0x100, kIsScripted = 0x800 };

    // One picture of a cutscene
    enum Picture : uint32_t { kPictureForward = 12, kPictureUp = 24, kLens = 44, kHasFocus = 48, kFocus = 52, kPictureSize = 68 };

    double Cosine(PPCContext& ctx, uint8_t* base, double angle)
    {
        ctx.f1.f64 = angle;
        Call(ctx, base, math_cosine);
        return Single(ctx.f1.f64);
    }
    double Sine(PPCContext& ctx, uint8_t* base, double angle)
    {
        ctx.f1.f64 = angle;
        Call(ctx, base, math_sine);
        return Single(ctx.f1.f64);
    }

    // The entry with this number, but the last one if there aren't so many, and the first one for numbers below 0
    uint32_t Within(uint32_t which, uint32_t count)
    {
        const int32_t from0 = std::max(int32_t(which), 0), last = int32_t(count - 1);
        return uint32_t(from0 < last ? from0 : last);
    }

    // Takes forward, up and the place out of a matrix
    void TakeDirections(uint32_t wish, uint32_t matrix)
    {
        Copy(wish + kWishForward, matrix + 4, 12);
        Copy(wish + kWishUp, matrix + 28, 12);
    }
    void TakeMatrix(uint32_t wish, uint32_t matrix)
    {
        StoreFloat(wish + kWishTime, 0);
        StoreFloat(wish + kWishDistance, 0);
        TakeDirections(wish, matrix);
        Copy(wish + kWishPlace, matrix + 40, 12);
    }

    // Turns the view: somewhere between two turns (quaternions)
    void TakeTurnBetween(PPCContext& ctx, uint8_t* base, uint32_t wish, uint32_t first, uint32_t second, double share, uint32_t room)
    {
        const uint32_t turn = room, matrix = room + 16;
        ctx.f1.f64 = share;
        Call(ctx, base, rotation_blend, first, second, 0u, turn);
        Call(ctx, base, quaternion_normalize, turn);
        Call(ctx, base, matrix4x3_from_point_and_quaternion, matrix, kZeroVector, turn);
        TakeDirections(wish, matrix);
    }

    // How the picture is made: from the lens, and what is sharp
    void TakeLens(PPCContext& ctx, uint8_t* base, uint32_t wish, uint32_t lens)
    {
        ctx.f1.f64 = Real(lens);
        Call(ctx, base, field_of_view_from_lens);
        StoreFloat(wish + kWishView, ctx.f1.f64);
        const uint32_t bits = Load32(wish + kWishFocusBits);
        Store32(wish + kWishFocusBits, Load32(lens + 4) != 0 ? bits | 1 : bits & ~1u);
        for (uint32_t at = 0; at < 16; at += 4)
            StoreFloat(wish + kWishFocus + at, Real(lens + 8 + at));
    }

    // At a point, or at a place that moves along with an object
    void WishAtPoint(PPCContext& ctx, uint8_t* base, uint32_t wish, uint32_t room, double speedOfTime)
    {
        const uint32_t camera = TlsSlot(ctx, tls::kScriptedCamera), follows = Load32(camera + kFollows);
        if (follows != kNone)
        {
            if (Call(ctx, base, object_try_and_get_and_verify_type, follows, kNone) == 0)
                return;
            const uint32_t relative = wish + kWishRelative, place = relative + 40;
            Call(ctx, base, object_get_first_node_place, follows, relative);
            constexpr uint32_t kOnlyPlace = 1, kOnlyAlongLine = 2;
            const uint32_t how = SignedShort(camera + kFollowsHow);
            if (how == kOnlyPlace || how == kOnlyAlongLine)
                Copy(relative + 4, kNoTurn, 36);
            if (how == kOnlyAlongLine)
            {
                // The point of the line that is nearest: where it goes through a plane that stands across it, at the object
                const uint32_t plane = room, line = camera + kLineFrom, direction = camera + kLineDirection;
                Copy(plane, direction, 12);
                const double distance = Single(Real(place) * Real(plane)
                    + Single(Real(place + 4) * Real(plane + 4) + Single(Real(place + 8) * Real(plane + 8))));
                StoreFloat(plane + 12, distance);
                Call(ctx, base, ray_plane_intersection, line, direction, plane);
                const double way = ctx.f1.f64;
                for (uint32_t at = 0; at < 12; at += 4)
                    StoreFloat(place + at, Single(Real(direction + at) * way + Real(line + at)));
            }
            Store32(wish, Load32(wish) | kIsRelative);
        }

        // How long the way there takes: the game itself can run slower or faster than usual
        double seconds = 0;
        if (speedOfTime != 0)
        {
            const double secondsInTick = Real(TlsSlot(ctx, kGameTime) + 8);
            seconds = Single(Single(ToReal(Load32(camera + kTicksLeft)) * secondsInTick) / speedOfTime);
        }
        StoreFloat(wish + kWishTime, seconds);
        Copy(wish + kWishForward, camera + kFromForward, 24);
        if (follows != kNone)
        {
            // It turns around the point that is nearest to the object. So say how far away from that it is, and where the point lies
            const uint32_t forward = wish + kWishForward;
            ctx.f1.f64 = Real(forward + 4);
            ctx.f2.f64 = Real(forward);
            Call(ctx, base, game_atan2);
            const double angle = Single(ctx.f1.f64);
            const double ahead = Single(Real(camera + kFrom) * Real(forward)
                + Single(Real(camera + kFrom + 8) * Real(forward + 8) + Single(Real(camera + kFrom + 4) * Real(forward + 4))));
            const double along = ahead > 0 ? 0 : ahead;
            const double x = -Single(Real(forward) * along), y = -Single(Real(forward + 4) * along), z = -Single(Real(forward + 8) * along);
            StoreFloat(wish + kWishDistance, -along);
            const double cosine = Cosine(ctx, base, angle), sine = Sine(ctx, base, angle);
            StoreFloat(wish + kWishShift, Single(sine * y + Single(cosine * x)));
            // (The original works out both a second time)
            const double sine2 = Sine(ctx, base, angle), cosine2 = Cosine(ctx, base, angle);
            StoreFloat(wish + kWishShift + 8, z);
            StoreFloat(wish + kWishShift + 4, Single(sine2 * x - Single(cosine2 * y)));
        }
        Store32(wish + kWishObject, follows);
        Copy(wish + kWishPlace, camera + kFrom, 12);
        Store32(wish, Load32(wish) | kHasPlace);
    }

    // On the way from one place to another
    //   room: 68 bytes
    void WishOnWay(PPCContext& ctx, uint8_t* base, uint32_t wish, uint32_t room)
    {
        const uint32_t camera = TlsSlot(ctx, tls::kScriptedCamera), turn = room, matrix = room + 16;
        Call(ctx, base, ease_get_share, camera + kEase, Load32(TlsSlot(ctx, kGameTime) + 12) - Load32(camera + kBeginTick));
        const double done = ctx.f1.f64, above = done > 0 ? done : 0, share = above < 1 ? above : 1;
        StoreFloat(wish + kWishTime, 0);

        // The three directions at the beginning: forward, left (at right angles to both others) and up
        const uint32_t forward = camera + kFromForward, up = camera + kFromUp;
        const double fx = Real(forward), fy = Real(forward + 4), fz = Real(forward + 8), ux = Real(up), uy = Real(up + 4),
            uz = Real(up + 8);
        Copy(matrix, forward, 12);
        StoreFloat(matrix + 12, Single(uy * fz - Single(uz * fy)));
        StoreFloat(matrix + 16, Single(fx * uz - Single(ux * fz)));
        StoreFloat(matrix + 20, Single(ux * fy - Single(fx * uy)));
        Copy(matrix + 24, up, 12);
        Call(ctx, base, matrix3x3_to_quaternion, matrix, turn);
        TakeTurnBetween(ctx, base, wish, turn, camera + kToTurn, share, room);

        const uint32_t from = camera + kFrom, to = camera + kTo, place = wish + kWishPlace;
        const double rest = Single(1 - share);
        StoreFloat(place, Single(Real(to) * share + Single(rest * Real(from))));
        StoreFloat(place + 4, Single(Real(from + 4) * rest + Single(Real(to + 4) * share)));
        StoreFloat(place + 8, Single(Real(from + 8) * rest + Single(Real(to + 8) * share)));
        Store32(wish, Load32(wish) | kHasPlace);
    }

    // How much of a blending is done, 0 to 1; 1 or more when it is over
    double BlendDone(const PPCContext& ctx, double& ticks, double& all)
    {
        const uint32_t camera = TlsSlot(ctx, tls::kScriptedCamera);
        all = Real(camera + kBlendTime);
        const double ticksInSecond = Single(double(Short(TlsSlot(ctx, kGameTime) + 4)));
        const double seconds = Single(ToReal(Load32(camera + kPicturesDone)) * Real(kThirtieth));
        ticks = Single(ticksInSecond * seconds);
        return Single(ticks / all);
    }

    // A cutscene doesn't begin and end with a jump: the camera flies from the player's eyes to it, and back
    void BlendWithPlayer(PPCContext& ctx, uint8_t* base, uint32_t wish, uint32_t room)
    {
        constexpr uint32_t kComes = 1, kGoes = 2;
        const uint32_t camera = TlsSlot(ctx, tls::kScriptedCamera), kind = SignedShort(camera + kBlend), place = wish + kWishPlace;
        double ticks = 0, all = 0;
        if (kind != kComes && kind != kGoes)
            return;
        const double done = BlendDone(ctx, ticks, all);
        if (!(ticks < all))
            return;
        if (kind == kComes)
        {
            // Begins slowly, and is as fast as the cutscene's camera at the end
            const double speed = Real(camera + kSpeedAtEnd);
            const double share = Single(Single(Single(Single(speed - 2) * done + Single(3 - speed)) * done) * done);
            for (uint32_t at = 0; at < 12; at += 4)
            {
                const double players = Real(camera + kPlayersPlace + at);
                StoreFloat(place + at, Single(Single(Real(place + at) - players) * share + players));
            }
            // The original also makes a matrix of the scene's directions here, which the next step writes over
            const uint32_t matrix = room + 16;
            Call(ctx, base, matrix4x3_from_forward_and_up, matrix, wish + kWishForward, wish + kWishUp);
            Copy(matrix + 40, kZeroVector, 12);
            TakeTurnBetween(ctx, base, wish, camera + kPlayersTurn, camera + kScenesTurn, share, room);
            return;
        }
        // Goes on as fast as it was, and comes to rest at the player
        for (uint32_t at = 0; at < 12; at += 4)
        {
            const double scenes = Real(camera + kScenesPlace + at), speed = Real(camera + kVelocity + at);
            const double way = Single(Real(camera + kPlayersPlace + at) - scenes);
            const double curve = -Single(way * 2 - speed), bend = Single(way * 3 - Single(speed * 2));
            StoreFloat(place + at, Single(Single(Single(Single(curve * done + bend) * done + speed)) * done + scenes));
        }
        TakeTurnBetween(ctx, base, wish, camera + kScenesTurn, camera + kPlayersTurn, done, room);
    }

    // In a cutscene: each picture of each scene ("shot") says where the camera is
    // Gives true if there is a second picture for a screen inside of the scene
    bool WishInCutscene(PPCContext& ctx, uint8_t* base, uint32_t wish, uint32_t room)
    {
        constexpr uint32_t kShotSize = 164, kViewSize = 20, kViewShotSize = 12, kViewPictureSize = 72, kTextureCameraName = 971;
        const uint32_t camera = TlsSlot(ctx, tls::kScriptedCamera), sceneTag = Load32(camera + kScene);
        if (sceneTag == kNone)
            return false;
        const uint32_t scene = TagData(sceneTag), shots = Load32(scene + 72), matrix = room + 16;
        if (int32_t(shots) <= 0)
            return false;
        const uint32_t shot = Load32(scene + 76) + Within(Load32(camera + kShot), shots) * kShotSize, pictures = Load32(shot + 152);
        // A shot without pictures leaves the camera where it is, but the other views below are still looked at
        if (int32_t(pictures) > 0)
        {
            const uint32_t picture = Load32(shot + 156) + Within(Load32(camera + kPicture), pictures) * kPictureSize;
            Call(ctx, base, scripted_camera_get_picture_place, picture, matrix);
            TakeMatrix(wish, matrix);
            TakeLens(ctx, base, wish, picture + kLens);
            BlendWithPlayer(ctx, base, wish, room);
        }
        Store32(wish + kWishObject, kNone);
        Store32(wish, Load32(wish) | kHasPlace | kHasView | kNoDistance);

        // Other views of the same scene: {+0 number, +4 name, +8 how many shots, +12 the shots: {how many pictures, +4 the pictures}}
        bool hasTexture = false;
        for (uint32_t i = 0; int32_t(i) < int32_t(Load32(scene + 84)); ++i)
        {
            const uint32_t view = Load32(scene + 88) + i * kViewSize, viewShots = Load32(view + 8);
            if (int32_t(viewShots) <= 0)
                continue;
            const uint32_t viewShot = Load32(view + 12) + Within(Load32(camera + kShot), viewShots) * kViewShotSize,
                viewPictures = Load32(viewShot);
            if (int32_t(viewPictures) <= 0)
                continue;
            // {bits: 0 for not used, +4 a picture like those above}
            const uint32_t entry = Load32(viewShot + 4) + Within(Load32(camera + kPicture), viewPictures) * kViewPictureSize,
                itsPicture = entry + 4;
            if (Load32(view + 4) == kTextureCameraName && Load32(entry) != 0)
            {
                Call(ctx, base, texture_camera_set_from_scripted_view, itsPicture);
                hasTexture = hasTexture || (Load32(entry) & 1) != 0;
            }
            // Should the whole screen show this one?
            if (Load32(camera + kSpecialView) == Load32(view))
            {
                Call(ctx, base, matrix4x3_from_forward_and_up, matrix, itsPicture + kPictureForward, itsPicture + kPictureUp);
                Copy(matrix + 40, itsPicture, 12);
                Call(ctx, base, matrix_apply_scenario_camera_point, matrix, Load32(camera + kScenarioPoint));
                TakeMatrix(wish, matrix);
                TakeLens(ctx, base, wish, itsPicture + kLens);
            }
        }
        return hasTexture;
    }

    // At the end of a cutscene the camera flies on for a moment: how fast is it now, from the last picture to this one?
    void NoteVelocity(const PPCContext& ctx, uint32_t wish)
    {
        constexpr uint32_t kUsers = 4, kCameraSize = 968, kGoes = 2;
        const uint32_t camera = TlsSlot(ctx, tls::kScriptedCamera), velocity = camera + kVelocity;
        if (Load16(camera + kBlend) == kGoes)
            return;
        uint32_t user = 0;
        while (user < kUsers && Load32(TlsSlot(ctx, tls::kPlayerMappingGlobals) + 184 + user * 4) == kNone)
            ++user;
        if (user == kUsers)
        {
            Copy(velocity, kZeroVector, 12);
            return;
        }
        const uint32_t place = TlsSlot(ctx, tls::kObservers) + user * kCameraSize + 272;
        for (uint32_t at = 0; at < 12; at += 4)
            StoreFloat(velocity + at, Single(Real(place + at) - Real(wish + kWishPlace + at)));
        for (uint32_t at = 0; at < 12; at += 4)
            StoreFloat(velocity + at, Single(Real(velocity + at) * Real(kPicturesInSecond)));
    }
}

// How wide a camera sees, from the length of its lens. The people who made the cutscenes thought in lenses, as for real cameras; the
// game's settings say how wide the film behind it would be. Our hook (cinematic_camera.cpp) changes the lens for the pictures in
// between.
//   In:  f1 lens: the length of the lens
//   Out: f1 = the angle
H3_REPLACE_BEHIND_HOOK_DOUBLE(82291A38, field_of_view_from_lens, {
    const double lens = ctx.f1.f64;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 16);
    constexpr uint32_t kTwo = 0x820242D8;
    const uint32_t globals = TagData(Load32(kGameGlobalsDatum)), settings = Load32(globals + 420) != 0 ? Load32(globals + 424) : 0;
    ctx.f1.f64 = Single(Real(settings + 16) / Single(lens * Real(kTwo)));
    Call(ctx, base, atan_double);
    return Single(Single(ctx.f1.f64) * Real(kTwo));
})

// Gives the place of a cutscene's camera in one of its pictures, as a matrix. Our hook (cinematic_camera.cpp) gives this function a
// picture between two of them, if there are more pictures in a second than the cutscene has.
//   In:  r3 wanted: a picture {+0 where, +12 forward, +24 up, ..}, or 0 for the one that is shown now
//        r4 matrix: gets the place, 52 bytes
//   Out: r3 is a leftover, which nobody uses
H3_REPLACE_BEHIND_HOOK_INT(82292D28, scripted_camera_get_picture_place, {
    const uint32_t wanted = ctx.r3.u32, matrix = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    constexpr uint32_t kShotSize = 164;
    const uint32_t camera = TlsSlot(ctx, tls::kScriptedCamera);
    if (Load16(camera + kMode) != kInCutscene)
        return matrix;
    uint32_t picture = wanted;
    if (picture == 0)
    {
        // The picture that is shown now: from the scene to its shot (164 bytes each), and from there to the picture
        const uint32_t scene = TagData(Load32(camera + kScene)),
            shot = Load32(scene + 76) + Within(Load32(camera + kShot), Load32(scene + 72)) * kShotSize;
        picture = Load32(shot + 156) + Within(Load32(camera + kPicture), Load32(shot + 152)) * kPictureSize;
    }
    Call(ctx, base, matrix4x3_from_forward_and_up, matrix, picture + kPictureForward, picture + kPictureUp);
    Copy(matrix + 40, picture, 12);
    // Some cutscenes were made around 0, 0, 0 and are moved to a point of the level
    return Call(ctx, base, matrix_apply_scenario_camera_point, matrix, Load32(camera + kScenarioPoint));
})

// Says where the camera should be while a script or a cutscene has taken it over: at a point (or beside an object), on the way from one
// place to another, in an animation, at an object, or in a cutscene. Our hook (cinematic_camera.cpp) can write the result down, and
// gives the field of view for pictures in between.
//   In:  r5 wish: gets what the camera should do, see Wish
//   Out: r3 is a leftover, which nobody uses
H3_REPLACE_BEHIND_HOOK_INT(82291B40, scripted_camera_fill_wish, {
    const uint32_t wish = ctx.r5.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 256);
    const uint32_t room = frame.Address(16), matrix = frame.Address(32);
    const double speedOfTime = Real(TlsSlot(ctx, kGameTime) + 16);
    Store32(wish, 0);
    // How wide the view is comes from the scripts, whatever moves the camera
    Call(ctx, base, scripted_field_of_view_get);
    StoreFloat(wish + kWishView, ctx.f1.f64);
    // The bits of the wish say which parts of it count
    Store32(wish, kHasView);
    Store32(wish, True(Call(ctx, base, game_time_paused)) ? kHasView | kIsPaused : kHasView);

    const uint32_t camera = TlsSlot(ctx, tls::kScriptedCamera);
    // Who moves the camera now?
    switch (Load16(camera + kMode))
    {
        case kAtPoint:
            WishAtPoint(ctx, base, wish, room, speedOfTime);
            break;
        case kOnWay:
            WishOnWay(ctx, base, wish, room);
            break;
        case kInAnimation:
        {
            const uint32_t view = frame.Address(0);
            StoreFloat(view, 0);
            if (True(Call(ctx, base, scripted_camera_get_animation_place, matrix, view)))
            {
                TakeMatrix(wish, matrix);
                Store32(wish, Load32(wish) | kHasPlace | kHasView | kNoDistance);
                Store32(wish + kWishObject, kNone);
            }
            break;
        }
        case kAtObject:
            if (const uint32_t object = Call(ctx, base, cinematic_get_object); object != kNone)
                Call(ctx, base, camera_wish_from_object, object, Data(ctx, object) + 424, wish);
            break;
        case kInCutscene:
        {
            const bool hasTexture = WishInCutscene(ctx, base, wish, room);
            NoteVelocity(ctx, wish);
            // The second picture, for a screen in the scene, begins or ends
            if ((hasTexture ? 1u : 0u) != Load8(camera + kHadTexture))
            {
                const uint32_t texture = TlsSlot(ctx, tls::kTextureCamera);
                Store8(texture, hasTexture ? 1 : 0);
                if (!hasTexture)
                    Store8(texture + 1, 0);
            }
            break;
        }
        default: break;
    }
    // What all of them have in common. The jump was taken into account, so it is over
    Store8(TlsSlot(ctx, tls::kScriptedCamera) + kHasJumped, 0);
    StoreFloat(wish + kWishUnknown208, 0);
    Store8(wish + kWishKind, 3);
    Store32(wish, Load32(wish) | kIsScripted);
    // Put right what doesn't fit together
    return Call(ctx, base, camera_observer_repair, wish);
})
