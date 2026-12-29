// Joining another session. A console belongs to a party (friends who play together), can be in the session of a group or a match, and
// has a third session for the one that it wants to join. When the party goes somewhere else, its leader tells the others through a
// shared value which step comes next, and all consoles follow.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "objects/call_helpers.h"
#include "replace.h"
#include "types/variables_program.h"
#include "types/variables_network.h"
#include "types/variables_menus.h"
#include "types/network_names.h"

#include <bit>
#include <cmath>
#include <cstdint>

H3_GAME_FUNCTION(82080608, system_milliseconds);
H3_GAME_FUNCTION(8208A9D8, console_is_online);
H3_GAME_FUNCTION(820909D8, test_version_lacks_matchmaking);
H3_GAME_FUNCTION(82092850, controllers_are_any_active);
H3_GAME_FUNCTION(823A1600, session_is_host);
H3_GAME_FUNCTION(823A1660, session_is_leaving);
H3_GAME_FUNCTION(823CCA70, session_create);
H3_GAME_FUNCTION(823CCF80, session_join);
H3_GAME_FUNCTION(823CD3E8, session_join_as_guest);
H3_GAME_FUNCTION(823CD790, session_is_usable);
H3_GAME_FUNCTION(823CE618, session_leave);
H3_GAME_FUNCTION(823CE808, session_close);
H3_GAME_FUNCTION(823DD420, life_cycle_change_state);
H3_GAME_FUNCTION(823ED118, shared_join_data_set_as_host);
H3_GAME_FUNCTION(823FD458, network_kind_is_allowed);
H3_GAME_FUNCTION(823FE040, system_session_get_flags);
H3_GAME_FUNCTION(823FE230, system_session_get_description);
H3_GAME_FUNCTION(82406FC0, join_failure_get_message);
H3_GAME_FUNCTION(82407250, network_join_queue_update);
H3_GAME_FUNCTION(824073D8, join_queue_admit_next);
H3_GAME_FUNCTION(82407C18, join_queue_refuse);
H3_GAME_FUNCTION(82478FD0, saving_indicator_is_shown);
H3_GAME_FUNCTION(8258E090, memory_copy);
H3_GAME_FUNCTION(8258E5C0, memory_fill);  // memset

namespace
{
    using namespace h3::native::objects::call_helpers;
    namespace objects = h3::native::objects;
    namespace ppc = h3::native::cseries::ppc;
    using h3::native::Call;
    using h3::native::GuestFrame;
    using objects::Load16;
    using objects::Load32;
    using objects::Load8;

    using namespace h3::native::vars;
    using h3::native::Whole;
    namespace life_cycle = h3::native::life_cycle;

    // In a session: which one it is for the console's own service, why it ended, the number of the wish with which it was joined, and that
    // its end was wanted (a guess)
    constexpr uint32_t kUsesHopper = 20, kKind = 24, kMembers = 32, kLeadsAlone = 64, kThisConsole = 19092, kValues = 20232, kState = 424440;
    constexpr uint32_t kSystemSession = 426736, kEndReason = 426740, kSystemNumber = 426744, kEndIsWanted = 426768;
    // What the consoles of a session share, seen from kValues. Each is {.., +40 bit 0: there is one, .., then the value}
    constexpr uint32_t kWishedJoin = 0x60910, kPlannedJoin = 0x60A10, kHopper = 0x61C80;

    // What is needed to join a session, 104 bytes
    constexpr uint32_t kJoinSize = 104;
    enum JoinField
    {
        kStep = 0,              // see below
        kFieldFour = 4,         // 0 or 1; what it means isn't known
        kIsForMatch = 8,        // 0: to play with a group of friends; 1: the search has found a match
        kGoesToThird = 12,      // 0: into the second session of this console; 1: into the third
        kNumber = 16,           // (8 bytes) the number of the wish. 0: the party makes the new session itself
        kMostPlayers = 24,
        kSessionId = 28,        // 8 bytes
        kSessionKey = 36,       // 16 bytes
        kHostAddress = 52,      // 36 bytes
        kKindOfNetwork = 88,    // 1 the local network, 2 the internet
        kReason = 92,           // how it ended: a message, or 0
        kIsBySearch = 96,       // (byte)
    };
    // The steps of a party that joins together (the names are guesses)
    enum Step
    {
        kNothing = 0,
        kLeaderGoes = 1,     // the leader makes or joins the new session
        kLeaderArrives = 2,  // until the leader is in it
        kAllGo = 3,          // the others follow
        kLeaveParty = 4,     // the old session is given up
        kIsOver = 5,         // done, or it has failed
        kGoBack = 6,         // the new session is left again
    };

