// How fast may this console send? Nobody knows how much the internet connection of a player can take, so the game finds it out: it sends
// a little more, watches if answers take longer or messages get lost, and goes back if they do.
//
// They call other functions of the game or change its memory, in the same order as the original.
// H3Native/README.md explains how to read these functions; names are guesses.

#include "cseries/random_seeds.h"
#include "cseries/whole_numbers.h"
#include "objects/call_helpers.h"
#include "replace.h"
#include "types/variables_network.h"

#include <algorithm>
#include <bit>
#include <cmath>
#include <cstdint>

H3_GAME_FUNCTION(82080608, system_milliseconds);
H3_GAME_FUNCTION(82125E10, connections_update);
H3_GAME_FUNCTION(82126490, network_session_busy);
H3_GAME_FUNCTION(821265D8, network_note_bandwidth);
H3_GAME_FUNCTION(823DBD08, connections_share_out_bandwidth);
H3_GAME_FUNCTION(823DC918, connection_set_rate);
H3_GAME_FUNCTION(823DC9F8, connection_note_waiting_bytes);
H3_GAME_FUNCTION(8243C9D0, traffic_count_update);

namespace
{
    using namespace h3::native::objects::call_helpers;
    namespace objects = h3::native::objects;
    namespace ppc = h3::native::cseries::ppc;
    using namespace h3::native::cseries::random_seeds;
    using namespace h3::native::cseries::whole_numbers;
    using h3::native::Call;
    using h3::native::GuestFrame;
    using objects::Load32;
    using objects::Load8;
    using objects::Single;

    using namespace h3::native::vars;
    using h3::native::cseries::whole_numbers::Divide;

    // Of one connection
    constexpr uint32_t kConnections = 56, kConnectionSize = 4328, kCount = 32;
    enum ConnectionField
    {
        kState = 2672,                // 0: not in use
        kReceivedAt = 2752,           // when something was heard last
        kDelay = 2756,                // how long an answer takes, in milliseconds, and how much that varies (three numbers)
        kDelayMeasured = 2760,
        kDelayBase = 2764,
        kDelaySpread = 2768,
        kSent = 3056,                 // counts what is sent {.., +36 a factor for one second, .., +208 how many bytes in the last parts}
        kArrived = 3272,              // the same for what has arrived over there
        kIsMeasured = 4076,           // (bytes, as in connections_update) it is ready
        kIsNeeded = 4077,             // the game can't do without it
        kIsOfMatch = 4078,            // a match uses it
        kIsToClient = 4079,           // this console leads the match
        kIsToHost = 4080,             // the other one leads it
        kIsPlaying = 4081,
        kIsJoining = 4082,
        kIsTested = 4083,             // its speed is being found out
        kSpeed = 4084,                // bits in a second
        kPackets = 4088,              // packets in a second
        kIsLittle = 4092,             // (byte) the speed is so low that it matters
        kHasTooLittle = 4093,         // (byte) not everything could be sent
        kBytesSent = 4096,            // since the last round, and how many of them have arrived
        kBytesArrived = 4100,
        kLeastDelay = 4104,           // the least and the most delay of this time, and the same for the losses
        kMostDelay = 4108,
        kLeastLoss = 4112,
        kMostLoss = 4116,
        kDelayAtRound = 4120,
        kDelayBefore = 4124,          // delay and losses at the time before
        kLossBefore = 4128,
        kGood = 4132,                 // how many messages have arrived, and how many are lost
        kLost = 4136,
        kDelayNote = 4140,            // the delay at the last note, and more
        kSpreadNote = 4144,
        kDelayNoteBefore = 4148,
        kParts = 4152,                // what the bytes were used for: three numbers, then their share in percent
        kPartShares = 4164,
        kLossSum = 4176,              // the losses, smoothed: the sum, percent of all messages, and how much that varies
        kLoss = 4180,
        kLossSpread = 4184,
        kSentRate = 4192,             // bits in a second: sent, and arrived
        kArrivedRate = 4196,
        kDelayAllowed = 4200,         // while the speed is raised: more delay is a bad sign, or -1
        kDelayOfAll = 4204,           // the same for a common cause, or -1
        kDelayLimit = 4208,           // more delay means that too much is sent, or -1: not known yet
        kLossLimit = 4212,            // the same for losses
        kHasLowerLimit = 4216,        // (byte)
        kGoodLoss = 4220,             // the losses, how much they vary, and the speed at which that was
        kGoodLossSpread = 4224,
        kGoodSpeed = 4228,
        kIsProven = 4232,             // (byte) a higher speed has worked once
        kLastStep = 4236,             // how much was added to the speed
        kMostSpeed = 4240,            // the most that the connection is to get now
        kWantedSpeed = 4244,          // what it could use
        kPause = 4248,                // after it was too much: how long to be content with less, since when, how many milliseconds
        kPauseSince = 4252,
        kPauseTime = 4256,
        kBursts = 4260,               // how often many messages were lost at once
        kSetbacks = 4284,             // how often a higher speed didn't work, and how often it did, one after the other
        kSuccesses = 4288,
        kProblems = 4292,
        kSpeedBefore = 4296,          // before the change that is being tested, or -1
        kWantsMore = 4300,            // (byte)
    };

    // How the work stands
    constexpr uint32_t kWork = 0x21E00;
    enum WorkField
    {
        kPlan = kWork + 0,            // see Plan
        kStep = kWork + 4,            // see Step
        kIsLimited = kWork + 10,      // (byte)
        kMostSent = kWork + 16,       // bits in a second, together
        kEstimate = kWork + 20,       // how much this console can send, or -1
        kHasMatch = kWork + 44,       // (byte)
        kHadTurn = kWork + 48,        // one bit for each connection whose speed was raised already
        kSharedAt = kWork + 52,       // when it was shared out last
        kStepSince = kWork + 56,      // since when the step runs, or -1
        kAnswerTime = kWork + 60,     // how long it took until something was seen of the change
        kRaisedAt = kWork + 64,       // when a speed was raised last, or -1
        kRaiseWait = kWork + 68,      // how long to wait then, or -1
        kTotal = kWork + 320,         // how much this console may send in all
        kNotedAt = kWork + 328,       // when the last round was, and the last long one
        kLongNotedAt = kWork + 332,
        kMustShare = kWork + 336,     // (bytes) share it out again
        kMustStop = kWork + 337,      // a new connection, or a change of the match: no experiments now
        kHasChanged = kWork + 338,    // a speed was changed, so what is measured now means nothing
        kIsCalm = kWork + 356,        // delays and losses stay as they are
        kWaitsFor = kWork + 360,      // one bit for each connection that has given no answer since the change
    };
    enum Plan
    {
        kNoPlan = 0,
        kRaiseNew = 1,       // connections that have never been tested
        kRaiseTogether = 2,  // all that failed before, at the same time
        kRaise = 3,          // those that want more
        kShareOut = 4,       // give each its part of the total
    };
    enum Step
    {
        kRests = 0,
        kRaises = 1,
        kWatches = 2,  // does it work?
        kDrains = 3,   // it was too much: for a moment, send less than before, so that nothing waits any more
        kSettles = 4,  // back to the speed before
        kLowers = 5,   // too much, without an experiment
    };

