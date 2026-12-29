// Smaller parts of the game: lists of what is in which part of the map, the legs of walking vehicles such as the Scarab, choosing a game from a
// playlist and which playlists are shown, how much a match counts, and memory in pages of 4096 bytes.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "cseries/random_seeds.h"
#include "cseries/whole_numbers.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/variables_levels.h"
#include "types/variables_network.h"
#include "types/variables_objects.h"

#include <algorithm>
#include <cmath>
#include <cstdint>

H3_GAME_FUNCTION(82081228, game_atan2);  // atan2
H3_GAME_FUNCTION(82081358, math_sine);  // sin
H3_GAME_FUNCTION(82081428, math_cosine);  // cos
H3_GAME_FUNCTION(82095E20, system_get_date);
H3_GAME_FUNCTION(8209B278, vector3d_rotate_about_axis);
H3_GAME_FUNCTION(8209B308, vector3d_normalize);
H3_GAME_FUNCTION(8209D1A0, matrix4x3_multiply);
H3_GAME_FUNCTION(820BB210, vector2d_angle_between);
H3_GAME_FUNCTION(820F25A0, matrix4x3_inverse);
H3_GAME_FUNCTION(820F2DF0, matrix3x3_multiply);
H3_GAME_FUNCTION(821858B8, text_print_limited);
H3_GAME_FUNCTION(821C0D78, physics_model_joint_get);
H3_GAME_FUNCTION(821E7238, level_table_find);
H3_GAME_FUNCTION(821EC160, data_make);
H3_GAME_FUNCTION(82253D00, vehicle_find_wheel_of_part);
H3_GAME_FUNCTION(82253E18, physics_joint_set_turn);
H3_GAME_FUNCTION(8235DF98, cluster_reference_list_new);
H3_GAME_FUNCTION(823C3100, wanted_file_end);
H3_GAME_FUNCTION(82579D18, triangle_get_angle);
H3_GAME_FUNCTION(82579DB8, walker_turn_leg);
H3_GAME_FUNCTION(8257AF18, hopper_find_by_number);
H3_GAME_FUNCTION(8257E0F0, matches_check_players);
H3_GAME_FUNCTION(8258CB80, RtlFreeHeap);
H3_GAME_FUNCTION(8258D720, library_global_get);
H3_GAME_FUNCTION(8258E5C0, memory_fill);  // memset
H3_GAME_FUNCTION(826F5908, library_object_end);
PPC_EXTERN_FUNC(sub_826F5968);
PPC_EXTERN_FUNC(sub_826F7260);

namespace
{
    using namespace h3::native::objects::call_helpers;
    using namespace h3::native::cseries::whole_numbers;
    using namespace h3::native::vars;
    namespace objects = h3::native::objects;
    namespace ppc = h3::native::cseries::ppc;
    using namespace h3::native::cseries::random_seeds;
    using h3::native::Call;
    using h3::native::GuestFrame;
    using objects::Load16;
    using objects::Load32;
    using objects::Load8;
    using objects::ShiftBit;
    using objects::Single;

    // Texts: "cluster %s", "%s cluster" and "%s reference"
    constexpr uint32_t kTextClusterThing = 0x820013F4, kTextThingCluster = 0x82058438, kTextReference = 0x82043708;

    // ---- walking vehicles ----
    constexpr uint32_t kNoJoint = 0x82033B98;        // -1: neither a part nor a joint of it
    constexpr uint32_t kForwardAxis = 0x8203AACC;    // {forward, left, up}: the directions of something that isn't turned
    constexpr uint32_t kUpAxis = kForwardAxis + 24;

    // ---- functions of kinds of objects ----
    constexpr uint32_t kFileRequestFunctions = 0x82044674, kPageMemoryFunctions = 0x82058444, kPieceStoreFunctions = 0x82058458;

    // ---- memory in pages ----
    constexpr uint32_t kPageSize = 4096;
    constexpr uint32_t kPieceSizes = 0x8272C4F8, kPieceSizesEnd = 0x8272C6F8;  // which sizes the store of small pieces hands out
    constexpr uint32_t kPieceStoreNumber = 0x8272C4E4;                         // something for that store; what it means isn't known
}

