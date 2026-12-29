// Lines for the programmers: which shared thing or event is told to another console, and how much it matters to it.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "objects/call_helpers.h"
#include "replace.h"

#include <bit>
#include <cmath>
#include <cstdint>

H3_GAME_FUNCTION(821858B8, text_print_limited);
H3_GAME_FUNCTION(8243BAD8, match_shared_common_print_changes);
H3_GAME_FUNCTION(82446698, shared_thing_get_making_worth);
H3_GAME_FUNCTION(82446800, shared_thing_get_changing_worth);

namespace
{
    using namespace h3::native::objects::call_helpers;
    namespace objects = h3::native::objects;
    namespace ppc = h3::native::cseries::ppc;
    using h3::native::Call;
    using h3::native::GuestFrame;
    using objects::Load32;
}

// Writes a line for the programmers: what has changed in a match of the kind "sandbox", and how much it matters to a console.
//   In:  r4 entry
//        r5 console
//        r6 textSize
//        r7 text: goes here
H3_REPLACE_INT(82426F48, sandbox_shared_print_changing, {
    constexpr uint32_t kTextSandboxUpdateRelevancePeriod = 0x820473DC;
    const uint32_t entry = ctx.r4.u32, console = ctx.r5.u32, textSize = ctx.r6.u32, text = ctx.r7.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 1136);
    StoreFloat(frame.Address(52), Real(kZero));
    Store32(frame.Address(48), 0);
    // The names of what has changed
    Call(ctx, base, match_shared_common_print_changes, console, 0u, frame.Address(64));
    // How much it matters
    Call(ctx, base, shared_thing_get_changing_worth, entry, console, frame.Address(52), frame.Address(48));
    const double worth = Real(frame.Address(52));
    return Call(ctx, base, text_print_limited, text, textSize, kTextSandboxUpdateRelevancePeriod, frame.Address(64),
        h3::native::Whole{std::bit_cast<uint64_t>(double(worth))}, Load32(frame.Address(48)));
})

// Writes a line for the programmers: what has changed in a match of the kind "slayer", and how much it matters to a console.
//   In:  r4 entry
//        r5 console
//        r6 textSize
//        r7 text: goes here
H3_REPLACE_INT(82427378, slayer_shared_print_changing, {
    constexpr uint32_t kTextSlayerUpdateRelevancePeriod = 0x82047494;
    const uint32_t entry = ctx.r4.u32, console = ctx.r5.u32, textSize = ctx.r6.u32, text = ctx.r7.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 1136);
    StoreFloat(frame.Address(52), Real(kZero));
    Store32(frame.Address(48), 0);
    // The names of what has changed
    Call(ctx, base, match_shared_common_print_changes, console, 0u, frame.Address(64));
    // How much it matters
    Call(ctx, base, shared_thing_get_changing_worth, entry, console, frame.Address(52), frame.Address(48));
    const double worth = Real(frame.Address(52));
    return Call(ctx, base, text_print_limited, text, textSize, kTextSlayerUpdateRelevancePeriod, frame.Address(64),
        h3::native::Whole{std::bit_cast<uint64_t>(double(worth))}, Load32(frame.Address(48)));
})

// Writes a line for the programmers: what has changed in a match of the kind "ctf", and how much it matters to a console.
//   In:  r4 entry
//        r5 console
//        r6 textSize
//        r7 text: goes here
H3_REPLACE_INT(82427560, ctf_shared_print_changing, {
    constexpr uint32_t kTextCtfUpdateRelevancePeriod = 0x82047554;
    const uint32_t entry = ctx.r4.u32, console = ctx.r5.u32, textSize = ctx.r6.u32, text = ctx.r7.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 1136);
    StoreFloat(frame.Address(52), Real(kZero));
    Store32(frame.Address(48), 0);
    // The names of what has changed
    Call(ctx, base, match_shared_common_print_changes, console, 0u, frame.Address(64));
    // How much it matters
    Call(ctx, base, shared_thing_get_changing_worth, entry, console, frame.Address(52), frame.Address(48));
    const double worth = Real(frame.Address(52));
    return Call(ctx, base, text_print_limited, text, textSize, kTextCtfUpdateRelevancePeriod, frame.Address(64),
        h3::native::Whole{std::bit_cast<uint64_t>(double(worth))}, Load32(frame.Address(48)));
})

// Writes a line for the programmers: what has changed in a match of the kind "assault", and how much it matters to a console.
//   In:  r4 entry
//        r5 console
//        r6 textSize
//        r7 text: goes here
H3_REPLACE_INT(82427B00, assault_shared_print_changing, {
    constexpr uint32_t kTextAssaultUpdateRelevancePeriod = 0x82047688;
    const uint32_t entry = ctx.r4.u32, console = ctx.r5.u32, textSize = ctx.r6.u32, text = ctx.r7.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 1136);
    StoreFloat(frame.Address(52), Real(kZero));
    Store32(frame.Address(48), 0);
    // The names of what has changed
    Call(ctx, base, match_shared_common_print_changes, console, 0u, frame.Address(64));
    // How much it matters
    Call(ctx, base, shared_thing_get_changing_worth, entry, console, frame.Address(52), frame.Address(48));
    const double worth = Real(frame.Address(52));
    return Call(ctx, base, text_print_limited, text, textSize, kTextAssaultUpdateRelevancePeriod, frame.Address(64),
        h3::native::Whole{std::bit_cast<uint64_t>(double(worth))}, Load32(frame.Address(48)));
})

// Writes a line for the programmers: what has changed in a match of the kind "oddball", and how much it matters to a console.
//   In:  r4 entry
//        r5 console
//        r6 textSize
//        r7 text: goes here
H3_REPLACE_INT(82428210, oddball_shared_print_changing, {
    constexpr uint32_t kTextOddballUpdateRelevancePeriod = 0x820477A0;
    const uint32_t entry = ctx.r4.u32, console = ctx.r5.u32, textSize = ctx.r6.u32, text = ctx.r7.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 1136);
    StoreFloat(frame.Address(52), Real(kZero));
    Store32(frame.Address(48), 0);
    // The names of what has changed
    Call(ctx, base, match_shared_common_print_changes, console, 0u, frame.Address(64));
    // How much it matters
    Call(ctx, base, shared_thing_get_changing_worth, entry, console, frame.Address(52), frame.Address(48));
    const double worth = Real(frame.Address(52));
    return Call(ctx, base, text_print_limited, text, textSize, kTextOddballUpdateRelevancePeriod, frame.Address(64),
        h3::native::Whole{std::bit_cast<uint64_t>(double(worth))}, Load32(frame.Address(48)));
})