    uint32_t AnswerIs(bool value) { return value ? 1u : 0u; }
    int32_t Percent(uint32_t of, uint32_t percent) { return int32_t(of * percent) / 100; }
    // As the console does it: by 32 and more, only the sign is left
    int32_t ShiftDown(int32_t value, uint32_t by) { return value >> std::min(by & 63, 31u); }
    int32_t Number(uint32_t address) { return int32_t(Load32(address)); }
    // How far two numbers are from each other. (If that is more than fits into 32 bits, the upper part is lost, as in the original)
    int32_t Distance(int32_t a, int32_t b)
    {
        const uint32_t difference = uint32_t(a) - uint32_t(b);
        return int32_t(int32_t(difference) < 0 ? 0u - difference : difference);
    }

    struct SpeedKeeper
    {
        // Numbers in the settings. Speeds are bits in a second, times are milliseconds. What most of them are for follows from the use
        enum Setting
        {
            kCountsAgain = 368, kLeastSpeed = 376, kSmallSpeed = 380, kMostForExperiment = 404, kMostToOther = 408, kMostToHost = 412,
                kMostToClient = 416, kDelayShift = 464, kRoundTime = 508, kEnoughForVoice = 520, kEstimateShift = 532,
            kPacketTime = 564, kPacketTimeBefore = 568, kPacketTimeOfMatch = 572,
            kLongRoundTime = 628, kLeastSpread = 632, kNearlyAllFrom = 636, kNearlyAll = 640, kSetbacksForPause = 656, kPauseLength = 660,
            kLossSumShift = 664, kLossSpreadShift = 668, kLossReserve = 676, kLeastLossSpread = 680, kLeastLossVariation = 684, kDelayReserve = 672,
            kSmallChange = 688, kMostPause = 692, kLossFactor = 696, kLossSpreadFactor = 700, kDelayFactor = 748, kLowered = 760, kLoweredOther = 764,
            kDoublingsForJoining = 784, kMostStepLimited = 788, kMostStep = 792, kWaitBase = 796, kWaitForEach = 800, kWaitRandom = 804,
            kSpreadFactor = 808, kTotalShift = 812, kMostTotalDoublings = 816, kChecksOthers = 820, kMostSuccesses = 824,
            kFewPackets = 828, kVeryLate = 832, kLowersAll = 836, kForgetsLimit = 837, kTakesTurns = 838, kBlamesAll = 839,
            kLowersCount = 840, kStepByShare = 841, kUsesSpreadFactor = 842, kRaisesFailed = 843, kBurstLoss = 844, kBurstMessages = 848,
            kCountsBursts = 852, kGrowth = 856,
        };
        static constexpr uint32_t kGrowthSize = 48;  // see Growth
        static constexpr uint32_t kEight = 0x82026480, kAll = kNone;

        PPCContext& ctx;
        uint8_t* base;
        uint32_t connections;

        // Settings that the original reads before it calls anything
        int32_t longRoundTime, leastSpread, nearlyAllFrom, nearlyAll, leastLossSpread, leastLossVariation, setbacksForPause, smallChange, mostPause;
        uint32_t lossSumShift, lossSpreadShift, delayReserve, lossReserve, pauseLength;

        // What the look at all connections has found. Each list has one bit for each connection
        uint32_t all = 0, tooMuch = 0, wantsMore = 0, isNew = 0, canTryAgain = 0, hasFailed = 0, wantsMuch = 0;
        uint32_t count = 0, fineCount = 0, ofMatchCount = 0, neededCount = 0, newCount = 0, againCount = 0;
        uint32_t sent = 0;            // bits in a second, all together
        uint32_t wanted = 0;          // the sum of what they could use, or -1: a lot
        uint32_t arrived = 0;
        bool isRound = false, isLongRound = false, hadChange = false, knowsLimits = true;
        bool isJoining = false, hasClient = false, hasHost = false;
        uint32_t passed = 0;          // since the last round

        // How a plan proceeds. There are four of these in the settings
        struct Growth
        {
            uint32_t firstStep, successShift, mostDoublings, watchTime, answerTime, drainTime;
            double drainShare;
            uint32_t leastDrop, settleTime, leastStep, mostStep, stepPercent;
        };
        Growth growth, usual;
        uint32_t chosen = 0;          // the connections of the experiment
        bool isTogether = false, forgetsSuccesses = false, mayRaise = true;

        // ---- small things ----

        uint32_t Settings() const { return Load32(connections + 16); }
        uint32_t Get(uint32_t setting) const { return Load32(Settings() + setting); }
        int32_t GetNumber(uint32_t setting) const { return int32_t(Get(setting)); }
        bool Is(uint32_t setting) const { return Load8(Settings() + setting) != 0; }
        uint32_t Work(uint32_t field) const { return Load32(connections + field); }
        void SetWork(uint32_t field, uint32_t value) { Store32(connections + field, value); }
        uint32_t Connection(uint32_t i) const { return connections + kConnections + i * kConnectionSize; }
        static bool IsUsed(uint32_t connection) { return Load32(connection + kState) != 0 && Load8(connection + kIsMeasured) != 0; }
        static bool Matters(uint32_t connection) { return Load8(connection + kIsOfMatch) != 0 || Load8(connection + kIsNeeded) != 0; }
        static bool IsKnown(uint32_t address) { return Load32(address) != kNone; }
        static void Add(uint32_t address, uint32_t value) { Store32(address, Load32(address) + value); }