// Makes the two lists that tell which things are in which part of the map: one goes from the parts to the things, the other one from the
// things to the parts. There is such a pair for lights and two for objects.
//   In:  r3 lists: where to put the two lists
//        r4 name: what the things are called
//        r5 size: how many bytes of its own an entry of the first list has
//        r6 memory1, r7 memory2, r8 memory3: who hands out the memory: for something with the name of the things, for the first list and for
//        the second one
//   Out: r3 = the second list
// (name unconfirmed)
H3_REPLACE_INT(82577698, cluster_lists_new, {
    constexpr uint32_t kMost = 2048, kSecondEntry = 12;
    const uint32_t lists = ctx.r3.u32, name = ctx.r4.u32, size = ctx.r5.u32, memory1 = ctx.r6.u32, memory2 = ctx.r7.u32, memory3 = ctx.r8.u32;
    GuestFrame frame(ctx, base, 608);
    const uint32_t text = frame.Address(48), longerText = frame.Address(304);
    CallMethod(ctx, base, memory1, 0, 0x4000u, name);
    // "cluster light": from the parts to the lights
    const uint32_t firstName = Call(ctx, base, text_print_limited, text, 256u, kTextClusterThing, name);
    Store32(lists, Call(ctx, base, cluster_reference_list_new, firstName, size, kMost, memory2));
    // "light cluster reference": from the lights to the parts
    const uint32_t secondName = Call(ctx, base, text_print_limited, text, 256u, kTextThingCluster, name);
    Call(ctx, base, text_print_limited, longerText, 256u, kTextReference, secondName);
    const uint32_t second = Call(ctx, base, data_make, longerText, kMost, kSecondEntry, 0u, memory3);
    Store32(lists + 4, second);
    return second;
})

// Moves some legs of a walking vehicle, such as the Scarab: turns them around the middle of the legs that stand, and moves them a step.
//   In:  r3 legs: the legs in the vehicle's tag: {.., +16 how many, +20 each, 160 bytes: {+0 its group (byte), .., +3 it is there (byte), ..,
//                 +132 the bone of its hip (2 bytes), ..}}
//        r4 directions: the directions of the vehicle, nine numbers
//        r5 the vehicle
//        r6 group: which legs are moved
//        r7 middleGroup: the legs whose middle counts
//        r8 onGround: points to one bit for each leg: does its foot stand on the ground?
//        r9 step: how far the feet go, seen from the middle
//        f1 angle: how far they turn
//   Out: r3 = nothing of use
// (name unconfirmed)
H3_REPLACE_INT(82579AF8, walker_turn_legs, {
    constexpr uint32_t kCount = 16, kFirstLeg = 20, kLegSize = 160, kIsThere = 3, kHip = 132, kBoneSize = 52;
    const double angle = ctx.f1.f64;
    const uint32_t legs = ctx.r3.u32, directions = ctx.r4.u32, vehicle = ctx.r5.u32, group = ctx.r6.u32, middleGroup = ctx.r7.u32,
       onGround = ctx.r8.u32, step = ctx.r9.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 240);
    const uint32_t middle = frame.Address(8), fromMiddle = frame.Address(32), toMiddle = frame.Address(96);
    const auto IsOf = [](uint32_t leg, uint32_t wanted) { return Load8(leg + kIsThere) != 0 && Signed8(Load8(leg)) == wanted; };
    // The middle of the hips: add up their places in the level, and divide by how many they are
    const uint32_t legCount = Load32(legs + kCount), data = Data(ctx, vehicle);
    double sum[3] = { Real(kZeroVector), Real(kZeroVector + 4), Real(kZeroVector + 8) };
    int32_t hips = 0;
    for (uint32_t i = 0; int32_t(i) < int32_t(legCount); ++i)
    {
        const uint32_t leg = Load32(legs + kFirstLeg) + i * kLegSize;
        if (!IsOf(leg, middleGroup))
            continue;
        // Where the bone of this hip is in the level {.., +40 its place}
        const uint32_t bone = SignedShort(data + 316) + SignedShort(leg + kHip) * kBoneSize + data;
        for (uint32_t axis = 0; axis < 3; ++axis)
            sum[axis] = Single(Real(bone + 40 + axis * 4) + sum[axis]);
        ++hips;
    }
    const double one = Real(kOne), share = hips > 0 ? Single(one / Single(double(hips))) : one;
    for (uint32_t axis = 0; axis < 3; ++axis)
        StoreFloat(middle + axis * 4, hips > 0 ? Single(sum[axis] * share) : sum[axis]);
    // A matrix {size, +4 the directions, +40 the place} from that middle to the level, and the way back
    StoreFloat(fromMiddle, one);
    Copy(fromMiddle + 4, directions, 36);
    Copy(fromMiddle + 40, middle, 12);
    Call(ctx, base, matrix4x3_inverse, fromMiddle, toMiddle);
    // Now move each leg
    uint32_t last = fromMiddle;
    for (uint32_t i = 0; int32_t(i) < int32_t(Load32(legs + kCount)); ++i)
    {
        if (!IsOf(Load32(legs + kFirstLeg) + i * kLegSize, group))
            continue;
        const uint32_t stands = (Load32(onGround) & ShiftBit(i)) != 0 ? 1 : 0;
        ctx.f1.f64 = angle;
        last = Call(ctx, base, walker_turn_leg, legs, vehicle, i, stands, fromMiddle, toMiddle, step);
    }
    return last;
})

