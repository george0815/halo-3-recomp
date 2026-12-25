// The game's own names for the numbers that its drawing functions take: pictures, shaders, kinds of vertices, entry points.
//
// They come from lists in the game itself (tools/re/name_tables.py prints those) and from the names of its shaders' tags
// (tools/re/tag_names.py). A few words that they use:
//   LDR, HDR      the brightness in two pictures: one for normal light, one for what is much brighter
//   albedo        the colors of things as if they were lit evenly
//   depth, stencil  how far away each point is, and a number for each point that marks things
//   resolve       the Xbox 360 draws into a small, fast memory of its own. "Resolving" copies the result out of that, so that
//                 shaders can read it
//   half, quarter, small, tiny, mini   the same picture with fewer points
//   chud          "Bungie's display": ammunition, shield and so on

#pragma once

#include <cstdint>

// Pictures that the game draws into, and that shaders can read once they are resolved. 80 bytes for each at 0x82832A88.
// sub_8214C8A8(place, surface) draws into one, sub_82168618(surface) chooses the one for the depths,
// sub_8217FD48(place, surface) lets a shader read one, and sub_82177748(surface, ...) resolves one.
namespace h3::native::surfaces
{
    inline constexpr uint32_t kNone = 0;
    inline constexpr uint32_t kDisplay = 1;
    inline constexpr uint32_t kShadow1 = 2;
    inline constexpr uint32_t kDepthStencil = 3;
    inline constexpr uint32_t kDepthStencilMultisample = 4;
    inline constexpr uint32_t kDepthStencilTronEdram = 5;
    inline constexpr uint32_t kDepthStencilTronEdram8x3 = 6;
    inline constexpr uint32_t kDepthStencilPost = 7;
    inline constexpr uint32_t kDepthStencilFill = 8;
    inline constexpr uint32_t kScreenshotComposite16f = 9;
    inline constexpr uint32_t kScreenshotComposite8bit = 10;
    inline constexpr uint32_t kScreenshotDisplay = 11;
    inline constexpr uint32_t kScreenshotComposite16i = 12;
    inline constexpr uint32_t kAccumLDR = 13;
    inline constexpr uint32_t kAccumHDR = 14;
    inline constexpr uint32_t kPostLDR = 15;
    inline constexpr uint32_t kPostHDR = 16;
    inline constexpr uint32_t kAlbedo = 17;
    inline constexpr uint32_t kAlbedoDebug = 18;
    inline constexpr uint32_t kNormal = 19;
    inline constexpr uint32_t kFullscreenBlur = 20;
    inline constexpr uint32_t kAuxBloom = 21;
    inline constexpr uint32_t kAuxBloomHalfWidth = 22;
    inline constexpr uint32_t kAuxBloomHalfSize = 23;
    inline constexpr uint32_t kAuxBloom8X3HalfHeight = 24;
    inline constexpr uint32_t kAuxChud = 25;
    inline constexpr uint32_t kAuxStar = 26;
    inline constexpr uint32_t kAuxStarHalfWidth = 27;
    inline constexpr uint32_t kAuxStarHalfSize = 28;
    inline constexpr uint32_t kAuxStar8X3HalfHeight = 29;
    inline constexpr uint32_t kAuxSmall = 30;
    inline constexpr uint32_t kAuxSmallHalfWidth = 31;
    inline constexpr uint32_t kAuxSmallHalfSize = 32;
    inline constexpr uint32_t kAuxSmall8X3HalfHeight = 33;
    inline constexpr uint32_t kAuxTiny = 34;
    inline constexpr uint32_t kAuxTinyHalfWidth = 35;
    inline constexpr uint32_t kAuxTinyHalfSize = 36;
    inline constexpr uint32_t kAuxTiny8X3HalfHeight = 37;
    inline constexpr uint32_t kAuxMini = 38;
    inline constexpr uint32_t kAuxMiniHalfWidth = 39;
    inline constexpr uint32_t kAuxMiniHalfSize = 40;
    inline constexpr uint32_t kAuxMini8X3HalfHeight = 41;
    inline constexpr uint32_t kAuxExposure0 = 42;
    inline constexpr uint32_t kAuxExposure1 = 43;
    inline constexpr uint32_t kAuxExposure2 = 44;
    inline constexpr uint32_t kAuxExposure3 = 45;
    inline constexpr uint32_t kAuxExposure4 = 46;
    inline constexpr uint32_t kAuxExposure5 = 47;
    inline constexpr uint32_t kAuxExposure6 = 48;
    inline constexpr uint32_t kAuxExposure7 = 49;
    inline constexpr uint32_t kAuxDepthOfField = 50;
    inline constexpr uint32_t kAuxForBlurring = 51;
    inline constexpr uint32_t kDistortion = 52;
    inline constexpr uint32_t kDepthCameraDepth = 53;
    inline constexpr uint32_t kDepthCameraStencil = 54;
    inline constexpr uint32_t kDepthCamera = 55;
    inline constexpr uint32_t kAuxWaterInteractionHeight = 56;
    inline constexpr uint32_t kAuxWaterInteractionSlope = 57;
    inline constexpr uint32_t kChudTurbulence = 58;
    inline constexpr uint32_t kResolveHalf0 = 59;
    inline constexpr uint32_t kResolveHalf1 = 60;
    inline constexpr uint32_t kResolveHalf8x30 = 61;
    inline constexpr uint32_t kResolveHalf8x31 = 62;
    inline constexpr uint32_t kResolveQuarter0 = 63;
    inline constexpr uint32_t kResolveQuarter1 = 64;
    inline constexpr uint32_t kResolveQuarter2 = 65;
    inline constexpr uint32_t kResolveQuarter3 = 66;
    inline constexpr uint32_t kCortanaEffectMuaHaha = 67;
}