// Writes a line for the programmers: what has changed in a match of the kind "king", and how much it matters to a console.
//   In:  r4 entry
//        r5 console
//        r6 textSize
//        r7 text: goes here
H3_REPLACE_INT(82428868, king_shared_print_changing, {
    constexpr uint32_t kTextKingUpdateRelevancePeriod = 0x820478B4;
    const uint32_t entry = ctx.r4.u32, console = ctx.r5.u32, textSize = ctx.r6.u32, text = ctx.r7.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 1136);
    StoreFloat(frame.Address(52), Real(kZero));
    Store32(frame.Address(48), 0);
    // The names of what has changed
    Call(ctx, base, match_shared_common_print_changes, console, 0u, frame.Address(64));
    // How much it matters
    Call(ctx, base, shared_thing_get_changing_worth, entry, console, frame.Address(52), frame.Address(48));
    const double worth = Real(frame.Address(52));
    return Call(ctx, base, text_print_limited, text, textSize, kTextKingUpdateRelevancePeriod, frame.Address(64),
        h3::native::Whole{std::bit_cast<uint64_t>(double(worth))}, Load32(frame.Address(48)));
})

// Writes a line for the programmers: what has changed in a match of the kind "territories", and how much it matters to a console.
//   In:  r4 entry
//        r5 console
//        r6 textSize
//        r7 text: goes here
H3_REPLACE_INT(82428BA8, territories_shared_print_changing, {
    constexpr uint32_t kTextTerritoriesUpdateRelevancePeriod = 0x820479A4;
    const uint32_t entry = ctx.r4.u32, console = ctx.r5.u32, textSize = ctx.r6.u32, text = ctx.r7.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 1136);
    StoreFloat(frame.Address(52), Real(kZero));
    Store32(frame.Address(48), 0);
    // The names of what has changed
    Call(ctx, base, match_shared_common_print_changes, console, 0u, frame.Address(64));
    // How much it matters
    Call(ctx, base, shared_thing_get_changing_worth, entry, console, frame.Address(52), frame.Address(48));
    const double worth = Real(frame.Address(52));
    return Call(ctx, base, text_print_limited, text, textSize, kTextTerritoriesUpdateRelevancePeriod, frame.Address(64),
        h3::native::Whole{std::bit_cast<uint64_t>(double(worth))}, Load32(frame.Address(48)));
})

// Writes a line for the programmers: what has changed in a match of the kind "juggernaut", and how much it matters to a console.
//   In:  r4 entry
//        r5 console
//        r6 textSize
//        r7 text: goes here
H3_REPLACE_INT(82429050, juggernaut_shared_print_changing, {
    constexpr uint32_t kTextJuggernautUpdateRelevancePeriod = 0x82047AF4;
    const uint32_t entry = ctx.r4.u32, console = ctx.r5.u32, textSize = ctx.r6.u32, text = ctx.r7.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 1136);
    StoreFloat(frame.Address(52), Real(kZero));
    Store32(frame.Address(48), 0);
    // The names of what has changed
    Call(ctx, base, match_shared_common_print_changes, console, 0u, frame.Address(64));
    // How much it matters
    Call(ctx, base, shared_thing_get_changing_worth, entry, console, frame.Address(52), frame.Address(48));
    const double worth = Real(frame.Address(52));
    return Call(ctx, base, text_print_limited, text, textSize, kTextJuggernautUpdateRelevancePeriod, frame.Address(64),
        h3::native::Whole{std::bit_cast<uint64_t>(double(worth))}, Load32(frame.Address(48)));
})

// Writes a line for the programmers: what has changed in a match of the kind "infection", and how much it matters to a console.
//   In:  r4 entry
//        r5 console
//        r6 textSize
//        r7 text: goes here
H3_REPLACE_INT(82429428, infection_shared_print_changing, {
    constexpr uint32_t kTextInfectionUpdateRelevace53 = 0x82047C14;
    const uint32_t entry = ctx.r4.u32, console = ctx.r5.u32, textSize = ctx.r6.u32, text = ctx.r7.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 1136);
    StoreFloat(frame.Address(52), Real(kZero));
    Store32(frame.Address(48), 0);
    // The names of what has changed
    Call(ctx, base, match_shared_common_print_changes, console, 0u, frame.Address(64));
    // How much it matters
    Call(ctx, base, shared_thing_get_changing_worth, entry, console, frame.Address(52), frame.Address(48));
    const double worth = Real(frame.Address(52));
    return Call(ctx, base, text_print_limited, text, textSize, kTextInfectionUpdateRelevace53, frame.Address(64),
        h3::native::Whole{std::bit_cast<uint64_t>(double(worth))});
})

// Writes a line for the programmers: what has changed in a match of the kind "vip", and how much it matters to a console.
//   In:  r4 entry
//        r5 console
//        r6 textSize
//        r7 text: goes here
H3_REPLACE_INT(82429878, vip_shared_print_changing, {
    constexpr uint32_t kTextVipUpdateRelevancePeriod = 0x82047D6C;
    const uint32_t entry = ctx.r4.u32, console = ctx.r5.u32, textSize = ctx.r6.u32, text = ctx.r7.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 1136);
    StoreFloat(frame.Address(52), Real(kZero));
    Store32(frame.Address(48), 0);
    // The names of what has changed
    Call(ctx, base, match_shared_common_print_changes, console, 0u, frame.Address(64));
    // How much it matters
    Call(ctx, base, shared_thing_get_changing_worth, entry, console, frame.Address(52), frame.Address(48));
    const double worth = Real(frame.Address(52));
    return Call(ctx, base, text_print_limited, text, textSize, kTextVipUpdateRelevancePeriod, frame.Address(64),
        h3::native::Whole{std::bit_cast<uint64_t>(double(worth))}, Load32(frame.Address(48)));
})

