// Effects: laying the pieces of a mark on a surface, trails of beams, and making the parts of an effect (objects, sounds, lights, damage);
// and changing to another part of the level, with a film scene and the texts that are shown in it.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "cseries/vectors.h"
#include "game/game_state_layout.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/simulation_kinds.h"
#include "types/variables_drawing.h"
#include "types/variables_levels.h"
#include "types/variables_objects.h"

#include <atomic>
#include <bit>
#include <cmath>
#include <cstdint>

namespace simulation = h3::native::simulation;  // how this console works together with others

PPC_EXTERN_FUNC(__imp__XNotifyDelayUI);
H3_GAME_FUNCTION(820807A0, game_is_playback);
H3_GAME_FUNCTION(82084740, data_iterator_next);
H3_GAME_FUNCTION(82085528, datum_delete);
H3_GAME_FUNCTION(82098C90, game_pow);  // pow
H3_GAME_FUNCTION(820995C8, vector3d_from_angles);
H3_GAME_FUNCTION(8209B308, vector3d_normalize);
H3_GAME_FUNCTION(8209FB10, matrix4x3_inverse_transform_point);
H3_GAME_FUNCTION(820AAE70, datum_new);
H3_GAME_FUNCTION(820AC748, object_try_and_get_and_verify_type);
H3_GAME_FUNCTION(820D04C8, data_next_handle);
H3_GAME_FUNCTION(820ED598, matrix4x3_transform_vector);
H3_GAME_FUNCTION(820F4318, object_placement_data_initialize);
H3_GAME_FUNCTION(820F67E8, any_user_is_within);
H3_GAME_FUNCTION(820F8248, node_rotation_from_direction);
H3_GAME_FUNCTION(820F83A8, sound_start_at_place);
H3_GAME_FUNCTION(820FC560, object_delete);
H3_GAME_FUNCTION(820FCAA0, object_recycling_candidate_set);
H3_GAME_FUNCTION(820FD160, sound_play_impulse);
H3_GAME_FUNCTION(82103118, object_iterator_next);
H3_GAME_FUNCTION(82116310, hit_notes_make_effects);
H3_GAME_FUNCTION(8212B898, vector3d_is_unit);
H3_GAME_FUNCTION(82148518, screen_get_sure_area);
H3_GAME_FUNCTION(8214B438, particle_system_end_places);
H3_GAME_FUNCTION(82189688, font_get);
H3_GAME_FUNCTION(821898A0, scissor_set_rectangle);
H3_GAME_FUNCTION(82189960, font_lock_holder_create);
H3_GAME_FUNCTION(82189A10, text_draw);
H3_GAME_FUNCTION(8218A350, text_get_size);
H3_GAME_FUNCTION(8218B400, text_draw_all);
H3_GAME_FUNCTION(8218EA38, font_lock_release);  // gives the lock back
H3_GAME_FUNCTION(82191810, render_set_color);
H3_GAME_FUNCTION(82192118, render_object_list_constructor);
H3_GAME_FUNCTION(821B9F00, water_find_at);
H3_GAME_FUNCTION(821BFA40, text_list_read);
H3_GAME_FUNCTION(821BFE40, wide_string_copy_256);
H3_GAME_FUNCTION(821EBB00, wide_text_get_length);
H3_GAME_FUNCTION(821EC7B0, data_next_index);
H3_GAME_FUNCTION(821ECD58, plane_transform);
H3_GAME_FUNCTION(821F6EA0, direction_random_within);
H3_GAME_FUNCTION(8222DFF0, cone_initialize);
H3_GAME_FUNCTION(8222E0A8, mark_bend_around_edge);
H3_GAME_FUNCTION(82230B68, corner_pack_directions);
H3_GAME_FUNCTION(82230D40, decal_make_corners);
H3_GAME_FUNCTION(82231038, mark_cut_surfaces);
H3_GAME_FUNCTION(82232C40, contrail_try_and_get);
H3_GAME_FUNCTION(822349B8, effect_delete);
H3_GAME_FUNCTION(82234E78, random_real_in_range);
H3_GAME_FUNCTION(82234F10, effect_random_range);
H3_GAME_FUNCTION(82234FB0, random_unit_vector);
H3_GAME_FUNCTION(82235058, effect_random_velocity);
H3_GAME_FUNCTION(82236D90, effect_request_contrail_place);
H3_GAME_FUNCTION(822374E8, effect_request_light_volume_place);
H3_GAME_FUNCTION(82237860, effect_request_beam_place);
H3_GAME_FUNCTION(82237F70, effect_request_decal);
H3_GAME_FUNCTION(82239C80, transform_matrix_build);
H3_GAME_FUNCTION(82239CE8, particle_get_matrix);
H3_GAME_FUNCTION(8223AEB0, effect_location_next);
H3_GAME_FUNCTION(8223D748, screen_effect_new);
H3_GAME_FUNCTION(8223E908, blend_start_mode_1);
H3_GAME_FUNCTION(8223F728, film_scene_end);
H3_GAME_FUNCTION(822400C8, players_are_blocked);
H3_GAME_FUNCTION(822402A0, screen_get_letterbox);
H3_GAME_FUNCTION(82240EA0, team_object_clear);
H3_GAME_FUNCTION(82240FE8, film_scene_forget);
H3_GAME_FUNCTION(822902F8, color_argb_set_clamped);
H3_GAME_FUNCTION(822B4770, particles_delete_of_gone_things);
H3_GAME_FUNCTION(822B6638, light_volume_free);
H3_GAME_FUNCTION(822B6700, light_volume_part_free);
H3_GAME_FUNCTION(822B6C58, effect_event_add_beam);
H3_GAME_FUNCTION(822B71B8, beam_systems_delete);
H3_GAME_FUNCTION(822B7420, beams_delete);
H3_GAME_FUNCTION(822B94C0, cinematic_lights_destroy);
H3_GAME_FUNCTION(82318F30, object_description_begin);
H3_GAME_FUNCTION(823195B0, object_new);
H3_GAME_FUNCTION(823336A0, light_new);
H3_GAME_FUNCTION(82336BC0, damage_area);
H3_GAME_FUNCTION(8233E100, contact_batch_add);
H3_GAME_FUNCTION(823A9430, object_may_be_made_here);
H3_GAME_FUNCTION(823AA190, game_mode_objects_attach);
H3_GAME_FUNCTION(824470D0, video_mode_get);
H3_GAME_FUNCTION(8244AD78, water_ripple_add);
H3_GAME_FUNCTION(824639D8, light_volume_gpu_free);
H3_GAME_FUNCTION(824649C8, beam_gpu_delete);
H3_GAME_FUNCTION(8246EDF0, console_messages_choose_place);
H3_GAME_FUNCTION(824878C8, script_menu_end);
H3_GAME_FUNCTION(824FA480, swarm_spawner_new_for_effect);
H3_GAME_FUNCTION(8258E090, memory_copy);  // memcpy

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

    constexpr uint32_t kNoDirection = 0x8203AA90;

    using namespace h3::native::cseries::vectors;

    // Three products added up. The console rounds after each step, so the order counts
    double Sum(double a1, double a2, double b1, double b2, double c1, double c2)
    {
        return Single(c1 * c2 + Single(b1 * b2 + Single(a1 * a2)));
    }
    Vector Scaled(const Vector& v, double by) { return {Single(v.x * by), Single(v.y * by), Single(v.z * by)}; }
    Vector Difference(const Vector& a, const Vector& b) { return {Single(a.x - b.x), Single(a.y - b.y), Single(a.z - b.z)}; }
    // Gives it the length 1, if it has one
    Vector WithLengthOne(const Vector& v, double squared)
    {
        const double length = Single(std::sqrt(squared));
        return std::fabs(length) < Real(kAlmostNothing) ? v : Scaled(v, Single(Real(kOne) / length));
    }

    // The game's own: gives a vector in memory the length 1, and says how long it was
    double Normalize(PPCContext& ctx, uint8_t* base, uint32_t vector)
    {
        Call(ctx, base, vector3d_normalize, vector);
        return ctx.f1.f64;
    }

    // Mixes the parts of v with three rows of a matrix. The console rounds after each step, so the order counts
    double Row(const Vector& v, uint32_t row) { return Sum(v.z, Real(row + 8), v.y, Real(row + 4), v.x, Real(row)); }
    double LastRow(const Vector& v, uint32_t row) { return Sum(v.x, Real(row), v.z, Real(row + 8), v.y, Real(row + 4)); }

    // The mark that a piece belongs to, and what its tag says about this layer
    uint32_t MarkOf(const PPCContext& ctx, uint32_t piece) { return TlsElement(ctx, tls::kDecalSystems, Load32(piece + 8), 80); }
    uint32_t LayerOf(const PPCContext& ctx, uint32_t piece)
    {
        return Load32(TagData(Load32(MarkOf(ctx, piece) + 4)) + 24) + Load32(piece + 4) * 116;
    }
    // Is this number in a list of bits?
    bool HasBit(uint32_t bits, uint32_t index)
    {
        return (Load32(bits + ((index & 0xFFFF) >> 5) * 4) & ShiftBit(index & 31)) != 0;
    }
}

