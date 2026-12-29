// Positions and sizes out of animations that store only some pictures ("keys"), steps of what characters do (boarding, smashing,
// landing, throwing grenades, leaving seats), effects of impacts, steps of walking vehicles, and unpacking what isn't packed.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "cseries/whole_numbers.h"
#include "game/game_state_layout.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/motor_names.h"
#include "types/string_names.h"

#include <algorithm>
#include <bit>
#include <cmath>
#include <cstdint>
#include <optional>

H3_GAME_FUNCTION(82081428, math_cosine);  // cos
H3_GAME_FUNCTION(820817B0, memory_copy_fast);
H3_GAME_FUNCTION(8209A080, object_get_origin);
H3_GAME_FUNCTION(8209A6A8, unit_get_eye_place);
H3_GAME_FUNCTION(8209B308, vector3d_normalize);
H3_GAME_FUNCTION(8209C9F8, teams_are_enemies);
H3_GAME_FUNCTION(8209CB80, object_get_velocities);
H3_GAME_FUNCTION(8209FCB8, object_get_center_of_mass);
H3_GAME_FUNCTION(8209FF18, object_early_mover_transform_point);
H3_GAME_FUNCTION(820A8988, object_changed);
H3_GAME_FUNCTION(820AC748, object_try_and_get_and_verify_type);
H3_GAME_FUNCTION(820BAB88, cluster_reference_from_point);
H3_GAME_FUNCTION(820D9470, unit_choose_next_weapon);
H3_GAME_FUNCTION(820DD8D8, motor_slot_interrupt);
H3_GAME_FUNCTION(820E2B70, object_set_velocities_and_wake);
H3_GAME_FUNCTION(820E2F78, object_set_fixed_in_physics);
H3_GAME_FUNCTION(820E3258, object_place_with_children);
H3_GAME_FUNCTION(820E83C0, vector3d_clamp_length);
H3_GAME_FUNCTION(820EE150, unit_draw_wanted_weapon);
H3_GAME_FUNCTION(820F53B0, object_set_vector_192);
H3_GAME_FUNCTION(820F64D0, material_hit_find_effects);
H3_GAME_FUNCTION(820F6A10, impact_make_effect_places);
H3_GAME_FUNCTION(820F6D30, effect_new_data_initialize);
H3_GAME_FUNCTION(820F6DD8, effect_make);  // effect_create_at_object_helper
H3_GAME_FUNCTION(820F82A8, quaternion_from_vectors);
H3_GAME_FUNCTION(820F83A8, sound_start_at_place);
H3_GAME_FUNCTION(820FCF30, object_markers_get);
H3_GAME_FUNCTION(82102240, object_get_definition_of_record);
H3_GAME_FUNCTION(821031D8, unit_child_iterator_next);
H3_GAME_FUNCTION(8210F7E8, unit_get_damage_owner);
H3_GAME_FUNCTION(82143A28, game_fmod);  // fmod
H3_GAME_FUNCTION(8228EFF0, object_has_animation);
H3_GAME_FUNCTION(822FA840, animation_channel_check_last_frame);
H3_GAME_FUNCTION(822FA988, animation_channel_set_fraction);
H3_GAME_FUNCTION(822FA9F0, animation_channel_advance_to);
H3_GAME_FUNCTION(822FB898, animation_channel_get_primary_keyframe_time);
H3_GAME_FUNCTION(82314990, bitstream_read_byte);
H3_GAME_FUNCTION(82314AE8, unpack_get_more_bits);
H3_GAME_FUNCTION(82314BB0, inflate_bits_read);
H3_GAME_FUNCTION(82314DB0, unpack_write_out);
H3_GAME_FUNCTION(82318A80, object_move_and_tell);
H3_GAME_FUNCTION(8231B998, object_detach);
H3_GAME_FUNCTION(8231BB18, object_set_hidden);
H3_GAME_FUNCTION(82327B38, unit_seat_test_flag);
H3_GAME_FUNCTION(82327BB0, unit_find_driver_and_gunner);
H3_GAME_FUNCTION(8232B900, unit_melee);
H3_GAME_FUNCTION(8232DC58, unit_throw_out_rider);
H3_GAME_FUNCTION(8232DFE0, unit_ask_to_change_seat);
H3_GAME_FUNCTION(8232F468, object_inherit_root_slot_flags);
H3_GAME_FUNCTION(8233C850, vehicle_repair_when_left);
H3_GAME_FUNCTION(8233E620, motor_submit_task);
H3_GAME_FUNCTION(82344510, projectile_stick);
H3_GAME_FUNCTION(82345FC8, unit_place_beside_vehicle);
H3_GAME_FUNCTION(82347328, biped_weigh_down_vehicle);
H3_GAME_FUNCTION(823513E8, weapon_can_be_stowed);
H3_GAME_FUNCTION(82351508, unit_take_into_hand);
H3_GAME_FUNCTION(82355EC8, motor_find_slot_of_action);
H3_GAME_FUNCTION(82355F60, biped_stand_up_from_fall);
H3_GAME_FUNCTION(8235CE28, item_take_in_hand);
H3_GAME_FUNCTION(823615A0, boarding_get_exit_animation);
H3_GAME_FUNCTION(82361B20, object_get_keyframe_state);
H3_GAME_FUNCTION(823749F0, vehicle_turn_wish);
H3_GAME_FUNCTION(8237B868, action_smash_update);
H3_GAME_FUNCTION(8237F7B0, unit_throw_away_grenade);
H3_GAME_FUNCTION(8237FAE0, unit_get_throw_velocity);
H3_GAME_FUNCTION(8238B4E8, perched_unit_choose_animation);
H3_GAME_FUNCTION(8238B5D8, biped_update_turn_side);
H3_GAME_FUNCTION(82519440, actor_begin_entering_seat);
H3_GAME_FUNCTION(82519790, ai_user_entered_vehicle);
H3_GAME_FUNCTION(8251BFB0, actors_learn_of_thrown_grenade);
H3_GAME_FUNCTION(8251D5F8, actor_get_grenade_velocity);
H3_GAME_FUNCTION(8258F458, game_abort);
H3_GAME_FUNCTION(8259FE40, SwitchToFiber);

namespace
{
    using namespace h3::native::objects::call_helpers;
    namespace objects = h3::native::objects;
    namespace tls = h3::native::game::tls;  // the list of each thread: where the parts of the game's state are
    namespace ppc = h3::native::cseries::ppc;
    using namespace h3::native::cseries::whole_numbers;
    using h3::native::Call;
    using h3::native::GuestFrame;
    using objects::Load16;
    using objects::Load32;
    using objects::Load8;
    using objects::ShiftBit;
    using objects::Single;
    using objects::TlsSlot;

    // Where the addresses of some of the game's tables are in the thread's list

