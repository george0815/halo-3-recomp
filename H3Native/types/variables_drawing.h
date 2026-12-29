// The game's own variables: everything that draws: the graphics chip, views, lights, effects.
// One name for each variable, used by all natives. The value is the variable's address in the game's memory: Load32(kName) reads it.
//
// Comments: "+4" is the place of something in the variable (4 bytes behind its beginning), {a, b, .., +8 c} what lies there one after the
// other. "In it" means: a part of the variable above, with a name of its own because functions use its address directly.
// "(name unconfirmed)": we aren't sure what it is.

#pragma once

#include <cstdint>

namespace h3::native::vars
{
    // (byte) whether grass and see-through things are drawn; taken over from the players' cameras (name unconfirmed)
    inline constexpr uint32_t kDrawsGrassNow = 0x8272CB02;
    // (byte) a switch of the drawing: parts that lie behind others may be left out (name unconfirmed)
    inline constexpr uint32_t kSkipsHiddenParts = 0x8272CB03;

    // (byte) whether the depth of the picture is drawn before its colors (name unconfirmed)
    inline constexpr uint32_t kDrawsDepthFirst = 0x8272CD3A;
    inline constexpr uint32_t kWaterIsFine = 0x8272CDCA;  // (byte) whether the water is drawn with ripples and fine triangles, or simply
    inline constexpr uint32_t kWaterHasRipples = 0x8272CDCB;  // (byte) whether the water shows ripples and what lies under it

    inline constexpr uint32_t kDrawsScreenFlashes = 0x8272D076;  // (byte) render_screen_flashes: whether flashes and fades of the screen are drawn

    inline constexpr uint32_t kMapToLight = 0x8272FC94;  // the map whose line is lit when the page of files opens, or -1

    inline constexpr uint32_t kPictureScale = 0x8273042C;  // how much the menus' pictures are stretched for the television: {across, down}
    inline constexpr uint32_t kSafeAreaScale = 0x82730434;  // the same for the part of the screen that every television shows: {across, down}

    // which part of the screen each player gets, 20 bytes for each case and player: {left, up, right, down (0 to 1), ..}
    inline constexpr uint32_t kSplitScreenParts = 0x82730BB8;

    inline constexpr uint32_t kObjectListDepth = 0x82730E4C;  // how many lists of objects to draw are begun inside each other, minus 1
    // makes objects fade out earlier (1 or more), while the extra objects are drawn (name unconfirmed)
    inline constexpr uint32_t kShadowDistanceScale = 0x82730E50;
    inline constexpr uint32_t kLightKindNow = 0x82730E68;  // which kind of light the shaders draw now, or -1 (name unconfirmed)

    // how the corners of triangles are packed, 768 bytes for each kind of shape: the lists of the first group
    inline constexpr uint32_t kVertexLayouts = 0x827316F8;

    inline constexpr uint32_t kVertexLayoutsSecond = 0x827358F8;  // the same for the second group

    inline constexpr uint32_t kVertexLayoutsThird = 0x827364F8;  // the same for the third group

    // how much bigger the whole picture is than the part that is drawn (for screenshots), from left to right
    inline constexpr uint32_t kPictureZoomX = 0x82737504;
    inline constexpr uint32_t kPictureZoomY = 0x82737508;  // the same from top to bottom
    // the settings of the last steps of a picture, 56 bytes, a copy for this picture: {(byte) they are on, +4 what to show instead, +8 and +12 which
    // of them, +16 filter, +20 after which step to stop, .., +40 (byte) stop there, +44 how bright, +52 ..}
    inline constexpr uint32_t kRenderSettings = 0x8273762C;
    // which commands the graphics chip must have finished before the particles' memory can be read, or -1
    inline constexpr uint32_t kParticleFence = 0x82737664;

    inline constexpr uint32_t kShaderPieceNow = 0x82738D1C;  // which piece of the level or object the shaders draw now, or -1

