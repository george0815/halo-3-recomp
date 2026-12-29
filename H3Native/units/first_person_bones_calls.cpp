// Moves the arms and the weapon that a player sees in first person: mixes all animations that play, and works out where each bone is.
//
// It calls other functions of the game and changes its memory, in the same order as the original.
// H3Native/README.md explains how to read this function; names are guesses.

#include "game/game_state_layout.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/string_names.h"

#include <algorithm>
#include <bit>
#include <cmath>
#include <cstdint>

namespace names = h3::native::names;  // the game's own names for parts, animations and values

H3_GAME_FUNCTION(8209D1A0, matrix4x3_multiply);
H3_GAME_FUNCTION(820DB468, animation_state_record_initialize);
H3_GAME_FUNCTION(820DB4C8, animation_state_record_clear);
H3_GAME_FUNCTION(820DCD10, record44_reset);
H3_GAME_FUNCTION(820E0028, animation_graph_find_animation);
H3_GAME_FUNCTION(820ED738, object_play_animation);
H3_GAME_FUNCTION(820EDAF8, animation_state_seek);
H3_GAME_FUNCTION(8210FB00, eased_movement_get_part);
H3_GAME_FUNCTION(8210FC30, orientation_interpolate);
H3_GAME_FUNCTION(8211A2E8, interpolator_start);
H3_GAME_FUNCTION(8211A438, game_tan);  // tan
H3_GAME_FUNCTION(8211A510, atan_double);
H3_GAME_FUNCTION(8211A5F8, matrix3x3_from_angles);
H3_GAME_FUNCTION(82130378, weapon_ammo_total);
H3_GAME_FUNCTION(8228E698, weapon_animation_start);
H3_GAME_FUNCTION(8228F050, animation_channel_update_with_overlay);
H3_GAME_FUNCTION(822FB1A8, animation_with_blends_update);
H3_GAME_FUNCTION(822FB350, animation_channel_sample_with_layers);
H3_GAME_FUNCTION(822FC408, animation_graph_get_animation);
H3_GAME_FUNCTION(822FC828, nodes_compose);
H3_GAME_FUNCTION(822FC8D0, nodes_turn_over_part);
H3_GAME_FUNCTION(8231E108, object_play_value_animations);
H3_GAME_FUNCTION(8258E090, memory_copy);  // memcpy

namespace
{
    using namespace h3::native;
    namespace tls = h3::native::game::tls;  // the list of each thread: where the parts of the game's state are
    using namespace h3::native::objects::call_helpers;
    using objects::Load16;
    using objects::Load32;
    using objects::Load8;
    using objects::ShiftBit;
    using objects::Single;
    using objects::TlsSlot;
    namespace ppc = cseries::ppc;

    using objects::LoadFloat;
    // What each of the four players at this console holds {+0 bits, .., +9128 to +9200 how the weapon swings, +9200 the view}
    constexpr uint32_t kPlayerSize = 9264, kHandSize = 4540, kFirstHand = 48;
    constexpr uint32_t kBones = 128, kNodeSize = 32;  // where the bones are, next to the bones they hang on
    constexpr uint32_t kMatrixSize = 52;
    constexpr uint32_t kNoAnimation = 0x8000;  // from here on, the upper halves of an animation's two numbers mean "none"

    // {.., +8 which animation, +10 its number, .., +17 it plays}
    bool Plays(uint32_t channel) { return Load8(channel + 17) != 0 && Load32(channel) != kNone && Load16(channel + 10) < kNoAnimation; }

    // Lays one part of a model over the pose: the usual place of each bone, for models whose bones have other numbers here
    void PlaceBones(uint32_t model, uint32_t numbers, uint32_t nodes)
    {
        const uint32_t one = std::bit_cast<uint32_t>(LoadFloat(kOne));
        for (int32_t bone = 0; bone < int32_t(Load32(model + 48)); bone = int16_t(bone + 1))
        {
            const int32_t number = int16_t(Load32(numbers + uint32_t(bone) * 4));
            if (number == -1)
                continue;
            const uint32_t from = Load32(model + 52) + uint32_t(bone) * 96, node = nodes + uint32_t(number) * kNodeSize;
            Copy(node, from + 24, 16);       // how it is turned
            Copy(node + 16, from + 12, 12);  // where it is
            Store32(node + 28, one);         // its size
        }
    }
}

