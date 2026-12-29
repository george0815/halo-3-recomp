// Bones of an object that is about to be drawn, which lights are drawn, the light that was worked out for a place of the level when it was made, and
// putting things on the lists of what is drawn.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "game/game_state_layout.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/variables_drawing.h"
#include "types/variables_levels.h"

#include <cmath>
#include <cstdint>

H3_GAME_FUNCTION(8209FB10, matrix4x3_inverse_transform_point);
H3_GAME_FUNCTION(820ADE58, matrix4x3_transform_point);
H3_GAME_FUNCTION(820E61D0, unit_state_ask_at_32);
H3_GAME_FUNCTION(82107DD8, matrix4x3_multiply_by_pose);
H3_GAME_FUNCTION(82149720, object_get_render_state);
H3_GAME_FUNCTION(8215A430, view_object_is_own);
H3_GAME_FUNCTION(8215E930, surface_find_material);
H3_GAME_FUNCTION(8215EB80, geometry_get_vertex_buffer);
H3_GAME_FUNCTION(8215EBE8, vertex_buffer_get_address);
H3_GAME_FUNCTION(8215EC70, geometry_get_index_buffer);
H3_GAME_FUNCTION(8215ECD8, buffer_lock);
H3_GAME_FUNCTION(8215ED20, triangle_copy_model_corners);
H3_GAME_FUNCTION(8215F128, triangle_get_point);
H3_GAME_FUNCTION(8215F828, thread_buffer_unlock);
H3_GAME_FUNCTION(8215F930, triangle_copy_particle_corners);
H3_GAME_FUNCTION(821634D0, see_through_list_add);
H3_GAME_FUNCTION(821639E0, draw_list_add_object_parts);  // draw_list_add_object
H3_GAME_FUNCTION(8228F788, mixing_board_apply_faces);  // animations_apply_overlays
H3_GAME_FUNCTION(8228F938, mixing_board_mark_face_bones);  // animation_state_update_layers
H3_GAME_FUNCTION(822B7B28, object_has_volume_samples);
H3_GAME_FUNCTION(822B7C90, triangle_point_barycentric);
H3_GAME_FUNCTION(822FE548, node_mask_and);
H3_GAME_FUNCTION(82303030, node_mask_or);
H3_GAME_FUNCTION(8231E398, object_animate_nodes);
H3_GAME_FUNCTION(823202D0, object_note_pose);
H3_GAME_FUNCTION(823625F8, object_aim_eye_nodes);
H3_GAME_FUNCTION(82449550, object_visible_by_distance);
H3_GAME_FUNCTION(8245A268, vertex_buffer_unlock);

namespace
{
    using namespace h3::native::objects::call_helpers;
    namespace tls = h3::native::game::tls;  // the list of each thread: where the parts of the game's state are
    using namespace h3::native::vars;
    namespace ppc = h3::native::cseries::ppc;
    using h3::native::Call;
    using h3::native::CallIndirect;
    using h3::native::GuestFrame;
    using h3::native::objects::Load16;
    using h3::native::objects::Load32;
    using h3::native::objects::Load8;
    using h3::native::objects::ShiftBit;
    using h3::native::objects::Single;
    using h3::native::objects::TlsSlot;

    constexpr uint32_t kBoneMatrixSize = 52;

    // Bit 0 for things of the first kind: characters
    bool IsCharacter(uint32_t type) { return (ShiftBit(type) & 1) != 0; }

    // Models' data say 0xFFFF for "no buffer", but then the first one is asked for
    uint32_t BufferNumber(uint32_t number) { return number == 0xFFFF ? 0 : number; }

    // The buffer that says in which order corners are connected, and its data as the processor sees them. The graphics chip may just use the
    // buffer; then it must be locked first. Threads that don't draw read the data directly
    uint32_t ReadOrder(PPCContext& ctx, uint8_t* base, uint32_t buffer)
    {
        constexpr uint32_t kOnlyReads = 17;  // slot; how it is locked
        if (Load32(kGraphicsDevice) == 0)
            return 0;
        if (TlsSlot(ctx, tls::kDrawState) != 0)
            return Call(ctx, base, buffer_lock, Load32(buffer + 4), 0u, 0u, kOnlyReads);
        return Load32(Load32(buffer + 4) + 24);
    }
}