    // Places in the game's memory
    constexpr uint32_t kPerStep = 0x82000A04;  // 1 / 8192
    constexpr uint32_t kPerRandom = 0x82000B34;  // 1 / 65535
    constexpr uint32_t kUsualHit = 0x82022510;  // 0.8 seconds
    constexpr uint32_t kWeakest = 0x82022514;  // 0.6
    constexpr uint32_t kFastestOut = 0x82024264;  // 5: how fast it may leave
    constexpr uint32_t kTiny = 0x8202490C;  // 0.0001
    constexpr uint32_t kWholeTurn = 0x820249C8;  // 6.2831855: 2 pi
    constexpr uint32_t kMinusHalf = 0x820254E4;  // -0.5
    constexpr uint32_t kSlower = 0x820265BC;  // 0.9
    constexpr uint32_t kBlendTime = 0x8202AEE0;  // 0.26666668: 0.27 seconds
    constexpr uint32_t kMinusOne = 0x82032938;  // -1
    constexpr uint32_t kPressSeconds = 0x8203385C;  // 0.2
    constexpr uint32_t kSlowWish = 0x82033BC0;  // 0.25
    constexpr uint32_t kNothing = 0x8203AA78;  // 0.001
    constexpr uint32_t kForwards = 0x8203AACC;  // the direction 1, 0, 0
    constexpr uint32_t kUpwards = 0x8203AAE4;  // the direction 0, 0, 1
    constexpr uint32_t kWeakRange = 0x82058C5C;  // 0.8
    constexpr uint32_t kObjectAnimationEvent = 0x820EBB20;  // the function that hears of events in animations
    constexpr uint32_t kPlainMaterials = 0x827832DC;  // the usual list of what happens on materials
    constexpr uint32_t kPerStepKept = 0x827C8888;  // the same number, kept in the game's data after the first use
    constexpr uint32_t kPerStepIsKept = 0x827C88A4;  // bit 1: it is there already
    constexpr uint32_t kGameGlobalsTag = 0x827CF604;  // the tag with settings of the game

    namespace names = h3::native::names;
    namespace actions = h3::native::actions;
    namespace motor_tasks = h3::native::motor_tasks;

    // Animations that store only some pictures, the "keys": what is between them is worked out. Behind the head of the animation, for each
    // part of the body, is a number: the upper 20 bits say which of all keys is its first one, the lower 12 bits how many it has.
    //   keySize: how many bytes say at which picture a key is, 1 or 2
    //   part: 0 for the positions (3 numbers), 4 for the sizes (1 number)
    //   share: how far it is on the way to the next picture; without one, exactly this picture is wanted
    uint32_t KeyedNumbers(uint32_t animation, uint32_t node, uint32_t picture, std::optional<double> share, uint32_t result, uint32_t keySize,
        uint32_t part)
    {
        const bool isSize = part != 0;
        const uint32_t numbers = isSize ? 1 : 3, valueSize = numbers * 4, out = result + (isSize ? 28 : 16);
        const uint32_t picturesAt = Load32(animation + 24 + part), valuesAt = Load32(animation + 36 + part);
        const uint32_t keys = Load32(Load32(animation + 12 + part) + node * 4 + animation);
        const uint32_t firstKey = keys >> 12, count = keys & 0xFFF;
        const auto PictureOf = [&](uint32_t key) {
            const uint32_t at = animation + picturesAt + (firstKey + key) * keySize;
            return keySize == 1 ? uint32_t(Load8(at)) : uint32_t(Load16(at));
        };
        // The last key that isn't behind this picture: look in the middle, and go on in one of the halves
        uint32_t key = 0, behind = count, seen = animation;
        while (int32_t(behind) > int32_t(key + 1))
        {
            const uint32_t middle = (behind + key) >> 1;
            seen = PictureOf(middle);
            (seen <= picture ? key : behind) = middle;
        }
        const uint32_t value = animation + valuesAt + (firstKey + key) * valueSize;
        const uint32_t leftover = isSize ? seen : Load32(value + 8);
        Copy(out, value, valueSize);
        // Between this key and the next one: a straight line
        if (int32_t(key + 1) >= int32_t(count))
            return leftover;
        const uint32_t keyPicture = PictureOf(key);
        if (!share && picture == keyPicture)
            return leftover;
        const auto Fraction = [](uint32_t number) { return Single(double(int32_t(number))); };
        const double length = double(int32_t(PictureOf(key + 1) - keyPicture));
        const double now = share ? Single(Fraction(picture) + *share) : Fraction(picture);
        const double part1 = Single(Single(1.0 / length) * Single(now - Fraction(keyPicture)));
        for (uint32_t i = 0; i < numbers; ++i)
        {
            const double before = Real(out + i * 4);
            StoreFloat(out + i * 4, Single(Single(Real(value + valueSize + i * 4) - before) * part1 + before));
        }
        return leftover;
    }

    // Asks a character's state to begin a task and an action with an animation
    //   request: 28 bytes of the stack
    uint32_t AskToBegin(PPCContext& ctx, uint8_t* base, uint32_t unit, uint32_t request, uint32_t task, uint32_t action, uint32_t stance,
        uint32_t animation)
    {
        Store8(request, 1);
        Store8(request + 1, 0);
        Store32(request + 4, task);
        Store32(request + 8, action);
        Store32(request + 12, stance);
        Store32(request + 16, animation);
        StoreFloat(request + 20, Real(kBlendTime));
        Store8(request + 24, 0);
        Store8(request + 25, 0);
        return Call(ctx, base, motor_submit_task, unit, request);
    }

    // The nearest number that is in a range
    double Limit(double number, double lowest, double highest)
    {
        const double atLeast = number > lowest ? number : lowest;
        return atLeast < highest ? atLeast : highest;
    }
}

// For animations that store only some pictures ("keys"): the position of a part of the body, also between two pictures. One byte says at
// which picture a key is.
//   In:  r3 animation: the packed animation
//        r4 node: which part of the body
//        r5 the picture
//        r9 result: gets it at +16
//        f1 share: how far it is on the way to the next picture, 0 to 1
//   Out: r3 = nothing of use
H3_REPLACE_INT(82308128, animation_codec_byte_keyframe_get_position_between, {
    ppc::FlushModeOff flushModeOff(ctx);
    return KeyedNumbers(ctx.r3.u32, ctx.r4.u32, ctx.r5.u32, ctx.f1.f64, ctx.r9.u32, 1, 0);
})

// For animations that store only some pictures ("keys"): the size of a part of the body, also between two pictures. One byte says at
// which picture a key is.
//   In:  r3 animation: the packed animation
//        r4 node: which part of the body
//        r5 the picture
//        r9 result: gets it at +28
//        f1 share: how far it is on the way to the next picture, 0 to 1
//   Out: r3 = nothing of use
H3_REPLACE_INT(82308290, animation_codec_byte_keyframe_get_scale_between, {
    ppc::FlushModeOff flushModeOff(ctx);
    return KeyedNumbers(ctx.r3.u32, ctx.r4.u32, ctx.r5.u32, ctx.f1.f64, ctx.r9.u32, 1, 4);
})

// For animations that store only some pictures ("keys"): the position of a part of the body in one picture. One byte says at which
// picture a key is.
//   In:  r3 animation: the packed animation
//        r4 node: which part of the body
//        r5 the picture
//        r9 result: gets it at +16
//   Out: r3 = nothing of use
H3_REPLACE_INT(82308540, animation_codec_byte_keyframe_get_position, {
    ppc::FlushModeOff flushModeOff(ctx);
    return KeyedNumbers(ctx.r3.u32, ctx.r4.u32, ctx.r5.u32, std::nullopt, ctx.r9.u32, 1, 0);
})

// For animations that store only some pictures ("keys"): the size of a part of the body in one picture. One byte says at which picture a
// key is.
//   In:  r3 animation: the packed animation
//        r4 node: which part of the body
//        r5 the picture
//        r9 result: gets it at +28
//   Out: r3 = nothing of use
H3_REPLACE_INT(823086B0, animation_codec_byte_keyframe_get_scale, {
    ppc::FlushModeOff flushModeOff(ctx);
    return KeyedNumbers(ctx.r3.u32, ctx.r4.u32, ctx.r5.u32, std::nullopt, ctx.r9.u32, 1, 4);
})