// Works out how the arms and the weapon look now that one player sees in one of their hands.
//   In:  r3 which player at this console, r4 which hand
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82475CE0, first_person_update_bones, {
    ppc::FlushModeOff flushModeOff(ctx);
    enum : uint32_t { kKnowsArms = 4, kKnowsWeapon = 8, kKnowsCamera = 16, kWasMade = 2, kHasSecondMove = 2 };
    constexpr uint32_t kUsualNode = 0x8203AAA8, kBehindView = 0x8203AA90, kCameraSize = 968;
    constexpr uint32_t kAlmostNone = 0x8202490C, kSlow = 0x82022DB8, kQuick = 0x8203385C, kZeroAngle = 0x82000CA0, kFullPart = 0x8203385C;
    constexpr uint32_t kNeedler = 2, kMagazineEmptyFrames = 44;
    const uint32_t player = ctx.r3.u32, which = ctx.r4.u32;
    GuestFrame frame(ctx, base, 320);
    const uint32_t held = TlsSlot(ctx, tls::kFirstPersonWeapons) + player * kPlayerSize, hand = held + which * kHandSize + kFirstHand;
    const uint32_t channel = hand + 44, object = Load32(hand + 12);
    // Nothing in this hand
    if ((Load32(hand) & kKnowsArms) == 0 || (Load32(hand) & kKnowsWeapon) == 0 || object == kNone || Load32(hand + 28) == kNone)
        return player;
    const uint32_t weapon = Data(ctx, object), definition = TagData(Load32(weapon)), weaponModel = TagData(Load32(hand + 28));
    const uint32_t state = frame.Address(80), animationAt = frame.Address(16), request = frame.Address(32);
    const uint32_t armsModel = Load32(hand + 20) != kNone ? TagData(Load32(hand + 20)) : 0;
    Call(ctx, base, animation_state_record_initialize, state);

    // Every bone begins at its usual place
    const uint32_t graph = TagData(Load32(hand + 168));
    Store32(hand + 1132, graph != 0 ? uint32_t(int32_t(int16_t(Load32(graph + 20)))) : 0);
    const uint32_t nodes = TlsSlot(ctx, tls::kFirstPersonBones) + (player * 2 + which) * kBones * kNodeSize;
    for (int32_t i = 0; i < int32_t(Load32(hand + 1132)); ++i)
        Copy(nodes + uint32_t(i) * kNodeSize, kUsualNode, kNodeSize);
    if (armsModel != 0)
        PlaceBones(armsModel, hand + 360, nodes);
    PlaceBones(weaponModel, hand + 616, nodes);

    const double zero = LoadFloat(kZero), one = LoadFloat(kOne);
    // Lays an animation over the pose, as much as "part" says
    const auto Lay = [&](uint32_t animation, double part) {
        ctx.f1.f64 = part;
        Call(ctx, base, animation_with_blends_update, animation, 0u, 0u, 0u, Load32(hand + 1132), nodes, 0u, 0u);
    };
    const auto Seek = [&](double picture) {
        ctx.f1.f64 = picture;
        Call(ctx, base, animation_state_seek, state);
    };
    const auto Start = [&](uint32_t numbers) { return True(Call(ctx, base, object_play_animation, channel, state, Load32(numbers), 0u)); };
    // The animation that "state" plays {.., +16 (2 bytes) how many pictures it has}
    const auto Animation = [&]() -> uint32_t {
        return Short(state + 10) >= 0 ? Call(ctx, base, animation_graph_get_animation, TagData(Load32(state)), Load32(state + 8)) : 0;
    };

    const bool isActive = Load32(channel + 124) != kNone && (Load16(channel + 128) >> 6 & 1) != 0 && Plays(channel);
    if (isActive)
    {
        ctx.f1.f64 = one;
        Call(ctx, base, animation_channel_update_with_overlay, channel, 0u, 0u, 0u, Load32(hand + 1132), nodes, 0u, 0u);
        if (armsModel != 0)
            Call(ctx, base, object_play_value_animations, object, armsModel, channel, 0u, Load32(hand + 1132), nodes);

        // The weapon swings with the view, but not while an animation plays that doesn't want it
        uint32_t animation = 0;
        bool swings = true;
        if (Load16(channel + 10) < kNoAnimation)
        {
            const int32_t number = int16_t(Load32(channel + 8));
            Store32(animationAt, 0);
            if (number >= 0)
            {
                Call(ctx, base, animation_graph_find_animation, TagData(Load32(channel)), Load32(channel + 8), 0u, animationAt);
                animation = Load32(animationAt);
            }
        }
        if (animation != 0 && (Load16(animation + 10) & 16) != 0)
            swings = false;
        const uint32_t swinging = held + 9128;
        ctx.f1.f64 = LoadFloat(swings ? kSlow : kQuick);
        Call(ctx, base, interpolator_start, swinging, swings ? 1u : 0u);
        double part = 0.0;
        if (LoadFloat(swinging + 4) != zero)
        {
            Call(ctx, base, eased_movement_get_part, swinging);
            part = ctx.f1.f64;
        }
        if (part > LoadFloat(kAlmostNone))
        {
            if (Plays(hand + 220))
                Lay(hand + 220, part);
            if (Plays(hand + 272))
                Lay(hand + 272, Single(Single(LoadFloat(weapon + 408) + LoadFloat(kHalf)) * part));
            bool hasSway = false;
            if (Load16(hand + 326) < kNoAnimation && Start(hand + 324))
            {
                ctx.f1.f64 = LoadFloat(held + 9168);
                ctx.f2.f64 = LoadFloat(held + 9188);
                ctx.f3.f64 = part;
                Store32(frame.Address(4), 0);
                Call(ctx, base, animation_channel_sample_with_layers, state, 0u, 0u, 0u, 0u, Load32(hand + 1132), nodes);
                hasSway = true;
            }
            if (Load16(hand + 330) < kNoAnimation && Start(hand + 328))
            {
                // Each picture of this animation is the weapon at the end of one way of swinging
                if (Short(Animation() + 16) >= 9)
                {
                    const auto Swing = [&](uint32_t valueAt, double picture, double opposite) {
                        const double value = LoadFloat(valueAt);
                        if (value > zero)
                        {
                            Seek(picture);
                            Lay(state, Single(LoadFloat(valueAt) * part));
                        }
                        else if (value < zero)
                        {
                            Seek(opposite);
                            Lay(state, -Single(LoadFloat(valueAt) * part));
                        }
                    };
                    Swing(held + 9152, 0.0, 1.0);
                    Swing(held + 9156, 3.0, 2.0);
                    if (!hasSway)
                    {
                        Swing(held + 9168, 4.0, 5.0);
                        Swing(held + 9172, 7.0, 6.0);
                    }
                    if (LoadFloat(hand + 336) > zero)
                    {
                        Seek(8.0);
                        Lay(state, Single(LoadFloat(hand + 336) * part));
                    }
                }
                else
                {
                    Store16(hand + 328, kNone);
                    Store16(hand + 330, kNone);
                }
            }
        }

        // An animation whose pictures show how much ammunition there is
        if (Load16(hand + 334) < kNoAnimation)
        {
            const uint32_t numbers = Load32(hand + 332);
            uint32_t started = 0;
            if (Load32(channel + 124) != kNone)
            {
                Call(ctx, base, record44_reset, request);
                Store32(request + 8, numbers);
                Store16(request + 12, 0);
                Store32(request, Load32(channel + 124));
                started = Call(ctx, base, weapon_animation_start, channel, state, request);
            }
            if (True(started))
            {
                const uint32_t shown = Animation(), move = Load32(channel + 144);
                int32_t picture;
                if (Load16(definition + 1030) == kNeedler && (move == names::kReloadEmpty || move == names::kReloadFull))
                {
                    // While it is loaded, the number goes up from what is left to what there will be
                    uint32_t rounds = Load16(weapon + 574);
                    const int32_t done = int16_t(Load16(weapon + 568) - Load16(weapon + 566));
                    if (done >= int32_t(kMagazineEmptyFrames))
                    {
                        const uint32_t magazine = Load32(definition + 1096);
                        const double wanted = Single(Single(double(done - int32_t(kMagazineEmptyFrames))) * LoadFloat(kFullPart));
                        const double ready = wanted < one ? wanted : one;
                        const uint32_t left = Call(ctx, base, weapon_ammo_total, object, 0u, 0u);
                        const int32_t most = Short(magazine + 10), all = int16_t(left + Load16(Data(ctx, object) + 574));
                        const int32_t missing = (all < most ? all : most) - int32_t(int16_t(rounds));
                        rounds += ToWhole(Single(Single(double(missing)) * ready));
                    }
                    picture = int16_t(rounds);
                }
                else
                {
                    const int32_t last = Short(shown + 16) - 1, rounds = Short(weapon + 574);
                    picture = std::min(std::max(rounds, 0), last);
                }
                Seek(Single(double(picture)));
                Lay(state, one);
            }
        }

        // Going over from another pose, which was noted after this one
        if ((Load32(held) & kHasSecondMove) != 0 && LoadFloat(channel + 108) != zero)
        {
            const int32_t count = int16_t(Load32(hand + 1132));
            Call(ctx, base, eased_movement_get_part, channel + 104);
            const double gone = ctx.f1.f64;
            if (!(std::fabs(Single(gone - one)) < LoadFloat(kAlmostNone)))
                for (int32_t i = 0; i < count; ++i)
                {
                    const uint32_t node = nodes + uint32_t(i) * kNodeSize;
                    ctx.f1.f64 = gone;
                    Call(ctx, base, orientation_interpolate, node + 2048, node, 0u, node);
                }
        }
    }

    // From bones that hang on each other to places next to the camera. The weapon isn't in the middle: a designer has moved it
    const uint32_t matrix = state, offset = definition + 1240, matrices = hand + 1140;
    const auto MakeMatrix = [&](uint32_t place) {
        constexpr uint32_t kOnes = 1u << 0 | 1u << 1 | 1u << 5 | 1u << 9;  // the size, and one number of each direction
        for (uint32_t i = 0; i < 10; ++i)
            StoreFloat(matrix + i * 4, (kOnes >> i & 1) != 0 ? one : zero);
        Copy(matrix + 40, place, 12);
    };
    MakeMatrix(offset);
    Store32(held, Load32(held) | kWasMade);
    Store32(hand + 1136, Load32(hand + 1132));
    const int32_t first = Short(hand + 1128), second = Short(hand + 1130);
    const uint32_t bones = TagData(Load32(channel + 124));
    if (first != -1 && second != -1)
        Call(ctx, base, nodes_turn_over_part, bones, matrices, nodes, matrix, uint32_t(first), uint32_t(second));
    else
        Call(ctx, base, nodes_compose, bones, 0u, Load32(bones + 20), matrices, nodes, matrix);

    // The bone by which the animations move the camera ("camera_control") is kept apart, without that offset
    if (const uint32_t cameraBone = Load32(hand + 4468); cameraBone != kNone)
    {
        Call(ctx, base, memory_copy, hand + 4472, matrices + cameraBone * kMatrixSize, kMatrixSize);
        for (uint32_t i = 0; i < 3; ++i)
            StoreFloat(hand + 4512 + i * 4, Single(LoadFloat(hand + 4512 + i * 4) - LoadFloat(offset + i * 4)));
        Store32(hand, Load32(hand) | kKnowsCamera);
    }
    else
        Store32(hand, Load32(hand) & ~kKnowsCamera);

    // Turn everything, so that it stays at the same place of the picture if the view gets wider or narrower
    const uint32_t camera = TlsSlot(ctx, tls::kObservers) + player * kCameraSize;
    ctx.f1.f64 = Single(LoadFloat(camera + 376) * LoadFloat(kHalf));
    Call(ctx, base, game_tan);
    const double wide = Single(ctx.f1.f64);
    ctx.f1.f64 = std::bit_cast<double>(Load64(kZeroAngle));
    Call(ctx, base, atan_double);
    const double yaw = Single(ctx.f1.f64);
    ctx.f1.f64 = Single(LoadFloat(camera + 412) * wide);
    Call(ctx, base, atan_double);
    const double pitch = Single(ctx.f1.f64);
    ctx.f1.f64 = -yaw;
    ctx.f2.f64 = -pitch;
    ctx.f3.f64 = zero;
    Call(ctx, base, matrix3x3_from_angles, matrix + 4);
    StoreFloat(matrix, one);
    const uint32_t played = TagData(Load32(channel + 124));
    Copy(matrix + 40, kBehindView, 12);
    const int32_t count = played != 0 ? int16_t(Load32(played + 20)) : 0;
    for (int32_t i = 0; i < count; ++i)
        if (uint32_t(i) != Load32(hand + 4468))
        {
            const uint32_t bone = matrices + uint32_t(i) * kMatrixSize;
            Call(ctx, base, matrix4x3_multiply, matrix, bone, bone);
        }
    return Call(ctx, base, animation_state_record_clear, state);
})
