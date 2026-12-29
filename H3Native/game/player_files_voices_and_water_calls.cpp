// Files about the players and the console that the game loads from its servers, requests to such servers, who hears whom, and drawing water
// and materials.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "game/game_state_layout.h"
#include "hooks/random_seed.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/variables_drawing.h"
#include "types/variables_levels.h"
#include "types/variables_menus.h"
#include "types/variables_network.h"
#include "types/variables_players.h"
#include "types/variables_program.h"
#include "types/menu_names.h"

#include <algorithm>
#include <cmath>
#include <cstdint>

namespace alerts = h3::native::alerts;  // the game's own names of messages that are shown for a while

H3_GAME_FUNCTION(82080608, system_milliseconds);
H3_GAME_FUNCTION(820807A0, game_is_playback);
H3_GAME_FUNCTION(82082070, csstrncpy);
H3_GAME_FUNCTION(82082308, text_print_256);
H3_GAME_FUNCTION(820846A8, lock_take);
H3_GAME_FUNCTION(820847D0, lock_release);
H3_GAME_FUNCTION(8208AF98, local_user_is_online);
H3_GAME_FUNCTION(8208F7E8, wanted_file_step);
H3_GAME_FUNCTION(8208FCD0, string_begins_with);
H3_GAME_FUNCTION(8208FD80, string_copy_part);
H3_GAME_FUNCTION(820932E8, wanted_file_get_state);
H3_GAME_FUNCTION(82093358, level_of_eight_to_five);
H3_GAME_FUNCTION(820933D8, wanted_file_set);
H3_GAME_FUNCTION(82094860, storage_format_path);
H3_GAME_FUNCTION(82094A58, text_print_more_256);
H3_GAME_FUNCTION(82095390, player_get_group);
H3_GAME_FUNCTION(82095DB8, time_get_seconds);
H3_GAME_FUNCTION(8209B308, vector3d_normalize);
H3_GAME_FUNCTION(821310E0, network_players_are_known);
H3_GAME_FUNCTION(8214CE18, device_set_color_write_mask_0);
H3_GAME_FUNCTION(8214CEC0, vertex_buffer_use);
H3_GAME_FUNCTION(8214D5B0, device_set_pixel_shader);
H3_GAME_FUNCTION(8214D770, device_wait_and_set_texture);
H3_GAME_FUNCTION(8214DAB8, device_end_writing_memory);
H3_GAME_FUNCTION(8214E7F0, vertex_shader_set_rows);
H3_GAME_FUNCTION(8214E9B8, draw_shapes);
H3_GAME_FUNCTION(8214EA28, device_change_block);
H3_GAME_FUNCTION(8215EB80, geometry_get_vertex_buffer);
H3_GAME_FUNCTION(8215EC70, geometry_get_index_buffer);
H3_GAME_FUNCTION(821677A0, bitmap_get_image_texture);
H3_GAME_FUNCTION(82167948, device_choose_texture);
H3_GAME_FUNCTION(82167BE0, device_set_texture_clamp);
H3_GAME_FUNCTION(82167CC8, texture_set_edge_mode);
H3_GAME_FUNCTION(82167F00, device_set_bool_constants);
H3_GAME_FUNCTION(82168258, rasterizer_set_depth_mode);
H3_GAME_FUNCTION(82168B98, device_set_blend_enable);
H3_GAME_FUNCTION(82168C18, device_set_blend_operation);
H3_GAME_FUNCTION(82168C98, device_set_source_blend);
H3_GAME_FUNCTION(82168D18, device_set_destination_blend);
H3_GAME_FUNCTION(8216CA48, shader_set_atmosphere);
H3_GAME_FUNCTION(8216D438, device_choose_own_shader);
H3_GAME_FUNCTION(8216FF90, device_choose_bitmap);
H3_GAME_FUNCTION(821722F0, material_set_game_values);
H3_GAME_FUNCTION(82173228, device_set_bitmap);
H3_GAME_FUNCTION(821732D8, device_set_texture_from);
H3_GAME_FUNCTION(82173558, texture_set_known_picture);
H3_GAME_FUNCTION(82174830, material_choose);
H3_GAME_FUNCTION(82174950, material_choose_programs);
H3_GAME_FUNCTION(82174AC0, shader_find_part);
H3_GAME_FUNCTION(82174BF0, material_choose_drawn_picture);
H3_GAME_FUNCTION(82179550, device_set_loop_constants);
H3_GAME_FUNCTION(8217BD18, screen_choose_colors);
H3_GAME_FUNCTION(8217FD48, texture_choose_surface);
H3_GAME_FUNCTION(82180618, shader_constants_reset_fog);
H3_GAME_FUNCTION(82185FF0, bitmap_reference_get_image_texture);
H3_GAME_FUNCTION(82195E88, texture_set_filter_mode);
H3_GAME_FUNCTION(82196118, device_set_mixing);
H3_GAME_FUNCTION(821AAF98, string_length_256);
H3_GAME_FUNCTION(821AB440, utf8_string_to_wide);
H3_GAME_FUNCTION(821BEC80, language_get_short_name);
H3_GAME_FUNCTION(821BF5E8, language_from_console);
H3_GAME_FUNCTION(821E8A58, saved_file_make_head);
H3_GAME_FUNCTION(821EFCA8, text_append_256);
H3_GAME_FUNCTION(8220ECA0, shader_set_constants);
H3_GAME_FUNCTION(82210CB8, text_1024_set);
H3_GAME_FUNCTION(822113D0, text_append_print_1024);
H3_GAME_FUNCTION(82277EE8, engine_has_teams);
H3_GAME_FUNCTION(823A10B0, network_get_console_number);
H3_GAME_FUNCTION(823A2CC8, network_is_idle);
H3_GAME_FUNCTION(823A3530, server_connection_end);
H3_GAME_FUNCTION(823A9300, text_print_32);
H3_GAME_FUNCTION(823ADA60, network_message_unpack);
H3_GAME_FUNCTION(823B7708, task_list_add);
H3_GAME_FUNCTION(823C0648, network_players_same_team);
H3_GAME_FUNCTION(823C0748, voice_players_can_hear);
H3_GAME_FUNCTION(823C0BD8, network_player_is_flagged);
H3_GAME_FUNCTION(823C0DB8, network_users_second_state_is_2);
H3_GAME_FUNCTION(823C0F10, network_users_state_is_3_or_4);
H3_GAME_FUNCTION(823C2F70, voice_get_playlist_rules);
H3_GAME_FUNCTION(823C3100, wanted_file_end);
H3_GAME_FUNCTION(823C4130, network_address_initialize);
H3_GAME_FUNCTION(823C4A00, player_file_name);
H3_GAME_FUNCTION(823DCFD0, network_send_speed_update);
H3_GAME_FUNCTION(82401040, user_report_reset);
H3_GAME_FUNCTION(82406300, server_queue_add);
H3_GAME_FUNCTION(824064B8, server_queue_remove);
H3_GAME_FUNCTION(82406938, server_queue_step);
H3_GAME_FUNCTION(82406C10, server_address_complete);
H3_GAME_FUNCTION(82407D58, download_checksum_remember);
H3_GAME_FUNCTION(82408B50, stream_end_current);
H3_GAME_FUNCTION(8241FB28, voice_get_heard);
H3_GAME_FUNCTION(8241FDF8, voice_get_possible_listeners);
H3_GAME_FUNCTION(824572C8, slot_table_allocate);
H3_GAME_FUNCTION(8245A200, vertex_buffer_lock);
H3_GAME_FUNCTION(8245A268, vertex_buffer_unlock);
H3_GAME_FUNCTION(8246FC30, user_send_looks);
H3_GAME_FUNCTION(82494790, player_message_show);
H3_GAME_FUNCTION(8258E090, memory_copy);  // memcpy
H3_GAME_FUNCTION(8258E5C0, memory_fill);  // memset
H3_GAME_FUNCTION(8259F080, XGetLanguage);
H3_GAME_FUNCTION(825A31F0, D3D_SetShaderConstantB);
H3_GAME_FUNCTION(825A4E88, D3D_SetRenderState3bit);
H3_GAME_FUNCTION(825A5A08, D3DDevice_SetRenderState_MinTessellationLevel);
H3_GAME_FUNCTION(825A5A40, D3DDevice_SetRenderState_MaxTessellationLevel);
H3_GAME_FUNCTION(825A5A78, D3DDevice_SetRenderState_TessellationMode);
H3_GAME_FUNCTION(825A6DE0, D3DDevice_DrawIndexedTessellatedVertices);
PPC_EXTERN_FUNC(sub_825F17F0);
H3_GAME_FUNCTION(825F2468, XGOffsetResourceAddress);

namespace
{
    using namespace h3::native::objects::call_helpers;
    namespace vars = h3::native::vars;  // this file has its own kUserFiles, so the names that it needs are taken one by one
    using vars::kAirNow, vars::kAirSettings, vars::kBlendWay, vars::kClampModes, vars::kClockIsHeld, vars::kConsoleLanguage,
        vars::kConsoleUsers, vars::kDepthBias, vars::kDepthIsReversed, vars::kDepthWasReversed, vars::kDepthWay, vars::kFileTransfers,
        vars::kGameGlobalsTag, vars::kInputState, vars::kKeepsBlending, vars::kLifeCycle, vars::kMicrophonesAreReady, vars::kNetworkSettings,
        vars::kOwnReports, vars::kPictureDevice, vars::kPlayerMessages, vars::kRippleCorners, vars::kServerConnections, vars::kShaderRecords,
        vars::kUserSettings, vars::kViewNow, vars::kVoiceNotes, vars::kWaterHasRipples, vars::kWaterIsFine, vars::kWaterMovedSince;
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

    constexpr uint32_t kUsual = 0xFFFFFFFE;
    constexpr uint32_t kColorNumbers = 0x827BBA54;  // where the address of the color's numbers is

    // What the game knows about the console and its users, loaded from the servers {bits, +8 and +12 what the console may not do, +16 for
    // each of the four users 4056 bytes, .., the downloads}
    constexpr uint32_t kUserFiles = vars::kUserFiles + 16, kUserFilesSize = 4056;
    constexpr uint32_t kUserSize = 2512, kUserCount = 4;
    // Bits of both
    constexpr uint32_t kHasFailed = 1, kIsThere = 1, kHasCome = 4, kIsAskedAgain = 8, kHasMore = 16, kHasTold = 32;
    // Kinds of parts in such a file: four letters each
    constexpr uint32_t kBans = 0x66756268, kNumbers = 0x66756E73, kLevel = 0x66757064, kFileList = 0x66696C71, kRecent = 0x66757270;
    constexpr uint32_t kMessages = 0x62686D73;
    // How far loading a file is
    enum : uint32_t
    {
        kIsLoading = 1,
        kIsLoaded = 2,
        kIsMissing = 4,
    };