// Moves one leg of a walking vehicle: finds out where its foot belongs, and tells the joints at the hip and at the knee how to bend so that it
// gets there.
//   In:  r3 legs: the legs in the vehicle's tag: {.., +20 each, 160 bytes: {.., +88 from the hip to the foot when the vehicle just stands, ..,
//                 +112 how long the leg is above the knee, +116 below it, .., +132 the bone of the hip (2 bytes), +134 of the knee (2 bytes)}}
//        r4 the vehicle
//        r5: which leg
//        r7 fromMiddle: a matrix from the middle of the legs to the level
//        r8 toMiddle: the way back
//        r9 step: how far the foot goes, seen from the middle
//        f1 angle: how far the leg turns around the middle
//   Out: r3 = nothing of use
// (name unconfirmed)
H3_REPLACE_INT(82579DB8, walker_turn_leg, {
    constexpr uint32_t kLegSize = 160, kFoot = 88, kUpperLength = 112, kLowerLength = 116, kHip = 132, kKnee = 134;  // of a leg
    constexpr uint32_t kBodySize = 144, kBoneSize = 52, kModelBoneSize = 92;
    const double angle = ctx.f1.f64;
    const uint32_t vehicle = ctx.r4.u32, leg = Load32(ctx.r3.u32 + 20) + ctx.r5.u32 * kLegSize;
    const uint32_t fromMiddle = ctx.r7.u32, toMiddle = ctx.r8.u32, step = ctx.r9.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 400);
    const uint32_t hipJoint = frame.Address(0), kneeJoint = frame.Address(4), direction = frame.Address(16), flatOld = frame.Address(32);
    const uint32_t foot = frame.Address(48), turn = frame.Address(64), hipMatrix = frame.Address(112);
    const auto Sine = [&](double of) { ctx.f1.f64 = of; Call(ctx, base, math_sine); return ctx.f1.f64; };
    const auto Cosine = [&](double of) { ctx.f1.f64 = of; Call(ctx, base, math_cosine); return ctx.f1.f64; };
    const auto Rotate = [&](uint32_t what, uint32_t around, double sine, double cosine) {
        ctx.f1.f64 = Single(sine);
        ctx.f2.f64 = Single(cosine);
        Call(ctx, base, vector3d_rotate_about_axis, what, around);
    };
    // The angle of a triangle that lies between two sides, opposite the third one
    const auto AngleOf = [&](double opposite, double side1, double side2) {
        ctx.f1.f64 = opposite;
        ctx.f2.f64 = side1;
        ctx.f3.f64 = side2;
        Call(ctx, base, triangle_get_angle);
        return ctx.f1.f64;
    };
    const auto Slope = [&](double up, double flat) { ctx.f1.f64 = up; ctx.f2.f64 = flat; Call(ctx, base, game_atan2); return ctx.f1.f64; };

    // Find the two joints: the vehicle's model says for each bone which part of the body belongs to it
    const uint32_t data = Data(ctx, vehicle), body = Load32(Load32(kPhysicsBodies) + 68) + uint32_t(uint16_t(Load32(data + 160))) * kBodySize;
    const uint32_t model = TagData(Load32(TagData(Load32(data)) + 64)), modelBones = Load32(model + 176), physics = TagData(Load32(model + 60));
    const uint32_t hip = SignedShort(leg + kHip), knee = SignedShort(leg + kKnee);
    const auto FindJoint = [&](uint32_t bone, uint32_t foundAt, uint32_t jointAt) {
        const uint32_t part = SignedShort(bone * kModelBoneSize + modelBones + 4);
        if (part == kNone || bone == kNone)
            return;
        Call(ctx, base, vehicle_find_wheel_of_part, foundAt, body, part, bone);
        Store32(jointAt, Load32(foundAt));
    };
    Store32(kneeJoint, Load32(kNoJoint));
    Store32(hipJoint, Load32(kNoJoint));
    FindJoint(hip, frame.Address(8), hipJoint);
    FindJoint(knee, frame.Address(12), kneeJoint);

    // Where the foot stands, seen from the middle: at the hip, and from there to the foot
    double hipAt[3], old[3], wanted[3];
    Copy(foot, leg + kFoot, 12);
    Call(ctx, base, matrix4x3_multiply, toMiddle, Signed16(Load16(data + 316)) + hip * kBoneSize + data, hipMatrix);
    for (uint32_t i = 0; i < 3; ++i)
    {
        hipAt[i] = Real(hipMatrix + 40 + i * 4);
        old[i] = Real(foot + i * 4);
        wanted[i] = Single(hipAt[i] + old[i]);
        StoreFloat(flatOld + i * 4, wanted[i]);
    }
    Copy(direction, flatOld, 12);
    // Turn that place around the middle. Its distance stays the same
    Call(ctx, base, vector3d_normalize, direction);
    if (const double distance = ctx.f1.f64; distance != Real(kZero))
    {
        const double cosine = Cosine(angle), sine = Sine(angle);
        Rotate(direction, kUpAxis, sine, cosine);
        for (uint32_t i = 0; i < 3; ++i)
            wanted[i] = Single(Real(direction + i * 4) * distance);
    }
    // From the hip to the new place, one step further
    for (uint32_t i = 0; i < 3; ++i)
        wanted[i] = Single(Real(step + i * 4) + Single(wanted[i] - hipAt[i]));

    // Seen from above, how long is the way from the hip to the foot? And how long is it in all?
    const auto FlatLength = [](const double (&way)[3]) {
        return Single(std::sqrt(Single(Single(way[0] * way[0]) + Single(way[1] * way[1]))));
    };
    const auto Length = [](const double (&way)[3], double flat) { return Single(std::sqrt(Single(flat * flat + Single(way[2] * way[2])))); };
    const double oldFlat = FlatLength(old), wantedFlat = FlatLength(wanted);
    const double oldLength = Length(old, oldFlat), wantedLength = Length(wanted, wantedFlat);
    // Both parts of the leg and the way from the hip to the foot are a triangle, so its three lengths tell how far the knee is bent
    const double upper = Real(leg + kUpperLength), lower = Real(leg + kLowerLength);
    const double wantedKnee = AngleOf(wantedLength, upper, lower), oldKnee = AngleOf(oldLength, upper, lower);
    // How far does the leg go to the side? Compare both directions from above, unless the foot is straight below the hip
    const auto StoreFlatDirection = [&](uint32_t at, const double (&way)[3], double length) {
        const bool isBelow = std::fabs(length) < Real(kAlmostNothing);
        const double scale = isBelow ? 1 : Single(Real(kOne) / length);
        StoreFloat(at, isBelow ? way[0] : Single(scale * way[0]));
        StoreFloat(at + 4, isBelow ? way[1] : Single(scale * way[1]));
    };
    StoreFlatDirection(flatOld, old, oldFlat);
    StoreFlatDirection(direction, wanted, wantedFlat);
    Call(ctx, base, vector2d_angle_between, flatOld, direction);
    const double sideways = ctx.f1.f64;
    // And how far up? The upper part's own angle in the triangle is added to the slope of the way to the foot
    const double wantedSlope = Slope(wanted[2], wantedFlat), oldSlope = Slope(old[2], oldFlat);
    const double wantedUpper = AngleOf(lower, upper, wantedLength), oldUpper = AngleOf(lower, upper, oldLength);

    // Tells a joint what is in "turn", together with how it stands in the physics model
    const auto TurnJoint = [&](uint32_t jointAt) {
        // {which of the body's parts (2 bytes), which joint of it (2 bytes)}
        const uint32_t list = Signed8(Load8(SignedShort(jointAt) * 12 + Load32(body + 116) + 2));
        const uint32_t joints = Load32(list * 24 + Load32(physics + 68) + 16);
        const uint32_t joint = Call(ctx, base, physics_model_joint_get, physics, joints + (SignedShort(jointAt + 2) << 4));
        // It joins two bones {.., +4 and +6 (2 bytes) which, +8 how it stands at the one, .., +60 at the other one}
        const uint32_t stands = Short(joint + 6) <= Short(joint + 4) ? joint + 60 : joint + 8;
        Call(ctx, base, matrix3x3_multiply, stands + 4, joint + 64, hipMatrix);
        Call(ctx, base, matrix3x3_multiply, hipMatrix, turn, turn);
        return Call(ctx, base, physics_joint_set_turn, body, Load32(jointAt), turn);
    };
    const uint32_t forward = turn, left = turn + 12, up = turn + 24;
    uint32_t last = flatOld;
    if (SignedShort(hipJoint) != kNone)
    {
        const double sidewaysSine = Sine(sideways), sidewaysCosine = Cosine(sideways);
        const double lift = Single(Single(wantedUpper + Single(wantedSlope)) - Single(oldUpper + Single(oldSlope)));
        const double liftSine = Sine(lift), liftCosine = Cosine(lift);
        // Begin with a joint that isn't turned. The axis for the turn to the side is another one when the leg isn't lifted; why isn't known
        Copy(turn, kForwardAxis, 36);
        if (lift == Real(kZero))
        {
            const uint32_t around = fromMiddle + 28;
            Rotate(forward, around, sidewaysSine, sidewaysCosine);
            Rotate(left, around, sidewaysSine, sidewaysCosine);
            Rotate(up, around, sidewaysSine, sidewaysCosine);
        }
        else
        {
            Rotate(up, left, sidewaysSine, sidewaysCosine);
            Rotate(forward, left, sidewaysSine, sidewaysCosine);
        }
        Rotate(forward, up, liftSine, liftCosine);
        Rotate(left, up, liftSine, liftCosine);
        last = TurnJoint(hipJoint);
    }
    if (SignedShort(kneeJoint) != kNone)
    {
        // The knee can only bend in one direction
        const double bend = Single(wantedKnee - oldKnee), sine = Sine(bend), cosine = Cosine(bend);
        Copy(turn, kForwardAxis, 36);
        Rotate(forward, up, sine, cosine);
        Rotate(left, up, sine, cosine);
        last = TurnJoint(kneeJoint);
    }
    return last;
})

