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

mkdir "$scratch/vendor" "$scratch/adapted"
git -C "$1" archive "$neuro_pin" -- \
    src/math/matrix.h src/utilities/logger.h src/utilities/timer.h \
    src/utilities/vocabulary.cpp src/utilities/vocabulary.h \
    src/utilities/json tests/test_vocabulary.cpp | tar -x -C "$scratch/vendor"
cp -R "$scratch/vendor/." "$scratch/adapted/"

cd "$scratch/vendor"
g++ -std=c++17 -DNDEBUG -O1 -fopenmp \
    tests/test_vocabulary.cpp src/utilities/vocabulary.cpp \
    src/utilities/json/json.cpp -lgtest_main -lgtest -pthread -o vocabulary-tests
./vocabulary-tests

cd "$scratch/adapted"
python3 - <<'PY'
from pathlib import Path

header = Path("src/utilities/vocabulary.h")
source = Path("src/utilities/vocabulary.cpp")


def replace_include(path, original, replacement):
    text = path.read_text(encoding="utf-8")
    if text.count(original) != 1:
        raise SystemExit(f"Expected one {original} in {path}")
    return text.replace(original, replacement)


header_text = replace_include(header, '#include "json/json.hpp"', '#include "json.h"')
source_text = replace_include(
    source, '#include "json/json_exception.hpp"', '#include "json_exception.h"'
)
cleanup_start = "    // Cleanup for JsonParser::Parse,"
cleanup_end = "    return true;\n}\n\nint Vocabulary::get_token_id"
if source_text.count(cleanup_start) != 1 or source_text.count(cleanup_end) != 1:
    raise SystemExit("Expected the pinned vocabulary loader cleanup block")
start = source_text.index(cleanup_start)
end = source_text.index(cleanup_end, start)
header.write_text(header_text, encoding="utf-8")
source.write_text(source_text[:start] + source_text[end:], encoding="utf-8")
PY

sanitizer_flags=(-std=c++17 -DNDEBUG -O1 -g -fopenmp -fno-omit-frame-pointer
                 -fsanitize=address,undefined -I"$parser")
export ASAN_OPTIONS=detect_leaks=1:halt_on_error=1
export UBSAN_OPTIONS=halt_on_error=1

g++ "${sanitizer_flags[@]}" tests/test_vocabulary.cpp \
    src/utilities/vocabulary.cpp "$parser/json.cpp" \
    -lgtest_main -lgtest -pthread -o vocabulary-tests
./vocabulary-tests

g++ "${sanitizer_flags[@]}" -Isrc/utilities \
    "$parser/tests/downstream/neuro_vocabulary.cpp" \
    src/utilities/vocabulary.cpp "$parser/json.cpp" -o neuro-vocabulary
./neuro-vocabulary