// For animations that store only some pictures ("keys"): the position of a part of the body, also between two pictures. Two bytes say at
// which picture a key is.
//   In:  r3 animation: the packed animation
//        r4 node: which part of the body
//        r5 the picture
//        r9 result: gets it at +16
//        f1 share: how far it is on the way to the next picture, 0 to 1
//   Out: r3 = nothing of use
H3_REPLACE_INT(82308988, animation_codec_word_keyframe_get_position_between, {
    ppc::FlushModeOff flushModeOff(ctx);
    return KeyedNumbers(ctx.r3.u32, ctx.r4.u32, ctx.r5.u32, ctx.f1.f64, ctx.r9.u32, 2, 0);
})

// For animations that store only some pictures ("keys"): the size of a part of the body, also between two pictures. Two bytes say at
// which picture a key is.
//   In:  r3 animation: the packed animation
//        r4 node: which part of the body
//        r5 the picture
//        r9 result: gets it at +28
//        f1 share: how far it is on the way to the next picture, 0 to 1
//   Out: r3 = nothing of use
H3_REPLACE_INT(82308B00, animation_codec_word_keyframe_get_scale_between, {
    ppc::FlushModeOff flushModeOff(ctx);
    return KeyedNumbers(ctx.r3.u32, ctx.r4.u32, ctx.r5.u32, ctx.f1.f64, ctx.r9.u32, 2, 4);
})

// For animations that store only some pictures ("keys"): the position of a part of the body in one picture. Two bytes say at which
// picture a key is.
//   In:  r3 animation: the packed animation
//        r4 node: which part of the body
//        r5 the picture
//        r9 result: gets it at +16
//   Out: r3 = nothing of use
H3_REPLACE_INT(82308DC8, animation_codec_word_keyframe_get_position, {
    ppc::FlushModeOff flushModeOff(ctx);
    return KeyedNumbers(ctx.r3.u32, ctx.r4.u32, ctx.r5.u32, std::nullopt, ctx.r9.u32, 2, 0);
})

// For animations that store only some pictures ("keys"): the size of a part of the body in one picture. Two bytes say at which picture a
// key is.
//   In:  r3 animation: the packed animation
//        r4 node: which part of the body
//        r5 the picture
//        r9 result: gets it at +28
//   Out: r3 = nothing of use
H3_REPLACE_INT(82308F40, animation_codec_word_keyframe_get_scale, {
    ppc::FlushModeOff flushModeOff(ctx);
    return KeyedNumbers(ctx.r3.u32, ctx.r4.u32, ctx.r5.u32, std::nullopt, ctx.r9.u32, 2, 4);
})

// Unpacking: copies a block that was not packed, because that would not have made it smaller. Its length is written twice, the second
// time with all bits the other way round.
//   In:  r3 stream: the state of unpacking {+0 the next 64 bits, +8 how many of them count, less 32, .., +6140 and +6144 where to write
//          how much was read and written, +6148 the next byte, +6152 how many are there, .., +6164 .., .., +6172 how it goes, .., +6180
//          the fiber that has started it, +6184 the last 32768 bytes, .., +38952 how far they are filled, +38956 (byte) bits: 0x80 no
//          more data comes}
//   Out: r3 = nothing of use
H3_REPLACE_INT(82314EE8, unpack_stored_block, {
    constexpr uint32_t kBits = 8, kReadAt = 6140, kWrittenAt = 6144, kNextByte = 6148, kBytesLeft = 6152, kWritten = 6164, kHowItGoes = 6172;
    constexpr uint32_t kStarter = 6180, kWindow = 6184, kFilled = 38952, kFlags = 38956, kWindowSize = 0x8000;
    constexpr uint32_t kWantsMore = 0, kIsBroken = 0xFFFFFFFC;
    const uint32_t stream = ctx.r3.u32;
    GuestFrame frame(ctx, base, 80);
    // Tells how far it is, and goes back to the one who has started this fiber
    const auto GiveBack = [&](uint32_t howItGoes) {
        const uint32_t readAt = Load32(stream + kReadAt);
        Store32(readAt, Load32(readAt) - Load32(stream + kBytesLeft));
        const uint32_t writtenAt = Load32(stream + kWrittenAt);
        Store32(writtenAt, Load32(writtenAt) - Load32(stream + kWritten));
        Store32(stream + kHowItGoes, howItGoes);
        if (const uint32_t starter = Load32(stream + kStarter); starter != 0)
            Call(ctx, base, SwitchToFiber, starter);
    };
    const auto WriteOutIfFull = [&](uint32_t filled, uint32_t leftover) {
        return filled == kWindowSize ? Call(ctx, base, unpack_write_out, stream) : leftover;
    };
    // Leave out the bits up to the next whole byte
    const uint32_t count = Load32(stream + kBits), rest = count & 7;
    const uint64_t bits = Load64(stream);
    Store32(stream + kBits, count - rest);
    Store64(stream, bits >> rest);
    if (int32_t(count - rest) < 0)
        Call(ctx, base, unpack_get_more_bits, stream);
    const uint32_t length = Call(ctx, base, inflate_bits_read, stream, 16u), lengthAgain = Call(ctx, base, inflate_bits_read, stream, 16u);
    uint32_t leftover = lengthAgain;
    if (uint32_t(uint16_t(~length)) != lengthAgain)
    {
        // The data is broken: the program ends here if there is nobody to go back to
        GiveBack(kIsBroken);
        leftover = Call(ctx, base, game_abort);
    }
    uint32_t bitsLeft = Load32(stream + kBits) + 32;
    for (uint32_t left = length; left != 0;)
    {
        if (bitsLeft != 0)
        {
            // First the bytes that were read already
            Store8(Load32(stream + kFilled) + stream + kWindow, uint32_t(Load64(stream)));
            const uint32_t filled = Load32(stream + kFilled) + 1;
            Store32(stream + kFilled, filled);
            leftover = WriteOutIfFull(filled, leftover);
            Store64(stream, Load64(stream) >> 8);
            --left;
            bitsLeft -= 8;
            continue;
        }
        // Then as many as possible at once. Wait while there are none
        while (Load32(stream + kBytesLeft) == 0)
        {
            const bool isAtEnd = (uint32_t(Load8(stream + kFlags)) & 0x80) != 0;
            GiveBack(isAtEnd ? kIsBroken : kWantsMore);
            if (isAtEnd)
                return Call(ctx, base, game_abort);
        }
        const uint32_t filled = Load32(stream + kFilled);
        const uint32_t part = std::min({ left, Load32(stream + kBytesLeft), kWindowSize - filled });
        leftover = Call(ctx, base, memory_copy_fast, filled + stream + kWindow, Load32(stream + kNextByte), part);
        const uint32_t filledNow = Load32(stream + kFilled) + part, next = Load32(stream + kNextByte) + part,
            more = Load32(stream + kBytesLeft) - part;
        Store32(stream + kFilled, filledNow);
        Store32(stream + kNextByte, next);
        Store32(stream + kBytesLeft, more);
        leftover = WriteOutIfFull(filledNow, leftover);
        left -= part;
    }
    // Have at least 32 bits ready again for the next block
    for (; int32_t(bitsLeft) < 32; bitsLeft += 8)
    {
        const uint32_t next = Call(ctx, base, bitstream_read_byte, stream);
        Store64(stream, uint64_t(ShiftLeft(next, bitsLeft)) | Load64(stream));
        leftover = next;
    }
    Store32(stream + kBits, bitsLeft - 32);
    return leftover;
})

