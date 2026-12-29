// The console's memory, all 4 GB of it.
//
// At first none of it can be read. When a function touches a page (4096 bytes) for the first time, the processor stops it, and HandleFault fills this
// page with made-up numbers and lets the function go on. So only what is needed gets made, and the test knows what was touched.
//
// The content of a page only depends on the seed. The original and its native find the same memory, even if they touch it in another order.
#include "twin.h"

#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <iterator>
#include <sys/mman.h>

namespace twin
{
    uint8_t* g_memory;
    std::vector<Page*> g_pages;
    uint32_t g_wildAddress, g_lowAddress;

    namespace
    {
        constexpr uint32_t kPageSize = 4096;
        constexpr uint64_t kAll = 1ull << 32;

        std::vector<uint8_t> g_program;     // the game's program with its data (private/image.bin)
        std::vector<Page*> g_unusedPages;   // to be used again: making them anew takes time
        Page* g_pageAt[1 << 20];            // the page for each page number, if it was touched

        // An input can say that nearly all memory holds 0 (0), -1 (1) or 1 (2), for functions that count such places. -1: it doesn't
        int StyleOfMemory()
        {
            const Put* put = FindPut(kStyle, 0);
            return put ? int(put->value) : -1;
        }

        // The original instructions and tables of the program, from its file
        bool ReadProgram(uint32_t address, uint32_t& word)
        {
            if (address < kProgram || address - kProgram >= g_program.size())
                return false;
            memcpy(&word, &g_program[address - kProgram], 4);
            return true;
        }

        void PutIntoPage(uint32_t page, uint8_t* out)
        {
            for (const Put& put : g_input->puts)
            {
                if (put.kind != kMemory)
                    continue;
                // The highest byte comes first. A number can lie across the border between two pages
                for (int i = 0; i < put.size; ++i)
                    if ((put.where + i) / kPageSize == page)
                        out[(put.where + i) % kPageSize] = uint8_t(put.value >> (8 * (put.size - 1 - i)));
            }
        }

        // Making 1024 random words is the slowest part of a run. The search runs the same seed again and again, so it keeps them
        std::unordered_map<uint32_t, uint8_t*> g_madePages;
        uint64_t g_madeFor;
        void MakePage(uint32_t page, uint8_t* out)
        {
            if (!g_searches)
            {
                FillPage(page, out);
                return;
            }
            const uint64_t wanted = g_input->seed + (uint64_t(StyleOfMemory() + 1) << 56);
            if (g_madeFor != wanted || g_madePages.size() > 3000)
            {
                for (auto& [number, content] : g_madePages)
                    delete[] content;
                g_madePages.clear();
                g_madeFor = wanted;
            }
            uint8_t*& content = g_madePages[page];
            if (!content)
            {
                content = new uint8_t[kPageSize];
                FillPage(page, content);
            }
            memcpy(out, content, kPageSize);
        }
    }

    void MakeMemory()
    {
        // The game's program, as the recompiler has seen it
        std::ifstream file("image.bin", std::ios::binary);
        g_program.assign(std::istreambuf_iterator<char>(file), {});
        if (g_program.empty())
        {
            fprintf(stderr, "private/image.bin isn't there: tools/recompile.sh makes it\n");
            exit(1);
        }
        // Room for all addresses, without any memory behind them yet. A little more, for whoever reads over the end
        void* room = mmap(nullptr, kAll + 0x10000, PROT_NONE, MAP_PRIVATE | MAP_ANONYMOUS | MAP_NORESERVE, -1, 0);
        g_memory = static_cast<uint8_t*>(room);
        h3::g_base = g_memory;
    }

    // What is in a page at the start
    void FillPage(uint32_t page, uint8_t* out)
    {
        Random random{ Mix(g_input->seed * 1000003 + page) };
        const int style = StyleOfMemory();
        const uint32_t address = page * kPageSize;
        uint32_t* words = reinterpret_cast<uint32_t*>(out);
        for (uint32_t i = 0; i < kPageSize / 4; ++i)
        {
            // The program and its tables are as in the game. Variables that begin with 0 get any number
            uint32_t word;
            if (ReadProgram(address + i * 4, word) && (address < kProgramData || word != 0))
            {
                words[i] = word;
                continue;
            }
            word = RandomWord(random);
            if (style >= 0 && Mix(word + i) % 8)
                word = style == 1 ? ~0u : uint32_t(style / 2);
            // On the stack no 0 and no -1: there the search must see whether somebody has written a number (WhoHasWritten in search.cpp)
            if ((word == 0 || word == ~0u) && IsOwnStack(address))
                word = RandomPointer(random) | 0x10000;
            words[i] = __builtin_bswap32(word);
        }
        // The thread's list of tables is always there, and mostly the tables as well
        if (address == kThread)
            words[0] = __builtin_bswap32(kTableList);
        if (address == kTableList)
            for (uint32_t i = 0; i < kTableListSize / 4; ++i)
                if (random() % 16)
                    words[i] = __builtin_bswap32(RandomPointer(random));
    }