// Chooses a game from a playlist's set by chance. Only games that all players can play are taken, and none that was chosen just before,
// unless that is allowed.
//   In:  r3 chosen: the games that were chosen before, 108 bytes each: {the level, +4 the name of the rules, ..}
//        r4 chosenCount: how many
//        r5 playerCount: how many players there are
//        r6 games: the set: {how many, +4 each, 120 bytes: {weight: how often it shall come, +4 how many players at least, +8 (byte) 1 = only
//                  as the first choice, .., +12 the level, +16 the name of the rules, ..}}
//        r7 mapBits: the sets of maps that all players have, one bit each
//        r8 isLaterChoice: 1 = not the first choice
//        r9 mapMayRepeat: 1 = the same level again is allowed
//        r10 rulesMayRepeat: 1 = the same rules again are allowed
//        on the stack bothMayRepeat: 1 = the same level with the same rules is allowed (byte)
//   Out: r3 = the game, or 0
// (name unconfirmed)
H3_REPLACE_INT(8257AFA8, games_choose_next, {
    constexpr uint32_t kGameSize = 120, kPlayers = 4, kOnlyFirst = 8, kLevel = 12, kRules = 16, kChosenSize = 108, kMapSets = 32;
    const uint32_t chosen = ctx.r3.u32, chosenCount = ctx.r4.u32, playerCount = ctx.r5.u32, games = ctx.r6.u32, mapBits = ctx.r7.u32;
    const bool isLaterChoice = True(ctx.r8.u32), mapMayRepeat = True(ctx.r9.u32), rulesMayRepeat = True(ctx.r10.u32);
    const bool bothMayRepeat = Load8(ctx.r1.u32 + 87) != 0;
    GuestFrame frame(ctx, base, 1040);
    const uint32_t aboutLevel = frame.Address(16);
    const int32_t gameCount = int32_t(Load32(games));
    const auto Game = [&](int32_t i) { return games + 4 + uint32_t(i) * kGameSize; };
    const auto CanBeChosen = [&](uint32_t game) {
        const uint32_t level = Load32(game + kLevel);
        // Was it chosen before?
        bool isSameMap = false, isSameRules = false;
        for (uint32_t i = 0; int32_t(i) < int32_t(chosenCount); ++i)
        {
            const uint32_t before = chosen + i * kChosenSize;
            isSameMap |= Load32(before) == level;
            isSameRules |= CompareTexts(game + kRules, before + 4) == 0;
        }
        // Do all players have the level? {its number, ..} for each bit
        uint32_t bit = 0;
        while (bit < kMapSets && Load32(kMapKinds + bit * 8) != level)
            ++bit;
        if (bit == kMapSets || (ShiftBit(bit) & mapBits) == 0)
            return false;
        if ((isSameMap && !mapMayRepeat) || (isSameRules && !rulesMayRepeat) || (isSameMap && isSameRules && !bothMayRepeat))
            return false;
        if ((isLaterChoice && Load8(game + kOnlyFirst) != 0) || int32_t(playerCount) < int32_t(Load32(game + kPlayers)))
            return false;
        return True(Call(ctx, base, level_table_find, Load32(kMatchLevels), level, aboutLevel));
    };
    // Add up the weights of all games that can be chosen
    uint32_t sum = 0;
    for (int32_t i = 0; i < gameCount; ++i)
        if (CanBeChosen(Game(i)))
            sum += Load32(Game(i));
    if (int32_t(sum) <= 0)
        return 0;
    // Take a number below the sum by chance, and go through the games again until their weights have used it up
    uint32_t left = Signed16(NextRandomBelow(LocalRandomSeed(), int16_t(sum)));
    for (int32_t i = 0; i < gameCount; ++i)
    {
        const uint32_t game = Game(i);
        if (!CanBeChosen(game))
            continue;
        const uint32_t weight = Load32(game);
        if (int32_t(left) < int32_t(weight))
            return game;
        left -= weight;
    }
    return 0;
})