// Writes a line for the programmers: how much it matters to a console that a player is made there.
//   In:  r4 entry
//        r5 console
//        r6 textSize
//        r7 text: goes here
H3_REPLACE_INT(82429D80, player_shared_print_making, {
    constexpr uint32_t kTextPlayerCreationRelevance = 0x82047E9C;
    const uint32_t entry = ctx.r4.u32, console = ctx.r5.u32, textSize = ctx.r6.u32, text = ctx.r7.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 80);
    StoreFloat(frame.Address(48), Real(kZero));
    // How much it matters
    Call(ctx, base, shared_thing_get_making_worth, entry, console, frame.Address(48));
    const double worth = Real(frame.Address(48));
    return Call(ctx, base, text_print_limited, text, textSize, kTextPlayerCreationRelevance,
        h3::native::Whole{std::bit_cast<uint64_t>(double(worth))});
})

// Writes a line for the programmers: how much a change of a player matters to a console, and how often it is told.
//   In:  r4 entry
//        r5 console
//        r6 textSize
//        r7 text: goes here
H3_REPLACE_INT(82429F90, player_shared_print_changing, {
    constexpr uint32_t kTextPlayerUpdateRelevancePeriod = 0x82047EC0;
    // Two places for the answers
    const uint32_t entry = ctx.r4.u32, console = ctx.r5.u32, textSize = ctx.r6.u32, text = ctx.r7.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 80);
    StoreFloat(frame.Address(48), Real(kZero));
    Store32(frame.Address(52), 0);
    // How much it matters
    Call(ctx, base, shared_thing_get_changing_worth, entry, console, frame.Address(48), frame.Address(52));
    const double worth = Real(frame.Address(48));
    return Call(ctx, base, text_print_limited, text, textSize, kTextPlayerUpdateRelevancePeriod,
        h3::native::Whole{std::bit_cast<uint64_t>(double(worth))}, Load32(frame.Address(52)));
})

// Writes a line for the programmers: the event "player respawn request", and how much it matters to a console.
//   In:  r3 eventKind
//        r7 textSize
//        r8 text: goes here
H3_REPLACE_INT(8242AC60, player_respawn_request_print, {
    constexpr uint32_t kTextPlayerRespawnRequestRelevance = 0x8204806C;
    const uint32_t eventKind = ctx.r3.u32, textSize = ctx.r7.u32, text = ctx.r8.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 80);
    // How much it matters
    CallMethod(ctx, base, eventKind, 28);
    const double worth = ctx.f1.f64;
    return Call(ctx, base, text_print_limited, text, textSize, kTextPlayerRespawnRequestRelevance,
        h3::native::Whole{std::bit_cast<uint64_t>(double(worth))});
})

// Writes a line for the programmers: the event "player editor request", and how much it matters to a console.
//   In:  r3 eventKind
//        r7 textSize
//        r8 text: goes here
H3_REPLACE_INT(8242AEF8, player_editor_request_print, {
    constexpr uint32_t kTextPlayerEditorRequestRelevance = 0x82048094;
    const uint32_t eventKind = ctx.r3.u32, textSize = ctx.r7.u32, text = ctx.r8.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 80);
    // How much it matters
    CallMethod(ctx, base, eventKind, 28);
    const double worth = ctx.f1.f64;
    return Call(ctx, base, text_print_limited, text, textSize, kTextPlayerEditorRequestRelevance,
        h3::native::Whole{std::bit_cast<uint64_t>(double(worth))});
})

// Writes a line for the programmers: how much it matters to a console that the points of the match is made there.
//   In:  r4 entry
//        r5 console
//        r6 textSize
//        r7 text: goes here
H3_REPLACE_INT(8242B898, points_shared_print_making, {
    constexpr uint32_t kTextStatborgCreationRelevance = 0x820481E8;
    const uint32_t entry = ctx.r4.u32, console = ctx.r5.u32, textSize = ctx.r6.u32, text = ctx.r7.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 80);
    StoreFloat(frame.Address(48), Real(kZero));
    // How much it matters
    Call(ctx, base, shared_thing_get_making_worth, entry, console, frame.Address(48));
    const double worth = Real(frame.Address(48));
    return Call(ctx, base, text_print_limited, text, textSize, kTextStatborgCreationRelevance,
        h3::native::Whole{std::bit_cast<uint64_t>(double(worth))});
})

// Writes a line for the programmers: how much a change of the points of the match matters to a console, and how often it is told.
//   In:  r4 entry
//        r5 console
//        r6 textSize
//        r7 text: goes here
H3_REPLACE_INT(8242B990, points_shared_print_changing, {
    constexpr uint32_t kTextStatborgUpdateRelevancePeriod = 0x8204820C;
    // Two places for the answers
    const uint32_t entry = ctx.r4.u32, console = ctx.r5.u32, textSize = ctx.r6.u32, text = ctx.r7.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 80);
    StoreFloat(frame.Address(48), Real(kZero));
    Store32(frame.Address(52), 0);
    // How much it matters
    Call(ctx, base, shared_thing_get_changing_worth, entry, console, frame.Address(48), frame.Address(52));
    const double worth = Real(frame.Address(48));
    return Call(ctx, base, text_print_limited, text, textSize, kTextStatborgUpdateRelevancePeriod,
        h3::native::Whole{std::bit_cast<uint64_t>(double(worth))},
        Load32(frame.Address(52)));
})

// Writes a line for the programmers: the event "damage aftermath", and how much it matters to a console.
//   In:  r3 eventKind
//        r7 textSize
//        r8 text: goes here
H3_REPLACE_INT(8242BF98, damage_aftermath_print, {
    constexpr uint32_t kTextDamageAftermathRelevance = 0x82048338;
    const uint32_t eventKind = ctx.r3.u32, textSize = ctx.r7.u32, text = ctx.r8.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 80);
    // How much it matters
    CallMethod(ctx, base, eventKind, 28);
    const double worth = ctx.f1.f64;
    return Call(ctx, base, text_print_limited, text, textSize, kTextDamageAftermathRelevance,
        h3::native::Whole{std::bit_cast<uint64_t>(double(worth))});
})