    // kJoiningState: this console's own work. 0 to 4: it joins alone (or lets others join)
    enum OwnStep { kIdle = 0, kJoins = 1, kArrives = 2, kIsIn = 3, kLetsOthersIn = 4 };
    constexpr uint32_t kIsBusy = kJoiningState, kOwnStep = kJoiningState + 4, kMessage = kJoiningState + 8, kSince = kJoiningState + 12;
    constexpr uint32_t kHasFollowed = kJoiningState + 16, kOwnJoin = kJoiningState + 24, kFacts = kJoiningState + 244;
    // An order from elsewhere: {(bytes) begin, end, use the third session, .., +8 the description (104 bytes), .., +112 how it goes}
    constexpr uint32_t kMayBegin = kJoiningState + 128, kMustEnd = kJoiningState + 129, kMustGoToThird = kJoiningState + 130;
    constexpr uint32_t kOrder = kJoiningState + 136, kProgress = kJoiningState + 240;
    constexpr uint32_t kMustGoBack = kJoiningState + 464, kGoBackFromThird = kJoiningState + 468;  // (byte), and from which session
    constexpr uint32_t kWhoIsLetIn = kJoiningState + 472, kWaitingCount = kJoiningState + 476;

    // Is a session made or joined, and not yet closed?
    bool IsOpen(uint32_t session) { return Load32(session + kState) >= 4 && Load32(session + kState) < 10; }
    uint32_t ValueOf(uint32_t shared) { return (Load32(shared + 40) & 1) != 0 ? shared + 48 : 0; }
    bool HasStep(uint32_t join) { return join != 0 && Load32(join) != kNothing; }

    struct RemoteJoin
    {
        // What the console's service is told about a session {.., +4, +8, +12}; what the numbers mean isn't known. The second one is filled in here
        static constexpr uint32_t kUsualFacts = 0x82026618, kMatchFacts = 0x8273A79C;
        static constexpr uint32_t kOwnFault = 2;  // a message; the reasons above kLastReason have no message of their own
        static constexpr uint32_t kLastReason = 30, kNoAnswer = 14;
        // In kNetworkSettings, in milliseconds
        static constexpr uint32_t kLongestArrival = 568, kLongestWait = 572;

        PPCContext& ctx;
        uint8_t* base;
        uint32_t room;  // memory for descriptions
        uint32_t party = 0, second = 0, third = 0;            // the console's three sessions
        uint32_t partyValues = 0, thirdValues = 0;            // what their consoles share, 0 if the session isn't open
        uint32_t partyPlan = 0, partyWish = 0, thirdPlan = 0;  // descriptions of a session to join, or 0

        // ---- small things ----

