// The game's own variables: the network: connections, sessions, looking for players, voices, servers.
// One name for each variable, used by all natives. The value is the variable's address in the game's memory: Load32(kName) reads it.
//
// Comments: "+4" is the place of something in the variable (4 bytes behind its beginning), {a, b, .., +8 c} what lies there one after the
// other. "In it" means: a part of the variable above, with a name of its own because functions use its address directly.
// "(name unconfirmed)": we aren't sure what it is.

#pragma once

#include <cstdint>

namespace h3::native::vars
{
    inline constexpr uint32_t kNetworkFilesVersion = 0x8273A8FC;  // goes up when new files (news, settings) have come from the network

    inline constexpr uint32_t kReportsAreAllowed = 0x827A07B8;  // (byte) whether reports about the game may be sent to the server
    inline constexpr uint32_t kReportServer = 0x827A07BC;  // the server that gets them (an object with functions)

    inline constexpr uint32_t kReportStream = 0x827A1590;  // the stream that a report is sent through

    inline constexpr uint32_t kReportPackedSize = 0x827AC5F0;  // how many bytes the packed report has

    inline constexpr uint32_t kReportListener = 0x827AC838;  // whom to tell how the sending ended: a function, or 0
    inline constexpr uint32_t kReportStep = 0x827AC848;  // what is being done with the report: 0 nothing, ..
    inline constexpr uint32_t kReportAddress = 0x827AC84C;  // which server is asked for
    inline constexpr uint32_t kReportConnection = 0x827AC850;  // the connection to it, or -1
    inline constexpr uint32_t kReportTries = 0x827AC854;  // how often it was tried already, 3 at most
    inline constexpr uint32_t kReportPause = 0x827AC858;  // after how many seconds to try again, or -1
    inline constexpr uint32_t kReportNextTry = 0x827AC85C;  // the time of the next try, or -1

    inline constexpr uint32_t kSystemSessionTasks = 0x827ADCC8;  // one bit for each kind of work that some of the console's sessions waits for
    // what the console's own code knows about each session, 1,592 bytes each: {what kind, +4 which user has made it, +8 flags, ..}
    inline constexpr uint32_t kSystemSessions = 0x827ADCD0;
    inline constexpr uint32_t kSystemSessionUser = 0x827ADCD4;  // in it: which user has made the session
    // in it: 1 the entry is used, 16 it exists at the service, 128 this console is the host, ..
    inline constexpr uint32_t kSystemSessionFlags = 0x827ADCD8;
    inline constexpr uint32_t kSystemSessionUnderWay = 0x827ADCDC;  // in it (2 bytes): which work is under way, one bit for each kind
    inline constexpr uint32_t kSystemSessionToDo = 0x827ADCDE;  // in it (2 bytes): which work is to be done
    inline constexpr uint32_t kSystemSessionTriedAt = 0x827ADDD8;  // in it, 8 bytes for each kind of work: when the last try failed
    // in it: how the session shall be: {options: 1 this console is the host, 2 only friends may join, 512 closed, ..}
    inline constexpr uint32_t kSystemSessionWanted = 0x827ADDE4;
    inline constexpr uint32_t kSystemSessionPlayersWanted = 0x827ADE40;  // in it: who shall be in the session, 16 entries of 16 bytes
    inline constexpr uint32_t kSystemSessionAsked = 0x827ADF40;  // in it: how it was in the last task, 352 bytes
    inline constexpr uint32_t kSystemSessionAskedOptions = 0x827ADF44;  // in that: the options
    inline constexpr uint32_t kSystemSessionAskedOpen = 0x827ADF48;  // in that: how many places are for everybody
    inline constexpr uint32_t kSystemSessionAskedPrivate = 0x827ADF4C;  // in that: how many places are kept for friends
    inline constexpr uint32_t kSystemSessionAskedAddress = 0x827ADF50;  // in that: how others reach the session, 60 bytes
    inline constexpr uint32_t kSystemSessionAskedNumber = 0x827ADF90;  // in that: its number
    inline constexpr uint32_t kSystemSessionAskedHandle = 0x827ADF98;  // in that: the console's handle for it
    inline constexpr uint32_t kSystemSessionDone = 0x827AE0A0;  // in it: how the session is at the service now, 352 bytes
    inline constexpr uint32_t kSystemSessionDoneOptions = 0x827AE0A4;  // in that: the options
    inline constexpr uint32_t kSystemSessionDoneOpen = 0x827AE0A8;  // in that: how many places are for everybody
    inline constexpr uint32_t kSystemSessionDonePrivate = 0x827AE0AC;  // in that: how many places are kept for friends
    // in that: how others reach the session, 60 bytes; it begins with the session's id
    inline constexpr uint32_t kSystemSessionDoneAddress = 0x827AE0B0;
    inline constexpr uint32_t kSystemSessionDoneNumber = 0x827AE0F0;  // in that: its number
    inline constexpr uint32_t kSystemSessionDoneHandle = 0x827AE0F8;  // in that: the console's handle for it, 0 if there is none
    inline constexpr uint32_t kSystemSessionDonePlayers = 0x827AE100;  // in that: who is in it at the service
    inline constexpr uint32_t kSystemSessionChangedPlayers = 0x827AE200;  // in it: whom the last task was about
    inline constexpr uint32_t kSystemSessionChangedCount = 0x827AE2A0;  // in it: how many these were
    inline constexpr uint32_t kSystemSessionIsNewHost = 0x827AE2A4;  // in it (byte): 1 when this console takes over as host
    inline constexpr uint32_t kSystemSessionWasHost = 0x827AE2A5;  // in it (byte): whether it was the host before
    inline constexpr uint32_t kSystemSessionNewAddress = 0x827AE2A6;  // in it: how others find the session after the host has changed, 60 bytes

    // what was fetched from the server, 180 bytes for each entry; its first byte says whether it is ready
    inline constexpr uint32_t kWebCache = 0x827B0ECC;

    inline constexpr uint32_t kMemoryLeft = 0x827C6008;  // how much memory was free at the last count, or -1 (name unconfirmed)

    inline constexpr uint32_t kPackBufferSecret = 0x827D1F18;  // 4096 bytes: a piece of a file after it was made secret

    inline constexpr uint32_t kPackBufferPacked = 0x827D2F18;  // 4096 bytes: the same piece before, packed

    inline constexpr uint32_t kPackBufferPlain = 0x827D3F18;  // 4096 bytes: before it was packed

    // what the console was asked to do: {.., +28 its state, +32 the console's answer, +36 (byte) it is over}
    inline constexpr uint32_t kSystemTasks = 0x827E7CC0;

