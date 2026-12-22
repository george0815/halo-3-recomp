// In short: The game's memory. The console's addresses have 32 bits, so a PC can simply set aside 4
// GB, and an address is a place in there.
//
// Guest memory implementation: reserving the 4 GiB guest range, aliasing the
// three views of physical memory onto one block of host memory, and the
// page-granular heaps (GuestHeap) that the kernel's allocation exports use.
// Interface and address map: memory.h.

#include "memory.h"

#include <algorithm>
#include <cstring>

#ifdef _WIN32
#include <windows.h>
#else
#include <fcntl.h>
#include <sys/mman.h>
#include <unistd.h>
#endif

namespace h3
{
    uint8_t* g_base = nullptr;

    namespace
    {
        // Physical memory is visible through three views, as on the console:
        // 0xA0000000 (64 KiB pages), 0xC0000000 (16 MiB pages) and
        // 0xE0000000 (4 KiB pages). Titles and D3D use whichever view an
        // allocation's page size implies, and also build addresses in one
        // view from another, so all three must alias the same memory. The
        // 0xE0000000 view starts 0x1000 into physical memory (Xenia's
        // memory.cc maps it the same way).
        constexpr uint32_t kPhysicalViewC = 0xC0000000;
        constexpr uint32_t kPhysicalViewE = 0xE0000000;
        constexpr uint32_t kViewEOffset = 0x1000;

#ifdef _WIN32
        // Physical memory: a pagefile-backed section mapped at each view into
        // placeholders (Windows 10 1803+). VirtualAlloc2 and MapViewOfFile3
        // come from kernelbase.dll at run time, so no extra import library.
        HANDLE g_physicalSection = nullptr;
        using VirtualAlloc2Fn = PVOID(WINAPI*)(HANDLE, PVOID, SIZE_T, ULONG, ULONG, void*, ULONG);
        using MapViewOfFile3Fn = PVOID(WINAPI*)(HANDLE, HANDLE, PVOID, ULONG64, SIZE_T, ULONG, ULONG, void*, ULONG);
        VirtualAlloc2Fn g_virtualAlloc2 = nullptr;
        MapViewOfFile3Fn g_mapViewOfFile3 = nullptr;
        constexpr ULONG kMemReservePlaceholder = 0x00040000;  // MEM_RESERVE_PLACEHOLDER
        constexpr ULONG kMemReplacePlaceholder = 0x00004000;  // MEM_REPLACE_PLACEHOLDER
        constexpr ULONG kMemPreservePlaceholder = 0x00000002;  // MEM_PRESERVE_PLACEHOLDER

        // The guest range in placeholders, split at the view boundaries:
        // plain memory, the three physical views (physical offset), plain.
        struct Region
        {
            uint64_t start, end;
            int64_t physical;  // -1: plain memory
        };
        constexpr uint32_t kViewEEnd = kPhysicalViewE + (kPhysicalMemorySize - kViewEOffset);
        constexpr Region kRegions[] = {
            { 0, kPhysicalMemoryBase, -1 },
            { kPhysicalMemoryBase, kPhysicalViewC, 0 },
            { kPhysicalViewC, kPhysicalViewE, 0 },
            { kPhysicalViewE, kViewEEnd, kViewEOffset },
            { kViewEEnd, kGuestMemorySize, -1 },
        };
#else
        int g_physicalFd = -1;

        // Maps `size` bytes of the physical memory file, from `offset`, at guest
        // address `guest`.
        bool MapPhysicalView(uint32_t guest, uint64_t offset, uint64_t size)
        {
            void* view = mmap(g_base + guest, size, PROT_READ | PROT_WRITE, MAP_SHARED | MAP_FIXED, g_physicalFd, offset);
            return view != MAP_FAILED;
        }
#endif

        // Physical offset of a guest address in one of the views, or -1.
        int64_t PhysicalOffset(uint32_t address)
        {
            if (address >= kPhysicalViewE)
                return int64_t(address - kPhysicalViewE) + kViewEOffset;
            if (address >= kPhysicalMemoryBase)
                return (address - kPhysicalMemoryBase) & (kPhysicalMemorySize - 1);
            return -1;
        }
    }