// Writes a line for the programmers: the event "damage section response", and how much it matters to a console.
//   In:  r3 eventKind
//        r7 textSize
//        r8 text: goes here
H3_REPLACE_INT(8242C908, damage_section_response_print, {
    constexpr uint32_t kTextDamageSectionResponseRelevance = 0x82048374;
    const uint32_t eventKind = ctx.r3.u32, textSize = ctx.r7.u32, text = ctx.r8.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 80);
    // How much it matters
    CallMethod(ctx, base, eventKind, 28);
    const double worth = ctx.f1.f64;
    return Call(ctx, base, text_print_limited, text, textSize, kTextDamageSectionResponseRelevance,
        h3::native::Whole{std::bit_cast<uint64_t>(double(worth))});
})

// Writes a line for the programmers: how much it matters to a console that panes of glass is made there.
//   In:  r4 entry
//        r5 console
//        r6 textSize
//        r7 text: goes here
H3_REPLACE_INT(8242CE08, glass_shared_print_making, {
    constexpr uint32_t kTextBreakableSurfaceGroupCreationRelevance = 0x820483D0;
    const uint32_t entry = ctx.r4.u32, console = ctx.r5.u32, textSize = ctx.r6.u32, text = ctx.r7.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 80);
    StoreFloat(frame.Address(48), Real(kZero));
    // How much it matters
    Call(ctx, base, shared_thing_get_making_worth, entry, console, frame.Address(48));
    const double worth = Real(frame.Address(48));
    return Call(ctx, base, text_print_limited, text, textSize, kTextBreakableSurfaceGroupCreationRelevance,
        h3::native::Whole{std::bit_cast<uint64_t>(double(worth))});
})

// Writes a line for the programmers: how much a change of panes of glass matters to a console, and how often it is told.
//   In:  r4 entry
//        r5 console
//        r6 textSize
//        r7 text: goes here
H3_REPLACE_INT(8242CE78, glass_shared_print_changing, {
    constexpr uint32_t kTextBreakableSurfaceGroupUpdateRelevance = 0x82048404;
    // Two places for the answers
    const uint32_t entry = ctx.r4.u32, console = ctx.r5.u32, textSize = ctx.r6.u32, text = ctx.r7.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 80);
    StoreFloat(frame.Address(48), Real(kZero));
    Store32(frame.Address(52), 0);
    // How much it matters
    Call(ctx, base, shared_thing_get_changing_worth, entry, console, frame.Address(48), frame.Address(52));
    const double worth = Real(frame.Address(48));
    return Call(ctx, base, text_print_limited, text, textSize, kTextBreakableSurfaceGroupUpdateRelevance,
        h3::native::Whole{std::bit_cast<uint64_t>(double(worth))},
        Load32(frame.Address(52)));
})

// Writes a line for the programmers: how much it matters to a console that the changed map is made there.
//   In:  r4 entry
//        r5 console
//        r6 textSize
//        r7 text: goes here
H3_REPLACE_INT(8242D388, forge_map_shared_print_making, {
    constexpr uint32_t kTextMapVariantCreationRelevance = 0x82048580;
    const uint32_t entry = ctx.r4.u32, console = ctx.r5.u32, textSize = ctx.r6.u32, text = ctx.r7.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 80);
    StoreFloat(frame.Address(48), Real(kZero));
    // How much it matters
    Call(ctx, base, shared_thing_get_making_worth, entry, console, frame.Address(48));
    const double worth = Real(frame.Address(48));
    return Call(ctx, base, text_print_limited, text, textSize, kTextMapVariantCreationRelevance,
        h3::native::Whole{std::bit_cast<uint64_t>(double(worth))});
})

// Writes a line for the programmers: how much a change of the changed map matters to a console, and how often it is told.
//   In:  r4 entry
//        r5 console
//        r6 textSize
//        r7 text: goes here
H3_REPLACE_INT(8242D4A8, forge_map_shared_print_changing, {
    constexpr uint32_t kTextMapVariantUpdateRelevancePeriod = 0x820485A8;
    // Two places for the answers
    const uint32_t entry = ctx.r4.u32, console = ctx.r5.u32, textSize = ctx.r6.u32, text = ctx.r7.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 80);
    StoreFloat(frame.Address(48), Real(kZero));
    Store32(frame.Address(52), 0);
    // How much it matters
    Call(ctx, base, shared_thing_get_changing_worth, entry, console, frame.Address(48), frame.Address(52));
    const double worth = Real(frame.Address(48));
    return Call(ctx, base, text_print_limited, text, textSize, kTextMapVariantUpdateRelevancePeriod,
        h3::native::Whole{std::bit_cast<uint64_t>(double(worth))},
        Load32(frame.Address(52)));
})

// Writes a line for the programmers: how much it matters to a console that a character or vehicle with a driver is made there.
//   In:  r4 entry
//        r5 console
//        r6 textSize
//        r7 text: goes here
H3_REPLACE_INT(8242FC70, unit_shared_print_making, {
    constexpr uint32_t kTextUnitCreationRelevance = 0x820487E0;
    const uint32_t entry = ctx.r4.u32, console = ctx.r5.u32, textSize = ctx.r6.u32, text = ctx.r7.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 80);
    StoreFloat(frame.Address(48), Real(kZero));
    // How much it matters
    Call(ctx, base, shared_thing_get_making_worth, entry, console, frame.Address(48));
    const double worth = Real(frame.Address(48));
    return Call(ctx, base, text_print_limited, text, textSize, kTextUnitCreationRelevance,
        h3::native::Whole{std::bit_cast<uint64_t>(double(worth))});
})

