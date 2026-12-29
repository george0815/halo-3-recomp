// The twin test: does a native do exactly what the original function does?
//
// It doesn't need the running game. For each native it does this, some hundred times:
//   1. It makes an input: registers and memory full of made-up numbers. All of them come from one number, the seed, so each input can be made
//      again (inputs.cpp, memory.cpp).
//   2. It runs the original with it. Functions that the original calls don't run. A stand-in notes the call, and gives a made-up answer (calls.cpp).
//   3. It puts everything back, and runs the native with the same input. Each of its calls must be the one that the original made at this place, with the
//      same arguments. It gets the same answer.
//   4. In the end the whole memory and the result must be the same (compare.cpp).
//
// Random inputs only reach a part of most functions. So the test looks at which way each branch of the original went, and searches for inputs that go
// the other ways (ways.cpp, sources.cpp, search.cpp). test_native.cpp does all of this for one native.
//
// prepare.py makes what is needed for that: the originals with notes at each branch, comparison and load, and what is known about each function
// (facts.py). compare.sh builds and starts everything. README.md says how to use it, and what it can't see.
//
// This file reads the options and shares the natives out to several processes. A function that gets nonsense can do anything; if one of the
// processes is lost that way, the others go on, and a new one takes its place.
#include "twin.h"

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <map>
#include <sys/mman.h>
#include <sys/wait.h>
#include <unistd.h>

namespace twin
{
    Options g_options;

    namespace
    {
        struct CommandLine
        {
            std::vector<std::string> words;  // what to test
            const char* oneInput = nullptr;  // -v
            int processes = 1;               // -j
        };

        [[noreturn]] void ShowUsage()
        {
            fputs("twin [-n inputs] [-t seconds] [--tame] [--long] [--wide] [--fill] [-j processes] WORD ..\n"
                  "twin -v [--loads] ADDRESS SEED\n"
                  "WORD: the address or name of a native, the end of a source file's path (.cpp), a text file with such words (.txt), or all\n", stderr);
            exit(2);
        }

        CommandLine ReadCommandLine(int count, char** texts)
        {
            CommandLine line;
            for (int i = 1; i < count; ++i)
            {
                const std::string text = texts[i];
                const auto Next = [&] { return i + 1 < count ? texts[++i] : (ShowUsage(), nullptr); };
                if (text == "-n")
                    g_options.inputs = atoi(Next());
                else if (text == "-t")
                    g_options.seconds = atof(Next());
                else if (text == "-j")
                    line.processes = std::clamp(atoi(Next()), 1, 64);
                else if (text == "-v")
                    g_options.isVerbose = true;
                else if (text == "--loads")
                    g_options.showsLoads = true;
                else if (text == "--tame")
                    g_options.isTame = true;
                else if (text == "--long")
                    g_options.limits = 16;
                else if (text == "--wide")
                    g_options.writesAnywhere = true;
                else if (text == "--fill")
                    g_options.fillsWrongly = true;
                else if (text[0] == '-')
                    ShowUsage();
                else if (g_options.isVerbose && !line.words.empty())
                    line.oneInput = texts[i];
                else
                    line.words.push_back(text);
            }
            if (line.words.empty() || (g_options.isVerbose && !line.oneInput))
                ShowUsage();
            return line;
        }

        bool EndsWith(const std::string& text, const std::string& end)
        {
            return text.size() >= end.size() && text.compare(text.size() - end.size(), end.size(), end) == 0;
        }

        bool Fits(const Native& native, const std::string& word)
        {
            if (word == "all" || word == native.name)
                return true;
            if (EndsWith(word, ".cpp"))
                return EndsWith(native.file, word) || EndsWith(word, native.file);
            return word.size() == 8 && strtoul(word.c_str(), nullptr, 16) == native.address;
        }

        // A list may have more in each line: only the first word counts
        std::vector<std::string> ReadWords(const std::string& path)
        {
            std::ifstream file(path);
            if (!file)
                fprintf(stderr, "can't read %s\n", path.c_str());
            std::vector<std::string> words;
            for (std::string text; std::getline(file, text);)
                if (const std::string word = text.substr(0, text.find_first_of(" \t\r")); !word.empty() && word[0] != '#')
                    words.push_back(word);
            return words;
        }