// Moves an object's bones just before it is drawn, if that wasn't done during the game's step (because nobody was near). Characters look with their
// eyes.
//   In:  r3 object; r6 the matrices that are used otherwise
//   Out: r3 = the matrices of the bones, 52 bytes each
// (name unconfirmed)
H3_REPLACE_INT(8215B0E8, object_move_bones_for_drawing, {
    constexpr uint32_t kBits = 4, kStep = 0x4000, kNever = 0x20000000, kPoseIsOld = 0x40000000;
    // Places in the object's data: size of the pose and where it is, size of the matrices and where they are, state of the animation
    constexpr uint32_t kPoseSize = 310, kPose = 312, kMatricesSize = 314, kMatrices = 316, kAnimation = 336;
    constexpr uint32_t kUsualDistance = 0x8202A320, kFadeBegin = 0x820265BC, kPoseEntrySize = 32, kNodeSize = 96;  // 7.5; 0.9
    constexpr uint32_t kMaskBytes = 32;  // one bit for each of 256 bones
    const uint32_t object = ctx.r3.u32, otherMatrices = ctx.r6.u32;
    GuestFrame frame(ctx, base, 240);
    ppc::FlushModeOff flushModeOff(ctx);
    const uint32_t entry = ObjectEntry(ctx, object), data = Load32(entry + 12);
    if (Load16(data + kPose) == 0xFFFF || (Load32(data + kBits) & kStep) != 0)
        return otherMatrices;
    const uint32_t definition = TagData(Load32(data)), modelTag = Load32(definition + 64);
    if (modelTag == kNone)
        return otherMatrices;
    const auto Part = [&](uint32_t place) { return data + uint32_t(Short(data + place)); };
    const uint32_t animation = Part(kAnimation), model = TagData(modelTag), skeleton = TagData(Load32(model + 12));
    if ((Load32(data + kBits) & kNever) != 0)
        return otherMatrices;
    if (IsCharacter(uint32_t(Short(definition))) && uint16_t(Call(ctx, base, unit_state_ask_at_32, object)) != 0)
        return otherMatrices;

    const uint32_t faceBones = frame.Address(16), otherBones = frame.Address(48), movedBones = frame.Address(80), strengthAt = frame.Address(0);
    const bool poseIsOld = (Load32(data + kBits) & kPoseIsOld) != 0;
    for (uint32_t i = 0; i < kMaskBytes; i += 4)
        Store32(faceBones + i, 0);
    const bool hasFace = True(Call(ctx, base, mixing_board_mark_face_bones, animation, faceBones));
    const uint32_t matrixCount = uint32_t(Short(data + kMatricesSize)) / kBoneMatrixSize;
    const uint32_t matrices = Part(kMatrices);
    const auto AimEyes = [&](uint32_t count) { Call(ctx, base, object_aim_eye_nodes, object, 0u, count, matrices); };
    const auto SetDone = [&] { Store32(data + kBits, Load32(data + kBits) | kStep); };
    if (!poseIsOld && !hasFace)
    {
        // The bones are right already, at most the eyes move
        if (!IsCharacter(Load8(entry + 3)))
            return otherMatrices;
        AimEyes(matrixCount);
        SetDone();
        return matrices;
    }

    // Not for objects that are too far away. The movement gets weaker with the distance
    double farthest = Real(model + 72);
    if (farthest == Real(kZero))
        farthest = Real(kUsualDistance);
    StoreFloat(strengthAt, Real(kOne));
    ctx.f1.f64 = Single(farthest * Real(kFadeBegin));
    ctx.f2.f64 = farthest;
    if (!True(Call(ctx, base, object_visible_by_distance, object, 0u, 0u, strengthAt)))
        return otherMatrices;

    const uint32_t modelBones = model + 240, pose = Part(kPose), poseCount = uint32_t(Short(data + kPoseSize)) >> 5;
    Copy(movedBones, modelBones, kMaskBytes);
    if (hasFace)
    {
        // The face's bones begin at where they are now
        Copy(otherBones, modelBones, kMaskBytes);
        Call(ctx, base, node_mask_and, otherBones, faceBones);
        Call(ctx, base, object_note_pose, object, otherBones);
        Call(ctx, base, node_mask_or, movedBones, faceBones);
    }
    const double strength = Real(strengthAt);
    if (poseIsOld)
    {
        ctx.f1.f64 = strength;
        Call(ctx, base, object_animate_nodes, object, 0u, skeleton, animation, modelBones, matrixCount, pose, 0u);
    }
    if (hasFace && Load32(animation + 124) != kNone)
    {
        ctx.f1.f64 = strength;
        Call(ctx, base, mixing_board_apply_faces, animation, skeleton, 0u, faceBones, poseCount, pose, 0u, object);
    }

    // From "seen from the bone that it hangs on" to "in the world". The first bone hangs on nothing
    const uint32_t nodes = Load32(skeleton + 52);
    for (uint32_t i = 1; int32_t(i) < int32_t(poseCount); ++i)
        if ((Load32(movedBones + (i >> 5) * 4) & 1u << (i & 31)) != 0)
        {
            const uint32_t parent = uint32_t(Short(nodes + i * kNodeSize + 4));
            Call(ctx, base, matrix4x3_multiply_by_pose, matrices + parent * kBoneMatrixSize, pose + i * kPoseEntrySize,
                matrices + i * kBoneMatrixSize);
        }
    if (IsCharacter(Load8(entry + 3)))
        AimEyes(poseCount);
    SetDone();
    return matrices;
})

