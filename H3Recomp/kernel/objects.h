// Kernel object types (events, semaphores, mutants, timers, threads, I/O
// completion ports, files), the handle table, and the wait primitive the
// KeWaitFor*/NtWaitFor* exports use.

#pragma once

#include <chrono>
#include <cstdint>
#include <deque>
#include <functional>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <vector>

namespace h3::kernel
{
    struct GuestThread;

    // Dispatcher object types, numbered as in DISPATCHER_HEADER.type.
    enum class ObjectType : uint8_t
    {
        NotificationEvent = 0,
        SynchronizationEvent = 1,
        Mutant = 2,
        Semaphore = 5,
        Thread = 6,
        NotificationTimer = 8,
        SynchronizationTimer = 9,
        IoCompletion = 0x80,  // not a dispatcher type on the 360; host-only
        File = 0x81,          // host-only
        Enumerator = 0x82,    // host-only (XamEnumerate)
    };

    // A kernel object. All dispatcher state is guarded by DispatcherLock().
    // Objects may have a DISPATCHER_HEADER in guest memory (guestHeader):
    // either the guest's own KEVENT/KSEMAPHORE used through Ke* calls, or one
    // the runtime allocated so ObReferenceObjectByHandle can return it. Its
    // signal state is kept in sync for guest code that reads it directly.
    struct KernelObject
    {
        // Each subclass passes its type (the guest sees it in DISPATCHER_HEADER).
        explicit KernelObject(ObjectType type) : type(type) {}
        virtual ~KernelObject() = default;

        // Can a wait by this thread (KTHREAD address) be satisfied now?
        virtual bool IsSignaled(uint32_t thread) const = 0;
        // Applies the side effect of a satisfied wait (auto-reset, count--...).
        virtual void Satisfy(uint32_t thread) {}
        // The value the guest sees in the object's DISPATCHER_HEADER
        // SignalState field (1/0 for events, the count for semaphores...).
        virtual int32_t SignalState() const = 0;

        // Writes SignalState() into the guest DISPATCHER_HEADER, for objects
        // that have one (guest code sometimes reads it directly).
        void SyncHeader() const;

        ObjectType type;
        uint32_t guestHeader = 0;
        std::string name;
    };

    // KEVENT. A notification (manual-reset) event stays signaled until it's
    // cleared, so it releases every waiter; a synchronization (auto-reset)
    // event releases one waiter and clears itself.
    struct Event : KernelObject
    {
        // manualReset picks the kind (above); signaled is the initial state.
        Event(bool manualReset, bool signaled)
            : KernelObject(manualReset ? ObjectType::NotificationEvent : ObjectType::SynchronizationEvent), signaled(signaled) {}

        // A wait succeeds while the event is set.
        bool IsSignaled(uint32_t) const override { return signaled; }
        // An auto-reset event clears itself for the waiter it released.
        void Satisfy(uint32_t) override
        {
            if (type == ObjectType::SynchronizationEvent)
                signaled = false;
        }
        // 1 when set, 0 when clear.
        int32_t SignalState() const override { return signaled; }

        bool signaled;
    };

    // KSEMAPHORE: a counter. Each satisfied wait takes one; releasing adds
    // some back, up to limit.
    struct Semaphore : KernelObject
    {
        // The initial count and the most it can hold.
        Semaphore(int32_t count, int32_t limit) : KernelObject(ObjectType::Semaphore), count(count), limit(limit) {}

        // A wait succeeds while the count is above zero.
        bool IsSignaled(uint32_t) const override { return count > 0; }
        // A satisfied wait takes one.
        void Satisfy(uint32_t) override { count--; }
        // The guest sees the current count.
        int32_t SignalState() const override { return count; }

        int32_t count;
        int32_t limit;
    };

    // KMUTANT (a mutex): owned by one thread at a time; the owner may take it
    // again (recursion counts how often) and must release it as often.
    struct Mutant : KernelObject
    {
        // Starts free.
        Mutant() : KernelObject(ObjectType::Mutant) {}