    inline constexpr uint32_t kReflectionPictures = 0x8273A150;  // the tags of the two pictures that shiny things mirror now, or -1
    inline constexpr uint32_t kShaderObjectNow = 0x8273A158;  // the object whose values the shaders ask for, or -1
    inline constexpr uint32_t kShaderPieceLast = 0x8273A15C;  // for which piece the shaders' numbers were set last, or -1
    inline constexpr uint32_t kBrightnessExponents = 0x8273A170;  // how much range the targets of the drawing have, as exponents: 7, 9, 10, 9
    inline constexpr uint32_t kOnTopPicture = 0x8273A180;  // a picture that is drawn on top, or -1 (name unconfirmed)
    // the time (of the picture) from which on the water's ripples have been moved, or -1; the block +116 further notes how the threads are shared out
    inline constexpr uint32_t kWaterMovedSince = 0x8273A184;
    inline constexpr uint32_t kPictureNumber = 0x8273A188;  // goes up by one with each picture that is drawn
    inline constexpr uint32_t kPaletteLightNow = 0x8273A190;  // which set of colors the light has now (render_set_palette_light), or -1
    inline constexpr uint32_t kDrawingDepth = 0x8273A1AC;  // how many drawings of a view are begun inside each other, minus 1
    inline constexpr uint32_t kClampModes = 0x8273A1C8;  // the graphics chip's number for each way of going on over the edge of a picture
    inline constexpr uint32_t kChosenPictures = 0x8273A1D8;  // which picture was chosen last for each of the 26 places of the shaders, or -1
    // how wide the picture is that is drawn, 1152; the height follows; +16 the usual size of a map
    inline constexpr uint32_t kScreenWidth = 0x8273A248;
    inline constexpr uint32_t kScreenHeight = 0x8273A24C;  // and how high, 640
    inline constexpr uint32_t kShaderThreadMode = 0x8273A25C;  // how the graphics chip's threads are shared out now between corners and points
    inline constexpr uint32_t kTargetFormats = 0x8273A270;  // how the two pictures that are drawn into keep their numbers

    inline constexpr uint32_t kUsualLight = 0x82744270;  // the light that things get if the level gives none: {.., +12 red, +156 green, +300 blue}

    // how much farther away particle systems seem to be if the game is slow or the screen is split
    inline constexpr uint32_t kParticleDistanceScale = 0x82744484;

    inline constexpr uint32_t kAirNow = 0x82745CB4;  // which of the level's settings for air and fog the shaders have, -1 not known, -3 no fog
    inline constexpr uint32_t kLastParticleSystem = 0x82745CC8;  // the particle system that was made last, or -1
    // how many sets of lists of visible things are begun inside each other, minus 1: which one is filled now
    inline constexpr uint32_t kRenderListLevel = 0x82745D38;

    inline constexpr uint32_t kWaterSpeedLeast = 0x8274B548;  // water_physics_velocity_minimum
    inline constexpr uint32_t kWaterSpeedMost = 0x8274B54C;  // water_physics_velocity_maximum

    // the things to draw in this picture: {.., +2 how many for the main list, .., +12292 how many fit, +12294 how many there are, +12296 the entries,
    // 88 bytes each, their bits first}
    inline constexpr uint32_t kRenderObjects = 0x82761558;
    inline constexpr uint32_t kRenderEntries = 0x8276155C;  // the list in it: 16 bytes for each part that is drawn

    inline constexpr uint32_t kDecalCorners = 0x827830C0;  // the memory with the corners of marks (holes, stains); two of them, 48 bytes each
    inline constexpr uint32_t kDecalCornersSecond = 0x827830F0;  // the second one
    inline constexpr uint32_t kDecalOrder = 0x82783108;  // the memory with the order in which these corners make triangles
    inline constexpr uint32_t kDecalOldMap = 0x82783118;  // what is left from the marks of the level before, or 0

    inline constexpr uint32_t kBrightnessSet = 0x827BB5A0;  // how bright the television's picture was made last: four numbers
    inline constexpr uint32_t kOwnColorPicture = 0x827BB5C8;  // the picture that shaders take for "the screen's colors", or -1
    inline constexpr uint32_t kOwnDirectionPicture = 0x827BB5CC;  // the one for "the screen's directions", or -1
    inline constexpr uint32_t kSortedParts = 0x827BB5F8;  // the parts to draw, sorted, two bytes each; +1032 how many, +1036 what they are sorted by