// Writes a line for the programmers: the event "unit enter vehicle", and how much it matters to a console.
//   In:  r3 eventKind
//        r7 textSize
//        r8 text: goes here
H3_REPLACE_INT(824311C8, unit_enter_vehicle_print, {
    constexpr uint32_t kTextUnitEnterVehicleRelevance = 0x82048930;
    const uint32_t eventKind = ctx.r3.u32, textSize = ctx.r7.u32, text = ctx.r8.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 80);
    // How much it matters
    CallMethod(ctx, base, eventKind, 28);
    const double worth = ctx.f1.f64;
    return Call(ctx, base, text_print_limited, text, textSize, kTextUnitEnterVehicleRelevance,
        h3::native::Whole{std::bit_cast<uint64_t>(double(worth))});
})

// Writes a line for the programmers: the event "unit exit vehicle", and how much it matters to a console.
//   In:  r3 eventKind
//        r7 textSize
//        r8 text: goes here
H3_REPLACE_INT(824313D0, unit_exit_vehicle_print, {
    constexpr uint32_t kTextUnitExitVehicleRelevance = 0x82048954;
    const uint32_t eventKind = ctx.r3.u32, textSize = ctx.r7.u32, text = ctx.r8.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 80);
    // How much it matters
    CallMethod(ctx, base, eventKind, 28);
    const double worth = ctx.f1.f64;
    return Call(ctx, base, text_print_limited, text, textSize, kTextUnitExitVehicleRelevance,
        h3::native::Whole{std::bit_cast<uint64_t>(double(worth))});
})

// Writes a line for the programmers: the event "unit board vehicle", and how much it matters to a console.
//   In:  r3 eventKind
//        r7 textSize
//        r8 text: goes here
H3_REPLACE_INT(82431590, unit_board_vehicle_print, {
    constexpr uint32_t kTextUnitBoardVehicleRelevance = 0x82048978;
    const uint32_t eventKind = ctx.r3.u32, textSize = ctx.r7.u32, text = ctx.r8.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 80);
    // How much it matters
    CallMethod(ctx, base, eventKind, 28);
    const double worth = ctx.f1.f64;
    return Call(ctx, base, text_print_limited, text, textSize, kTextUnitBoardVehicleRelevance,
        h3::native::Whole{std::bit_cast<uint64_t>(double(worth))});
})

// Writes a line for the programmers: the event "unit-throw-initiate", and how much it matters to a console.
//   In:  r3 eventKind
//        r7 textSize
//        r8 text: goes here
H3_REPLACE_INT(82431868, unit_throw_initiate_print, {
    constexpr uint32_t kTextUnitThrowInitiateRelevance = 0x8204899C;
    const uint32_t eventKind = ctx.r3.u32, textSize = ctx.r7.u32, text = ctx.r8.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 80);
    // How much it matters
    CallMethod(ctx, base, eventKind, 28);
    const double worth = ctx.f1.f64;
    return Call(ctx, base, text_print_limited, text, textSize, kTextUnitThrowInitiateRelevance,
        h3::native::Whole{std::bit_cast<uint64_t>(double(worth))});
})

// Writes a line for the programmers: the event "unit-throw-release", and how much it matters to a console.
//   In:  r3 eventKind
//        r7 textSize
//        r8 text: goes here
H3_REPLACE_INT(82431C48, unit_throw_release_print, {
    constexpr uint32_t kTextUnitThrowReleaseRelevance = 0x820489E0;
    const uint32_t eventKind = ctx.r3.u32, textSize = ctx.r7.u32, text = ctx.r8.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 80);
    // How much it matters
    CallMethod(ctx, base, eventKind, 28);
    const double worth = ctx.f1.f64;
    return Call(ctx, base, text_print_limited, text, textSize, kTextUnitThrowReleaseRelevance,
        h3::native::Whole{std::bit_cast<uint64_t>(double(worth))});
})

// Writes a line for the programmers: the event "unit-melee-damage", and how much it matters to a console.
//   In:  r3 eventKind
//        r7 textSize
//        r8 text: goes here
H3_REPLACE_INT(824322D8, unit_melee_damage_print, {
    constexpr uint32_t kTextUnitMeleeDamageRelevance = 0x82048A04;
    const uint32_t eventKind = ctx.r3.u32, textSize = ctx.r7.u32, text = ctx.r8.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 80);
    // How much it matters
    CallMethod(ctx, base, eventKind, 28);
    const double worth = ctx.f1.f64;
    return Call(ctx, base, text_print_limited, text, textSize, kTextUnitMeleeDamageRelevance,
        h3::native::Whole{std::bit_cast<uint64_t>(double(worth))});
})

// Writes a line for the programmers: the event "unit-melee-initiate", and how much it matters to a console.
//   In:  r3 eventKind
//        r7 textSize
//        r8 text: goes here
H3_REPLACE_INT(82432B28, unit_melee_initiate_print, {
    constexpr uint32_t kTextUnitMeleeInitiateRelevance = 0x82048A48;
    const uint32_t eventKind = ctx.r3.u32, textSize = ctx.r7.u32, text = ctx.r8.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 80);
    // How much it matters
    CallMethod(ctx, base, eventKind, 28);
    const double worth = ctx.f1.f64;
    return Call(ctx, base, text_print_limited, text, textSize, kTextUnitMeleeInitiateRelevance,
        h3::native::Whole{std::bit_cast<uint64_t>(double(worth))});
})

// Writes a line for the programmers: the event "unit-melee-clang", and how much it matters to a console.
//   In:  r3 eventKind
//        r7 textSize
//        r8 text: goes here
H3_REPLACE_INT(82432F40, unit_melee_clang_print, {
    constexpr uint32_t kTextUnitMeleeClangRelevance = 0x82048A70;
    const uint32_t eventKind = ctx.r3.u32, textSize = ctx.r7.u32, text = ctx.r8.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 80);
    // How much it matters
    CallMethod(ctx, base, eventKind, 28);
    const double worth = ctx.f1.f64;
    return Call(ctx, base, text_print_limited, text, textSize, kTextUnitMeleeClangRelevance,
        h3::native::Whole{std::bit_cast<uint64_t>(double(worth))});
})