        // Free, or already owned by the waiting thread (recursive acquire).
        bool IsSignaled(uint32_t thread) const override { return owner == 0 || owner == thread; }
        // The waiter becomes (or stays) the owner.
        void Satisfy(uint32_t thread) override
        {
            owner = thread;
            recursion++;
        }
        // 1 when free; 0 or below while owned (as the console keeps it).
        int32_t SignalState() const override { return 1 - recursion; }

        uint32_t owner = 0;
        int32_t recursion = 0;
    };

    // An I/O completion port: finished asynchronous I/O queues a packet, and
    // threads waiting on the port (NtRemoveIoCompletion) take them in order.
    struct IoCompletion : KernelObject
    {
        // One completed operation: the file's completion key, the caller's APC
        // context, the NTSTATUS and the bytes transferred.
        struct Packet
        {
            uint32_t key;
            uint32_t apcContext;
            uint32_t status;
            uint32_t information;
        };

        // Starts with no packets.
        IoCompletion() : KernelObject(ObjectType::IoCompletion) {}

        // A wait succeeds while a packet is queued.
        bool IsSignaled(uint32_t) const override { return !packets.empty(); }
        // The number of queued packets.
        int32_t SignalState() const override { return int32_t(packets.size()); }

        std::deque<Packet> packets;
    };

    // A guest thread as a kernel object: waiting on it waits for it to exit.
    // Also holds its queued user APCs and scheduling details.
    struct Thread : KernelObject
    {
        // Filled in by thread creation (kernel/thread.cpp).
        Thread() : KernelObject(ObjectType::Thread) {}

        // A wait on a thread succeeds once it has exited.
        bool IsSignaled(uint32_t) const override { return exited; }
        // 1 once exited.
        int32_t SignalState() const override { return exited; }

        // User APCs: routine(arg1, arg2, arg3), run on this thread during an
        // alertable wait. Guarded by DispatcherLock().
        struct UserApc
        {
            uint32_t routine;
            uint32_t arg1;
            uint32_t arg2;
            uint32_t arg3;
        };

        GuestThread* guest = nullptr;
        std::deque<UserApc> userApcs;
        uint32_t threadId = 0;
        uint32_t suspendCount = 0;
        int32_t priority = 0;
        uint32_t affinity = 0xFF;
        bool exited = false;
        uint32_t exitCode = 0;
    };

    // Sets or clears an event and wakes waiters. Returns the previous state.
    uint32_t SetEvent(Event& event, bool signaled);

    // Queues a packet on a completion port and wakes waiters.
    void PostCompletion(IoCompletion& port, const IoCompletion::Packet& packet);

    // The lock protecting all kernel object state and waits (like the
    // console's dispatcher lock).
    std::unique_lock<std::mutex> DispatcherLock();
    // Wakes waiters after a state change. Call with the lock held.
    void NotifyDispatcher();
    // Blocks until ready() holds, re-checking after every NotifyDispatcher.
    void WaitDispatcher(std::unique_lock<std::mutex>& lock, const std::function<bool()>& ready);

    // Waits for any (waitAll = false) or all of the objects. Returns the
    // NTSTATUS: STATUS_WAIT_0 + index, STATUS_TIMEOUT, or STATUS_USER_APC
    // when alertableThread has user APCs queued (the caller delivers them).
    // No deadline waits forever.
    using Deadline = std::optional<std::chrono::steady_clock::time_point>;
    uint32_t WaitForObjects(const std::vector<std::shared_ptr<KernelObject>>& objects, bool waitAll,
        Deadline deadline, uint32_t thread, const Thread* alertableThread = nullptr);

