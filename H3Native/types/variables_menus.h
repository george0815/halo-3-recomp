// The game's own variables: menus, texts, letters, the users and what is stored for them, the display in the game.
// One name for each variable, used by all natives. The value is the variable's address in the game's memory: Load32(kName) reads it.
//
// Comments: "+4" is the place of something in the variable (4 bytes behind its beginning), {a, b, .., +8 c} what lies there one after the
// other. "In it" means: a part of the variable above, with a name of its own because functions use its address directly.
// "(name unconfirmed)": we aren't sure what it is.

#pragma once

#include <cstdint>

namespace h3::native::vars
{
    inline constexpr uint32_t kLookedAtEffect = 0x82744F88;  // Forge: the effect at the place that a player looks at, or -1

    inline constexpr uint32_t kSavedFilmSettings = 0x8275DDEC;  // bits; the first one says how players are shown
    // what the texts about saving name: {what is saved, +4 the map's variant, +8 the game's variant, +12 the campaign's map (texts), +16 how
    // difficult}
    inline constexpr uint32_t kSaveTexts = 0x8275DDF0;
    inline constexpr uint32_t kSaveTextMapVariant = 0x8275DDF4;  // in it: the name of the changed map (a text), or 0
    inline constexpr uint32_t kSaveTextGameVariant = 0x8275DDF8;  // in it: the name of the rules (a text), or 0
    inline constexpr uint32_t kSaveTextCampaignMap = 0x8275DDFC;  // in it: the name of the campaign's map (a text), or 0
    inline constexpr uint32_t kSaveTextDifficulty = 0x8275DE00;  // in it: how difficult the campaign is, 0 to 3
    inline constexpr uint32_t kFillInMapVariantName = 0x8275DE04;  // puts the changed map's name into a text in place of "<map_variant_name"
    inline constexpr uint32_t kFillInGameVariantName = 0x8275DE18;  // the same for "<game_variant_name", the name of the rules
    inline constexpr uint32_t kFillInCampaignMapName = 0x8275DE2C;  // the same for "<campaign_map_name"
    inline constexpr uint32_t kFillInDifficulty = 0x8275DE40;  // the same for "<difficulty"

    // (byte) 1 when the file with the settings of the network couldn't be had, so that those in the program are used
    inline constexpr uint32_t kNetworkSettingsAreMissing = 0x827A07AC;
    inline constexpr uint32_t kHasNetworkSettings = 0x827A07AD;  // (byte) 1 when that file has come

    // the state of the menus: {bits, +4 a stored game to load, or -1, +8 the time, +12 how often menus were opened, +20 the tick when it goes on, +24
    // which campaign and +28 map is shown, ..}
    inline constexpr uint32_t kMenuState = 0x827BF87C;
    inline constexpr uint32_t kResumingUser = 0x827BF880;  // in it: which user goes on with a stored game, or -1
    inline constexpr uint32_t kMenuTime = 0x827BF884;  // in it: the time for the menus, in thousandths of a second
    inline constexpr uint32_t kShownCampaign = 0x827BF894;  // in it: which campaign is shown
    inline constexpr uint32_t kShownMap = 0x827BF898;  // in it: which map is shown
    inline constexpr uint32_t kMenuStartLock = 0x827BF8B8;  // a number that is exchanged with 0 when the menus start (name unconfirmed)
    inline constexpr uint32_t kTextLists = 0x827BF8BC;  // the lists of texts, 272 bytes each: {the tag, +4 its number, ..}
    inline constexpr uint32_t kTextListNumbers = 0x827BF8C0;  // in each: its number

    inline constexpr uint32_t kTextListCount = 0x827C1ABC;  // how many lists of texts there are
    inline constexpr uint32_t kMainMenuChoice = 0x827C1AC0;  // which line of the main menu was pressed, or -1
    inline constexpr uint32_t kIsMusicMessageShown = 0x827C1AC8;  // (byte) 1 while the menu says that the player's own music plays in the campaign
    inline constexpr uint32_t kStoredListMemory = 0x827C1B88;  // the store for the lists of stored files
    inline constexpr uint32_t kOfferRequest = 0x827C1C34;  // the request for the server's list of what can be played or bought