        // The network has a clock of its own that stands still during a piece of work
        uint32_t Now() { return Load8(kClockIsHeld) != 0 ? (ctx.r3.u32 = Load32(kHeldTime)) : Call(ctx, base, system_milliseconds); }
        void SetSpeed(uint32_t i, uint32_t speed) { Call(ctx, base, connection_set_rate, connections, i, speed); }
        // How many bits in a second went through
        int32_t GetRate(uint32_t counter)
        {
            Call(ctx, base, traffic_count_update, counter);
            const double bytes = Single(Single(double(Number(counter + 208))) * Real(counter + 36));
            return ppc::Fctiwz(Single(bytes * Real(kEight)));
        }
        void Begin(uint32_t step)
        {
            SetWork(kStepSince, kNone);
            SetWork(kStep, step);
        }
        Growth ReadGrowth(uint32_t plan) const
        {
            const uint32_t at = Settings() + kGrowth + (plan == kShareOut ? 0 : plan) * kGrowthSize;
            return {Load32(at), Load32(at + 4), Load32(at + 8), Load32(at + 12), Load32(at + 16), Load32(at + 20), Real(at + 24),
                Load32(at + 28), Load32(at + 32), Load32(at + 36), Load32(at + 40), Load32(at + 44)};
        }

        void ReadSettings()
        {
            longRoundTime = GetNumber(kLongRoundTime);
            leastSpread = GetNumber(kLeastSpread);
            nearlyAllFrom = GetNumber(kNearlyAllFrom);
            nearlyAll = GetNumber(kNearlyAll);
            leastLossSpread = GetNumber(kLeastLossSpread);
            leastLossVariation = GetNumber(kLeastLossVariation);
            setbacksForPause = GetNumber(kSetbacksForPause);
            smallChange = GetNumber(kSmallChange);
            mostPause = GetNumber(kMostPause);
            lossSumShift = Get(kLossSumShift);
            lossSpreadShift = Get(kLossSpreadShift);
            delayReserve = Get(kDelayReserve);
            lossReserve = Get(kLossReserve);
            pauseLength = Get(kPauseLength);
            usual = ReadGrowth(kNoPlan);
        }

        // ---- the look at all connections ----

        void Prepare(uint32_t allChanged)
        {
            passed = Now() - Work(kNotedAt);
            isRound = int32_t(passed) >= GetNumber(kRoundTime);
            hadChange = Load8(connections + kHasChanged) != 0;
            Store8(connections + kHasChanged, 0);
            if (isRound)
                SetWork(kNotedAt, Now());
            const uint32_t before = Work(kLongNotedAt);
            isLongRound = int32_t(Now() - before) >= longRoundTime;
            if (isLongRound)
                SetWork(kLongNotedAt, Now());
            // Is there a new connection, or one that is used in another way?
            if (True(Call(ctx, base, connections_update, connections, allChanged)))
            {
                isRound = hadChange = true;
                Store8(connections + kMustStop, 1);
                Store8(connections + kMustShare, 1);
            }
            if (True(Call(ctx, base, network_session_busy)))
                Store8(connections + kMustStop, 1);
            if (isLongRound)
                Store8(connections + kIsCalm, 1);
        }

        // A connection that had to be content with less for a while may have as much as before
        void EndPause(uint32_t connection)
        {
            const uint32_t since = Load32(connection + kPauseSince);
            if (since != 0 && int32_t(Now() - since) < Number(connection + kPauseTime))
                return;
            const bool isToHost = Load8(connection + kIsToHost) != 0, isToClient = Load8(connection + kIsToClient) != 0;
            const uint32_t most = Get(isToHost ? kMostToHost : isToClient ? kMostToClient : kMostToOther);
            if (Number(connection + kMostSpeed) >= int32_t(most))
                return;
            Store32(connection + kMostSpeed, most);
            Store32(connection + kPauseSince, Now());
            if (Load32(connection + kPauseTime) == 0)
                Store32(connection + kPauseTime, pauseLength);
            Store8(connections + kMustShare, 1);
        }

        // Counts a connection, and finds out if it could use a higher speed
        void Sort(uint32_t connection, uint32_t bit)
        {
            if (Load8(connection + kIsPlaying) != 0 && Load8(connection + kIsJoining) != 0)
                isJoining = true;
            hasClient |= Load8(connection + kIsToClient) != 0;
            hasHost |= Load8(connection + kIsToHost) != 0;
            count++;
            all |= bit;
            if (wanted != kNone)
                wanted = Number(connection + kWantedSpeed) > GetNumber(kSmallSpeed) ? kNone : wanted + Load32(connection + kWantedSpeed);
            const bool isOfMatch = Load8(connection + kIsOfMatch) != 0, isNeeded = Load8(connection + kIsNeeded) != 0;
            const bool isTested = isOfMatch || (isNeeded && Work(kStep) != kRests);
            Store8(connection + kIsTested, AnswerIs(isTested));
            if (isOfMatch)
                ofMatchCount++;
            else if (isNeeded)
                neededCount++;

            const int32_t rate = GetRate(connection + kSent);
            sent += uint32_t(rate);
            const int32_t speed = Number(connection + kSpeed), most = Number(connection + kMostSpeed);
            // It wants more if it uses nearly everything that it has
            const bool usesAll = Load8(connection + kIsTested) != 0 || (Load8(connection + kIsNeeded) != 0 ? speed < most :
                rate >= int32_t(uint32_t(speed) - uint32_t(rate > nearlyAllFrom ? nearlyAllFrom : nearlyAll)));
            const uint32_t isProven = Load8(connection + kIsProven);
            if (isProven == 0 && speed < most && Load8(connection + kIsTested) != 0)
            {
                isNew |= bit;
                newCount++;
            }
            if (usesAll && speed < most)
            {
                wantsMore |= bit;
                Store8(connection + kWantsMore, 1);
                if (isProven == 1 && (Load32(connection + kSetbacks) == 0 || Is(kRaisesFailed)))
                {
                    canTryAgain |= bit;
                    againCount++;
                }
                if (!IsKnown(connection + kDelayLimit) || !IsKnown(connection + kLossLimit))
                    knowsLimits = false;
            }
            else
                Store8(connection + kWantsMore, 0);
            if (Load32(connection + kSetbacks) != 0)
                hasFailed |= bit;
            if (most != GetNumber(kLeastSpeed) && Number(connection + kWantedSpeed) > GetNumber(kSmallSpeed))
                wantsMuch |= bit;
        }

