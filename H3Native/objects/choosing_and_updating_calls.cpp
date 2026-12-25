// Medium-sized functions from many places: which shaders and textures the graphics chip uses, functions of the level's scripts,
// parts of effects, and what AI characters aim at.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "objects/call_helpers.h"
#include "objects/shared_lock.h"
#include "replace.h"
#include "types/behavior_names.h"
#include "types/graphics_names.h"
#include "types/string_names.h"

#include <cmath>
#include <cstdint>
#include <optional>

namespace names = h3::native::names;  // the game's own names for parts, animations and values

// The console's
PPC_EXTERN_FUNC(__imp__RtlEnterCriticalSection);
PPC_EXTERN_FUNC(__imp__RtlLeaveCriticalSection);
PPC_EXTERN_FUNC(__imp__KeEnterCriticalRegion);
PPC_EXTERN_FUNC(__imp__KeLeaveCriticalRegion);
PPC_EXTERN_FUNC(__imp__VdRetrainEDRAM);
PPC_EXTERN_FUNC(__imp__VdRetrainEDRAMWorker);

PPC_EXTERN_FUNC(sub_82084740);  // data_iterator_next
PPC_EXTERN_FUNC(sub_82085528);  // datum_delete
PPC_EXTERN_FUNC(sub_8209D1A0);
PPC_EXTERN_FUNC(sub_820A8988);  // object_changed
PPC_EXTERN_FUNC(sub_820AAF90);
PPC_EXTERN_FUNC(sub_820AB8A0);  // hs_thread_return
PPC_EXTERN_FUNC(sub_820B36B8);  // pathfinding_sector_reference_valid
PPC_EXTERN_FUNC(sub_820B3C10);
PPC_EXTERN_FUNC(sub_820B4560);  // actor_weapon_lacks_flag_24
PPC_EXTERN_FUNC(sub_820B4838);  // record_object_is_creature
PPC_EXTERN_FUNC(sub_820C2288);
PPC_EXTERN_FUNC(sub_820C80F0);  // actor_prop_set_next_look
PPC_EXTERN_FUNC(sub_820D4C50);  // ai_handle_get_actor
PPC_EXTERN_FUNC(sub_820D5140);  // actor_find_command_script
PPC_EXTERN_FUNC(sub_820F0660);
PPC_EXTERN_FUNC(sub_820F0748);
PPC_EXTERN_FUNC(sub_820F25A0);  // matrix4x3_inverse
PPC_EXTERN_FUNC(sub_820F7998);
PPC_EXTERN_FUNC(sub_820FE330);  // havok_body_get_object
PPC_EXTERN_FUNC(sub_82101518);
PPC_EXTERN_FUNC(sub_82106EF8);
PPC_EXTERN_FUNC(sub_82110800);
PPC_EXTERN_FUNC(sub_821109A0);
PPC_EXTERN_FUNC(sub_82112918);
PPC_EXTERN_FUNC(sub_8212CD58);  // countdown_bytes_update
PPC_EXTERN_FUNC(sub_8213EC88);
PPC_EXTERN_FUNC(sub_821479C0);
PPC_EXTERN_FUNC(sub_821493C0);
PPC_EXTERN_FUNC(sub_8214A9F8);
PPC_EXTERN_FUNC(sub_8214AAA0);
PPC_EXTERN_FUNC(sub_8214C8A8);
PPC_EXTERN_FUNC(sub_8214C918);
PPC_EXTERN_FUNC(sub_8214D118);
PPC_EXTERN_FUNC(sub_8214D200);
PPC_EXTERN_FUNC(sub_8214D2D0);  // device_set_word_11812
PPC_EXTERN_FUNC(sub_8214D2E8);
PPC_EXTERN_FUNC(sub_8214D4B8);
PPC_EXTERN_FUNC(sub_8214D5B0);
PPC_EXTERN_FUNC(sub_82151DF0);
PPC_EXTERN_FUNC(sub_82152178);
PPC_EXTERN_FUNC(sub_82153D28);  // render_state_push
PPC_EXTERN_FUNC(sub_82153E00);
PPC_EXTERN_FUNC(sub_82153F38);
PPC_EXTERN_FUNC(sub_82156C38);
PPC_EXTERN_FUNC(sub_82156D30);
PPC_EXTERN_FUNC(sub_82167F00);  // device_set_bool_constants
PPC_EXTERN_FUNC(sub_82168710);
PPC_EXTERN_FUNC(sub_8216CDC0);
PPC_EXTERN_FUNC(sub_8216D528);
PPC_EXTERN_FUNC(sub_8216DCB0);
PPC_EXTERN_FUNC(sub_82170DE8);
PPC_EXTERN_FUNC(sub_82171168);
PPC_EXTERN_FUNC(sub_82175490);
PPC_EXTERN_FUNC(sub_82175C68);
PPC_EXTERN_FUNC(sub_82189960);
PPC_EXTERN_FUNC(sub_8218EA38);
PPC_EXTERN_FUNC(sub_821BE128);
PPC_EXTERN_FUNC(sub_821F19F0);
PPC_EXTERN_FUNC(sub_8224DC70);
PPC_EXTERN_FUNC(sub_822605B0);
PPC_EXTERN_FUNC(sub_82267380);
PPC_EXTERN_FUNC(sub_82267488);
PPC_EXTERN_FUNC(sub_82267610);
PPC_EXTERN_FUNC(sub_82267708);
PPC_EXTERN_FUNC(sub_822B4D28);
PPC_EXTERN_FUNC(sub_822B4F50);
PPC_EXTERN_FUNC(sub_822B7010);
PPC_EXTERN_FUNC(sub_822B7220);
PPC_EXTERN_FUNC(sub_8231CF70);
PPC_EXTERN_FUNC(sub_8231D560);
PPC_EXTERN_FUNC(sub_823272C8);  // unit_update_held_flags
PPC_EXTERN_FUNC(sub_82334BE8);  // light_delete
PPC_EXTERN_FUNC(sub_8234A880);
PPC_EXTERN_FUNC(sub_8234B050);
PPC_EXTERN_FUNC(sub_8234EA98);  // weapon_reset
PPC_EXTERN_FUNC(sub_823513E8);
PPC_EXTERN_FUNC(sub_82351508);
PPC_EXTERN_FUNC(sub_8235CDA0);
PPC_EXTERN_FUNC(sub_82361D58);  // unit_get_animation_end
PPC_EXTERN_FUNC(sub_8237E638);
PPC_EXTERN_FUNC(sub_823A9FD8);
PPC_EXTERN_FUNC(sub_823AA190);  // game_mode_objects_attach
PPC_EXTERN_FUNC(sub_823BF000);
PPC_EXTERN_FUNC(sub_824470D0);
PPC_EXTERN_FUNC(sub_82447C70);  // table2d_get_element
PPC_EXTERN_FUNC(sub_82489BF8);
PPC_EXTERN_FUNC(sub_824FBA58);  // command_script_order_begin
PPC_EXTERN_FUNC(sub_824FD400);
PPC_EXTERN_FUNC(sub_82500860);
PPC_EXTERN_FUNC(sub_82501138);
PPC_EXTERN_FUNC(sub_8252A068);  // surface_matrix_get
PPC_EXTERN_FUNC(sub_8253BE58);
PPC_EXTERN_FUNC(sub_8255B280);
PPC_EXTERN_FUNC(sub_82560940);
PPC_EXTERN_FUNC(sub_82561630);  // asks all main rules for firing positions (the list at 0x820225F0)
PPC_EXTERN_FUNC(sub_825616C0);  // asks the last rules (the list at 0x82022660) until one says no
PPC_EXTERN_FUNC(sub_825750E0);
PPC_EXTERN_FUNC(sub_8257F8F8);
PPC_EXTERN_FUNC(sub_825A2F30);
PPC_EXTERN_FUNC(sub_825A3DF0);
PPC_EXTERN_FUNC(sub_825AA6B8);
PPC_EXTERN_FUNC(sub_825AA9D0);
PPC_EXTERN_FUNC(sub_8263D3B0);

namespace
{
    namespace surfaces = h3::native::surfaces;  // the pictures that are drawn into
    namespace behaviors = h3::native::behaviors;  // the numbers of what AI characters do
    using namespace h3::native::objects::call_helpers;
    namespace ppc = h3::native::cseries::ppc;
    using h3::native::Call;
    using h3::native::GuestFrame;
    using h3::native::GuestFunction;
    using h3::native::objects::Load16;
    using h3::native::objects::Load32;
    using h3::native::objects::Load8;
    using h3::native::objects::ShiftBit;
    using h3::native::objects::Single;
    using h3::native::objects::TlsSlot;