    inline constexpr uint32_t kTransportIsReady = 0x827FC368;  // (byte) 1 when the console's network library runs
    inline constexpr uint32_t kTransportIsOpen = 0x827FC369;  // (byte) 1 while the network is open
    inline constexpr uint32_t kTransportAddress = 0x827FC36A;  // the address of this console, 36 bytes
    inline constexpr uint32_t kOwnAddress = 0x827FC3B0;  // the first part of the console's own address, 6 bytes
    inline constexpr uint32_t kNetworkIsReady = 0x827FC4F8;  // (byte) 1 while the memory for the network is there and network games can be played
    inline constexpr uint32_t kNetworkIsRead = 0x827FC4F9;  // (byte) 1 while messages from other consoles are read

    inline constexpr uint32_t kSignedInPlayers = 0x82806460;  // the four users: {(byte) is there, .. see below}, 72 bytes each
    inline constexpr uint32_t kSignedInCanGoOnline = 0x82806461;  // in it (byte): their account may use the online service
    inline constexpr uint32_t kSignedInIsOnline = 0x82806462;  // in it (byte): they may play online

    // the state of the game that several consoles share: {(byte) it is on, .., +3 (byte) connected, .., +12 .., +20 the world, ..}
    inline constexpr uint32_t kSimulation = 0x82808560;
    inline constexpr uint32_t kSimulationLostEvents = 0x82808561;  // in it (byte): 1 if there was no room for a message
    inline constexpr uint32_t kSimulationIsConnected = 0x82808563;  // in it (byte): 1 while the match with the others goes on (name unconfirmed)
    inline constexpr uint32_t kSimulationIsStarting = 0x8280856C;  // in it (byte): 1 just after a level was loaded
    inline constexpr uint32_t kSimulationIsEnding = 0x8280856D;  // in it (byte): 1 while the shared game ends or its first state has been sent
    inline constexpr uint32_t kSimulationIsStopped = 0x8280856F;  // in it (byte): 1 while no player may be added
    inline constexpr uint32_t kSimulationIsFilmed = 0x82808570;  // in it (byte): 1 while a film is recorded
    inline constexpr uint32_t kSimulationRoundIsOver = 0x82808572;  // in it (byte): 1 when the round is over
    // in it: where the state that all consoles share is ("world"), or 0: {.., +4 the shared objects, +8 this console's role, .., +13 its own address,
    // .., +55 (byte)}
    inline constexpr uint32_t kSimulationWorld = 0x82808574;
    inline constexpr uint32_t kSimulationWatcher = 0x82808578;  // in it: who watches which consoles take part
    inline constexpr uint32_t kSimulationTypes = 0x8280857C;  // in it: where the table with the functions for each kind of shared thing is