    inline constexpr uint32_t kShaderRoomNow = 0x827BBAA4;  // (2 bytes) the room of the level that the shaders draw now, or -1; two more follow
    // the store of letters: {(byte) it is there, +4 the first letter that is still kept, .., +24 memory {.., +4 and +6 (2 bytes) its size}, +28 the
    // picture, ..}
    inline constexpr uint32_t kLetterStore = 0x827BBAD8;
    inline constexpr uint32_t kOldestLetter = 0x827BBADC;  // in it: the first letter that is still kept
    inline constexpr uint32_t kLetterMemory = 0x827BBAF0;  // in it: the memory that the picture lies in
    inline constexpr uint32_t kLetterPicture = 0x827BBAF4;  // in it: the picture with the letters, or -1
    inline constexpr uint32_t kLetterPixel = 0x827BBAF8;  // in it: how wide and high one point of the picture is, as a part of 1
    inline constexpr uint32_t kLetterTable = 0x827BBB00;  // in it: the first letter of each of the groups, 2 bytes each

    // in it: the letters, 20 bytes each: {which one, +4 where, +8 size, +12 before, +14 after it (shorts), +16 and +18 (shorts) where it is in the
    // picture}
    inline constexpr uint32_t kLetters = 0x827BBF00;
    inline constexpr uint32_t kLetterPlaces = 0x827BBF04;  // in each: where it lies in memory
    inline constexpr uint32_t kLetterSizes = 0x827BBF08;  // in each: how many bytes
    inline constexpr uint32_t kLetterBefore = 0x827BBF0C;  // in each: the one before it in its group
    inline constexpr uint32_t kLetterAfter = 0x827BBF0E;  // in each: the one after it

    // the corners of particles for the graphics chip: how they are laid out, and the programs
    inline constexpr uint32_t kParticleCorners = 0x827BE794;
    // the shader that puts new particles into the chip's memory: its entry in the table
    inline constexpr uint32_t kParticleShaderEntry = 0x827BE7D4;
    inline constexpr uint32_t kParticleUpdateEntry = 0x827BE824;  // the shader that moves them
    inline constexpr uint32_t kTrailShaderEntry = 0x827BE9BC;  // the same for trails: the new points
    inline constexpr uint32_t kTrailUpdateEntry = 0x827BEA0C;  // and those that move
    inline constexpr uint32_t kTrailConstants = 0x827BEA10;  // which of the trail's numbers that shader gets
    inline constexpr uint32_t kTrailInputs = 0x827BEA84;  // which of them the shader that draws gets: {the definition, +4 the list ..}
    // the see-through things, sorted (shorts): {.., +2056 (short) how many, +2060 what they are sorted by}
    inline constexpr uint32_t kTransparentOrder = 0x827BEAC0;

    inline constexpr uint32_t kTransparentCount = 0x827BF2C8;  // (short) how many these are; also the mark for the shaders
    inline constexpr uint32_t kLightVolumeUpdateEntry = 0x827BF424;  // the shader that moves beams of light
    inline constexpr uint32_t kLightVolumeInputs = 0x827BF494;  // something about its numbers; emptied for each level (name unconfirmed)
    inline constexpr uint32_t kLightVolumeConstants = 0x827BF4B4;  // whose numbers were looked up last: {the definition, +4 where the chip has them}
    inline constexpr uint32_t kBeamUpdateEntry = 0x827BF694;  // the shader that moves beams
    inline constexpr uint32_t kBeamConstants = 0x827BF698;  // which of the beam's numbers that shader gets
    inline constexpr uint32_t kBeamInputs = 0x827BF704;  // something about its numbers; emptied for each level (name unconfirmed)
    inline constexpr uint32_t kBeamDrawInputs = 0x827BF724;  // which numbers the shader that draws beams gets: {the definition, +4 the list ..}
    inline constexpr uint32_t kViewTextures = 0x827BF7A0;  // the pictures that views inside the game are drawn into: the first one, or -1
    inline constexpr uint32_t kViewTextureThird = 0x827BF7A8;  // the third one, or -1

    inline constexpr uint32_t kMustAskVideoMode = 0x827C6108;  // (byte) 1 until the console was asked what the television can show
    // how each of the chip's 26 places for pictures is set now (how it is smoothed), 4 bytes each, or -1
    inline constexpr uint32_t kSamplerSettings = 0x827C6178;

    // how far that table went at the end of each step, 18 bytes for each; kRenderListLevel says how many steps there are (render_state_push and
    // render_state_pop)
    inline constexpr uint32_t kRenderListBegins = 0x827E88B8;
    inline constexpr uint32_t kParticleGravity = 0x827E8924;  // how strongly particles are pulled down on this level