    constexpr uint32_t kScriptThreads = 108;    // slot: the threads that run the level's scripts, 1316 bytes each
    constexpr uint32_t kSteps = 0x8281DC68;      // {.., +30856 how many objects, +30860 which step of the picture, ...}
    constexpr uint32_t kTableStore = 0x8274B910;  // {.., +68 how many models are in use, .., +83 to +85 it is stopped}
    constexpr uint32_t kSize = 0x8273A248;       // the picture's {width, height}

    // Forgets which part of the picture was drawn last
    void ForgetLastArea() { Copy(0x830F5D20, 0x8273A160, 16); }

    // Creates one of an effect's parts, and puts it at the end of the list of them.
    //   event {a number, .., +9 which kind of part}, `first` where the first part is noted. The functions differ for each kind
    uint32_t AddPart(PPCContext& ctx, uint8_t* base, uint32_t event, uint32_t events, uint32_t eventSize, uint32_t first,
                     uint32_t parts, uint32_t partSize, GuestFunction create, GuestFunction append)
    {
        const uint32_t a = ctx.r4.u32, b = ctx.r5.u32;
        // The event's handle: its number, and which entry of the table it is
        const uint32_t index = uint32_t(int32_t(event - Load32(TlsSlot(ctx, events) + 68)) / int32_t(eventSize));
        const uint32_t part = Call(ctx, base, create, uint32_t(Load8(event + 9)), index | uint32_t(Load16(event)) << 16, a, b);
        if (part == kNone)
            return part;
        if (Load32(first) == kNone)
        {
            Store32(first, part);
            return part;
        }
        const uint32_t next = TlsElement(ctx, parts, Load32(first), partSize) + 4;
        if (Load32(next) == kNone)
            Store32(next, part);
        else
            Call(ctx, base, append, TlsElement(ctx, parts, Load32(next), partSize), part);
        return part;
    }
}

// An AI character notices something that it knows already, or stops noticing it.
//   In:  r3 character; r4 what it knows; r5 = 1 it notices it; r6 = 1 forget how that was found out
//   Out: r3 is what the last function leaves, or the character
// (name unconfirmed)
H3_REPLACE_INT(82563808, actor_prop_set_noticed, {
    const uint32_t actor = ctx.r3.u32, prop = ctx.r4.u32, notices = ctx.r5.u32;
    const bool forget = True(ctx.r6.u32);
    const uint32_t tracking = Load32(TlsElement(ctx, kProps, prop, 60) + 20);
    // It only knows of this one, but doesn't follow where it is
    if (tracking == kNone)
        return actor;
    const uint32_t entry = TlsElement(ctx, kTrackings, tracking, 256);
    if (entry == 0 || entry + 116 == 0)
        return actor;
    uint32_t result = actor;
    const uint32_t since = entry + 172;
    if (True(notices))
    {
        // Remember since when, and tell the character's other parts about it
        Store32(since, Load32(TlsSlot(ctx, kGameTime) + 12));
        result = Call(ctx, base, sub_820B4560, actor, notices);
        if (!True(result))
            result = Call(ctx, base, sub_820C80F0, actor, prop, notices, 0u);
    }
    else
        // Not noticed any more: there is no "since when"
        Store32(since, kNone);
    return forget ? Call(ctx, base, sub_820B3C10, actor, prop, kNone) : result;
})

// Draws all models of this step of the picture: first whole objects, then the single parts.
//   In:  r3 how; r4 which ones
//   Out: r3 is what the last function leaves
// (name unconfirmed)
H3_REPLACE_INT(821753B0, models_draw_step, {
    constexpr uint32_t kParts = 0x827BB5F8, kNoStates = 0x828C484E;
    const uint32_t how = ctx.r3.u32, which = ctx.r4.u32;
    // Only the objects that this step has added: those before them belong to the steps before it
    const int32_t firstObject = int32_t(Load32(kSteps + 30888 + Load32(kSteps + 30860) * 4));
    for (int32_t i = firstObject; i < int32_t(Load32(kSteps + 30856)); ++i)
        Call(ctx, base, sub_82175490, uint32_t(i), how, which);
    for (uint32_t i = 30912; i < 30924; i += 4)  // no shader and no textures are chosen
        Store32(kSteps + i, kNone);
    uint32_t result = Call(ctx, base, sub_82170DE8, 255u, 0u, 0u, 0u);
    // The same for the single parts
    const int32_t firstPart = int32_t(Load32(kSteps + 30864 + Load32(kSteps + 30860) * 4));
    for (int32_t i = firstPart; i < int32_t(Load16(kParts + 1032)); ++i)
        result = Call(ctx, base, sub_82175C68, uint32_t(i), how, which);
    return Load8(kNoStates) != 0 ? result : Call(ctx, base, sub_8216D528, 0u);
})

// The script function sleep_forever: a script stops for good. Without an argument, the one that calls it.
//   In:  r3 which function of the scripts; r4 the script's thread; r5 = 1 it is called for the first time.
//        The argument is another script
//   Out: r3 is what the last function leaves
H3_REPLACE_INT(8224C430, script_sleep_forever, {
    constexpr uint32_t kCalls = 0x827EA8E0;  // the address of the scripts' parts, 24 bytes each: +8 next, +16 first argument
    const uint32_t threadId = ctx.r4.u32, entry = TlsElement(ctx, kScriptThreads, threadId, 1316), table = Load32(kCalls);
    // Which call in the script is this, and does it have an argument?
    const uint32_t current = Element(table, Load32(entry + uint32_t(Short(entry + 16)) + 36), 24);
    const uint32_t argument = Load32(Element(table, Load32(current + 16), 24) + 8);
    GuestFrame frame(ctx, base, 48);
    uint32_t sleeper = threadId;
    // Work out which script that is, and find the thread that runs it
    if (argument != kNone)
    {
        const uint32_t answer = frame.Address(0);
        Store32(answer, 0);
        Call(ctx, base, sub_820AAF90, threadId, argument, 0u, answer);
        sleeper = Call(ctx, base, sub_8224DC70, uint32_t(Load16(answer)));
    }
    // +8 says when a thread goes on. -2 = never
    if (sleeper != kNone)
        Store32(TlsElement(ctx, kScriptThreads, sleeper, 1316) + 8, uint32_t(-2));
    return Call(ctx, base, sub_820AB8A0, threadId, 0u);
})

// The script function cs_swarm_to: the character that runs this script goes to a place like a swarm.
//   In:  r3 which function of the scripts; r4 the script's thread; r5 = 1 it is called for the first time.
//        The arguments are {the place, how close is close enough}
//   Out: r3 is what the last function leaves, or 0 = the arguments aren't ready
H3_REPLACE_INT(822CC068, script_cs_swarm_to, {
    const uint32_t threadId = ctx.r4.u32, arguments = ScriptArguments(ctx, base, ctx.r3.u32, threadId, ctx.r5.u32);
    // The arguments aren't ready: the thread works them out first, and then comes back here
    if (arguments == 0)
        return 0;
    // Which character runs this script, and may the script give it orders?
    const uint32_t thread = TlsElement(ctx, kScriptThreads, threadId, 1316);
    const uint32_t actor = Call(ctx, base, sub_820D4C50, Load32(thread + 32));
    if (actor != kNone)
        if (const uint32_t order = Call(ctx, base, sub_820D5140, actor, threadId, 0u); order != kNone)
        {
            const uint32_t place = Load32(arguments);
            const double number = Real(arguments + 4);
            // Only if there is such a place in this level
            if (True(Call(ctx, base, sub_824FD400, place)))
            {
                const uint32_t goal = Call(ctx, base, sub_824FBA58, order, 27u, 1u);
                StoreFloat(goal + 4, number);
                Store32(goal + 36, place);
            }
            // The script goes on when the character has arrived
            Store32(thread + 8, uint32_t(-3));
        }
    return Call(ctx, base, sub_820AB8A0, threadId, 0u);
})

// Lets the network know a new character, when this console decides what happens.
//   In:  r3 character
//   Out: r3 is what the last function leaves, or the character
// (name unconfirmed)
H3_REPLACE_INT(823AA4F0, unit_register_in_network, {
    constexpr uint32_t kNetwork = 0x82808574;
    const uint32_t object = ctx.r3.u32;
    if (Byte(TlsSlot(ctx, kGame) + 20) != 5)  // 5: it decides, and others play along
        return object;
    const uint32_t data = Data(ctx, object);
    // Put together what the others must know about it
    Call(ctx, base, sub_823AA190, object);
    // Its number in the network: from now on, both sides mean the same character by it
    Store32(data + 368, Call(ctx, base, sub_823BF000, Load32(kNetwork), kNone, object));
    Call(ctx, base, sub_823272C8, object, 1u);
    // Send it with the next message
    return Call(ctx, base, sub_820A8988, object, 0x4000u);
})