// Lays one piece of a mark on one of the surfaces that were found around it.
//   In:  r3 the piece {.., +4 which layer, +8 the mark, .., +28 bits}; r4 where its corners and triangles are collected {.., +0x9800 how
//        many corners, +0x9804 how many triangles}; r5 the part to make {the thing it is on, or 0, +4 the surface that was found, +8 (byte)
//        a bit of the thing, .., +12 the first corner, +16 how many, +20 the first triangle, +24 how many}; r6 (byte) 1: also give the new
//        corners their light
//   Out: r3 = 1 if it worked
// (name unconfirmed)
H3_REPLACE_INT(82231550, mark_piece_lay_on_surface, {
    constexpr uint32_t kIsThing = 3, kHasLight = 2, kDegrees = 0x82024FD4;
    const uint32_t piece = ctx.r3.u32, buffer = ctx.r4.u32, part = ctx.r5.u32;
    const bool withLight = True(ctx.r6.u32);
    const uint32_t cornersAt = buffer + 0x9800, trianglesAt = buffer + 0x9804;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 16144);
    const uint32_t mark = MarkOf(ctx, piece), layer = LayerOf(ctx, piece), hit = Load32(part + 4);
    // This part's corners and triangles begin where the last one's have ended
    Store32(part + 12, Load32(cornersAt));
    Store32(part + 20, Load32(trianglesAt));
    // Which way the mark stands
    const uint32_t stands = frame.Address(0);
    Call(ctx, base, memory_copy, stands, mark + 24, 52u);
    // The surface {the plane, +16 a material or -1, .., then lists that the called functions fill}
    const uint32_t surface = frame.Address(64), edge = frame.Address(96), normal = edge + 12, point = edge + 24, along = edge + 36;
    for (uint32_t i = 0; i < 128; ++i)
        Store32(frame.Address(212 + i * 124), 0);
    Store32(part, 0);
    Store8(part + 8, 0);
    const bool isThing = Load32(hit) == kIsThing;
    // Its plane, the edge that was hit, and the point where the mark is
    Copy(surface, hit + 36, 16);
    Store32(surface + 16, kNone);
    Store8(surface + 20, 1);
    Store32(surface + 24, 1);
    Store32(surface + 28, kNone);
    Store32(edge, Load32(hit + 72));
    Store32(edge + 8, Load32(hit + 80));
    Copy(normal, hit + 36, 12);
    Copy(point, hit + 8, 12);
    if (isThing)
    {
        // On a thing of the level, everything is meant as seen from that thing
        const uint32_t level = TagData(Load32(Load32(Load32(kScenario) + 24) + Load32(hit + 72) * 108 + 12));
        const uint32_t thing = Load32(level + 436) + Load32(hit + 56) * 120, left = thing + 16, up = thing + 28;
        Store32(part, thing);
        Store8(part + 8, Load16(thing + 54) >> 4 & 1);
        StoreFloat(stands, Single(Real(kOne) / Real(thing)));
        Store32(surface + 16, uint32_t(Short(thing + 52)));
        Call(ctx, base, matrix4x3_inverse_transform_point, thing, stands + 40, stands + 40);
        for (const uint32_t axis : {stands + 28, stands + 4})
        {
            const Vector v = ReadVector(axis);
            WriteVector(axis, {Row(v, thing + 4), Row(v, left), LastRow(v, up)});
        }
        Call(ctx, base, matrix4x3_inverse_transform_point, thing, point, point);
        const Vector v = ReadVector(normal);
        const double x = Sum(v.y, Real(thing + 8), v.x, Real(thing + 4), v.z, Real(thing + 12));
        WriteVector(normal, {x, Row(v, left), LastRow(v, up)});
        Normalize(ctx, base, normal);
        Call(ctx, base, plane_transform, thing, surface, surface);
        Normalize(ctx, base, surface);
    }
    // An edge in the surface, at a right angle to where the mark looks
    WriteVector(along, Cross(ReadVector(stands + 4), ReadVector(normal)));
    Normalize(ctx, base, along);
    if (!True(Call(ctx, base, vector3d_is_unit, along)))
    {
        WriteVector(along, Cross(ReadVector(stands + 28), ReadVector(normal)));
        Normalize(ctx, base, along);
    }
    // Bends the mark into the surface, then cuts it at the surface's edges
    const uint32_t bits = Load32(mark + 12), bent = frame.Address(144);
    const uint32_t isMirrored = (bits >> 2 ^ bits >> 1) & 1;
    // The two angles come from the tag, in degrees
    ctx.f2.f64 = Single(Real(layer + 96) * Real(kDegrees));
    ctx.f1.f64 = Single(Real(layer + 100) * Real(kDegrees));
    Call(ctx, base, cone_initialize, bent, stands, ctx.r5.u32, ctx.r6.u32, isMirrored);
    uint32_t works = 1;
    if (True(Call(ctx, base, mark_bend_around_edge, bent, edge)))
    {
        works = Call(ctx, base, mark_cut_surfaces, piece, buffer, frame.Address(80));
        if (True(works) && Load8(surface + 20) != 0 && withLight)
        {
            Store32(piece + 28, Load32(piece + 28) | kHasLight);
            Call(ctx, base, decal_make_corners, piece, surface, Load32(part), bent);
            Store32(cornersAt, Load32(part + 12));
            Store32(trianglesAt, Load32(part + 20));
        }
    }
    // How many of each have been added
    Store32(part + 16, Load32(cornersAt) - Load32(part + 12));
    Store32(part + 24, Load32(trianglesAt) - Load32(part + 20));
    return works;
})