    // The time in milliseconds
    uint32_t Milliseconds(PPCContext& ctx, uint8_t* base)
    {
        return Load8(kClockIsHeld) != 0 ? Load32(kClockIsHeld + 4) : Call(ctx, base, system_milliseconds);
    }
    // Have so many seconds passed since then, and does the network have time?
    bool MayAskAgain(PPCContext& ctx, uint8_t* base, uint32_t since, uint32_t secondsAt)
    {
        const uint32_t last = Load32(since);
        const int32_t passed = int32_t(Milliseconds(ctx, base) - last);
        return passed >= int32_t(Load32(secondsAt) * 1000) && True(Call(ctx, base, network_is_idle));
    }
    // A request for a file: 272 bytes {its address, +256 how, +260, +264 how long to wait in seconds, +268}
    void PrepareRequest(uint32_t request)
    {
        Store8(request, 0);
        Store32(request + 256, 0);
        Store32(request + 260, 0);
        Store32(request + 264, 600);
        Store32(request + 268, 0);
    }
    bool IsSame(uint32_t a, uint32_t b, uint32_t bytes)
    {
        for (uint32_t i = 0; i < bytes; ++i)
            if (Load8(a + i) != Load8(b + i))
                return false;
        return true;
    }
    // Reads the list of what somebody may not do now {how many, .., from +8 24 bytes each: {what, +4 why, +8 since, +16 until or 0}}
    struct Bans
    {
        uint32_t what = 0, why = 0;
    };
    Bans ReadBans(PPCContext& ctx, uint8_t* base, uint32_t file, uint32_t size, uint32_t timeAt)
    {
        Bans bans;
        const uint32_t list = Call(ctx, base, network_message_unpack, file, size, kBans, 1u, 0u, 0u);
        if (list == 0 || Load32(list) > 32)
            return bans;
        Store64(timeAt, 0);
        Call(ctx, base, time_get_seconds, timeAt);
        const int32_t count = int32_t(Load32(list));
        const uint64_t now = count > 0 ? Load64(timeAt) : 0;
        for (int32_t i = 0; i < count; ++i)
        {
            const uint32_t ban = list + 8 + uint32_t(i) * 24, what = Load32(ban), why = Load32(ban + 4);
            const uint64_t until = Load64(ban + 16);
            if (what > 9 || why > 31 || now < Load64(ban + 8) || (until != 0 && now > until))
                continue;
            bans.what |= 1u << what;
            bans.why |= 1u << why;
        }
        return bans;
    }
    // Is it a guest of another user? Those have no files of their own. account: 64 bits
    bool IsGuestAccount(uint32_t account)
    {
        const uint32_t kind = Load16(account);
        return (kind & 15) == 9 && (kind & 0xC0) != 0;
    }

    // Requests that wait or run {.., +4 the last number, +8 how many, +12 1656 bytes each: {number, .., +12 the request, 1620 bytes, +1632
    // state, +1636 the server, +1640 where to put the file, +1644 how much room, +1648 how much came, ..}}
    constexpr uint32_t kRequestSize = 1656, kRequestLock = 27;
    uint32_t FindRequest(uint32_t queue, uint32_t number)
    {
        const int32_t count = int32_t(Load32(queue + 8));
        for (int32_t i = 0; i < count; ++i)
            if (const uint32_t request = queue + 12 + uint32_t(i) * kRequestSize; Load32(request) == number)
                return request;
        return 0;
    }

    // What the menus know about a player {.., +192 bits: 1 it is there, 2 it sits here, 8 it talks, +196 whom it doesn't hear, +198 bits}
    uint32_t Shown(uint32_t player) { return vars::kVoices + 192 + player * 36; }
    bool IsShown() { return Load8(vars::kVoices + 953) != 0; }

    // Where some data is, and what it looks like: four words for the graphics chip. The third keeps some bits that nobody has set
    void PutFetch(uint32_t fetch, uint32_t data)
    {
        const uint32_t leftover = Load32(fetch + 8) & 0xC0F8;
        Store32(fetch, ((((data >> 20) + 512) & 0x1000) + (data & 0x1FFFFFFC)) >> 2 | 0x40000000);
        Store32(fetch + 4, 0x4B000000);
        Store32(fetch + 8, leftover | 0x4B072602);
        Store32(fetch + 12, 0x4B004000);
    }
    // Changes one row of numbers for the vertex shader. Sixteen bytes, and a bit that says that they have changed
    void PutVertexRow(uint32_t row, uint32_t from)
    {
        const uint32_t device = Load32(kDevice);
        for (uint32_t i = 0; i < 16; i += 4)
            StoreFloat(device + 1920 + row * 16 + i, Real(from + i));
        Store64(device, Load64(device) | uint64_t(1) << 63 >> (row >> 2));
    }

    // How a material is made says which things each way of drawing needs: a row {.., 16 bits each: the lowest 10 the first of its things,
    // the rest how many}, and things of 4 bytes {its place for the chip, +2 which one of the material's, +3 1: for the vertex shader}
    uint32_t WayRow(uint32_t recipe, uint32_t way)
    {
        return Load32(recipe + 52) + (Load16(Load32(recipe + 40) + way * 2) & 1023) * 28;
    }
    uint32_t Count(uint32_t at) { return uint32_t(Load16(at)) >> 10; }
    uint32_t Thing(uint32_t things, uint32_t at, uint32_t i) { return things + ((Load16(at) & 1023) + i) * 4; }
    // Which picture of a bitmap: the wanted one, but not more than it has
    uint32_t PictureNumber(uint32_t used, uint32_t bitmap)
    {
        const int32_t wanted = Load16(used + 16), last = int32_t(Load32(TagData(bitmap) + 96) - 1);
        return uint32_t(std::min(wanted, last));
    }
    // The tag with the usual pictures, or 0
    uint32_t UsualPictures()
    {
        const uint32_t tag = Load32(Load32(kGameGlobalsTag) + 1272);
        return tag == kNone ? 0 : TagData(tag);
    }
}

// Keeps what the servers say about this console up to date: whether it is banned from something. And sends how good its network is.
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(824012C0, console_files_update, {
    constexpr uint32_t kFile = vars::kUserFiles + 0x160C4, kFileState = vars::kUserFiles + 0x16744, kReport = vars::kUserFiles + 0x25D98,
        kReportHasMore = vars::kUserFiles + 0x25FFC;
    constexpr uint32_t kCameAt = vars::kUserFiles + 20848, kAskedAt = vars::kUserFiles + 20852;
    constexpr uint32_t kPath = 0x8204552C, kName = 0x8204537C;        // "/storage/machine/%1X/%1X/%02X/%016I64X/", "machine.bin"
    constexpr uint32_t kReportPath = 0x820453EC, kReportKind = 0x82046BA4;  // "/gameapi/MachineUpdateNetworkStats.ashx", and what it is
    constexpr uint32_t kReportText = 0x82046BC4;               // "machineid: ..."
    constexpr uint32_t kReportNumbers = vars::kUserFiles + 0x26828;     // the 192 bytes to send
    constexpr uint32_t kNumbersAreThere = 0x21D38, kNumbersAt = 0x21D40;
    GuestFrame frame(ctx, base, 2192);
    const uint32_t file = frame.Address(0), size = frame.Address(8), report = frame.Address(16), request = frame.Address(288);
    const uint32_t numbers = frame.Address(560), data = frame.Address(752), text = frame.Address(1072);
    uint32_t bits = Load8(vars::kUserFiles);
    if ((bits & kHasCome) != 0)
    {
        // After some time, ask again. And after some more, forget what we have
        if ((bits & kIsAskedAgain) != 0)
        {
            if (MayAskAgain(ctx, base, kAskedAt, kNetworkSettings + 964))
            {
                bits = Load8(vars::kUserFiles) & ~kHasCome;
                Store8(vars::kUserFiles, bits);
            }
        }
        else if (MayAskAgain(ctx, base, kCameAt, kNetworkSettings + 960))
        {
            Call(ctx, base, wanted_file_end, kFile);
            const uint32_t now = Milliseconds(ctx, base);
            bits = Load8(vars::kUserFiles) | kIsAskedAgain;
            Store32(kAskedAt, now);
            Store8(vars::kUserFiles, bits);
        }
    }

    // Loads the file. Out: the bits
    const auto LoadFile = [&]() -> uint32_t {
        Call(ctx, base, network_get_console_number);
        const uint64_t console = ctx.r3.u64;
        if (console == 0)
            return Load8(vars::kUserFiles);
        const uint32_t lowest = uint32_t(console & 0xFF), next = uint32_t(console >> 8 & 0xFF);
        Store32(file, 0);
        Store32(size, 0);
        PrepareRequest(request);
        Store32(kFileState, 1);
        Call(ctx, base, text_print_256, request, kPath, lowest >> 4, lowest & 15, next, Whole{console});
        Call(ctx, base, text_append_256, request, kName);
        Store32(request + 268, 0);
        Call(ctx, base, wanted_file_set, kFile, request);
        const uint32_t state = Call(ctx, base, wanted_file_get_state, kFile, file, size);
        if (state == kIsLoading)
            return Load8(vars::kUserFiles);
        if (state != kIsLoaded && state != kIsMissing)
        {
            const uint32_t failed = Load8(vars::kUserFiles) | kHasFailed;
            Store8(vars::kUserFiles, failed);
            return failed;
        }
        Bans bans;
        if (state == kIsLoaded)
        {
            const uint32_t bytes = Load32(size), at = Load32(file);
            bans = ReadBans(ctx, base, at, bytes, file);
            if (const uint32_t given = Call(ctx, base, network_message_unpack, at, bytes, kNumbers, 1u, 0u, 0u); given != 0)
            {
                // Numbers about the network, once for each session
                const uint32_t session = Load8(kLifeCycle) != 0 ? Load32(kLifeCycle + 100) : 0;
                if (Load8(session + kNumbersAreThere) == 0)
                {
                    Call(ctx, base, memory_copy, numbers, given, 192u);
                    if (Load32(numbers + 80) > 8 || Load32(numbers + 116) > 8)
                        Call(ctx, base, memory_fill, numbers + 80, 0u, 108u);  // they make no sense
                    Store8(session + kNumbersAreThere, 1);
                    Call(ctx, base, memory_copy, session + kNumbersAt, numbers, 192u);
                    Call(ctx, base, network_send_speed_update);
                }
            }
            // Something new: the users must be told again
            if (bans.what != 0 && bans.what != Load32(vars::kUserFiles + 8))
                for (uint32_t i = 0; i < kUserCount; ++i)
                    if (const uint32_t user = kUserFiles + i * kUserFilesSize; (Load8(user) & kIsThere) != 0)
                        Store8(user, Load8(user) & ~kHasTold);
        }
        Store32(vars::kUserFiles + 8, bans.what);
        Store32(vars::kUserFiles + 12, bans.why);
        for (uint32_t i = 0; i < kUserCount; ++i)
            Call(ctx, base, user_send_looks, i);
        const uint32_t now = Milliseconds(ctx, base), there = (Load8(vars::kUserFiles) & ~(kHasCome | kIsAskedAgain)) | kHasCome;
        Store32(kCameAt, now);
        Store8(vars::kUserFiles, there);
        return there;
    };
    if ((bits & kHasCome) == 0 || (bits & kIsAskedAgain) != 0)
        bits = LoadFile();

    // Send how good the network is
    if ((bits & kHasMore) == 0)
        return ctx.r3.u32;
    Call(ctx, base, network_address_initialize, data);
    Call(ctx, base, network_get_console_number);
    const uint64_t console = ctx.r3.u64;
    if (console == 0)
        return ctx.r3.u32;
    Store8(text, 0);
    PrepareRequest(report);
    Call(ctx, base, text_print_256, report, kReportPath);
    Store32(report + 260, 0);
    Store32(report + 268, 1);
    Store32(report + 256, 2);
    Call(ctx, base, wanted_file_set, kReport, report);
    // What comes with it {1, +4 what kind, .., +296 where the numbers are, .., +304 how many bytes}
    Store32(data, 1);
    Store32(data + 296, kReportNumbers);
    Store32(data + 304, 192);
    Call(ctx, base, csstrncpy, data + 4, kReportKind, 32u);
    Store8(data + 35, 0);
    Call(ctx, base, memory_copy, kReport + 300, data, 312u);
    Store8(kReportHasMore, 1);
    Call(ctx, base, text_append_print_1024, text, kReportText, Whole{console});
    Call(ctx, base, text_1024_set, kReport, text);
    Call(ctx, base, wanted_file_step, kReport);
    const uint32_t state = Call(ctx, base, level_of_eight_to_five, Load32(kReport + 1640));
    if (state == 2 || state == 3 || state == 4)
        Store8(vars::kUserFiles, Load8(vars::kUserFiles) & ~kHasMore);
    return ctx.r3.u32;
})