        std::vector<const Native*> Choose(std::vector<std::string> words)
        {
            // Lists come first: what is in them goes behind the other words
            for (size_t i = 0; i < words.size(); ++i)
                if (EndsWith(words[i], ".txt"))
                {
                    const std::vector<std::string> more = ReadWords(words[i]);
                    words.insert(words.end(), more.begin(), more.end());
                }
            std::vector<bool> isUsed(words.size());
            std::vector<const Native*> chosen;
            for (const Native& native : Natives())
            {
                bool fits = false;
                for (size_t i = 0; i < words.size(); ++i)
                    if (Fits(native, words[i]))
                        fits = isUsed[i] = true;
                if (fits)
                    chosen.push_back(&native);
            }
            for (size_t i = 0; i < words.size(); ++i)
                if (!isUsed[i] && !EndsWith(words[i], ".txt"))
                    printf("%s NOT TESTED: there is no such native, or its file wasn't built\n", words[i].c_str());
            fflush(stdout);
            return chosen;
        }

        // One process tests some natives, one after the other. "next" and "totals" lie in memory that it shares with the parent, so the parent knows
        // how far it came, even if it is lost
        struct Shared
        {
            size_t next;
            Totals totals;
        };
        [[noreturn]] void TestSome(const std::vector<const Native*>& chosen, size_t end, const char* oneInput, Shared& shared)
        {
            const unsigned seconds = (30 + unsigned(g_options.seconds) * 3) * (g_options.limits > 1 ? 4 : 1);
            while (shared.next < end)
            {
                const Native& native = *chosen[shared.next++];
                WatchFor(seconds);
                TestNative(native, oneInput, shared.totals);
            }
            _exit(0);
        }

        // Shares all natives out in groups of 20: a new process has the memory that an old one has used up
        class Processes
        {
        public:
            Processes(const std::vector<const Native*>& chosen, const CommandLine& line) : m_chosen(chosen), m_line(line)
            {
                const size_t count = (chosen.size() + kInGroup - 1) / kInGroup;
                m_shared = static_cast<Shared*>(
                    mmap(nullptr, (count + 1) * sizeof(Shared), PROT_READ | PROT_WRITE, MAP_SHARED | MAP_ANONYMOUS, -1, 0));
                for (size_t group = 0; group < count; ++group)
                    m_shared[group].next = group * kInGroup;
                m_count = count;
            }

            Totals Run()
            {
                for (size_t group = 0; group < m_count; ++group)
                {
                    if (int(m_running.size()) >= m_line.processes)
                        WaitForOne();
                    Start(group);
                }
                while (!m_running.empty())
                    WaitForOne();

                Totals all{};
                for (size_t group = 0; group < m_count; ++group)
                {
                    const Totals& some = m_shared[group].totals;
                    all.same += some.same;
                    all.differ += some.differ;
                    all.nothing += some.nothing;
                    all.waysGone += some.waysGone;
                    all.ways += some.ways;
                }
                return all;
            }

        private:
            static constexpr size_t kInGroup = 20;

            size_t EndOf(size_t group) const { return std::min((group + 1) * kInGroup, m_chosen.size()); }

            void Start(size_t group)
            {
                const pid_t process = fork();
                if (process == 0)
                    TestSome(m_chosen, EndOf(group), m_line.oneInput, m_shared[group]);
                if (process < 0)
                {
                    perror("fork");
                    exit(1);
                }
                m_running[process] = group;
            }

            void WaitForOne()
            {
                int status = 0;
                const pid_t process = wait(&status);
                const auto found = m_running.find(process);
                if (found == m_running.end())
                    return;
                const size_t group = found->second;
                m_running.erase(found);
                if (WIFEXITED(status) && WEXITSTATUS(status) == 0)
                    return;
                // Lost. The rest of its group gets a new process
                if (WIFSIGNALED(status))
                    printf("%08X stuck: its process ended with signal %d\n", m_chosen[m_shared[group].next - 1]->address, WTERMSIG(status));
                fflush(stdout);
                if (m_shared[group].next < EndOf(group))
                    Start(group);
            }

            const std::vector<const Native*>& m_chosen;
            const CommandLine& m_line;
            Shared* m_shared;
            size_t m_count;
            std::map<pid_t, size_t> m_running;
        };
    }
}

int main(int count, char** texts)
{
    using namespace twin;
    const CommandLine line = ReadCommandLine(count, texts);
    ReadFacts();
    MakeMemory();
    InstallHandlers();

    std::sort(Natives().begin(), Natives().end(), [](const Native& a, const Native& b) { return a.address < b.address; });
    const std::vector<const Native*> chosen = Choose(line.words);
    const Totals totals = Processes(chosen, line).Run();
    fprintf(stderr, "same %zu, differ %zu, nothing compared %zu, ways %zu of %zu\n", totals.same, totals.differ, totals.nothing, totals.waysGone, totals.ways);
    return totals.differ != 0;
}