    // the places of effects between two ticks, 56 bytes each: {(2 bytes) the next one, +2 bits, +4 what happens or the matrix}
    inline constexpr uint32_t kEffectSteps = 0x827E8C58;

    inline constexpr uint32_t kAirSettings = 0x827EA858;  // the colors and fog of the air for the shaders, 124 bytes
    inline constexpr uint32_t kNoFade = 0x827EA8D4;  // the usual color and strength (three numbers) when nothing fades

    // for each pass of the drawing: the particle systems {system, +4 which part}, 8 bytes each; +2560 how many
    inline constexpr uint32_t kParticlesToDraw = 0x827F1A10;

    inline constexpr uint32_t kLightFrame = 0x827FC35C;  // counts the pictures, for lights

    inline constexpr uint32_t kStencilMark = 0x828086B7;  // (byte) which mark the graphics chip puts on points now

    // the part of the picture that is drawn into now: {the picture, .., +8 {top, left, bottom, right}, .., the area as it was asked for}
    inline constexpr uint32_t kDrawnArea = 0x8281DA20;
    inline constexpr uint32_t kDrawnWindow = 0x8281DA28;  // in it: {top, left, bottom, right}, shorts
    inline constexpr uint32_t kStencilWay = 0x8281DAAC;  // which way of testing marks the graphics chip has now, or -1
    inline constexpr uint32_t kDepthWay = 0x8281DAB0;  // which way of testing the depth it has now
    inline constexpr uint32_t kAlphaWay = 0x8281DAB4;  // which way of testing how opaque a point is
    inline constexpr uint32_t kBlendWay = 0x8281DAB8;  // how new points are mixed with the picture now, 0 = not at all
    // what the graphics chip can do (D3DCAPS9, 304 bytes): {kind of device, number of the display, ..}
    inline constexpr uint32_t kDeviceCaps = 0x8281DAD0;
    inline constexpr uint32_t kDrawnViews = 0x8281DC04;  // the views that are drawn now, inside each other
    inline constexpr uint32_t kPaletteLight = 0x8281DC14;  // the light that render_set_palette_light works out: vectors of four numbers
    inline constexpr uint32_t kWaterCount = 0x8281DC64;  // how many pieces of water are seen
    // what the level's parts look like: {.., +4 for each part its lights, +68 its models, +132 pieces of 12 bytes, +6280 entries of 16 bytes, ..,
    // +30856 how many objects, +30860 which step, +30864 where each step begins, ..}
    inline constexpr uint32_t kDrawingSteps = 0x8281DC68;
    inline constexpr uint32_t kPartLights = 0x8281DC6C;  // in it: the tag content with the light of each part, or 0
    inline constexpr uint32_t kPartModels = 0x8281DCAC;  // in it: the model of each part

    // in kDrawingSteps: how many settings are saved, or which piece is drawn alone; then where the list of each step begins
    inline constexpr uint32_t kDrawingStep = 0x828254F4;
    inline constexpr uint32_t kWaterOrder = 0x82825548;  // the pieces of water, sorted: numbers

    inline constexpr uint32_t kRippleCorners = 0x82825D60;  // the ripples of the water for the graphics chip: {the buffer, .., +8 the plan}
    inline constexpr uint32_t kUnderwaterFog = 0x82825D7C;  // the fog under water for the shaders, numbers; +16 is kIsUnderwater
    inline constexpr uint32_t kIsUnderwater = 0x82825D8C;  // 1 while the camera is under water

    inline constexpr uint32_t kShaderObjectColor = 0x82825FA0;  // the color of the object that the shaders draw now, four numbers
    // the hands and weapons that a player sees of themselves: {whose they are or -1, +4 how many, +8 up to four, 3,340 bytes each}
    inline constexpr uint32_t kFirstPersonModels = 0x82825FB0;

    inline constexpr uint32_t kTargetsInUse = 0x82832A68;  // one bit for each picture that can be drawn into: it is taken
    inline constexpr uint32_t kFrameFence = 0x82832A84;  // which commands the graphics chip must have finished before the next picture
    inline constexpr uint32_t kDrawTargets = 0x82832A88;  // the pictures that can be drawn into, 80 bytes each: {.., +68 width, +72 height}
    inline constexpr uint32_t kDrawTargetSurfaces = 0x82832AD4;  // in it: the console's object for each
    inline constexpr uint32_t kDrawTargetTable = 0x82832AD8;  // in it: the table that drawing_table_find_entry gets