// Works on all sounds that wait in a list, until it is empty or one can't be done.
//   In:  r3 owner of the list: +68 the list's own link
//   Out: r3 below 0 = something went wrong
// (name unconfirmed)
H3_REPLACE_INT(8213F028, sound_queue_work, {
    const uint32_t list = ctx.r3.u32 + 68;
    const uint32_t lock = TakeSharedLock(ctx, base);
    int32_t result = 0;
    // A list that points at itself is empty
    while (result >= 0 && Load32(list) != list)
    {
        // The link is inside the sound; its own number says where in it
        const uint32_t sound = Load32(list) - Load32(list + 8);
        if (sound == 0)
            break;
        // This takes the sound out of the list, so the next one is the first then
        result = int32_t(Call(ctx, base, sub_8213EC88, sound, 0u));
    }
    GiveSharedLockBack(ctx, base, lock);
    return uint32_t(result);
})

// Chooses a vertex shader, and how the vertices are read for it.
//   In:  r3 the shaders of a tag, or 0 = none; r4 which kind of vertices; r5 which way of drawing; r6 which one of those
//   Out: r3 = 1 it was found
// (name unconfirmed)
H3_REPLACE_INT(8214D118, device_choose_vertex_shader, {
    const uint32_t shaders = ctx.r3.u32, vertices = ctx.r4.u32, way = ctx.r6.u32;
    ForgetLastArea();
    // None is wanted: that always works
    if (shaders == 0)
    {
        Call(ctx, base, sub_8214D2E8, Load32(kDevice), 0u);
        return 1;
    }
    // Find the shader that fits this kind of vertices and this way of drawing
    const uint32_t entry = Call(ctx, base, sub_82447C70, shaders, vertices, way, 0u);
    const uint32_t shader = entry != 0 ? Load32(entry + 76) : 0;
    // How the vertices are read is set in any case, even without a shader
    const uint32_t reading = Call(ctx, base, sub_8214D200, vertices, 0u, way);
    Call(ctx, base, sub_8214D2D0, Load32(kDevice), reading);
    if (shader == 0)
        return 0;
    Call(ctx, base, sub_8214D2E8, Load32(kDevice), shader);
    return 1;
})

// Counts down how long a player's controller still shakes, and tells the other consoles when it changes.
//   In:  r3 which one
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8220C538, controller_effect_update, {
    constexpr uint32_t kControllers = 100, kIsClient = 4;
    const uint32_t which = ctx.r3.u32, state = TlsSlot(ctx, kControllers) + (which & 0xFFFF) * 24 + 0x10000 + 692;
    uint32_t result = which;
    // A console that only plays along is told by the other one
    if (Load8(TlsSlot(ctx, kGame) + 20) != kIsClient)
    {
        const int32_t before = Byte(state + 20);
        result = Call(ctx, base, sub_8212CD58, state);
        // It has changed, so the others must know
        if (before != Byte(state + 20))
            result = Call(ctx, base, sub_823A9FD8, uint32_t(int32_t(int16_t(which))), 64u);
    }
    // It doesn't shake
    if (Load16(state + 16) == 0)
        return result;
    const int32_t left = int32_t(Load16(state + 18)) - 1;
    Store16(state + 18, left > 0 ? uint32_t(left) : 0);
    if (left > 0)
        return result;
    // Its time is over
    Store8(state, 0);
    Store16(state + 16, 0);
    Store16(state + 18, 0);
    return result;
})

// Changes the rules that count for one player, and tells the other consoles.
//   In:  r3 player; r4 the new rules: four parts, and two numbers at +24 and +26
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82267298, player_change_traits, {
    const uint32_t player = ctx.r3.u32, traits = ctx.r4.u32;
    // Each of the four parts has its own function: how much the player can take, the weapons, the movement, the looks
    Call(ctx, base, sub_82267380, player, traits);
    Call(ctx, base, sub_82267488, player, traits + 8);
    Call(ctx, base, sub_82267610, player, traits + 16);
    const uint32_t result = Call(ctx, base, sub_82267708, player, traits + 20);
    const uint32_t data = TlsElement(ctx, kPlayers, player, 880);
    // Each number is only taken if it is new and one that exists. 0 = leave it
    bool changed = false;
    for (uint32_t i = 0; i < 2; ++i)
    {
        const uint32_t place = data + 744 + i * 2, now = Load16(traits + 24 + i * 2), most = i == 0 ? 4 : 7;
        if (Load16(place) == now)
            continue;
        // A number that is out of range, or 0, isn't taken. But the original still says that something has changed
        changed = true;
        if (now <= most && now != 0)
            Store16(place, now);
    }
    return changed ? Call(ctx, base, sub_823A9FD8, uint32_t(int32_t(int16_t(player))), 32u) : result;
})

// The script function player_control_unlock_gaze: a player may look around freely again, after a script has turned the view.
//   In:  r3 which function of the scripts; r4 the script's thread; r5 = 1 it is called for the first time.
//        The argument is the player's character
//   Out: r3 is what the last function leaves, or 0 = the arguments aren't ready
H3_REPLACE_INT(822DD940, script_player_control_unlock_gaze, {
    constexpr uint32_t kMapping = 216, kControls = 120;
    const uint32_t threadId = ctx.r4.u32, arguments = ScriptArguments(ctx, base, ctx.r3.u32, threadId, ctx.r5.u32);
    // The arguments aren't ready: the thread works them out first, and then comes back here
    if (arguments == 0)
        return 0;
    if (const uint32_t object = Load32(arguments); object != kNone)
    {
        GuestFrame frame(ctx, base, 32);
        // Which threadId has this character, and on which part of the screen is that threadId?
        const uint32_t owner = Load32(Data(ctx, object) + 380);
        // Without a threadId, the original reads a number that nobody has set. Do the same
        const uint32_t user = owner != kNone ? Load32(TlsSlot(ctx, kMapping) + ((owner & 0xFFFF) + 29) * 4)
                                             : Load32(frame.Address(0));
        if (user != kNone)
        {
            const uint32_t control = TlsSlot(ctx, kControls) + user * 236;
            // End it at once
            Store8(control + 232, 0);
            StoreFloat(control + 248, Real(kZero));
        }
    }
    return Call(ctx, base, sub_820AB8A0, threadId, 0u);
})

// Gives a piece of memory back to a store that keeps a list of what is in use.
//   In:  r3 the store: +2608 where it begins, +2612 how large it is, +2616 how many are in use, +2624 a lock; r4 the piece
//   Out: r3 is what the last function leaves
// (name unconfirmed)
H3_REPLACE_INT(822E0008, memory_store_free, {
    const uint32_t store = ctx.r3.u32, piece = ctx.r4.u32, lock = store + 2624, countAt = store + 2616;
    // Take the lock: other threads use this store, too
    Call(ctx, base, sub_822605B0, lock);
    // The list is at the store's end and grows downwards: {where in the store, how large}
    const uint32_t start = Load32(store + 2608), end = start + Load32(store + 2612);
    for (int32_t i = 0; i < int32_t(Load32(countAt)); ++i)
    {
        // Not this one
        if (Load32(end - 8 - uint32_t(i) * 8) + start != piece)
            continue;
        // Those behind it move up
        for (int32_t j = i; j < int32_t(Load32(countAt)) - 1; ++j)
        {
            const uint32_t to = end - 8 - uint32_t(j) * 8;
            Store32(to, Load32(to - 8));
            Store32(to + 4, Load32(to - 4));
        }
        Store32(countAt, Load32(countAt) - 1);
        break;
    }
    Store64(lock + 40, ~uint64_t(0));  // nobody has it
    return Call(ctx, base, __imp__RtlLeaveCriticalSection, lock + 12);
})