// The shaders that the game itself needs, not those of a level's materials. The rasterizer's tag has a list of them.
// sub_8216D438(shader, vertex type, 0, entry point) chooses one.
namespace h3::native::shaders
{
    inline constexpr uint32_t kDebug = 0;
    inline constexpr uint32_t kDebug2d = 1;
    inline constexpr uint32_t kCopySurface = 2;
    inline constexpr uint32_t kSpikeBlurVertical = 3;
    inline constexpr uint32_t kSpikeBlurHorizontal = 4;
    inline constexpr uint32_t kDownsize2xToBloom = 5;
    inline constexpr uint32_t kDownsize2xTarget = 6;
    inline constexpr uint32_t kCopyRgbeToRgb = 7;
    inline constexpr uint32_t kUpdatePersistence = 8;
    inline constexpr uint32_t kAddDownsampled = 9;
    inline constexpr uint32_t kAdd = 10;
    inline constexpr uint32_t kBlur11Horizontal = 11;
    inline constexpr uint32_t kBlur11Vertical = 12;
    inline constexpr uint32_t kCubemapPhiBlur = 13;
    inline constexpr uint32_t kCubemapThetaBlur = 14;
    inline constexpr uint32_t kCubemapClamp = 15;
    inline constexpr uint32_t kCubemapDivide = 16;
    inline constexpr uint32_t kWriteDepth = 17;
    inline constexpr uint32_t kFinalComposite = 18;
    inline constexpr uint32_t kSkyDomeSimple = 19;
    inline constexpr uint32_t kTransparent = 20;
    inline constexpr uint32_t kShieldMeter = 21;
    inline constexpr uint32_t kLegacyMeter = 22;
    inline constexpr uint32_t kOverheadMapGeometry = 23;
    inline constexpr uint32_t kLegacyHudBitmap = 24;
    inline constexpr uint32_t kBlend3 = 25;
    inline constexpr uint32_t kParticleUpdate = 26;
    inline constexpr uint32_t kParticleSpawn = 27;
    inline constexpr uint32_t kScreenshotCombine = 28;
    inline constexpr uint32_t kDownsample2x2 = 29;
    inline constexpr uint32_t kRotate2d = 30;
    inline constexpr uint32_t kBsplineResample = 31;
    inline constexpr uint32_t kDownsample4x4BloomDof = 32;
    inline constexpr uint32_t kFinalCompositeDof = 33;
    inline constexpr uint32_t kKernel5 = 34;
    inline constexpr uint32_t kExposureDownsample = 35;
    inline constexpr uint32_t kYuvToRgb = 36;
    inline constexpr uint32_t kDisplacement = 37;
    inline constexpr uint32_t kScreenshotDisplay = 38;
    inline constexpr uint32_t kDownsample4x4Block = 39;
    inline constexpr uint32_t kCrop = 40;
    inline constexpr uint32_t kScreenshotCombineDof = 41;
    inline constexpr uint32_t kGammaCorrect = 42;
    inline constexpr uint32_t kContrailSpawn = 43;
    inline constexpr uint32_t kContrailUpdate = 44;
    inline constexpr uint32_t kStencilStipple = 45;
    inline constexpr uint32_t kLensFlare = 46;
    inline constexpr uint32_t kDecoratorDefault = 47;
    inline constexpr uint32_t kDownsample4x4BlockBloom = 48;
    inline constexpr uint32_t kDownsample4x4Gaussian = 49;
    inline constexpr uint32_t kApplyColorMatrix = 50;
    inline constexpr uint32_t kCopy = 51;
    inline constexpr uint32_t kShadowGeometry = 52;
    inline constexpr uint32_t kShadowApply = 53;
    inline constexpr uint32_t kGradient = 54;
    inline constexpr uint32_t kAlphaTestExplicit = 55;
    inline constexpr uint32_t kPatchyFog = 56;
    inline constexpr uint32_t kLightVolumeUpdate = 57;
    inline constexpr uint32_t kWaterRipple = 58;
    inline constexpr uint32_t kDoubleGradient = 59;
    inline constexpr uint32_t kSniperScope = 60;
    inline constexpr uint32_t kShieldImpact = 61;
    inline constexpr uint32_t kPlayerEmblemWorld = 62;
    inline constexpr uint32_t kPlayerEmblemScreen = 63;
    inline constexpr uint32_t kImplicitHill = 64;
    inline constexpr uint32_t kChudOverlayBlend = 65;
    inline constexpr uint32_t kBloomAddAlpha1 = 66;
    inline constexpr uint32_t kDownsample4x4BlockBloomLdr = 67;
    inline constexpr uint32_t kRestoreLdrHdrDepth = 68;
    inline constexpr uint32_t kBeamUpdate = 69;
    inline constexpr uint32_t kDecoratorNoWind = 70;
    inline constexpr uint32_t kDecoratorStatic = 71;
    inline constexpr uint32_t kDecoratorSun = 72;
    inline constexpr uint32_t kDecoratorWavy = 73;
    inline constexpr uint32_t kFinalCompositeZoom = 74;
    inline constexpr uint32_t kFinalCompositeDebug = 75;
    inline constexpr uint32_t kShadowApplyPoint = 76;
    inline constexpr uint32_t kShadowApplyBilinear = 77;
    inline constexpr uint32_t kShadowApplyFancy = 78;
    inline constexpr uint32_t kShadowApplyFaster = 79;
    inline constexpr uint32_t kShadowApply_80 = 80;
    inline constexpr uint32_t kDisplacementMotionBlur = 81;
    inline constexpr uint32_t kDecoratorShaded = 82;
    inline constexpr uint32_t kScreenshotMemexport = 83;
    inline constexpr uint32_t kDownsample4x4GaussianBloomLdr = 84;
    inline constexpr uint32_t kDownsample4x4GaussianBloom = 85;
    inline constexpr uint32_t kDownsample4x4BlockBloomNew = 86;
    inline constexpr uint32_t kBloomCurve = 87;
    inline constexpr uint32_t kCustomGammaCorrect = 88;
    inline constexpr uint32_t kPixelCopy = 89;
}