// Copies the finished corners and triangles of a mark's piece to where they are drawn from: places, places in the picture, and the
// directions that the light needs, mixed from all triangles that meet at a corner.
//   In:  r3 the piece; r4 the corners to write, 32 bytes each; r5 the triangles to write, 16 bits for each corner; r6 where all was
//        collected; r7 which part {a matrix, or 0, .., +8 (byte) 1: always with directions, .., +28 the first corner, +32 how many, +36 the
//        first triangle's corner, +40 how many}
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82231C70, mark_piece_write_corners, {
    constexpr uint32_t kAlways = 0x828C29CD, kCornerSize = 32, kFaceSize = 36, kNoCorner = 0xFFFF;
    // In the buffer: numbers of faces, 16 bits each; for each corner {(16 bits) the first of these numbers, +2 how many}; and more
    constexpr uint32_t kFaceNumbers = 19464 * 2, kCorners = 10759 * 4, kTriangles = 18432 * 2, kNewNumbers = 20494 * 2;
    const uint32_t piece = ctx.r3.u32, corners = ctx.r4.u32, triangles = ctx.r5.u32, buffer = ctx.r6.u32, part = ctx.r7.u32;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 160);
    const uint32_t layer = LayerOf(ctx, piece), first = Load32(part + 28);
    const bool always = first < first + Load32(part + 32) && Load8(kAlways) != 0;
    for (uint32_t i = first; i < Load32(part + 28) + Load32(part + 32); ++i)
    {
        // 32 bytes for each corner: where it is, its place in the picture, then the packed directions
        const uint32_t to = corners + i * kCornerSize, faces = buffer + kCorners + i * 4;
        // A face {where its place is, +4 place in the picture, +12 two directions}
        const auto Face = [&](uint32_t number) {
            return buffer + Load16(buffer + kFaceNumbers + ((Load16(faces) + number) & 0xFFFF) * 2) * kFaceSize;
        };
        ctx.r3.u64 = to;
        const uint32_t face = Face(0), matrix = Load32(part);
        const double u = Real(face + 4), v = Real(face + 8);
        StoreFloat(to + 12, u);
        StoreFloat(to + 16, v);
        const Vector place = ReadVector(Load32(face));
        if (matrix == 0)
            WriteVector(to, place);
        else
        {
            // Seen from the thing it is on: turned and moved by the thing's matrix
            const Vector p = Scaled(place, Real(matrix));
            const auto Axis = [&](uint32_t row) {
                const uint32_t m = matrix + row;
                return Single(Sum(Real(m + 16), p.y, Real(m + 28), p.z, Real(m + 4), p.x) + Real(m + 40));
            };
            StoreFloat(to, Axis(0));
            StoreFloat(to + 4, Axis(4));
            StoreFloat(to + 8, Axis(8));
        }
        // Only some layers need directions (bit 1 of the layer)
        const bool isWhole = always || Load8(part + 8) != 0;
        if ((Load32(layer + 4) & 2) == 0 && !isWhole)
            continue;
        // Add up the directions of all triangles that meet here, so that the light changes softly
        const uint32_t one = frame.Address(0), other = frame.Address(16);
        Copy(one, kNoDirection, 12);
        Copy(other, kNoDirection, 12);
        Vector sum = ReadVector(one), otherSum = ReadVector(other);
        const uint32_t count = Load16(faces + 2);
        for (uint32_t number = 0; number < count; ++number)
        {
            const uint32_t next = Face(number);
            const auto Add = [](Vector& to, uint32_t from) {
                to = {Single(Real(from) + to.x), Single(Real(from + 4) + to.y), Single(Real(from + 8) + to.z)};
            };
            Add(sum, next + 12);
            Add(otherSum, next + 24);
        }
        WriteVector(other, otherSum);
        WriteVector(one, WithLengthOne(sum, Sum(sum.x, sum.x, sum.z, sum.z, sum.y, sum.y)));
        Call(ctx, base, corner_pack_directions, to, Load32(part), one, other, isWhole ? 1u : 0u);
    }
    // The triangles, with the corners' new numbers
    for (uint32_t i = Load32(part + 36); i < Load32(part + 36) + Load32(part + 40); ++i)
    {
        const uint32_t corner = Load16(buffer + kTriangles + i * 2);
        // "No corner" ends a strip of triangles, and stays as it is
        Store16(triangles + i * 2, corner == kNoCorner ? kNoCorner : Load16(buffer + kNewNumbers + corner * 2));
    }
    return ctx.r3.u32;
})