// Shows and plays what happens when a projectile hits something: the effects for this material, the one of the projectile itself, and
// sounds.
//   In:  r3 definitionTag: the tag of the projectile
//        r6 direction: in which direction it flew
//        r7 position: the place
//        r8 normal: how the surface is turned
//        r9 material: the material that was hit
//        r10 hasHitObject: (bool) it hit an object, not the map. More on the stack: the object, which part of it, (bool) it only sticks
//          there, (bool) it is only slowed down
//        f1 first: a number for the effects, as how strong it was
//        f2 second: another one
//   Out: r3 = nothing of use
H3_REPLACE_INT(82344048, projectile_make_impact_effects, {
    ppc::FlushModeOff flushModeOff(ctx);
    constexpr uint32_t kBegunEffect = 308, kMaterialEffects = 140, kImpactEffect = 476, kObjectImpactEffect = 492;  // tags of the projectile
    constexpr uint32_t kHasObject = 1, kAtPlaces = 4;
    enum { kSlowed = 15, kHits = 18 };  // what happens, in the lists of materials
    const uint32_t definitionTag = ctx.r3.u32, direction = ctx.r6.u32, position = ctx.r7.u32, normal = ctx.r8.u32, material = ctx.r9.u32;
    const uint32_t object = Load32(ctx.r1.u32 + 84), part = Load32(ctx.r1.u32 + 92);
    const bool hasHitObject = True(ctx.r10.u32), onlySticks = Load8(ctx.r1.u32 + 103) != 0, isSlowed = Load8(ctx.r1.u32 + 111) != 0;
    const double first = ctx.f1.f64, second = ctx.f2.f64;
    GuestFrame frame(ctx, base, 512);
    const uint32_t room = frame.Address(28), places = frame.Address(224), found = frame.Address(192);
    // The order for an effect: {+0 bits, +4 the tag, +8 the object, .., +32 (2 bytes) its part, .., +40 the places, +44 how many, .., +76 and
    // +80 numbers that change it, ..}
    const uint32_t effect = frame.Address(80);
    Store32(effect, 0);
    const uint32_t definition = TagData(definitionTag);
    Call(ctx, base, cluster_reference_from_point, room, position);
    Call(ctx, base, impact_make_effect_places, position, direction, normal, places);
    uint32_t leftover = Call(ctx, base, effect_new_data_initialize, effect);
    leftover = effect;
    Store32(effect, 0);
    uint32_t bits = 0;
    if (hasHitObject)
    {
        bits = kHasObject;
        Store32(effect + 8, object);
        Store32(effect, bits);
        Store16(effect + 32, part);
    }
    StoreFloat(effect + 76, first);
    StoreFloat(effect + 80, second);
    Store32(effect + 44, 7);
    Store32(effect + 40, places);
    // What belongs to this material: three sounds, three effects and one more
    for (uint32_t i = 0; i < 7; ++i)
        Store32(found + i * 4, kNone);
    if (const uint32_t effects = Load32(definition + kMaterialEffects); effects != kNone)
    {
        Store32(frame.Address(4), found);
        leftover = Call(ctx, base, material_hit_find_effects, 0u, position, effects, uint32_t(Load16(kPlainMaterials)), material, 1u,
            uint32_t(isSlowed ? kSlowed : kHits), 0u);
    }
    if (onlySticks)
        if (const uint32_t tag = Load32(definition + kBegunEffect); tag != kNone)
        {
            // It begins to count down: only this is shown
            Store32(effect + 4, tag);
            Store32(effect, bits | kAtPlaces);
            return Call(ctx, base, effect_make, effect);
        }
    for (uint32_t i = 3; i < 6; ++i)
        if (const uint32_t tag = Load32(found + i * 4); tag != kNone)
        {
            Store32(effect + 4, tag);
            leftover = Call(ctx, base, effect_make, effect);
        }
    // The projectile's own effect; it may have another one for objects
    Store32(effect, bits | kAtPlaces);
    uint32_t own = hasHitObject ? Load32(definition + kObjectImpactEffect) : kNone;
    if (own == kNone)
        own = Load32(definition + kImpactEffect);
    Store32(effect + 4, own);
    if (own != kNone)
        leftover = Call(ctx, base, effect_make, effect);
    // The sounds: where they come from {the place, +12 how they are turned (a quaternion), +28 the speed, +40 the room}
    const uint32_t roomNow = Load32(room), sound = frame.Address(32), turned = frame.Address(16);
    for (uint32_t i = 0; i < 3; ++i)
    {
        const uint32_t tag = Load32(found + i * 4);
        if (tag == kNone)
            continue;
        const double x = Real(direction), y = Real(direction + 4), z = Real(direction + 8);
        Copy(sound, position, 12);
        const double length = Single(std::sqrt(Single(y * y + Single(x * x + Single(z * z)))));
        if (std::fabs(length) < Real(kTiny))
        {
            Copy(turned, kForwards, 12);
        }
        else
        {
            const double shorter = Single(Real(kOne) / length);
            StoreFloat(turned, Single(shorter * x));
            StoreFloat(turned + 4, Single(shorter * y));
            StoreFloat(turned + 8, Single(shorter * z));
        }
        Call(ctx, base, quaternion_from_vectors, sound + 12, kForwards, turned);
        Store32(sound + 40, roomNow);
        Copy(sound + 28, kZeroVector, 12);
        ctx.f1.f64 = Real(kOne);
        leftover = Call(ctx, base, sound_start_at_place, tag, sound);
    }
    return leftover;
})