        // The network has a clock of its own that stands still during a piece of work
        uint32_t Now() { return Load8(kClockIsHeld) != 0 ? Load32(kHeldTime) : Call(ctx, base, system_milliseconds); }
        bool IsOlderThan(uint32_t since, uint32_t setting) { return int32_t(Now() - since) > int32_t(Load32(kNetworkSettings + setting)); }
        bool IsRunning(uint32_t session) { return True(Call(ctx, base, session_is_host, session)); }
        void Clear(uint32_t join) { for (uint32_t i = 0; i < kJoinSize; i += 8) Store64(join + i, 0); }
        void CopyBytes(uint32_t to, uint32_t from, uint32_t bytes) { Call(ctx, base, memory_copy, to, from, bytes); }
        // Only the console that leads the session can do that; it reaches the others by itself
        void Share(uint32_t shared, uint32_t join) { Call(ctx, base, shared_join_data_set_as_host, shared, join); }
        void Close(uint32_t session)
        {
            if (Load32(session + kState) == 0)
                return;
            Store32(session + kEndIsWanted, 1);
            Call(ctx, base, session_close, session);
        }
        void Leave(uint32_t session)
        {
            Store32(session + kEndIsWanted, 1);
            Call(ctx, base, session_leave, session, 0u);
        }
        // Leaves the party's session. The whole console changes into the state "joining"
        void LeaveAndJoin(uint32_t session)
        {
            Leave(session);
            if (Load32(kLifeCycle + life_cycle::kState) != life_cycle::kJoining)
                Call(ctx, base, life_cycle_change_state, kLifeCycle + life_cycle::kState, uint32_t(life_cycle::kJoining), 0u, 0u);
        }
        // Two of the three sessions change their roles
        void Swap(uint32_t one, uint32_t other)
        {
            if (Load8(kLifeCycle) == 0)
                return;
            const uint32_t kept = Load32(kLifeCycle + one);
            Store32(kLifeCycle + one, Load32(kLifeCycle + other));
            Store32(kLifeCycle + other, kept);
        }
        uint32_t GetMessage(uint32_t session, uint32_t isAlone, uint32_t withWhom)
        {
            const uint32_t reason = Load32(session + kEndReason);
            return reason > kLastReason ? kOwnFault : Call(ctx, base, join_failure_get_message, isAlone, withWhom, reason);
        }

        // ---- new wishes ----

        // Collects what is planned already
        void Look()
        {
            const bool isThere = Load8(kLifeCycle) != 0;
            party = isThere ? Load32(kLifeCycle + 88) : 0;
            third = isThere ? Load32(kLifeCycle + 96) : 0;
            second = isThere ? Load32(kLifeCycle + 92) : 0;
            if (IsOpen(party))
            {
                partyValues = party + kValues;
                partyPlan = ValueOf(partyValues + kPlannedJoin);
                if (IsRunning(party))
                    partyWish = ValueOf(partyValues + kWishedJoin);
            }
            if (IsOpen(third))
            {
                thirdValues = third + kValues;
                thirdPlan = ValueOf(thirdValues + kPlannedJoin);
            }
        }
        // May a new wish be taken up?
        bool MayBegin(bool isBusy)
        {
            // Not while something is on its way, or while the second session is in use (unless that one shall be left)
            const bool isOnTheWay = Load32(kOwnStep) != kIdle || HasStep(partyPlan) || HasStep(thirdPlan);
            const bool isInUse = Load32(second + kState) != 0 && Load8(kMustGoBack) == 0;
            // Nor while the console is busy, or if this version of the game doesn't allow it. (Asked in any case, as in the original)
            const bool isRight = !isBusy && IsRightVersion();
            if (isOnTheWay || isInUse || !isRight)
                return false;
            if (!True(Call(ctx, base, console_is_online)))
                return true;
            constexpr uint32_t kReady = 36, kReadyBits = 6;  // (name unconfirmed)
            return (Load8(kNearbyMeasuringIsOn + kReady) & kReadyBits) != 0;
        }
        bool IsRightVersion()
        {
            return !True(Call(ctx, base, test_version_lacks_matchmaking)) && (Load8(kIsTestVersion) == 0 || Load8(kTestNoticeWasRead) != 0);
        }