    inline constexpr uint32_t kGlowPicture = 0x82832E98;  // in it: the picture with the glow

    // the picture while something loads: {(byte) it is on, +1, +8 its thread, +28 since when, or -1, +32 and +36 how large, ..}
    inline constexpr uint32_t kLoadingPicture = 0x82833FC8;

    inline constexpr uint32_t kPictureDevice = 0x828368CC;  // the second graphics device: it makes pictures and shaders while the first one draws
    // the settings for how finely things are drawn: {bits, +8 how far away grass is drawn, 0 not at all, .., +48 ..}
    inline constexpr uint32_t kGraphicsChoices = 0x828368D0;
    inline constexpr uint32_t kMenuPixelShaders = 0x82836908;  // the simple shaders for the menus: those for the points
    inline constexpr uint32_t kMenuVertexShaders = 0x82836928;  // and those for the corners
    // for each kind of shape and shader how the corners are read: {four numbers, +16 one, .., +32 one, .., +48 one, ..}
    inline constexpr uint32_t kCornerDescriptions = 0x82836948;

    inline constexpr uint32_t kLensFlares = 0x82836EC8;  // the lens flares of this picture: {how many, +4 the entries, 80 bytes each, .., +21508 ..}

    inline constexpr uint32_t kRenderHeap = 0x8283C2D0;  // memory for one picture: {(byte) it is ready, +8 how much is used, +12 the memory, ..}
    inline constexpr uint32_t kRenderHeapUsed = 0x8283C2D8;  // in it: how much is used
    inline constexpr uint32_t kRenderHeapMemory = 0x8283C2DC;  // in it: the memory: matrices of bones and the like, 0x29000 bytes

    inline constexpr uint32_t kPictureHeightNow = 0x828652E0;  // how high the part is that a screenshot draws, 0 otherwise (name unconfirmed)
    inline constexpr uint32_t kScreenshotTarget = 0x828652EC;  // which picture a screenshot is drawn into, 13, or 0
    inline constexpr uint32_t kFadeColor = 0x8286531C;  // four numbers, how a group of objects is faded in; +16 the size of the part of the screen
    inline constexpr uint32_t kFadeSize = 0x8286532C;  // in it: {width, height ..}, shorts
    // the count of see-through things at the beginning of each view that is drawn inside others, 2 bytes each
    inline constexpr uint32_t kTransparentCounts = 0x82865334;
    // the see-through things to draw, 164 bytes each: {.., +152 the function that draws it, +156 two values for it}
    inline constexpr uint32_t kTransparentThings = 0x82865340;

    inline constexpr uint32_t kViewTextureNumbers = 0x8288E354;  // for each picture that a view inside the game is drawn into: its number, or -1
    inline constexpr uint32_t kScreenTexture = 0x8288E358;  // in it: the texture with the whole screen, or -1
    inline constexpr uint32_t kTextHasShadow = 0x8288E36C;  // (byte) 1 if letters are drawn with a shadow

    inline constexpr uint32_t kVisibilityTests = 0x82890574;  // questions to the graphics chip whether something can be seen

    inline constexpr uint32_t kVisibilityIsDone = 0x82897380;  // (byte) 1 when these questions were asked for this view

    inline constexpr uint32_t kDecalsAreFrozen = 0x828C29CC;  // (byte) 1 while marks (holes, stains) don't change (name unconfirmed)
    inline constexpr uint32_t kDecalNow = 0x828C29D0;  // the mark that is drawn now, for functions that its material calls

    inline constexpr uint32_t kDecalViewCounts = 0x828C37D8;  // how many marks each view draws

    inline constexpr uint32_t kDecalViewCountsSecond = 0x828C3FE0;  // and how many of the second kind
    inline constexpr uint32_t kEffectDamageList = 0x828C3FE8;  // the list that damage from effects goes into, or 0
    inline constexpr uint32_t kEffectPlaceCount = 0x828C3FEC;  // how many places of effects were brought up to date
    inline constexpr uint32_t kParticleCamera = 0x828C3FF0;  // what some particle systems are drawn with (the camera), 72 bytes
    inline constexpr uint32_t kEffectMessageCount = 0x828C4038;  // how many messages for the thread that draws there are about effects