// Two teams could agree to meet again and again, so that one of them wins easily. That is why a match against the same opponents counts less
// and less. This finds out how much it still counts for a user.
//   In:  r3 user: which user of this console
//        r4 playlist: the number of the playlist (2 bytes)
//        r5 lookBack: how many entries of the user's last opponents in this playlist are looked at
//        r6 noExperienceFrom: from how many meetings on there is no experience; 0 = always
//        r7 lessSkillFrom: from how many on the skill changes less; 0 = never less
//        r8 noSkillFrom: from how many on it doesn't change at all; 0 = always
//        r9 opponents: the accounts of the opponents, 8 bytes each
//        r10 opponentCount: how many
//        on the stack: where to put how many percent the skill changes, and where to put whether there is experience (byte)
//   Out: r3 = nothing of use
// (name unconfirmed)
H3_REPLACE_INT(8257C118, match_weigh_repeated_opponents, {
    constexpr uint32_t kUserSize = 4056, kIsThere = 1, kNoSkill = 0x100, kNoExperience = 0x200, kEntrySize = 10;
    const uint32_t user = ctx.r3.u32, playlist = ctx.r4.u32, lookBack = ctx.r5.u32, noExperienceFrom = ctx.r6.u32, lessSkillFrom = ctx.r7.u32;
    const uint32_t noSkillFrom = ctx.r8.u32, opponents = ctx.r9.u32, opponentCount = ctx.r10.u32;
    const uint32_t percentAt = Load32(ctx.r1.u32 + 84), hasExperienceAt = Load32(ctx.r1.u32 + 92);
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 128);
    const uint32_t account = frame.Address(0);
    // What the online service has said about this user, and the last opponents {how many, +4 each, 10 bytes: {the playlist (2 bytes), the account}}
    const uint32_t userAt = user * kUserSize;
    const bool isThere = (uint32_t(Load8(kUserFilesUsers + userAt)) & kIsThere) != 0;
    const uint32_t rights = isThere ? Load32(kUserFilesUserRights + userAt) | Load32(kUserFilesRightsMore) : 0;
    const uint32_t history = isThere ? kUserFilesUserOpponents + userAt : 0, historyCount = Load32(history);
    // How often has the user met each of them lately? The one that they met most often counts
    int32_t mostOften = 0;
    for (uint32_t i = 0; int32_t(i) < int32_t(opponentCount); ++i)
    {
        Store64(account, Load64(opponents + i * 8));
        int32_t met = 0, seen = 0;
        // The newest entry is the last one
        for (uint32_t left = historyCount; int32_t(left) > 0 && (seen == 0 || seen < int32_t(lookBack)); --left)
        {
            const uint32_t entry = history + 4 + (left - 1) * kEntrySize;
            if (Load16(entry) != uint32_t(uint16_t(playlist)))
                continue;
            ++seen;
            if (CompareBytes(entry + 2, account, 8) == 0)
                ++met;
        }
        mostOften = std::max(mostOften, met);
    }
    // The skill: 100 percent, then less and less, and at last nothing
    uint32_t percent = 0;
    if ((rights & kNoSkill) == 0 && (noSkillFrom == 0 || mostOften == 0 || mostOften < int32_t(noSkillFrom)))
    {
        percent = 100;
        if (lessSkillFrom != 0 && mostOften >= int32_t(lessSkillFrom))
            percent += Divide((lessSkillFrom - uint32_t(mostOften)) * 100, noSkillFrom - lessSkillFrom);
    }
    // The experience: all or nothing
    const bool isTooOften = noExperienceFrom != 0 && mostOften > 0 && mostOften >= int32_t(noExperienceFrom);
    Store32(percentAt, percent);
    Store8(hasExperienceAt, (rights & kNoExperience) == 0 && !isTooOften ? 1 : 0);
    return ctx.r3.u32;
})