        // Takes up one wish, the most urgent one first
        void TakeUpWish()
        {
            const uint32_t join = room, copy = room + 112;
            Store32(second + kEndReason, 0);
            const bool mustGoBack = Load8(kMustGoBack) != 0;
            Store8(kHasFollowed, 0);
            Store32(kSince, 0);
            if (mustGoBack)
                return GoBack(join);
            // This console wants to join somebody, alone
            if (Load64(kOwnJoin + kNumber) != 0)
            {
                if (MayUse(kOwnJoin))
                {
                    Store32(kOwnStep, kJoins);
                    Store32(kMessage, 1);
                }
                return;
            }
            // Somebody of the party has asked the leader to go somewhere: that becomes the plan of all
            if (partyWish != 0 && Load64(partyWish + kNumber) != 0)
            {
                constexpr uint32_t kPlayerCount = 4552, kMayInvite = 2;
                if (!MayUse(partyWish) || !IsOpen(party) || int32_t(Load32(party + kPlayerCount)) <= 0)
                    return;
                if ((Load16(Call(ctx, base, system_session_get_flags, room - 12, Load32(party + kSystemSession))) & kMayInvite) == 0)
                    return;
                CopyBytes(copy, partyWish, kJoinSize);
                Plan(copy, kLeaderGoes, 0, 0, 0);
                Clear(copy);
                Store32(copy + kReason, 1);
                Share(partyValues + kWishedJoin, copy);
                Store32(kMessage, 0);
                return;
            }
            // The search has found a match: the party goes there, or into the third session if the match hasn't enough players yet
            if (Load8(kMayBegin) != 0)
            {
                const bool isPossible = FollowOrder(join, 1);
                if (!isPossible)
                    Store32(kProgress, 0);
                ForgetOrder(kMayBegin);
            }
            else if (Load8(kMustEnd) != 0)
            {
                FollowOrder(join, 0);
                ForgetOrder(kMustEnd);
            }
            else if (Load8(kMustGoToThird) != 0)
            {
                CopyBytes(join, kOrder, kJoinSize);
                if (Load32(third + kState) != 0)
                {
                    SetPlan(join, kLeaderGoes, 1, 1, 0);
                    Share(thirdValues + kPlannedJoin, join);
                    thirdPlan = ValueOf(thirdValues + kPlannedJoin);
                    Store32(kProgress, 1);
                }
                ForgetOrder(kMustGoToThird);
            }
            // Others want to join us
            else if (Load32(kWaitingCount) != 0 && (Load32(kWhoIsLetIn) == 1 || Load32(kWhoIsLetIn) == 3))
                Store32(kOwnStep, kLetsOthersIn);
        }
        // Not while something is saved, and only if the player may use this kind of network
        bool MayUse(uint32_t join)
        {
            return !True(Call(ctx, base, saving_indicator_is_shown))
                && True(Call(ctx, base, network_kind_is_allowed, Load32(join + kKindOfNetwork)));
        }
        void SetPlan(uint32_t join, uint32_t step, uint32_t fieldFour, uint32_t isForMatch, uint32_t goesToThird)
        {
            Store32(join + kStep, step);
            Store32(join + kFieldFour, fieldFour);
            Store32(join + kIsForMatch, isForMatch);
            Store32(join + kGoesToThird, goesToThird);
            Store32(join + kReason, 1);
        }
        void Plan(uint32_t join, uint32_t step, uint32_t fieldFour, uint32_t isForMatch, uint32_t goesToThird)
        {
            SetPlan(join, step, fieldFour, isForMatch, goesToThird);
            Share(partyValues + kPlannedJoin, join);
            partyPlan = ValueOf(partyValues + kPlannedJoin);
        }
        // Gives false if there is no party that could go
        bool FollowOrder(uint32_t join, uint32_t goesToThird)
        {
            CopyBytes(join, kOrder, kJoinSize);
            if (Load32(party + kState) == 0 || !IsRunning(party))
                return false;
            Plan(join, kLeaderGoes, 0, 1, goesToThird);
            Store32(kProgress, 1);
            Store32(kMessage, 0);
            return true;
        }
        void ForgetOrder(uint32_t mark)
        {
            Call(ctx, base, memory_fill, kOrder, 0u, kJoinSize);
            Store8(mark, 0);
        }
        // The new session is left again, and the party stays together
        void GoBack(uint32_t join)
        {
            if (thirdValues != 0)
            {
                Clear(join);
                Store32(join + kReason, 0);
                Store32(join + kStep, kGoBack);
                Store32(join + kGoesToThird, Load32(kGoBackFromThird));
                Share(thirdValues + kPlannedJoin, join);
                if (Load32(kGoBackFromThird) == 1 && IsOpen(second) && IsRunning(second))
                    Share(second + kValues + kPlannedJoin, join);
                thirdPlan = ValueOf(thirdValues + kPlannedJoin);
                Store32(kSince, Now());
                Store32(kProgress, 1);
            }
            Store8(kMustGoBack, 0);
        }