    // the picture as a whole: {(byte) there is a new picture or a large one is made, +20 (byte) the chip counts, ..}
    inline constexpr uint32_t kFrameState = 0x828C4330;
    inline constexpr uint32_t kScreenshotWidth = 0x828C4334;  // in it: how wide the whole picture of a screenshot is
    inline constexpr uint32_t kScreenshotHeight = 0x828C4338;  // in it: how high
    inline constexpr uint32_t kScreenshotIsTaken = 0x828C4344;  // in it (byte): 1 while a large picture is taken; much is then drawn in the best way
    inline constexpr uint32_t kScreenshotIsFirst = 0x828C434A;  // in it (byte): 1 for the first of the pictures that are added
    inline constexpr uint32_t kScreenshotIsWhole = 0x828C4354;  // in it (byte): 1 if the picture is taken in one part
    inline constexpr uint32_t kScreenshotPartDone = 0x828C4358;  // in it: the function that is called after each part
    inline constexpr uint32_t kScreenshotToMemory = 0x828C435C;  // in it (byte): 1 if it goes into memory
    inline constexpr uint32_t kScreenshotTexture = 0x828C4360;  // in it: the texture that becomes the finished picture
    inline constexpr uint32_t kScreenshotWriteNumbers = 0x828C4394;  // in it: four numbers for writing into it
    inline constexpr uint32_t kScreenshotWhenDone = 0x828C43A4;  // in it: whom to tell when it is finished, or 0
    inline constexpr uint32_t kEffectLimits = 0x828C43A8;  // where the settings for how many effects there may be at once are, or 0
    inline constexpr uint32_t kEffectSources = 0x828C43AC;  // which facts an effect can ask for, one bit each
    inline constexpr uint32_t kDrawDataCount = 0x828C4434;  // how many entries the draw data of objects has, 2,048
    inline constexpr uint32_t kPlayerColorsForDraw = 0x828C4440;  // colors and marks of the player that is drawn now, 8 bytes (name unconfirmed)
    inline constexpr uint32_t kTargetLayers = 0x828C448C;  // how many layers of the picture are kept