        // From time to time: how many messages are lost, and is that still the same as before?
        void NoteLosses(uint32_t connection)
        {
            const uint32_t lost = Load32(connection + kLost), messages = lost + Load32(connection + kGood);
            if (int32_t(messages) <= 0)
                return;
            const int32_t percent = int32_t(lost * 100) / int32_t(messages);
            if (percent == -1)
                return;
            // Many at once: that is counted elsewhere
            if (GetNumber(kBurstLoss) != 0 && percent >= GetNumber(kBurstLoss))
            {
                if (int32_t(messages) >= GetNumber(kBurstMessages))
                    Add(connection + kBursts, 1);
                if (int32_t(messages) >= GetNumber(kBurstMessages) || Get(kCountsBursts) != 0)
                    return;
            }
            const int32_t difference = int32_t(uint32_t(percent) - Load32(connection + kLoss));
            const uint32_t oldSpread = Load32(connection + kLossSpread);
            Add(connection + kLossSum, uint32_t(difference));
            const int32_t loss = ShiftDown(Number(connection + kLossSum), lossSumShift);
            Store32(connection + kLoss, uint32_t(loss));
            const uint32_t distance = uint32_t(difference < 0 ? -difference : difference);
            const int32_t spread = std::max(int32_t(uint32_t(ShiftDown(int32_t(distance - oldSpread), lossSpreadShift)) + oldSpread),
                leastLossVariation);
            Store32(connection + kLossSpread, uint32_t(spread));
            if (loss < Number(connection + kLeastLoss))
                Store32(connection + kLeastLoss, uint32_t(loss));
            if (loss > Number(connection + kMostLoss))
                Store32(connection + kMostLoss, uint32_t(loss));
            if (IsKnown(connection + kLossBefore) && Distance(loss, Number(connection + kLossBefore)) > spread)
                Store8(connections + kIsCalm, 0);
        }
        void DoLongRound(uint32_t connection, uint32_t bit)
        {
            // The delay doesn't grow any more: whatever was changed has had its effect here
            if (Load32(connection + kDelayNoteBefore) != 0 && Number(connection + kDelayNote) <= Number(connection + kDelayNoteBefore))
                SetWork(kWaitsFor, Work(kWaitsFor) & ~bit);
            if (IsKnown(connection + kSpreadNote))
            {
                const uint32_t spread = Load32(connection + kDelayBase);
                Add(connection + kDelayBase, uint32_t(ShiftDown(int32_t(Load32(connection + kSpreadNote) - spread), Get(kDelayShift))));
            }
            NoteLosses(connection);
            // What are the bytes used for?
            const uint32_t first = Load32(connection + kParts), second = Load32(connection + kParts + 4), third = Load32(connection + kParts + 8);
            const int32_t sum = int32_t(first + second + third);
            Store32(connection + kPartShares, sum > 0 ? uint32_t(int32_t(first * 100) / sum) : 0);
            Store32(connection + kPartShares + 4, sum > 0 ? uint32_t(int32_t(second * 100) / sum) : 0);
            Store32(connection + kPartShares + 8, sum > 0 ? uint32_t(int32_t(third * 100) / sum) : 0);
            // Begin the next notes
            const uint32_t delay = Load32(connection + kDelay);
            Store32(connection + kDelayNoteBefore, Load32(connection + kDelayNote));
            Store32(connection + kSpreadNote, Load32(connection + kDelayMeasured));
            Store32(connection + kLossBefore, Load32(connection + kLoss));
            for (const uint32_t field : {uint32_t(kGood), uint32_t(kLost), uint32_t(kParts), uint32_t(kParts) + 4, uint32_t(kParts) + 8})
                Store32(connection + field, 0);
            Store32(connection + kDelayBefore, delay);
            Store32(connection + kDelayNote, delay);
        }

        // How much delay is still good: the usual one, and a reserve
        void SetDelayLimit(uint32_t connection)
        {
            const uint32_t limit = Load32(connection + kDelayLimit);
            const int32_t spread = std::max(Number(connection + kDelayBase), Number(connection + kDelaySpread));
            // Not while it varies more than usual
            if (limit != kNone && int32_t(Load32(connection + kMostDelay) - Load32(connection + kLeastDelay)) > spread)
                return;
            const uint32_t packetTime = Get(Load8(connection + kIsOfMatch) != 0 ? kPacketTimeOfMatch : kPacketTime);
            const int32_t newLimit = Percent(Load32(connection + kDelay) + packetTime + uint32_t(spread) + delayReserve, Get(kDelayFactor));
            if (limit != kNone && Load8(connection + kHasLowerLimit) != 0 && newLimit >= int32_t(limit))
                return;
            Store32(connection + kDelayLimit, uint32_t(newLimit));
            Store8(connection + kHasLowerLimit, 1);
        }
        // How many losses are still good. The limit goes with the least that was seen, and with the speed at which that was
        void SetLossLimit(uint32_t connection)
        {
            const uint32_t limit = Load32(connection + kLossLimit), goodSpeed = Load32(connection + kGoodSpeed);
            const int32_t varied = int32_t(Load32(connection + kMostLoss) - Load32(connection + kLeastLoss));
            if (limit != kNone && goodSpeed != kNone && varied > Number(connection + kLossSpread))
                return;
            const int32_t spread = std::max(Number(connection + kLossSpread), leastLossSpread);
            const uint32_t loss = Load32(connection + kLoss);
            const int32_t wouldBe = int32_t(uint32_t(Percent(Get(kLossFactor), loss)) + uint32_t(Percent(Get(kLossSpreadFactor), uint32_t(spread))) +
                loss + lossReserve);
            const auto WithoutSpread = [&] { return int32_t(uint32_t(wouldBe) - Load32(connection + kGoodLossSpread)); };
            if (limit == kNone || goodSpeed == kNone || WithoutSpread() < Number(connection + kGoodLoss))
                Store32(connection + kLossLimit, uint32_t(wouldBe));
            if (goodSpeed != kNone && wouldBe >= Number(connection + kGoodLoss))
            {
                if (WithoutSpread() <= int32_t(limit) && int32_t(goodSpeed) < Number(connection + kSpeed))
                    Store32(connection + kGoodSpeed, Load32(connection + kSpeed));
                return;
            }
            Store32(connection + kGoodLoss, uint32_t(wouldBe));
            Store32(connection + kGoodLossSpread, uint32_t(spread));
            Store32(connection + kGoodSpeed, Load32(connection + kSpeed));
        }
        void DoRound(uint32_t i, uint32_t connection)
        {
            // Right after a change the numbers belong to two speeds, and are worth nothing
            if (!hadChange)
            {
                uint32_t sentRate = 0, arrivedRate = 0;
                if (int32_t(passed) > 0)
                {
                    constexpr uint32_t kBits = 8 * 1000;  // of a byte, for one second
                    arrivedRate = uint32_t(int32_t(Load32(connection + kBytesArrived) * kBits) / int32_t(passed));
                    sentRate = uint32_t(int32_t(Load32(connection + kBytesSent) * kBits) / int32_t(passed));
                    arrived += arrivedRate;
                    if (Load8(connection + kIsOfMatch) != 0)
                        Call(ctx, base, connection_note_waiting_bytes, connections, i, sentRate, arrivedRate);
                    if (int32_t(arrivedRate) > Number(connection + kSpeed))
                        arrivedRate = Load32(connection + kSpeed);
                }
                const bool isEnough = Load8(connection + kHasTooLittle) == 0 || int32_t(arrivedRate) >= GetNumber(kEnoughForVoice);
                if (isEnough && Load8(connection + kIsLittle) == 0)
                    fineCount++;
                SetDelayLimit(connection);
                Store32(connection + kSentRate, sentRate);
                Store32(connection + kArrivedRate, arrivedRate);
            }
            SetLossLimit(connection);
            Store32(connection + kBytesSent, 0);
            Store32(connection + kBytesArrived, 0);
            Store32(connection + kLeastDelay, 9999);
            Store32(connection + kMostDelay, 0);
            Store32(connection + kDelayAtRound, Load32(connection + kDelay));
            Store32(connection + kLeastLoss, 100);
            Store32(connection + kMostLoss, 0);
        }
        // Is too much sent through a connection?
        bool IsTooMuch(uint32_t connection)
        {
            const int32_t delay = Number(connection + kDelay);
            if (IsKnown(connection + kDelayLimit) && delay > Number(connection + kDelayLimit))
                return true;
            if (Load8(connection + kIsOfMatch) != 0 && Get(kVeryLate) != 0 && delay >= GetNumber(kVeryLate) &&
                ppc::Fctiwz(Real(connection + kPackets)) >= GetNumber(kFewPackets))
                return true;
            return IsKnown(connection + kLossLimit) && Number(connection + kLoss) > Number(connection + kLossLimit);
        }

