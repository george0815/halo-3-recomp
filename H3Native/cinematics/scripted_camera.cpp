// The camera that a level's script or a cutscene moves, instead of the player.
//
// H3Native/README.md explains how to read these functions; names are guesses.

#include "cseries/ppc_float.h"
#include "game/game_state_layout.h"
#include "guest_call.h"
#include "native_helpers.h"
#include "objects/object_reads.h"
#include "replace.h"

#include <cstdint>

H3_GAME_FUNCTION(82291AB0, texture_camera_set_from_scripted_view);

namespace
{
    using namespace h3::native::helpers;
    namespace objects = h3::native::objects;
    namespace tls = h3::native::game::tls;  // the list of each thread: where the parts of the game's state are
    namespace ppc = h3::native::cseries::ppc;
    using h3::native::Call;
}

// Moves the scripted camera's clock on by one tick, and in a cutscene (state 5) the cutscene with it.
// Cutscenes run at 30 frames a second whatever the tick rate.
//   In:  nothing (the scripted camera's globals)
//   Out: +4 time, +20 a countdown; in a cutscene +96 its ticks, and either +76 (mode 2) or the current shot's
//        frame (+72), whose data goes to sub_82291AB0. A fade or limit that has passed is switched off
// (name unconfirmed)
H3_REPLACE_INT(82290F80, scripted_camera_update, {
    uint32_t r3 = ctx.r3.u32;
    uint32_t game = objects::TlsSlot(ctx, tls::kScriptedCamera), time = objects::TlsSlot(ctx, tls::kGameTimeGlobals);
    // The countdown stops at 0
    int32_t countdown = int32_t(Load32(game + 20) - 1);
    if (countdown < 0)
        countdown = 0;
    Store32(game + 20, uint32_t(countdown));
    {
        ppc::FlushModeOff flushModeOff(ctx);
        // Add the length of a tick to the time
        StoreFloat(game + 4, Single(Real(time + 8) + Real(game + 4)));
    }
    // Not a cutscene
    if (Load16(game + 2) != 5)
        return r3;
    uint32_t ticks = Load32(game + 96) + 1;
    Store32(game + 96, ticks);
    h3::native::GuestFrame frame(ctx, base, 32);
    int32_t thirtieths;
    {
        ppc::FlushModeOff flushModeOff(ctx);
        // How many frames of the cutscene is that? They are 1/30 of a second each
        double elapsed = Single(Single(double(int32_t(ticks))) * Real(time + 8));
        thirtieths = ppc::Fctiwz(Single(elapsed * Real(0x8202AF7C)));  // 30.0
    }
    Store32(frame.Address(0), uint32_t(thirtieths));
    // Mode 2 only counts
    if (Load16(game + 104) == 2)
    {
        Store32(game + 76, uint32_t(thirtieths));
        if (Single(double(thirtieths)) > Real(game + 108))
            Store16(game + 104, 0);
        return r3;
    }
    // A shot is running
    uint32_t chapter = game + 64;
    if (Load32(chapter) != 0xFFFFFFFF)
    {
        uint32_t tag = objects::RawTagAddress(Load32(chapter));
        int32_t frameIndex = int32_t(Load32(chapter + 8)), index = int32_t(Load32(chapter + 4));
        // A shot is 164 bytes in the cutscene's tag. If its frames are over but there is another shot, stay at the
        // last frame until that one takes over
        uint32_t entry = Load32(tag + 76) + uint32_t(index) * 164;
        int32_t frames = int32_t(Load32(entry + 152));
        if (frameIndex >= frames && int32_t(Load32(tag + 72)) > index + 1)
            Store32(chapter + 8, uint32_t(frames - 1));
        // Not while a certain picture is shown on the HUD
        bool skip = Load32(objects::TlsSlot(ctx, tls::kCortanaEffect)) == 0xFFFFFFFF && Load8(chapter + 20) == 0;
        if (!skip)
        {
            // Each frame of the shot has 68 bytes: where the camera is
            int32_t count = int32_t(Load32(entry + 152)), current = int32_t(Load32(chapter + 8));
            if (count > 0 && current >= 0 && current < count)
                r3 = Call(ctx, base, texture_camera_set_from_scripted_view, Load32(entry + 156) + uint32_t(current) * 68);
        }
        // Move on by as many frames as have passed since the last time
        uint32_t position = Load32(chapter + 8), last = Load32(chapter + 12), now = Load32(frame.Address(0));
        Store32(chapter + 12, now);
        Store32(chapter + 8, position - last + now);
    }
    // A fade or limit has passed
    if (Load16(chapter + 40) == 1 && Single(double(int32_t(Load32(chapter + 12)))) > Real(chapter + 44))
        Store16(chapter + 40, 0);
    return r3;
})