// Keeps what the servers say about each user up to date: what it is banned from, its rank, its shared files, and whom it played with
// lately.
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82401828, user_files_update, {
    // Of a user's files {bits, +8 the account, 64 bits, +16 its name, +48 and +52 bans, +68 how many players it met, +72 them, +3912 and
    // +3916 when they came and were asked for, +3920 and +3984 the buttons and the sticks (60 bytes
    // each), +3980 and +4044 since when, +4048 its level}
    constexpr uint32_t kFile = vars::kUserFiles + 0x19F08, kFileState = vars::kUserFiles + 0x1A588, kRecentFile = vars::kUserFiles + 0x1B06C,
        kFilesPerUser = 12196;
    constexpr uint32_t kMessageFile = vars::kUserFiles + 0x16FC8, kMessageState = vars::kUserFiles + 0x17648,
        kMessageNumber = vars::kUserFiles + 0x17654;
    constexpr uint32_t kMessageSeen = vars::kUserFiles + 0x19EFC, kMessageList = vars::kUserFiles + 0x19F00,
        kMessageSize = vars::kUserFiles + 0x19F04;
    constexpr uint32_t kConnectionSize = 392, kLevelSize = 28;
    constexpr uint32_t kPath = 0x82045504, kRecentName = 0x82045394;  // "/storage/user/%1X/%1X/%02X/%016I64X/", "recent_players.bin"
    constexpr uint32_t kMessagePath = 0x82045354, kNumberText = 0x8203BD8C, kNoText = 0x820009C0, kNoTextWide = 0x82000A74;
    constexpr uint32_t kMostRecent = 384;
    GuestFrame frame(ctx, base, 1840);
    const uint32_t first = frame.Address(16), second = frame.Address(24), title = frame.Address(80), account = frame.Address(24);
    const uint32_t name = frame.Address(112), number = frame.Address(160), sticks = frame.Address(208), buttons = frame.Address(272);
    const uint32_t messages = frame.Address(336), recent = frame.Address(608), entry = frame.Address(880), request = frame.Address(1152);
    const uint32_t message = frame.Address(1424);

    // Notes since when the buttons and the sticks of a user's controller are as they are now
    const auto UpdateInput = [&](uint32_t user, uint32_t which) {
        if (Load8(kInputState + 18 + which) == 0)
            return;
        const uint32_t input = Load8(kInputState + 1) != 0 ? kInputState + 280 : kInputState + 22 + which * 60;
        Call(ctx, base, memory_copy, buttons, input, 60u);
        for (uint32_t i = 52; i < 60; i += 2)
            Store16(buttons + i, 0);
        if (!IsSame(user + 3920, buttons, 60))
            Store32(user + 3980, Milliseconds(ctx, base));
        Store8(sticks, 0);
        Store8(sticks + 1, 0);
        Call(ctx, base, memory_fill, sticks + 2, 0u, 58u);
        Store64(sticks + 52, Load64(input + 52));
        if (!IsSame(user + 3984, sticks, 60))
            Store32(user + 4044, Milliseconds(ctx, base));
    };

    // Reads the main file of a user
    const auto ReadFile = [&](uint32_t user, uint32_t which, uint32_t data, uint32_t size, uint32_t& level) {
        const Bans bans = ReadBans(ctx, base, data, size, second);
        if (const uint32_t rank = Call(ctx, base, network_message_unpack, data, size, kLevel, 3u, 0u, 0u); rank != 0)
        {
            // {a byte, +4 a number, +8 the level, 1 to 50, +12 a title}
            Store8(title, 0);
            level = uint32_t(std::clamp(int32_t(Load32(rank + 8)), 1, 50));
            Call(ctx, base, csstrncpy, title, rank + 12, 32u);
            const int32_t connection = Short(kConsoleUsers + which * kUserSize + 2);
            Store8(title + 31, 0);
            if (connection != -1)
            {
                const uint32_t shown = kOwnReports + 468 + uint32_t(connection) * kConnectionSize;
                Call(ctx, base, memory_fill, shown, 0u, 64u);
                Call(ctx, base, csstrncpy, shown, title, 64u);
            }
            const uint32_t known = kUserSettings + which * kLevelSize, kind = Load8(rank), kindBefore = Load8(known + 4);
            Store8(known + 4, kind);
            if (kind != kindBefore)
                Call(ctx, base, user_send_looks, which);
            const uint32_t points = Load32(rank + 4), pointsBefore = Load32(known);
            Store32(known, points);
            if (points != pointsBefore)
                Call(ctx, base, user_send_looks, which);
        }
        if (const uint32_t files = Call(ctx, base, network_message_unpack, data, size, kFileList, 1u, 0u, 0u); files != 0)
            for (uint32_t i = 0; i < 8; ++i)
            {
                // A file that the user wants to have {a number, +8, +16 who made it, +24 its name, +56, .., 80 bytes}
                const uint32_t file = files + i * 80;
                if (Load64(file + 16) == 0)
                    continue;
                Store8(number, 0);
                Call(ctx, base, text_print_32, number, kNumberText, Whole{Load64(file + 16)});
                Call(ctx, base, csstrncpy, name, number, 33u);
                Store8(name + 32, 0);
                Call(ctx, base, memory_fill, entry, 0u, 264u);
                const uint64_t owner = Load64(user + 8);
                const Whole maker{Load64(file + 16)}, when{Load64(file + 72)};
                Store8(entry + 8, 0);
                Store64(entry, owner);
                Call(ctx, base, saved_file_make_head, entry + 16, kNone, Load32(file + 56), file + 24, kNoTextWide, maker, when);
                const uint32_t kind = Load32(file + 8);
                const Whole itsNumber{Load64(file)}, itsOwner{Load64(user + 8)};
                Store8(frame.Address(7), 1);  // the ninth value, which has no register
                Store32(entry + 236, Load32(file + 60));
                Store32(entry + 240, Load32(file + 64));
                Store32(entry + 244, Load32(file + 68));
                Call(ctx, base, task_list_add, kFileTransfers, 2u, entry, kNoText, name, itsOwner, itsNumber, kind);
            }
        // New bans: tell the user again
        if (bans.what != 0 && bans.what != Load32(user + 48))
            Store8(user, Load8(user) & ~kHasTold);
        return bans;
    };
    // Loads it, or notes that a guest has none
    const auto LoadFile = [&](uint32_t user, uint32_t which) {
        const uint32_t file = kFile + which * kFilesPerUser;
        uint32_t state = kIsMissing, data = 0, size = 0;
        Store32(first, 0);
        Store32(second, 0);
        if (!IsGuestAccount(user + 8))
        {
            Store32(kFileState + which * kFilesPerUser, 1);
            const Whole owner{Load64(user + 8)};
            PrepareRequest(request);
            Call(ctx, base, player_file_name, request, owner);
            Call(ctx, base, wanted_file_set, file, request);
            state = Call(ctx, base, wanted_file_get_state, file, first, second);
            if (state == kIsLoading)
                return;
            if (state != kIsLoaded && state != kIsMissing)
            {
                Store8(vars::kUserFiles, Load8(vars::kUserFiles) | kHasFailed);
                return;
            }
            data = Load32(first);
            size = Load32(second);
        }
        Bans bans;
        uint32_t level = 1;
        if (state == kIsLoaded)
            bans = ReadFile(user, which, data, size, level);
        Store32(user + 48, bans.what);
        Store32(user + 52, bans.why);
        Store32(user + 4048, level);
        const uint32_t now = Milliseconds(ctx, base), bits = Load8(user);
        Store32(user + 3912, now);
        Store8(user, (bits & ~(kHasCome | kIsAskedAgain)) | kHasCome);
        Call(ctx, base, user_send_looks, which);
    };

    // Loads the list of players that the user met lately
    const auto LoadRecent = [&](uint32_t user, uint32_t which) {
        if (IsGuestAccount(user + 8))
        {
            Store8(user, Load8(user) | kHasMore);
            return;
        }
        const uint32_t file = kRecentFile + which * kFilesPerUser;
        PrepareRequest(recent);
        Store32(file + 1664, 1);
        const uint64_t owner = Load64(user + 8);
        const uint32_t lowest = uint32_t(owner & 0xFF), next = uint32_t(owner >> 8 & 0xFF);
        Store64(account, owner);
        Call(ctx, base, text_print_256, recent, kPath, lowest >> 4, lowest & 15, next, Whole{owner});
        Call(ctx, base, text_print_more_256, recent, kRecentName);
        Store32(recent + 256, 1);
        Store32(recent + 268, 0);
        Call(ctx, base, wanted_file_set, file, recent);
        Store32(first, 0);
        Store32(second, 0);
        const uint32_t state = Call(ctx, base, wanted_file_get_state, file, second, first);
        if (const uint32_t data = Load32(second); state != kIsLoaded || data == 0)
        {
            Store32(file + 7736, 0);
            Store32(file + 7740, 0);
        }
        else if (Load32(file + 7732) != Load32(file + 1676))
            Store32(file + 7736, Call(ctx, base, network_message_unpack, data, Load32(first), kRecent, 2u, 0u, file + 7740));
        const uint32_t list = Load32(file + 7736);
        if (state == kIsLoading)
            return;
        if (state != kIsLoaded && state != kIsMissing)
        {
            Store8(vars::kUserFiles, Load8(vars::kUserFiles) | 2);
            return;
        }
        if (state == kIsLoaded && list != 0)
        {
            // {how many, +4 10 bytes for each}
            if (Load32(list) > kMostRecent)
                Store32(user + 68, 0);
            else
            {
                for (int32_t i = 0; i < int32_t(Load32(list)); ++i)
                    for (uint32_t j = 0; j < 10; j += 2)
                        Store16(user + 72 + uint32_t(i) * 10 + j, Load16(list + 4 + uint32_t(i) * 10 + j));
                Store32(user + 68, Load32(list));
            }
        }
        Store8(user, Load8(user) | kHasMore);
    };

    // Tells a user why it is banned, in its own language
    const auto TellBans = [&](uint32_t user, uint32_t which) {
        PrepareRequest(messages);
        Store32(kMessageState, 1);
        Call(ctx, base, storage_format_path, messages);
        if (Load32(kConsoleLanguage) == kNone)
        {
            Call(ctx, base, XGetLanguage);
            Store32(kConsoleLanguage, Call(ctx, base, language_from_console, ctx.r3.u32));
        }
        const uint32_t language = Call(ctx, base, language_get_short_name, Load32(kConsoleLanguage), 0u);
        Call(ctx, base, text_print_more_256, messages, kMessagePath, language);
        Store32(messages + 260, 1);
        Store32(messages + 268, 0);
        Call(ctx, base, wanted_file_set, kMessageFile, messages);
        Store32(first, 0);
        Store32(second, 0);
        const uint32_t state = Call(ctx, base, wanted_file_get_state, kMessageFile, second, first);
        uint32_t list = 0;
        if (const uint32_t data = Load32(second); state != kIsLoaded || data == 0)
        {
            Store32(kMessageList, 0);
            Store32(kMessageSize, 0);
        }
        else if (Load32(kMessageSeen) != Load32(kMessageNumber))
        {
            list = Call(ctx, base, network_message_unpack, data, Load32(first), kMessages, 1u, 0u, kMessageSize);
            Store32(kMessageList, list);
        }
        else
            list = Load32(kMessageList);
        if (list == 0 && state != kIsMissing && state != kIsLoaded)
            return;
        // {how many, +4 a text of 256 bytes for each reason}
        if (list != 0 && Load32(list) <= 32)
        {
            const uint32_t why = (Load8(user) & kIsThere) != 0 ? Load32(user + 52) | Load32(vars::kUserFiles + 12) : 0;
            for (int32_t i = 0; i < int32_t(Load32(list)); ++i)
            {
                if ((1u << i & why) == 0)
                    continue;
                Call(ctx, base, utf8_string_to_wide, list + 4 + uint32_t(i) * 256, message, 128u);
                Call(ctx, base, player_message_show, kPlayerMessages, alerts::kBanhammerCustomMessage, 0u, message, which, 0u, 1u);
            }
        }
        Store8(user, Load8(user) | kHasTold);
    };

    for (uint32_t i = 0; i < kUserCount; ++i)
    {
        const uint32_t signedIn = kConsoleUsers + i * kUserSize, user = kUserFiles + i * kUserFilesSize;
        if (!True(Call(ctx, base, local_user_is_online, signedIn)))
        {
            if ((Load8(user) & kIsThere) != 0)
                Call(ctx, base, user_report_reset, i);  // it has left: forget it
            continue;
        }
        // Another user than before?
        uint64_t owner = 0;
        if (const int32_t connection = Short(signedIn + 2); connection >= 0 && connection < 4)
            owner = Load64(kOwnReports + 256 + uint32_t(connection) * kConnectionSize);
        Store64(account, owner);
        if ((Load8(user) & kIsThere) == 0 || Load64(user + 8) != owner)
        {
            Call(ctx, base, user_report_reset, i);
            for (uint32_t j = 0; j < 16; ++j)
            {
                const uint32_t letter = Load16(signedIn + 2448 + j * 2);
                Store16(user + 16 + j * 2, letter);
                if (letter == 0)
                    break;
            }
            Store16(user + 16 + 30, 0);
            Store64(user + 8, owner);
            Store8(user, Load8(user) | kIsThere);
        }
        UpdateInput(user, i);

        // After some time, ask again. And after some more, forget what we have
        if ((Load8(user) & kHasCome) != 0)
        {
            if ((Load8(user) & kIsAskedAgain) != 0)
            {
                if (MayAskAgain(ctx, base, user + 3916, kNetworkSettings + 972))
                    Store8(user, Load8(user) & ~kHasCome);
            }
            else if (MayAskAgain(ctx, base, user + 3912, kNetworkSettings + 968))
            {
                Call(ctx, base, wanted_file_end, kFile + i * kFilesPerUser);
                const uint32_t now = Milliseconds(ctx, base), bits = Load8(user);
                Store32(user + 3916, now);
                Store8(user, bits | kIsAskedAgain);
            }
        }
        if ((Load8(user) & kHasCome) == 0 || (Load8(user) & kIsAskedAgain) != 0)
            LoadFile(user, i);
        if ((Load8(user) & kHasMore) == 0)
            LoadRecent(user, i);
        if ((Load8(user) & kHasCome) != 0 && (Load8(user) & kIsThere) != 0 && (Load32(user + 48) | Load32(vars::kUserFiles + 8)) != 0 &&
            (Load8(user) & kHasTold) == 0)
            TellBans(user, i);
    }
    return ctx.r3.u32;
})