    // the graphics device: the console's object for the graphics chip, with its commands and what the chip was told last
    inline constexpr uint32_t kGraphicsDevice = 0x828C4694;
    inline constexpr uint32_t kDepthTarget = 0x828C4698;  // which picture takes the depths now
    inline constexpr uint32_t kColorTargets = 0x828C469C;  // which picture is drawn into, in each of the four places
    inline constexpr uint32_t kColorTargetSecond = 0x828C46A0;  // the second one
    // (byte) 1 while the light is split into two pictures; 0 makes the next setting count in any case; +3 is kDepthWasReversed
    inline constexpr uint32_t kTargetsAreSplit = 0x828C46AC;
    inline constexpr uint32_t kDrawsWhole = 0x828C46AE;  // (byte) the setting of the display that was used last: one piece is enough
    inline constexpr uint32_t kDepthWasReversed = 0x828C46AF;  // (byte) which order of depths the chip was told
    inline constexpr uint32_t kSmoothingKind = 0x828C46B0;  // how finely edges are smoothed: 0 not, 1 two points, 2 four points
    inline constexpr uint32_t kPieceLayout = 0x828C46B4;  // into which pieces the picture is cut, because the chip's own memory is small
    // which of the players' parts of the screen counts when a picture to draw into is looked for
    inline constexpr uint32_t kTargetsShare = 0x828C46B8;
    inline constexpr uint32_t kDepthIsReversed = 0x828C46BC;  // (byte) 1: near is 1 and far is 0, which is more exact
    inline constexpr uint32_t kRasterizerIsReady = 0x828C46BD;  // (byte) 1 when the drawing was set up
    inline constexpr uint32_t kDrawingHasEnded = 0x828C46BE;  // (byte) 1 when the last picture was finished
    inline constexpr uint32_t kNeedsDepthPicture = 0x828C46BF;  // (byte) something that is drawn later needs the depths
    inline constexpr uint32_t kShaderThreads = 0x828C46C0;  // how many of the chip's threads work on corners, +4 on points, +8 and +12 two settings
    inline constexpr uint32_t kShaderThreadsWanted = 0x828C46C8;  // in it: two settings from the level's tag
    inline constexpr uint32_t kDepthBias = 0x828C46D0;  // how far things are moved in depth to lie on top of others
    // the view that is drawn now: {.., +4 its camera, .., +140 its picture, .., +332 where the camera is, +344 forward, +356 up, ..}
    inline constexpr uint32_t kViewNow = 0x828C46DC;
    inline constexpr uint32_t kEffectTime = 0x828C46E0;  // the time for moving pictures on things, in seconds
    inline constexpr uint32_t kDrawnOnTop = 0x828C46E4;  // (byte) 1 if something was drawn on top of the picture
    inline constexpr uint32_t kIsWholeSize = 0x828C46E5;  // (byte) 1 if the picture is always drawn whole
    inline constexpr uint32_t kNeedsColorPicture = 0x828C46E6;  // (byte) something that is drawn later needs the picture as it is now
    inline constexpr uint32_t kInFirstPass = 0x828C46E7;  // (byte) 1 while the first pass is drawn
    inline constexpr uint32_t kParticlesUseDepth = 0x828C46E8;  // (byte) 1 if particles bounce off what is seen in the picture
    inline constexpr uint32_t kShaderObjectIsKnown = 0x828C46EB;  // (byte) 0: the shaders' numbers must be set again for the next thing
    inline constexpr uint32_t kRenderMemory = 0x828C46EC;  // 512 KB for drawing, or 0
    inline constexpr uint32_t kLineCount = 0x828C46F8;  // how many lines there are to draw, 128 at most
    inline constexpr uint32_t kDepthRender = 0x828C46FC;  // render_debug_depth_render: which passes are drawn; less than 0: all of them in one pass
    inline constexpr uint32_t kExtraExposure = 0x828C4704;  // makes the whole picture brighter or darker, for tests
    inline constexpr uint32_t kShaderFade = 0x828C4708;  // how far the thing that is drawn now has faded
    inline constexpr uint32_t kShaderAskFunction = 0x828C470C;  // the function that the shaders ask for the values of kShaderObjectNow
    inline constexpr uint32_t kShadersAreReady = 0x828C4710;  // (byte) 1 when the shaders can be used
    inline constexpr uint32_t kFrameHasFence = 0x828C4711;  // (byte) 1 when kFrameFence is set
    inline constexpr uint32_t kKeepsBlending = 0x828C482D;  // (byte) 1 while materials may not change how colors are mixed and the depth is kept
    inline constexpr uint32_t kRecordsCommands = 0x828C482F;  // (byte) 1 while the commands for the chip are written down to be used again
    // how far the part that is drawn is moved in the whole picture (for screenshots), from left to right
    inline constexpr uint32_t kPictureMoveX = 0x828C4830;
    inline constexpr uint32_t kPictureMoveY = 0x828C4834;  // the same from top to bottom
    inline constexpr uint32_t kMustForgetPictures = 0x828C4838;  // (byte) 1: the pictures that were chosen last don't count
    inline constexpr uint32_t kLightmapShadowsAreOff = 0x828C4839;  // (byte) a cinematic has turned the shadows of the level's own light on or off
    inline constexpr uint32_t kAmbientLightTest = 0x828C483C;  // for tests: 0 the right light, 1 to .. a color
    // (byte) a switch for tests: the chip must finish the particles at once (name unconfirmed)
    inline constexpr uint32_t kParticlesSendAtOnce = 0x828C4841;
    inline constexpr uint32_t kTrailsSendAtOnce = 0x828C4842;  // (byte) the same for trails (name unconfirmed)
    inline constexpr uint32_t kFadePartsWereAdded = 0x828C4843;  // (byte) 1 when things were added that fade in
    // how many see-through things there are in the list; +2 (2 bytes) the count that is noted when a view begins inside another
    inline constexpr uint32_t kTransparentThingCount = 0x828C4844;
    inline constexpr uint32_t kFadeHasBegun = 0x828C4848;  // (byte) 1 when the picture for fading in is ready
    inline constexpr uint32_t kBeamsSendAtOnce = 0x828C484A;  // (byte) the same switch for beams (name unconfirmed)
    inline constexpr uint32_t kSortingTest = 0x828C484C;  // (2 bytes) a switch for tests: how to sort what is drawn
    inline constexpr uint32_t kKeepsStates = 0x828C484E;  // (byte) 1 while the settings of the chip are kept after something was drawn
    inline constexpr uint32_t kSortedCount = 0x828C4850;  // how many see-through things were sorted already
    inline constexpr uint32_t kViewTextureList = 0x828C4854;  // the pictures that views inside the game are drawn into: a table, 40 bytes for each
    inline constexpr uint32_t kGraphicsDeviceMade = 0x828C485C;  // the graphics device, for the functions that make buffers and pictures
    inline constexpr uint32_t kScreenTextureIsUsed = 0x828C4874;  // bits: which of the pictures that views are drawn into are really looked at
    inline constexpr uint32_t kCameraNow = 0x828C4878;  // the camera, 64 bytes, a copy that is moved a little
    inline constexpr uint32_t kDrawListData = 0x828C48BC;  // the list that is filled now: what its see-through things are
    inline constexpr uint32_t kDrawListBits = 0x828C48C0;  // bits about it: what comes later