// Is a light drawn in a view?
//   In:  r3 light; r4 view
//   Out: r3 (bool) it is
// (name unconfirmed)
H3_REPLACE_INT(8215C360, light_is_drawn_in_view, {
    constexpr uint32_t kLightSize = 228, kStateSize = 24;
    constexpr uint32_t kDarkest = 0x82000B98;  // 0.08
    enum : uint32_t { kIsOn = 0x2, kNeedsSwitch = 0x20 };  // bits of the light
    // Bits of its definition: only or never for the one who carries it, not with a split screen, .., ..
    enum : uint32_t { kOnlyForCarrier = 0x4, kNotForCarrier = 0x8, kOnlyOnePlayer = 0x10, kAlsoWithoutPlace = 0x80, kNeedsOther = 0x200 };
    const uint32_t index = ctx.r3.u32 & 0xFFFF, view = ctx.r4.u32;
    GuestFrame frame(ctx, base, 16);
    const uint32_t drawn = TlsSlot(ctx, tls::kLightGlobals);  // {(bool) .., .., +8 (bool) lights are drawn, ..}
    const uint32_t light = Load32(TlsSlot(ctx, tls::kLights) + 68) + index * kLightSize, state = TlsSlot(ctx, tls::kLightData) + index * kStateSize;

    // It must be on, and neither too small nor too dark
    const uint32_t bits = Load16(light + 2);
    if (Load8(drawn + 8) == 0 || (bits & kIsOn) == 0 || !(Real(light + 32) > Real(kAlmostNothing)))
        return 0;
    const double darkest = Real(kDarkest);
    if (!(Real(light + 204) > darkest) && !(Real(light + 208) > darkest) && !(Real(light + 212) > darkest))
        return 0;
    if (!(Real(state + 12) > Real(kZero)))
        return 0;
    if ((bits & kNeedsSwitch) != 0)
        if (const uint32_t switches = TlsSlot(ctx, tls::kCinematics); switches == 0 || Load8(switches + 5) == 0)
            return 0;

    const uint32_t kinds = Load32(TagData(Load32(light + 4)));
    const bool hasPlace = Load8(light + 64) != 255 || ((kinds & kOnlyForCarrier) != 0 && (kinds & kAlsoWithoutPlace) != 0);
    const bool fitsPlayers = (kinds & kOnlyOnePlayer) == 0 || Load16(TlsSlot(ctx, tls::kPlayerMappingGlobals) + 180) == 1;
    const bool fitsOther = (kinds & kNeedsOther) == 0 || Load8(drawn) != 0;

    // Such as the flashlight, which the player who carries it sees differently
    uint32_t carrier = Load32(light + 68);
    if (carrier == kNone)
        carrier = Load32(light + 80);
    const bool isCarrier = view != kNone && carrier != kNone && True(Call(ctx, base, view_object_is_own, view, carrier));
    if (((kinds & kOnlyForCarrier) != 0 && !isCarrier) || ((kinds & kNotForCarrier) != 0 && isCarrier))
        return 0;
    return hasPlace && fitsPlayers && fitsOther;
})