// Ends everything that hangs on an object: effects, lights and sounds.
//   In:  r3 object: +322 and +324 of its data how large the list of them is and where
//   Out: r3 is what the last function leaves, or the object
// (name unconfirmed)
H3_REPLACE_INT(8231F778, object_delete_attachments, {
    constexpr uint32_t kSounds = 4;  // slot
    const uint32_t object = ctx.r3.u32, data = Data(ctx, object), list = data + uint32_t(Short(data + 324));
    const int32_t count = int32_t(uint32_t(Short(data + 322)) >> 3);
    uint32_t result = object;
    for (int32_t i = 0; i < count; ++i)
    {
        const uint32_t entry = list + uint32_t(i) * 8, thing = Load32(entry + 4);  // {kind, .., +4 the thing}
        const int32_t kind = Byte(entry);
        if (kind != -1)
            result = thing;
        // What it is decides who has to end it
        if (kind != -1 && thing != kNone)
        {
            if (kind == 0)
                result = Call(ctx, base, sub_82334BE8, thing, 1u);
            else if (kind == 1)
                result = Call(ctx, base, sub_82085528, TlsSlot(ctx, kSounds), thing);
            else if (kind == 2)
                result = Call(ctx, base, sub_820F7998, thing);
        }
        // Now this place in the list is empty
        Store32(entry + 4, kNone);
        Store8(entry, 0xFF);
    }
    // Nothing hangs on it any more
    Store32(data + 4, Load32(data + 4) & ~0x30u);
    return result;
})

// Copies a word of a text, and changes what is written like "&amp;" to the letter that it means. A '<' ends the word.
//   In:  r4 the text, two bytes for each letter; r5 where to put how many letters were read; r6 where to put the word; r7 how many
//        have room; r8 where to put how many it has
//   Out: r3 = 1 at least one was read
// (name unconfirmed)
H3_REPLACE_INT(8257FE90, text_read_word, {
    const uint32_t text = ctx.r4.u32, readOut = ctx.r5.u32, out = ctx.r6.u32, countOut = ctx.r8.u32;
    const int32_t room = int32_t(ctx.r7.u32);
    GuestFrame frame(ctx, base, 96);
    const uint32_t length = frame.Address(0);
    int32_t read = 0, count = 0;
    while (Load16(text + uint32_t(read) * 2) != 0)
    {
        const uint32_t from = text + uint32_t(read) * 2;
        // A new word begins. (As the very first letter, it belongs to this one)
        if (Load16(from) == '<' && read != 0)
            break;
        // Is it something like "&amp;"? Then which letter does it mean, and how long is it in the text?
        Store32(length, 0);
        const uint32_t special = uint32_t(int32_t(int8_t(Call(ctx, base, sub_8257F8F8, from, length)))) & 0xFFFF;
        // No more room
        if (count >= room)
            break;
        Store16(out + uint32_t(count) * 2, special != 0 ? special : Load16(from));
        read += special != 0 ? int32_t(Load32(length)) : 1;
        ++count;
    }
    Store32(readOut, uint32_t(read));
    Store32(countOut, uint32_t(count));
    return read > 0 ? 1 : 0;
})

// Gets room for numbers that a shader needs, in the graphics chip's list of commands.
//   In:  r3 device: +14916 how much was used, +14920 how much may be used before the list is sent; r4 how many numbers; r5 how
//        they must lie
//   Out: r3 where the room is, or 0
// (name unconfirmed)
H3_REPLACE_INT(821478D8, device_get_constant_room, {
    const uint32_t device = ctx.r3.u32, count = ctx.r4.u32, even = ctx.r5.u32, states = device + 10941;
    constexpr uint32_t kIsFull = 0x20;
    // It was full before, and nothing has been sent since then
    if ((Load8(states) & kIsFull) != 0)
        return 0;
    GuestFrame frame(ctx, base, 32);
    const uint32_t size = frame.Address(0), recorded = Load32(device + 13500);  // recorded: a list that is played later
    Store32(size, count * 4);
    // Where the room comes from depends on whether the commands are run now, or recorded for later
    uint32_t place;
    if (recorded == 0)
        place = Call(ctx, base, sub_821479C0, device, 1u, size, even);
    else if (Load32(recorded + 152) != 0)
        place = Call(ctx, base, sub_825AA6B8, device, 1u, size, even);
    else
        place = Call(ctx, base, sub_825AA9D0, recorded, 1u, size, even);
    const uint32_t used = Load32(device + 14916) + Load32(size);
    Store32(device + 14916, used);
    if (used > Load32(device + 14920) && Load32(device + 13216) == 0)
    {
        // Enough for once: pretend that the list ends soon, so that it is sent
        const uint32_t now = Load32(device + 48);
        const bool other = Load32(device + 14908) != Load32(device + 14888);
        Store32(device + 56, now);
        Store32(device + 52, now + 160);
        if (other)
            Store32(device + 14900, Load32(device + 14892));
    }
    // Remember that it is full, so that the next one needn't try
    if (place == 0)
        Store8(states, Load8(states) | kIsFull);
    return place;
})

// Tells the graphics chip how many threads it may use for vertices and for pixels, and how much room each kind of shader has.
//   In:  r3 device; r4 which kind of commands this counts for; r5 and r6 how many threads, both 0 = as usual
//   Out: r3 is what the called function leaves
// (name unconfirmed)
H3_REPLACE_INT(8214C310, device_set_shader_threads, {
    const uint32_t device = ctx.r3.u32, kinds = ctx.r4.u32, setting = device + 10920;
    uint32_t vertex = ctx.r5.u32, pixel = ctx.r6.u32;
    if (vertex == 0 && pixel == 0)
        vertex = 64, pixel = 64;
    // Seven bits each
    if ((kinds & 1) != 0)
        Store32(setting, 0);
    else
        Store32(setting, (Load32(setting) & ~0x7F7F0u) | (vertex & 0x7F) << 12 | (pixel & 0x7F) << 4);
    // Only for those kinds of commands that are in use now
    const uint32_t which = Load32(device + 12708) & kinds;
    uint32_t place = CommandPlace(ctx, base, device);
    const uint32_t command = which | 0xC0013F00;  // "read these commands", two words follow: how many and where
    const uint32_t chosen = device + 13776 + vertex * 8;
    constexpr uint32_t kChipAddress = 0x00FFFFFF;
    for (const uint32_t from : {device + 13768, chosen, device + 14800})
    {
        // Three prepared lists: what goes before, the one for this number of threads, and what comes after it
        Store32(place + 4, command);
        Store32(place + 8, Load32(from + 4));
        Store32(place + 12, Load32(from) & kChipAddress);
        place += 12;
    }
    Store32(device + 48, place);
    return Call(ctx, base, sub_825A2F30, device);
})

// Finds out what can be seen from the camera: in which cluster it is, and which others are visible from there.
//   In:  r3 view: +332 the camera, +468 what it sees, +10676 and +10688 which player and window
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82153C40, view_find_visible, {
    constexpr uint32_t kDrawing = 0x829E7EA0 + 0x30E70;  // the address of what is drawn in this picture
    constexpr uint32_t kVisible = 0x8313CEC0;            // one bit for each cluster, 32 bytes for each structure
    const uint32_t view = ctx.r3.u32;
    GuestFrame frame(ctx, base, 32);
    const uint32_t cluster = frame.Address(0);  // {structure, which}, one byte each
    // Not known yet
    Store16(cluster, 0xFFFF);
    // Forget what was visible in the last picture
    Call(ctx, base, sub_821493C0);
    Call(ctx, base, sub_82153D28);
    // Where is the camera, and what can be seen from there?
    Call(ctx, base, sub_82153E00, view, cluster);
    const uint32_t result = Call(ctx, base, sub_82153F38, view + 332, uint32_t(Load16(cluster)), view + 468,
                                 Load32(view + 10688), Load32(view + 10676), 0u);
    // Set one bit for each cluster that can be seen, so that others can ask quickly
    const uint32_t list = Load32(kDrawing) + 3376;  // {how many, 26 bytes each: which cluster}
    for (int32_t i = 0; i < Short(list); ++i)
    {
        const uint32_t seen = Load16(list + 2 + uint32_t(i) * 26);
        const uint32_t word = kVisible + uint32_t(int32_t(int8_t(seen >> 8))) * 32 + ((seen & 0xFF) >> 5) * 4;
        Store32(word, Load32(word) | 1u << (seen & 31));
    }
    return result;
})