    inline constexpr uint32_t kNetworkMemoryUsed = 0x82808780;  // how much memory the network code has taken
    inline constexpr uint32_t kNetworkMemoryLowest = 0x82808784;  // the lowest address of it
    inline constexpr uint32_t kNetworkMemoryHighest = 0x82808788;  // the highest address of it
    // (byte) 1 if each console works out the game itself and is corrected by the host (name unconfirmed)
    inline constexpr uint32_t kSimulationIsDistributed = 0x8280878C;
    inline constexpr uint32_t kSimulationMemory = 0x82808790;  // the memory for the shared game
    inline constexpr uint32_t kSimulationViews = 0x82808794;  // the memory for what is known about the other consoles
    inline constexpr uint32_t kSimulationViewParts = 0x82808798;  // the memory for the larger parts of it, or 0
    // the store for the memory of everything that has to do with the network: {who gives it, +4 how many pieces are given out}
    inline constexpr uint32_t kNetworkHeap = 0x828087A0;
    // numbers that the game loads from its servers: how long to wait, how much to send .., 4,500 bytes or more
    inline constexpr uint32_t kNetworkSettings = 0x828087A8;
    // when the best console is chosen as a match's host: how good its connections must be at least
    inline constexpr uint32_t kQualityLeastRating = 0x828087EC;
    inline constexpr uint32_t kQualityLeastConsoles = 0x828087F0;  // .. and to how many consoles
    inline constexpr uint32_t kQualityLeastRatingOther = 0x828087F4;  // the same for other purposes than a match
    inline constexpr uint32_t kQualityLeastConsolesOther = 0x828087F8;  // the same
    inline constexpr uint32_t kQualityDelayPoints = 0x828087FC;  // (bytes) points for how fast the others answer, by steps
    inline constexpr uint32_t kQualityNetworkPoints = 0x82808810;  // (bytes) points for each kind of network
    inline constexpr uint32_t kQualityWeights = 0x82808818;  // how much each kind of points counts, one group for each purpose
    // how wide the steps of the first rating are; network_session_update takes the same number as the longest silence (name unconfirmed)
    inline constexpr uint32_t kQualityStepFirst = 0x828088E8;
    inline constexpr uint32_t kQualityStepSecond = 0x828088EC;  // how wide the steps of the second rating are
    inline constexpr uint32_t kHostLeastBandwidth = 0x828089C0;  // a host must be able to send at least so much
    inline constexpr uint32_t kHostLeastRate = 0x828089C4;  // the same for the other number
    inline constexpr uint32_t kHostBandwidthStep = 0x828089C8;  // so much more must another host be able to send, or a change is not worth it
    inline constexpr uint32_t kHostGoodBandwidth = 0x828089CC;  // a good host can send so much
    inline constexpr uint32_t kHostGoodRate = 0x828089D0;  // the same for the other number
    inline constexpr uint32_t kJoiningLimit = 0x828089E8;  // how long joining may take, in milliseconds, or -1
    inline constexpr uint32_t kJoiningLimitOther = 0x828089F8;  // the same for the other kind of joining
    inline constexpr uint32_t kHostMustBeOpen = 0x82808A00;  // (byte) 1 if the others must always be able to reach a host
    inline constexpr uint32_t kPreparingLimit = 0x82808A08;  // how long a match may be prepared before the console gives up, in milliseconds
    inline constexpr uint32_t kSearchEnoughGames = 0x82808A0C;  // the search for a match waits longer if fewer games were found
    inline constexpr uint32_t kSearchQuietTime = 0x82808A10;  // how long it waits then, in milliseconds
    inline constexpr uint32_t kSearchLeastTime = 0x82808A14;  // how long it lasts at least
    inline constexpr uint32_t kSearchSeconds = 0x82808A1C;  // after how many seconds something else is tried
    inline constexpr uint32_t kGatheringMessageTime = 0x82808A20;  // how long the message is shown when players are gathered, in milliseconds
    inline constexpr uint32_t kEndOfMatchSeconds = 0x82808A3C;  // how many seconds the end of a match may take
    inline constexpr uint32_t kRegisteringSeconds = 0x82808A40;  // how many seconds the writing down of a match may take
    inline constexpr uint32_t kRegisteredSeconds = 0x82808A44;  // how many seconds to wait after that
    // (byte) 1: after the results the party goes back to the lobby; 0: on to the next match
    inline constexpr uint32_t kResultsLeadToLobby = 0x82808A48;
    inline constexpr uint32_t kResultsSeconds = 0x82808A4C;  // with how little time left the results go on (name unconfirmed)
    inline constexpr uint32_t kConnectionWarningSeconds = 0x82808A50;  // how many seconds between two messages about a bad connection
    inline constexpr uint32_t kAfterMatchLimit = 0x82808A54;  // how long the host waits after the end, in milliseconds
    inline constexpr uint32_t kAfterMatchLimitGuest = 0x82808A58;  // how long the others wait
    inline constexpr uint32_t kSearchMostAsked = 0x82808A6C;  // how many games or files are asked for at once
    inline constexpr uint32_t kSearchRoundPause = 0x82808AD0;  // how long a round of the search waits for answers, in milliseconds
    inline constexpr uint32_t kSearchFailurePause = 0x82808AD4;  // how long it waits after a failure
    inline constexpr uint32_t kSearchShortestRound = 0x82808AD8;  // how long the last kind of round takes at least
    inline constexpr uint32_t kSearchSkillFrom = 0x82808AE0;  // how far the second kind of skill may be away at the beginning (a fraction)
    inline constexpr uint32_t kSearchSkillTo = 0x82808AE4;  // and at the end of the first kind of search
    // how far the first kind of skill may be away at the end of the first kind of search (name unconfirmed)
    inline constexpr uint32_t kSearchFirstSkillTo = 0x82808AEC;
    inline constexpr uint32_t kSearchLevelFrom = 0x82808AF8;  // the same for the level at the beginning; it ends at 13
    // how slow the connection to the host may be in the first kind of search, in milliseconds
    inline constexpr uint32_t kSearchFirstSlowest = 0x82808AFC;
    inline constexpr uint32_t kSearchSecondSlowest = 0x82808B04;  // the same in the second kind of search
    inline constexpr uint32_t kSearchThirdSteps = 0x82808B08;  // how many steps the third, the widest kind of search has
    inline constexpr uint32_t kSearchLastSlowest = 0x82808B0C;  // the same at its end, in milliseconds
    inline constexpr uint32_t kSearchSkillWidest = 0x82808B10;  // how far the second kind of skill may be away at its end
    inline constexpr uint32_t kPartyResultsTime = 0x82808B40;  // how long the results stay in any case, in milliseconds
    inline constexpr uint32_t kPartyResultsLimit = 0x82808B44;  // how long the party waits for them at most
    inline constexpr uint32_t kAnswerPause = 0x82808B48;  // how long between two answers to consoles that search, in milliseconds
    inline constexpr uint32_t kSessionSetting50 = 0x82808B50;  // a setting of sessions (I don't know what for)
    inline constexpr uint32_t kSessionSetting54 = 0x82808B54;  // the same in the session state 3
    inline constexpr uint32_t kSessionSetting58 = 0x82808B58;  // another one
    inline constexpr uint32_t kMostPlayersForCampaign = 0x82808B60;  // how many players at most play the campaign together
    inline constexpr uint32_t kMostPlayersForEditor = 0x82808B64;  // how many at most change a map together
    inline constexpr uint32_t kQualityRestPercent = 0x82808B78;  // how many percent the other consoles' quality counts when a host is chosen
    inline constexpr uint32_t kSightCosine = 0x82808B80;  // so near to the middle of the picture a thing counts as "they look at it" ..
    inline constexpr uint32_t kSightCosineZoomed = 0x82808B84;  // .. and with a zoom
    inline constexpr uint32_t kSightWorth = 0x82808B88;  // how much a thing matters at least if a player looks at it ..
    inline constexpr uint32_t kSightWorthZoomed = 0x82808B8C;  // .. and with a zoom
    inline constexpr uint32_t kNearnessRange = 0x82808B90;  // how much the nearness to a player counts
    inline constexpr uint32_t kNearnessNear = 0x82808B94;  // nearer than this counts wholly
    inline constexpr uint32_t kNearnessFar = 0x82808B98;  // farther away than this counts least
    inline constexpr uint32_t kNearnessNearNumber = 0x82808B9C;  // the number for near things
    inline constexpr uint32_t kNearnessFarNumber = 0x82808BA0;  // the number for far things
    inline constexpr uint32_t kPlaceNear = 0x82808BA4;  // a place that is nearer to a player than this counts wholly
    inline constexpr uint32_t kPlaceLookAtCosine = 0x82808BA8;  // so does one that they look at
    inline constexpr uint32_t kPlaceLookAwayCosine = 0x82808BAC;  // a place that is more to the side or behind them ..
    inline constexpr uint32_t kPlaceFar = 0x82808BB0;  // .. only counts up to this distance
    inline constexpr uint32_t kConnectionBestLimit = 0x82808BB4;  // how fast the best connections answer
    inline constexpr uint32_t kConnectionGoodLimit = 0x82808BB8;  // how fast a good one, for each kind of session
    inline constexpr uint32_t kConnectionBadLimit = 0x82808BBC;  // how slowly a bad one
    inline constexpr uint32_t kStatisticsPause = 0x82808BD8;  // how long between two reports about a view to the host, in milliseconds
    inline constexpr uint32_t kActionLongestAge = 0x82808BE0;  // how old (in seconds) what a player far away does may be
    inline constexpr uint32_t kNeedlesPart = 0x82808BE4;  // which part of all needles must be there for the big blast of the needler
    inline constexpr uint32_t kStartLongestWait = 0x82808BF8;  // how long the host waits for the others before a match starts, in milliseconds
    inline constexpr uint32_t kStartMostMissing = 0x82808BFC;  // which part of the players may be missing then
    inline constexpr uint32_t kQueueMostFirst = 0x82808C14;  // how full the queue of messages about the game may be (first kind)
    inline constexpr uint32_t kQueueMostSecond = 0x82808C18;  // the same for the second kind
    inline constexpr uint32_t kEventWorth = 0x82808C1C;  // for each kind of event how much it matters, 40 or more bytes each
    inline constexpr uint32_t kEventKindEquipment = 0x82808D4C;  // what counts for the event "a player throws a grenade or uses equipment"
    inline constexpr uint32_t kMakingWorth = 0x82808EC4;  // for each kind of shared thing how much it matters to make it, 76 bytes each
    inline constexpr uint32_t kChangingWorth = 0x82808ED4;  // in the same table: how much its changes matter