// Writes a line for the programmers: the event "vehicle-flip", and how much it matters to a console.
//   In:  r3 eventKind
//        r7 textSize
//        r8 text: goes here
H3_REPLACE_INT(82433120, vehicle_flip_print, {
    constexpr uint32_t kTextVehicleFlipRelevance = 0x82048AA8;
    const uint32_t eventKind = ctx.r3.u32, textSize = ctx.r7.u32, text = ctx.r8.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 80);
    // How much it matters
    CallMethod(ctx, base, eventKind, 28);
    const double worth = ctx.f1.f64;
    return Call(ctx, base, text_print_limited, text, textSize, kTextVehicleFlipRelevance,
        h3::native::Whole{std::bit_cast<uint64_t>(double(worth))});
})

// Writes a line for the programmers: the event "vehicle-trick", and how much it matters to a console.
//   In:  r3 eventKind
//        r7 textSize
//        r8 text: goes here
H3_REPLACE_INT(824332A8, vehicle_trick_print, {
    constexpr uint32_t kTextVehicleTrickRelevance = 0x82048AC8;
    const uint32_t eventKind = ctx.r3.u32, textSize = ctx.r7.u32, text = ctx.r8.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 80);
    // How much it matters
    CallMethod(ctx, base, eventKind, 28);
    const double worth = ctx.f1.f64;
    return Call(ctx, base, text_print_limited, text, textSize, kTextVehicleTrickRelevance,
        h3::native::Whole{std::bit_cast<uint64_t>(double(worth))});
})

// Writes a line for the programmers: the event "unit-pickup", and how much it matters to a console.
//   In:  r3 eventKind
//        r7 textSize
//        r8 text: goes here
H3_REPLACE_INT(82433420, unit_pickup_print, {
    constexpr uint32_t kTextUnitPickupRelevance = 0x82048AE8;
    const uint32_t eventKind = ctx.r3.u32, textSize = ctx.r7.u32, text = ctx.r8.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 80);
    // How much it matters
    CallMethod(ctx, base, eventKind, 28);
    const double worth = ctx.f1.f64;
    return Call(ctx, base, text_print_limited, text, textSize, kTextUnitPickupRelevance,
        h3::native::Whole{std::bit_cast<uint64_t>(double(worth))});
})

// Writes a line for the programmers: the event "unit-equipment-use", and how much it matters to a console.
//   In:  r3 eventKind
//        r7 textSize
//        r8 text: goes here
H3_REPLACE_INT(82433880, unit_equipment_use_print, {
    constexpr uint32_t kTextUnitEquipmentUseRelevance = 0x82048B28;
    const uint32_t eventKind = ctx.r3.u32, textSize = ctx.r7.u32, text = ctx.r8.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 80);
    // How much it matters
    CallMethod(ctx, base, eventKind, 28);
    const double worth = ctx.f1.f64;
    return Call(ctx, base, text_print_limited, text, textSize, kTextUnitEquipmentUseRelevance,
        h3::native::Whole{std::bit_cast<uint64_t>(double(worth))});
})

// Writes a line for the programmers: the event "unit-equipment-pickup", and how much it matters to a console.
//   In:  r3 eventKind
//        r7 textSize
//        r8 text: goes here
H3_REPLACE_INT(82433A08, unit_equipment_pickup_print, {
    constexpr uint32_t kTextUnitEquipmentPickupRelevance = 0x82048B50;
    const uint32_t eventKind = ctx.r3.u32, textSize = ctx.r7.u32, text = ctx.r8.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 80);
    // How much it matters
    CallMethod(ctx, base, eventKind, 28);
    const double worth = ctx.f1.f64;
    return Call(ctx, base, text_print_limited, text, textSize, kTextUnitEquipmentPickupRelevance,
        h3::native::Whole{std::bit_cast<uint64_t>(double(worth))});
})

// Writes a line for the programmers: how much it matters to a console that an item is made there.
//   In:  r4 entry
//        r5 console
//        r6 textSize
//        r7 text: goes here
H3_REPLACE_INT(82433FC8, item_shared_print_making, {
    constexpr uint32_t kTextItemCreationRelevance = 0x82048EE4;
    const uint32_t entry = ctx.r4.u32, console = ctx.r5.u32, textSize = ctx.r6.u32, text = ctx.r7.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 80);
    StoreFloat(frame.Address(48), Real(kZero));
    // How much it matters
    Call(ctx, base, shared_thing_get_making_worth, entry, console, frame.Address(48));
    const double worth = Real(frame.Address(48));
    return Call(ctx, base, text_print_limited, text, textSize, kTextItemCreationRelevance,
        h3::native::Whole{std::bit_cast<uint64_t>(double(worth))});
})

// Writes a line for the programmers: how much it matters to a console that any other object is made there.
//   In:  r4 entry
//        r5 console
//        r6 textSize
//        r7 text: goes here
H3_REPLACE_INT(82434A78, generic_shared_print_making, {
    constexpr uint32_t kTextGenericCreationRelevance = 0x82049004;
    const uint32_t entry = ctx.r4.u32, console = ctx.r5.u32, textSize = ctx.r6.u32, text = ctx.r7.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 80);
    StoreFloat(frame.Address(48), Real(kZero));
    // How much it matters
    Call(ctx, base, shared_thing_get_making_worth, entry, console, frame.Address(48));
    const double worth = Real(frame.Address(48));
    return Call(ctx, base, text_print_limited, text, textSize, kTextGenericCreationRelevance,
        h3::native::Whole{std::bit_cast<uint64_t>(double(worth))});
})

// Writes a line for the programmers: how much it matters to a console that a vehicle is made there.
//   In:  r4 entry
//        r5 console
//        r6 textSize
//        r7 text: goes here
H3_REPLACE_INT(824356C8, vehicle_shared_print_making, {
    constexpr uint32_t kTextVehicleCreationRelevance = 0x82049198;
    const uint32_t entry = ctx.r4.u32, console = ctx.r5.u32, textSize = ctx.r6.u32, text = ctx.r7.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 80);
    StoreFloat(frame.Address(48), Real(kZero));
    // How much it matters
    Call(ctx, base, shared_thing_get_making_worth, entry, console, frame.Address(48));
    const double worth = Real(frame.Address(48));
    return Call(ctx, base, text_print_limited, text, textSize, kTextVehicleCreationRelevance,
        h3::native::Whole{std::bit_cast<uint64_t>(double(worth))});
})

