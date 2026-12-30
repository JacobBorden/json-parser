#!/usr/bin/env bash
set -euo pipefail

if [[ $# -lt 1 || $# -gt 2 || ( $# -eq 2 && ${2-} != --neuro-errors ) ]]; then
    echo "Usage: bash $0 <local Neuro-Net-DLL Git repository> [--neuro-errors]" >&2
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
git -C "$parser" archive "$parser_pin" -- json.cpp json.h json_exception.h tests/downstream/neuro_json_errors.hpp | tar -x -C "$scratch"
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
printf '#include "../../../json_exception.h"\n' > src/utilities/json/json_exception.hpp
export ASAN_OPTIONS=detect_leaks=1:halt_on_error=1 UBSAN_OPTIONS=halt_on_error=1
sanitizers=(-fno-omit-frame-pointer -fsanitize=address,undefined)
if [[ ${2-} == --neuro-errors ]]; then
    # Rename only the parser so the adapter can present Neuro's Parse API.
    # Keep the standalone JsonValue and JsonParseException in both modes.
    cat > src/utilities/json/json.hpp <<'EOF'
#define JsonParser StandaloneParser
#include "../../../json.h"
#undef JsonParser
#include "../../../tests/downstream/neuro_json_errors.hpp"
EOF
    g++ -std=c++17 -DNDEBUG -O1 -g "${sanitizers[@]}" -DJsonParser=StandaloneParser -c json.cpp -o parser.o
    run_suite neuro_errors parser.o "${sanitizers[@]}"
else
    printf '#include "../../../json.h"\n' > src/utilities/json/json.hpp
    run_suite standalone json.cpp "${sanitizers[@]}"
fi
