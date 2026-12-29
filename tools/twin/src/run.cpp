// Runs the original or its native with made-up registers, and gets out of it again whatever happens.
//
// A function that gets nonsense may run in circles for ever, call itself without end, or use an address outside of the console's memory. Then
// Stop() jumps out of the middle of it, back into Run().
#include "twin.h"

#include <algorithm>
#include <cmath>
#include <csetjmp>
#include <csignal>
#include <cstdio>
#include <cstdlib>
#include <ctime>
#include <sys/time.h>
#include <unistd.h>
#include <xmmintrin.h>

TwinCompare g_compares[8];
TwinLoad g_loads[kTwinLoads];
uint32_t g_loadCount;
bool g_isCrooked;

namespace twin
{
    int g_stopReason;
    bool g_isRunning, g_isNative, g_searches;
    uint32_t g_testedAddress;
    const Facts* g_tested;
    PPCContext g_start, g_registers;

    namespace
    {
        sigjmp_buf g_wayOut;
        constexpr uint32_t kDefaultFloatMode = 0x1F80;  // of our processor: round to the nearest number, no interrupts

        // How many Busy there are, and how often the timer had to wait for them
        volatile int g_busy, g_waited;
        constexpr int kMostWaits = 500;

        void SetTimer(int microseconds)
        {
            itimerval timer{};
            timer.it_value.tv_sec = microseconds / 1000000;
            timer.it_value.tv_usec = microseconds % 1000000;
            setitimer(ITIMER_VIRTUAL, &timer, nullptr);
        }

        void OnFault(int, siginfo_t* info, void*)
        {
            if (!HandleFault(static_cast<uint8_t*>(info->si_addr)))
                Stop(kOutsideMemory);
        }

        void OnTimer(int, siginfo_t*, void* context)
        {
            if (!g_isRunning)
                return;  // the function has just ended
            // The program itself lies below this address (it is linked with -no-pie), the system's functions above it. A jump out of malloc would
            // break it for good, and so would one out of the test's own lists: then try again a little later
            constexpr uint64_t kEndOfProgram = 0x40000000;
            const uint64_t at = uint64_t(static_cast<ucontext_t*>(context)->uc_mcontext.gregs[REG_RIP]);
            if ((g_busy > 0 || at > kEndOfProgram) && g_waited < kMostWaits)
            {
                g_waited = g_waited + 1;
                SetTimer(200);
                return;
            }
            Stop(kTooLong);
        }

        void OnTrap(int signal)
        {
            Stop(signal == SIGABRT ? kAborted : kTrap);
        }

        // One function has taken far too long, although each run has its timer: something waits for ever, such as a lock that a run held when it was
        // stopped. Then this process ends, and main.cpp goes on with the next function in a new one
        void OnWatch(int)
        {
            char text[96];
            const int length = snprintf(text, sizeof text, "%08X stuck: it was stopped after a long time\n", g_testedAddress);
            static_cast<void>(!write(1, text, size_t(length)));
            _exit(1);
        }

        PPCRegister* WholeArgument(PPCContext& context, int index)
        {
            PPCRegister* const all[] = { &context.r3, &context.r4, &context.r5, &context.r6, &context.r7, &context.r8, &context.r9, &context.r10 };
            return all[index];
        }
        PPCRegister* FractionArgument(PPCContext& context, int index)
        {
            PPCRegister* const all[] = { &context.f1, &context.f2, &context.f3, &context.f4, &context.f5, &context.f6, &context.f7, &context.f8 };
            return all[index];
        }

        // The arguments that this input puts in by hand
        void PutIntoRegisters(const Input& input)
        {
            for (const Put& put : input.puts)
            {
                const int index = int(put.where & 7);
                if (put.kind == kRegister)
                    WholeArgument(g_start, index)->u32 = uint32_t(put.value);
                if (put.kind == kUpperHalf)
                    WholeArgument(g_start, index)->u64 = put.value << 32 | WholeArgument(g_start, index)->u32;
                if (put.kind == kFraction)
                    FractionArgument(g_start, index)->f64 = put.size == 8 ? DoubleOf(put.value) : FloatOf(uint32_t(put.value));
            }
        }

        // Most arguments have 4 bytes, and then anything may stand in the upper half: a number that shows where it comes from, if a native takes it
        // along by mistake. For those with 8 bytes it is a part of the value (r3 always, because it can be handed on as an answer)
        void FillUpperHalves(const Input& input)
        {
            Random random{ Mix(input.seed * 97 + 5) };
            for (int i = 0; i < 8; ++i)
            {
                const uint64_t first = random(), second = random();
                bool isPut = false;
                for (const Put& put : input.puts)
                    isPut |= put.kind == kUpperHalf && int(put.where & 7) == i;
                PPCRegister* argument = WholeArgument(g_start, i);
                if (isPut || argument->u64 >> 32 != 0)
                    continue;
                const bool counts = i == 0 || (g_tested->wholeArguments >> (i + 3) & 1);
                const uint32_t value = !counts ? 0xC0DE0000u | uint32_t(i + 3) << 8 | uint32_t(first & 255)
                    : first % 3                ? uint32_t(second)
                                               : uint32_t(second % 3);
                argument->u64 |= uint64_t(value) << 32;
            }
        }