    inline constexpr uint32_t kChipUser = 0x82948F68;  // who may use the graphics chip: 0 nobody has it, 1 the main thread, 2 always the main one

    inline constexpr uint32_t kViewNotes = 0x829E7EA0;  // what is noted while a view is worked out, 0x30E80 bytes

    // in it: where that is: {(2 bytes) how many rooms, .., +160 the tree of them, .., +0x2FC48 which view}
    inline constexpr uint32_t kViewNotesPlace = 0x82A18D10;
    inline constexpr uint32_t kSearchNotes = 0x82A18D30;  // what each thread notes while it searches the level, 50,196 bytes each

    inline constexpr uint32_t kDecalClusters = 0x82A31558;  // for each part of the level one bit for each piece whose marks are there, 32 bytes each

    inline constexpr uint32_t kEffectNotes = 0x82A31760;  // what each thread notes about effects; two lists for several threads begin at +10240

    inline constexpr uint32_t kDeviceThread = 0x830E9FD4;  // which thread may use the graphics device now, or -1
    inline constexpr uint32_t kScreenPictures = 0x830EA118;  // {how many pictures were shown, 64 bits, .., +20 which one was the last, ..}
    // how many times the screen is drawn for each picture: decides how fast the game may be
    inline constexpr uint32_t kScreenRefreshes = 0x830EA174;
    inline constexpr uint32_t kFrameTimes = 0x830EA1A0;  // what each part of the last pictures has cost, 40 bytes each

    inline constexpr uint32_t kPlayerViews = 0x830EB500;  // the views of the players at this console, one for each: {(functions) .., ..}

    // render_postprocess_hue: how scripts change the picture's colors: hue and what follows; kept while the state of the game changes
    inline constexpr uint32_t kScreenColorsKept = 0x830F5C80;
    // what was drawn last: {(byte) it is known, +4 the material, +8 .., +12 in which way}; not known = choose everything again
    inline constexpr uint32_t kLastMaterial = 0x830F5D20;
    // the recorded commands for shaders and the questions to the chip whether something is hidden
    inline constexpr uint32_t kShaderRecords = 0x830F5D70;

    inline constexpr uint32_t kDeviceMemory = 0x8313CD7C;  // memory for the drawing, or 0
    inline constexpr uint32_t kDeviceHeap = 0x8313CD84;  // what gives out pieces of it, or 0
    inline constexpr uint32_t kDeviceBlock = 0x8313CD8C;  // the block that holds it, or 0
    inline constexpr uint32_t kVisibleClusters = 0x8313CEC0;  // which pieces of the level are seen, one bit each, 32 bytes for each part

    inline constexpr uint32_t kParticleBuffers = 0x8313D924;  // particles for the graphics chip: {.., +1064 how many wait}
    inline constexpr uint32_t kParticleTables = 0x8313D930;  // how the shaders get the numbers of particles

    inline constexpr uint32_t kContrailBuffers = 0x8313E324;  // the same for points of trails: {.., +840 how many wait}

    inline constexpr uint32_t kTextPicture = 0x8313E5A0;  // the picture with the letters and how text is drawn: {(byte) it is ready, .., +40 ..}

    inline constexpr uint32_t kVideoMode = 0x8319A56C;  // what the console says about the screen, 48 bytes; +12 how wide .., 0 = not asked yet
}
