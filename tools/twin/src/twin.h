// What the parts of the twin test share. main.cpp explains how the test works; each part below belongs to the file that is named there.
#pragma once

#include "original_notes.h"
#include "replace.h"

#include <cstdint>
#include <cstring>
#include <set>
#include <string>
#include <unordered_map>
#include <vector>

namespace twin
{
    // ------------------------------------------------------------------------------------------------ main.cpp: the options
    struct Options
    {
        int inputs = 100;       // -n: random inputs for each function
        double seconds = 2;     // -t: how long to look for inputs that go new ways
        bool isVerbose = false;  // -v: shows both runs of one input
        bool showsLoads = false;  // --loads: with -v, every number that the original loads
        bool isTame = false;    // --tame: only inputs as the game could have them
        uint32_t limits = 1;    // --long: how many times as much a function may do
        bool writesAnywhere = false;  // --wide: called functions may write anywhere behind an address that they get
        bool fillsWrongly = false;    // --fill: filling memory fills in another number than the wanted one
    };
    extern Options g_options;

    // ------------------------------------------------------------------------------------------------ facts.cpp: what facts.py has found out
    // A place behind an address that a function gets as an argument
    struct Place
    {
        uint8_t argument;  // which one: 3 for r3
        uint8_t size;
        bool isFraction;
        bool isAlways;  // it is written whatever happens
        int16_t offset;
    };
    // One branch: a branch has two ways (it jumps, it doesn't), a switch has one for each case
    struct Branch
    {
        uint32_t address, firstWay, ways;
        bool isSwitch;
    };
    enum class Answer
    {
        kUsed,
        kUnused,   // no caller looks at r3
        kUnclear,  // it is only called through tables, so nobody can say
    };
    struct Facts
    {
        // Sets of registers: bit 3 is r3, or f3
        uint16_t arguments = 0;        // the function looks at these
        uint16_t fractions = 0;        // .. and at these fractions
        uint16_t wholeArguments = 0;   // all 8 bytes of these count, not only the lower 4
        bool changesR3 = true, changesF1 = true;
        bool hasWholeAnswer = false;   // all 8 bytes of r3 count
        bool answersWithFraction = false;
        bool isQuiet = false;     // it changes nothing but its own stack and what its arguments point to
        bool isHarmless = false;  // a function of the console's system that doesn't wait for anything
        Answer answer = Answer::kUsed;
        uint32_t roomForRegisters = 0;  // bytes at the top of its part of the stack, for its caller's registers
        std::vector<Place> reads, writes;
        std::vector<uint32_t> tablePlaces;  // the places of the thread's list of tables that it may write to
        std::vector<Branch> branches;
        std::vector<uint32_t> numbers, hiddenNumbers;  // numbers that it works with, and those that it compares with in a hidden way
        std::vector<uint32_t> callsOfNative;           // the functions that its native calls
    };
    const Facts* FindFacts(uint32_t address);  // nullptr: nothing is known
    bool IsVariable(uint32_t address);         // a word of the program's data that some function stores to
    uint16_t RegistersBeforeCall(uint32_t back);  // for a call through a pointer (back: the address behind it): what was set just before
    uint32_t CountWays();
    PPCFunc* FindOriginal(uint32_t address);
    std::vector<Native>& Natives();
    void ReadFacts();

    // ------------------------------------------------------------------------------------------------ inputs.cpp: random numbers, and inputs
    // The next number only depends on the seed, so the same input always gives the same numbers
    uint64_t Mix(uint64_t x);
    struct Random
    {
        uint64_t state;
        uint64_t operator()() { return Mix(state++ * 0xD1342543DE82EF95ull); }
    };
    // Numbers as the game could have them
    uint32_t RandomFraction(Random& random);              // the bits of a float
    uint32_t RandomSmall(Random& random, int bits);
    uint32_t RandomPointer(Random& random);
    uint32_t RandomWord(Random& random);                  // any of these
    uint32_t BitsOf(float value);
    float FloatOf(uint32_t bits);
    double DoubleOf(uint64_t bits);