// Lets the console find out anew how fast the picture's memory can be used. The console gives the commands, and wants to see what
// comes of them until it is content.
//   In:  r3 device; r4 a number for the console; r5 = 1 begin now
//   Out: r3 = 1
// (name unconfirmed)
H3_REPLACE_INT(82193700, device_retrain_memory, {
    constexpr uint32_t kLock = 0x82000728;  // the address of a lock
    constexpr uint32_t kCommands = 4096, kResults = 2048;
    const uint32_t device = ctx.r3.u32, number = ctx.r4.u32;
    const bool begin = ctx.r5.u32 != 0;
    GuestFrame frame(ctx, base, 2112);
    const uint32_t place = frame.Address(0), state = frame.Address(4), results = frame.Address(16);
    // Nobody may disturb this: not the console, and not another thread
    Call(ctx, base, __imp__KeEnterCriticalRegion);
    Call(ctx, base, __imp__RtlEnterCriticalSection, Load32(kLock));
    if (begin)
        Call(ctx, base, __imp__VdRetrainEDRAMWorker, 0u);
    Store32(state, 0);
    Store32(place, 0);
    // Is there anything to do at all?
    if (Call(ctx, base, __imp__VdRetrainEDRAM, number, place, kCommands, state, results, kResults) != 0)
    {
        if (!begin)
            Call(ctx, base, sub_825A3DF0, device);
        uint32_t more;
        do
        {
            // Get room for the commands, and let the console write them there
            Store32(place, Call(ctx, base, sub_82171168, device, kCommands) + 4);
            more = Call(ctx, base, __imp__VdRetrainEDRAM, number, place, kCommands, state, results, kResults);
            // The console has moved the place to where its commands end
            const uint32_t end = Load32(place) - 4;
            Store32(place, end);
            Store32(device + 48, end);
            Call(ctx, base, sub_825A3DF0, device);  // send them
        } while (more != 0);
    }
    Call(ctx, base, __imp__RtlLeaveCriticalSection, Load32(kLock));
    Call(ctx, base, __imp__KeLeaveCriticalRegion);
    return 1;
})

// Puts a thing into what keeps all models. When there are too many, the least important one goes.
//   In:  r3 the thing; r4 = 0 it is important
//   Out: r3 is what the last function leaves, or the thing
// (name unconfirmed)
H3_REPLACE_INT(821BC038, geometry_add, {
    constexpr uint32_t kGeometry = 0x828A1F04, kEntries = 0x828C425C, kIsWorking = 0x828C425A, kMustWait = 0x82F02CF0;
    const uint32_t thing = ctx.r3.u32;
    const bool important = !True(ctx.r4.u32);
    // Nothing can be added now
    if (Load8(kTableStore + 85) != 0)
        return thing;
    // There is room for 1,700. Find the one that is needed least, and take it out
    if (int32_t(Load32(kTableStore + 68)) >= 1700)
    {
        const uint32_t entry = Call(ctx, base, sub_820FE330, thing);
        Call(ctx, base, sub_821BE128, entry != kNone ? Load32(Element(Load32(kEntries), entry, 144) + 8) : kNone);
    }
    // Note that it is being worked on, for as long as that takes
    const uint32_t geometry = Load32(kGeometry);
    Store32(kTableStore + 68, Load32(kTableStore + 68) + 1);
    Store8(kIsWorking, 1);
    const uint32_t result = Call(ctx, base, sub_8263D3B0, geometry, thing, important ? 1u : 0u);
    Store8(kIsWorking, 0);
    // Somebody had to wait for this
    if (Load8(kMustWait) != 0 && Load8(kTableStore + 83) == 0)
    {
        Store8(kTableStore + 83, 0);
        Store8(kMustWait, 0);
    }
    return result;
})

// Creates one of an effect's particle systems.
//   In:  r3 the event of the effect: +24 its first one; r4 and r5 are passed on
//   Out: r3 the new one, or -1
// (name unconfirmed)
H3_REPLACE_INT(822B49B0, effect_event_add_particle_system, {
    const uint32_t event = ctx.r3.u32;
    return AddPart(ctx, base, event, 392, 48, event + 24, 496, 96, sub_822B4D28, sub_822B4F50);
})

// Creates one of an effect's beams.
//   In:  r3 the event of the effect: +20 its first one; r4 and r5 are passed on
//   Out: r3 the new one, or -1
// (name unconfirmed)
H3_REPLACE_INT(822B6C58, effect_event_add_beam, {
    const uint32_t event = ctx.r3.u32;
    return AddPart(ctx, base, event, 404, 44, event + 20, 504, 48, sub_822B7010, sub_822B7220);
})

// Changes how a text in the menu looks, as far as its skin says something about that.
//   In:  r3 the skin: +56 to +88 what it wants; r4 the text's look; r5 and r6 are passed on
//   Out: r3 is what the called function leaves
// (name unconfirmed)
H3_REPLACE_INT(824E6D20, text_look_apply_skin, {
    const uint32_t skin = ctx.r3.u32, look = ctx.r4.u32, a = ctx.r5.u32, b = ctx.r6.u32;
    // First everything that all parts of a menu have in common
    const uint32_t result = Call(ctx, base, sub_82489BF8, 1u, skin, look, a, b);
    // 0 and -1 mean: leave it
    if (const uint32_t text = Load32(skin + 56); text != kNone && text != 0)
        Store32(look + 52, text);
    if (const uint32_t color = Load32(skin + 72); color != kNone && color != 0)
        Store32(look + 56, color);
    if (const int32_t font = Short(skin + 76); font > 0 && font < 13)
        Store32(look + 60, uint32_t(font));
    if (Short(skin + 78) > 0)
        Store16(look + 64, Load16(skin + 78));
    if (Short(skin + 80) > 0)
        Store16(look + 66, Load16(skin + 80));
    if (const int32_t number = int32_t(Load32(skin + 88)); number > 0)
        Store32(look + 72, uint32_t(number));
    if (const int32_t number = int32_t(Load32(skin + 84)); number > 0)
        Store32(look + 68, uint32_t(number));
    return result;
})

// How good is a place for an AI character? All rules that count for the choice are asked, each may say that it is no good.
//   In:  r3 character; r4 the choice: +88 also places where one can't stand, +1816 there are more rules; r5 the place: +76 it is
//        good, +77 one can't stand there, +80 to +92 how good
//   Out: r3 = 1 it is good
// (name unconfirmed)
H3_REPLACE_INT(82561800, firing_position_evaluate, {
    const uint32_t actor = ctx.r3.u32, choice = ctx.r4.u32, place = ctx.r5.u32, good = place + 76;
    ppc::FlushModeOff flushModeOff(ctx);
    const double zero = Real(kZero);
    // Begin anew: good until a rule says otherwise
    for (uint32_t i = 80; i < 96; i += 4)
        StoreFloat(place + i, zero);
    Store8(place + 77, 0);
    Store8(good, 1);
    Store8(place + 78, 0);
    // Can one stand there at all?
    if (Load8(choice + 88) == 0 && !True(Call(ctx, base, sub_820B36B8, Load32(place) + 24)))
    {
        Store8(place + 77, 1);
        Store8(good, 0);
    }
    if (Load8(good) != 0)
        // The first rules are quick, and most places fail one of them
        Call(ctx, base, sub_82561630, actor, choice, 1u, place);
    if (Load8(good) != 0)
    {
        // The slow ones only for those that are left
        if (Load8(choice + 1816) != 0)
            Call(ctx, base, sub_82560940, actor, choice, place);
        Copy(place + 80, place + 88, 8);  // how good it was before the last rules
        Store8(good, Call(ctx, base, sub_825616C0, actor, choice, place));
    }
    return Load8(good);
})

// Works out which part of the picture a television surely shows: some hide the edges.
//   In:  r3 where to put it: {top, left, bottom, right}, two bytes each
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82148518, screen_get_sure_area, {
    const uint32_t out = ctx.r3.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    const uint32_t screen = Call(ctx, base, sub_824470D0);
    const double edge = Real(Load32(screen + 16) != 0 ? 0x82022838 : 0x8200217C);  // which part of the picture is edge
    // The same edge on both sides: 5% of the picture, for example, leaves 5% to 95%
    const double rest = Single(Real(kOne) - edge);
    const double width = Single(double(Short(kSize + 2))), height = Single(double(Short(kSize + 6)));
    const auto Whole = [](double value) { return uint32_t(int32_t(Single(value))); };
    Store16(out + 2, Whole(width * edge));
    Store16(out + 6, Whole(width * rest));
    Store16(out + 4, Whole(height * rest));
    Store16(out, Whole(height * edge));
    return screen;
})

// Ends a system of particles, with all its emitters.
//   In:  r3 the system: +8 the first emitter {.., +12 the next one, +16 its particles}
//   Out: r3 is what the last function leaves
// (name unconfirmed)
H3_REPLACE_INT(8214B4A0, particle_system_end, {
    constexpr uint32_t kSystems = 396, kEmitters = 428, kLists = 420;
    const uint32_t system = ctx.r3.u32;
    for (uint32_t emitter = Load32(TlsElement(ctx, kSystems, system, 96) + 8); emitter != kNone;)
    {
        const uint32_t entry = TlsElement(ctx, kEmitters, emitter, 144), next = Load32(entry + 12);
        // First all of its particles
        Call(ctx, base, sub_8214A9F8, entry);
        // Then the memory that they had on the graphics chip's side
        if (const uint32_t list = Load32(entry + 16); list != kNone)
        {
            const uint32_t places = TlsElement(ctx, kLists, list, 24);
            Call(ctx, base, sub_8214AAA0, Load32(places + 16), 1u);
            Store32(places + 16, kNone);
            Store16(places + 20, 0);
            Call(ctx, base, sub_82085528, TlsSlot(ctx, kLists), list);
        }
        Call(ctx, base, sub_82085528, TlsSlot(ctx, kEmitters), emitter);
        emitter = next;
    }
    return Call(ctx, base, sub_82085528, TlsSlot(ctx, kSystems), system);
})