    // Reserves 4 GiB of address space for the guest (Windows: placeholder
    // pages; elsewhere mmap), and maps the 512 MB of physical memory at
    // 0xA0000000, 0xC0000000 and 0xE0000000: the same memory three times,
    // as the console shows it.
    bool InitGuestMemory()
    {
        // Pages are committed lazily by the OS, so reserving the whole range
        // up front costs nothing until the guest touches it.
#ifdef _WIN32
        HMODULE kernelbase = GetModuleHandleW(L"kernelbase.dll");
        if (kernelbase)
        {
            g_virtualAlloc2 = reinterpret_cast<VirtualAlloc2Fn>(GetProcAddress(kernelbase, "VirtualAlloc2"));
            g_mapViewOfFile3 = reinterpret_cast<MapViewOfFile3Fn>(GetProcAddress(kernelbase, "MapViewOfFile3"));
        }
        if (!g_virtualAlloc2 || !g_mapViewOfFile3)
            return false;  // older than Windows 10 1803
        g_physicalSection = CreateFileMappingW(INVALID_HANDLE_VALUE, nullptr, PAGE_READWRITE, 0, kPhysicalMemorySize, nullptr);
        if (!g_physicalSection)
            return false;
        uint8_t* memory = static_cast<uint8_t*>(
            g_virtualAlloc2(nullptr, nullptr, kGuestMemorySize, MEM_RESERVE | kMemReservePlaceholder, PAGE_NOACCESS, nullptr, 0));
        if (!memory)
            return false;
        // Split the placeholder: releasing a piece of it with
        // MEM_PRESERVE_PLACEHOLDER leaves that piece a placeholder of its own.
        for (const Region& region : kRegions)
            if (region.end != kGuestMemorySize &&
                !VirtualFree(memory + region.start, region.end - region.start, MEM_RELEASE | kMemPreservePlaceholder))
                return false;
        // Pages are committed (charged) up front, but only become real
        // memory when touched, as on Linux.
        // Windows: each part of the memory gets its place. Some addresses show the same physical
        // memory a second time
        for (const Region& region : kRegions)
        {
            void* placed = region.physical < 0
                ? g_virtualAlloc2(nullptr, memory + region.start, region.end - region.start,
                      MEM_RESERVE | MEM_COMMIT | kMemReplacePlaceholder, PAGE_READWRITE, nullptr, 0)
                : g_mapViewOfFile3(g_physicalSection, GetCurrentProcess(), memory + region.start, uint64_t(region.physical),
                      region.end - region.start, kMemReplacePlaceholder, PAGE_READWRITE, nullptr, 0);
            if (placed != memory + region.start)
                return false;
        }
#else
        // Linux: one large piece. It only takes real memory where something is written
        void* memory = mmap(nullptr, kGuestMemorySize, PROT_READ | PROT_WRITE,
            MAP_PRIVATE | MAP_ANONYMOUS | MAP_NORESERVE, -1, 0);
        if (memory == MAP_FAILED)
            return false;
        g_base = static_cast<uint8_t*>(memory);

        // Physical memory is a sparse memfd mapped at each view.
        g_physicalFd = memfd_create("h3-physical", 0);
        if (g_physicalFd < 0 || ftruncate(g_physicalFd, kPhysicalMemorySize) != 0)
            return false;
        if (!MapPhysicalView(kPhysicalMemoryBase, 0, kPhysicalMemorySize) ||
            !MapPhysicalView(kPhysicalViewC, 0, kPhysicalMemorySize) ||
            !MapPhysicalView(kPhysicalViewE, kViewEOffset, kPhysicalMemorySize - kViewEOffset))
            return false;
#endif
        g_base = static_cast<uint8_t*>(memory);
        return g_base != nullptr;
    }

    // Call replay (debug/call_record.cpp): run in a forked child so its
    // stores stay there. Plain guest memory is private already (copy on
    // write after fork), but the physical views map the memfd shared, so a
    // child's stores to them (object data, 0xA0000000+) reached the parent
    // and every later replacement's replay on the same snapshot. Remaps the
    // views copy-on-write (MAP_PRIVATE): the child's stores stay its own.
    // Each view then gets its own copy of a page it writes, so a store through
    // one view no longer shows through another within the child (rare in a
    // single call; originals and replacements see the same).
    bool IsolatePhysicalMemory()
    {
#ifdef _WIN32
        return false;
#else
        auto remap = [](uint32_t guest, uint64_t offset, uint64_t size) {
            return mmap(g_base + guest, size, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_FIXED, g_physicalFd, offset) != MAP_FAILED;
        };
        return remap(kPhysicalMemoryBase, 0, kPhysicalMemorySize) && remap(kPhysicalViewC, 0, kPhysicalMemorySize) &&
               remap(kPhysicalViewE, kViewEOffset, kPhysicalMemorySize - kViewEOffset);
#endif
    }