    inline constexpr uint32_t kContentRequest = 0x827C32C4;  // the request for what can be bought
    inline constexpr uint32_t kShopRequest = 0x827C33F0;  // the request to show the shop
    inline constexpr uint32_t kLobbyMustSearch = 0x827C3424;  // (byte) 1 if the search for players goes on when the lobby opens
    inline constexpr uint32_t kTextTagComment = 0x827C3508;  // reads "<!--" in a text from the server
    inline constexpr uint32_t kTextTagBreak = 0x827C3514;  // reads "<br"
    inline constexpr uint32_t kTextTagParagraph = 0x827C3520;  // reads "<p"
    inline constexpr uint32_t kTextTagParagraphEnd = 0x827C352C;  // reads "</p"
    inline constexpr uint32_t kTextTagDivision = 0x827C3538;  // reads "<div"
    inline constexpr uint32_t kTextTagDivisionEnd = 0x827C3544;  // reads "</div"
    inline constexpr uint32_t kTextTagFont = 0x827C3550;  // reads "<font"
    inline constexpr uint32_t kTextTagFontEnd = 0x827C355C;  // reads "</font"
    inline constexpr uint32_t kTextTagColor = 0x827C3568;  // reads "<color"
    inline constexpr uint32_t kTextTagColorEnd = 0x827C3574;  // reads "</color"
    inline constexpr uint32_t kFillInBuildNumber = 0x827C3580;  // puts the game's version into a text in place of "<build_number"
    inline constexpr uint32_t kFillInVersionNumber = 0x827C3594;  // the same for "<version_number"
    inline constexpr uint32_t kFillInGamertag0 = 0x827C35A8;  // the same for "<controller0_gamertag"
    inline constexpr uint32_t kFillInGamertag1 = 0x827C35BC;  // the same for "<controller1_gamertag"
    inline constexpr uint32_t kFillInGamertag2 = 0x827C35D0;  // the same for "<controller2_gamertag"
    inline constexpr uint32_t kFillInGamertag3 = 0x827C35E4;  // the same for "<controller3_gamertag"
    inline constexpr uint32_t kFillInDayOfWeek = 0x827C35F8;  // the same for "<day_of_week"
    inline constexpr uint32_t kFillInDay = 0x827C360C;  // the same for "<day"
    inline constexpr uint32_t kFillInMonthName = 0x827C3620;  // the same for "<month_name"
    inline constexpr uint32_t kFillInMonth = 0x827C3634;  // the same for "<month"
    inline constexpr uint32_t kFillInYear = 0x827C3648;  // the same for "<year"
    inline constexpr uint32_t kFillInTimeWithSeconds = 0x827C365C;  // the same for "<time_hms"
    inline constexpr uint32_t kFillInTime = 0x827C3670;  // the same for "<time_hm"

    inline constexpr uint32_t kRankTable = 0x827C8748;  // the ranks in the order of their worth, four grades for each