// Prepares a request to a server.
//   In:  r3 the request {the address of the file, 256 bytes, +256 1: it sends something, +260 and +281 texts, +1308 what it sends}; r4 the
//        address; r5 1: it sends something
//   Out: r3 = the request
// (name unconfirmed)
H3_REPLACE_INT(82406198, server_request_init, {
    const uint32_t request = ctx.r3.u32, sends = ctx.r5.u32;
    GuestFrame frame(ctx, base, 32);
    Call(ctx, base, csstrncpy, request, ctx.r4.u32, 256u);
    Store8(request + 255, 0);
    Store32(request + 256, sends);
    // No texts yet, and nothing to send
    Store8(request + 260, 0);
    Store8(request + 281, 0);
    Call(ctx, base, network_address_initialize, request + 1308);
    return request;
})

// Puts a request at the end of the queue. There is room for 32.
//   In:  r3 the queue; r4 the server; r5 the request
//   Out: r3 = its number, or 0
// (name unconfirmed)
H3_REPLACE_INT(82406300, server_queue_add, {
    constexpr uint32_t kMostRequests = 32, kCountLock = 28;
    const uint32_t queue = ctx.r3.u32, server = ctx.r4.u32, request = ctx.r5.u32;
    GuestFrame frame(ctx, base, 1952);
    const uint32_t address = frame.Address(0), entry = frame.Address(256);
    uint32_t number = 0;
    Store8(address, 0);
    Call(ctx, base, lock_take, kRequestLock);
    Call(ctx, base, server_address_complete, request, address);
    if (Load32(queue + 8) < kMostRequests)
    {
        // The next number, but never 0
        Store32(queue + 4, Load32(queue + 4) + 1);
        if (Load32(queue + 4) == 0)
            Store32(queue + 4, 1);
        // Put it together in the frame, then copy it into the queue {its number, +8 the queue, +12 the request (1620 bytes), +1632 1 it is a file,
        // +1636 the server, +1640 where to, +1644 how much room, +1648 how much has come, +1652 how often it may be tried}
        Store32(entry + 4, 0);
        Store32(entry + 8, queue);
        Store32(entry, Load32(queue + 4));
        Call(ctx, base, memory_copy, entry + 12, request, 1620u);
        Store32(entry + 1636, server);
        Store32(entry + 1644, 0);
        Store32(entry + 1648, 0);
        // (Nothing is done with this lock; in another version of the game it may have been)
        Call(ctx, base, lock_take, kCountLock);
        Call(ctx, base, lock_release, kCountLock);
        // Two tries
        Store32(entry + 1652, 2);
        Call(ctx, base, memory_copy, queue + 12 + Load32(queue + 8) * kRequestSize, entry, kRequestSize);
        Store32(queue + 12 + Load32(queue + 8) * kRequestSize + 1632, 0);
        number = Load32(queue + 4);
        Store32(queue + 8, Load32(queue + 8) + 1);
    }
    Call(ctx, base, lock_release, kRequestLock);
    return number;
})