    bool HandleFault(uint8_t* at)
    {
        if (at < g_memory || at >= g_memory + kAll)
            return false;
        const uint32_t address = uint32_t(at - g_memory), number = address / kPageSize;
        if (g_isRunning && g_options.isTame && !g_isNative && !IsMemory(number * kPageSize))
        {
            g_wildAddress = address;
            Stop(kWildAddress);
        }
        // Whoever runs through the whole memory won't come to an end. The native may look at more than the original; only what comes of it counts
        if (g_isRunning && g_pages.size() > (g_isNative ? 600 : 250) * g_options.limits)
            Stop(kTooMuchMemory);
        if (g_isNative && !g_lowAddress && (number < 16 || number >= 0xFFFF0))
            g_lowAddress = address;

        uint8_t* bytes = g_memory + uint64_t(number) * kPageSize;
        mprotect(bytes, kPageSize, PROT_READ | PROT_WRITE);
        if (g_unusedPages.empty())
            g_unusedPages.push_back(new Page);
        Page* page = g_unusedPages.back();
        g_unusedPages.pop_back();
        page->number = number;
        MakePage(number, page->first);
        // The search uses the same page with other numbers in it for the next run, so there "first" stays without them
        if (!g_searches)
            PutIntoPage(number, page->first);
        memcpy(bytes, page->first, kPageSize);
        if (g_searches)
            PutIntoPage(number, bytes);
        g_pages.push_back(page);
        g_pageAt[number] = page;
        return true;
    }

    void ForgetPages()
    {
        for (Page* page : g_pages)
        {
            mprotect(PageBytes(page), kPageSize, PROT_NONE);
            g_pageAt[page->number] = nullptr;
            g_unusedPages.push_back(page);
        }
        g_pages.clear();
    }

    void ResetPages()
    {
        for (const Page* page : g_pages)
        {
            memcpy(PageBytes(page), page->first, kPageSize);
            PutIntoPage(page->number, PageBytes(page));
        }
    }

    Page* FindPage(uint32_t address)
    {
        return g_pageAt[address / kPageSize];
    }

    uint8_t* PageBytes(const Page* page)
    {
        return g_memory + uint64_t(page->number) * kPageSize;
    }

    uint32_t Load32(uint32_t address)
    {
        return uint32_t(LoadBytes(g_memory + address, 4));
    }
    uint64_t LoadBytes(const uint8_t* from, int size)
    {
        uint64_t value = 0;
        for (int i = 0; i < size; ++i)
            value = value << 8 | from[i];
        return value;
    }
    void StoreBytes(uint32_t address, uint64_t value, int size)
    {
        for (int i = 0; i < size; ++i)
            g_memory[address + uint32_t(i)] = uint8_t(value >> (8 * (size - 1 - i)));
    }

    // ---- what kind of address is it?
    bool IsMemory(uint32_t address)
    {
        const auto IsIn = [&](uint32_t from, uint32_t size) { return address - from < size; };
        return IsIn(kThings, 0x1010000) || IsIn(kProgram, 0x1800000) || IsIn(kStack - kStackRoom, kStackRoom + 0x10000) || IsIn(kThread, 0x10000) ||
            IsIn(kTableList, 0x10000);
    }

    bool IsFixed(uint32_t address)
    {
        return address >= kProgram && address < kProgramData;
    }

    // Numbers that the program's data begins with are tables, or variables that begin with a number. Variables are known by the functions that write them
    bool IsTable(uint32_t address)
    {
        uint32_t word;
        return address >= kProgramData && !IsVariable(address) && ReadProgram(address & ~3u, word) && word != 0;
    }

    bool IsThread(uint32_t address)
    {
        return address - kThread < 0x100;
    }

    bool IsTableList(uint32_t address)
    {
        return address - kTableList < kTableListSize;
    }

    bool IsOwnStack(uint32_t address)
    {
        return address < kStack && address >= kStack - kStackRoom;
    }

    // r3 to r10 have their places from r1 + 16 on
    bool IsKeptArgument(uint32_t address)
    {
        return address >= kStack + 16 && address < kStack + 84;
    }

    // Behind the places for r3 to r10 come the ninth argument and later ones
    bool IsStack(uint32_t address)
    {
        return address >= kStack - kStackRoom && address < kStack + 160;
    }

    // Some addresses stay the same as long as a level runs. A called function that changes them would be a false alarm
    bool IsPlaceOfTable(uint32_t address, uint32_t target)
    {
        if (IsThread(address))
            return true;
        // The list of tables is only written while the game starts or loads a level, by functions that are known
        const uint32_t list = Load32(kThread);
        if (address - list < kTableListSize)
        {
            const Facts* facts = FindFacts(target);
            if (facts)
                for (uint32_t place : facts->tablePlaces)
                    if (address == list + place)
                        return false;
            return true;
        }
        // A table never moves while it exists: +68 of each is the address of its entries
        for (uint32_t place = 0; place < kTableListSize; place += 4)
        {
            const uint32_t entries = Load32(list + place) + 68;
            if (address == (entries & ~3u) || address == ((entries + 3) & ~3u))
                return true;
        }
        // The level's own data: where the scenario is, and where the table of all tags is
        return address == 0x827CFF08 || address == 0x827CFF0C;
    }
}
