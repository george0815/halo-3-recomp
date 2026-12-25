#!/usr/bin/env bash
# Like replay_calls.sh, but with changed inputs: takes the recorded calls,
# changes some of the values that the function reads (0, 1, one more...),
# and checks that our version and the original still do the same. A
# recording only holds what happened in that moment; this also reaches the
# parts of a function that weren't needed then.
#
# Usage: tools/films/fuzz_calls.sh <recordings dir> [<name|address>,...]
#
# Needs a build that reports what the game's functions read:
#   cmake -S . -B build/fuzz -G Ninja -DCMAKE_BUILD_TYPE=Release \
#     -DCMAKE_C_COMPILER=clang -DCMAKE_CXX_COMPILER=clang++ -DH3_LOG_LOADS=ON
#   ninja -C build/fuzz H3Recomp
# H3_FUZZ_TRIES (60) tries for each function, H3_FUZZ_SNAPSHOTS (1) moments
# from each film, H3_FUZZ_SEED (1) for other random changes.
#
# Prints one line for each function; every difference is in
# <recordings dir>/<film>/fuzz.log, with the changes that cause it:
#   [address]size before->after (line of the generated code that reads it).
# Not each one is a fault: some inputs can't happen in the game (a wild
# pointer, a negative time). Read both versions and decide.
#
# The recordings don't hold what a caller keeps on the stack, such as a vector
# that it passes by address. So the test also puts ordinary numbers there; a
# result "parts 20 -> 34" means that the changes reached 14 more branches.
#
# H3_FUZZ_BORROW=1 tests the functions that were never called in the recording,
# with the arguments of other functions' calls. Expect more nonsense inputs.
#
# H3_FUZZ_STACK=1 does something else: it lists the ORIGINAL functions that
# read stack memory nobody has written. Their results depend on what an
# earlier function left there, so they can differ although ours is right.
set -uo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
DATA="${H3_FILM_DATA:-$ROOT/private/films_data}"
BINARY="${H3_FUZZ_BINARY:-$ROOT/build/fuzz/H3Recomp/H3Recomp}"

[[ $# -ge 1 ]] || { sed -n '2,33p' "$0" | sed 's/^# \{0,1\}//'; exit 1; }
DIR="$1"
export H3_FUZZ_SNAPSHOTS="${H3_FUZZ_SNAPSHOTS:-1}"

# The game's files, as in replay_calls.sh
RUN="$DIR/.replay"
mkdir -p "$RUN"
ln -sfn "$DATA/default.xex" "$RUN/default.xex"
ln -sfn "$DATA/game" "$RUN/game"

failed=0
for calls in "$DIR"/*/calls; do
    [[ -d "$calls" ]] || continue
    echo "$(basename "$(dirname "$calls")"):"
    "$BINARY" "$RUN/default.xex" --fuzz-calls "$calls" "${2:-}" 2> "$calls/../fuzz.log" || failed=1
done
exit $failed