// Puts a request for a file into the queue.
//   In:  r3 the queue; r4 the server; r5 the request; r6 where to put the file; r7 how much room is there
//   Out: r3 = its number, or 0
// (name unconfirmed)
H3_REPLACE_INT(824063F0, server_queue_add_file, {
    const uint32_t queue = ctx.r3.u32, server = ctx.r4.u32, request = ctx.r5.u32, room = ctx.r6.u32, size = ctx.r7.u32;
    GuestFrame frame(ctx, base, 48);
    Call(ctx, base, lock_take, kRequestLock);
    const uint32_t number = Call(ctx, base, server_queue_add, queue, server, request);
    if (number != 0)
        // The thread that goes through the queue can't take it before that, because of the lock
        if (const uint32_t entry = FindRequest(queue, number); entry != 0)
        {
            Store32(entry + 1640, room);
            Store32(entry + 1644, size);
            // From now on it is a request for a file
            Store32(entry + 1632, 1);
            Store32(entry + 1648, 0);
        }
    Call(ctx, base, lock_release, kRequestLock);
    return number;
})

// Goes on with a request for a file: takes what has come.
//   In:  r3 the queue; r4 the request's number; r5 where to put how much came; r7 where to put why it failed
//   Out: r3 = 0 it goes on, 1 the file is there, 2 it failed
// (name unconfirmed)
H3_REPLACE_INT(82406590, server_queue_read_file, {
    constexpr uint32_t kGoesOn = 0, kIsDone = 1, kHasNoRoom = 2, kStartsAgain = 3;
    const uint32_t queue = ctx.r3.u32, number = ctx.r4.u32, sizeOut = ctx.r5.u32, why = ctx.r7.u32;
    GuestFrame frame(ctx, base, 1712);
    const uint32_t flag = frame.Address(0), came = frame.Address(4), request = frame.Address(16);
    Call(ctx, base, lock_take, kRequestLock);
    const uint32_t entry = FindRequest(queue, number);
    const uint32_t file = Load32(entry + 1640), room = Load32(entry + 1644), before = Load32(entry + 1648);
    // The bytes that have come go behind those that are there already
    Store32(came, 0);
    Call(ctx, base, memory_copy, request, entry + 12, 1620u);
    Store8(flag, 0);
    uint32_t result = Call(ctx, base, server_queue_step, queue, entry, before + file, room - before, came, flag, why);
    // Another server is tried, so everything begins again
    if (result == kStartsAgain)
    {
        Store32(entry + 1648, 0);
        Store32(sizeOut, 0);
        result = kGoesOn;
    }
    else
    {
        const uint32_t size = Load32(came) + before;
        Store32(sizeOut, size);
        if (result == kGoesOn)
        {
            Store32(entry + 1648, size);
            if (size == room)
            {
                // The file is larger than the room for it: give up
                Call(ctx, base, server_queue_remove, queue, Load32(entry));
                result = kHasNoRoom;
            }
        }
        else if (result == kIsDone)
            Call(ctx, base, download_checksum_remember, request, file, size, 0u);
    }
    Call(ctx, base, lock_release, kRequestLock);
    return result;
})

// Ends the connection to a server, and says whether that server was any good.
//   In:  r3 the queue; r4 the request; r5 1: it may be tried once less; r6 1: it went well
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82406B90, server_queue_end_connection, {
    constexpr uint32_t kServerAt = 0xCF0C, kStreamAt = 0xCF18;
    const uint32_t queue = ctx.r3.u32, request = ctx.r4.u32, triesAgain = ctx.r5.u32, isGood = ctx.r6.u32;
    GuestFrame frame(ctx, base, 48);
    // Which server is it? The list of servers remembers whether one works
    if (const uint32_t server = Load32(queue + kServerAt); server != kNone)
    {
        Call(ctx, base, server_connection_end, kServerConnections, server, True(isGood) ? 0u : 1u);
        Store32(queue + kServerAt, kNone);
    }
    Store32(request + 1652, True(triesAgain) ? Load32(request + 1652) - 1 : 0);
    return Call(ctx, base, stream_end_current, queue + kStreamAt);
})

// Completes the address of a file on the servers: files of the game lie in a folder with the name of this version.
//   In:  r3 the address; r4 where to put the whole one, 256 bytes
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82406C10, server_address_complete, {
    constexpr uint32_t kFolder = 0x82046DD0, kFolderLength = 15, kFormat = 0x82046DE0, kVersion = 0x830C8B98;  // "%s%s/%s"
    const uint32_t from = ctx.r3.u32, to = ctx.r4.u32;
    GuestFrame frame(ctx, base, 576);
    const uint32_t address = frame.Address(0), rest = frame.Address(256);
    Call(ctx, base, csstrncpy, address, from, 256u);
    Store8(address + 255, 0);
    // Put the version between the folder and the rest
    if (True(Call(ctx, base, string_begins_with, address, kFolder)))
    {
        Store8(rest, 0);
        const uint32_t length = Call(ctx, base, string_length_256, address);
        Call(ctx, base, string_copy_part, address, kFolderLength, length - kFolderLength, rest);
        Call(ctx, base, text_print_256, address, kFormat, kFolder, kVersion, rest);
    }
    Call(ctx, base, csstrncpy, to, address, 256u);
    Store8(to + 255, 0);
    return ctx.r3.u32;
})

// Works out for each player here who talks, which players on other consoles hear it.
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8241E008, voice_update_listeners, {
    // {1 if it is on, +4 one word for each player: one bit for each that hears it}; the voices {.., +260 one word for each}
    constexpr uint32_t kPlayerCount = 16;
    constexpr uint32_t kIsHere = 1, kIsLocal = 2, kTalks = 8;                       // of the player's bits
    constexpr uint32_t kOnlyFriends = 2, kIsQuiet = 4, kHasSetting = 16;            // of its bits for talking
    if (Load8(kMicrophonesAreReady) == 0)
        return ctx.r3.u32;
    GuestFrame frame(ctx, base, 128);
    bool isShown = IsShown();
    const auto Has = [&](uint32_t player, uint32_t bit) { return isShown && (Load8(Shown(player)) & bit) != 0; };
    const auto MayNot = [&](uint32_t player, uint32_t bit) { return Has(player, kIsHere) && (Load16(Shown(player) + 6) & bit) != 0; };
    uint32_t others = 0;
    for (uint32_t i = 0; i < kPlayerCount; ++i)
        if (Has(i, kIsHere) && !Has(i, kIsLocal))
            others |= 1u << i;
    Call(ctx, base, memory_fill, kMicrophonesAreReady + 4, 0u, 64u);

    for (uint32_t i = 0; i < kPlayerCount; ++i)
    {
        if (!Has(i, kIsHere) || !Has(i, kIsLocal) || !Has(i, kTalks))
            continue;
        const uint32_t itself = 1u << i;
        // Not those that it doesn't want to hear itself, and only those that may hear it in this part of the game
        uint32_t hears = others & ~uint32_t(isShown ? Load16(Shown(i) + 4) : 0);
        if (True(Call(ctx, base, network_players_are_known)))
        {
            const uint32_t allowed = Call(ctx, base, voice_get_heard, kVoiceNotes, i);
            isShown = IsShown();
            hears &= allowed;
        }
        else if (True(Call(ctx, base, network_users_state_is_3_or_4)))
            hears &= Call(ctx, base, voice_get_possible_listeners, kVoiceNotes, i);
        if (True(Call(ctx, base, network_users_second_state_is_2)) && MayNot(i, kHasSetting))
        {
            const uint32_t near = Load8(kVoiceNotes) != 0 ? Load32(kVoiceNotes + 260 + i * 4) : 0;
            hears &= Call(ctx, base, player_get_group, i) | near;
        }
        for (uint32_t j = 0; j < kPlayerCount; ++j)
        {
            if ((hears & 1u << j) == 0)
                continue;
            // Does the other one's team let it?
            bool isKeptOut = false;
            if (True(Call(ctx, base, network_users_second_state_is_2)) && MayNot(j, kHasSetting)
                && (Call(ctx, base, player_get_group, j) & itself) == 0)
            {
                if (True(Call(ctx, base, network_players_are_known)))
                {
                    isKeptOut = !True(Call(ctx, base, voice_players_can_hear, i, j));
                    isShown = IsShown();
                }
                else if (True(Call(ctx, base, network_users_state_is_3_or_4)))
                    isKeptOut = !True(Call(ctx, base, network_players_same_team, i, j));
            }
            const bool isMuted = Has(j, kIsHere) && (Load16(Shown(j) + 4) & itself) != 0;
            if (isMuted || MayNot(j, kOnlyFriends) || MayNot(j, kIsQuiet) || isKeptOut)
                hears &= ~(1u << j);
        }
        Store32(kMicrophonesAreReady + 4 + i * 4, hears);
    }
    return ctx.r3.u32;
})

// Works out which players here talk over the network to the others at all: not if too many of them have no headset.
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(824219D8, voice_update_talkers, {
    constexpr uint32_t kTalkers = kVoiceNotes + 840, kFew = kNetworkSettings + 4864, kPlayerCount = 16, kInGame = 2;
    GuestFrame frame(ctx, base, 80);
    const uint32_t state = frame.Address(0);
    const auto IsLocal = [&](uint32_t player) { return IsShown() && (Load8(Shown(player)) & 2) != 0; };
    const auto IsFlagged = [&](uint32_t player) { return True(Call(ctx, base, network_player_is_flagged, player)); };
    const auto Team = [&](uint32_t player) {
        return IsShown() && (Load8(Shown(player)) & 1) != 0 ? Load32(Shown(player) - 20) : kNone;
    };
    Store32(kTalkers, 0);
    if (True(Call(ctx, base, game_is_playback)))
    {
        // In a film: all that sit here
        uint32_t talkers = 0;
        for (uint32_t i = 0; i < kPlayerCount; ++i)
            if (IsLocal(i))
                talkers |= 1u << i;
        Store32(kTalkers, talkers);
    }
    else if (!True(Call(ctx, base, engine_has_teams)))
    {
        // Without teams: count all
        int32_t count = 0;
        for (uint32_t i = 0; i < kPlayerCount; ++i)
            if (IsFlagged(i))
                ++count;
        const bool areFew = count <= int32_t(Load32(kFew));
        for (uint32_t i = 0; i < kPlayerCount; ++i)
            if (IsLocal(i) && IsFlagged(i))
                Store32(kTalkers, areFew ? Load32(kTalkers) | 1u << i : Load32(kTalkers) & ~(1u << i));
    }
    else
        for (uint32_t i = 0; i < kPlayerCount; ++i)
        {
            // With teams: count those in its own team
            if (!IsLocal(i) || !IsFlagged(i))
                continue;
            const uint32_t team = Team(i);
            int32_t count = 1;
            for (uint32_t j = 0; j < kPlayerCount; ++j)
                if (j != i && IsFlagged(j) && Team(j) == team)
                    ++count;
            if (count <= int32_t(Load32(kFew)))
                Store32(kTalkers, Load32(kTalkers) | 1u << i);
        }
    // Some kinds of games don't allow it at all {.., +12 1: that is so}
    const int32_t kind = int32_t(Load32(vars::kVoices + 16));
    if (IsShown() && Load32(vars::kVoices + 20) == kInGame && kind > 0 && kind <= 2)
        if (True(Call(ctx, base, voice_get_playlist_rules, state)) && Load8(state + 12) != 0)
            Store32(kTalkers, 0);
    return ctx.r3.u32;
})

