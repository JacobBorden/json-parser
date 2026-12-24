#!/usr/bin/env bash
set -euo pipefail

if [[ $# != 1 ]]; then
    echo "Usage: bash $0 <local Neuro-Net-DLL Git repository>" >&2
    exit 2
fi

neuro_pin=a40b27d2d1fa35be7de7e1b1d68d69b44d58492f
parser=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/../.." && pwd)
scratch=$(mktemp -d)
trap 'rm -rf -- "$scratch"' EXIT

export GIT_NO_LAZY_FETCH=1
git -C "$1" archive "$neuro_pin" -- src tests/test_neuronet.cpp | tar -x -C "$scratch"
cd "$scratch"

# Match the patch's whitespace on the pinned export.
sed -i -E 's/[[:blank:]]+$//' src/neural_network/neuronet.{cpp,h} \
    src/utilities/vocabulary.{cpp,h} tests/test_neuronet.cpp
git apply "$parser/tests/downstream/neuro-core-json.patch"

g++ -std=c++17 -DNDEBUG -O1 -g -fopenmp -fno-omit-frame-pointer \
    -fsanitize=address,undefined -I"$parser" -Isrc \
    tests/test_neuronet.cpp src/neural_network/neuronet.cpp \
    src/utilities/{vocabulary,logger,timer}.cpp "$parser/json.cpp" \
    -lgtest_main -lgtest -pthread -o neuronet-json-tests

ASAN_OPTIONS=detect_leaks=1:halt_on_error=1 UBSAN_OPTIONS=halt_on_error=1 \
    LC_ALL=C OMP_NUM_THREADS=2 ./neuronet-json-tests \
    --gtest_filter='NeuroNetJSONTest.*:NeuroNetStringInputTest.*:NeuroNetTest.Serialization:NeuroNetTest.ToCustomJsonString:NeuroNetTest.SaveLoadStringActivations' \
    --gtest_color=no | tee results.log
grep -Fxq '[  PASSED  ] 23 tests.' results.log