// A character leaves its seat at once: it keeps the speed of the vehicle, but not more than five units a second faster, stands beside
// the vehicle, takes a weapon in its hands, and the vehicle and the AI are told so.
//   In:  r3 unit: the character
//        r4 isThrownOut: (bool) it falls out, and doesn't climb out
//        r6 drawsAtOnce: (bool) the weapon is in its hands at once
//        r7 startedAt: 0, or gets which way of steering the AI needs
//   Out: r3 = nothing of use
H3_REPLACE_INT(82357110, unit_leave_seat, {
    ppc::FlushModeOff flushModeOff(ctx);
    constexpr uint32_t kSeat = 582, kWantedWeapon = 606, kWeapons = 608, kLastUsed = 624, kLastVehicle = 672, kLeftAt = 676, kType = 154;
    constexpr uint32_t kSeatSize = 228, kChanged = 0x8000, kIsDriver = 2;
    const uint32_t unit = ctx.r3.u32, startedAt = ctx.r7.u32;
    const bool isThrownOut = True(ctx.r4.u32), drawsAtOnce = True(ctx.r6.u32);
    GuestFrame frame(ctx, base, 224);
    const uint32_t data = Data(ctx, unit), type = Load8(data + kType);
    // Nothing known yet for the AI
    if (startedAt != 0)
        Store32(startedAt, kNone);
    const uint32_t vehicle = Load32(data + 16);
    if (vehicle == kNone)
        return unit;
    const uint32_t seat = SignedShort(data + kSeat);
    if (seat == kNone)
        return unit;
    // Vehicles can sit in a seat, too: they need no animation and no weapon
    const bool isCharacter = (ShiftBit(Signed8(type)) & 2) == 0;
    uint32_t animations = kNone, begins = kNone;
    if (isCharacter)
    {
        animations = Call(ctx, base, boarding_get_exit_animation, unit);
        begins = isThrownOut ? names::kIdle : names::kAirborne;
    }
    // The vehicle may give the seat to somebody else now
    if (((Load32(Data(ctx, vehicle) + 372) >> 30) & 1) == 0)
        Call(ctx, base, unit_ask_to_change_seat, vehicle, seat, 0u, 0u, 1u);
    // From now on it doesn't belong to the vehicle any more
    Store32(data + kLastVehicle, vehicle);
    const uint32_t now = Load32(TlsSlot(ctx, kGameTime) + 12);
    Store16(data + kSeat, kNone);
    Store32(data + kLeftAt, now);
    Call(ctx, base, object_detach, unit);
    Call(ctx, base, object_set_fixed_in_physics, unit, 0u);
    Call(ctx, base, object_set_hidden, unit, 0u);
    // Its speed: compared with the ground, if that moves (as on the back of a large vehicle), it isn't faster than this
    const uint32_t speed = frame.Address(0), groundSpeed = frame.Address(16), center = frame.Address(32);
    Call(ctx, base, object_get_velocities, unit, speed, 0u);
    Call(ctx, base, object_get_center_of_mass, unit, center);
    const bool groundMoves = True(Call(ctx, base, object_early_mover_transform_point, unit, center, groundSpeed, frame.Address(48), 1u,
        0u));
    const double groundX = Real(groundSpeed), groundY = Real(groundSpeed + 4), groundZ = Real(groundSpeed + 8);
    if (groundMoves)
    {
        StoreFloat(speed, Single(Real(speed) - groundX));
        StoreFloat(speed + 4, Single(Real(speed + 4) - groundY));
        StoreFloat(speed + 8, Single(Real(speed + 8) - groundZ));
    }
    ctx.f1.f64 = Real(kFastestOut);
    Call(ctx, base, vector3d_clamp_length, speed);
    if (groundMoves)
    {
        StoreFloat(speed, Single(groundX + Real(speed)));
        StoreFloat(speed + 4, Single(groundY + Real(speed + 4)));
        StoreFloat(speed + 8, Single(groundZ + Real(speed + 8)));
    }
    Call(ctx, base, object_set_velocities_and_wake, unit, speed, 0u);
    Call(ctx, base, object_changed, unit, kChanged);
    if (isCharacter)
    {
        const uint32_t dataNow = Data(ctx, unit), inHand = Signed8(Load8(dataNow + 602));
        if (inHand == kNone || Load32(dataNow + kWeapons + inHand * 4) == kNone)
        {
            // Its hands are empty: draw a weapon
            Store8(data + kWantedWeapon, Call(ctx, base, unit_choose_next_weapon, unit, animations, kNone, 0u));
            const uint32_t atOnce = drawsAtOnce ? 1 : 0;
            Call(ctx, base, unit_draw_wanted_weapon, unit, animations, atOnce, atOnce, 1u);
        }
        else if (((Load32(Load32(TagData(Load32(Data(ctx, vehicle))) + 676) + seat * kSeatSize) >> 30) & 1) != 0)
        {
            // In such a seat it had something else in its hands: look for the weapon that it used last, and hang it on its body
            uint32_t last = kNone;
            int32_t lastUsed = INT32_MIN;
            for (uint32_t i = 0; i < 4; ++i)
            {
                const uint32_t weapon = Load32(data + kWeapons + i * 4);
                const int32_t used = int32_t(Load32(data + kLastUsed + i * 4));
                if (weapon != kNone && Load8(Data(ctx, weapon) + 353) != 1 && lastUsed < used)
                {
                    last = weapon;
                    lastUsed = used;
                }
            }
            if (last != kNone && True(Call(ctx, base, weapon_can_be_stowed, last, unit)) && Load8(Data(ctx, last) + 353) != 3)
            {
                Call(ctx, base, item_take_in_hand, last);
                Call(ctx, base, unit_take_into_hand, last, unit);
            }
        }
        Call(ctx, base, biped_stand_up_from_fall, unit, animations, begins);
    }
    // The vehicle has perhaps no driver now. It remembers who drove it last, in case it hits somebody
    Call(ctx, base, unit_find_driver_and_gunner, vehicle);
    if (True(Call(ctx, base, unit_seat_test_flag, vehicle, seat, kIsDriver)))
    {
        Call(ctx, base, unit_get_damage_owner, unit, center);
        Call(ctx, base, object_set_vector_192, vehicle, center, 0u);
    }
    if (Load8(data + kType) == 0)
    {
        // Put it beside the vehicle; a seat may belong to a thing that is itself a part of a vehicle
        uint32_t outer = vehicle;
        for (uint32_t object = vehicle; object != kNone;)
        {
            const uint32_t its = Data(ctx, object);
            if (((Load32(its + 4) >> 26) & 1) == 0)
            {
                if ((ShiftBit(uint32_t(Load8(ObjectEntry(ctx, object) + 3))) & 2) != 0)
                    outer = object;
                break;
            }
            object = Load32(its + 16);
        }
        Call(ctx, base, unit_place_beside_vehicle, unit, outer);
    }
    Call(ctx, base, object_place_with_children, unit);
    // Tell the AI: the actor itself, or the actors that follow a player
    if (const uint32_t actor = Load32(data + 364); actor != kNone && Load8(TlsSlot(ctx, tls::kAiGlobals) + 1) != 0)
        Call(ctx, base, actor_begin_entering_seat, actor, vehicle, seat, startedAt);
    if (const uint32_t player = Load32(data + 380); player != kNone)
        Call(ctx, base, ai_user_entered_vehicle, player, vehicle, seat);
    const uint32_t leftover = Call(ctx, base, vehicle_repair_when_left, unit, vehicle);
    const uint32_t dataNow = Data(ctx, unit);
    Store32(dataNow + 372, Load32(dataNow + 372) | 0x4000000);
    Copy(dataNow + 704, kZeroVector, 12);
    return leftover;
})