    inline constexpr uint32_t kCorrectionFar = 0x8280954C;  // how far a thing may be from where the host has it before it is put right at once
    inline constexpr uint32_t kCorrectionFarSecond = 0x82809550;  // the second limit
    inline constexpr uint32_t kCorrectionDriving = 0x82809554;  // the first limit for somebody who drives
    inline constexpr uint32_t kCorrectionDrivingSecond = 0x82809558;  // the second one
    inline constexpr uint32_t kWeaponHoldSeconds = 0x82809564;  // a number that the weapons count with, 0.1 (name unconfirmed)
    inline constexpr uint32_t kWeaponTickSeconds = 0x82809568;  // another one, times the ticks per second, 1.0 (name unconfirmed)
    inline constexpr uint32_t kShotTooEarlyShare = 0x8280956C;  // which share of the time between two shots may be missing
    inline constexpr uint32_t kShotTooEarlySeconds = 0x82809570;  // how many seconds may be missing
    inline constexpr uint32_t kJoinWaitLimit = 0x828095B4;  // how long this console waits for an answer when it joins, in milliseconds
    inline constexpr uint32_t kRequestWaitLimit = 0x828095BC;  // the same after a request
    inline constexpr uint32_t kLeaveRepeat = 0x828095C0;  // how long until the wish to leave a session is said again
    inline constexpr uint32_t kDropRepeat = 0x828095C4;  // how long until the others are told again that a console is thrown out
    inline constexpr uint32_t kDropLimit = 0x828095D0;  // how long until that counts without their answer
    inline constexpr uint32_t kElectionRepeat = 0x828095D8;  // how long until this console says again whom it wants as the new host
    inline constexpr uint32_t kElectionLimit = 0x828095DC;  // how long the choice of a new host may take
    inline constexpr uint32_t kUpdateQuietTime = 0x828095EC;  // after how long without news from the host this console asks for them
    inline constexpr uint32_t kUpdateRepeat = 0x828095F0;  // how long until it asks again
    inline constexpr uint32_t kConnectionSettings = 0x828095FC;  // settings for connections, many numbers

    inline constexpr uint32_t kChannelSettings = 0x82809A14;  // settings for the channels of a connection
    // how slowly the noted unevenness of the way there and back changes, as a power of 2
    inline constexpr uint32_t kChannelSpreadShift = 0x82809A3C;
    inline constexpr uint32_t kChannelSpreadTimes = 0x82809A40;  // how many times the unevenness counts
    inline constexpr uint32_t kChannelSpreadLeast = 0x82809A44;  // how large it is taken at least
    inline constexpr uint32_t kChannelWaitLeast = 0x82809A48;  // how long to wait for an answer at least
    inline constexpr uint32_t kChannelSpreadTimesOther = 0x82809A4C;  // the same three numbers for the other case
    inline constexpr uint32_t kChannelSpreadLeastOther = 0x82809A50;  // the second
    inline constexpr uint32_t kChannelWaitLeastOther = 0x82809A54;  // the third
    inline constexpr uint32_t kFirstRoundTrip = 0x82809A60;  // how long the way to another console and back takes at first, in milliseconds
    inline constexpr uint32_t kMeasureTries = 0x82809A80;  // how often each kind of measuring is tried
    inline constexpr uint32_t kMeasureSpeed = 0x82809A88;  // how fast it sends
    inline constexpr uint32_t kSpeedIsLimited = 0x82809A90;  // (byte) 1 if the measured speed is not believed wholly
    inline constexpr uint32_t kSpeedLeastPercent = 0x82809A94;  // how many percent of it count at least
    inline constexpr uint32_t kSpeedDivisor = 0x82809A98;  // what the other speed is divided by
    inline constexpr uint32_t kTalkOpenSeconds = 0x82809A9C;  // how long the voice stays on after the button was let go
    inline constexpr uint32_t kTalkLongestSeconds = 0x82809AA0;  // how long somebody may speak at once; a voice that is not older counts as recent
    inline constexpr uint32_t kBetrayalsUntilBoot = 0x82809AC0;  // after how many betrayals a player may be thrown out
    inline constexpr uint32_t kNetworkSpareMemory = 0x82809ACC;  // how much memory the network code keeps free
    inline constexpr uint32_t kMostPlayersForFilm = 0x82809AD8;  // how many players at most watch a film together
    inline constexpr uint32_t kStatisticsForSecond = 0x82809ADC;  // with so much experience the basic training of a player is over ..
    inline constexpr uint32_t kStatisticsForThird = 0x82809AE0;  // .. or after so many matches of it (name unconfirmed)
    inline constexpr uint32_t kMatchesForLevel = 0x82809AE4;  // how many matches one must have played for each level, 50 numbers or -1
    inline constexpr uint32_t kRankExperience = 0x82809BAC;  // from how many points each rank is reached, 4 grades each
    inline constexpr uint32_t kRankLevel = 0x82809C8C;  // which level each rank needs
    inline constexpr uint32_t kTestHasNoCustomGames = 0x82809CC5;  // (byte) 1 in a test version without matches that players make up themselves
    // what the server allows a test version: 0 nothing, 1 everything, 2 no campaign, 3 also only three levels
    inline constexpr uint32_t kTestVersionAllows = 0x82809CC8;
    inline constexpr uint32_t kMostPlayersOfConsole = 0x82809CCC;  // how many players of one console may take part in a match
    // (byte) 1 if the game shows that it sends a report after a crash (name unconfirmed)
    inline constexpr uint32_t kCrashReportsAreShown = 0x82809CD0;
    inline constexpr uint32_t kReportsAreOff = 0x82809CD4;  // 0 if reports are sent (name unconfirmed)
    inline constexpr uint32_t kServiceIdleTime = 0x82809CE8;  // after how long without work the connection to the server ends, in milliseconds
    inline constexpr uint32_t kMapKinds = 0x82809CEC;  // the 32 maps of the rules for matches with their numbers, 8 bytes each
    inline constexpr uint32_t kNetworkCanBeUsed = 0x82809DF0;  // (byte) 1 if the network can be used
    inline constexpr uint32_t kNetworkHasBegun = 0x82809DF1;  // (byte) 1 when it is started, too
    inline constexpr uint32_t kNetworkPartCount = 0x82809DF4;  // how many parts of the game want to know when the network starts and ends
    inline constexpr uint32_t kNetworkStartFunctions = 0x82809DF8;  // what to call then: at the start
    inline constexpr uint32_t kNetworkStopFunctions = 0x82809E18;  // at the end
    inline constexpr uint32_t kNetworkResetFunctions = 0x82809E38;  // after a change
    inline constexpr uint32_t kNetworkPartValues = 0x82809E58;  // and what these functions get
    // the players of the network game and their voices: {bits, .., +16 what they may do, +20 which kind of session, +24 which console this is, +164
    // or +192 the 16 players, 36 bytes each, .., +740 the four users, 20 bytes each, .., +953 (byte) it is ready}
    inline constexpr uint32_t kVoices = 0x82809E78;
    inline constexpr uint32_t kVoiceConnectionKind = 0x82809E7C;  // in it: what kind of connection counts, kept by players_activity_flag_update
    inline constexpr uint32_t kVoiceRules = 0x82809E88;  // in it: what the voices may do; not 0 when there are any
    inline constexpr uint32_t kVoiceSessionKind = 0x82809E8C;  // in it: which kind of session they belong to
    inline constexpr uint32_t kVoiceOwnConsole = 0x82809E90;  // in it: which console this one is
    inline constexpr uint32_t kVoicePlayers = 0x82809F38;  // in it: for each player, 36 bytes: {bits, ..}
    // 2,208 bytes before kJoinRequests: where the last request ends up when the others move up
    inline constexpr uint32_t kJoinRequestsEnd = 0x8280A000;
    inline constexpr uint32_t kVoiceUserPlayers = 0x8280A15C;  // in kVoices, for each user, 20 bytes: which player they are, or -1
    inline constexpr uint32_t kVoiceUserIsMuted = 0x8280A168;  // in it: whether they are muted
    inline constexpr uint32_t kVoiceUsers = 0x8280A16C;  // in it: bits; +0 they are there
    inline constexpr uint32_t kVoiceOutputs = 0x8280A1AC;  // in it: the 16 voices of the sound chip for them, 8 bytes each
    inline constexpr uint32_t kVoicesAreReady = 0x8280A231;  // in it (byte): 1 when voices can be used
    inline constexpr uint32_t kSigningKeys = 0x8280A238;  // two keys for signing files, 64 bytes each; the first byte says whether it is there
    inline constexpr uint32_t kMeasuringIsReady = 0x8280A2B8;  // (byte) 1 when connections to other consoles can be measured; +4 is kMeasurements
    // where the table of the measurements that run is, 12 bytes each: {.., +4 the state, +8 the console's object for it}
    inline constexpr uint32_t kMeasurements = 0x8280A2BC;
    // {(byte) allowed, +4 what is known about the speed, +8 the settings, +12 what was measured before, +16 (byte) a speed is known, +17 it runs, +18
    // it was stopped, +20 since when, +24 1 if it was measured, +28 the speed or how many bytes were counted, +32 how many players that is enough
    // for}
    inline constexpr uint32_t kNetworkQuality = 0x8280A2C0;
    inline constexpr uint32_t kNetworkSpeed = 0x8280A2C4;  // in it: where what is known about the speed is
    inline constexpr uint32_t kNetworkSpeedSettings = 0x8280A2C8;  // in it: where its settings are
    inline constexpr uint32_t kNetworkSpeedHistory = 0x8280A2CC;  // in it: where the measurements before are
    inline constexpr uint32_t kNetworkSpeedIsKnown = 0x8280A2D0;  // in it (byte): 1 when the session goes over the internet and the speed counts
    inline constexpr uint32_t kNetworkSpeedIsNoted = 0x8280A2D8;  // in it (byte): set to 0 when a speed was sent on
    inline constexpr uint32_t kNetworkSpeedCounts = 0x8280A2DC;  // in it: how many bytes were sent and got, or the time of the last measurement
    inline constexpr uint32_t kNearbyWhere = 0x8280A2E4;  // the page of games nearby: 0 it searches in the local network, 1 at the online service
    inline constexpr uint32_t kNearbyMost = 0x8280A2EC;  // how many games it finds at most
    inline constexpr uint32_t kNearbyKind = 0x8280A2F0;  // what it searches for
    inline constexpr uint32_t kNearbyMemory = 0x8280A2F4;  // the store of memory for them
    inline constexpr uint32_t kNearbyCount = 0x8280A2F8;  // how many games fit into the list
    inline constexpr uint32_t kNearbyGames = 0x8280A2FC;  // the list of games that were found, 5,120 bytes each
    inline constexpr uint32_t kServerQueue = 0x8280A300;  // the work for the servers that waits
    inline constexpr uint32_t kServerQueueState = 0x8280A304;  // what is done with it: 0 nothing, 2 and 3 it runs
    inline constexpr uint32_t kServerIsWanted = 0x8280A308;  // whether a connection to the server is wanted: 0 no, ..
    // the search for games in the local network: {what sends the messages, +12 (byte) it runs, +16 when something was sent last or how many were
    // found, +24 the random number of the search (8 bytes), +32 how many games fit, +36 the list}
    inline constexpr uint32_t kLocalSearch = 0x8280A390;
    inline constexpr uint32_t kLocalSearchMessages = 0x8280A398;  // in it: the second part of the first numbers
    inline constexpr uint32_t kLocalSearchRuns = 0x8280A39C;  // in it (byte): 1 while this console searches
    inline constexpr uint32_t kLocalSearchFound = 0x8280A3A0;  // in it: when something was sent last; +4 how many were found
    inline constexpr uint32_t kLocalSearchNumber = 0x8280A3A8;  // in it: the random number of this search, 8 bytes
    inline constexpr uint32_t kLocalSearchRoom = 0x8280A3B0;  // in it: how many games fit
    inline constexpr uint32_t kWebWaiting = 0x8280A3B8;  // two lists of 16 numbers: which request waits to be sent, or -1
    // what is asked of web servers, 20 bytes each: {the request (an object) or 0, +4 -1 = free to go, ..}
    inline constexpr uint32_t kWebRequests = 0x8280A438;

