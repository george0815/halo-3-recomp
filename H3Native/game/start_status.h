// Whether the match or the mission that a lobby has chosen can begin. The console that leads the lobby works it out again and again and
// shares it with the others ("game-start-status"): what the lobby does, a problem if there is one, and which players have it. The names of
// the problems are the game's own (set 5 of its names, from "status_none" on), only shortened.

#pragma once

#include <cstdint>

namespace h3::native::game::start_status
{
    // What the lobby does
    enum State : uint32_t
    {
        kNothing = 0,
        kNotInLobby = 1,     // the session isn't in a lobby at the moment
        kWaits = 2,          // for all but the host in place of kIsReady
        kJoins = 3,          // the group is about to join another session, or has done so
        kLoads = 4,          // the level is still being loaded
        kIsReady = 5,
        kCountdownRuns = 6,
        kHasProblem = 7      // see Problem
    };

    // Why it can't begin
    enum Problem : uint32_t
    {
        kNoProblem = 0,

        // Files from the network that couldn't be had (1 to 5), or haven't come yet (6 to 10)
        kNoNetworkSettings = 1,
        kNoBanList = 2,
        kNoPlayerStatistics = 3,
        kNoListOfPlaylists = 4,
        kNoPlaylist = 5,
        kWaitsForNetworkSettings = 6,
        kWaitsForBanList = 7,
        kWaitsForPlayerStatistics = 8,
        kWaitsForListOfPlaylists = 9,
        kWaitsForPlaylist = 10,

        // What was chosen
        kNoMap = 11,
        kMapFailed = 12,                // it couldn't be loaded
        kMapIsLoading = 13,
        kInvalidFilm = 14,
        kNoFilm = 15,
        kTooManyTeams = 16,
        kOnlyObservers = 17,

        // The campaign with several players
        kTooManyAtOneConsole = 18,
        kTooManyForCampaign = 19,
        kDifferentVersions = 20,        // the game on one console runs differently from the one on another

        // Accounts
        kMayNotPlayOnline = 21,
        kNeedsOnlineAccounts = 22,
        kMustConnect = 23,              // to the online service
        kNeedsOnlineService = 24,

        // Matchmaking: the playlist and what it asks from its players
        kInvalidPlaylist = 25,
        kGroupTooLarge = 26,
        kGroupTooSmall = 27,
        kTooFewGames = 28,
        kTooManyGames = 29,
        kTooLittleExperience = 30,
        kTooMuchExperience = 31,
        kNoAccess = 32,
        kNeedsPaidAccount = 33,
        kNeedsFreeAccount = 34,
        kWrongRegion = 35,
        kWrongCountry = 36,
        kWrongLanguage = 37,
        kWrongGamerZone = 38,
        kGuestNotAllowed = 39,
        kOnlyBetaPlayers = 40,
        kContentIsMissing = 41,
        kFilesAreMissing = 42,
        kMapsAreMissing = 43,
        kIsBanned = 44,
        kTooEarly = 45,                 // the playlist isn't open yet
        kTooLate = 46,

        // The rest
        kNoOwnGamesInTestVersion = 47,
        kTooManyOnSplitScreen = 48,
        kNotConnected = 49,             // a lobby over the online service, but the connection is lost
        kNotConnectedInTestVersion = 50,
        kOnlyOneForFilmsInTestVersion = 51,
        kTooManyForFilm = 52,
        kFilmNeedsHardDisk = 53,
        kFilmNeedsLeaderAsHost = 54,
        kFilmOfOtherVersion = 55,
        kTooManyForForge = 56,
        kNoContentOfOthers = 57,        // the console's settings forbid somebody to see what other players have made
        kCampaignNeedsHardDisk = 58,
        kOnlySomeHaveHardDisk = 59,
        kDifferentLanguages = 60,
        kFilmOfOtherLanguage = 61,
        kControllerIsDetached = 62
    };
}