// Hands new ripples on water to the graphics chip, which moves them itself: writes 128 bytes for each, and lets the chip copy them to the
// others.
//   In:  r3 how many new ones. They lie in a list, 40 bytes each {the place, +4, +12 to +20 and +24 to +32 how it was and is moved, +36 the
//        tag}
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8244AE08, water_ripples_add, {
    constexpr uint32_t kBufferData = 0x8319A498;  // where the ripples' data is
    constexpr uint32_t kNewBuffers = kRippleCorners - 16, kNewCounts = kRippleCorners - 24;  // two buffers for new ones: one is written, one is read
    constexpr uint32_t kNext = kDepthBias + 32, kWhich = kDepthBias + 36;  // the next place among all; which buffer was read
    constexpr uint32_t kMostRipples = 2048, kRipples = 0x820589D8;  // 2048
    constexpr uint32_t kMinusOne = 0x82032938, kTwo = 0x820242D8, kTen = 0x82022850, kFast = 0x82024448;  // -1; 2; 10; 25
    constexpr uint32_t kMetres = 0x82042914, kHigh = 0x82025498, kFullTurn = 0x820249C8, kPart = 0x820589DC;  // 0.03; 0.033; 6.28; 0.21
    constexpr uint32_t kShader = 58, kCorners = 19, kDefault = 12;
    const uint32_t count = ctx.r3.u32;
    if (count == 0)
        return 0;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 384);
    const uint32_t scratch = frame.Address(0), way = frame.Address(24), fetchAll = frame.Address(48), fetchNew = frame.Address(64);
    const auto Other = [] { return Load32(kWhich) == 0 ? 1u : 0u; };
    const uint32_t written = kNewBuffers + Other() * 8;
    Store32(kNewCounts + Other() * 4, count);
    const uint32_t data = Call(ctx, base, vertex_buffer_lock, written);
    const double zero = Real(kZero), one = Real(kOne), metres = Real(kMetres), unit = Real(kRandomToUnit), fullTurn = Real(kFullTurn);
    const uint32_t seed = h3::hooks::LocalRandomSeedAddress();  // the shared one, a thread's own off the main thread
    // The shader takes four numbers each time, but the game sets only the first: the others are what is left on the stack
    // from turning whole numbers into numbers with a point. They are written here, too, so that the chip gets the same
    const uint32_t leftover = frame.Address(8), leftover2 = frame.Address(16);
    const auto Random = [&] { return Single(Single(double(NextRandom(seed) >> 16)) * unit); };
    const auto Number = [](int32_t value) { return Single(double(value)); };
    for (uint32_t i = 0; i < count; ++i)
    {
        const uint32_t ripple = TlsSlot(ctx, tls::kRipples) + i * 40, out = data + i * 128, tag = TagData(Load32(ripple + 36));
        if (tag != 0)
        {
            const double x0 = Single(Real(ripple + 12) * metres), y0 = Single(Real(ripple + 16) * metres);
            const double z0 = Single(Real(ripple + 20) * metres);
            const double x1 = Single(Real(ripple + 24) * metres), y1 = Single(Real(ripple + 28) * metres);
            const double z1 = Single(Real(ripple + 32) * metres);
            const double wide = Real(tag + 20), x = Single(x0 - x1), y = Single(y0 - y1), z = Single(z0 - z1);
            StoreFloat(way, x);
            StoreFloat(way + 8, z);
            StoreFloat(way + 4, y);
            // The faster what made it, the larger it is
            const double change = Single(std::sqrt(Single(y * y + Single(z * z + Single(x * x)))));
            const double speed = Single(std::sqrt(Single(y0 * y0 + Single(z0 * z0 + Single(x0 * x0)))));
            const double fast = Single(Single(change + speed) * Real(kFast) - one);
            const double size = Single(std::sqrt(Single(fast * Real(tag + 16) + one)));
            const double range = Single(wide - -wide), randomY = Random();
            Store64(leftover, Load32(seed) >> 16);
            const double randomX = Random();
            StoreFloat(out, Single(Single(randomX * range + -wide) + Real(ripple)));
            StoreFloat(out + 4, Single(Real(ripple + 4) + Single(randomY * range + -wide)));
            StoreFloat(out + 8, x1);
            StoreFloat(out + 12, y1);
            const double random = Random(), square = Single(random * random);
            const double lasts = Single(Single(Real(tag + 24) - Real(tag + 28)) * square + Real(tag + 28));
            StoreFloat(out + 16, lasts);
            StoreFloat(out + 20, lasts);
            StoreFloat(out + 24, Real(tag + 32));
            const double radius = Single(Single(Real(tag + 8) * Real(kTen)) * size), high = Single(Real(tag + 12) * Real(kHigh));
            StoreFloat(out + 28, radius < Real(kTwo) ? radius : Real(kTwo));
            Call(ctx, base, vector3d_normalize, way);
            StoreFloat(out + 32, Real(way));
            StoreFloat(out + 36, Real(way + 4));
            StoreFloat(out + 40, Real(tag + 4));
            const double height = Single(high * size);
            StoreFloat(out + 44, height > zero ? (height < metres ? height : metres) : zero);
            StoreFloat(out + 48, Single(Random() * fullTurn));
            StoreFloat(out + 52, Single(Real(tag + 40) * Real(kPart)));
            StoreFloat(out + 56, Single(Real(tag + 44) * fullTurn));
            StoreFloat(out + 64, Real(tag + 48));
            StoreFloat(out + 68, Real(tag + 52));
            StoreFloat(out + 80, Real(tag + 60));
            StoreFloat(out + 84, Real(tag + 64));
            StoreFloat(out + 88, Real(tag + 68));
            StoreFloat(out + 92, Real(tag + 68));
            // Switches and kinds, also as numbers with a point
            for (uint32_t bit = 0; bit < 4; ++bit)
                StoreFloat(out + 96 + bit * 4, Number(int32_t(Load32(tag) >> bit & 1)));
            StoreFloat(out + 112, Number(Short(tag + 36)));
            StoreFloat(out + 116, Number(Short(tag + 38)));
            StoreFloat(out + 120, Number(Short(tag + 56)));
            StoreFloat(out + 124, Number(Short(tag + 72)));
            Store64(leftover2, uint64_t(int64_t(Short(tag + 72))));
        }
        else
            StoreFloat(out + 16, Real(kMinusOne));  // there is no such kind any more
        Store32(ripple + 36, kNone);
    }
    Call(ctx, base, vertex_buffer_unlock, written);

    // Lets the chip copy new ones from one buffer into that with all
    const auto Prepare = [&] {
        Call(ctx, base, D3D_SetRenderState3bit, Load32(kDevice), 0u);
        Call(ctx, base, device_set_color_write_mask_0, Load32(kDevice), 15u);  // all colors
    };
    const auto CopyRipples = [&](uint32_t source, uint32_t shaderBuffer, uint32_t fetch, uint32_t at, double first, uint32_t howMany) {
        Call(ctx, base, vertex_buffer_use, shaderBuffer);
        Call(ctx, base, device_choose_own_shader, kShader, kCorners, 0u, kDefault);
        const uint32_t device = Load32(kDevice);
        Call(ctx, base, device_wait_and_set_texture, device, 0u, Load32(source + 4), 0u);
        Call(ctx, base, vertex_shader_set_rows, 130u, 1u, fetch);
        Call(ctx, base, vertex_shader_set_rows, 135u, 1u, Load32(kColorNumbers));
        StoreFloat(at, first);
        Call(ctx, base, vertex_shader_set_rows, 138u, 1u, at);
        StoreFloat(at, Real(kRipples));
        Call(ctx, base, vertex_shader_set_rows, 139u, 1u, at);
        Call(ctx, base, draw_shapes, 0u, 0u, howMany);
        Call(ctx, base, device_end_writing_memory, device, 0u, Load32(source + 4), 0u);
        Store32(kNext, (Load32(kNext) + howMany) & (kMostRipples - 1));
    };
    // The chip is told how much closer to draw only when it does not know it yet; that number stays on the stack, too
    constexpr uint32_t kReady = 2;
    if (Load32(kDepthWay) != kReady || Load8(kDepthIsReversed) != Load8(kDepthWasReversed))
        StoreFloat(leftover, Single(Real(kDepthBias) * (Load8(kDepthIsReversed) != 0 ? Real(kMinusOne) : one)));
    DrawCloser(ctx, base);
    Prepare();
    const uint32_t which = Load32(kWhich), other = Other();
    if (const uint32_t waiting = Load32(kNewCounts + other * 4); waiting != 0)
    {
        const uint32_t source = kNewBuffers + which * 8;
        Store32(kNewCounts + which * 4, waiting);
        const uint32_t sourceData = Call(ctx, base, vertex_buffer_lock, source);
        Call(ctx, base, vertex_buffer_unlock, source);
        PutFetch(fetchNew, sourceData);
        CopyRipples(source, kNewBuffers + other * 8, fetchNew, scratch, zero, waiting);
    }
    Call(ctx, base, rasterizer_set_depth_mode, 2u);
    Prepare();
    if (Load32(kBufferData) == 0)
    {
        // The first time: make the buffer
        Store32(kBufferData, Call(ctx, base, vertex_buffer_lock, kRippleCorners));
        Call(ctx, base, vertex_buffer_unlock, kRippleCorners);
    }
    PutFetch(fetchAll, Load32(kBufferData));
    if (const uint32_t now = Load32(kWhich), waiting = Load32(kNewCounts + now * 4); waiting != 0)
    {
        Store64(leftover2, Load32(kNext));
        CopyRipples(kRippleCorners, kNewBuffers + now * 8, fetchAll, scratch + 4, Single(double(Load32(kNext))), waiting);
    }
    Store32(kWhich, Other());
    return ctx.r3.u32;
})