// The game goes on in other parts of the level: ends all effects, sounds, trails and beams that are in parts which are no longer there.
//   In:  r3, r4 passed on; r5 which parts stay, one bit for each
//   Out: r3 = 0
// (name unconfirmed)
H3_REPLACE_INT(82233750, effects_end_in_gone_parts, {
    const uint32_t before = ctx.r3.u32, after = ctx.r4.u32, staying = ctx.r5.u32;
    GuestFrame frame(ctx, base, 128);
    Call(ctx, base, hit_notes_make_effects);
    const uint32_t entryAt = frame.Address(0), search = frame.Address(4);
    // First the effects themselves; without their tag they can't go on
    for (uint32_t effect = Call(ctx, base, data_next_handle, TlsSlot(ctx, tls::kEffects), kNone); effect != kNone;)
    {
        if (!HasBit(staying, Load32(TlsElement(ctx, tls::kEffects, effect, 156) + 8)))
            Call(ctx, base, effect_delete, effect, 1u);
        const uint32_t table = TlsSlot(ctx, tls::kEffects), next = Call(ctx, base, data_next_index, table, (effect + 1) & 0xFFFF);
        // A handle: the entry's own number above, which entry it is below
        effect = next == kNone ? kNone : uint32_t(Load16(Load32(table + 68) + Load32(table + 36) * next)) << 16 | next;
    }
    // Goes through a table, and calls `end` for each entry whose tag isn't there any more
    const auto ForGone = [&](uint32_t slot, uint32_t tagAt, auto end) {
        BeginTableSearch(search, TlsSlot(ctx, slot));
        while (true)
        {
            // Go through all entries of the table that are in use
            const uint32_t entry = Call(ctx, base, data_iterator_next, search);
            Store32(entryAt, entry);
            if (entry == 0)
                return;
            if (!HasBit(staying, Load32(entry + tagAt)))
                end(Load32(search + 4));
        }
    };
    const auto Delete = [&](uint32_t slot, uint32_t handle) { Call(ctx, base, datum_delete, TlsSlot(ctx, slot), handle); };
    // The particle systems that the processor moves, and their places
    ForGone(340, 12, [&](uint32_t handle) {
        Call(ctx, base, particle_system_end_places, TlsElement(ctx, tls::kParticleSystems, handle, 88));
        Delete(340, handle);
    });
    Call(ctx, base, particles_delete_of_gone_things, before, after, staying);
    // Trails and beams: a system, its parts, and the points of each part
    struct Kind
    {
        uint32_t systems, parts, partSize, points;
        PPCFunc *endFirst, *endSecond, *endPart;
    };
    const Kind kinds[] = {{400, 500, 44, 532, light_volume_gpu_free, light_volume_part_free, light_volume_free},
                          {404, 504, 48, 536, beam_gpu_delete, beams_delete, beam_systems_delete}};
    for (const Kind& kind : kinds)
        ForGone(kind.systems, 16, [&](uint32_t handle) {
            if (handle == kNone)
                return;
            const uint32_t system = TlsElement(ctx, kind.systems, handle, 44), part = Load32(system + 20);
            Store32(system + 20, kNone);
            if (part != kNone)
            {
                const uint32_t data = TlsElement(ctx, kind.parts, part, kind.partSize), point = Load32(data + 12);
                if (point != kNone)
                {
                    const uint32_t entry = TlsElement(ctx, kind.points, point, 52);
                    if (Load32(entry + 8) != kNone)
                        Call(ctx, base, kind.endFirst, Load32(entry + 8));
                    if (Load32(entry + 4) != kNone)
                        Call(ctx, base, kind.endSecond, Load32(entry + 4));
                    Delete(kind.points, point);
                }
                if (Load32(data + 4) != kNone)
                    Call(ctx, base, kind.endPart, Load32(data + 4));
                Delete(kind.parts, part);
            }
            Delete(kind.systems, handle);
        });
    return ctx.r3.u32;
})

// The step of a beam: puts its points where the effect's places are now, makes new points if there are more places, and takes away those
// that are too many.
//   In:  r3 the beam {.., +4 its effect, +8 (byte) which event, .., +12 which part of it, .., +20 its first point, .., +27 (byte), .., +32
//        and +36 two numbers of the effect}
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82237AF0, beam_update, {
    constexpr uint32_t kSettings = 0x8203E888, kPerUnit = 0x820009C4, kSamePlace = 181, kTwoPlaces = 0x200000;
    const uint32_t beam = ctx.r3.u32, handle = Load32(beam + 4);
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 320);
    // Is the effect still there? The upper half of a handle must be the number in the entry
    const auto FindEffect = [&]() -> uint32_t {
        const uint32_t table = TlsSlot(ctx, tls::kEffects);
        if (handle == kNone || int32_t(handle & 0xFFFF) >= int32_t(Load32(table + 56)))
            return 0;
        const uint32_t entry = Load32(table + 68) + Load32(table + 36) * (handle & 0xFFFF);
        const int32_t number = Short(entry);
        return number != 0 && number == int32_t(handle) >> 16 ? entry : 0;
    };
    // Its effect is over: the beam doesn't belong to anything any more
    const uint32_t effect = FindEffect();
    if (effect == 0)
    {
        Store32(beam + 4, kNone);
        return ctx.r3.u32;
    }
    if (Load8(effect + 32) == 0xFF)
        if (const uint32_t scene = TlsSlot(ctx, tls::kCinematics); scene == 0 || Load8(scene + 5) == 0)
            return ctx.r3.u32;  // only in film scenes
    if (Load32(effect + 68) != kNone && Call(ctx, base, contrail_try_and_get, Load32(effect + 68)) == 0)
        return ctx.r3.u32;
    const uint32_t tag = TagData(Load32(effect + 8));
    const uint32_t part = Load32(Load32(tag + 48) + Load8(beam + 8) * 68 + 36) + Load32(beam + 12) * 96, who = Load8(part + 11);
    // How large and how strong the effect is now, and whether it is seen in the first person view
    StoreFloat(beam + 32, Real(effect + 76));
    Store8(beam + 27, Load8(effect + 66) | Load8(effect + 65));
    StoreFloat(beam + 36, Real(effect + 80));
    // It goes from one place to another, or it has only one and a direction
    const int32_t begins = Short(part + 4), ends = Short(part + 6);
    if (begins == -1)
        return ctx.r3.u32;
    uint32_t point = Load32(beam + 20), last = kNone, whoAtEnd = who, to = kNone;
    const auto Place = [&](uint32_t place, uint32_t whose) { return Call(ctx, base, effect_location_next, effect, place, whose); };
    uint32_t from = Place(Load32(effect + 92 + uint32_t(begins) * 4), who);
    bool isFixed = false;
    if (ends != -1)
    {
        isFixed = Load32(Load32(tag + 36) + uint32_t(ends) * 12) == kSamePlace;
        if (isFixed)
            whoAtEnd = 0;
        if (!isFixed || (Load32(effect + 4) & kTwoPlaces) != 0)
            to = Place(Load32(effect + 92 + uint32_t(ends) * 4), whoAtEnd);
    }
    const uint32_t here = frame.Address(32), there = frame.Address(96), way = frame.Address(8);
    // One point for each pair of places
    while (from != kNone)
    {
        const uint32_t places = Load32(TlsSlot(ctx, tls::kEffectLocations) + 68);
        const uint32_t fromAt = places + (from & 0xFFFF) * 64, toAt = to == kNone ? 0 : places + (to & 0xFFFF) * 64;
        Call(ctx, base, particle_get_matrix, effect, part, fromAt, here);
        if (to != kNone)
            Call(ctx, base, particle_get_matrix, effect, part, toAt, there);
        if (point == kNone)
        {
            // A new point, with a random number of its own
            ctx.f1.f64 = Real(kZero);
            ctx.f2.f64 = Real(kOne);
            Call(ctx, base, random_real_in_range, kSettings, 0u, effect);
            const uint32_t random = uint32_t(ppc::Fctidz(Single(ctx.f1.f64 * Real(kPerUnit))));
            point = Call(ctx, base, effect_event_add_beam, beam, here, random);
        }
        if (point != kNone)
        {
            // {.., +4 the next one, .., +16 bits, +20 place, +32 direction, +44 how long}
            const uint32_t data = TlsElement(ctx, tls::kBeams, point, 48), which = Load16(fromAt + 2);
            Copy(data + 20, here + 40, 12);
            const bool isFirstPerson = which != 0xFFFF && (which & 0x8000) != 0;
            Store32(data + 16, isFirstPerson ? Load32(data + 16) | 1 : Load32(data + 16) & ~1u);
            if (to != kNone)
            {
                WriteVector(way, Difference(ReadVector(there + 40), ReadVector(here + 40)));
                StoreFloat(data + 44, Normalize(ctx, base, way));
                Copy(data + 32, way, 12);
            }
            else
                Copy(data + 32, here + 4, 12);
            last = point;
            point = Load32(data + 4);
        }
        from = Place(Load32(fromAt + 8), who);
        if (to != kNone && !isFixed)
            to = Place(Load32(toAt + 8), whoAtEnd);
    }
    if (point == kNone)
        return ctx.r3.u32;
    // All points after the last one go away
    const uint32_t linkAt = last != kNone ? TlsElement(ctx, tls::kBeams, last, 48) + 4 : beam + 20, rest = Load32(linkAt);
    Store32(linkAt, kNone);
    if (rest != kNone)
        Call(ctx, base, beam_systems_delete, rest);
    return ctx.r3.u32;
})