    // Releases the host pages behind a range so they read back as zero (and
    // stop using host memory).
    static void ZeroPages(uint32_t address, uint32_t size)
    {
#ifdef _WIN32
        // Section views can't be decommitted: clear physical pages in place.
        // Guest pages are at least 4 KiB, so this lines up with host pages.
        if (PhysicalOffset(address) >= 0)
            memset(g_base + address, 0, size);
        else
        {
            VirtualFree(g_base + address, size, MEM_DECOMMIT);
            VirtualAlloc(g_base + address, size, MEM_COMMIT, PAGE_READWRITE);
        }
#else
        // Shared (physical) pages keep their contents after MADV_DONTNEED;
        // punching a hole in the memfd frees them and reads back zero.
        if (int64_t offset = PhysicalOffset(address); offset >= 0)
            fallocate(g_physicalFd, FALLOC_FL_PUNCH_HOLE | FALLOC_FL_KEEP_SIZE, offset, size);
        else
            // Private anonymous pages read back as zero after MADV_DONTNEED.
            madvise(g_base + address, size, MADV_DONTNEED);
#endif
    }


    // An empty heap over [base, end).
    GuestHeap::GuestHeap(uint32_t base, uint32_t end, uint32_t pageSize)
        : m_base(base), m_end(end), m_pageSize(pageSize)
    {
    }

    // address 0: anywhere in the heap; otherwise exactly there, if free.
    uint32_t GuestHeap::Alloc(uint32_t size, uint32_t alignment, uint32_t address)
    {
        if (address == 0)
            return AllocInRange(size, alignment, m_base, m_end);

        std::lock_guard lock(m_mutex);
        uint64_t start = address & ~uint64_t(m_pageSize - 1);
        uint64_t end = AlignUp64(uint64_t(address) + std::max<uint32_t>(size, 1), m_pageSize);
        if (start < m_base || end > m_end)
            return 0;

        // Reject overlap with the allocation before and any after.
        auto next = m_allocations.lower_bound(uint32_t(start));
        if (next != m_allocations.end() && next->first < end)
            return 0;
        if (next != m_allocations.begin())
        {
            auto prev = std::prev(next);
            if (uint64_t(prev->first) + prev->second > start)
                return 0;
        }

        m_allocations.emplace(uint32_t(start), uint32_t(end - start));
        return uint32_t(start);
    }

    // First fit: walks the allocations in address order for a gap big
    // enough (from the top when topDown).
    uint32_t GuestHeap::AllocInRange(uint32_t size, uint32_t alignment, uint32_t low, uint32_t high, bool topDown)
    {
        std::lock_guard lock(m_mutex);
        uint64_t alignTo = std::max(alignment, m_pageSize);
        uint64_t bytes = AlignUp64(std::max<uint32_t>(size, 1), m_pageSize);
        low = std::max(low, m_base);
        high = std::min(high, m_end);

        if (topDown)
        {
            // First fit from the top, walking the gaps downwards.
            if (bytes > high)
                return 0;
            // Begin at the very top; whenever something is in the way, go on below it
            uint64_t candidate = (uint64_t(high) - bytes) & ~(alignTo - 1);
            for (auto it = m_allocations.rbegin(); it != m_allocations.rend(); ++it)
            {
                const auto& [allocBase, allocSize] = *it;
                if (allocBase >= candidate + bytes)
                    continue;
                if (uint64_t(allocBase) + allocSize <= candidate)
                    break;
                if (allocBase < bytes)
                    return 0;
                candidate = (uint64_t(allocBase) - bytes) & ~(alignTo - 1);
            }
            // No gap is large enough
            if (candidate < low)
                return 0;
            m_allocations.emplace(uint32_t(candidate), uint32_t(bytes));
            return uint32_t(candidate);
        }

        // First fit over the gaps between allocations.
        uint64_t candidate = AlignUp64(low, alignTo);
        for (const auto& [allocBase, allocSize] : m_allocations)
        {
            if (uint64_t(allocBase) + allocSize <= candidate)
                continue;
            if (candidate + bytes <= allocBase)
                break;
            candidate = AlignUp64(uint64_t(allocBase) + allocSize, alignTo);
        }

        if (candidate + bytes > high)
            return 0;

        m_allocations.emplace(uint32_t(candidate), uint32_t(bytes));
        return uint32_t(candidate);
    }