// Draws one part of a mesh that is water. The chip divides its triangles into smaller ones, so that it can make waves.
//   In:  r3 the model; r4 which mesh, 76 bytes each {.., +4 its parts, 16 bytes each, .., +24, +26, +36, +38 its corners, +42 its
//        triangles, +68 how many were there before}; r5 which part {the material, .., +6 how many corners, .., +13 bits: 8 water}; r6 the
//        way: 3 and 4 draw it, 15 prepares it; r7 the materials, 36 bytes each
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8244C3A8, water_draw_part, {
    constexpr uint32_t kIsWater = 8, kCorners = 18, kPlain = 3, kWithoutList = 4, kPrepares = 15, kShadow = 6;
    constexpr uint32_t kMovedBy = 0x82825D74;                           // two numbers
    constexpr uint32_t kFineness = 0x82022850, kAngles = 0x820254A0;    // 10; {6.28, 0.017, 0.0001}
    constexpr uint32_t kMostDivided = 0x82022BBC;  // the last one: 15
    constexpr uint32_t kShape = 0x827372F8,
        kShapes = 0x82021388;       // how the chip divides them; {corners for each triangle, +4 and more}
    const uint32_t model = ctx.r3.u32, which = ctx.r5.u32, way = ctx.r6.u32, materials = ctx.r7.u32;
    const uint32_t mesh = Load32(model + 8) + ctx.r4.u32 * 76, part = Load32(mesh + 4) + which * 16, before = Load32(mesh + 68) + which * 2;
    // Only water, and only if it has a material
    if ((Load8(part + 13) & kIsWater) == 0)
        return model;
    const auto Material = [&] { return Load32(materials + uint32_t(Short(part)) * 36 + 12); };
    if (Material() == kNone)
        return model;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 160);
    if (way != kShadow)
        // All four kinds of facts about the corners
        for (uint32_t corners : {24u, 36u, 38u, 26u})
            Call(ctx, base, vertex_buffer_use, Call(ctx, base, geometry_get_vertex_buffer, model, uint32_t(Load16(mesh + corners))));
    const uint32_t kind = Load8(mesh + 47), material = Material();
    if (!True(Call(ctx, base, material_choose, material, TagData(material), kCorners, kind, way, 0u)))
        return ctx.r3.u32;
    // The number of the first triangle. The other three numbers of the row are what was in this memory before
    const uint32_t first = frame.Address(64);
    StoreFloat(first, Single(double(Load16(before) / 3)));
    PutVertexRow(131, first);

    // Works out how fine each triangle has to be: writes one number for each into the list of the mesh. The chip reads the old list as if it were a
    // list of corners
    if (way == kPrepares)
    {
        const uint32_t fetch = frame.Address(48), moved = frame.Address(16), device = Load32(kDevice);
        const uint32_t buffer = Load32(Call(ctx, base, geometry_get_index_buffer, model, uint32_t(Load16(mesh + 42))) + 4);
        Call(ctx, base, device_wait_and_set_texture, device, 0u, buffer, 0u);
        const uint32_t leftover = Load32(fetch + 8) & 0xC0F8, size = Load32(buffer + 28), data = Load32(buffer + 24);
        // Describe that list for the shader, in the form of the chip
        Store32(fetch + 4, 0x4B000000);
        Store32(fetch + 12, (size >> 2 & 0x7FFFFF) | 0x4B000000);
        Store32(fetch + 8, leftover | 0x4B072402);
        Store32(fetch, ((((data >> 20) + 512) & 0x1000) + (data & 0x1FFFFFFC)) >> 2 | 0x40000000);
        const uint32_t camera = Load32(kViewNow) + 332;
        PutVertexRow(130, fetch);
        PutVertexRow(135, Load32(kColorNumbers));
        PutVertexRow(132, camera);
        Call(ctx, base, vertex_shader_set_rows, 133u, 1u, camera + 12);
        StoreFloat(moved, Real(kMovedBy));
        StoreFloat(moved + 4, Real(kMovedBy + 4));
        StoreFloat(moved + 12, Real(kZero));
        StoreFloat(moved + 8, Real(kZero));
        Call(ctx, base, vertex_shader_set_rows, 134u, 1u, moved);
        Call(ctx, base, draw_shapes, 0u, 0u, uint32_t(Load16(part + 6) / 3));
        Call(ctx, base, device_end_writing_memory, device, 0u, buffer, 0u);
        return ctx.r3.u32;
    }
    if (way != kPlain && way != kWithoutList)
        return ctx.r3.u32;

    {
        const uint32_t device = Load32(kDevice);
        StoreFloat(device + 4048, Real(kFineness));
        for (uint32_t i = 0; i < 12; i += 4)
            StoreFloat(device + 4052 + i, Real(kAngles + i));
        Store64(device, Load64(device) | 0x40000000);
    }
    // For a few seconds after something happened, it looks different
    const uint32_t shines = frame.Address(0), other = frame.Address(4), fineness = frame.Address(8), draw = frame.Address(16);
    const uint32_t since = Load8(kWaterHasRipples) != 0 ? Load32(kWaterMovedSince) : kNone;
    const bool isRecent = since != kNone && int32_t(Load32(TlsSlot(ctx, kGameTime) + 12) - since) < 300;
    Store32(shines, isRecent ? 1 : 0);
    Call(ctx, base, D3D_SetShaderConstantB, Load32(kDevice), 101u, shines, 1u);
    Call(ctx, base, device_set_bool_constants, Load32(kDevice), 101u, shines, 1u);
    if (Load32(shines) != 0)
    {
        Call(ctx, base, texture_choose_surface, 1u, 57u);
        Call(ctx, base, texture_choose_surface, 21u, 57u);
    }
    Store32(other, Load8(kWaterIsFine));
    Call(ctx, base, D3D_SetShaderConstantB, Load32(kDevice), 102u, other, 1u);
    if (way == kWithoutList)
        return Call(ctx, base, draw_shapes, 3u, uint32_t(Load16(before)), uint32_t(Load16(part + 6) / 3));

    // Divided into smaller triangles, as a list says for each
    const uint32_t list = Call(ctx, base, geometry_get_index_buffer, model, uint32_t(Load16(mesh + 42)));
    // Tell the chip how it divides them
    Call(ctx, base, D3DDevice_SetRenderState_TessellationMode, Load32(kDevice), 2u);
    StoreFloat(fineness, Real(kMostDivided));
    StoreFloat(draw, Real(kOne));
    Call(ctx, base, D3DDevice_SetRenderState_MaxTessellationLevel, Load32(kDevice), Load32(fineness));
    Call(ctx, base, D3DDevice_SetRenderState_MinTessellationLevel, Load32(kDevice), Load32(draw));
    // Where the list for this part begins
    const uint32_t triangles = Load16(part + 6) / 3, start = Load16(before), buffer = Load32(list + 4);
    Call(ctx, base, sub_825F17F0, triangles * 12, 0u, 6u, 0u, 0u, draw);
    Call(ctx, base, XGOffsetResourceAddress, draw, Load32(buffer + 24) + start * 4);
    Call(ctx, base, device_change_block, Load32(kDevice), draw);
    const uint32_t shape = Load32(kShape), corners = Load32(kShapes + shape * 8) * triangles + Load32(kShapes + 4 + shape * 8);
    Call(ctx, base, D3DDevice_DrawIndexedTessellatedVertices, Load32(kDevice), shape, 0u, 0u, corners);
    return Call(ctx, base, device_change_block, Load32(kDevice), 0u);
})