// Chooses one of the shaders that the game itself has (not a material's), for example for shadows or for the blur.
//   In:  r3 which one; r4 which kind of vertices; r6 which way of drawing
//   Out: r3 = 1 it was found
// (name unconfirmed)
H3_REPLACE_INT(8216D438, device_choose_own_shader, {
    constexpr uint32_t kSettings = 0x827CF604;  // the address of the game's own settings: +1272 the tag with those shaders
    const uint32_t which = ctx.r3.u32, vertices = ctx.r4.u32, way = ctx.r6.u32, settings = Load32(kSettings);
    uint32_t found = 0;
    // At the very beginning there are none yet
    if (settings != 0)
    {
        const uint32_t tag = Load32(settings + 1272);
        // A list with 32 bytes for each: its vertex shader and its pixel shader
        const uint32_t entry = Load32((tag != kNone ? TagData(tag) : 0) + 60) + which * 32;
        const uint32_t vertexShader = Load32(entry + 12), pixelShader = vertexShader != kNone ? Load32(entry + 28) : kNone;
        // Only if there are both
        if (pixelShader != kNone)
        {
            const uint32_t pixels = TagData(pixelShader);
            const uint32_t first = Call(ctx, base, sub_8214D118, TagData(vertexShader), vertices, 0u, way);
            found = first & Call(ctx, base, sub_8214D4B8, pixels, way) & 0xFF;
        }
    }
    ForgetLastArea();
    return found;
})

// Lets an AI character control another body: the one that did so before lets go of it.
//   In:  r3 character: +16 its health, +20 its body, +48 its squad; r4 the body
//   Out: r3 is what the last function leaves, or the character
// (name unconfirmed)
H3_REPLACE_INT(825001C8, actor_take_body, {
    constexpr uint32_t kSquads = 132;  // {.., +8 the health of all of them}
    const uint32_t actor = ctx.r3.u32, object = ctx.r4.u32, data = Actor(ctx, actor), body = Data(ctx, object);
    const uint32_t before = Load32(body + 364);
    ppc::FlushModeOff flushModeOff(ctx);
    // It has this body already
    if (before == actor)
        return actor;
    // The one that had this body lets go of it, and this one of its old body
    if (before != kNone)
        Call(ctx, base, sub_82501138, before, 0u);
    if (Load32(data + 20) != kNone)
        Call(ctx, base, sub_82500860, actor);
    // Both know each other now
    Store32(data + 20, object);
    Store32(body + 364, actor);
    // The squad's health changes with it
    const uint32_t squad = Load32(data + 48) != kNone ? TlsElement(ctx, kSquads, Load32(data + 48), 176) : 0;
    if (squad != 0)
        StoreFloat(squad + 8, Single(Real(squad + 8) - Real(data + 16)));
    StoreFloat(data + 16, Real(body + 240));
    const uint32_t result = Call(ctx, base, sub_823272C8, object, 1u);
    if (squad != 0)
        StoreFloat(squad + 8, Single(Real(data + 16) + Real(squad + 8)));
    return result;
})

// A flock of small animals (birds, for example) starts to grow, or stops growing. A growing flock gets its new animals
// at one of its places; one that stopped shrinks until it has only so many left as is chosen here at random.
//   In:  r3 flock: +18 whether it grows, +20 how many animals are left before it grows again, +22 at which place new
//        animals appear; r4 its definition: +10 bits, +66 the least and +68 the most animals; r5 = 1 start growing
//   Out: r3 is what the called function leaves, or as it came
// (name unconfirmed)
H3_REPLACE_INT(8255C4C8, flock_set_growing, {
    const uint32_t flock = ctx.r3.u32, definition = ctx.r4.u32, grows = ctx.r5.u32;
    if (True(grows))
    {
        // With this bit set, a place is chosen again for each new animal: no fixed one then
        constexpr uint32_t kNewPlaceEachTime = 0x10;
        const bool eachTime = (Load16(definition + 10) & kNewPlaceEachTime) != 0;
        const uint32_t place = eachTime ? kNone : Call(ctx, base, sub_8255B280, flock);  // the definition is still in r4
        Store16(flock + 22, place);
        Store16(flock + 20, 0xFFFF);  // not used while it grows
        Store8(flock + 18, grows);
        return eachTime ? flock : place;
    }
    // It stops: shrink to a random number between the least and halfway to the most, before it may grow again
    uint32_t left = 0;
    if (const int32_t least = Short(definition + 66); least > 0)
    {
        const int32_t most = Short(definition + 68), middle = int16_t((least + most) / 2);
        left = NextRandomBelow(TlsSlot(ctx, kRandomSeed), middle - least) + uint32_t(least);
    }
    Store16(flock + 20, left);
    Store8(flock + 18, grows);
    Store16(flock + 22, 0xFFFF);  // no place
    return flock;
})

// Where would the body of an AI character be, if it played an animation so that it ends at a certain place?
//   In:  r3 character; r4 and r5 which animation; r8 and r9 the place and the direction; r10 where to put the position, or 0; the
//        10th value where to put the direction, or 0
//   Out: r3 = 1 there is such an animation
// (name unconfirmed)
H3_REPLACE_INT(8252A0F8, actor_find_animation_start, {
    const uint32_t body = Actor(ctx, ctx.r3.u32) + 20, a = ctx.r4.u32, b = ctx.r5.u32, position = ctx.r8.u32,
                   direction = ctx.r9.u32, positionOut = ctx.r10.u32, directionOut = Load32(ctx.r1.u32 + 92);
    GuestFrame frame(ctx, base, 224);
    // Three matrices: 13 real numbers each {size, three directions, position}
    const uint32_t hand = frame.Address(0), back = frame.Address(64), end = frame.Address(128);
    // Where shall the body be at the end?
    if (!True(Call(ctx, base, sub_8252A068, Load32(body), a, b, position, direction, end)))
        return 0;
    // How far does the animation move it?
    if (!True(Call(ctx, base, sub_82361D58, Load32(body), names::kFlight, names::kIdle, 0u, 3u, hand)))
        return 0;
    // From the end back to the beginning
    Call(ctx, base, sub_820F25A0, hand, back);
    Call(ctx, base, sub_8209D1A0, end, back, hand);
    if (positionOut != 0)
        Copy(positionOut, hand + 40, 12);
    if (directionOut != 0)
        Copy(directionOut, hand + 4, 12);
    return 1;
})

// Whether an actor in a vehicle goes on avoiding an enemy. When it hasn't been in danger for a second, it takes cover.
//   In:  r3 actor {+1220 how many could see it}; r4 the behavior's state {+36 for how many ticks it wasn't seen}
//   Out: r3 = 111 (vehicle_cover), -2 (go on) or -1 (over)
// (name from the game's own list of behaviors: "vehicle_avoid")
H3_REPLACE_INT(8252BC08, behavior_vehicle_avoid_check, {
    constexpr uint32_t kVehicleCover = behaviors::kVehicleCover;
    const uint32_t actor = ctx.r3.u32, state = ctx.r4.u32, ticks = state + 36;
    // Nobody is there who could see it
    if (Load16(Actor(ctx, actor) + 1220) == 0)
        return kNone;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 64);
    const uint32_t seen = frame.Address(0), near = frame.Address(1);
    ctx.f1.f64 = Real(kHalf);
    Call(ctx, base, sub_820C2288, actor, state, 0u, seen, near, 0u, 0u);
    // Seen, or somebody is close: begin to count again
    if (Load8(seen) != 0 || Load8(near) != 0)
    {
        Store16(ticks, 0);
        return uint32_t(-2);
    }
    // How long has nobody seen it?
    const double seconds = Single(Real(TlsSlot(ctx, kGameTime) + 8) * Single(double(Short(ticks))));
    if (seconds > Real(kOne))
        return kVehicleCover;
    Store16(ticks, Load16(ticks) + 1);
    return uint32_t(-2);
})