// Makes one part of an effect. What it is stands in the part as four letters: a light, a sound, an object, damage, a mark, ...
//   In:  r3 the effect; r4 which event; r5 (byte) how many objects it already made; r6 the part {.., +8 bits, .., +12 the four letters, ..,
//        +28 its tag, +32 and +36 speed from and to, ..}; r7 which place; r8 (byte) 1: not at an object; r9 the place {scale, +4 forward,
//        +16 left, +28 up, +40 place}; f1 how strong
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8223A398, effect_part_make, {
    constexpr uint32_t kIsFirstPerson = 0x8000, kIsDone = 4;                            // in a place's part; in an event's bits
    constexpr uint32_t kLookOnce = 0x20000, kIsSilent = 0x80000;                        // in an effect's bits
    constexpr uint32_t kMayRepeat = 4, kChooseLook = 0x40, kShakes = 0x80;              // in a part's bits
    constexpr uint32_t kToldAt = 0x8319A42B, kRandomFor = 0x8203E90C;
    constexpr uint32_t kHalfHere = 0x82022DC0, kCloseBy = 0x8203AA48, kBelow = 0x820334A8, kFarBelow = 0x8202A318;
    const uint32_t handle = ctx.r3.u32, event = ctx.r4.u32, countAt = ctx.r5.u32, part = ctx.r6.u32, matrix = ctx.r9.u32;
    const uint32_t kind = Load32(part + 12);
    const bool isFree = True(ctx.r8.u32);
    const double strength = ctx.f1.f64;
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 768);
    const uint32_t effect = TlsElement(ctx, tls::kEffects, handle, 156), place = TlsElement(ctx, tls::kEffectLocations, ctx.r7.u32, 64);
    const uint32_t forward = matrix + 4, up = matrix + 28, middle = matrix + 40;
    const auto EventBits = [&] { return Load8(TlsElement(ctx, tls::kEffectEvents, event, 20) + 2); };
    // Which part of the object: -1, or 15 bits
    const auto Node = [&] {
        const int32_t node = Short(place + 2);
        return uint32_t(node == -1 ? -1 : int16_t(node & 0x7FFF));
    };
    const bool isAtObject = Load32(effect + 48) != kNone && !isFree;
    const uint32_t stands = frame.Address(80);  // {scale, +4 forward, +16 left, +28 up, +40 place}

    switch (kind)
    {
    case 0x636E746C:  // "cntl": other effects, trails, beams
        return Call(ctx, base, effect_request_contrail_place, handle, event, part, matrix);
    case 0x63686172:  // "char": small creatures that come out of the object, one after the other
    {
        ctx.r3.u64 = Load32(part + 28);
        const int32_t node = Short(place + 2);
        if (ctx.r3.u32 == kNone || (node != -1 && (node & kIsFirstPerson) != 0))
            return ctx.r3.u32;
        const double ticks = Single(double(Short(TlsSlot(ctx, kGameTime) + 4)));
        const double count = Single(ticks * Real(TlsElement(ctx, tls::kEffectEvents, event, 20) + 16) + Real(kHalfHere));
        ctx.f1.f64 = Real(part + 32);
        ctx.f2.f64 = Real(part + 36);
        return Call(ctx, base, swarm_spawner_new_for_effect, ctx.r3.u32, uint32_t(int32_t(int16_t(ppc::Fctiwz(count)))), Load32(effect + 48), Node(),
                    frame.Address(48), ctx.r8.u32, place + 12);
    }
    case 0x6265616D:  // "beam"
    {
        const uint32_t node = Load16(place + 2);
        return Call(ctx, base, effect_request_beam_place, handle, event, part, matrix,
            node != 0xFFFF && (node & kIsFirstPerson) != 0 ? 1u : 0u);
    }
    case 0x64656373:  // "decs": marks on walls
        if ((Load32(effect + 4) & kLookOnce) != 0 && (Load16(part + 8) & kMayRepeat) == 0)
            return ctx.r3.u32;
        return Call(ctx, base, effect_request_decal, handle, event, part, matrix);
    case 0x6A707421:  // "jpt!": damage
    {
        const uint32_t damage = frame.Address(144);
        Store16(damage + 128, 0xFFFF);
        Call(ctx, base, object_placement_data_initialize, damage, Load32(part + 28));
        Copy(damage + 8, effect + 52, 12);
        StoreFloat(damage + 84, strength);
        Store8(damage + 136, Load8(effect + 64));
        Store32(damage + 32, Load32(effect + 32));
        Copy(damage + 48, middle, 12);
        Copy(damage + 36, middle, 12);
        Copy(damage + 60, forward, 12);
        Copy(damage + 108, forward, 12);
        if (const uint32_t shake = Load32(kEffectDamageList); shake != 0 && (Load16(part + 8) & kShakes) != 0)
            return Call(ctx, base, contact_batch_add, shake, damage);
        return Call(ctx, base, damage_area, damage, kNone, kNone);
    }
    case 0x6C656E73:  // "lens": nothing to do here
        return ctx.r3.u32;
    case 0x6C696768:  // "ligh"
        if ((EventBits() & kIsDone) != 0)
            return ctx.r3.u32;
        if (isAtObject)
        {
            Call(ctx, base, transform_matrix_build, part, place + 12, stands);
            ctx.f1.f64 = strength;
            return Call(ctx, base, light_new, Load32(part + 28), Load32(effect + 48), Node(), stands + 40, stands + 4, stands + 28);
        }
        ctx.f1.f64 = strength;
        return Call(ctx, base, light_new, Load32(part + 28), kNone, kNone, middle, forward, up);
    case 0x6C74766C:  // "ltvl": light in a room
        return Call(ctx, base, effect_request_light_volume_place, handle, event, part, matrix);
    case 0x72777264:  // "rwrd": waves on water
    {
        // Looks for water right below
        const uint32_t point = frame.Address(48), onWater = frame.Address(64), found = stands;
        Store16(found + 60, 0xFFFF);
        const double below = Single(Real(middle + 8) - Real(kCloseBy));
        Copy(point, middle, 12);
        StoreFloat(point + 8, below);
        ctx.f1.f64 = Real(kBelow);
        if (!True(Call(ctx, base, water_find_at, 1u, point, ctx.r5.u32, found)))
            return ctx.r3.u32;
        const double depth = Real(found), aside = Single(depth * Real(kZero));
        StoreFloat(onWater + 8, Single(depth + below));
        StoreFloat(onWater, Single(aside + Real(point)));
        StoreFloat(onWater + 4, Single(aside + Real(point + 4)));
        ctx.f1.f64 = Real(kFarBelow);
        if (!True(Call(ctx, base, any_user_is_within, onWater)))
            return ctx.r3.u32;
        return Call(ctx, base, water_ripple_add, Load32(part + 28), onWater, kNoDirection, frame.Address(116));
    }
    case 0x736E6421:  // "snd!": a sound
        if ((Load32(effect + 4) & kIsSilent) != 0)
            return ctx.r3.u32;
        if (isAtObject)
        {
            ctx.f1.f64 = strength;
            return Call(ctx, base, sound_play_impulse, Load32(effect + 48), Load32(part + 28), Node(), place + 52, place + 16);
        }
        // {place, +12 direction, .., +28 speed, +40 whose}
        Copy(stands, middle, 12);
        Call(ctx, base, node_rotation_from_direction, stands, forward);
        Store32(stands + 40, Load32(effect + 32));
        Copy(stands + 28, kNoDirection, 12);
        ctx.f1.f64 = strength;
        return Call(ctx, base, sound_start_at_place, Load32(part + 28), stands);
    case 0x73656663:  // "sefc": changes the picture (blurred, darker, ..)
    {
        if ((EventBits() & kIsDone) != 0)
            return ctx.r3.u32;
        if (isAtObject)
        {
            Call(ctx, base, transform_matrix_build, part, place + 12, stands);
            return Call(ctx, base, screen_effect_new, Load32(part + 28), Load32(effect + 48), Node(), stands + 40);
        }
        const uint32_t tag = Load32(part + 28), made = Call(ctx, base, datum_new, TlsSlot(ctx, tls::kScreenEffects));
        if (made == kNone)
            return ctx.r3.u32;
        const uint32_t entry = TlsElement(ctx, tls::kScreenEffects, made, 44);
        Store32(entry + 4, tag);
        Store8(entry + 2, 0);
        Copy(entry + 12, middle, 12);
        StoreFloat(entry + 8, Real(kZero));
        return ctx.r3.u32;
    }
    case 0x6F626A65:  // "obje": an object
        break;
    default:
        // Something unknown. Notes once that this happened
        if (Load8(kToldAt) == 0)
            Store8(kToldAt, 1);
        return ctx.r3.u32;
    }

    // What the new object shall be {.., +12 how it looks, .., +28 place, +40 forward, +52 up, +64 speed, +76 how it spins, ..}
    const uint32_t made = frame.Address(304), speed = made + 64, spin = made + 76, way = frame.Address(48);
    Store16(made + 340, 0);
    Store8(made + 347, 0);
    Call(ctx, base, object_description_begin, made, Load32(part + 28), Load32(effect + 48), effect + 52);
    if (!True(Call(ctx, base, object_may_be_made_here, made)))
        return ctx.r3.u32;
    const uint32_t tag = TagData(Load32(effect + 8));
    // It can look like the object that the effect is at
    const auto TakeLook = [&] {
        const uint32_t object = Load32(effect + 48);
        if (Call(ctx, base, object_try_and_get_and_verify_type, object, kNone) == 0)
            return;
        const uint32_t data = Data(ctx, object);
        const int32_t look = Byte(data + 186);
        if (look == -1)
            return;
        const uint32_t model = Load32(TagData(Load32(data)) + 64);
        if (model == kNone)
            return;
        const uint32_t looks = TagData(model);
        if (look >= 0 && look < int32_t(Load32(looks + 100)))
            Store32(made + 12, Load32(Load32(looks + 104) + uint32_t(look) * 56));
    };
    if ((Load16(part + 8) & kChooseLook) != 0)
        TakeLook();
    Copy(made + 40, forward, 12);
    Copy(made + 28, middle, 12);
    Copy(made + 52, up, 12);

    // How fast it flies. Objects can be spread evenly over a grid of directions {columns, +2 rows, +4 and +8 angles}
    const double zero = Real(kZero);
    const uint32_t grid = Load32(tag + 92) != 0 ? Load32(tag + 96) : 0;
    const int32_t rows = grid != 0 ? Short(grid + 2) : 0, columns = rows != 0 ? Short(grid) : 0;
    if (columns != 0)
    {
        constexpr uint32_t kFile = 0x8203E924, kText = 0x8203E7EC, kLine = 6452;  // for the messages of the developers
        const uint32_t seed = TlsSlot(ctx, kRandomSeed);
        const int32_t cell = int32_t(Load8(countAt)) % (columns * rows);
        ctx.f3.f64 = Real(grid + 4);
        ctx.f2.f64 = Real(grid + 8);
        ctx.f1.f64 = zero;
        Store32(frame.Address(4), uint32_t(columns));  // the ninth argument
        Store32(frame.Address(36), speed);             // and the last one
        Call(ctx, base, direction_random_within, seed, kFile, kText, kLine, forward, uint32_t(cell / columns), uint32_t(rows),
             uint32_t(cell % columns));
        const double least = Real(part + 32), more = Single(Real(part + 36) - least);
        const double fast = Single(NextRandomUnit(seed) * more + least);
        for (uint32_t axis = 0; axis < 12; axis += 4)
            StoreFloat(speed + axis, Single(fast * Real(speed + axis)));
        Store8(countAt, Load8(effect + 21) + 1);
    }
    else
    {
        // Or a random direction near the one that the part says
        const uint32_t direction = Call(ctx, base, vector3d_from_angles, way, part + 40);
        Copy(way, direction, 12);
        Call(ctx, base, matrix4x3_transform_vector, matrix, way, way);
        Store32(frame.Address(12), Load32(part + 88));  // the last two arguments: which numbers of the effect change it
        Store32(frame.Address(20), Load32(part + 92));
        ctx.f3.f64 = Real(part + 48);
        ctx.f2.f64 = Real(part + 36);
        ctx.f1.f64 = Real(part + 32);
        Call(ctx, base, effect_random_velocity, kRandomFor, 1u, effect, way, frame.Address(64), speed);
    }
    // The effect's own speed counts, too
    for (uint32_t axis = 0; axis < 12; axis += 4)
        StoreFloat(speed + axis, Single(Real(effect + 36 + axis) + Real(speed + axis)));
    ctx.f2.f64 = Real(part + 56);
    ctx.f1.f64 = Real(part + 52);
    Call(ctx, base, effect_random_range, kRandomFor, 1u, effect, ctx.r6.u32, ctx.r7.u32, Load32(part + 88), Load32(part + 92), 3u);
    const double turning = ctx.f1.f64;
    if (turning == zero)
        Copy(spin, kNoDirection, 12);
    else
    {
        Call(ctx, base, random_unit_vector, kRandomFor, 1u, effect, spin);
        for (uint32_t axis = 0; axis < 12; axis += 4)
            StoreFloat(spin + axis, Single(Real(spin + axis) * turning));
    }
    const uint32_t object = Call(ctx, base, object_new, made);
    if (object == kNone)
        return ctx.r3.u32;
    // Wakes it, unless it is a crate that something else already moves (+356)
    constexpr uint32_t kCrate = 0x400;
    const uint32_t entry = ObjectEntry(ctx, object);
    if ((ShiftBit(Load8(entry + 3)) & kCrate) == 0 || Load32(Load32(entry + 12) + 356) == kNone)
        Call(ctx, base, object_recycling_candidate_set, object, 1u, 0u);
    return Call(ctx, base, game_mode_objects_attach);
})