        // ---- this console alone ----

        void DoOwnStep()
        {
            switch (Load32(kOwnStep))
            {
            case kJoins:
            {
                constexpr uint32_t kInternet = 2;
                const bool isInternet = Load32(kOwnJoin + kKindOfNetwork) == kInternet;
                Close(second);
                Store32(second + kUsesHopper, 1);
                JoinSession(second, isInternet ? 3 : 1, kOwnJoin, 0, 0, kUsualFacts);
                Store32(kOwnStep, kArrives);
                Call(ctx, base, memory_fill, kOwnJoin, 0u, kJoinSize);
                break;
            }
            case kArrives:
                if (Load32(second + kState) == 0)
                {
                    Store32(kMessage, GetMessage(second, 1, 0));
                    Store32(kOwnStep, kIdle);
                }
                else if (True(Call(ctx, base, session_is_usable, second)))
                {
                    // The console is in: the old party is left, and the new session takes its place
                    if (IsOpen(party))
                        LeaveAndJoin(party);
                    else
                        Swap(88, 92);
                    Store32(kOwnStep, kIsIn);
                }
                break;
            case kIsIn:
                if (Load32(second + kState) != 0)
                    break;
                Store32(kMessage, 0);
                Store32(kOwnStep, kIdle);
                break;
            case kLetsOthersIn:
                if (!True(Call(ctx, base, join_queue_admit_next)))
                    Store32(kOwnStep, kIdle);
                break;
            }
        }
        void JoinSession(uint32_t session, uint32_t places, uint32_t join, uint32_t members, uint32_t facts, uint32_t serviceFacts)
        {
            // Six arguments on the stack
            Store32(ctx.r1.u32 + 84, members);
            Store32(ctx.r1.u32 + 92, facts);
            Store32(ctx.r1.u32 + 100, serviceFacts);
            Store32(ctx.r1.u32 + 108, 2);
            Store8(ctx.r1.u32 + 119, Load8(join + kIsBySearch));
            Call(ctx, base, session_join, session, places, Load32(join + kKindOfNetwork), Load32(join + kMostPlayers), join + kSessionId,
                join + kSessionKey, join + kHostAddress, Whole{Load64(join + kNumber)});
        }

        // ---- the whole party ----

        // One step of the plan. The leader then writes the next step into the shared value, and all consoles see it
        void DoStep()
        {
            const bool isParty = HasStep(partyPlan);
            if (!isParty && !HasStep(thirdPlan))
                return;
            const uint32_t join = isParty ? partyPlan : thirdPlan, session = isParty ? party : third;
            const uint32_t values = isParty ? partyValues : thirdValues, reason = Load32(join + kReason);
            const uint32_t goal = Load32(join + kGoesToThird) == 0 ? second : third;
            Next next = {Load32(join), reason};
            switch (next.step)
            {
            case kLeaderGoes: DoLeaderGoes(next, join, session, values, goal); break;
            case kLeaderArrives: DoLeaderArrives(next, join, session, values, goal); break;
            case kAllGo: DoAllGo(next, join, session, values, goal); break;
            case kLeaveParty: DoLeaveParty(join, session); break;
            case kIsOver:
                if (IsRunning(session))
                    ShareEnd(join, values, reason);
                next = {kNothing, 0};
                break;
            case kGoBack: DoGoBack(next, join, goal); break;
            }
            if (!IsRunning(session) || (next.step == Load32(join) && next.reason == Load32(join + kReason)))
                return;
            const uint32_t changed = room;
            CopyBytes(changed, join, kJoinSize);
            Store32(changed + kStep, next.step);
            Store32(changed + kReason, next.reason);
            Share(values + kPlannedJoin, changed);
        }
        struct Next { uint32_t step, reason; };