// Is a playlist shown to a group of players? Some are hidden from those who may not play them, and some exist only on certain days.
//   In:  r3: the number of the playlist (2 bytes)
//        r4 session: the session of the group
//   Out: r3 = 1 or 0
// (name unconfirmed)
H3_REPLACE_INT(8257C3D8, playlist_is_shown, {
    constexpr uint32_t kAllMust = 132, kHides = 136, kHasTime = 140, kBegins = 80, kEnds = 88;  // of a playlist
    const uint32_t number = ctx.r3.u32, session = ctx.r4.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 112);
    const uint32_t playlist = Call(ctx, base, hopper_find_by_number, number);
    if (playlist == 0)
        return 0;
    // Who fulfils which rule, one bit for each player: {everybody, .., +24 the right country, .., +40 enough games, +44 not too many games, +48
    // enough experience, +52 not too much of it, +56 access, +60 the kind of account, ..}
    const uint32_t players = frame.Address(16);
    Call(ctx, base, matches_check_players, playlist, session, players);
    const uint32_t everybody = Load32(players);
    // Each of four rules has two settings: whether the playlist is hidden from those who break it, and whether all players must fulfil it or
    // only one of them
    const auto IsHiddenBy = [&](uint32_t rule, uint32_t fulfil) {
        if (Load8(playlist + kHides + rule) == 0)
            return false;
        return Load8(playlist + kAllMust + rule) != 0 ? fulfil != everybody : fulfil == 0;
    };
    bool isShown = Load32(players + 24) == everybody;
    if (IsHiddenBy(0, Load32(players + 40) & Load32(players + 44)) || IsHiddenBy(1, Load32(players + 48) & Load32(players + 52))
        || IsHiddenBy(2, Load32(players + 56)) || IsHiddenBy(3, Load32(players + 60)))
        isShown = false;
    if (Load8(playlist + kHasTime) == 0)
        return isShown ? 1 : 0;
    // It is shown only between two dates; 0 = no limit
    const uint32_t date = frame.Address(0);
    Call(ctx, base, system_get_date, date);
    const uint64_t now = Load64(date), begins = Load64(playlist + kBegins), ends = Load64(playlist + kEnds);
    if ((begins != 0 && begins > now) || (ends != 0 && ends < now))
        return 0;
    return isShown ? 1 : 0;
})