    // An input is a seed, from which all registers, all memory and all answers are made, and a list of numbers that have been put
    // in by hand. Which number it is:
    enum PutKind : char
    {
        kMemory = 'm',          // in memory; where: the address
        kAnswer = 'a',          // the answer of a called function in r3; where: which call
        kFractionAnswer = 'x',  // the same in f1
        kRegister = 'r',        // an argument; where: 0 for r3
        kUpperHalf = 'h',       // the upper half of it
        kFraction = 'f',        // an argument that is a fraction; where: 0 for f1
        kWritten = 's',         // what a called function writes to a place on the stack; where: see CodeOf
        kWrittenInside = 'i',   // the same, but the address of the place stands in a small structure that the function gets
        kWrittenNinth = 'j',    // the same for the ninth argument and later ones; where: call << 16 | offset << 8 | where the argument is
        kChanged = 'c',         // a number in memory that a called function changes; where: the address, call: which call
        kStyle = 'p',           // nearly all memory holds 0 (0), -1 (1) or 1 (2)
    };
    struct Put
    {
        char kind;
        uint8_t size;
        uint32_t where;
        uint64_t value;
        uint32_t call = 0;
    };
    struct Input
    {
        uint64_t seed = 0;
        bool changes = false;  // called functions now and then change numbers that were read before
        std::vector<Put> puts;
    };
    constexpr uint64_t kEven = 1ull << 44;  // this bit of a seed: all pointers are multiples of 16, as whole vectors need them
    extern const Input* g_input;            // the input of the run that is going on, or of the last one
    // A place that a called function writes: which call, through which argument (3 for r3), and how far behind it, in one number
    uint32_t CodeOf(size_t call, int argument, int offset);
    int ArgumentOf(uint32_t code);
    int OffsetOf(uint32_t code);
    const Put* FindPut(char kind, uint32_t where);
    void AddPut(Input& input, const Put& put);  // replaces one for the same place
    std::string TextOf(const Input& input);
    Input ReadInput(const char* text);
    std::string Hex(uint32_t value);

    // ------------------------------------------------------------------------------------------------ memory.cpp: the console's memory
    constexpr uint32_t kProgram = 0x82000000;      // the game's program ..
    constexpr uint32_t kProgramData = 0x82720000;  // .. and its variables and tables, behind the code and the fixed numbers
    constexpr uint32_t kStack = 0x70100000;        // r1 at the start: the tested function's part of the stack is below, its caller's above
    constexpr uint32_t kStackRoom = 0x40000;
    constexpr uint32_t kThread = 0x71000000;     // r13: the memory of the thread; the first word is the address of
    constexpr uint32_t kTableList = 0x71100000;  // the list with the addresses of the game's large tables (objects, players, ..)
    constexpr uint32_t kTableListSize = 0x400;
    constexpr uint32_t kThings = 0xA5000000;     // made-up pointers lead to somewhere behind this address

    struct Page
    {
        uint32_t number;       // its address / 4096
        uint8_t first[4096];   // what was in it at the start
        uint8_t after[4096];   // what the original has left in it
    };
    extern uint8_t* g_memory;  // all 4 GB of it; only pages that were touched can be read
    extern std::vector<Page*> g_pages;  // those, in the order in which they were touched
    extern uint32_t g_wildAddress;  // with --tame: the address that isn't one, at which the run has stopped
    extern uint32_t g_lowAddress;   // the first address near 0 at which the native has looked
    Page* FindPage(uint32_t address);
    void MakeMemory();
    bool HandleFault(uint8_t* address);  // somebody has touched a page for the first time. false: that isn't the console's memory
    void ForgetPages();
    void ResetPages();  // as they were at the start, with the numbers that this input puts in
    uint8_t* PageBytes(const Page* page);
    void FillPage(uint32_t page, uint8_t* out);

    // The console has the highest byte first
    uint32_t Load32(uint32_t address);
    uint64_t LoadBytes(const uint8_t* from, int size);
    void StoreBytes(uint32_t address, uint64_t value, int size);

    // What kind of address is it?
    bool IsMemory(uint32_t address);     // anything that a made-up pointer can lead to
    bool IsFixed(uint32_t address);      // the program itself and its fixed numbers
    bool IsTable(uint32_t address);      // a number in the program's data that nobody changes
    bool IsThread(uint32_t address);
    bool IsTableList(uint32_t address);
    bool IsOwnStack(uint32_t address);   // the tested function's own part of the stack
    bool IsKeptArgument(uint32_t address);  // where a function may keep its arguments: in its caller's part of the stack
    bool IsStack(uint32_t address);  // the own part, and the arguments in the caller's: nobody else changes these
    bool IsPlaceOfTable(uint32_t address, uint32_t target);  // numbers that don't change during a level, whatever is called

    // ------------------------------------------------------------------------------------------------ run.cpp: running one of the two
    // Why a run didn't come to its end
    enum StopReason
    {
        kTooLong = 1,
        kTooMuchMemory,
        kImpossibleCase,  // a switch got a number that can't come
        kTrap,            // the program found a mistake and stopped itself
        kOutsideMemory,
        kAborted,
        kTooManyCalls,
        kFellBack,        // the native wants the original to run instead
        kDifference,      // it does something else than the original
        kWildAddress,     // with --tame: a number was used as an address that isn't one
    };
    const char* WhyStopped();  // the last reason, in words
    extern int g_stopReason;
    extern bool g_isRunning;  // one of the two functions runs, so there is something to stop
    [[noreturn]] void Stop(StopReason reason);
    // While one of these exists, the timer may not end the run: a jump out of the test's own lists would leave them broken
    struct Busy
    {
        Busy();
        ~Busy();
    };
    double Seconds();  // of the processor's time
    void WatchFor(unsigned seconds);  // ends the program if one function takes longer than that
    void InstallHandlers();