        // For a match, the kind of game decides about two numbers for the console's service
        uint32_t GetServiceFacts(uint32_t join, uint32_t values, uint32_t goal)
        {
            Store32(goal + kUsesHopper, Load32(join + kIsForMatch) == 0 ? 1u : 2u);
            if (Load32(join + kIsForMatch) == 0)
                return kUsualFacts;
            const uint32_t hopper = values + kHopper, kindOfGame = (Load32(hopper + 40) & 1) != 0 ? hopper + 44 : 0;
            const uint32_t isRanked = Load8(kindOfGame + 3);  // (name unconfirmed)
            Store32(kMatchFacts + 4, Load8(kindOfGame + 2) + 23);
            Store32(kMatchFacts + 12, isRanked != 0 ? 4 : 3);
            return kMatchFacts;
        }
        void DoLeaderGoes(Next& next, uint32_t join, uint32_t session, uint32_t values, uint32_t goal)
        {
            Store8(kHasFollowed, 0);
            Store32(kSince, 0);
            if (!IsRunning(session))
                return;
            const uint32_t serviceFacts = GetServiceFacts(join, values, goal);
            Close(goal);
            // How the session may be found and joined, 4 bits
            const uint32_t kind = Load32(join + kIsForMatch), places = kind == 0 ? 3 : kind == 1 ? 12 : 0;
            if (Load64(join + kNumber) == 0)
            {
                Call(ctx, base, session_create, goal, places, 2u, 0u, session + kMembers, serviceFacts);
                Store32(kSince, Now());
            }
            else
                JoinSession(goal, places, join, session + kMembers, kind == 1 ? kFacts : 0, serviceFacts);
            next.step = kLeaderArrives;
        }
        // Whoever wants the party to come waits no longer
        void AnswerWish(uint32_t join)
        {
            if (const uint64_t number = Load64(join + kNumber); number != 0)
                Call(ctx, base, join_queue_refuse, join + kHostAddress, Whole{number});
        }
        void DoLeaderArrives(Next& next, uint32_t join, uint32_t session, uint32_t values, uint32_t goal)
        {
            if (!IsRunning(session))
                return;
            AnswerWish(join);
            if (Load32(goal + kState) == 0)
            {
                Store32(kSince, 0);
                next = {kIsOver, GetMessage(goal, 0, session)};
                return;
            }
            if (const uint32_t since = Load32(kSince); since != 0 && IsOlderThan(since, kLongestArrival))
            {
                Store32(kSince, 0);
                next = {kIsOver, Call(ctx, base, join_failure_get_message, 0u, session, kNoAnswer)};
                return;
            }
            if (!True(Call(ctx, base, session_is_usable, goal)))
                return;
            Store32(kSince, 0);
            next.step = kAllGo;
            if (Load64(join + kNumber) != 0)
                return;
            // The party has made this session itself: the others must be told how to find it
            const uint32_t changed = room, description = room + 112, mostPlayers = room - 16;
            if (True(Call(ctx, base, system_session_get_description, Load32(goal + kSystemSession), 0u, description, mostPlayers)))
            {
                CopyBytes(changed, join, kJoinSize);
                Store64(changed + kSessionId, Load64(description));
                CopyBytes(changed + kSessionKey, description + 44, 16);
                CopyBytes(changed + kHostAddress, description + 8, 36);
                Store32(changed + kKindOfNetwork, Load32(goal + kKind));
                Store32(changed + kMostPlayers, Load32(mostPlayers));
                Store64(changed + kNumber, Load64(goal + kSystemNumber));
                Share(values + kPlannedJoin, changed);
            }
            else
                Close(goal);
        }
        void DoAllGo(Next& next, uint32_t join, uint32_t session, uint32_t values, uint32_t goal)
        {
            const uint32_t isForMatch = Load32(join + kIsForMatch);
            // The leader is there already, and waits until the session is complete
            if (IsRunning(session))
            {
                constexpr uint32_t kPeerSize = 280, kPeerState = 108, kIsReady = 8;
                AnswerWish(join);
                if (Load32(goal + kState) == 0)
                    next = {kIsOver, GetMessage(goal, 0, session)};
                else if (IsOpen(goal) && Load32(goal + Load32(goal + kThisConsole) * kPeerSize + kPeerState) == kIsReady)
                {
                    next.step = Load32(join + kIsForMatch) != 0 ? kIsOver : kLeaveParty;
                    if (next.step == kLeaveParty)
                        Store32(kSince, Now());
                }
                return;
            }
            // Everybody else follows, once
            if (Load8(kHasFollowed) != 0)
                return;
            if (isForMatch != 0 && (values == 0 || (Load32(values + kHopper + 40) & 1) == 0))
                return;
            const uint32_t serviceFacts = GetServiceFacts(join, values, goal);
            Close(goal);
            // Two arguments on the stack
            Store32(ctx.r1.u32 + 84, serviceFacts);
            Store32(ctx.r1.u32 + 92, 2);
            Call(ctx, base, session_join_as_guest, goal, isForMatch == 0 ? 3u : 12u, Load32(join + kKindOfNetwork),
                Load32(join + kMostPlayers), join + kSessionId, join + kSessionKey, join + kHostAddress, Whole{Load64(join + kNumber)});
            Store8(kHasFollowed, 1);
        }
        void DoLeaveParty(uint32_t join, uint32_t session)
        {
            if (!IsRunning(session))
            {
                if (!True(Call(ctx, base, session_is_leaving, session)))
                    LeaveAndJoin(session);
                return;
            }
            // The one who leads the party goes last: when nobody else is left, or after some time
            AnswerWish(join);
            if (Load32(session + kLeadsAlone) != 1)
            {
                if (!IsOlderThan(Load32(kSince), kLongestWait))
                    return;
                Store32(kSince, 0);
            }
            LeaveAndJoin(session);
        }
        // Tells the party how it ended, and takes the plan away
        void ShareEnd(uint32_t join, uint32_t values, uint32_t reason)
        {
            const uint32_t empty = room;
            Clear(empty);
            if (Load32(join + kIsForMatch) == 0)
            {
                Store32(empty + kReason, reason);
                Share(values + kWishedJoin, empty);
                Store32(empty + kReason, 0);
            }
            else
                Store32(kProgress, reason != 1 ? reason : 0);
            Share(values + kPlannedJoin, empty);
        }
        void DoGoBack(Next& next, uint32_t join, uint32_t goal)
        {
            // If only the third session is there, the second one is meant. If both are, they change their roles
            bool mustSwap = false;
            if (Load32(join + kGoesToThird) == 1)
            {
                if (!IsOpen(second) && IsOpen(third))
                    goal = second;
                else
                    mustSwap = IsOpen(second) && IsOpen(third);
            }
            // The one who leads the session leaves it last, as above
            bool mayLeave = false;
            if (IsRunning(goal) && IsOpen(goal))
                mayLeave = Load32(goal + kLeadsAlone) == 1 || IsOlderThan(Load32(kSince), kLongestWait);
            else
                mayLeave = IsOpen(goal);
            if (mayLeave)
            {
                if (mustSwap)
                    Swap(92, 96);
                Leave(goal);
            }
            if (Load32(goal + kState) == 0)
            {
                next.step = kNothing;
                Store32(kProgress, 0);
            }
        }
    };
}

// One step of joining another session, in each round of the network code: takes up new wishes (somebody was invited, or the search has
// found a match), and then does the next step, either for this console alone or for the whole party. At the end the list of consoles
// that wait to join us is looked after.
//   Out: r3 = what the last function gave back; nobody uses it
H3_REPLACE_INT(820913E0, remote_join_update, {
    GuestFrame frame(ctx, base, 512 - 80);
    RemoteJoin joining{ctx, base, frame.Address(64)};
    // Is somebody using a controller? Then nothing new may begin by itself
    const bool isBusy = True(Call(ctx, base, controllers_are_any_active));
    joining.Look();
    Store8(kIsBusy, isBusy);
    // A new wish only when the last one is done
    if (joining.MayBegin(isBusy))
        joining.TakeUpWish();
    if (Load32(kOwnStep) != kIdle)
        joining.DoOwnStep();
    else
        joining.DoStep();
    return Call(ctx, base, network_join_queue_update);
})