// Notes which parts of the level were used, and starts what has to happen if there is a new one.
//   In:  r3 which parts were used until now {.., +4 one bit for each}; r4 the same for now
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8223F4F0, level_parts_changed, {
    constexpr uint32_t kChanging = kPhysicsWorld + 76;
    const uint32_t before = ctx.r3.u32, now = ctx.r4.u32;
    GuestFrame frame(ctx, base, 48);
    // A film scene {which one, ..} goes on only while one of the parts that it belongs to is there
    if (const uint32_t scene = Load32(TlsSlot(ctx, tls::kCinematicNow)); scene != kNone)
    {
        const uint32_t level = Load32(kScenario);
        const int32_t count = int32_t(Load32(level + 1868));
        bool belongs = false;
        for (int32_t i = 0; i < count; ++i)
            if (Load32(Load32(level + 1872) + uint32_t(i) * 16 + 12) == scene && (ShiftBit(uint32_t(i)) & Load32(now + 4)) != 0)
                belongs = true;
        // Its part is gone: end the scene. The counter tells the physics that this is no usual moment
        if (!belongs)
        {
            Store32(kChanging, Load32(kChanging) + 1);
            Call(ctx, base, film_scene_end);
            Store32(kChanging, Load32(kChanging) - 1);
        }
    }
    const uint32_t parts = Load32(now + 4);
    // A part has gone away while a menu of the scripts is open: close the menu
    if ((Load32(before + 4) | parts) != parts && Load32(TlsSlot(ctx, tls::kCortanaEffect)) != kNone)
        Call(ctx, base, script_menu_end);
    return ctx.r3.u32;
})