    // how this console joins others: {.., +4 why it couldn't, +472 the state or the handle of a file that is fetched, +476 .., what follows: who
    // waits}
    inline constexpr uint32_t kJoiningState = 0x8280A6B8;
    inline constexpr uint32_t kJoinError = 0x8280A6BC;  // in it: why this console couldn't join
    inline constexpr uint32_t kJoinMayBegin = 0x8280A738;  // in it (byte): the order to join a session is complete, the work may begin
    inline constexpr uint32_t kJoinMustEnd = 0x8280A739;  // in it (byte): this console is to leave that session again
    inline constexpr uint32_t kJoinMustGoToThird = 0x8280A73A;  // in it (byte): this console is to go on into a third session
    inline constexpr uint32_t kJoinOrderReason = 0x8280A798;  // in the order: why it is joined; 2 for a match from the search
    inline constexpr uint32_t kJoinProgress = 0x8280A7A8;  // in it: how the joining goes: 1 not over yet, 0 it worked, everything else says why not
    // how messages between sessions are kept back now, 0 to 5; the lobby's screen is told this, too
    inline constexpr uint32_t kMessagesAreKept = 0x8280A890;
    inline constexpr uint32_t kJoinRequestCount = 0x8280A894;  // how many groups wait to join
    inline constexpr uint32_t kJoinRequests = 0x8280A8A0;  // who waits to join, 2,208 bytes for each group

    // 2,200 bytes behind the first one: used when the list is checked from its end (name unconfirmed)
    inline constexpr uint32_t kJoinRequestSecondEnd = 0x8280B138;