// Whether an actor goes on following its enemy. Until the next time that it checks, it does.
//   In:  r3 actor {+60 it is time to check, +1196 what it knows about the enemy}
//   Out: r3 = -2 (go on) or -1 (over: another behavior is chosen)
// (name from the game's own list of behaviors: "pursuit")
H3_REPLACE_INT(8253C158, behavior_pursuit_check, {
    const uint32_t actor = ctx.r3.u32, data = Actor(ctx, actor), prop = Load32(data + 1196);
    // It doesn't fight with anything
    if (prop == kNone)
        return kNone;
    const uint32_t entry = TlsElement(ctx, kProps, prop, 60), tracking = Load32(entry + 20);
    // It doesn't know well enough where the other one is
    if (Byte(entry + 28) < 3 || tracking == kNone || TlsElement(ctx, kTrackings, tracking, 256) == 0)
        return kNone;
    if (Load8(data + 60) == 0)
        return uint32_t(-2);
    // Look at the other one itself, or at the place where it was last
    if (True(Call(ctx, base, sub_820B4838, data)))
        Call(ctx, base, sub_825750E0, actor, prop);
    else
        Call(ctx, base, sub_8253BE58, actor, prop);
    // Done, until it is time again
    Store8(Actor(ctx, actor) + 60, 0);
    return kNone;
})

// Ends the first contact in a list that is like this one, or marks it to be ended later.
//   In:  r3 list {address, how many}, 68 bytes each; r4 to r8 what it must be like
//   Out: r3 is what the called function leaves, or the list
// (name unconfirmed)
H3_REPLACE_INT(82105F00, contacts_end_like, {
    constexpr uint32_t kShallEnd = 2;
    const uint32_t list = ctx.r3.u32, material = ctx.r4.u32 & 0xFFFF, shape = ctx.r6.u32;
    const int32_t part = int32_t(ctx.r5.u32), a = int32_t(ctx.r7.u32), b = int32_t(ctx.r8.u32);
    for (int32_t i = 0; i < int32_t(Load32(list + 4)); ++i)
    {
        const uint32_t contact = Load32(list) + uint32_t(i) * 68, bits = contact + 62;
        // Everything must be the same
        if (Load16(contact + 60) != material || Byte(contact + 67) != part || Load32(contact + 16) != shape ||
            Byte(contact + 65) != a || Byte(contact + 66) != b)
            continue;
        // The physics aren't working: it can go at once
        if (Load8(kTableStore + 84) == 0)
            return Call(ctx, base, sub_82106EF8, list, uint32_t(i));
        // Not while the physics are working
        if ((Load16(bits) & kShallEnd) != 0)
            continue;
        Store16(bits, Load16(bits) | kShallEnd);
        break;
    }
    return list;
})

// Chooses a pixel shader.
//   In:  r3 the shaders of a tag, or 0 = none {.., +4 how many ways, +8 {which one, there is one} for each, .., +24 the shaders}; r4
//        which way of drawing
//   Out: r3 = 1 it was found
// (name unconfirmed)
H3_REPLACE_INT(8214D4B8, device_choose_pixel_shader, {
    const uint32_t shaders = ctx.r3.u32, way = ctx.r4.u32;
    ForgetLastArea();
    // None is wanted: that always works
    if (shaders == 0)
    {
        Call(ctx, base, sub_8214D5B0, Load32(kDevice), 0u);
        return 1;
    }
    // These shaders don't know this way of drawing
    if (int32_t(way) >= int32_t(Load32(shaders + 4)))
        return 0;
    const uint32_t entry = Load32(shaders + 8) + way * 2;
    if (Load8(entry + 1) == 0)
        return 0;
    const uint32_t shader = Load32(shaders + 24) + uint32_t(Load8(entry)) * 80;
    if (shader == 0 || Load32(shader + 76) == 0)
        return 0;
    Call(ctx, base, sub_8214D5B0, Load32(kDevice), Load32(shader + 76));
    return 1;
})

// Is a ball inside of what can be seen?
//   In:  f1 radius; r3 where the address of what can be seen is: +0x2FC68 of that what kind that is; r4 the ball's position; r6 cluster; r8 where to put whether all
//        of it is inside; r9 and r10 where to put a 1
//   Out: r3 = 1 at least a part is
// (name unconfirmed)
H3_REPLACE_INT(82156B40, view_test_ball, {
    const uint32_t view = Load32(ctx.r3.u32), position = ctx.r4.u32, cluster = ctx.r6.u32, allOut = ctx.r8.u32;
    // Until something else is known: a part of it is, but not all
    Store8(ctx.r10.u32, 1);
    Store8(ctx.r9.u32, 1);
    Store8(allOut, 0);
    const uint32_t kind = Load32(view + 0x2FC68);
    constexpr uint32_t kThroughWindows = 0, kIsBall = 1;
    // The usual kind: what is seen from the camera, through the windows between the clusters
    if (kind == kThroughWindows)
        return Call(ctx, base, sub_82156C38, view, uint32_t(int32_t(int16_t(cluster))), position, cluster, allOut);
    // Everything can be seen
    if (kind != kIsBall)
        return 1;
    // What can be seen is a ball, too: how far are both middles from each other?
    ppc::FlushModeOff flushModeOff(ctx);
    const double radius = ctx.f1.f64, large = Real(view + 0x2FC60), both = Single(large + radius);
    const uint32_t middle = view + 0x2FC54;
    const double x = Single(Real(position) - Real(middle)), y = Single(Real(position + 4) - Real(middle + 4)),
                 z = Single(Real(position + 8) - Real(middle + 8));
    const double square = Single(y * y + Single(x * x + Single(z * z)));
    // Further apart than both together are large: they don't touch. (Squares are compared, that saves the root)
    if (square > Single(both * both))
        return 0;
    // All of it is inside if even its far side is
    const double reach = Single(Single(std::sqrt(square)) + radius);
    Store8(allOut, reach > large ? 0 : 1);
    return 1;
})

// Chooses which of the renderer's pictures holds the depth from now on: how far away each point is.
//   In:  r3 which one (surfaces::), 0 = none
//   Out: r3 is what the last function leaves
// (name after what it does)
H3_REPLACE_INT(82168618, depth_target_choose, {
    constexpr uint32_t kChosen = 0x828C4698, kColor = kChosen + 4, kNeedsScale = 0x828C46BC;
    constexpr uint32_t kPictures = 0x82832A88;  // 80 bytes each: {.., +96 of what the function gives: its format}
    constexpr uint32_t kSmallFormat = 0x1A220197;  // depth as a floating-point number
    const uint32_t which = ctx.r3.u32;
    const auto Picture = [&](uint32_t number) { return Call(ctx, base, sub_8214C918, kPictures + number * 80, number); };
    // Remember it for those that ask later
    Store32(kChosen, which);
    const uint32_t picture = which != 0 ? Picture(which) : 0;
    if (const uint32_t color = Load32(kColor); color != 0 && picture != 0)
    {
        // Can it be used together with the picture for the colors? The answer isn't used
        const uint32_t other = Picture(color), format = Load32(picture + 96);
        Call(ctx, base, sub_8216CDC0, 0u, 1u, 0x28280186u, Load32(other + 96), format);
    }
    // Shaders have to know that, because the numbers in such a picture are scaled differently
    Store8(kNeedsScale, picture != 0 && Load32(picture + 96) == kSmallFormat ? 1 : 0);
    const uint32_t target = Load32(Picture(which));
    return Call(ctx, base, sub_82168710, Load32(kDevice), target);
})

// Begins to draw the light that everything has, into one or two pictures.
//   In:  r3 = 1 into two; r4 = 1 what is bright goes into the second one
//   Out: r3 is what the last function leaves
// (name unconfirmed)
H3_REPLACE_INT(8217BF18, lighting_targets_begin, {
    constexpr uint32_t kFormats = 0x8273A270;  // {how the first picture keeps its numbers, how the second does}
    constexpr uint32_t kIsSplit = 0x828C46AC, kArea = 0x8281DA20;
    const bool two = True(ctx.r3.u32);
    const uint32_t split = ctx.r4.u32;
    GuestFrame frame(ctx, base, 64);
    const uint32_t curves = frame.Address(0);  // for each picture: whether the chip must bend the numbers
    // (Both pictures set this, the original does so as well)
    Store8(kIsSplit, split);
    Call(ctx, base, sub_8214C8A8, 0u, surfaces::kAccumLDR);
    Store32(curves, Load32(kFormats) == 2 && Load8(kIsSplit) == 0 ? 1 : 0);
    Store32(curves + 4, 0);
    if (two)
    {
        Store8(kIsSplit, split);
        Call(ctx, base, sub_8214C8A8, 1u, surfaces::kAccumHDR);
        Store32(curves + 4, Load32(kFormats + 4) == 2 && Load8(kIsSplit) == 0 ? 1 : 0);
    }
    else
        Call(ctx, base, sub_8214C8A8, 1u, surfaces::kNone);
    // Which parts of the numbers are written
    Call(ctx, base, sub_8216DCB0);
    Call(ctx, base, sub_82167F00, Load32(kDevice), 14u, curves, 2u);
    // Make them black, and draw to all of the picture
    ctx.f2.f64 = Real(kOne);
    ctx.f1.f64 = Real(kZero);
    Call(ctx, base, sub_82151DF0, kArea + 8);
    return Call(ctx, base, sub_82152178, kArea);
})

