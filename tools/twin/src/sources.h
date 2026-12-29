// Where did the numbers come from that decided a branch? Used by search.cpp only.
#pragma once

#include "twin.h"

namespace twin
{
    // A number that the original has got from outside before a goal: from memory, from a called function, or as an argument.
    // put says what to change to give it another value; its own value is the one that it had
    struct Source
    {
        Put put;
        uint32_t time;  // how many numbers had been loaded before it
        bool isEqual;   // it is one side of the comparison
    };
    // The best guesses come first: those that are equal to one side of the comparison, and then the latest ones
    void FindSources(const Goal& goal, std::vector<Source>& sources);
    // The latest ones first, whatever they are equal to
    void SortByTime(std::vector<Source>& sources);

    // Numbers to try in place of a source
    enum class Guess
    {
        kFromComparison,  // those that follow from the comparison: the other side, one more, one less, ..
        kOneBit,          // the old number with one bit turned around
        kAnything,        // the function's own numbers, and random ones
    };
    uint64_t MaskOf(int size);              // all bits of a number of so many bytes
    bool IsFractionSource(const Source& source);  // an argument or an answer that is a fraction
    void ListValues(const Source& source, const Goal& goal, Guess guess, Random& random, std::vector<uint64_t>& values);

    // Random changes in the numbers that the last run has read
    class RandomChanges
    {
    public:
        explicit RandomChanges(Random& random);
        bool ArePossible() const { return !m_sources.empty(); }
        void AddTo(Input& input, Random& random, int most) const;

    private:
        Goal m_point;  // some point of the run
        std::vector<Source> m_sources;
    };
    // The point at which the last run ended, as a goal
    Goal GoalAtEnd(uint32_t way);
}