// Finds how a walking vehicle moves in this step: forwards, to the side and by turning, from what its driver wants. When a step is as
// long as the legs can go, the other legs are next.
//   In:  r3 state: how it walks {.., +16 how far it is in this step forwards, +20 to the side, +24 by turning, .., +32 the speed that is
//          wanted forwards, +36 to the side, +40 (byte) which legs}
//        r4 the vehicle
//        r5 turnOut: gets the turn
//        r6 moveOut: gets how far forwards, to the side and up
//   Out: r3 = nothing of use
H3_REPLACE_INT(82374EB0, walker_find_move, {
    ppc::FlushModeOff flushModeOff(ctx);
    constexpr uint32_t kForward = 16, kSide = 20, kTurn = 24, kWantedForward = 32, kWantedSide = 36, kLegs = 40;
    // Of the settings: {.., +20 fastest forwards, +24 backwards, .., +36 to the left, +40 to the right, .., +52 how far the legs go in a step:
    // forwards, to the side, up; +64 how far it turns in a step, .., +104 how long it pauses between steps, ..}
    constexpr uint32_t kStep = 52, kMostTurn = 64;
    const uint32_t state = ctx.r3.u32, vehicle = ctx.r4.u32, turnOut = ctx.r5.u32, moveOut = ctx.r6.u32;
    GuestFrame frame(ctx, base, 112);
    const double zero = Real(kZero), one = Real(kOne), half = Real(kHalf), back = Real(kMinusOne), nothing = Real(kNothing);
    const double seconds = Real(TlsSlot(ctx, kGameTime) + 8);
    const uint32_t settings = Load32(TagData(Load32(Data(ctx, vehicle))) + 860);
    const double forward = Real(state + kForward), side = Real(state + kSide), turn = Real(state + kTurn);
    const double end = Single(Real(settings + 104) + one);
    if (std::fabs(forward) > end || std::fabs(side) > end || std::fabs(turn) > Single(end * Real(settings + kMostTurn)))
    {
        // The step is over: the other legs begin where these are, seen from the other side
        Store8(state + kLegs, Signed8(Load8(state + kLegs)) != 1 ? 1 : 0);
        StoreFloat(state + kForward, Single(Limit(forward, back, one) * back));
        StoreFloat(state + kSide, Single(Limit(side, back, one) * back));
        const double mostTurn = Real(settings + kMostTurn);
        StoreFloat(state + kTurn, Single(Limit(turn, -mostTurn, mostTurn) * back));
    }
    // Hardly anything is wanted in a direction: the legs go back to the middle
    const uint32_t wish = frame.Address(0);
    Call(ctx, base, vehicle_turn_wish, state, vehicle, wish);
    const double wishForward = Real(wish), wishSide = Real(wish + 4);
    if (std::fabs(wishForward) < Real(kSlowWish))
        StoreFloat(state + kForward, Single(Real(state + kForward) * Real(kSlower)));
    if (std::fabs(wishSide) < Real(kSlowWish))
        StoreFloat(state + kSide, Single(Real(state + kSide) * Real(kSlower)));
    // Go on with the step, as fast as it is wanted, if the vehicle can go in this direction at all
    const auto GoOn = [&](uint32_t place, double speed, uint32_t fastest, uint32_t length) {
        if ((speed > zero && Real(settings + fastest) > nothing) || (speed < zero && Real(settings + fastest + 4) > nothing))
            StoreFloat(state + place, Single(Single(Single(speed * seconds) / Single(Real(settings + length) * half)) + Real(state + place)));
    };
    GoOn(kForward, Real(state + kWantedForward), 20, kStep);
    GoOn(kSide, Real(state + kWantedSide), 36, kStep + 4);
    const double mostTurn = Real(settings + kMostTurn), turnNow = Limit(Real(state + kTurn), -mostTurn, mostTurn);
    const double turnPart = mostTurn > nothing ? Single(turnNow / mostTurn) : zero;
    const double sideNow = Limit(Real(state + kSide), back, one), forwardNow = Limit(Real(state + kForward), back, one);
    StoreFloat(turnOut, turnNow);
    StoreFloat(moveOut + 4, Single(Real(settings + kStep + 4) * sideNow));
    StoreFloat(moveOut, Single(Real(settings + kStep) * forwardNow));
    // The largest of the three says how far the step is; the legs go up and down again in it
    double largest = turnPart;
    if (!(std::fabs(forwardNow) < std::fabs(sideNow)) && !(std::fabs(forwardNow) < std::fabs(turnPart)))
        largest = forwardNow;
    else if (!(std::fabs(sideNow) < std::fabs(turnPart)))
        largest = sideNow;
    ctx.f1.f64 = Single(Limit(Single(largest * half), Real(kMinusHalf), half) + half);
    ctx.f2.f64 = 1.0;
    Call(ctx, base, game_fmod);
    ctx.f1.f64 = Single(Single(ctx.f1.f64) * Real(kWholeTurn));
    Call(ctx, base, math_cosine);
    StoreFloat(moveOut + 8, Single(Real(settings + kStep + 8) * -Single(Single(ctx.f1.f64) * half - half)));
    return state;
})

// Each step of boarding a vehicle: the vehicle goes down under the weight at first. The boarding ends when nobody sits there any more
// against whom it goes; at the end of the animation, the character jumps off.
//   In:  r3 unit: the character
//   Out: r3 = always 1
H3_REPLACE_INT(823794B0, action_vehicle_board_update, {
    ppc::FlushModeOff flushModeOff(ctx);
    constexpr uint32_t kIsBoarding = 0x800, kSeatSize = 228;
    const uint32_t unit = ctx.r3.u32;
    GuestFrame frame(ctx, base, 64);
    const uint32_t data = Data(ctx, unit), presses = data + 682;  // for how many ticks it has pressed the vehicle down
    if ((ShiftBit(uint32_t(Load8(ObjectEntry(ctx, unit) + 3))) & 1) != 0
        && Single(Real(TlsSlot(ctx, kGameTime) + 8) * Single(double(Byte(presses)))) < Real(kPressSeconds))
    {
        Call(ctx, base, biped_weigh_down_vehicle, unit, 1u);
        Store8(presses, uint32_t(Load8(presses)) + 1);
    }
    // At the end of the animation it jumps off
    if (Call(ctx, base, object_get_keyframe_state, unit, 1u) != 2)
    {
        Call(ctx, base, unit_throw_out_rider, unit, 0u, 0u);
        return 1;
    }
    const uint32_t vehicle = Load32(data + 16), seat = SignedShort(data + 582);
    if (vehicle == kNone || seat == kNone)
        return 1;
    // May it go on? It must be a seat for boarding, and the one whom it attacks must still sit there and be an enemy
    const uint32_t seats = Load32(TagData(Load32(Data(ctx, vehicle))) + 676) + seat * kSeatSize;
    bool goesOn = false;
    if ((Load32(seats) & kIsBoarding) != 0)
    {
        // Look among those who sit in the vehicle
        const uint32_t attackedSeat = SignedShort(seats + 66), search = frame.Address(0);
        goesOn = attackedSeat == kNone;
        if (!goesOn)
        {
            Store32(search, vehicle);
            Store32(search + 4, kNone);
            Store16(search + 8, kNone);
            Store32(search + 12, Load32(Data(ctx, vehicle) + 12));
            while (const uint32_t other = Call(ctx, base, unit_child_iterator_next, search))
                if (SignedShort(search + 8) == attackedSeat)
                {
                    goesOn = True(Call(ctx, base, teams_are_enemies, Load32(data + 376), Load32(other + 376)));
                    break;
                }
        }
    }
    if (!goesOn)
        if (const uint32_t slot = Call(ctx, base, motor_find_slot_of_action, unit, actions::kVehicleBoard); slot != 0)
            Call(ctx, base, motor_slot_interrupt, unit, slot, 1u);
    return 1;
})

// A large creature begins to smash something in front of it: straight, to the left or to the right. The hit comes at a certain moment of
// the animation.
//   In:  r3 unit: the creature
//        r4 request: {.., +4 (2 bytes) 0 straight, 1 left, 2 right, +6 (2 bytes) .., +8 what is hit}
//   Out: r3 = 1 if it begins
H3_REPLACE_INT(8237B670, action_smash_begin, {
    ppc::FlushModeOff flushModeOff(ctx);
    constexpr uint32_t kActionState = 362;
    const uint32_t unit = ctx.r3.u32, request = ctx.r4.u32;
    GuestFrame frame(ctx, base, 144);
    const uint32_t side = SignedShort(request + 4);
    const uint32_t data = Data(ctx, unit), state = data + SignedShort(data + kActionState);
    // Not every creature has an animation for straight on
    uint32_t animation = side == 1 ? names::kSmashLeft : names::kSmashRight;
    if (side == 0)
        animation = True(Call(ctx, base, object_has_animation, SignedShort(data + 336) + data, names::kCurrent, 0u, 0u,
            names::kSmashForward)) ? names::kSmashForward : names::kSmashLeft;
    else if (side > 2)
        return 0;
    // What it notes: {.., +20 (byte) the side, +21 (byte) .., +24 what is hit, +28 (2 bytes) in how many ticks}
    const uint32_t ticksLeft = state + 28;
    Store8(state + 20, Load16(request + 4));
    Store16(ticksLeft, 0);
    Store32(state + 24, Load32(request + 8));
    Store8(state + 21, Load16(request + 6));
    if (AskToBegin(ctx, base, unit, frame.Address(16), motor_tasks::kBipedAnimation, actions::kSmash, names::kCurrent, animation) == 0)
    {
        // It can't show an animation: hit at once
        Store16(ticksLeft, 1);
        Call(ctx, base, action_smash_update, unit);
        return 1;
    }
    const uint32_t slot = Call(ctx, base, motor_find_slot_of_action, unit, actions::kSmash);
    const auto ToTicks = [&](double seconds) {
        return ToWhole(Single(Single(double(Short(TlsSlot(ctx, kGameTime) + 4))) * seconds + Real(kHalf)));
    };
    Store16(ticksLeft, ToTicks(Real(kUsualHit)));
    if (slot == 0)
        return 1;
    // The animation itself may say when the hit comes
    if (const uint32_t channel = Call(ctx, base, object_get_definition_of_record, unit, slot); channel != 0)
    {
        Call(ctx, base, animation_channel_get_primary_keyframe_time, channel);
        const double seconds = ctx.f1.f64;
        if (!(seconds < Real(kZero)))
            Store16(ticksLeft, ToTicks(seconds));
    }
    return 1;
})

