// The room that a script calls "seen", and something that an object's animation points at.
//
// H3Native/README.md explains how to read these functions; names are guesses.

#include "game/game_state_layout.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/variables_objects.h"

#include <cstdint>

H3_GAME_FUNCTION(820AC748, object_try_and_get_and_verify_type);

namespace
{
    using namespace h3::native;
    using namespace h3::native::objects::call_helpers;
    using namespace h3::native::vars;
    using objects::Load16;
    using objects::Load32;
    using objects::Load8;
    using objects::TlsSlot;
    namespace tls = h3::native::game::tls;  // the list of each thread: where the parts of the game's state are
}

// Gives the room that counts as seen although no player is there. A script can say so, with a room or with an object: then it is the
// room that object is in.
//   Out: r3 = where the room is (part of the level, room), or NONE
// (name unconfirmed)
H3_REPLACE_INT(821B9248, scripted_visible_cluster_get, {
    GuestFrame frame(ctx, base, 32);
    // {+65082 what the script gave: 1 an object, 2 a room, +65084 that}
    const uint32_t globals = TlsSlot(ctx, tls::kGameGlobals), given = globals + 65084;
    const int32_t kind = Short(globals + 65082);
    if (kind == 2)
        return uint32_t(Load16(given));
    if (kind != 1)
        return kNone;
    const uint32_t object = Load32(given);
    if (Call(ctx, base, object_try_and_get_and_verify_type, object, kNone) == 0)
    {
        // It no longer exists: forget it
        Store16(globals + 65082, 0);
        return kNone;
    }
    // An object that is on another is where that one is: go up to the outermost
    uint32_t outermost = kNone;
    for (uint32_t at = object; at != kNone; at = Load32(Data(ctx, at) + 16))
        outermost = at;
    // Is it in the level at all?
    constexpr uint32_t kIsInLevel = 0x100;
    const uint32_t data = Data(ctx, outermost);
    return (Load32(data + 4) & kIsInLevel) != 0 && Load8(data + 28) != 0xFF ? Load16(data + 28) : kNone;
})

// Tells the face of a biped which sound it speaks, so that its mouth moves with it.
//   In:  r3 object; r4 the sound; r5 the version of it {+15 its number}; f1 for how many seconds it has been playing
//   Out: r3 is a leftover
// (name unconfirmed)
H3_REPLACE_INT(822001F8, biped_face_set_sound, {
    const uint32_t object = ctx.r3.u32, sound = ctx.r4.u32, version = ctx.r5.u32;
    const double playedFor = ctx.f1.f64;
    GuestFrame frame(ctx, base, 16);
    const uint32_t data = Call(ctx, base, object_try_and_get_and_verify_type, object, kNone);
    if (Load8(TlsSlot(ctx, tls::kLoopingSounds) + 41) == 0 || data == 0 || Load16(Data(ctx, object) + 336) == 0xFFFF)
        return data;
    // The part of the object's data that is for animations {+116 which of the mixing boards: there are three}
    constexpr uint32_t kBoards = 3, kBoardBytes = 300;
    const uint32_t animations = data + SignedShort(data + 336), kind = Load32(animations + 116);
    if (animations == 0 || kind >= kBoards)
        return data;
    // Only the board for bipeds has something for faces {+52 where, +56 how many}
    const uint32_t board = kMixingBoards + kind * kBoardBytes;
    if (int32_t(Load32(board + 56)) <= 0)
        return data;
    const uint32_t face = animations + 176 + Load32(board + 52);
    if (face != 0)
    {
        constexpr uint32_t kSpeaks = 4;
        StoreFloat(face + 72, playedFor);
        Store32(face + 64, sound);
        Store32(face + 68, Signed8(Load8(version + 15)));
        Store8(face + 91, Load8(face + 91) | kSpeaks);
    }
    return data;
})