        void LookAtAll(uint32_t allChanged)
        {
            ReadSettings();
            Prepare(allChanged);

            for (uint32_t i = 0; i < kCount; i++)
            {
                const uint32_t connection = Connection(i), bit = 1u << i;
                if (!IsUsed(connection))
                    continue;
                if (Matters(connection))
                    EndPause(connection);
                Sort(connection, bit);
                if (isLongRound)
                    DoLongRound(connection, bit);
                // Does the delay stay as it was?
                if (IsKnown(connection + kDelayBefore))
                {
                    const int32_t difference = Distance(Number(connection + kDelay), Number(connection + kDelayBefore));
                    const int32_t spread = std::max(Number(connection + kDelayBase), leastSpread);
                    if (difference > Percent(Get(kSpreadFactor), uint32_t(spread)))
                        Store8(connections + kIsCalm, 0);
                }
                if (isRound)
                    DoRound(i, connection);
                if (Matters(connection) && IsTooMuch(connection))
                    tooMuch |= bit;
            }
            Store8(connections + kHasMatch, AnswerIs(ofMatchCount != 0));
            if (isRound && !hadChange)
                Call(ctx, base, network_note_bandwidth, connections, arrived, count, fineCount);
            if (Work(kStep) == kRests && int32_t(sent) > int32_t(Work(kMostSent)))
                SetWork(kMostSent, sent);
        }

        // ---- what to do next ----

        // A console that doesn't lead the match waits for a while after an experiment, not always the same time, so that all of them don't
        // send more at once
        void WaitForOthers()
        {
            const uint32_t last = Work(kRaisedAt);
            if (last == kNone)
                return;
            if (!hasHost)
            {
                SetWork(kRaisedAt, kNone);
                return;
            }
            const uint32_t wait = Work(kRaiseWait);
            if (wait == kNone)
            {
                mayRaise = false;
                const uint32_t usually = Get(kWaitForEach) * (count - 1) + Get(kWaitBase), random = Get(kWaitRandom);
                const uint32_t range = SignedOf(random) - SignedOf(0u - random);
                // (The shared random number, not that of the network: the original takes this one here)
                const uint32_t drawn = NextRandom(h3::native::cseries::random_seeds::LocalRandomSeed()) >> 16;
                const uint32_t percent = SignedOf((range * drawn >> 16) + SignedOf(0u - random));  // from -random to +random
                SetWork(kRaiseWait, uint32_t(Percent(percent, usually)) + usually);
                return;
            }
            if (int32_t(Now() - last) < int32_t(wait))
            {
                mayRaise = false;
                return;
            }
            SetWork(kRaisedAt, kNone);
            SetWork(kRaiseWait, kNone);
        }
        static uint32_t SignedOf(uint32_t value) { return uint32_t(int32_t(int16_t(value))); }

        // Each connection gets its turn before one gets a second one
        void TakeTurns()
        {
            if (!Is(kTakesTurns))
                return;
            const uint32_t left = wantsMore & ~Work(kHadTurn);
            if (left == 0)
                SetWork(kHadTurn, 0);
            else
                wantsMore = (left & ~canTryAgain) != 0 ? left & ~canTryAgain : left;
        }

        // Nothing is going on: which plan comes next?
        uint32_t ChoosePlan()
        {
            const uint32_t plan = Work(kPlan);
            Store8(connections + kMustStop, 0);
            if (tooMuch != 0)
            {
                SetWork(kStep, kLowers);
                SetWork(kStepSince, kNone);
                return plan;
            }
            if (Load8(connections + kMustShare) == 0)
            {
                const uint32_t last = Work(kSharedAt);
                if (int32_t(Now() - last) < int32_t(pauseLength))
                    return ChooseExperiment(plan);
            }
            Store8(connections + kMustShare, 0);
            SetWork(kSharedAt, Now());
            return kShareOut;
        }
        uint32_t ChooseExperiment(uint32_t plan)
        {
            // An experiment only means something if the usual delay and losses are known, and stay the same
            if (!knowsLimits)
                return kNoPlan;
            if (True(Call(ctx, base, network_session_busy)))
            {
                Store8(connections + kMustStop, 1);
                return kNoPlan;
            }
            if (Load8(connections + kIsCalm) == 0 || wantsMore == 0 || !mayRaise)
                return kNoPlan;
            if (isNew != 0)
                return kRaiseNew;
            if (canTryAgain != 0 && int32_t(againCount) > 1 && (wantsMore & ~canTryAgain) == 0)
            {
                if (plan != kRaiseTogether)
                    forgetsSuccesses = true;
                return kRaiseTogether;
            }
            return kRaise;
        }
        void BeginExperiment(uint32_t which, bool together)
        {
            chosen = which;
            isTogether = together;
            Begin(kRaises);
        }
        // Begins what was chosen
        void BeginPlan(uint32_t next)
        {
            const uint32_t plan = Work(kPlan);
            const bool isResting = Work(kStep) == kRests;
            growth = plan >= kRaiseNew && plan <= kRaise ? ReadGrowth(plan) : usual;
            switch (plan)
            {
            case kNoPlan:
                if (isResting && next != kNoPlan)
                    SetWork(kPlan, next);
                break;
            case kRaiseNew:
                if (isResting && next == plan)
                {
                    canTryAgain = isNew;
                    BeginExperiment(isNew, (hasFailed & isNew) == 0);
                }
                else if (isResting)
                    SetWork(kPlan, next);
                break;
            case kRaiseTogether:
                if (Work(kStep) == kLowers)
                    SetWork(kPlan, kRaise);
                else if (isResting && next == plan)
                    BeginExperiment(wantsMore, true);
                else if (isResting)
                    SetWork(kPlan, next);
                break;
            case kRaise:
                if (isResting && next == plan)
                    BeginExperiment(wantsMore, false);
                else if (isResting)
                    SetWork(kPlan, next);
                break;
            case kShareOut:
                if (isResting)
                {
                    Store32(ctx.r1.u32 + 84, wantsMore);  // two arguments on the stack
                    Store32(ctx.r1.u32 + 92, newCount);
                    const uint32_t isPlain = AnswerIs(wantsMuch == 0 && int32_t(count) > 0);
                    SetWork(kPlan, Call(ctx, base, connections_share_out_bandwidth, connections, sent, wanted, isPlain, AnswerIs(isJoining),
                        count, ofMatchCount, neededCount));
                    SetWork(kHadTurn, 0);
                }
                break;
            }
        }