// Writes a line for the programmers: how much it matters to a console that a projectile is made there.
//   In:  r4 entry
//        r5 console
//        r6 textSize
//        r7 text: goes here
H3_REPLACE_INT(82436258, projectile_shared_print_making, {
    constexpr uint32_t kTextProjectileCreationRelevance = 0x82049314;
    const uint32_t entry = ctx.r4.u32, console = ctx.r5.u32, textSize = ctx.r6.u32, text = ctx.r7.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 80);
    StoreFloat(frame.Address(48), Real(kZero));
    // How much it matters
    Call(ctx, base, shared_thing_get_making_worth, entry, console, frame.Address(48));
    const double worth = Real(frame.Address(48));
    return Call(ctx, base, text_print_limited, text, textSize, kTextProjectileCreationRelevance,
        h3::native::Whole{std::bit_cast<uint64_t>(double(worth))});
})

// Writes a line for the programmers: the event "projectile attached", and how much it matters to a console.
//   In:  r3 eventKind
//        r7 textSize
//        r8 text: goes here
H3_REPLACE_INT(82436818, projectile_attached_print, {
    constexpr uint32_t kTextProjectileAttachedRelevance = 0x8204933C;
    const uint32_t eventKind = ctx.r3.u32, textSize = ctx.r7.u32, text = ctx.r8.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 80);
    // How much it matters
    CallMethod(ctx, base, eventKind, 28);
    const double worth = ctx.f1.f64;
    return Call(ctx, base, text_print_limited, text, textSize, kTextProjectileAttachedRelevance,
        h3::native::Whole{std::bit_cast<uint64_t>(double(worth))});
})

// Writes a line for the programmers: the event "projectile effect", and how much it matters to a console.
//   In:  r3 eventKind
//        r7 textSize
//        r8 text: goes here
H3_REPLACE_INT(82436C10, projectile_effect_print, {
    constexpr uint32_t kTextProjectileEffectRelevance = 0x82049364;
    const uint32_t eventKind = ctx.r3.u32, textSize = ctx.r7.u32, text = ctx.r8.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 80);
    // How much it matters
    CallMethod(ctx, base, eventKind, 28);
    const double worth = ctx.f1.f64;
    return Call(ctx, base, text_print_limited, text, textSize, kTextProjectileEffectRelevance,
        h3::native::Whole{std::bit_cast<uint64_t>(double(worth))});
})

// Writes a line for the programmers: the event "projectile impact effect", and how much it matters to a console.
//   In:  r3 eventKind
//        r7 textSize
//        r8 text: goes here
H3_REPLACE_INT(824370C8, projectile_impact_effect_print, {
    constexpr uint32_t kTextProjectileImpactEffectRelevance = 0x820493A4;
    const uint32_t eventKind = ctx.r3.u32, textSize = ctx.r7.u32, text = ctx.r8.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 80);
    // How much it matters
    CallMethod(ctx, base, eventKind, 28);
    const double worth = ctx.f1.f64;
    return Call(ctx, base, text_print_limited, text, textSize, kTextProjectileImpactEffectRelevance,
        h3::native::Whole{std::bit_cast<uint64_t>(double(worth))});
})

// Writes a line for the programmers: the event "projectile object impact effect", and how much it matters to a console.
//   In:  r3 eventKind
//        r7 textSize
//        r8 text: goes here
H3_REPLACE_INT(82437460, projectile_object_impact_effect_print, {
    constexpr uint32_t kTextProjectileObjectImpactEffectRelevance = 0x820493D0;
    const uint32_t eventKind = ctx.r3.u32, textSize = ctx.r7.u32, text = ctx.r8.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 80);
    // How much it matters
    CallMethod(ctx, base, eventKind, 28);
    const double worth = ctx.f1.f64;
    return Call(ctx, base, text_print_limited, text, textSize, kTextProjectileObjectImpactEffectRelevance,
        h3::native::Whole{std::bit_cast<uint64_t>(double(worth))});
})

// Writes a line for the programmers: how much it matters to a console that a weapon is made there.
//   In:  r4 entry
//        r5 console
//        r6 textSize
//        r7 text: goes here
H3_REPLACE_INT(824381B0, weapon_shared_print_making, {
    constexpr uint32_t kTextWeaponCreationRelevance = 0x82049604;
    const uint32_t entry = ctx.r4.u32, console = ctx.r5.u32, textSize = ctx.r6.u32, text = ctx.r7.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 80);
    StoreFloat(frame.Address(48), Real(kZero));
    // How much it matters
    Call(ctx, base, shared_thing_get_making_worth, entry, console, frame.Address(48));
    const double worth = Real(frame.Address(48));
    return Call(ctx, base, text_print_limited, text, textSize, kTextWeaponCreationRelevance,
        h3::native::Whole{std::bit_cast<uint64_t>(double(worth))});
})

// Writes a line for the programmers: the event "weapon fire", and how much it matters to a console.
//   In:  r3 eventKind
//        r7 textSize
//        r8 text: goes here
H3_REPLACE_INT(824387E0, weapon_fire_print, {
    constexpr uint32_t kTextWeaponFireRelevance = 0x82049680;
    const uint32_t eventKind = ctx.r3.u32, textSize = ctx.r7.u32, text = ctx.r8.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 80);
    // How much it matters
    CallMethod(ctx, base, eventKind, 28);
    const double worth = ctx.f1.f64;
    return Call(ctx, base, text_print_limited, text, textSize, kTextWeaponFireRelevance,
        h3::native::Whole{std::bit_cast<uint64_t>(double(worth))});
})