// Takes a request for a file apart. (The compiler makes such a function for each kind of object with functions of its own)
//   In:  r3 the request
//        r4 options: bit 0 = give its memory back, too
//   Out: r3 = the request
// (name unconfirmed)
H3_REPLACE_INT(8257E6E8, wanted_file_delete, {
    constexpr uint32_t kGiveBack = 1;
    const uint32_t request = ctx.r3.u32, options = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    // From now on it counts as a plain request again. End what is still going on
    Store32(request, kFileRequestFunctions);
    Call(ctx, base, wanted_file_end, request);
    if ((options & kGiveBack) != 0)
        Call(ctx, base, RtlFreeHeap, Call(ctx, base, library_global_get), 0u, request);
    return request;
})

// Marks the pages of a piece of memory as free.
//   In:  r3 pages: the memory in pages: {functions, +4 where its first page begins, .., +16 one bit for each page: 1 = used, .., +4092 where the
//                  number of used pages stands}
//        r4 piece: where the piece begins
//        r5 size: how large it is
//   Out: r3 = pages
// (name unconfirmed)
H3_REPLACE_INT(8257E848, page_memory_give_back, {
    const uint32_t pages = ctx.r3.u32, piece = ctx.r4.u32, size = ctx.r5.u32;
    // Which pages is it? A page that is used only partly belongs to it, too
    const uint32_t from = piece - Load32(pages + 4);
    const int32_t firstPage = int32_t(from) / int32_t(kPageSize), endPage = int32_t(from + size + kPageSize - 1) / int32_t(kPageSize);
    for (int32_t page = firstPage; page < endPage; ++page)
    {
        const uint32_t bits = pages + 16 + uint32_t(page >> 5) * 4;
        Store32(bits, Load32(bits) & ~ShiftBit(uint32_t(page) & 31));
    }
    // So many fewer are used now
    const uint32_t countAt = Load32(pages + 4092);
    Store32(countAt, Load32(countAt) - uint32_t(endPage) + uint32_t(firstPage));
    return pages;
})