// Finds out what light falls on a place of the level's surface, from what was worked out when the level was made. For a place on an object only notes
// the object, which has its own light.
//   In:  r3 part of the level; r4 object, or -1; r5 piece of the level that was put there (such as a tree), or -1 for the ground; r6 surface; r7
//        place r8 (bool) also pieces without light; r9 (bool) looks for the piece's group; r10 where to note that something is there; the ninth
//        value: the result {.., +52 part of the level, +56 material, +60 piece, +64 object, +68 to +70 (bools) which kind of light, .., +336 group}
//   Out: r3 (bool) there is light
// (name unconfirmed)
H3_REPLACE_INT(8215DF78, surface_get_light, {
    constexpr uint32_t kStructureSize = 108, kPieceSize = 120, kPieceKindSize = 184, kMeshSize = 76, kBoxSize = 44;
    constexpr uint32_t kMaterialSize = 220, kLeast = 0x82022024, kGoodEnough = 0x8273A1C4;  // the lowest number; inside enough
    const uint32_t structure = ctx.r3.u32, object = ctx.r4.u32, piece = ctx.r5.u32, surface = ctx.r6.u32, place = ctx.r7.u32;
    const bool always = (ctx.r8.u32 & 0xFF) != 0, findsGroup = (ctx.r9.u32 & 0xFF) != 0;
    const uint32_t isThere = ctx.r10.u32, result = Load32(ctx.r1.u32 + 84);
    GuestFrame frame(ctx, base, 384);
    ppc::FlushModeOff flushModeOff(ctx);

    if (object != kNone)
    {
        // The last object of the chain that it is attached to
        constexpr uint32_t kRenderStateSize = 1228;
        uint32_t holder = object;
        for (uint32_t next = object; next != kNone; next = Load32(Data(ctx, next) + 16))
            holder = next;
        const uint32_t state = Call(ctx, base, object_get_render_state, holder);
        const bool hasLight = state != 0 && Load8(TlsElement(ctx, tls::kObjectRenderStates, state, kRenderStateSize) + 3) != 0;
        if (!hasLight && !True(Call(ctx, base, object_has_volume_samples, object)))
            return 0;
        Store8(isThere, 1);
        Store32(result + 64, object);
        return 1;
    }

    if (structure == kNone)
        return 0;
    const uint32_t lights = Load32(kPartLights + structure * 4), models = Load32(kPartModels + structure * 4);
    if (models == 0 || (!always && lights == 0))
        return 0;
    Store32(result + 336, findsGroup ? Call(ctx, base, surface_find_material, structure, piece, surface) : kNone);
    Store32(result + 52, structure);

    // {three places, +36 three points in the pictures, .., +96 the numbers of the corners}, and how far towards the second and third corner
    const uint32_t triangle = frame.Address(80), towardsA = frame.Address(56), towardsB = frame.Address(52);
    const auto HowFarInside = [&](uint32_t point, uint32_t second, uint32_t third) {
        Call(ctx, base, triangle_point_barycentric, point, triangle, triangle + 12, triangle + 24, second, third);
        return ctx.f1.f64;
    };
    const auto TagOfStructure = [&] { return Load32(Load32(Load32(kScenario) + 24) + structure * kStructureSize + 12); };
    const auto GetBuffer = [&](uint32_t from, uint32_t number) { return Call(ctx, base, geometry_get_vertex_buffer, from, number); };
    const auto ReadBuffer = [&](uint32_t buffer) { return Call(ctx, base, vertex_buffer_get_address, buffer); };
    const auto GiveBack = [&](uint32_t buffer) { Call(ctx, base, vertex_buffer_unlock, buffer); };
    const auto GiveOrderBack = [&](uint32_t order) { Call(ctx, base, thread_buffer_unlock, order); };
    const auto GetOrder = [&](uint32_t mesh) { return Call(ctx, base, geometry_get_index_buffer, models, uint32_t(Load16(mesh + 40))); };
    // Triangles are noted by where they end in the list of corners
    const auto TriangleNumber = [](uint32_t corner) { return uint32_t((int32_t(corner) - 2) / 3); };
    // Everything about the light that the function which mixes the three corners wants to know
    struct Light
    {
        uint32_t inPicture, atCorners, bytesPerCorner, words, wholePiece, pieceData;
    };
    const auto MixCorners = [&](uint32_t point, uint32_t corner, const Light& light, double second, double third) {
        Store32(frame.Address(4), light.bytesPerCorner);
        Store32(frame.Address(12), light.wholePiece);
        Store32(frame.Address(20), light.pieceData);
        Store32(frame.Address(28), result);
        Store32(frame.Address(36), structure);
        Store32(frame.Address(44), lights);
        ctx.f1.f64 = second;
        ctx.f2.f64 = third;
        Call(ctx, base, triangle_get_point, point, triangle, 0u, 0u, TriangleNumber(corner), light.inPicture, light.atCorners);
    };
    double inside = Real(kLeast), second = 0, third = 0;
    const double enough = Real(kGoodEnough);

    if (piece == kNone)
    {
        // The ground. A surface has several triangles; the one that the place is in, or nearest to, is taken
        Store8(isThere, 1);
        const uint32_t level = TagData(TagOfStructure());
        if (int32_t(Load32(level + 84)) <= 0)
            return 0;
        const uint32_t range = Load32(level + 88) + surface * 4;  // (shorts) {first triangle, how many}
        const auto TriangleAt = [&](int32_t i) { return Load32(level + 100) + (Load16(range) + uint32_t(i)) * 4; };  // {corner, material}
        const auto MeshOf = [&](uint32_t entry) {
            const uint32_t material = Load32(level + 184) + Load16(entry + 2) * kMaterialSize;
            return Load32(models + 8) + uint32_t(Short(material + 156)) * kMeshSize;
        };
        const auto ReadTriangle = [&](uint32_t entry, uint32_t corners, uint32_t buffer, uint32_t order) {
            Call(ctx, base, triangle_copy_particle_corners, corners, uint32_t(Load16(entry)), order, uint32_t(Load16(buffer + 2)),
                triangle);
        };
        int32_t best = -1;
        for (int32_t i = 0; i < int32_t(Load16(range + 2)); ++i)
        {
            const uint32_t entry = TriangleAt(i), mesh = MeshOf(entry);
            const uint32_t buffer = GetBuffer(models, BufferNumber(Load16(mesh + 24))), corners = ReadBuffer(buffer);
            const uint32_t orderBuffer = GetOrder(mesh), order = ReadOrder(ctx, base, orderBuffer);
            ReadTriangle(entry, corners, buffer, order);
            const double now = HowFarInside(place, towardsB, towardsA);
            const bool isBetter = now > inside;
            if (isBetter)
            {
                second = Real(towardsB);
                third = Real(towardsA);
                best = i;
                inside = now;
            }
            GiveBack(buffer);
            GiveOrderBack(orderBuffer);
            if (isBetter && now > enough)
                break;
        }
        if (best == -1)
            return 0;

        const uint32_t entry = TriangleAt(best), mesh = MeshOf(entry);
        const uint32_t buffer = GetBuffer(models, BufferNumber(Load16(mesh + 24))), corners = ReadBuffer(buffer);
        const uint32_t pictureBuffer = GetBuffer(models, BufferNumber(Load16(mesh + 26)));
        uint32_t inPicture = 0;
        if (pictureBuffer != 0)
        {
            inPicture = ReadBuffer(pictureBuffer);
            Store8(result + 69, 1);
        }
        const uint32_t orderBuffer = GetOrder(mesh), order = ReadOrder(ctx, base, orderBuffer);
        Store32(result + 56, Load16(entry + 2));
        ReadTriangle(entry, corners, buffer, order);
        MixCorners(place, Load16(entry), Light{inPicture, 0, 0, 0, kNone, 0}, second, third);
        GiveOrderBack(orderBuffer);
        GiveBack(buffer);
        if (pictureBuffer != 0)
            GiveBack(pictureBuffer);
        return 1;
    }

    // A piece that was put there. Its light {.., +2 (short) at its corners, +4 (short) one for all of it}, each -1 for none
    const auto PieceLight = [&] { return Load32(lights + 284) + piece * 8; };
    const auto LightAtCorners = [&](int32_t number) { return Load32(Load32(lights + 260) + uint32_t(number) * 16 + 12); };
    if (!always)
    {
        const uint32_t light = PieceLight();
        bool hasLight = false;
        if (const int32_t number = Short(light + 2); number != -1)
        {
            const uint32_t buffer = LightAtCorners(number);
            hasLight = buffer != kNone && Load32(GetBuffer(lights + 304, buffer) + 4) != 0;
        }
        else
            hasLight = Load16(light) != 0xFFFF || Load16(light + 4) != 0xFFFF;
        if (!hasLight)
            return 0;
    }
    const uint32_t pieceData = Load32(TagData(TagOfStructure()) + 436) + piece * kPieceSize;
    const uint32_t kinds = Load32(kStructurePieces + (TlsSlot(ctx, tls::kThreadIndex) << 8) + structure * 12);
    const uint32_t kind = kinds + uint32_t(Short(pieceData + 52)) * kPieceKindSize;
    const uint32_t mesh = Load32(models + 8) + Load16(kind + 176) * kMeshSize;
    const uint32_t buffer = GetBuffer(models, BufferNumber(Load16(mesh + 24))), corners = ReadBuffer(buffer);

    // Where its light is kept
    uint32_t pictureBuffer = 0, lightBuffer = 0;
    Light light{0, 0, 0, 0, kNone, pieceData};
    bool hasLight = false;
    if (!always)
        switch (Load16(pieceData + 90))
        {
        case 0:
        case 3:
        {
            // In a picture of the light
            const int32_t number = Short(pieceData + 56);
            if (number < 0 || number >= int32_t(Load32(models + 112)))
                break;
            const uint32_t which = uint32_t(Short(Load32(models + 116) + uint32_t(number) * 16 + 12));
            if (which == kNone)
                break;
            pictureBuffer = GetBuffer(models, which);
            light.inPicture = ReadBuffer(pictureBuffer);
            Store8(result + 69, 1);
            hasLight = true;
            break;
        }
        case 1:
        {
            // At each corner
            const int32_t number = Short(PieceLight() + 2);
            if (number == -1)
                break;
            lightBuffer = GetBuffer(lights + 304, LightAtCorners(number));
            light.atCorners = ReadBuffer(lightBuffer);
            light.words = Load16(lightBuffer + 2);
            light.bytesPerCorner = Load8(lightBuffer + 1);
            Store8(result + 68, 1);
            hasLight = true;
            break;
        }
        case 2:
        {
            // The same for the whole piece
            const int32_t number = Short(PieceLight() + 4);
            if (number == -1)
                break;
            light.wholePiece = uint32_t(number);
            Store8(result + 70, 1);
            hasLight = true;
            break;
        }
        default:
            break;
        }

    if ((hasLight || always) && Load16(mesh + 40) != 0xFFFF)
    {
        const uint32_t orderBuffer = GetOrder(mesh), order = ReadOrder(ctx, base, orderBuffer);
        Store32(result + 60, piece);
        const uint32_t box = Load32(models + 20) + Load16(kind + 178) * kBoxSize;  // the corners' places are packed into it
        Store8(isThere, 1);
        const uint32_t point = frame.Address(64);
        Call(ctx, base, matrix4x3_inverse_transform_point, pieceData, place, point);
        hasLight = false;
        if (int32_t(Load32(kind + 152)) > 0)
        {
            const uint32_t range = Load32(kind + 156) + surface * 4;  // (shorts) {first triangle, how many}
            const auto CornerAt = [&](int32_t i) { return uint32_t(Load16(Load32(kind + 168) + (Load16(range) + uint32_t(i)) * 4)); };
            const auto ReadTriangle = [&](uint32_t corner) {
                Call(ctx, base, triangle_copy_model_corners, corners, box, corner, order, uint32_t(Load16(buffer + 2)), triangle);
            };
            int32_t best = -1;
            for (int32_t i = 0; i < int32_t(Load16(range + 2)); ++i)
            {
                ReadTriangle(CornerAt(i));
                const double now = HowFarInside(point, towardsA, towardsB);
                if (!(now > inside))
                    continue;
                second = Real(towardsA);
                third = Real(towardsB);
                best = i;
                inside = now;
                if (now > enough)
                    break;
            }
            if (best != -1)
            {
                const uint32_t corner = CornerAt(best);
                ReadTriangle(corner);
                MixCorners(point, corner, light, second, third);
                hasLight = true;
            }
        }
        GiveOrderBack(orderBuffer);
    }
    GiveBack(buffer);
    if (pictureBuffer != 0)
        GiveBack(pictureBuffer);
    if (lightBuffer != 0)
        GiveBack(lightBuffer);
    return hasLight;
})

