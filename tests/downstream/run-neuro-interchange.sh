#!/usr/bin/env bash
set -euo pipefail

if [[ $# -ne 1 && ( $# -ne 2 || ${2:-} != --direct ) ]]; then
    echo "Usage: bash $0 <local Neuro-Net-DLL Git repository> [--direct]" >&2
    exit 2
fi

neuro_pin=a40b27d2d1fa35be7de7e1b1d68d69b44d58492f
fixture=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)
parser_pin=$(git -C "$fixture" rev-parse HEAD)
scratch=$(mktemp -d)
trap 'rm -rf -- "$scratch"' EXIT
export GIT_NO_LAZY_FETCH=1
echo "Neuro $neuro_pin, parser $parser_pin"
git -C "$1" archive "$neuro_pin" -- src | tar -x -C "$scratch"
git -C "$fixture/../.." archive "$parser_pin" -- json.cpp json.h json_exception.h |
    tar -x -C "$scratch"
cd "$scratch"

export LC_ALL=C OMP_NUM_THREADS=2
export ASAN_OPTIONS=detect_leaks=1:halt_on_error=1 UBSAN_OPTIONS=halt_on_error=1
flags=(-std=c++17 -DNDEBUG -O1)
sanitizers=(-g -fno-omit-frame-pointer -fsanitize=address,undefined)
dependency=(src/utilities/json/json.cpp)
if [[ ${2:-} == --direct ]]; then
    # Replace only the vendored dependency, preserving Neuro's include paths.
    printf '#include "../../../json.h"\n' > src/utilities/json/json.hpp
    printf '#include "../../../json_exception.h"\n' > src/utilities/json/json_exception.hpp
    dependency=(json.cpp "${sanitizers[@]}")
fi

g++ "${flags[@]}" -fopenmp -Isrc "$fixture/neuro_interchange.cpp" \
    src/neural_network/neuronet.cpp src/utilities/{vocabulary,logger,timer}.cpp \
    "${dependency[@]}" -lgtest_main -lgtest -pthread -o consumer
g++ "${flags[@]}" "${sanitizers[@]}" -I. "$fixture/rewrite_json.cpp" json.cpp -o rewrite

cat > vocabulary.json <<'JSON'
{
    "word_to_token":{"<unk>":0,"<pad>":1,"hello":2.5e1},
    "token_to_word":{"0":"<unk>","1":"<pad>","25":"hello"},
    "special_tokens":{"unknown_token":"<unk>","padding_token":"<pad>"},
    "config":{"max_sequence_length":3.0e0}
}
JSON

run_case() {
    ./consumer --gtest_filter="NeuroInterchange.$1" --gtest_color=no | tee results.log
    grep -Fxq '[  PASSED  ] 1 test.' results.log
}

run_case Save
for locale in C de_DE.utf8; do
    echo "Rewriting model and vocabulary with LC_NUMERIC=$locale"
    for file in model.json vocabulary.json; do
        ./rewrite "$locale" < "$file" > "rewritten-$file"
    done
    run_case Reload
done