    // what was sent to the others about each of the four users, 28 bytes each: {what they can play, +4 (byte) their rank, +5 (byte) they are
    // against the map, ..}
    inline constexpr uint32_t kUserSettings = 0x828974D0;
    inline constexpr uint32_t kUserRankSent = 0x828974D4;  // in it (byte): their rank
    inline constexpr uint32_t kUserVote = 0x828974D5;  // in it (byte): 1 if they have voted against the map
    inline constexpr uint32_t kUserWantsParty = 0x828974D6;  // in kUserSettings (byte): 1 if they want to stay together with the others
    inline constexpr uint32_t kUserMark = 0x828974D7;  // in it (byte): this user has killed friends too often. The other consoles get it
    inline constexpr uint32_t kAskedKind = 0x828975D0;  // the game that this console wants to join: how it was found (byte)
    inline constexpr uint32_t kAskedClass = 0x828975D4;  // .. the class of its session
    inline constexpr uint32_t kAskedNumber = 0x828975D8;  // .. its number, 8 bytes
    inline constexpr uint32_t kAskedAddress = 0x828975E0;  // .. its address, 36 bytes
    inline constexpr uint32_t kAskedKey = 0x82897604;  // .. its key, 16 bytes
    inline constexpr uint32_t kSearchDescription = 0x828976A8;  // what the search for a match does now, 248 bytes: {step, ..}

    // the state of the console's network services: {the session, .., +7980 invitations, 12 bytes each, ..}, or 0
    inline constexpr uint32_t kNetworkHelper = 0x828C29C0;

    inline constexpr uint32_t kNetworkLinks = 0x828C444C;  // the network: what sends and gets packets, or 0
    inline constexpr uint32_t kNetworkMessageTypes = 0x828C4450;  // the kinds of messages with their functions, 36 bytes each, or 0
    inline constexpr uint32_t kNetworkMessageGates = 0x828C4454;  // what collects messages into packets, or 0
    inline constexpr uint32_t kNetworkMessageHandler = 0x828C4458;  // what does something with the messages that come in, or 0
    inline constexpr uint32_t kNetworkConnections = 0x828C445C;  // the connections to other consoles, or 0
    inline constexpr uint32_t kNetworkObservers = 0x828C4460;  // what watches how good the connections are ("sessions" in some comments), or 0
    inline constexpr uint32_t kNetworkValueTypes = 0x828C4464;  // the kinds of values that the consoles of a session share, or 0
    inline constexpr uint32_t kNetworkSessions = 0x828C4468;  // the game's own three sessions, or 0
    inline constexpr uint32_t kReportsAreWanted = 0x828C446C;  // (byte) 1 if reports about matches may be sent
    inline constexpr uint32_t kSearchesAreReady = 0x828C4470;  // (byte) 1 when searches can be used
    inline constexpr uint32_t kSessionSearch = 0x828C4474;  // the search for games, or 0
    inline constexpr uint32_t kSessionByIdSearch = 0x828C4478;  // the search for one game by its number, or 0
    // (byte) 1 while the network's clock stands still, so that all of one step has the same time; +4 is kHeldTime
    inline constexpr uint32_t kClockIsHeld = 0x828C447C;
    inline constexpr uint32_t kHeldTime = 0x828C4480;  // the time then, in milliseconds
    // the table of the kinds of values that a session shares, 47 of them, 32 bytes each: {.., +8 write, +12 read, +16 size, +20 write a wish, +24
    // read a wish, +28 size of a wish}
    inline constexpr uint32_t kParameterTypes = 0x828C4488;
    // the request for the older results of all players: {.., +4 which user, +8 its state, +16 the values}
    inline constexpr uint32_t kHistoryRequest = 0x828C4490;
    inline constexpr uint32_t kHistoryUser = 0x828C4494;  // in it: for which user
    inline constexpr uint32_t kHistoryState = 0x828C4498;  // in it: how far it is: 1 it runs, 3 it has failed
    inline constexpr uint32_t kHistoryValues = 0x828C44A0;  // in it: the values
    inline constexpr uint32_t kStatisticsAreReady = 0x828C4628;  // (byte) 1 when statistics can be asked for
    inline constexpr uint32_t kStatisticsRequest = 0x828C462C;  // the work of asking for statistics, or 0
    inline constexpr uint32_t kStatisticsQueries = 0x828C4634;  // four such questions, one for each user
    inline constexpr uint32_t kStatisticsJobs = 0x828C4644;  // the work of writing statistics, one for each place

    inline constexpr uint32_t kNearbyIsReady = 0x828C4948;  // (byte) 1 while games nearby are searched

    // the task that writes a message to somebody: {its functions, (2 bytes) .., +4 .., the message, 10,408 bytes}
    inline constexpr uint32_t kMessageTask = 0x82F09D08;
    inline constexpr uint32_t kMessageTaskKind = 0x82F09D0C;  // in it (2 bytes)
    inline constexpr uint32_t kMessageTaskState = 0x82F09D0E;  // in it (2 bytes): its state
    inline constexpr uint32_t kMessageTaskNumber = 0x82F09D10;  // in it: a number (name unconfirmed)
    inline constexpr uint32_t kMessageTaskOwner = 0x82F09D18;  // in it: 8 bytes, a player's number (name unconfirmed)
    inline constexpr uint32_t kMessageTaskUser = 0x82F09D20;  // in it: a number (name unconfirmed)
    inline constexpr uint32_t kMessageTaskMark = 0x82F09D24;  // in it (byte): a mark
    inline constexpr uint32_t kMessageTaskText = 0x82F09DA4;  // in it: the text of the message

    inline constexpr uint32_t kGamercardIsShown = 0x82F0C638;  // (byte) 1 while the console shows the page about a player
    inline constexpr uint32_t kAskingUser = 0x82F0C63C;  // which user has asked for something from the network
    // the task that invites players or shows the console's page for it: {its functions, (2 bytes) .., the answer, 0x4C90 bytes}
    inline constexpr uint32_t kInviteTask = 0x82F0C64C;
    inline constexpr uint32_t kInviteTaskKind = 0x82F0C650;  // in it (2 bytes)
    inline constexpr uint32_t kInviteTaskState = 0x82F0C652;  // in it (2 bytes): its state
    inline constexpr uint32_t kInviteTaskNumber = 0x82F0C654;  // in it: a number (name unconfirmed)
    inline constexpr uint32_t kInviteTaskCount = 0x82F0C658;  // in it: another number (name unconfirmed)
    inline constexpr uint32_t kInviteTaskAnswer = 0x82F0C65C;  // in it: the answer, 0x4C90 bytes