// Sorts a list of shorts with a function that compares two of them. Long lists are divided at one of them again and again, short ones are sorted by
// looking for the last one each time.
//   In:  r3 the list; r4 how many; r5 the function: its first two numbers in the wrong order (bool); r6 its third number
//   Out: the sorted list; r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(82163258, shorts_sort, {
    constexpr uint32_t kShort = 2, kFew = 8, kMostParts = 32;
    const uint32_t list = ctx.r3.u32, count = ctx.r4.u32, compare = ctx.r5.u32, extra = ctx.r6.u32;
    GuestFrame frame(ctx, base, 336);
    // Asks the function: does the entry at a belong behind the one at b?
    const auto IsAfter = [&](uint32_t a, uint32_t b) {
        const uint32_t first = Load16(a), other = Load16(b);
        return True(CallIndirect(ctx, base, compare, first, other, extra));
    };
    const auto Swap = [](uint32_t a, uint32_t b) {
        const uint32_t kept = Load16(a);
        Store16(a, Load16(b));
        Store16(b, kept);
    };
    // Parts that are still to be sorted. The larger one always waits, so there are never many
    struct Part
    {
        uint32_t first, last;
    };
    Part waiting[kMostParts];
    uint32_t waitingCount = 0;
    Part now{list, list + count * kShort - kShort};
    const auto TakeNext = [&] {
        if (waitingCount == 0)
            return false;
        now = waiting[--waitingCount];
        return true;
    };
    for (;;)
    {
        const uint32_t length = uint32_t(int32_t(now.last - now.first) >> 1) + 1;
        // Short: look for the last one, put it at the end, and go on with the rest
        if (length <= kFew)
        {
            for (; now.last > now.first; now.last -= kShort)
            {
                uint32_t most = now.first;
                for (uint32_t at = now.first + kShort; at <= now.last; at += kShort)
                    if (IsAfter(at, most))
                        most = at;
                Swap(most, now.last);
            }
            if (!TakeNext())
                return ctx.r3.u32;
            continue;
        }

        // The middle one divides the list: what belongs before it is brought to the left, what belongs after it to the right
        Swap(now.first + (length & ~1u), now.first);
        uint32_t left = now.first, right = now.last + kShort;
        for (;;)
        {
            do
                left += kShort;
            while (left <= now.last && !IsAfter(left, now.first));
            do
                right -= kShort;
            while (right > now.first && !IsAfter(now.first, right));
            // Both sides have met
            if (right < left)
                break;
            Swap(left, right);
        }
        Swap(now.first, right);

        // Two parts are left. The longer one waits, the shorter one is next
        const Part before{now.first, right - kShort}, after{left, now.last};
        const bool hasBefore = now.first + kShort < right, hasAfter = left < now.last;
        const int32_t lengthBefore = int32_t((right - now.first - kShort) & ~1u), lengthAfter = int32_t((now.last - left) & ~1u);
        const bool beforeIsShorter = lengthBefore < lengthAfter;
        if (beforeIsShorter ? hasAfter : hasBefore)
            waiting[waitingCount++] = beforeIsShorter ? after : before;
        if (beforeIsShorter ? hasBefore : hasAfter)
            now = beforeIsShorter ? before : after;
        else if (!TakeNext())
            return ctx.r3.u32;
    }
})