// Writes a line for the programmers: the event "weapon-reload", and how much it matters to a console.
//   In:  r3 eventKind
//        r7 textSize
//        r8 text: goes here
H3_REPLACE_INT(82439388, weapon_reload_print, {
    constexpr uint32_t kTextWeaponReloadRelevance = 0x820496B4;
    const uint32_t eventKind = ctx.r3.u32, textSize = ctx.r7.u32, text = ctx.r8.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 80);
    // How much it matters
    CallMethod(ctx, base, eventKind, 28);
    const double worth = ctx.f1.f64;
    return Call(ctx, base, text_print_limited, text, textSize, kTextWeaponReloadRelevance,
        h3::native::Whole{std::bit_cast<uint64_t>(double(worth))});
})

// Writes a line for the programmers: the event "weapon-drop", and how much it matters to a console.
//   In:  r3 eventKind
//        r7 textSize
//        r8 text: goes here
H3_REPLACE_INT(824397A0, weapon_drop_print, {
    constexpr uint32_t kTextWeaponDropRelevance = 0x820496D4;
    const uint32_t eventKind = ctx.r3.u32, textSize = ctx.r7.u32, text = ctx.r8.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 80);
    // How much it matters
    CallMethod(ctx, base, eventKind, 28);
    const double worth = ctx.f1.f64;
    return Call(ctx, base, text_print_limited, text, textSize, kTextWeaponDropRelevance,
        h3::native::Whole{std::bit_cast<uint64_t>(double(worth))});
})

// Writes a line for the programmers: the event "weapon-put-away", and how much it matters to a console.
//   In:  r3 eventKind
//        r7 textSize
//        r8 text: goes here
H3_REPLACE_INT(824399B0, weapon_put_away_print, {
    constexpr uint32_t kTextWeaponPutAwayRelevance = 0x820496F4;
    const uint32_t eventKind = ctx.r3.u32, textSize = ctx.r7.u32, text = ctx.r8.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 80);
    // How much it matters
    CallMethod(ctx, base, eventKind, 28);
    const double worth = ctx.f1.f64;
    return Call(ctx, base, text_print_limited, text, textSize, kTextWeaponPutAwayRelevance,
        h3::native::Whole{std::bit_cast<uint64_t>(double(worth))});
})

// Writes a line for the programmers: the event "weapon-pickup", and how much it matters to a console.
//   In:  r3 eventKind
//        r7 textSize
//        r8 text: goes here
H3_REPLACE_INT(82439B58, weapon_pickup_print, {
    constexpr uint32_t kTextWeaponPickupRelevance = 0x82049718;
    const uint32_t eventKind = ctx.r3.u32, textSize = ctx.r7.u32, text = ctx.r8.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 80);
    // How much it matters
    CallMethod(ctx, base, eventKind, 28);
    const double worth = ctx.f1.f64;
    return Call(ctx, base, text_print_limited, text, textSize, kTextWeaponPickupRelevance,
        h3::native::Whole{std::bit_cast<uint64_t>(double(worth))});
})

// Writes a line for the programmers: the event "weapon-effect", and how much it matters to a console.
//   In:  r3 eventKind
//        r7 textSize
//        r8 text: goes here
H3_REPLACE_INT(8243A0B8, weapon_effect_print, {
    constexpr uint32_t kTextWeaponEffectRelevance = 0x82049738;
    const uint32_t eventKind = ctx.r3.u32, textSize = ctx.r7.u32, text = ctx.r8.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 80);
    // How much it matters
    CallMethod(ctx, base, eventKind, 28);
    const double worth = ctx.f1.f64;
    return Call(ctx, base, text_print_limited, text, textSize, kTextWeaponEffectRelevance,
        h3::native::Whole{std::bit_cast<uint64_t>(double(worth))});
})

// Writes a line for the programmers: how much it matters to a console that a machine of the level is made there.
//   In:  r4 entry
//        r5 console
//        r6 textSize
//        r7 text: goes here
H3_REPLACE_INT(8243ACD0, device_shared_print_making, {
    constexpr uint32_t kTextDeviceCreationRelevance = 0x82049984;
    const uint32_t entry = ctx.r4.u32, console = ctx.r5.u32, textSize = ctx.r6.u32, text = ctx.r7.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 80);
    StoreFloat(frame.Address(48), Real(kZero));
    // How much it matters
    Call(ctx, base, shared_thing_get_making_worth, entry, console, frame.Address(48));
    const double worth = Real(frame.Address(48));
    return Call(ctx, base, text_print_limited, text, textSize, kTextDeviceCreationRelevance,
        h3::native::Whole{std::bit_cast<uint64_t>(double(worth))});
})

// Writes a line for the programmers: the event "device-touch", and how much it matters to a console.
//   In:  r3 eventKind
//        r7 textSize
//        r8 text: goes here
H3_REPLACE_INT(8243B3E8, device_touch_print, {
    constexpr uint32_t kTextDeviceTouchRelevance = 0x820499F4;
    const uint32_t eventKind = ctx.r3.u32, textSize = ctx.r7.u32, text = ctx.r8.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 80);
    // How much it matters
    CallMethod(ctx, base, eventKind, 28);
    const double worth = ctx.f1.f64;
    return Call(ctx, base, text_print_limited, text, textSize, kTextDeviceTouchRelevance,
        h3::native::Whole{std::bit_cast<uint64_t>(double(worth))});
})

// Writes a line for the programmers: how much it matters to a console that the match is made there.
//   In:  r4 entry
//        r5 console
//        r6 textSize
//        r7 text: goes here
H3_REPLACE_INT(8243B8D0, match_shared_print_making, {
    constexpr uint32_t kTextGameEngineGlobalCreationRelevance = 0x82049B10;
    const uint32_t entry = ctx.r4.u32, console = ctx.r5.u32, textSize = ctx.r6.u32, text = ctx.r7.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 80);
    StoreFloat(frame.Address(48), Real(kZero));
    // How much it matters
    Call(ctx, base, shared_thing_get_making_worth, entry, console, frame.Address(48));
    const double worth = Real(frame.Address(48));
    return Call(ctx, base, text_print_limited, text, textSize, kTextGameEngineGlobalCreationRelevance,
        h3::native::Whole{std::bit_cast<uint64_t>(double(worth))});
})
