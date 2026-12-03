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
git -C "$1" archive "$neuro_pin" -- src tests/test_transformer_model.cpp | tar -x -C "$scratch"
cd "$scratch"

python3 - <<'PY'
from pathlib import Path


def replace_once(path, original, replacement):
    text = path.read_text(encoding="utf-8")
    if text.count(original) != 1:
        raise SystemExit(f"Expected one {original!r} in {path}")
    path.write_text(text.replace(original, replacement), encoding="utf-8")


def remove_block(path, start, end):
    text = path.read_text(encoding="utf-8")
    if text.count(start) != 1 or text.count(end) != 1:
        raise SystemExit(f"Unexpected cleanup block boundaries in {path}")
    first = text.index(start)
    last = text.index(end, first)
    path.write_text(text[:first] + text[last:], encoding="utf-8")


header = Path("src/transformer/transformer_model.h")
source = Path("src/transformer/transformer_model.cpp")
replace_once(header, '"../utilities/json/json.hpp"', '"json.h"')
replace_once(header, '"../utilities/json/json_exception.hpp"', '"json_exception.h"')
replace_once(Path("src/utilities/vocabulary.h"), '"json/json.hpp"', '"json.h"')
remove_block(source, "// Manual cleanup for JsonValue objects created by serialize_matrix_to_json",
             "// Helper function to insert a number")
remove_block(source, "        // Cleanup allocated JsonValues before returning", "        return false;")
remove_block(source, "    // Cleanup allocated JsonValues\n", "    return true;")
remove_block(source, "    // Cleanup for JsonParser::Parse result", "    return model;")

# Keep the arrays owned while their elements are built.
replace_once(source, "#include <iterator>", "#include <memory>\n#include <utility>\n#include <iterator>")
replace_once(source, "JsonValue* data_array_val = new JsonValue();",
             "auto data_array_val = std::make_unique<JsonValue>();")
replace_once(source, 'InsertIntoObject("data", data_array_val);',
             'InsertIntoObject("data", data_array_val.release());')
replace_once(source, "JsonValue* encoder_layers_array_val = new JsonValue();",
             "auto encoder_layers_array_val = std::make_unique<JsonValue>();")
replace_once(source, 'InsertIntoObject("encoder_layers_weights", encoder_layers_array_val);',
             'InsertIntoObject("encoder_layers_weights", encoder_layers_array_val.release());')
replace_once(source, "push_back(encoder_layer_json); // Pushes a copy",
             "push_back(std::move(encoder_layer_json));")
replace_once(source, "    JsonValue matrix_json = serialize_matrix_to_json(matrix);\n"
             "    JsonValue* matrix_ptr = new JsonValue(matrix_json);",
             "    auto* matrix_ptr = new JsonValue(serialize_matrix_to_json(matrix));")
PY

g++ -std=c++17 -DNDEBUG -O1 -g -fopenmp -fno-omit-frame-pointer \
    -fsanitize=address,undefined -I"$parser" -Isrc \
    tests/test_transformer_model.cpp "$parser/tests/downstream/neuro_transformer_model.cpp" \
    src/transformer/{transformer_model,embedding,positional_encoding,transformer_encoder_layer,multi_head_attention,attention,transformer_ffn}.cpp \
    src/math/extended_matrix_ops.cpp "$parser/json.cpp" \
    -lgtest_main -lgtest -pthread -o transformer-tests
ASAN_OPTIONS=detect_leaks=1:halt_on_error=1 UBSAN_OPTIONS=halt_on_error=1 \
    OMP_NUM_THREADS=2 ./transformer-tests