// A character lands after a leap and stands up again. When its body is turned nearly as needed already, a part of the animation or all
// of it is left out.
//   In:  r3 unit: the character
//        r4 request: {.., +4 a direction, +16 another one}
//   Out: r3 = 1 if it begins
H3_REPLACE_INT(8237D9F0, action_leap_recovery_begin, {
    ppc::FlushModeOff flushModeOff(ctx);
    constexpr uint32_t kTask = motor_tasks::kBipedLeapLanding, kAction = actions::kLeapRecovery;
    constexpr uint32_t kLeavesOutAll = 1188, kLeavesOutSome = 1192;
    const uint32_t unit = ctx.r3.u32, request = ctx.r4.u32;
    GuestFrame frame(ctx, base, 160);
    // How much both directions agree: 0 when they are at a right angle
    const double alongX = Real(request + 16) * Real(request + 4), alongY = Real(request + 8) * Real(request + 20);
    const double alongZ = Single(Real(request + 12) * Real(request + 24));
    const double turned = std::fabs(Single(alongX + Single(alongY + alongZ)));
    // With the animation of what it has in its hands, or with that of climbing
    const uint32_t ask = frame.Address(32);
    if (AskToBegin(ctx, base, unit, ask, kTask, kAction, names::kCurrent, names::kRecover) == 0
        && AskToBegin(ctx, base, unit, ask, kTask, kAction, names::kClimb, names::kRecover) == 0)
        return 0;
    if ((ShiftBit(uint32_t(Load8(ObjectEntry(ctx, unit) + 3))) & 1) == 0)
        return 1;
    const uint32_t slot = Call(ctx, base, motor_find_slot_of_action, unit, kAction);
    const uint32_t channel = slot != 0 ? Call(ctx, base, object_get_definition_of_record, unit, slot) : 0;
    if (channel == 0)
        return 1;
    // How much of the animation can be left out?
    const uint32_t definition = TagData(Load32(Data(ctx, unit)));
    const double some = Real(definition + kLeavesOutSome), all = Real(definition + kLeavesOutAll), zero = Real(kZero), one = Real(kOne);
    // It must turn far: the whole animation is needed
    if (!(some > zero) || !(turned < some))
        return 1;
    double begins = one;
    // Between the two limits: the more it is turned already, the later the animation begins
    if (!(turned < all))
    {
        const double range = Single(some - all), tiny = Real(kTiny);
        if (!(range > tiny))
            return 1;
        begins = Single(one - Limit(Single(Single(turned - all) / range), zero, one));
        if (!(begins > tiny))
            return 1;
    }
    Call(ctx, base, animation_channel_check_last_frame, channel);
    ctx.f1.f64 = begins;
    Call(ctx, base, animation_channel_set_fraction, channel);
    return 1;
})

// The moment when a grenade leaves the hand: works out the speed with which it flies, and lets it go. If the arm wasn't ready yet, it
// flies weaker and less exactly.
//   In:  r3 unit: the character
//        r4 isTooEarly: (bool) the throw was interrupted
//        r5 position: from where, or 0: from its eyes
//        r6 direction: in which direction, or 0: where it looks
//   Out: r3 = nothing of use
H3_REPLACE_INT(8237FE68, unit_let_grenade_fly, {
    ppc::FlushModeOff flushModeOff(ctx);
    // What its hands do: {.., +8 (byte) for how many ticks it throws, +9 (byte) after how many the grenade flies, +10 (byte) after how many the
    // throw is over, +12 the grenade, +16 which kind (2 bytes behind the first 2)}
    constexpr uint32_t kIsBoarding = 0x800, kSeatSize = 228, kThrowSpeed = 640, kHandState = 362;
    const uint32_t unit = ctx.r3.u32, isTooEarly = ctx.r4.u32, position = ctx.r5.u32, direction = ctx.r6.u32;
    GuestFrame frame(ctx, base, 384);
    const uint32_t data = Data(ctx, unit), definition = TagData(Load32(data)), hands = data + SignedShort(data + kHandState);
    uint32_t leftover = Load32(hands + 12);
    if (leftover != kNone)
    {
        // Does the grenade still exist?
        leftover = Call(ctx, base, object_try_and_get_and_verify_type, leftover, kNone);
        if (leftover == 0)
            Store32(hands + 12, kNone);
    }
    const uint32_t grenade = Load32(hands + 12);
    if (grenade == kNone)
        return leftover;
    const bool hasKind = int16_t(Load32(hands + 16)) != -1;
    // One who boards a vehicle puts the grenade right on it
    const uint32_t vehicle = Load32(data + 16), marker = frame.Address(96);
    bool sticks = false;
    if (vehicle != kNone)
        if (const uint32_t seat = SignedShort(data + 582); seat != kNone && hasKind)
        {
            const uint32_t seats = Load32(TagData(Load32(Data(ctx, vehicle))) + 676) + seat * kSeatSize;
            if ((Load32(seats) & kIsBoarding) != 0)
                sticks = int16_t(Call(ctx, base, object_markers_get, vehicle, Load32(seats + 16), marker, 1u, 0u)) > 0;
        }

    const uint32_t velocity = frame.Address(16), way = frame.Address(32), from = frame.Address(48), eyes = frame.Address(64),
                   ownSpeed = frame.Address(80);
    bool mayBeWeak = True(isTooEarly), fliesFromPlace = false;
    if (const uint32_t actor = Load32(data + 364); actor != kNone && hasKind)
    {
        // An actor has worked it out already
        Call(ctx, base, object_get_origin, grenade, from);
        Call(ctx, base, actor_get_grenade_velocity, actor, from, velocity);
    }
    else
    {
        if (position != 0 && direction != 0)
        {
            Copy(eyes, position, 12);
            Copy(way, direction, 12);
        }
        else
        {
            Call(ctx, base, unit_get_eye_place, unit, eyes);
            Copy(way, data + 424, 12);
        }
        const double x = Real(way), y = Real(way + 4), z = Real(way + 8);
        if (Load32(data + 380) != kNone)
        {
            // A player's grenade begins at a place near the player's eyes: so far in front, to the side and above, as the game's settings say
            const uint32_t offset = Load32(Load32(kGameGlobalsTag) + 348) + 40;
            const uint32_t axis = frame.Address(16);
            const double zero = Real(kZero), zeroZ = Single(z * zero);
            StoreFloat(axis, Single(zeroZ - y));
            StoreFloat(axis + 4, Single(x - zeroZ));
            StoreFloat(axis + 8, Single(y * zero - Single(x * zero)));
            Call(ctx, base, vector3d_normalize, axis);
            if (ctx.f1.f64 == zero)
                Copy(axis, kUpwards, 12);
            const double sideX = Real(axis), sideY = Real(axis + 4), sideZ = Real(axis + 8);
            StoreFloat(axis, Single(y * sideZ - Single(z * sideY)));
            StoreFloat(axis + 4, Single(z * sideX - Single(sideZ * x)));
            StoreFloat(axis + 8, Single(sideY * x - Single(y * sideX)));
            Call(ctx, base, vector3d_normalize, axis);
            const double front = Real(offset), toSide = Real(offset + 4), above = Real(offset + 8);
            const auto Place = [&](uint32_t which, double ahead, double side) {
                return Single(Real(axis + which) * above + Single(side * toSide + Single(ahead * front + Real(eyes + which))));
            };
            const double placeX = Place(0, x, sideX), placeY = Place(4, y, sideY), placeZ = Place(8, z, sideZ);
            StoreFloat(from, placeX);
            StoreFloat(from + 4, placeY);
            StoreFloat(from + 8, placeZ);
            mayBeWeak = false;
            fliesFromPlace = true;
            Copy(axis, from, 12);
        }
        else
        {
            Call(ctx, base, object_get_origin, grenade, velocity);
        }
        // Its own speed is added to that of the throw
        if (True(Call(ctx, base, unit_get_throw_velocity, unit, 0u, velocity, way, ownSpeed)))
        {
            Call(ctx, base, object_inherit_root_slot_flags, unit, grenade);
            const uint32_t marks = ObjectEntry(ctx, grenade) + 2;
            Store8(marks, uint32_t(Load8(marks)) | 8);
        }
        const double speed = Real(definition + kThrowSpeed);
        StoreFloat(velocity, Single(Real(ownSpeed) + Single(x * speed)));
        StoreFloat(velocity + 4, Single(Real(ownSpeed + 4) + Single(y * speed)));
        StoreFloat(velocity + 8, Single(Real(ownSpeed + 8) + Single(z * speed)));
    }
    const double one = Real(kOne);
    if (mayBeWeak)
        if (const int32_t needed = Byte(hands + 9); needed > 0)
        {
            // The arm wasn't ready: the earlier, the more it just falls to where the character looks
            const double share = Single(Single(double(Byte(hands + 8))) / Single(double(needed)));
            if (share < one)
            {
                const uint32_t seed = Load32(TlsSlot(ctx, tls::kRandomState)) * 0x19660D + 0x3C6EF35F;
                Store32(TlsSlot(ctx, tls::kRandomState), seed);
                const double random = Single(Single(double(seed >> 16)) * Real(kPerRandom));
                const double strength = Single(random * Real(kWeakRange) + Real(kWeakest)), rest = Single(one - share);
                for (uint32_t i = 0; i < 12; i += 4)
                    StoreFloat(velocity + i, Single(Single(Real(data + 424 + i) * strength) * rest + Single(Real(velocity + i) * share)));
            }
        }
    Store8(frame.Address(7), sticks ? 1 : 0);
    const uint32_t thrown = Call(ctx, base, unit_throw_away_grenade, unit, 0u, 0u, fliesFromPlace ? from : 0, 0u, 0u, velocity, 1u);
    leftover = thrown;
    if (thrown != kNone)
    {
        if (sticks)
        {
            const uint32_t bone = Load16(marker), its = Data(ctx, thrown);
            Store32(its + 352, Load32(its + 352) | 0x400);
            Call(ctx, base, projectile_stick, thrown, Load32(data + 16), bone, frame.Address(192), 0u);
            ctx.f1.f64 = one;
            Call(ctx, base, unit_melee, unit, names::kThrowGrenade, 0u);
        }
        leftover = Call(ctx, base, actors_learn_of_thrown_grenade, unit, thrown);
    }
    // For the display of a player: how much longer the hands are busy
    if (const uint32_t player = Load32(data + 380); player != kNone && hasKind)
    {
        const int32_t left = std::max(Byte(hands + 10) - Byte(hands + 8), 0);
        const uint32_t busy = TlsElement(ctx, kPlayers, player, 880) + 62;
        Store8(busy, uint32_t(std::min(std::max(left, Byte(busy)), 127)));
    }
    return leftover;
})