// Changes how fast a player is, how high the player jumps, and what pulls the player down.
//   In:  r3 player; r4 the new rules, one byte each, 0 = leave it
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82267610, player_change_movement_traits, {
    const uint32_t player = ctx.r3.u32, traits = ctx.r4.u32, data = TlsElement(ctx, kPlayers, player, 880) + 736;
    ppc::FlushModeOff flushModeOff(ctx);
    bool changed = false;
    // The first two are compared by what they mean: two numbers can mean the same
    uint32_t result = player;
    for (uint32_t i = 0; i < 2; ++i)
    {
        const GuestFunction meaning = i == 0 ? sub_820F0660 : sub_820F0748;
        Call(ctx, base, meaning, data);
        const double before = ctx.f1.f64;
        result = Call(ctx, base, meaning, traits);
        const uint32_t wanted = Load8(traits + i), most = i == 0 ? 10 : 5;
        // It would mean the same as before
        if (before == ctx.f1.f64)
            continue;
        // A number that is out of range, or 0, isn't taken. But the original still says that something has changed
        changed = true;
        if (wanted <= most && wanted != 0)
            Store8(data + i, wanted);
    }
    // The third one is what pulls the player down
    if (const uint32_t wanted = Load8(traits + 2); Load8(data + 2) != wanted)
    {
        changed = true;
        if (wanted <= 3 && wanted != 0)
            Store8(data + 2, wanted);
    }
    // Tell the other consoles
    return changed ? Call(ctx, base, sub_823A9FD8, uint32_t(int32_t(int16_t(player))), 8u) : result;
})

// Lets a character put down the weapon in one hand.
//   In:  r3 character: +602 of its data which weapon is in each hand, +608 the four weapons; r4 which hand
//   Out: r3 is what the last function leaves, or the character
// (name unconfirmed)
H3_REPLACE_INT(8237E8B0, unit_put_weapon_down, {
    const uint32_t object = ctx.r3.u32, other = (ctx.r4.u32 & 0xFF) == 0 ? 1 : 0, data = Data(ctx, object);
    const uint32_t hand = data + 602 + other;
    // This hand is empty
    if (Byte(hand) == -1)
        return object;
    const uint32_t weapon = Load32(data + 608 + uint32_t(Byte(hand)) * 4);
    if (weapon == kNone)
        return object;
    // The weapon stops what it is doing: no shot, no reloading
    Call(ctx, base, sub_8234B050, weapon, 0u);
    Call(ctx, base, sub_8234A880, weapon, 0u, 1u);
    Store16(Data(ctx, weapon) + 374, 0);
    Call(ctx, base, sub_8234EA98, weapon);
    // It goes to the character's back or belt, if it has a place there. Otherwise it just isn't seen
    if (True(Call(ctx, base, sub_823513E8, weapon, object)))
        Call(ctx, base, sub_82351508, weapon, object);
    else
        Call(ctx, base, sub_8235CDA0, weapon);
    Store8(hand, 0xFF);
    // Play the animation for that hand
    return Call(ctx, base, sub_8237E638, object, other + 24);
})

// Goes on with all objects, one tick.
//   In:  nothing
//   Out: r3 is what the last function leaves
// (name unconfirmed)
H3_REPLACE_INT(821108A8, objects_update, {
    constexpr uint32_t kObjects = 168, kState = 176;  // kState: {.., +3 objects are being updated}
    // What an object's bits (+2 of its entry) say
    constexpr uint32_t kIsNew = 8, kIsActive = 1, kIsInMap = 2, kIsDeleted = 0x10, kHasParts = 4;
    GuestFrame frame(ctx, base, 64);
    const uint32_t search = frame.Address(4);
    // While this is set, nothing may be taken out of the table
    Store8(TlsSlot(ctx, kState) + 3, 1);
    BeginTableSearch(search, TlsSlot(ctx, kObjects));
    for (uint32_t entry; (entry = Call(ctx, base, sub_82084740, search)) != 0;)
    {
        // It counts as new for one tick only
        const uint32_t before = Load8(entry + 2), bits = before & 0xD7;
        Store8(entry + 2, bits);
        // Only those that are new, active and in the map, but not deleted
        if ((before & kIsNew) == 0 || (bits & (kIsActive | kIsInMap | kIsDeleted)) != (kIsActive | kIsInMap))
            continue;
        const uint32_t object = Load32(search + 4);
        // The first step of a new object, then that of what hangs on it
        Call(ctx, base, sub_8231CF70, object);
        if ((Load8(entry + 2) & kHasParts) != 0)
            Call(ctx, base, sub_8231D560, object);
    }
    // Now all the others
    Call(ctx, base, sub_82110800);
    Call(ctx, base, sub_821109A0);
    Store8(TlsSlot(ctx, kState) + 3, 0);
    return Call(ctx, base, sub_82112918);
})

// Is a ball visible through one of the windows between the clusters?
//   In:  f1 radius; r3 all windows {how many structures, ..}; r4 cluster; r5 the ball's position; r7 where to put whether all of it is
//   Out: r3 = 1 at least a part is
// (name unconfirmed)
H3_REPLACE_INT(82156C38, windows_test_ball, {
    const uint32_t windows = ctx.r3.u32, position = ctx.r5.u32, allOut = ctx.r7.u32;
    const uint32_t cluster = windows + ctx.r4.u32 * 26 + 3380;  // for each structure: +0 how many windows, +12 the first one
    const double radius = ctx.f1.f64;
    constexpr uint32_t kNot = 0, kWhole = 2;
    uint32_t some = 0, all = 0;
    for (int32_t structure = 0; structure < Short(windows); ++structure)
    {
        const uint32_t count = cluster + uint32_t(structure) * 2;
        // It can't be seen better than that
        if (all != 0)
            continue;
        for (int32_t i = 0; i < Short(count); ++i)
        {
            // The windows of this structure through which the cluster is seen
            const uint32_t window = windows + uint32_t(Short(count + 12) + i) * 368 + 7232;
            ctx.f1.f64 = radius;
            const uint32_t seen = Call(ctx, base, sub_82156D30, window, position);
            some |= seen != kNot ? 1 : 0;
            all |= seen == kWhole ? 1 : 0;
        }
    }
    Store8(allOut, all);
    return some;
})

// Loads the letters that somebody wanted to draw but that weren't in memory (see font_letter_find). A letter whose part of the
// file isn't
// there yet stays on the list for the next time.
//   In:  nothing
//   Out: r3 is what the last function leaves
// (name unconfirmed)
H3_REPLACE_INT(821F1260, font_load_wanted_letters, {
    constexpr uint32_t kIsReady = 0x8296E7B4, kStopped = 0x8293DDF2, kKept = 244;
    // The file of fonts isn't ready
    if (Load32(kIsReady) == 0 || Load8(kStopped) != 0)
        return ctx.r3.u32;
    GuestFrame frame(ctx, base, 64);
    const uint32_t lock = frame.Address(0), search = frame.Address(20);  // lock: {its functions, whether it was taken here}
    Call(ctx, base, sub_82189960, lock);
    Call(ctx, base, sub_82101518, Load32(TlsSlot(ctx, kKept) + 12));
    const uint32_t kept = TlsSlot(ctx, kKept);
    // Count how often this was done
    Store32(kept, Load32(kept) + 1);
    BeginTableSearch(search, Load32(kept + 4));
    for (uint32_t wanted; (wanted = Call(ctx, base, sub_82084740, search)) != 0;)
        // 1 = it is still on its way, so it stays for the next time. Otherwise it is done with
        if (Call(ctx, base, sub_821F19F0, lock, uint32_t(Load16(wanted + 4)), uint32_t(Load16(wanted + 6)), 6u, 0u, 0u, 0u) != 1)
            Call(ctx, base, sub_82085528, Load32(TlsSlot(ctx, kKept) + 4), Load32(search + 4));
    Store32(lock, 0x820010B0);
    return Call(ctx, base, sub_8218EA38, lock + 4);  // give it back
})