        // ---- step 1: a higher speed ----

        struct Group { uint32_t connections, count; int32_t from, to; uint32_t successes; };

        // Finds the connection whose speed would still be lowest after its next step
        Group FindSlowest(int32_t mostStep)
        {
            Group found = {0, 0, 0, 0x7FFFFFFF, kNone};
            for (uint32_t i = 0; i < kCount; i++)
            {
                const uint32_t connection = Connection(i);
                if ((chosen & 1u << i) == 0)
                    continue;
                // The more often it has worked, and the more is sent in all, the larger the step: it doubles
                const int32_t successes = Number(connection + kSuccesses), speed = Number(connection + kSpeed);
                const bool joins = Load8(connection + kIsPlaying) != 0 && Load8(connection + kIsJoining) != 0;
                const int32_t most = joins ? GetNumber(kDoublingsForJoining) : int32_t(growth.mostDoublings);
                const int32_t bySuccess = std::min(ShiftDown(successes, growth.successShift), most);
                const int32_t byTotal = std::min(ShiftDown(int32_t(sent), Get(kTotalShift)), GetNumber(kMostTotalDoublings));
                const uint32_t doublings = uint32_t(std::max(bySuccess, byTotal)) & 63;
                const int32_t step = std::min(int32_t(doublings > 31 ? 0 : growth.firstStep << doublings), mostStep);
                const int32_t to = int32_t(uint32_t(step) + uint32_t(speed));
                if (to < found.to)
                    found = {1u << i, 1, speed, to, uint32_t(std::min(successes, GetNumber(kMostSuccesses)))};
            }
            return found;
        }
        // Others that are slower than that may come along, if there is enough for all of them
        void AddOthers(Group& group, int32_t mostStep)
        {
            uint32_t allowed = chosen;
            if (Is(kTakesTurns))
                allowed |= canTryAgain;
            else
                group.successes = kNone;
            while (group.to > group.from)
            {
                uint32_t members = group.connections, memberCount = group.count, needed = uint32_t(group.to) - uint32_t(group.from);
                for (uint32_t i = 0; i < kCount; i++)
                {
                    const uint32_t connection = Connection(i), bit = 1u << i;
                    if ((allowed & bit) == 0 || (members & bit) != 0)
                        continue;
                    const int32_t successes = std::min(Number(connection + kSuccesses), GetNumber(kMostSuccesses));
                    const int32_t speed = Number(connection + kSpeed);
                    if (speed >= group.to || speed < group.from || speed >= Number(connection + kMostSpeed) || speed >= GetNumber(kMostForExperiment))
                        continue;
                    if (group.successes != kNone && uint32_t(successes) != group.successes)
                        continue;
                    members |= bit;
                    needed += uint32_t(group.to) - uint32_t(speed);
                    memberCount++;
                }
                if (int32_t(needed) <= mostStep)
                {
                    group.connections = members;
                    group.count = memberCount;
                    return;
                }
                // Too much: a smaller step for all
                group.to -= int32_t(needed - uint32_t(mostStep) + memberCount - 1) / int32_t(memberCount);
            }
        }
        // How much more in all. Each connection gets the same part of it
        uint32_t GetStep(const Group& group)
        {
            const auto Limit = [&](int32_t step) {
                return std::min(std::max(step, int32_t(growth.leastStep)), int32_t(growth.mostStep));
            };
            const auto DivideAll = [&](int32_t number) { return int32_t(Divide(uint32_t(number), group.count)); };
            int32_t step = DivideAll(Limit(Percent(growth.stepPercent, sent)));
            if (Is(kStepByShare))
                for (uint32_t i = 0; i < kCount; i++)
                    if ((group.connections & 1u << i) != 0)
                    {
                        const int32_t total = Percent(Load32(Connection(i) + kSpeed) * growth.stepPercent, ofMatchCount);
                        step = std::min(step, DivideAll(Limit(total)));
                    }
            return uint32_t(step);
        }
        void DoRaise()
        {
            if (Load8(connections + kMustStop) != 0)
                return Begin(kRests);
            const bool isLimited = int32_t(sent) < int32_t(Work(kTotal)) && Load8(connections + kIsLimited) != 0;
            const int32_t mostStep = GetNumber(isLimited ? kMostStepLimited : kMostStep);
            Group group = FindSlowest(mostStep);
            if (isTogether)
                AddOthers(group, mostStep);
            SetWork(kHadTurn, Work(kHadTurn) | group.connections);
            const uint32_t step = GetStep(group);

            for (uint32_t i = 0; i < kCount; i++)
            {
                const uint32_t connection = Connection(i);
                if ((group.connections & 1u << i) == 0)
                    continue;
                if (forgetsSuccesses)
                    Store32(connection + kSuccesses, 0);
                const int32_t from = std::max(std::min(group.to, Number(connection + kMostSpeed)), GetNumber(kLeastSpeed));
                Store32(connection + kSpeedBefore, Load32(connection + kSpeed));
                // More delay than this afterwards means that it was too much
                const uint32_t packetTime = Get(Load8(connection + kIsOfMatch) != 0 ? kPacketTimeBefore : kPacketTime);
                const uint32_t spread = uint32_t(std::max(Number(connection + kDelayBase), Number(connection + kDelaySpread)));
                Store32(connection + kLastStep, step);
                Store32(connection + kDelayAllowed, Load32(connection + kDelay) + spread + packetTime + delayReserve);
                SetSpeed(i, uint32_t(from) + step);
            }
            // If the delay grows on all connections, then the cause is this console's own line
            for (uint32_t i = 0; i < kCount; i++)
            {
                const uint32_t connection = Connection(i);
                if (!IsUsed(connection))
                    continue;
                const uint32_t usually = Load32(connection + kDelayBase), delay = Load32(connection + kDelay);
                const uint32_t spread = Is(kUsesSpreadFactor) ? uint32_t(Percent(Get(kSpreadFactor), usually)) :
                    uint32_t(std::max(int32_t(usually), Number(connection + kDelaySpread)));
                Store32(connection + kDelayOfAll, spread + delay);
            }
            SetWork(kStepSince, Now());
            SetWork(kAnswerTime, 0);
            SetWork(kStep, kWatches);
            Store8(connections + kHasChanged, 1);
        }