    inline constexpr uint32_t kControllerHasGone = 0x82897580;  // (bytes) for each user: they were told that their controller has gone
    // what the menus are about to do: {.., +12 the message that is shown, +16 (byte) go on, +20 how far, +24 which player, +28 keep it, +36 to +52
    // messages about signing in and joining}
    inline constexpr uint32_t kPendingJoin = 0x82897588;
    inline constexpr uint32_t kPendingJoinProblem = 0x82897594;  // in it: a message about joining, or -1
    inline constexpr uint32_t kPendingJoinIsOn = 0x82897598;  // in it (byte): 1 = go on with the stored game or join
    inline constexpr uint32_t kPendingJoinReason = 0x8289759C;  // in it: why joining another lobby has failed
    inline constexpr uint32_t kNoticeUser = 0x828975B0;  // which user the message about guests is for, or -1
    inline constexpr uint32_t kNoticeSecond = 0x828975B4;  // a number of the messages about signing in, or -1
    inline constexpr uint32_t kNoticeThird = 0x828975B8;  // another one, or -1
    inline constexpr uint32_t kNoticeNumber = 0x828975BC;  // which message is shown, or -1
    // the display of the player that is drawn now: {.., +128 the edges of the picture, +136 how wide, +140 how high, +144 where its settings are, ..,
    // +164 zoom, .., +172 the colors, ..}
    inline constexpr uint32_t kDisplayNow = 0x828977A0;
    inline constexpr uint32_t kDisplayWidth = 0x82897828;  // in it: how wide the picture is
    inline constexpr uint32_t kDisplayHeight = 0x8289782C;  // in it: how high it is
    inline constexpr uint32_t kDisplayLook = 0x8289784C;  // in it: which look the display has (Spartan, Elite, ..)
    // what is read or written for each user's profile, 360 bytes each: {the memory, +4 the work of reading, +8 the one of writing}
    inline constexpr uint32_t kProfileReads = 0x82897860;

    // (byte) 1 in a test version of the game. Nobody sets it: in the finished game it is always 0
    inline constexpr uint32_t kIsTestVersion = 0x828C48D8;
    inline constexpr uint32_t kDisplayHasNoise = 0x828C48DB;  // (byte) 1 if the display draws a noise into the picture
    // the settings of the display ("chud"): {how many looks, +4 those, 520 bytes each, .., +48 how many hints, +52 those, .., +88 icons, .., +188
    // pictures}, or 0
    inline constexpr uint32_t kDisplaySettings = 0x828C48DC;
    // the subtitles: {bits, +4 what kind of letters, +8 where they stand, +12 five lines, 12 bytes each}
    inline constexpr uint32_t kCaptions = 0x828C48E0;
    inline constexpr uint32_t kCaptionFont = 0x828C48E4;  // in it: what kind of letters, 9
    inline constexpr uint32_t kCaptionPlace = 0x828C48E8;  // in it: where they stand
    inline constexpr uint32_t kCaptionLines = 0x828C48EC;  // in it: the five lines {(2 bytes) bits, .., +8 since when}
    inline constexpr uint32_t kLastInputTime = 0x828C4928;  // when something was pressed the last time; the menus wait from then on
    // the menus' memory, or 0: {.., +44 how much is free, .., +52 the first piece, +56 the last one}
    inline constexpr uint32_t kMenuMemory = 0x828C492C;
    inline constexpr uint32_t kUserSlotStates = 0x828C494C;  // for each of a few slots what it is busy with

    // the letters: {(byte) in use, +2 (byte) only the simple ones, +4 the language, .., +16 the file, .., +344 the address of the head of the file},
    // 0x815C bytes
    inline constexpr uint32_t kFonts = 0x8293DDF0;
    inline constexpr uint32_t kUsesEmergencyFont = 0x8293DDF2;  // in it (byte): 1 when only the simple letters of the program are used
    inline constexpr uint32_t kFontLanguage = 0x8293DDF4;  // in it: the language whose letters are loaded, or -1
    inline constexpr uint32_t kFontFile = 0x8293DE00;  // in it: what is known about the file with the letters, 328 bytes
    inline constexpr uint32_t kFontHeader = 0x8293DF48;  // in it: where the head of that file is in memory, or 0

    // which letters are in the picture with the letters: goes into the thread's own set of addresses
    inline constexpr uint32_t kLettersInPicture = 0x8296E7A0;
    inline constexpr uint32_t kFontCacheIsReady = 0x8296E7B4;  // 1 when it may be used
    // {1 when they are ready, how often this was done, eight blocks of the file with the letters}
    inline constexpr uint32_t kFontBlocks = 0x8296E7B8;