        // The registers that a function must give back as they were (r14 to r31) go to the top of its part of the stack at its beginning. They hold what
        // is there already: so that memory doesn't change, and still counts as "never written" for the functions that are called
        void FillKeptRegisters()
        {
            uint8_t top[4096];
            FillPage((kStack - 1) / sizeof top, top);
            const auto WordBelowTop = [&](uint32_t bytes) { return LoadBytes(top + sizeof top - bytes, 8); };
            PPCRegister* const kept[] = { &g_start.r14, &g_start.r15, &g_start.r16, &g_start.r17, &g_start.r18, &g_start.r19, &g_start.r20,
                &g_start.r21, &g_start.r22, &g_start.r23, &g_start.r24, &g_start.r25, &g_start.r26, &g_start.r27, &g_start.r28, &g_start.r29,
                &g_start.r30, &g_start.r31 };
            for (uint32_t i = 0; i < std::size(kept); ++i)
                kept[i]->u64 = WordBelowTop(152 - i * 8);
            g_start.lr = WordBelowTop(8) >> 32;
        }
    }

    void Stop(StopReason reason)
    {
        g_stopReason = reason;
        if (!g_isRunning)
        {
            fflush(stdout);
            fprintf(stderr, "%08X: a bug of the test itself: it was stopped outside of a run (reason %d)\n", g_testedAddress, reason);
            _exit(1);
        }
        g_isRunning = false;
        siglongjmp(g_wayOut, 1);
    }

    const char* WhyStopped()
    {
        switch (g_stopReason)
        {
        case kTooLong:
            return "it took too long";
        case kTooMuchMemory:
            return "it went through too much memory";
        case kImpossibleCase:
            return "a switch got a number for which it has no case";
        case kTrap:
            return "it found a mistake and stopped itself";
        case kOutsideMemory:
            return "it used an address outside of the console's memory, or something of our program that isn't here";
        case kAborted:
            return "it gave up (abort)";
        case kTooManyCalls:
            return "it called too many functions";
        case kWildAddress:
            return "it used a number as an address that isn't one";
        }
        return "?";
    }

    Busy::Busy()
    {
        g_busy = g_busy + 1;
    }
    Busy::~Busy()
    {
        g_busy = g_busy - 1;
    }

    double Seconds()
    {
        timespec now;
        clock_gettime(CLOCK_PROCESS_CPUTIME_ID, &now);
        return double(now.tv_sec) + double(now.tv_nsec) * 1e-9;
    }

    void WatchFor(unsigned seconds)
    {
        itimerval timer{};
        timer.it_value.tv_sec = seconds;
        setitimer(ITIMER_PROF, &timer, nullptr);
    }

    void InstallHandlers()
    {
        // On a stack of their own: the function that is running may have used up the usual one
        static uint8_t room[256 * 1024];
        stack_t stack{};
        stack.ss_sp = room;
        stack.ss_size = sizeof room;
        sigaltstack(&stack, nullptr);

        struct sigaction action{};
        action.sa_flags = SA_SIGINFO | SA_ONSTACK;
        sigaddset(&action.sa_mask, SIGVTALRM);
        action.sa_sigaction = OnFault;
        sigaction(SIGSEGV, &action, nullptr);
        sigaction(SIGBUS, &action, nullptr);
        action.sa_sigaction = OnTimer;
        sigaction(SIGVTALRM, &action, nullptr);
        action.sa_flags = SA_ONSTACK;
        action.sa_handler = OnTrap;
        for (int signal : { SIGILL, SIGTRAP, SIGFPE, SIGABRT })
            sigaction(signal, &action, nullptr);
        signal(SIGPROF, OnWatch);
    }

    uint32_t StartRegister(int index)
    {
        return WholeArgument(g_start, index)->u32;
    }

    // Makes the registers for this input, and forgets what was noted in the last run
    void Begin(const Input& input)
    {
        // A copy: the caller's may be gone when somebody looks at this run later
        static Input current;
        current = input;
        g_input = &current;
        memset(static_cast<void*>(&g_start), 0, sizeof g_start);
        // Every second argument is an address, most of the others are small numbers
        Random random{ input.seed * 3 + 1 };
        for (int i = 0; i < 8; ++i)
            WholeArgument(g_start, i)->u64 = random() % 100 < (g_options.isTame ? 70 : 50) ? RandomPointer(random) : RandomWord(random);
        for (int i = 0; i < 8; ++i)
            FractionArgument(g_start, i)->f64 = FloatOf(RandomFraction(random));
        PutIntoRegisters(input);
        FillUpperHalves(input);
        g_start.r1.u64 = kStack;
        g_start.r13.u64 = kThread;
        g_start.fpscr.csr = kDefaultFloatMode;

        BeginCalls();
        BeginWays();
        g_loadCount = 0;
        memset(g_compares, 0, sizeof g_compares);
    }

    bool Run(void (*body)(PPCContext&, uint8_t*), int microseconds)
    {
        _mm_setcsr(kDefaultFloatMode);
        static bool isDone;  // static: a jump out of the function may lose what is only in a register
        isDone = false;
        if (sigsetjmp(g_wayOut, 1) == 0)
        {
            g_busy = 0;
            g_waited = 0;
            g_isRunning = true;
            SetTimer(microseconds * int(g_options.limits));
            body(g_registers, g_memory);
            isDone = true;
        }
        SetTimer(0);
        g_isRunning = false;
        _mm_setcsr(kDefaultFloatMode);
        return isDone;
    }

    bool RunOriginal(PPCFunc* original)
    {
        if (!g_searches)
            FillKeptRegisters();  // (the search has no use for them, and it is in a hurry)
        memcpy(static_cast<void*>(&g_registers), &g_start, sizeof g_registers);
        g_isNative = false;
        g_isCrooked = false;
        return Run(original, 8000);
    }
}

void twinStop(int why)
{
    twin::Stop(twin::StopReason(why));
}