        // ---- step 2: does it work? ----

        void DoWatch()
        {
            const uint32_t since = Work(kStepSince), time = Now() - since;
            uint32_t bad = tooMuch;
            bool isBad = bad != 0, isCommon = false;
            if (!isBad && int32_t(time) < int32_t(growth.answerTime))
                SetWork(kWaitsFor, all);
            else
            {
                if (Work(kWaitsFor) != 0)
                    SetWork(kAnswerTime, time);
                for (uint32_t i = 0; i < kCount; i++)
                {
                    const uint32_t connection = Connection(i);
                    if (IsUsed(connection) && IsKnown(connection + kSpeedBefore) && IsKnown(connection + kDelayAllowed) &&
                        Number(connection + kDelay) > Number(connection + kDelayAllowed))
                    {
                        isBad = true;
                        bad |= 1u << i;
                    }
                }
            }
            if (isBad)
            {
                // Is it the same for every other connection?
                bool isAny = false;
                isCommon = true;
                for (uint32_t i = 0; i < kCount; i++)
                {
                    const uint32_t connection = Connection(i);
                    if (!IsUsed(connection))
                        continue;
                    if (IsKnown(connection + kDelayOfAll) && Number(connection + kDelay) > Number(connection + kDelayOfAll))
                    {
                        isAny = true;
                        bad |= 1u << i;
                    }
                    else
                        isCommon = false;
                }
                isCommon &= isAny;
            }
            else
            {
                if (Load8(connections + kIsCalm) == 0)
                    SetWork(kAnswerTime, time);
                if (Load8(connections + kMustStop) == 0)
                    return FinishGoodRaise();
            }
            GoBack(bad, isBad, isCommon);
        }
        // The higher speed works, when nothing has happened for long enough. Then it stays
        void FinishGoodRaise()
        {
            const uint32_t since = Work(kStepSince);
            if (Now() - since < Work(kAnswerTime) + growth.watchTime)
                return;
            for (uint32_t i = 0; i < kCount; i++)
            {
                const uint32_t connection = Connection(i);
                if (!IsUsed(connection))
                    continue;
                if (IsKnown(connection + kSpeedBefore))
                {
                    Add(connection + kSuccesses, 1);
                    Store8(connection + kIsProven, 1);
                    Store32(connection + kSetbacks, 0);
                    // The step was a little more than needed, to be sure
                    if (const uint32_t step = Load32(connection + kLastStep); step != 0)
                    {
                        SetSpeed(i, Load32(connection + kSpeed) - step);
                        Store32(connection + kLastStep, 0);
                    }
                    Store32(connection + kWantedSpeed, uint32_t(std::max(Number(connection + kWantedSpeed), Number(connection + kSpeed))));
                    Store32(connection + kSpeedBefore, kNone);
                    Store32(connection + kDelayAllowed, kNone);
                }
                Store32(connection + kDelayOfAll, kNone);
            }
            Begin(kRests);
            SetWork(kRaisedAt, Now());
        }
        // Too much, or the experiment has to stop: all speeds as they were
        void GoBack(uint32_t bad, bool isBad, bool isCommon)
        {
            uint32_t changed = 0;
            for (uint32_t i = 0; i < kCount; i++)
            {
                const uint32_t connection = Connection(i), bit = 1u << i;
                if (!IsUsed(connection))
                    continue;
                const auto NoteSetback = [&] {
                    Store32(connection + kSuccesses, 0);
                    Add(connection + kSetbacks, 1);
                };
                if (const uint32_t speed = Load32(connection + kSpeedBefore); speed != kNone)
                {
                    if (Load8(connections + kMustStop) == 0 && (Is(kBlamesAll) || (bad & bit) != 0))
                        NoteSetback();
                    Store32(connection + kLastStep, 0);
                    SetSpeed(i, speed);
                    Store32(connection + kSpeedBefore, kNone);
                }
                else
                {
                    if (!isCommon && (Get(kChecksOthers) == 0 || !IsKnown(connection + kDelayOfAll) ||
                        Number(connection + kDelay) <= Number(connection + kDelayOfAll)))
                        continue;
                    NoteSetback();
                }
                changed |= bit;
            }
            if (isBad)
            {
                // Now it is known how much this console can send
                if (isCommon && hasClient)
                    NoteEstimate();
                Begin(kDrains);
            }
            else
                Begin(kRests);
            if (changed != 0)
                BeginPauses(changed);
        }
        void NoteEstimate()
        {
            if (Work(kEstimate) == kNone)
                SetWork(kEstimate, Work(kTotal));
            const uint32_t before = Work(kEstimate);
            SetWork(kEstimate, uint32_t(ShiftDown(int32_t(sent - before), Get(kEstimateShift))) + before);
        }
        // What has failed several times is not tried again for a while, each time longer
        void BeginPauses(uint32_t which)
        {
            for (uint32_t i = 0; i < kCount; i++)
            {
                const uint32_t connection = Connection(i);
                if ((which & 1u << i) == 0 || !IsUsed(connection) || Number(connection + kSetbacks) < setbacksForPause)
                    continue;
                const int32_t difference = Distance(Number(connection + kSpeed), Number(connection + kWantedSpeed));
                Store32(connection + kPause, difference > smallChange ? 1 : uint32_t(std::min(int32_t(Load32(connection + kPause) + 2), mostPause)));
                Store32(connection + kPauseSince, Now());
                const uint32_t speed = Load32(connection + kSpeed);
                Store32(connection + kSetbacks, 1);
                Store32(connection + kWantedSpeed, speed);
                Store32(connection + kPauseTime, pauseLength * Load32(connection + kPause));
                Store32(connection + kMostSpeed, speed);
                SetSpeed(i, speed);
            }
        }