    extern uint32_t g_testedAddress;
    extern const Facts* g_tested;      // the function that is tested
    extern bool g_isNative;            // the native runs now, not the original
    extern bool g_searches;            // only the original runs, to find new ways
    extern PPCContext g_start, g_registers;  // the registers at the start of a run, and those in use
    uint32_t StartRegister(int index);  // 0 for r3
    void Begin(const Input& input);
    bool Run(void (*body)(PPCContext&, uint8_t*), int microseconds);  // false: it didn't come to its end
    bool RunOriginal(PPCFunc* original);

    // ------------------------------------------------------------------------------------------------ ways.cpp: which ways the original goes
    // A way that wasn't gone, although its branch was reached: what had been loaded, called and compared by then
    struct Goal
    {
        uint32_t way;
        uint32_t loads;
        size_t calls, written;
        TwinCompare compare;
    };
    extern std::vector<Goal> g_goals;
    extern std::vector<uint32_t> g_path;  // with -v: the ways that it went, one after the other
    extern uint32_t g_mostSteps;          // branches in one run
    void BeginWays();
    bool IsGone(uint32_t way);      // in the last run
    bool IsKnownWay(uint32_t way);  // in any run of this function
    void RememberWay(uint32_t way);
    bool FindNewWays();             // did the last run go ways that no other one has gone? Remembers them
    void ForgetWays();

    // ------------------------------------------------------------------------------------------------ calls.cpp: what is called
    // Some bytes of memory, and which of them count (those on the own stack only if somebody has written them)
    struct Content
    {
        uint64_t value, mask;
    };
    Content ContentOf(uint32_t address, int size);
    // One call of the original
    struct Call
    {
        uint32_t target;
        uint32_t back;    // the address behind the call
        bool isIndirect;  // through a pointer
        uint16_t ready;   // then: the argument registers that were set just before
        uint32_t r[8], upper[8];  // r3 to r10, and their upper halves
        double f[8];              // f1 to f8
        uint32_t loads;           // how many numbers the original had loaded by then
        std::vector<Content> firstWords;  // 6 words behind each argument that is a place on the own stack
        std::vector<Content> content;     // what stands in the places that the called function reads
        bool hasChange;                   // the stand-in has changed a number somewhere else
        uint32_t changedAddress, changedValue;
        bool hasAnswer, hasFraction;
        uint32_t answer;
        float fraction;
    };
    extern std::vector<Call> g_calls;
    extern size_t g_callsOfNative;  // how many of them the native has made, too
    extern bool g_wasChanged;       // the native has seen a number change during a call
    // A place that a stand-in has written, and one to which memory was copied
    struct Written
    {
        uint32_t address;
        uint8_t size;
        uint32_t code;
    };
    struct Copy
    {
        uint32_t to, from, size, loads;
    };
    extern std::vector<Written> g_written;
    extern std::vector<Copy> g_copies;
    extern uint32_t g_lastStackPointer;  // r1 at the last call
    void BeginCalls();
    bool CanChangeMemory(uint32_t target, bool isIndirect);  // numbers that its caller has read
    // Differences are noted with one letter (README.md explains them)
    extern char g_kind;  // 0: none
    extern std::string g_difference;
    bool IsNaN(uint32_t bits);
    bool SameWord(uint32_t a, uint32_t b);
    bool SameFraction(double a, double b);

    // ------------------------------------------------------------------------------------------------ search.cpp: inputs that go new ways
    // Adds inputs that go new ways to the list, which must have at least one
    void Search(PPCFunc* original, std::vector<Input>& kept, double seconds);
    // For --tame: puts addresses where the original uses a number as an address that isn't one, until it comes to its end. false: it doesn't
    bool MakeTame(PPCFunc* original, Input& input);
    // The original goes round and round with this input: finds a number that ends its loop. false: there is none
    bool MakeItEnd(PPCFunc* original, Input& input);
    // The same input with a few numbers changed at random, several times
    std::vector<Input> MakeVariants(PPCFunc* original, const Input& input, int count, Random& random);
    // The same input, but numbers that the original reads after a call are changed by this call. tried: pairs of a load and a call that
    // were there before; new ones are added
    std::vector<Input> MakeChangesDuringCalls(PPCFunc* original, const Input& input, std::set<uint64_t>& tried);
    constexpr uint32_t kAnyWay = ~0u;

    // ------------------------------------------------------------------------------------------------ compare.cpp
    enum class Result
    {
        kStopped,   // the original didn't come to its end: nothing to compare
        kFellBack,  // the native gave no value
        kSame,
        kDiffers,
    };
    // One native and its original
    struct Pair
    {
        const Native* native;
        PPCFunc* original;
        uint32_t stackRoom;  // how much the original takes for itself
    };
    Result Compare(const Pair& pair, const Input& input);
    bool IsReal(char kind);  // not one of those that say little (~, T)

    // ------------------------------------------------------------------------------------------------ test_native.cpp
    // How many natives there were with each outcome, and the ways of all of them
    struct Totals
    {
        size_t same, differ, nothing, waysGone, ways;
    };
    // Tests one native and prints what came of it. oneInput: only this one (the text of an input), nullptr: made-up ones
    void TestNative(const Native& native, const char* oneInput, Totals& totals);
}