// Puts the parts of all objects that were collected for the view that is drawn now on the lists of what must be drawn.
//   In:  r3 extra: passed on; f1 passed on
//   Out: r3 is a leftover, which nobody uses
// (name unconfirmed)
H3_REPLACE_INT(821638F8, draw_list_add_collected_objects, {
    constexpr uint32_t kBeginsSize = 18;
    // Objects: {(short) bits, .., +4 which one, +8 (short) how many parts, +10 how it is drawn}
    constexpr uint32_t kCount = 0x8276155A, kObjectSize = 16, kIsDrawn = 0x8;
    const uint32_t extra = ctx.r3.u32;
    GuestFrame frame(ctx, base, 48);
    for (int32_t i = Load16(kRenderListBegins + Load32(kRenderListLevel) * kBeginsSize); i < int32_t(Load16(kCount)); ++i)
    {
        const uint32_t object = kRenderEntries + uint32_t(i) * kObjectSize, bits = Load16(object), parts = Load16(object + 8);
        if ((bits & kIsDrawn) != 0 && parts != 0)
            Call(ctx, base, draw_list_add_object_parts, Load32(object + 4), parts, Load32(object + 10), bits & 3, extra);
    }
    return ctx.r3.u32;
})

// Puts a see-through part of an object on the list of what is sorted by distance. Its place is moved along with the bone that it belongs to.
//   In:  r4 the part {.., +46 (byte) 1 or 2: it is sorted}; r6 which region of the model; r7 the bones for drawing, or -1; r8 and r9 for the function
//        that draws it; r10 place, seen from the bone; the ninth value (bool): before everything else; the tenth (byte) kind; the eleventh the
//        function that draws it
//   Out: r3 = 1 it is on the list, 0 it isn't
// (name unconfirmed)
H3_REPLACE_INT(821641F8, draw_list_add_see_through_part, {
    constexpr uint32_t kIsNotThere = 0x80000000, kPlace = 0x0FFFFFFF, kBoneSize = 48;
    constexpr uint32_t kStep = 0x82022DBC, kFarAhead = 0x82024078;  // 0.1; 100000
    const uint32_t part = ctx.r4.u32, region = ctx.r6.u32, handle = ctx.r7.u32, first = ctx.r8.u32, other = ctx.r9.u32, place = ctx.r10.u32;
    const uint32_t isBeforeAll = Load8(ctx.r1.u32 + 87), kind = Load8(ctx.r1.u32 + 95), draw = Load32(ctx.r1.u32 + 100);
    if (const uint32_t sorting = Load8(part + 46); sorting != 1 && sorting != 2)
        return 0;
    GuestFrame frame(ctx, base, 96);
    ppc::FlushModeOff flushModeOff(ctx);

    // {how many bones, .., +4 for each region: (short) its first bone, .., +68 the bones: three rows with four numbers}
    const uint32_t bones = handle != kNone && (handle & kIsNotThere) == 0 ? kRenderHeapMemory + (handle & kPlace) : 0;
    const uint32_t bone = bones + 68 + uint32_t(Short(bones + (region + 1) * 4)) * kBoneSize;

    // A matrix as the game uses it otherwise: {scale, three directions of length 1, place}
    const uint32_t matrix = frame.Address(32), moved = frame.Address(8);
    const double x = Real(bone), y = Real(bone + 16), z = Real(bone + 32), least = Real(kAlmostNothing);
    const double scale = Single(std::sqrt(Single(z * z + Single(x * x + Single(y * y)))));
    const double factor = Single(Real(kOne) / (scale > least ? scale : least));
    StoreFloat(matrix, scale);
    for (uint32_t row = 0; row < 3; ++row)
    {
        for (uint32_t axis = 0; axis < 3; ++axis)
            StoreFloat(matrix + 4 + (axis * 3 + row) * 4, Single(Real(bone + row * 16 + axis * 4) * factor));
        StoreFloat(matrix + 40 + row * 4, Real(bone + row * 16 + 12));
    }
    Call(ctx, base, matrix4x3_transform_point, matrix, place, moved);

    // Later regions count as a little nearer
    double nearer = Single(double(float(int32_t(region))) * Real(kStep));
    if (isBeforeAll != 0)
        nearer = Single(nearer + Real(kFarAhead));
    ctx.f1.f64 = nearer;
    ctx.f2.f64 = Real(kZero);
    return Call(ctx, base, see_through_list_add, moved, 0u, 0u, kind, draw, first, other);
})