// Gets the graphics chip ready to draw with a material: its shaders, how it is mixed with what is there, its pictures and numbers.
//   In:  r3 the material {.., +44 how it is made, +52 bits, +56 a color}; r4 and r5 which corners; r6 the way of drawing; r7 1: only the
//        pixel shader
//   Out: r3 = 1 if it can be drawn in this way
// (name unconfirmed)
H3_REPLACE_INT(8244E660, material_prepare, {
    constexpr uint32_t kDepthOnly = 1, kShadow = 10, kAdds = 9, kAddsToo = 17, kOwnBlending = 12;
    const uint32_t material = ctx.r3.u32, corners = ctx.r4.u32, cornersToo = ctx.r5.u32, way = ctx.r6.u32;
    const bool onlyPixels = True(ctx.r7.u32);
    if (material == 0)
        return 0;
    const uint32_t making = Load32(material + 44);
    if (Load32(making + 12) == kNone)
        return 0;
    const uint32_t recipe = TagData(Load32(making + 12));
    GuestFrame frame(ctx, base, 176);
    if (!onlyPixels && way != kDepthOnly && way != kShadow)
    {
        // The color of the light
        const uint32_t bits = Load16(material + 52);
        if ((bits & 2) != 0)
            Call(ctx, base, screen_choose_colors, Load32(material + 56));
        else if ((bits & 1) != 0)
            Call(ctx, base, shader_constants_reset_fog);
        else if (Load32(kAirNow) != kUsual)
        {
            Store32(kAirNow, kUsual);
            Call(ctx, base, shader_set_atmosphere, kAirSettings, 1u, 1u);
        }
    }
    // Can it be drawn in this way at all?
    if ((Load32(recipe + 32) & ShiftBit(way)) == 0 || Load32(recipe + 28) == kNone || Load32(recipe + 12) == kNone)
        return 0;
    const uint32_t row = WayRow(recipe, way), things = Load32(recipe + 64);
    const uint32_t textures = Load32(making + 20), rows = Load32(making + 32), numbers = Load32(making + 44);
    const uint32_t switches = Load32(making + 52);
    uint32_t result;
    // Choose the programs of the chip
    if (onlyPixels)
    {
        const uint32_t shader = Call(ctx, base, shader_find_part, material, way);
        if (shader != 0)
            Call(ctx, base, device_set_pixel_shader, Load32(kDevice), Load32(shader + 76));
        result = shader != 0 ? 1 : 0;
    }
    else
        result = Call(ctx, base, material_choose_programs, material, corners, cornersToo, way);
    if (!True(result))
        return result;

    // How is it mixed with what is there?
    if (way == kAdds || way == kAddsToo)
    {
        if (Load32(kBlendWay) != 1)
        {
            const uint32_t device = Load32(kDevice);
            Store32(kBlendWay, 1);
            Call(ctx, base, device_set_blend_enable, device, 1u);
            Call(ctx, base, device_set_blend_operation, device, 0u);
            Call(ctx, base, device_set_source_blend, device, 1u);
            Call(ctx, base, device_set_destination_blend, device, 1u);
        }
    }
    else if (way != kOwnBlending && Load8(kKeepsBlending) == 0)
        if (const uint32_t blending = Load32(making + 104); blending != Load32(kBlendWay))
        {
            Store32(kBlendWay, blending);
            Call(ctx, base, device_set_mixing, Load32(kDevice), blending);
        }
    Call(ctx, base, material_set_game_values, material, way, 1u, 0u);

    const uint32_t isOn = frame.Address(0), picture = frame.Address(4), loop = frame.Address(16);
    for (uint32_t i = 0; i < Count(row); ++i)
    {
        // A picture {.., +12 the bitmap, +16 which one of it, +18 what happens at its edges, +19 how it is made smooth, +20 made while the
        // game runs}
        const uint32_t thing = Thing(things, row, i), used = textures + Load8(thing + 2) * 24;
        const uint32_t slot = Load16(thing) + ((Load8(thing + 3) & 1) != 0 ? 20 : 0), edges = Load8(used + 18);
        Call(ctx, base, device_set_texture_clamp, slot, edges & 15, edges >> 4, edges & 15);
        Call(ctx, base, texture_set_edge_mode, slot, uint32_t(Load8(used + 19)));
        // A picture that the game itself has drawn, such as a shadow?
        if (True(Call(ctx, base, material_choose_drawn_picture, 0u, slot, uint32_t(Load8(used + 20)))))
            continue;
        if (const uint32_t bitmap = Load32(used + 12); bitmap != kNone)
            Call(ctx, base, device_choose_bitmap, slot, bitmap, PictureNumber(used, bitmap));
        else if (Load8(used + 20) != 0)
            Call(ctx, base, device_choose_texture, slot, Call(ctx, base, bitmap_reference_get_image_texture, picture, UsualPictures(), 0u));
    }
    // Rows of numbers for the pixel shader
    for (uint32_t i = 0; i < Count(row + 8); ++i)
    {
        const uint32_t thing = Thing(things, row + 8, i);
        Call(ctx, base, shader_set_constants, uint32_t(Load16(thing)), 1u, rows + Load8(thing + 2) * 16);
    }
    for (uint32_t i = 0; i < Count(row + 10); ++i)
    {
        // How often the shader repeats something {how often, from, step, ..}
        const uint32_t thing = Thing(things, row + 10, i), repeats = Load32(numbers + Load8(thing + 2) * 4);
        Store32(loop + 4, 0);
        Store32(loop + 8, 1);
        Store32(loop + 12, 0);
        Store32(loop, repeats);
        Call(ctx, base, device_set_loop_constants, Load32(kDevice), uint32_t(Load16(thing)), loop, 1u);
    }
    // Rows of numbers for the vertex shader
    for (uint32_t i = 0; i < Count(row + 2); ++i)
    {
        const uint32_t thing = Thing(things, row + 2, i);
        Call(ctx, base, vertex_shader_set_rows, uint32_t(Load16(thing)), 1u, rows + Load8(thing + 2) * 16);
    }
    // Switches for the pixel shader
    for (uint32_t i = 0; i < Count(row + 12); ++i)
    {
        const uint32_t thing = Thing(things, row + 12, i);
        Store32(isOn, (ShiftBit(Load8(thing + 2)) & switches) != 0 ? 1 : 0);
        Call(ctx, base, device_set_bool_constants, Load32(kDevice), uint32_t(Load16(thing)), isOn, 1u);
    }
    return result;
})

// The same for a list of commands that is written once and drawn often: writes the pictures and numbers of a material into the settings of
// the chip that the list is recorded with. Numbers that change from one time to the next are noted, so that they can be put in later.
//   In:  r4 the list {.., +12 bits: 0 to 7 how many rows are noted, 23 to 25 it can't have any}; r6 how the material is made; r7 its
//        recipe; r8 and r9 which rows of the vertex and the pixel shader change {one bit for four rows, +8 one bit for each that is noted
//        already}; r10 which pictures are there already, one bit each; on the stack the way of drawing
//   Out: r3 = 1 if there was room for everything
// (name unconfirmed)
H3_REPLACE_INT(82457BA0, material_record, {
    constexpr uint32_t kNotedRows = kShaderRecords + 0x1B000, kNotedPlaces = kShaderRecords + 0x2B000, kNotedCount = kShaderRecords + 0x2F000;
    constexpr uint32_t kMostNoted = 4096, kSmoothing = 0x8273A278;
    constexpr uint32_t kGamePictures = 0x82025088;  // 20 bytes for each such picture {1 if it can be recorded, ..}
    const uint32_t list = ctx.r4.u32, making = ctx.r6.u32, recipe = ctx.r7.u32, vertexChanging = ctx.r8.u32, pixelChanging = ctx.r9.u32;
    const uint32_t known = ctx.r10.u32, way = Load32(ctx.r1.u32 + 84);  // the ninth value is on our caller's stack
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 176);
    const uint32_t row = WayRow(recipe, way), things = Load32(recipe + 64);
    const uint32_t textures = Load32(making + 20), rows = Load32(making + 32), picture = frame.Address(8), pictureToo = frame.Address(12);
    bool fits = true;
    // A place for the note where a picture's address must be put in. 0: there is none
    const auto NewNote = [&] {
        const uint32_t note = Call(ctx, base, slot_table_allocate, kShaderRecords, list);
        fits &= note != 0;
        return note;
    };
    const auto ShiftedBit = [](uint32_t by) { return (by & 127) > 63 ? 0 : uint64_t(1) << 63 >> (by & 127); };
    // How smooth it is, 0 to 3
    const auto PutSmoothing = [&](uint32_t slot) {
        const uint32_t smoothing = Load32(kSmoothing);
        if (smoothing > 3)
            return;
        const uint32_t at = Load32(kPictureDevice) + slot * 24 + 1172;
        Store32(at, (Load32(at) & ~0x18u) | smoothing << 3);
    };

    // Pictures that are made while the game runs
    for (uint32_t i = 0; i < Count(row + 14); ++i)
    {
        const uint32_t thing = Thing(things, row + 14, i), which = Load8(thing + 2);
        // Not all of them can be recorded, because some are another one each time
        if (Load32(kGamePictures + which * 20) != 1)
            continue;
        const uint32_t note = NewNote();
        if (note == 0)
            continue;
        Call(ctx, base, texture_set_known_picture, Load32(kPictureDevice), note, uint32_t(Load8(thing + 2)), uint32_t(Load16(thing)));
        PutSmoothing(Load16(thing));
    }

    // The material's own pictures
    for (uint32_t i = 0; i < Count(row); ++i)
    {
        const uint32_t thing = Thing(things, row, i), used = textures + Load8(thing + 2) * 24;
        if ((ShiftBit(Load16(thing)) & Load32(known)) != 0)
            continue;
        const uint32_t slot = Load16(thing) + ((Load8(thing + 3) & 1) != 0 ? 20 : 0), edges = Load8(used + 18);
        {
            // What happens at its edges, for each of its three directions
            const uint32_t recorder = Load32(kPictureDevice), setting = recorder + 1152 + slot * 24;
            const uint32_t across = Load32(kClampModes + (edges & 15) * 4), down = Load32(kClampModes + (edges >> 4) * 4);
            uint32_t word = Load32(setting);
            word = (word & ~0x1C00u) | (across << 10 & 0x1C00);
            word = (word & ~0xE000u) | (down << 13 & 0xE000);
            word = (word & ~0x70000u) | (across << 16 & 0x70000);
            Store32(setting, word);
            Store64(recorder + 24, Load64(recorder + 24) | ShiftedBit(slot + 32));
        }
        if (const uint32_t mode = Load8(used + 19); mode <= 7)
            Call(ctx, base, texture_set_filter_mode, Load32(kPictureDevice), slot, mode, mode);
        if (!True(Call(ctx, base, material_choose_drawn_picture, Load32(kPictureDevice), slot, uint32_t(Load8(used + 20)))))
        {
            if (const uint32_t bitmap = Load32(used + 12); bitmap != kNone)
            {
                const uint32_t number = PictureNumber(used, bitmap);
                if (const uint32_t note = NewNote(); note != 0)
                    Call(ctx, base, device_set_bitmap, Load32(kPictureDevice), note, slot, Load32(used + 12), number);
            }
            else if (Load8(used + 20) != 0)
            {
                const uint32_t usual = Load32(UsualPictures() + 4);
                Store32(picture, kNone);
                if (const uint32_t note = NewNote(); note != 0)
                {
                    Call(ctx, base, bitmap_get_image_texture, Load32(usual + 16), 0u, picture, pictureToo, note);
                    Call(ctx, base, device_set_texture_from, Load32(kPictureDevice), slot, picture);
                }
            }
        }
        PutSmoothing(slot);
    }

    // Rows of numbers. Those that don't change are written into the settings; the others are noted, if the list can have such notes
    const bool canNote = (Load32(list + 12) & 0x03800000) == 0;
    const auto PutRows = [&](uint32_t at, uint32_t changing, uint32_t values, uint32_t group, uint32_t firstPlace) {
        const uint32_t count = Count(at);
        const uint64_t changes = count != 0 ? Load64(changing) : 0;
        for (uint32_t i = 0; i < count; ++i)
        {
            const uint32_t thing = Thing(things, at, i), number = Load16(thing), from = rows + Load8(thing + 2) * 16, fourth = number >> 2;
            if ((fourth & 127) > 63 || (changes >> (fourth & 127) & 1) == 0)
            {
                const uint32_t recorder = Load32(kPictureDevice);
                for (uint32_t j = 0; j < 16; j += 4)
                    StoreFloat(recorder + values + number * 16 + j, Real(from + j));
                Store64(recorder + group, Load64(recorder + group) | ShiftedBit(fourth));
                continue;
            }
            if (!canNote || (Load64(changing + 8 + number / 64 * 8) >> (number % 64) & 1) != 0)
                continue;
            const uint32_t noted = Load32(kNotedCount);
            if (int32_t(noted) < int32_t(kMostNoted))
                Store32(kNotedCount, noted + 1);
            if (int32_t(noted) >= int32_t(kMostNoted) || noted == kNone)
            {
                fits = false;
                continue;
            }
            Store8(list + 15, Load32(list + 12) + 1);
            // The list counts its notes, too, in the lowest byte of its bits
            Copy(kNotedRows + noted * 16, from, 16);
            Store32(kNotedPlaces + noted * 4, number + firstPlace);
        }
    };
    PutRows(row + 8, pixelChanging, 6016, 8, 256);
    PutRows(row + 2, vertexChanging, 1920, 0, 0);
    return fits ? 1 : 0;
})