    // Forgets the allocation and zeroes its pages (the next user expects
    // fresh, zeroed memory).
    bool GuestHeap::Free(uint32_t address)
    {
        uint32_t size;
        {
            std::lock_guard lock(m_mutex);
            auto it = m_allocations.find(address);
            if (it == m_allocations.end())
                return false;
            size = it->second;
            m_allocations.erase(it);
        }
        ZeroPages(address, size);
        return true;
    }

    // MEM_DECOMMIT: the pages read as zero again, but stay allocated.
    void GuestHeap::Decommit(uint32_t address, uint32_t size)
    {
        uint32_t start = address & ~(m_pageSize - 1);
        ZeroPages(start, uint32_t(AlignUp64(uint64_t(address) + size, m_pageSize) - start));
    }

    // Total size of live allocations (memory statistics).
    uint64_t GuestHeap::AllocatedBytes() const
    {
        std::lock_guard lock(m_mutex);
        uint64_t total = 0;
        for (const auto& [base, size] : m_allocations)
            total += size;
        return total;
    }

    // The allocation containing an address (NtQueryVirtualMemory).
    bool GuestHeap::Find(uint32_t address, uint32_t* allocBase, uint32_t* allocSize) const
    {
        std::lock_guard lock(m_mutex);
        auto it = m_allocations.upper_bound(address);
        if (it == m_allocations.begin())
            return false;
        --it;
        if (address >= uint64_t(it->first) + it->second)
            return false;
        *allocBase = it->first;
        *allocSize = it->second;
        return true;
    }

    // Heap ranges, following the 360's address map (memory.h).
    namespace
    {
        constexpr uint32_t kVirtual4KBase = 0x00010000;   // the first 64 KiB stay unmapped (null pointer guard)
        constexpr uint32_t kVirtual64KBase = 0x40000000;  // virtual memory with 64 KiB pages starts here
        constexpr uint32_t kSystemBase = 0x70000000;      // runtime-owned objects (stacks, KPCR, ...) up to the GPU registers
    }

    // Virtual memory (NtAllocateVirtualMemory): a 4 KiB-page heap and a
    // 64 KiB-page heap, as on the console.
    GuestHeap& VirtualHeap(uint32_t pageSize)
    {
        static GuestHeap heap4k(kVirtual4KBase, kVirtual64KBase, kPageSize4K);
        static GuestHeap heap64k(kVirtual64KBase, kSystemBase, kPageSize64K);
        return pageSize >= kPageSize64K ? heap64k : heap4k;
    }

    // Physical memory (MmAllocatePhysicalMemoryEx), handed out through the
    // 0xA0000000 view.
    GuestHeap& PhysicalHeap()
    {
        static GuestHeap heap(kPhysicalMemoryBase, kPhysicalMemoryBase + kPhysicalMemorySize, kPageSize4K);
        return heap;
    }

    // Guest memory the runtime itself allocates (thread stacks, KPCR,
    // KTHREAD, TLS, kernel object stand-ins the game can see).
    GuestHeap& SystemHeap()
    {
        static GuestHeap heap(kSystemBase, kGpuRegisterBase, kPageSize4K);
        return heap;
    }

    // Which heap an address belongs to (by range).
    GuestHeap* HeapForAddress(uint32_t address)
    {
        for (GuestHeap* heap : { &VirtualHeap(kPageSize4K), &VirtualHeap(kPageSize64K), &PhysicalHeap(), &SystemHeap() })
        {
            if (heap->Contains(address))
                return heap;
        }
        return nullptr;
    }

    // Guest memory the runtime itself needs (kernel objects, thread blocks).
    uint32_t SystemAlloc(uint32_t size)
    {
        // Fresh pages are already zero.
        return SystemHeap().Alloc(size);
    }
}