// What is known about each corner of what is drawn: for a rigid thing a place, a direction and a place in its picture, for
// example; for a skinned one also the bones that move it.
namespace h3::native::vertex_types
{
    inline constexpr uint32_t kWorld = 0;
    inline constexpr uint32_t kRigid = 1;
    inline constexpr uint32_t kSkinned = 2;
    inline constexpr uint32_t kParticleModel = 3;
    inline constexpr uint32_t kFlatWorld = 4;
    inline constexpr uint32_t kFlatRigid = 5;
    inline constexpr uint32_t kFlatSkinned = 6;
    inline constexpr uint32_t kScreen = 7;
    inline constexpr uint32_t kDebug = 8;
    inline constexpr uint32_t kTransparent = 9;
    inline constexpr uint32_t kParticle = 10;
    inline constexpr uint32_t kContrail = 11;
    inline constexpr uint32_t kLightVolume = 12;
    inline constexpr uint32_t kChudSimple = 13;
    inline constexpr uint32_t kChudFancy = 14;
    inline constexpr uint32_t kDecorator = 15;
    inline constexpr uint32_t kTinyPosition = 16;
    inline constexpr uint32_t kPatchyFog = 17;
    inline constexpr uint32_t kWater = 18;
    inline constexpr uint32_t kRipple = 19;
    inline constexpr uint32_t kImplicit = 20;
    inline constexpr uint32_t kBeam = 21;
}

// A shader has several beginnings, one for each way of drawing the same material: only its colors, with the light of the
// level, into a shadow, and so on. The game's own shaders use them for steps that have nothing to do with these names.
namespace h3::native::entry_points
{
    inline constexpr uint32_t kDefault = 0;
    inline constexpr uint32_t kAlbedo = 1;
    inline constexpr uint32_t kStaticDefault = 2;
    inline constexpr uint32_t kStaticPerPixel = 3;
    inline constexpr uint32_t kStaticPerVertex = 4;
    inline constexpr uint32_t kStaticSh = 5;
    inline constexpr uint32_t kStaticPrtAmbient = 6;
    inline constexpr uint32_t kStaticPrtLinear = 7;
    inline constexpr uint32_t kStaticPrtQuadratic = 8;
    inline constexpr uint32_t kDynamicLight = 9;
    inline constexpr uint32_t kShadowGenerate = 10;
    inline constexpr uint32_t kShadowApply = 11;
    inline constexpr uint32_t kActiveCamo = 12;
    inline constexpr uint32_t kLightmapDebugMode = 13;
    inline constexpr uint32_t kStaticPerVertexColor = 14;
    inline constexpr uint32_t kWaterTessellation = 15;
    inline constexpr uint32_t kWaterShading = 16;
    inline constexpr uint32_t kDynamicLightCinematic = 17;
}