    // What each guest thread is blocked on, for diagnosing hangs: set before
    // a blocking wait, cleared after; DumpThreadWaits prints them all.
    void SetThreadWait(uint32_t thread, const char* what, uint32_t object, uint32_t detail, uint32_t lr, uint32_t caller = 0);
    void ClearThreadWait(uint32_t thread);
    // Whether the thread is blocked in a wait now; if so, the wait's return
    // address and object (H3_AUDIO_LOCKSTEP: is the audio thread idle).
    bool ThreadWaitSite(uint32_t thread, uint32_t& lr, uint32_t& object);
    // The threads blocked in a wait that returns to lr now.
    std::vector<uint32_t> ThreadsWaitingAt(uint32_t lr);
    // Whether the thread is asleep in a kernel object wait that nothing has
    // satisfied yet (signaled objects it hasn't woken for count as busy).
    bool ThreadIdle(uint32_t thread);
    void DumpThreadWaits();
    // Guest thread names, as the game sets them (RtlRaiseException with
    // MSVC's set-thread-name code); empty if unnamed.
    void SetThreadName(uint32_t kthread, const std::string& name);
    std::string ThreadName(uint32_t kthread);
    // File reads per thread (NtReadFile notes them): the thread other than
    // exclude that has read most, once it has read at least minimumReads
    // times (0 before). The game names its threads from the main thread
    // with its own numbers (xboxkrnl_rtl.cpp), so its ASYNC_IO thread can't
    // be found by name; this finds it by what it does.
    void NoteFileRead(uint32_t kthread);
    uint32_t BusiestReaderThread(uint32_t exclude, uint64_t minimumReads);
    // H3_LOG_WAITS: prints and resets the time threads spent blocked, by
    // caller and object.
    void DumpWaitTotals();

    // Queues a user APC on a thread and wakes it if it's in an alertable wait.
    void QueueUserApc(Thread& thread, const Thread::UserApc& apc);

    // Converts a guest PLARGE_INTEGER timeout (100 ns units; negative is
    // relative, positive is absolute FILETIME, null is infinite).
    Deadline DeadlineFromGuest(uint32_t timeoutPtr);

    constexpr uint32_t kStatusUserApc = 0x000000C0;
    constexpr uint32_t kStatusTimeout = 0x00000102;
    constexpr uint32_t kStatusAbandonedWait0 = 0x00000080;

    // Handles. Pseudo handles: 0xFFFFFFFE is the current thread.
    constexpr uint32_t kCurrentThreadHandle = 0xFFFFFFFE;
    // A new handle to object / the object behind a handle (null if invalid) /
    // closes a handle (false if it wasn't open).
    uint32_t CreateHandle(std::shared_ptr<KernelObject> object);
    std::shared_ptr<KernelObject> LookupHandle(uint32_t handle);
    bool CloseHandle(uint32_t handle);

    // The object behind a handle as a T (an event, a thread...); null if the
    // handle is invalid or names another kind of object.
    template <typename T>
    std::shared_ptr<T> LookupHandleAs(uint32_t handle)
    {
        return std::dynamic_pointer_cast<T>(LookupHandle(handle));
    }

    // Named objects (OBJECT_ATTRIBUTES with a name).
    std::shared_ptr<KernelObject> FindNamedObject(const std::string& name);
    void RegisterNamedObject(const std::shared_ptr<KernelObject>& object);
    // Reads the name from a guest OBJECT_ATTRIBUTES pointer ("" if none).
    std::string ObjectAttributesName(uint32_t attributes);

    // Host object for a DISPATCHER_HEADER in guest memory, created from the
    // header's type and signal state on first use.
    std::shared_ptr<KernelObject> ObjectForGuest(uint32_t header);
    // Associates a host object with a guest header (threads, re-inits).
    void BindGuestObject(const std::shared_ptr<KernelObject>& object, uint32_t header);
    // Guest header for a host object, allocating one if needed.
    uint32_t GuestObjectFor(const std::shared_ptr<KernelObject>& object);

    // Threads.
    std::shared_ptr<Thread> CurrentThreadObject();
    void RegisterThreadObject(const std::shared_ptr<Thread>& thread);
}
