#!/usr/bin/env bash
set -euo pipefail

if [[ $# != 1 ]]; then
    echo "Usage: bash $0 <local Neuro-Net-DLL Git repository>" >&2
    exit 2
fi

export GIT_NO_LAZY_FETCH=1 LC_ALL=C
neuro_pin=a40b27d2d1fa35be7de7e1b1d68d69b44d58492f
parser=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/../.." && pwd)
parser_pin=$(git -C "$parser" rev-parse HEAD)
echo "Neuro $neuro_pin, parser $parser_pin"
scratch=$(mktemp -d)
trap 'rm -rf -- "$scratch"' EXIT
git -C "$1" archive "$neuro_pin" -- tests/test_json.cpp src/utilities/json | tar -x -C "$scratch"
git -C "$parser" archive "$parser_pin" -- json.cpp json.h json_exception.h | tar -x -C "$scratch"
cd "$scratch"

run_suite() {
    local binary=$1
    shift
    echo "Running $binary"
    g++ -std=c++17 -DNDEBUG -O1 -g tests/test_json.cpp "$@" -lgtest_main -lgtest -pthread -o "$binary"
    "./$binary" --gtest_color=no | tee "$binary.log"
    grep -Fxq '[  PASSED  ] 48 tests.' "$binary.log"
}

run_suite vendored src/utilities/json/json.cpp
# Forward only the two include paths. Keep Neuro's tests and the standalone
# types, ownership and exception messages unchanged.
printf '#include "../../../json.h"\n' > src/utilities/json/json.hpp
printf '#include "../../../json_exception.h"\n' > src/utilities/json/json_exception.hpp
export ASAN_OPTIONS=detect_leaks=1:halt_on_error=1 UBSAN_OPTIONS=halt_on_error=1
run_suite standalone json.cpp -fno-omit-frame-pointer -fsanitize=address,undefined