    inline constexpr uint32_t kStoredFilesAreReady = 0x82F02FD0;  // (byte) 1 when the lists of stored files are there
    // what each user can store files on and what is there, 672 bytes each: {the user, +4 the work, .., +664 bits, ..}
    inline constexpr uint32_t kStoredFiles = 0x82F02FD8;

    inline constexpr uint32_t kStoredFilesBits = 0x82F03270;  // in it: bits; 2 = the files are known

    // where each user stores their files, and the question about it, 40 bytes for each: {.., +4 the storage that they have chosen, +8 the user, +12
    // its functions, .., +18 the state}
    inline constexpr uint32_t kSignInWork = 0x82F03A58;
    inline constexpr uint32_t kSignInWorkMark = 0x82F03A5C;  // in it: the chosen storage, or 0xCACACACA = none
    inline constexpr uint32_t kSignInWorkUser = 0x82F03A60;  // in it: for which user, or -1
    inline constexpr uint32_t kSignInWorkFunctions = 0x82F03A64;  // in it: its functions
    inline constexpr uint32_t kSignInWorkState = 0x82F03A6A;  // in it (2 bytes): 1 to 3 while the question is open

    // what is saved with a name that the player types, three times 2,408 bytes: {1 = it waits, ..}
    inline constexpr uint32_t kNamesWanted = 0x8313E5A4;

    // the four users of this console, 2,512 bytes each: {(2 bytes) bits, +2 (2 bytes) their player, +8 their settings, .., +64 the difficulty,
    // .., +152 and +156 the skulls, .., +208 their armor, .., +2448 where they store things}
    inline constexpr uint32_t kConsoleUsers = 0x831401E8;
    inline constexpr uint32_t kUserPlayer = 0x831401EA;  // in it (2 bytes): the player whom they control
    inline constexpr uint32_t kUserSettingsKept = 0x831401F0;  // in it: their settings
    inline constexpr uint32_t kUserDifficulty = 0x83140228;  // in it: the difficulty that they play with
    inline constexpr uint32_t kUserGoldSkulls = 0x83140280;  // in it: which gold skulls they have found, one bit each
    inline constexpr uint32_t kUserSilverSkulls = 0x83140284;  // in it: which silver ones
    inline constexpr uint32_t kUserColor = 0x831402B8;  // in it: the first color of their armor
    inline constexpr uint32_t kUserSpecies = 0x831402C4;  // in it: 0 human, 1 Elite
    inline constexpr uint32_t kUserCountry = 0x83140308;  // in it: the number of the country that they live in
    // in it: what kind of player they are, as they chose it for the console: 0 nothing, 1 recreation, 2 professional, 3 family, 4 underground
    inline constexpr uint32_t kUserPlayerKind = 0x8314030C;

    inline constexpr uint32_t kUserName = 0x83140B78;  // in it: their name, 16-bit letters

    inline constexpr uint32_t kControllerUsers = 0x83142928;  // for each controller whom it belongs to; below 0 or 4 nobody
    inline constexpr uint32_t kUsersAreReady = 0x83142938;  // (byte) 1 when the users are there, or all have changed
    // the menus that are open: {.., +4 .., +8 the screens of the five windows, 10 each, +208 how many screens each has, +284 the script of the menu,
    // +288 how dark the screen is, +292 (byte) it stays so}
    inline constexpr uint32_t kMenus = 0x83142940;
    inline constexpr uint32_t kMenuScreens = 0x83142948;  // in it: the screens
    inline constexpr uint32_t kMenuScreenCounts = 0x83142A10;  // in it: how many screens each window has
    inline constexpr uint32_t kMenuScript = 0x83142A5C;  // in it: the script that runs for the open menu, or -1
    inline constexpr uint32_t kMenuFade = 0x83142A60;  // in it: how dark the screen is, 0 to 1
    inline constexpr uint32_t kMenuFadeIsOn = 0x83142A64;  // in it (byte): 1 while the menus fade or the screen stays dark
    inline constexpr uint32_t kMenuFadeEnds = 0x83142A65;  // in it (byte): 1 if the picture comes back by itself
    // the messages to the menus: {the free ones, .., +192 the first that waits, +196 the first free one, .., +204 (byte) the console shows a page of
    // its own}
    inline constexpr uint32_t kMenuMessages = 0x83142A68;
    inline constexpr uint32_t kMenuMessagesFirst = 0x83142B28;  // in it: the first message that waits
    inline constexpr uint32_t kMenuMessagesFree = 0x83142B2C;  // in it: the first one that isn't used
    inline constexpr uint32_t kGuideIsOpen = 0x83142B34;  // in it (byte): 1 while the console shows a page of its own (keyboard, guide)
    inline constexpr uint32_t kFillInCount = 0x83142B38;  // how many texts there are that the menus can fill in
    inline constexpr uint32_t kFillInNames = 0x83142B3C;  // what is written for them in a text, 8 bytes each
    inline constexpr uint32_t kFillInOwners = 0x83142B40;  // who knows the text, 8 bytes each