        // ---- steps 3 to 5: when it was too much ----

        // For a moment, much less than before, so that nothing waits any more on the way
        void DoDrain()
        {
            bool isDone = false;
            if (const uint32_t since = Work(kStepSince); since == kNone)
                SetWork(kStepSince, Now());
            else
                isDone = int32_t(Now() - since) >= int32_t(growth.drainTime);
            for (uint32_t i = 0; i < kCount; i++)
            {
                const uint32_t connection = Connection(i);
                if (!IsUsed(connection))
                    continue;
                const uint32_t before = Load32(connection + kSpeedBefore);
                if (isDone)
                {
                    Store32(connection + kReceivedAt, Now());  // so that nobody thinks the connection is broken
                    if (before != kNone)
                    {
                        SetSpeed(i, before);
                        Store32(connection + kSpeedBefore, kNone);
                    }
                    Store32(connection + kDelayAllowed, kNone);
                    Store32(connection + kDelayOfAll, kNone);
                }
                else if (Matters(connection) && before == kNone)
                {
                    const uint32_t speed = Load32(connection + kSpeed);
                    const int32_t part = ppc::Fctiwz(Single(std::fma(Single(double(int32_t(speed))), growth.drainShare, Real(kHalf))));
                    const int32_t less = std::min(std::max(part, GetNumber(kLeastSpeed)), Number(connection + kMostSpeed));
                    Store32(connection + kSpeedBefore, speed);
                    if (less < int32_t(speed))
                        Store32(connection + kArrivedRate, kNone);
                    SetSpeed(i, uint32_t(less));
                }
            }
            if (isDone)
                Begin(kSettles);
        }
        // The speeds are as before. Gives false if it is still too much
        bool DoSettle()
        {
            if (tooMuch != 0)
            {
                Begin(kLowers);
                return false;
            }
            if (Load8(connections + kMustStop) == 0)
            {
                const uint32_t since = Work(kStepSince);
                if (since == kNone)
                {
                    SetWork(kStepSince, Now());
                    return true;
                }
                const bool isEarly = int32_t(Now() - since) < int32_t(growth.settleTime) / 2, isCalm = Load8(connections + kIsCalm) != 0;
                if (isEarly)
                    SetWork(kWaitsFor, all);
                if (isEarly && isCalm)
                    return true;
                // The time counts from when the delays have come back to what they were
                if (!isCalm || Work(kWaitsFor) != 0)
                {
                    const uint32_t begin = Work(kStepSince);
                    SetWork(kAnswerTime, Now() - begin);
                    return true;
                }
                const uint32_t begin = Work(kStepSince);
                if (Now() - begin < Work(kAnswerTime) + growth.settleTime)
                    return true;
            }
            for (uint32_t i = 0; i < kCount; i++)
                if (IsUsed(Connection(i)))
                    Store32(Connection(i) + kProblems, 0);
            Begin(kRests);
            SetWork(kRaisedAt, Now());
            return true;
        }
        // Lowers the speed of the connections with trouble, and a little that of the others
        void DoLower()
        {
            if (hasClient && tooMuch == all)
                NoteEstimate();
            for (uint32_t which = tooMuch; which != 0;)
            {
                bool isChanged = false;
                for (uint32_t i = 0; i < kCount; i++)
                    if (IsUsed(Connection(i)) && Matters(Connection(i)))
                        isChanged |= LowerOne(i, (which & 1u << i) != 0);
                // If nothing could be lowered there, all others must help
                if (isChanged || which == kAll || !Is(kLowersAll))
                    break;
                which = kAll;
            }
            Store8(connections + kMustShare, 1);
            Begin(kDrains);
        }
        bool LowerOne(uint32_t i, bool hasTrouble)
        {
            const uint32_t connection = Connection(i);
            const int32_t rate = GetRate(connection + kArrived);
            const uint32_t speed = Load32(connection + kSpeed);
            int32_t lower;
            if (hasTrouble)
            {
                lower = std::min(Percent(Get(kLowered), speed), std::min(rate, int32_t(speed - growth.leastDrop)));
                lower = std::min(std::max(lower, GetNumber(kLeastSpeed)), Number(connection + kMostSpeed));
                if (Is(kForgetsLimit))
                    Store8(connection + kHasLowerLimit, 0);
                Add(connection + kProblems, 1);
                Store32(connection + kSuccesses, 0);
                Store32(connection + kSetbacks, AnswerIs(Is(kLowersCount)));
            }
            else
                lower = std::min(std::max(Percent(Get(kLoweredOther), speed), GetNumber(kLeastSpeed)), Number(connection + kMostSpeed));
            // The limit for losses belongs to a higher speed
            if (IsKnown(connection + kGoodSpeed) && (lower <= Number(connection + kGoodSpeed) || lower <= GetNumber(kLeastSpeed)))
                Store32(connection + kGoodSpeed, kNone);
            Store8(connections + kHasChanged, 1);
            const uint32_t now = Load32(connection + kSpeed);
            Store32(connection + kArrivedRate, kNone);
            if (uint32_t(lower) == now)
            {
                if (hasTrouble)
                    Store8(connection + kHasLowerLimit, 0);
                return false;
            }
            if (Is(kCountsAgain))
                Call(ctx, base, traffic_count_update, connection + kSent);
            SetSpeed(i, uint32_t(lower));
            return true;
        }

        void GoOn()
        {
            const uint32_t next = Work(kStep) == kRests ? ChoosePlan() : Work(kPlan);
            BeginPlan(next);
            switch (Work(kStep))
            {
            case kRaises: DoRaise(); break;
            case kWatches: DoWatch(); break;
            case kDrains: DoDrain(); break;
            case kSettles:
                if (!DoSettle())
                    DoLower();
                break;
            case kLowers: DoLower(); break;
            }
        }
    };
}

// Adjusts how fast this console sends to each of the others, in each round of the network code. First it judges each connection by what
// was measured, then it goes one step on in the work that is described in the file.
//   In:  r3 connections: all connections {.., +16 the settings, .., +56 the connections, 4,328 bytes each, .., +0x21E00 how the work
//          stands}
//   Out: r3 = a leftover, which nobody uses
H3_REPLACE_INT(82123978, connections_adjust_speeds, {
    ppc::FlushModeOff flushModeOff(ctx);
    GuestFrame frame(ctx, base, 448 - 80);
    SpeedKeeper keeper{ctx, base, ctx.r3.u32};
    keeper.LookAtAll(frame.Address(56));
    keeper.WaitForOthers();
    keeper.TakeTurns();
    keeper.GoOn();
    return ctx.r3.u32;
})
