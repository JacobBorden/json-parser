#!/usr/bin/env bash
set -euo pipefail

if [[ $# != 1 ]]; then
    echo "Usage: bash $0 <local Neuro-Net-DLL Git repository>" >&2
    exit 2
fi

neuro_pin=a40b27d2d1fa35be7de7e1b1d68d69b44d58492f
parser=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/../.." && pwd)
parser_pin=$(git -C "$parser" rev-parse HEAD)
echo "Neuro $neuro_pin, parser $parser_pin, adapted metrics"
scratch=$(mktemp -d)
trap 'rm -rf -- "$scratch"' EXIT
export GIT_NO_LAZY_FETCH=1 LC_ALL=C
git -C "$1" archive "$neuro_pin" -- src tests/test_genetic_algorithm.cpp | tar -x -C "$scratch"
git -C "$parser" archive "$parser_pin" -- json.cpp json.h json_exception.h tests/downstream |
    tar -x -C "$scratch"
cd "$scratch"

# Adapt the exporters in the temporary copy. Keep the upstream tests intact.
sed -i -E 's/[[:blank:]]+$//' src/neural_network/neuronet.{cpp,h} \
    src/utilities/vocabulary.{cpp,h} src/optimization/genetic_algorithm.cpp
git apply --include='src/*' tests/downstream/neuro-core-json.patch
git apply tests/downstream/neuro-metrics.patch
printf '#include "../../../json.h"\n' > src/utilities/json/json.hpp
printf '#include "../../../json_exception.h"\n' > src/utilities/json/json_exception.hpp

g++ -std=c++17 -DNDEBUG -O1 -g -fopenmp -fno-omit-frame-pointer \
    -fsanitize=address,undefined -I. -Isrc tests/test_genetic_algorithm.cpp \
    tests/downstream/neuro_metrics.cpp src/optimization/genetic_algorithm.cpp \
    src/neural_network/neuronet.cpp src/utilities/{vocabulary,logger,timer}.cpp \
    json.cpp -lgtest_main -lgtest -pthread -o metrics-tests

export OMP_NUM_THREADS=2 ASAN_OPTIONS=detect_leaks=1:halt_on_error=1 UBSAN_OPTIONS=halt_on_error=1
filter='GeneticAlgorithmTest.EarlyStopping:GeneticAlgorithmTest.LegacyGenerationLimitRemainsTheDefault'
filter+=':GeneticAlgorithmTest.PerCallGenerationLimitsResetMetrics:GeneticAlgorithmTest.PerCallGenerationLimitSupportsEarlyStopping'
filter+=':GeneticAlgorithmTest.NegativeGenerationLimitPreservesPreviousRun:GeneticAlgorithmTest.ExportTrainingMetrics'
./metrics-tests --gtest_filter="$filter" --gtest_color=no | tee results.log
grep -Fxq '[  PASSED  ] 6 tests.' results.log

for locale in C de_DE.utf8; do
    echo "Reloading embedded model with LC_NUMERIC=$locale"
    mkdir "$locale"
    (
        cd "$locale"
        LC_ALL="$locale" ../metrics-tests --gtest_filter=NeuroMetrics.ReloadEmbeddedModel --gtest_color=no | tee results.log
        grep -Fxq '[  PASSED  ] 1 test.' results.log
    )
done