// A character that hangs on a wall turns, chooses its animation, and at the end of an animation goes to the place where that has brought
// it.
//   In:  r3 unit: the character
//        r4 stance: gets how it holds itself, its animation and a byte for it
//        r6 plan: how it moves {+0 bits: 4 it stays, +4 the way, +8 (byte) ..}
//   Out: r3 = nothing of use
H3_REPLACE_INT(8238B800, biped_perch_turn_and_move, {
    ppc::FlushModeOff flushModeOff(ctx);
    constexpr uint32_t kPerchState = 358, kStays = 4;
    const uint32_t unit = ctx.r3.u32, stance = ctx.r4.u32, plan = ctx.r6.u32;
    GuestFrame frame(ctx, base, 80);
    const uint32_t data = Data(ctx, unit), state = data + SignedShort(data + kPerchState);
    // Which way does it turn, and which animation fits?
    Call(ctx, base, biped_update_turn_side, unit);
    Call(ctx, base, perched_unit_choose_animation, unit, Load32(plan + 4), uint32_t(Load8(plan + 8)), stance, stance + 4, stance + 8);
    if ((Load32(plan) & kStays) != 0)
    {
        Store8(state + 11, 1);
        return unit;
    }
    // An animation is over that has brought it to another place: {.., +12 (byte) so it is, +16 how far}
    if (Load8(state + 12) == 0)
        return unit;
    uint32_t leftover = unit;
    const uint32_t dataNow = Data(ctx, unit), hangs = Load8(dataNow + 1218);
    if (hangs == 4 || hangs == 5)
    {
        // Go to where the animation has brought it, on a wall (4) or below a ceiling (5)
        const uint32_t place = frame.Address(0);
        for (uint32_t i = 0; i < 12; i += 4)
            StoreFloat(place + i, Single(Real(dataNow + 84 + i) + Real(state + 16 + i)));
        leftover = Call(ctx, base, object_move_and_tell, unit, place, 0u, 0u, 0u, 0u);
    }
    Store8(state + 12, 0);
    return leftover;
})

// Shows how far the leg of a giant vehicle is bent, by moving an animation to that place.
//   In:  r3 giant: the giant vehicle
//        r4 data: what it does {.., +13776 the length of a step, ..}
//        r5 step: where the number with the step is (2 bytes)
//        r6 channel: its animation
//        r7 isNew: (bool) it has just begun: go there without the sounds and effects on the way
//   Out: r3 = nothing of use
H3_REPLACE_INT(82393A50, giant_buckle_set_animation, {
    ppc::FlushModeOff flushModeOff(ctx);
    const uint32_t giant = ctx.r3.u32, data = ctx.r4.u32, step = ctx.r5.u32, channel = ctx.r6.u32;
    const bool isNew = True(ctx.r7.u32);
    GuestFrame frame(ctx, base, 16);
    const uint32_t isKept = Load32(kPerStepIsKept), steps = Load16(step);
    // How much of the animation belongs to one step: read only once, then kept
    if ((isKept & 1) == 0)
    {
        Store32(kPerStepIsKept, isKept | 1);
        StoreFloat(kPerStepKept, Real(kPerStep));
    }
    const double perStep = Real(kPerStepKept), length = Real(data + 13776);
    // Is an animation there at all?
    if (Load8(channel + 17) == 0 || Load32(channel) == kNone || int16_t(Load16(channel + 10)) < 0)
        return giant;
    // How far the leg has gone, as a part of the whole animation
    ctx.f1.f64 = Single(Single(length * Single(double(int16_t(steps)))) * perStep);
    if (isNew)
        return Call(ctx, base, animation_channel_set_fraction, channel);
    return Call(ctx, base, animation_channel_advance_to, channel, 0u, channel, kObjectAnimationEvent, giant);
})