// Prepares the memory of the network's heap: it is shared out in pages of 4096 bytes, and a store of small pieces takes its pages from there.
//   In:  r3 store: the store of small pieces
//        r4 the memory; may be 0
//        r5 size: how large it is
//        r6 countAt: where the number of used pages shall stand
//   Out: r3 = the store
// (name unconfirmed)
H3_REPLACE_INT(8257EBE0, page_memory_new, {
    constexpr uint32_t kHeadBits = 4076;
    const uint32_t store = ctx.r3.u32, memory = ctx.r4.u32, size = ctx.r5.u32, countAt = ctx.r6.u32;
    GuestFrame frame(ctx, base, 96);
    if (memory != 0)
    {
        // The first page says which of the others are used: {functions, +4 the first page behind it, +8 the end, +12 how many pages, +16 one bit for
        // each page, .., +4092 where the number of used pages stands}
        Call(ctx, base, library_object_end, memory);
        Store32(memory + 4092, countAt);
        Store32(memory + 4, memory + kPageSize);
        Store32(memory, kPageMemoryFunctions);
        Store32(memory + 8, memory + size);
        Call(ctx, base, memory_fill, memory + 16, 0u, kHeadBits);
        Store32(memory + 12, uint32_t(int32_t(size) / int32_t(kPageSize)) - 1);
        Store32(Load32(memory + 4092), 0);
    }
    // More arguments for the store lie on the stack. The first one is the memory; what the others mean isn't known
    Store32(frame.Address(4), memory);
    Store8(frame.Address(15), 1);
    Store8(frame.Address(23), 0);
    Store32(frame.Address(28), 4);
    Store32(frame.Address(36), 1024);
    Store8(frame.Address(47), 0);
    Call(ctx, base, sub_826F5968, store, kPieceSizes, kPieceSizesEnd, 2048u, 0u, 1024u, 0x100000u, kPieceStoreNumber);
    Store32(store, kPieceStoreFunctions);
    return store;
})

// Takes a store of small pieces apart, see page_memory_new.
//   In:  r3 the store
//        r4 options: bit 0 = give its own memory back, too
//   Out: r3 = the store
// (name unconfirmed)
H3_REPLACE_INT(8257ECD0, page_pool_delete, {
    constexpr uint32_t kGiveBack = 1;
    const uint32_t store = ctx.r3.u32, options = ctx.r4.u32;
    GuestFrame frame(ctx, base, 32);
    // First what every such store has
    Call(ctx, base, sub_826F7260, store);
    if ((options & kGiveBack) != 0 && store != 0)
        Call(ctx, base, RtlFreeHeap, Call(ctx, base, library_global_get), 0u, store);
    return store;
})