    inline constexpr uint32_t kInviteTaskPlace = 0x82F112EC;  // in it: which entry of the answer comes next
    inline constexpr uint32_t kGameDetailsState = 0x82F112F8;  // how far the question for one game by its number is, 1 = it runs
    inline constexpr uint32_t kRecordRequest = 0x82F11300;  // the question for a player's record: {what for, +4 the job, .., +1644 how far}
    // what the console does in the network as a whole: {(byte) there are sessions, .., +8 the state, +12 the states, .., +88 the party's session, +92
    // the match's, +96 the third, +100 what counts connections}
    inline constexpr uint32_t kLifeCycle = 0x82F11308;
    // in it: the state: 0 none, 1 before the start, 2 in the lobby, 3 starting, 4 to 7 the match ..
    inline constexpr uint32_t kLifeCycleState = 0x82F11310;
    inline constexpr uint32_t kLifeCycleStates = 0x82F11314;  // in it: where each state's object is
    inline constexpr uint32_t kPartySession = 0x82F11360;  // in it: the session of the players who stay together
    inline constexpr uint32_t kMatchSessionNext = 0x82F11364;  // in it: the second session, for the match
    inline constexpr uint32_t kThirdSession = 0x82F11368;  // in it: the third one: the match that is over or that is being put together
    inline constexpr uint32_t kConnectionWatcher = 0x82F1136C;  // in it: who hears of new and lost connections

    inline constexpr uint32_t kStateJoining = 0x82F1AD48;  // the object of the state "joining"
    inline constexpr uint32_t kStateFindMatch = 0x82F1ADF8;  // the object of the state "matchmaking-find-match"

    inline constexpr uint32_t kStateFindAndAssemble = 0x82F1F6F8;  // the object of the state "matchmaking-find-and-assemble-match"

    inline constexpr uint32_t kStateAssembleMatch = 0x82F240F0;  // the object of the state "matchmaking-assemble-match"

    inline constexpr uint32_t kServerConnections = 0x82F244F8;  // the connections to the servers of the game

    inline constexpr uint32_t kProgramTitle = 0x82F24A50;  // what the program calls itself (a text)
    inline constexpr uint32_t kSystemName = 0x82F24AD0;  // the name of this console (a text, 160 characters)
    inline constexpr uint32_t kSessionName = 0x82F24B70;  // the name of this run of the program, from the date (a text)

    inline constexpr uint32_t kUploads = 0x82F26E50;  // the files that wait to be sent, 548 bytes each: {(byte) in use, ..}

    inline constexpr uint32_t kUploadsAreReady = 0x82F283B8;  // in it (byte): 1 when the list and kSessionName are ready
    // what this console tells the others about itself: {(byte) .., +100 its address, +140 bits for looking for players, +144 (2 bytes) the playlist,
    // +148 why it can't begin, +176 the four users, 392 bytes each}
    inline constexpr uint32_t kOwnReports = 0x82F283C8;
    inline constexpr uint32_t kReportMatchmakingBits = 0x82F28454;  // in it: bits about looking for players
    inline constexpr uint32_t kReportPlaylist = 0x82F28458;  // in it (2 bytes): the playlist of the lobby
    inline constexpr uint32_t kReportProblem = 0x82F2845C;  // in it: why the lobby can't begin to look for players
    // in it: the four users of this console, 392 bytes each: {the state: 0 none, 1 is there, .. , +4 their number, .., +80 their account,
    // +89 (byte) they are in the network, .., +364 the team that they want}
    inline constexpr uint32_t kOwnUsers = 0x82F28478;
    inline constexpr uint32_t kOwnUserAccounts = 0x82F284C8;  // in it: the account of each
    inline constexpr uint32_t kOwnUserIsInNetwork = 0x82F284D1;  // in it (byte): whether their account may use the network
    inline constexpr uint32_t kOwnUserTeam = 0x82F285E4;  // in it: the team that they want, or -1

    // in the memory of the network code, the connections, 4,376 bytes each: {(byte) .., ..}; more of its parts follow, see network_memory_construct
    inline constexpr uint32_t kConnectionChannels = 0x82F28D88;

    inline constexpr uint32_t kConnectionOpen = 0x82F29780;  // in it: an object with functions (name unconfirmed)

    inline constexpr uint32_t kMessageHandler = 0x82F29E50;  // in it: what does something with the messages that come in
    inline constexpr uint32_t kChannelStates = 0x82F29E68;  // in it: the 40 channels to other consoles
    inline constexpr uint32_t kChannelStatesSecond = 0x82F29E74;  // in it: a number of the first one (name unconfirmed)

    inline constexpr uint32_t kSessionObjects = 0x82F4BDE8;  // in it: the game's three sessions

    inline constexpr uint32_t kSessionObjectsEnd = 0x83084850;  // in it: where they end; the kinds of shared values follow

    inline constexpr uint32_t kWorldTracker = 0x83086220;  // in it: what watches the shared things of the match: {its functions, ..}

    inline constexpr uint32_t kEventTracker = 0x83087618;  // in it: {the first entry or -1, ..}
    inline constexpr uint32_t kEventTrackerEntries = 0x8308761C;  // in it: 128 bytes
    inline constexpr uint32_t kEventTrackerSecond = 0x8308769C;  // in it: the same for the second list
    inline constexpr uint32_t kEventTrackerSecondEntries = 0x830876A0;  // in it: 128 bytes
    // what is sent to and fetched from the internet: {(byte) .., +8 and +9 (bytes) marks, .., the list, .., +10588 .., +21140 how often}
    inline constexpr uint32_t kFileTransfers = 0x830877A0;
    inline constexpr uint32_t kFileShareIsKnown = 0x830877A8;  // in it (byte): 1 = the shared files are known
    inline constexpr uint32_t kFileTransferHasFailed = 0x830877A9;  // in it (byte): 1 if the last one went wrong (and the players were told)

    inline constexpr uint32_t kFileTransferList = 0x8308B630;  // in it: the files that are sent or loaded just now

    inline constexpr uint32_t kFileTransferCount = 0x8308CA30;  // in it: how many that are
    inline constexpr uint32_t kFileShareVersion = 0x8308CA34;  // in it: how often the shared files have changed
    inline constexpr uint32_t kFileShareIsOld = 0x8308CA38;  // in it (byte): 1 = they must be loaded again

    inline constexpr uint32_t kVoiceEngine = 0x8308EE98;  // the console's part for microphones and headsets, or 0; +4 is kVoiceEngineIsReady
    inline constexpr uint32_t kVoiceEngineIsReady = 0x8308EE9C;  // (byte) 1 when it can be used
    inline constexpr uint32_t kMicrophonesAreReady = 0x8308EEA0;  // (byte) 1 when it is noted who has something to say; 16 numbers follow
    inline constexpr uint32_t kMicrophoneListeners = 0x8308EEA4;  // for each player who listens to them
    inline constexpr uint32_t kVoiceRouterIsReady = 0x8308EEE4;  // (byte) 1 when voices can be handed on to other consoles
    inline constexpr uint32_t kVoicePacketsAreReady = 0x8308EEE8;  // (byte) 1 when there is a queue of pieces of voices for each console
    // these queues, 432 bytes for each of the 16 consoles: {(byte) in use, +4 how many pieces, +8 for which consoles, ..}
    inline constexpr uint32_t kVoicePackets = 0x8308EEEC;

