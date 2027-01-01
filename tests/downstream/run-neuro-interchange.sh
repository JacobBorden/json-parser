#!/usr/bin/env bash
set -euo pipefail

mode=${2-}
errors=${3-}
if [[ $# -lt 1 || $# -gt 3 ||
      ( $# -ge 2 && $mode != --direct && $mode != --neuro-328 && $mode != --load-only &&
                     $mode != --adapted && $mode != --bridge ) ||
      ( $# -eq 3 && ( ( $mode != --bridge && $mode != --neuro-328 ) || $errors != --neuro-errors ) ) ]]; then
    echo "Usage: bash $0 <local Neuro-Net-DLL Git repository> [--direct|--neuro-328 [--neuro-errors]|--load-only|--adapted|--bridge [--neuro-errors]]" >&2
    exit 2
fi

neuro_pin=a40b27d2d1fa35be7de7e1b1d68d69b44d58492f
if [[ $mode == --neuro-328 ]]; then
    # This consumer revision leaves the model and vocabulary trees to JsonValue.
    neuro_pin=95157900462bf5dd36ba5bfb4795c4ba953ee656
fi
fixture=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)
parser_pin=$(git -C "$fixture" rev-parse HEAD)
scratch=$(mktemp -d)
trap 'rm -rf -- "$scratch"' EXIT
export GIT_NO_LAZY_FETCH=1
echo "Neuro $neuro_pin, parser $parser_pin, mode ${mode:-rewrite} $errors"
inputs=(src)
if [[ $errors == --neuro-errors ]]; then
    inputs+=(tests/test_json.cpp)
fi
if [[ $mode == --bridge || $mode == --neuro-328 ]]; then
    inputs+=(tests/test_neuronet.cpp tests/test_vocabulary.cpp)
fi
git -C "$1" archive "$neuro_pin" -- "${inputs[@]}" | tar -x -C "$scratch"
git -C "$fixture/../.." archive "$parser_pin" -- json.cpp json.h json_exception.h tests/downstream |
    tar -x -C "$scratch"
cd "$scratch"
fixture="$scratch/tests/downstream"

export LC_ALL=C OMP_NUM_THREADS=2
export ASAN_OPTIONS=detect_leaks=1:halt_on_error=1 UBSAN_OPTIONS=halt_on_error=1
flags=(-std=c++17 -DNDEBUG -O1)
sanitizers=(-g -fno-omit-frame-pointer -fsanitize=address,undefined)
build_consumer() {
    local output=$1
    shift
    g++ "${flags[@]}" -fopenmp -Isrc "$fixture/neuro_interchange.cpp" \
        src/neural_network/neuronet.cpp src/utilities/{vocabulary,logger,timer}.cpp \
        "$@" -lgtest_main -lgtest -pthread -o "$output"
}

if [[ $mode != --direct ]]; then
    build_consumer consumer src/utilities/json/json.cpp
fi
if [[ $mode == --direct || $mode == --load-only || $mode == --neuro-328 ]]; then
    # Replace only the vendored dependency, preserving Neuro's include paths.
    printf '#include "../../../json.h"\n' > src/utilities/json/json.hpp
    printf '#include "../../../json_exception.h"\n' > src/utilities/json/json_exception.hpp
    if [[ $mode == --direct ]]; then
        build_consumer consumer json.cpp "${sanitizers[@]}"
    elif [[ $mode == --load-only ]]; then
        # Unused cleanup paths need a mutable accessor to compile. The loader
        # keeps the standalone tree intact. Never call manual cleanup here.
        sed -i '/&GetObJect()/a\    auto& GetObject() { return GetObJect(); }' json.h
        build_consumer loader -DNEURO_LOAD_ONLY json.cpp "${sanitizers[@]}"
    fi
fi

cat > vocabulary.json <<'JSON'
{
    "word_to_token":{"<unk>":0,"<pad>":1,"hello":2.5e1},
    "token_to_word":{"0":"<unk>","1":"<pad>","25":"hello"},
    "special_tokens":{"unknown_token":"<unk>","padding_token":"<pad>"},
    "config":{"max_sequence_length":3.0e0}
}
JSON

run_case() {
    echo "$1 $2 with LC_NUMERIC=$3"
    LC_ALL="$3" "$scratch/$1" --gtest_filter="NeuroInterchange.$2" --gtest_color=no | tee results.log
    grep -Fxq '[  PASSED  ] 1 test.' results.log
}

if [[ $mode == --load-only ]]; then
    run_case consumer Save C
    for locale in C de_DE.utf8; do
        run_case loader Reload "$locale"
        run_case loader InvalidBiasAfterWeights "$locale"
        run_case loader SubnormalParameters "$locale"
    done
    exit 0
fi

run_core_tests() {
    local binary=$1
    shift
    local filter='VocabularyTest.*:NeuroNetJSONTest.*:NeuroNetStringInputTest.*'
    filter+=':NeuroNetTest.Serialization:NeuroNetTest.ToCustomJsonString:NeuroNetTest.SaveLoadStringActivations'
    "./$binary" --gtest_filter="$filter" --gtest_color=no | tee results.log
    grep -Fxq '[  PASSED  ] 40 tests.' results.log

    g++ "${flags[@]}" "${sanitizers[@]}" -fopenmp -I. -Isrc/utilities \
        "$fixture/neuro_vocabulary.cpp" src/utilities/vocabulary.cpp "$@" -o vocabulary
    ./vocabulary | tee results.log
    grep -Fxq '9/9 vocabulary checks passed' results.log
}

run_diagnostics() {
    local binary=$1 expected_json=$2
    "./$binary" --gtest_filter='NeuroBridgeErrors.*' --gtest_color=no | tee results.log
    grep -Fxq '[  PASSED  ] 3 tests.' results.log
    if [[ $errors == --neuro-errors ]]; then
        "./$binary" --gtest_filter='JsonLibTest.*' --gtest_color=no | tee results.log
        grep -Fxq "[  PASSED  ] $expected_json tests." results.log
    fi
}

if [[ $mode == --neuro-328 ]]; then
    # Only the upstream test file still deletes children and clears the map.
    # Leave all production callers and the standalone API untouched.
    sed -i -E 's/[[:blank:]]+$//' tests/test_neuronet.cpp
    git apply --include='tests/test_neuronet.cpp' "$fixture/neuro-core-json.patch"
    parser_args=(json.cpp)
    upstream=(tests/test_neuronet.cpp tests/test_vocabulary.cpp)
    if [[ $errors == --neuro-errors ]]; then
        # Rename only the parser. Both callers and JSON tests use the native tree.
        printf '#include "../../../tests/downstream/neuro_native_errors.hpp"\n' > src/utilities/json/json.hpp
        g++ "${flags[@]}" "${sanitizers[@]}" -DJsonParser=StandaloneParser -c json.cpp -o parser.o
        parser_args=(parser.o -DNEURO_REASON_ONLY)
        upstream+=("$fixture/neuro_bridge_errors.cpp" tests/test_json.cpp)
    fi
    build_consumer standalone -I. "${parser_args[@]}" "${sanitizers[@]}" "${upstream[@]}"
    if [[ $errors == --neuro-errors ]]; then
        run_diagnostics standalone 52
    fi
    run_core_tests standalone "${parser_args[@]}"
    candidate=standalone
elif [[ $mode == --adapted ]]; then
    # The vendored binary is complete. Adapt only the disposable production sources.
    sed -i -E 's/[[:blank:]]+$//' src/neural_network/neuronet.{cpp,h} src/utilities/vocabulary.{cpp,h}
    git apply --include='src/*' "$fixture/neuro-core-json.patch"
    build_consumer adapted -I. json.cpp "${sanitizers[@]}"
    candidate=adapted
elif [[ $mode == --bridge ]]; then
    # Only replace the dependency. Compile the standalone implementation
    # separately to keep its owning types distinct from Neuro's interface.
    cp "$fixture/neuro_json_bridge.hpp" src/utilities/json/json.hpp
    printf '#include "../../../json_exception.h"\n' > src/utilities/json/json_exception.hpp
    upstream=(tests/test_neuronet.cpp tests/test_vocabulary.cpp)
    bridge_flags=()
    if [[ $errors == --neuro-errors ]]; then
        bridge_flags+=(-DNEURO_REASON_ONLY)
        upstream+=(tests/test_json.cpp)
    fi
    g++ "${flags[@]}" "${sanitizers[@]}" -DJsonValue=StandaloneValue \
        -DJsonParser=StandaloneParser -c json.cpp -o parser.o
    build_consumer bridge -I. parser.o "${sanitizers[@]}" "${bridge_flags[@]}" \
        "$fixture/neuro_bridge_errors.cpp" "${upstream[@]}"
    run_diagnostics bridge 48

    # Run the upstream cases without modifying their manual cleanup paths.
    run_core_tests bridge parser.o "${bridge_flags[@]}"
    candidate=bridge
fi

if [[ $mode == --adapted || $mode == --bridge || $mode == --neuro-328 ]]; then
    run_case consumer Save C
    for locale in C de_DE.utf8; do
        run_case "$candidate" Reload "$locale"
        # Isolate each writer so a missing save cannot reuse a previous model.
        mkdir "$locale"
        cp vocabulary.json "$locale/"
        (
            cd "$locale"
            run_case "$candidate" Save "$locale"
            run_case consumer Reload C
            run_case "$candidate" Reload "$locale"
            run_case "$candidate" InvalidBiasAfterWeights "$locale"
            run_case "$candidate" SubnormalParameters "$locale"
        )
    done
    exit 0
fi

g++ "${flags[@]}" "${sanitizers[@]}" -I. "$fixture/rewrite_json.cpp" json.cpp -o rewrite
run_case consumer Save C
mkdir rewritten
for locale in C de_DE.utf8; do
    echo "Rewriting model and vocabulary with LC_NUMERIC=$locale"
    for file in model.json vocabulary.json; do
        ./rewrite "$locale" < "$file" > "rewritten/$file"
    done
    (cd rewritten && run_case consumer Reload C)
done