// A film scene begins: the players can't do anything, all things that move by themselves are stopped, and the display is hidden.
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8223F5E0, film_scene_begin, {
    constexpr uint32_t kProjectiles = 32, kInScene = 65080, kForever = 0x7FFFFFFF;
    GuestFrame frame(ctx, base, 80);
    const uint32_t objects = TlsSlot(ctx, tls::kObjectGlobals), players = TlsSlot(ctx, tls::kPlayersGlobals), display = TlsSlot(ctx, tls::kAiGlobals);
    const uint32_t scene = TlsSlot(ctx, tls::kCinematics);
    // Nothing moves by itself, the players' sticks do nothing, and there is no display
    Store8(objects + 585, 1);
    Store8(objects + 584, 1);
    Store8(players + 4, 1);
    Store8(display + 32, 0);
    // A scene runs now, and nobody has asked to skip it
    Store8(scene + 5, 1);
    Store8(scene + 48, 0);
    if (Load8(TlsSlot(ctx, kGame) + 20) != simulation::kClient)
    {
        // Everything that flies or can explode goes away
        const uint32_t search = frame.Address(0);
        BeginObjectSearch(search, kProjectiles);
        while (True(Call(ctx, base, object_iterator_next, search)))
            Call(ctx, base, object_delete, Load32(search + 20));
    }
    Store8(TlsSlot(ctx, kGame) + kInScene, 1);
    Store8(kLightmapShadowsAreOff, 0);
    Store8(TlsSlot(ctx, tls::kGameSound) + 336, 1);
    // Messages of the console ("a friend is online") have to wait
    if (!True(Call(ctx, base, game_is_playback)))
        Call(ctx, base, __imp__XNotifyDelayUI, kForever);
    Call(ctx, base, console_messages_choose_place);
    // How the picture is faded {.., +1 (byte) changed, +2 (16 bits) what is shown, .., +64 .., +84 .., +92 .., +96 ..}
    const uint32_t fade = TlsSlot(ctx, tls::kScriptedCamera);
    Store32(fade + 64, kNone);
    Store32(fade + 96, 0);
    Store16(fade + 2, 5);
    Store8(fade + 1, 1);
    Store8(fade + 92, 0);
    Store8(fade + 84, 0);
    return ctx.r3.u32;
})

// A film scene ends: undoes what film_scene_begin has done.
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(8223F728, film_scene_end, {
    constexpr uint32_t kInScene = 65080;
    GuestFrame frame(ctx, base, 32);
    const uint32_t objects = TlsSlot(ctx, tls::kObjectGlobals), scene = TlsSlot(ctx, tls::kCinematics);
    ctx.r3.u64 = scene;
    // Things move again, the players can do something, and the display is back
    Store8(objects + 585, 0);
    Store8(objects + 584, 0);
    Store8(TlsSlot(ctx, kGame) + kInScene, 0);
    Store8(TlsSlot(ctx, tls::kPlayersGlobals) + 4, 0);
    Store8(TlsSlot(ctx, tls::kAiGlobals) + 32, 1);
    if (Load8(scene + 5) != 0)
    {
        ctx.f1.f64 = ctx.f2.f64 = ctx.f3.f64 = Real(kZero);  // back from black, at once
        Call(ctx, base, blend_start_mode_1, scene, ctx.r4.u32, ctx.r5.u32, 0u);
    }
    // No scene runs
    Store8(scene + 5, 0);
    Store8(scene + 48, 0);
    // Nothing is left of its fading, and the sound is as before
    const uint32_t fade = TlsSlot(ctx, tls::kScriptedCamera), other = TlsSlot(ctx, tls::kTextureCamera);
    for (uint32_t at = 4; at <= 16; at += 4)
        Store32(fade + at, 0);
    Store16(fade + 2, 1);
    Store8(fade + 1, 1);
    Store8(other, 0);
    Store8(other + 1, 0);
    // The figures of the scene go away, and messages of the console may come again
    Call(ctx, base, film_scene_forget);
    Store8(kLightmapShadowsAreOff, 0);
    Call(ctx, base, console_messages_choose_place);
    return Call(ctx, base, __imp__XNotifyDelayUI, 0u);
})