    // who hears whom: {(byte) it is ready, .., +260 for each player whom they hear, one bit each, six lists of 16 numbers from +516 on, .., +840 who
    // spoke}
    inline constexpr uint32_t kVoiceNotes = 0x830909F0;

    inline constexpr uint32_t kVoiceTalkTimes = 0x83090BF4;  // in it: for each player since when they speak
    inline constexpr uint32_t kVoiceHeardTimes = 0x83090C34;  // in it: when they were heard last
    inline constexpr uint32_t kVoiceStopTimes = 0x83090C74;  // in it: until when they may not speak
    inline constexpr uint32_t kVoiceDeathTimes = 0x83090CB4;  // in it: when they died
    inline constexpr uint32_t kVoiceRefusals = 0x83090CF4;  // in it: how often they were refused
    inline constexpr uint32_t kVoiceTalkers = 0x83090D38;  // in it: who spoke the last time, one bit for each
    // the numbers of the users that the server keeps: {.., +4 1 .., +8 .., +20 (2 bytes) the playlist, +24 and +28 its version, +32 four times 2,336
    // bytes}
    inline constexpr uint32_t kNetworkSaves = 0x83090D40;
    inline constexpr uint32_t kNetworkSavesKind = 0x83090D44;  // in it: a number that the server gets
    inline constexpr uint32_t kNetworkSavesKindSecond = 0x83090D48;  // in it: another one
    inline constexpr uint32_t kNetworkSavesPlaylist = 0x83090D54;  // in it (2 bytes): the playlist
    inline constexpr uint32_t kNetworkSavesVersion = 0x83090D58;  // in it: its version, or -1
    inline constexpr uint32_t kNetworkSavesVersionSecond = 0x83090D5C;  // in it: the second number of it, or -1
    inline constexpr uint32_t kNetworkSavesUsers = 0x83090D60;  // in it: for each user: {(byte) .., +48 the state, .., +60 how often}
    inline constexpr uint32_t kNetworkSavesState = 0x83090D90;  // in it: the state

    inline constexpr uint32_t kStatisticsWork = 0x830931E0;  // writing statistics: {the state, ..}, then for each place {state, ..}
    inline constexpr uint32_t kStatisticsWorkPlaces = 0x830931E8;  // in it: for each place 8 bytes
    // (byte) 1 while there are sessions, one part of looking for a match (name unconfirmed)
    inline constexpr uint32_t kNearbyMeasuringIsOn = 0x83093270;
    inline constexpr uint32_t kMeasuringBits = 0x83093294;  // its lowest bit: 1 while the connections to other consoles are measured
    inline constexpr uint32_t kMeasuringNumber = 0x83093298;  // the number of that measurement, or -1
    inline constexpr uint32_t kGatheringIsOn = 0x830932A8;  // (byte) the same mark of a second part (name unconfirmed)

    inline constexpr uint32_t kAssemblingIsOn = 0x83094680;  // (byte) the same mark of a third part (name unconfirmed)

    // what is known about the users' files at the server: {bits, +4 bits for all users, +8 more of them, +16 the four users, 4,056 bytes each}
    inline constexpr uint32_t kUserFiles = 0x83095A50;
    inline constexpr uint32_t kUserFilesRights = 0x83095A54;  // in it: what all users may do
    inline constexpr uint32_t kUserFilesRightsMore = 0x83095A58;  // in it: more bits for all
    // in it: the four users: {(byte) bit 0: it is known, .., +48 what they may do, .., +64 the risk, +68 how many they played with lately, +72 whom,
    // 24 bytes each, .., +4048 their highest skill}
    inline constexpr uint32_t kUserFilesUsers = 0x83095A60;
    inline constexpr uint32_t kUserFilesUserRights = 0x83095A90;  // in it: what each may do
    inline constexpr uint32_t kUserFilesUserRisk = 0x83095AA0;  // in it: how many percent their risk of leaving is, or -1
    inline constexpr uint32_t kUserFilesUserOpponents = 0x83095AA4;  // in it: how many they played with lately

    inline constexpr uint32_t kUserFilesWanted = 0x830BB7E8;  // the file with the rights that is wanted from the server

    inline constexpr uint32_t kOnlineCache = 0x830BC338;  // what was fetched from the network, 0xC6C8 bytes
    inline constexpr uint32_t kOnlineSearch = 0x830BC340;  // in it: the search for games at the online service

    inline constexpr uint32_t kOnlineSearchRuns = 0x830C89F0;  // in it (byte): 1 while it runs
    // the list of games that were found: {.., +8 (byte) bits, +16 how many, +24 the entries, +28 how many bad ones, +36 room for these, +40 their
    // numbers}
    inline constexpr uint32_t kFoundGames = 0x830C8A00;
    inline constexpr uint32_t kFoundGameBits = 0x830C8A08;  // in it: 1 there is memory, 2 something has changed
    inline constexpr uint32_t kFoundGameCount = 0x830C8A10;  // in it: how many there are
    inline constexpr uint32_t kFoundGameEntries = 0x830C8A18;  // in it: where they are, 5,224 bytes each
    inline constexpr uint32_t kBadGameCount = 0x830C8A1C;  // in it: how many games are remembered as bad
    inline constexpr uint32_t kBadGameRoom = 0x830C8A24;  // in it: how many bytes there are for that
    inline constexpr uint32_t kBadGameNumbers = 0x830C8A28;  // in it: where their numbers are, 8 bytes each

    inline constexpr uint32_t kWebConnections = 0x830C8C98;  // the connections for asking web servers

    inline constexpr uint32_t kWebQueue = 0x830D84F0;  // the questions that wait for these servers

    inline constexpr uint32_t kDownloadSums = 0x830E7D48;  // which files were fetched: {the name, 256 characters, +256 the sum, 20 bytes}

    // the settings for matches from the server, the "playlists": {the chosen match or 0, .., +0x2DCE0 how many, .., +0x2DD78 the list}; many files
    // follow
    inline constexpr uint32_t kOnlineSettings = 0x8315FC60;

    inline constexpr uint32_t kRulesFileIsRead = 0x8316F4D4;  // in it (byte): 1 when the file with the rules was looked at
    inline constexpr uint32_t kRulesFileIsGood = 0x8316F4D5;  // in it (byte): 1 if it could be used
    inline constexpr uint32_t kRulesFile = 0x8316F4D8;  // in it: the file with the rules

    inline constexpr uint32_t kMapFileIsRead = 0x83170678;  // in it (byte): 1 when the file with the changes of the map was looked at
    inline constexpr uint32_t kMapFileIsGood = 0x83170679;  // in it (byte): 1 if it could be used
    inline constexpr uint32_t kMapFile = 0x8317067C;  // in it: the file with the changes of the map

    inline constexpr uint32_t kRulesFromServer = 0x8317F648;  // in it: the rules from that file

    inline constexpr uint32_t kMapFromServer = 0x8317F8B0;  // in it: the changes of the map from the other
}