    // the messages that the menus show to the players, 1,060 bytes each: {(byte) it runs, .., +28 for which user}
    inline constexpr uint32_t kPlayerMessages = 0x83143B50;

    // what is chosen in the lobby: {(byte) .., +12 the settings for matches, 0xFA44 bytes, ..}
    inline constexpr uint32_t kLobbyChoices = 0x8314BFD8;
    inline constexpr uint32_t kLobbyMatchSettings = 0x8314BFE4;  // in it: the settings for matches from before

    inline constexpr uint32_t kLobbyMatchSettingsUsed = 0x8315BA28;  // in it (byte): 0 = kLobbyMatchSettings must be taken again
    // what is known about each user's record and files on the internet, 4,176 bytes each: {the user, +4 (byte) they have signed in, +20 (byte) it was
    // loaded, +24 how far, +32 whose it is, .., +4172 (byte) it is loading}
    inline constexpr uint32_t kUserRecords = 0x8315BA30;
    inline constexpr uint32_t kUserRecordIsThere = 0x8315BA44;  // in it (byte): 1 = it was loaded
    inline constexpr uint32_t kUserRecordState = 0x8315BA48;  // in it: how far fetching it is
    inline constexpr uint32_t kUserRecordAccount = 0x8315BA50;  // in it: whose it is

    inline constexpr uint32_t kUserRecordLoads = 0x8315CA7C;  // in it (byte): 1 while it is loading

    inline constexpr uint32_t kDynamicPictures = 0x8315FB70;  // the pictures that are made while the game runs: a table
    inline constexpr uint32_t kStoredPicture = 0x8315FB7C;  // the picture that is stored: {where its memory is, ..}
    inline constexpr uint32_t kStoredPictureData = 0x8315FB80;  // in it: where the picture stands there
    inline constexpr uint32_t kStoredPictureSize = 0x8315FB84;  // in it: its size
    inline constexpr uint32_t kStoredPictureStart = 0x8315FB88;  // in it: where the memory begins
    inline constexpr uint32_t kSmallPicture = 0x8315FB90;  // in it: where the small picture stands
    inline constexpr uint32_t kSmallPictureRoom = 0x8315FB94;  // in it: its room
    inline constexpr uint32_t kPackedPicture = 0x8315FB98;  // in it: where the packed picture stands
    inline constexpr uint32_t kPackedPictureRoom = 0x8315FB9C;  // in it: its room
    inline constexpr uint32_t kPackedPictureSize = 0x8315FBA0;  // in it: how many bytes it has
    inline constexpr uint32_t kPackedPictureIsThere = 0x8315FBA4;  // in it (byte): 1 when there is one
    inline constexpr uint32_t kSmallPictureWidth = 0x8315FBAA;  // in it (2 bytes): its width
    inline constexpr uint32_t kSmallPictureHeight = 0x8315FBAC;  // in it (2 bytes): its height
}