// Draws the title of a chapter in a film scene. Longer texts have several lines, "|n" between them; the later lines are shown one after
// the other, and the text fades out at its end.
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(822403E8, chapter_title_draw, {
    constexpr uint32_t kFadeTime = 0x82026484, kMoment = 0x82058A8C;                       // 1.5; a little more
    constexpr uint32_t kRed = 0x82058A88, kGreen = 0x82058A84, kPerSecond = 0x82058648;    // the color: 0.76, 0.93, 1; 2/3
    constexpr uint32_t kCurve = 0x82058720, kFontEnd = 0x820010B0, kFont = 9, kMost = 256;  // (the first has 64 bits)
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 5312);
    const uint32_t level = True(Call(ctx, base, players_are_blocked)) ? Load32(kScenario) : 0;
    if (level == 0 || Load32(level + 1572) == kNone)
        return ctx.r3.u32;
    // What the text looks like, and where it goes to
    const uint32_t style = frame.Address(1088), font = frame.Address(32), line = frame.Address(64), text = frame.Address(576);
    const uint32_t all = frame.Address(3184), area = frame.Address(0), shadow = frame.Address(16), color = frame.Address(48);
    Call(ctx, base, render_object_list_constructor, style);
    Call(ctx, base, font_lock_holder_create, font);
    Store32(style + 8, kFont);
    Store32(style + 12, Call(ctx, base, font_get, kFont));
    const uint32_t title = TlsSlot(ctx, tls::kCinematics) + 32;  // {which text, +4 how long in all, +8 how long still}
    Store32(style + 20, 2);
    Store32(style + 4, Load32(style + 4) | 1);
    // The part of the screen {top, left, bottom, right}, inside of what every screen shows
    int32_t top = 36, left = 48, bottom = 444, right = 592;
    if (Load32(Call(ctx, base, video_mode_get) + 12) != 0)
    {
        Call(ctx, base, screen_get_sure_area, area);
        right = Short(area + 6);
        bottom = Short(area + 4);
        left = Short(area + 2);
        top = Short(area);
    }
    else if (Load32(Call(ctx, base, video_mode_get) + 16) != 0)
    {
        top = 24;
        left = 32;
        bottom = 456;
        right = 608;
    }
    // The title stands in the black bar at the bottom, but never outside of the sure part
    Call(ctx, base, screen_get_letterbox, color, shadow, area);
    Store16(area, Load16(area) + 4);
    if (Short(area + 2) <= left)
        Store16(area + 2, uint32_t(left));
    if (Short(area + 6) > right)
        Store16(area + 6, uint32_t(right));
    if (Short(area) <= top)
        Store16(area, uint32_t(top));
    if (Short(area + 4) > bottom)
        Store16(area + 4, uint32_t(bottom));
    const auto Draw = [&] {
        if (Load32(title) == 0)
            return;
        Store16(line, 0);
        Store16(all, 0);
        Call(ctx, base, text_list_read, Load32(level + 1572), Load32(title), all);
        const int32_t length = int32_t(Call(ctx, base, wide_text_get_length, all));
        const auto Letter = [&](int32_t i) { return Load16(all + uint32_t(i) * 2); };
        const auto IsBreak = [&](int32_t i) { return Letter(i) == '|' && Letter(i + 1) == 'n'; };
        int32_t breaks = 0;
        for (int32_t i = 0; i < length - 1; ++i)
            breaks += IsBreak(i) ? 1 : 0;
        // Which line is its turn
        const double inAll = Real(title + 4);
        double turn;
        if (inAll < Real(kMoment))
            turn = Single(double(breaks));
        else
        {
            const double past = Single(inAll - Real(title + 8));
            turn = Single(Single(past * Single(double(breaks + 1))) / Single(inAll - Real(kFadeTime)));
        }
        const int32_t wanted = int32_t(ppc::Fctiwz(turn));
        // Copies line after line over each other, until that one is there
        uint32_t written = 0;
        for (int32_t i = 0, number = 0; number <= wanted;)
        {
            Store16(text + written++ * 2, Letter(i++));
            if (i >= length || written + 1 >= kMost)
            {
                Store16(text + written * 2, 0);
                number = wanted + 1;
            }
            else if (i + 1 < length && IsBreak(i))
            {
                Store16(text + written * 2, 0);
                ++number;
                written = 0;
                i += 2;
            }
        }
        // How large it is, for its place; then its colors
        Call(ctx, base, wide_string_copy_256, line, text);
        if (!True(Call(ctx, base, text_draw, style, font, line, Load32(style + 8))))
            return;
        Call(ctx, base, scissor_set_rectangle, style, area);
        Call(ctx, base, text_get_size, style, font, line, shadow, color);
        // Fades out in the last moments
        const double one = Real(kOne), zero = Real(kZero);
        const auto Strength = [&] {
            const double left = Real(title + 8);
            if (left > Real(kFadeTime))
                return one;
            ctx.f1.f64 = Single(left * Real(kPerSecond));
            ctx.f2.f64 = std::bit_cast<double>(Load64(kCurve));
            Call(ctx, base, game_pow);
            return Single(ctx.f1.f64);
        };
        // Colors {how solid, red, green, blue}
        StoreFloat(color + 12, one);
        StoreFloat(color + 4, Real(kRed));
        StoreFloat(color + 8, Real(kGreen));
        StoreFloat(color, Strength());
        for (uint32_t i = 4; i < 16; i += 4)
            StoreFloat(shadow + i, zero);
        StoreFloat(shadow, Strength());
        Call(ctx, base, color_argb_set_clamped, style, color, 0u);
        Call(ctx, base, render_set_color, style, shadow);
        Call(ctx, base, scissor_set_rectangle, style, area);
        Call(ctx, base, text_draw_all, style, font, line);
    };
    Draw();
    Store32(font, kFontEnd);
    return Call(ctx, base, font_lock_release, font + 4);
})

// Ends everything that belongs to the film scene that plays: the figures in it, and which one it is.
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82240FE8, film_scene_forget, {
    GuestFrame frame(ctx, base, 48);
    Call(ctx, base, cinematic_lights_destroy);
    for (int32_t i = 0; i < int32_t(Load32(TlsSlot(ctx, tls::kCinematicNow) + 16)); ++i)
        Call(ctx, base, team_object_clear, uint32_t(i));
    // No figures, no scene
    const uint32_t scene = TlsSlot(ctx, tls::kCinematicNow);
    Store32(scene + 16, 0);
    Store32(scene, kNone);
    Store32(scene + 4, kNone);
    Store32(scene + 8, 0);
    return ctx.r3.u32;
})
