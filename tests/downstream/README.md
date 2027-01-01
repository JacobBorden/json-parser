# Offline Neuro vocabulary compatibility fixture

This fixture compiles Neuro-Net-DLL's actual vocabulary loader against the
standalone parser. It checks decimal-exponent token IDs and sequence length in
both C and German numeric locales, a nested subnormal, parse errors, and an
early return after successful parsing. It exercises the loader again after
that return.

## Run Neuro's upstream vocabulary tests

From the standalone parser checkout, supply a local Neuro-Net-DLL Git
repository that contains the pinned commit. The runner uses Bash, Git, tar,
Python 3, GCC with OpenMP and sanitizers, GoogleTest development libraries,
and an installed German UTF-8 numeric locale. It runs entirely offline.

```sh
bash tests/downstream/run-neuro-vocabulary.sh /path/to/Neuro-Net-DLL
```

The runner exports the pinned files into a temporary directory and first runs
Neuro's vocabulary suite with its vendored parser. It then runs the same
upstream test source with the adapted loader and standalone parser under
AddressSanitizer, leak detection, and UndefinedBehaviorSanitizer. The
standalone numeric fixture runs under the same sanitizers. Expect 17
GoogleTest cases with each parser and nine standalone fixture checks.

## Prepare the consumer manually

Use a disposable copy of these files from Neuro-Net-DLL commit
`a40b27d2d1fa35be7de7e1b1d68d69b44d58492f`:

- `src/utilities/vocabulary.cpp` and `src/utilities/vocabulary.h`
- `src/math/matrix.h`
- `src/utilities/logger.h` and `src/utilities/timer.h`

Keep the relative paths. In the copied files, change the parser header include
in `vocabulary.h` to `"json.h"` and the exception header include in
`vocabulary.cpp` to `"json_exception.h"`. Remove the manual cleanup block
in `Vocabulary::load_from_json`, from the comment starting
`// Cleanup for JsonParser::Parse` through the closing brace immediately
before `return true;`. The standalone root `JsonValue` owns the children
and releases the tree on success and on early returns.

## Run on Linux

Set `parser` to the absolute standalone checkout and `consumer` to the
absolute copied Neuro `src/utilities` directory. Use a GCC toolchain with
OpenMP and an installed `de_DE.utf8` or `de_DE.UTF-8` numeric locale.
Run in a new temporary directory because the executable writes a relative
`vocabulary-fixture.json` file.

```sh
fixture=$(mktemp -d)
cd "$fixture"
g++ -std=c++17 -DNDEBUG -O1 -g -fopenmp -fno-omit-frame-pointer \
  -fsanitize=address,undefined -I"$consumer" -I"$parser" \
  "$parser/tests/downstream/neuro_vocabulary.cpp" \
  "$consumer/vocabulary.cpp" "$parser/json.cpp" -o neuro-vocabulary
ASAN_OPTIONS=detect_leaks=1:halt_on_error=1 UBSAN_OPTIONS=halt_on_error=1 \
  ./neuro-vocabulary
```

For a standalone-library linkage check, replace `"$parser/json.cpp"` with the
matching out-of-source CMake build's `libjson_parser.a` and omit the sanitizer
flags. The expected result is nine passing checks. The fixture is an opt-in
consumer test and uses the pinned legacy Neuro Matrix header. Full Neuro
integration and dependency migration have separate acceptance gates.

## Run Neuro's encoder-only transformer persistence tests

```sh
bash tests/downstream/run-neuro-transformer-model.sh /path/to/Neuro-Net-DLL
```

To run the same cases with Neuro's original transformer sources and manual
cleanup paths, use the test-only ownership bridge described below.

```sh
bash tests/downstream/run-neuro-transformer-model.sh /path/to/Neuro-Net-DLL --bridge
```

Both modes export the same Neuro pin as the vocabulary runner and take the
parser and fixture from the printed parser HEAD. Commit changes before testing.
The default mode uses Python 3 to adapt the temporary consumer to the owning
standalone JsonValue. The bridge mode replaces only the JSON dependency. It
retains Neuro's matrix copies, explicit deletes and map erasures. Passing
through the bridge still leaves direct substitution unqualified.

Expect nine passes per mode under ASan, leak detection and UBSan. Five are
upstream transformer tests. Two round trips check the exact embedding and
all eight encoder parameter matrices, predictions and locale preservation
in C and German numeric locales. The other two exercise a missing encoder
matrix and a failed save to a missing directory. These offline checks use
the pinned legacy Matrix and require an installed German UTF-8 locale.

## Run Neuro's core JSON consumer tests

```sh
bash tests/downstream/run-neuro-core-json.sh /path/to/Neuro-Net-DLL
```

Supply a local Git repository containing the same pinned Neuro revision. The
runner uses Bash, Git, tar, sed, GCC with OpenMP and sanitizers, and GoogleTest
development libraries. It exports the pinned files to a temporary directory,
applies the ownership adapter, and builds with C++17. The adapter replaces
Neuro's vendored parser includes, removes manual child deletion, and transfers
new children to the standalone parser's owning object.

Expect 23 upstream cases in the C locale with AddressSanitizer, leak detection
and UndefinedBehaviorSanitizer. They cover JSON matrix input and output,
vocabulary-backed string input, and model serialization and reload. The runner
uses Neuro's pinned legacy Matrix and leaves the supplied checkout untouched.
This qualifies the selected core JSON paths. Full Neuro dependency integration
and suite qualification are separate steps.

## Reload a model embedded in Neuro training metrics

```sh
bash tests/downstream/run-neuro-metrics.sh /path/to/Neuro-Net-DLL
```

This offline runner exports the same pinned Neuro revision and takes the
parser, patches and fixture from the printed parser commit. It requires
the core test tools above and the German UTF-8 locale. The temporary export
uses the core ownership changes and a separate metrics patch. Neuro keeps
a list of field pointers for manual deletion even after copying each
generation into an array. The adapted exporter moves each generation into
the array and transfers its children to the owning tree. The upstream
test source stays unchanged.

Expect six upstream metrics tests in C, covering generation limits, early
stopping, repeated runs and the embedded model string. Two more cases run
in each of the C and de_DE.utf8 locales in separate temporary directories.
One runs zero generations with a zero-layer network. It checks that the fitness
callback never runs, the generation list stays empty and the lowest finite
double survives export. It then parses the embedded JSON separately to
verify Neuro's exact error after cleanup. The other checks fractional fitness
and null metrics, reloads the embedded model with Neuro and checks its exact
parameters and prediction. All ten checks run under ASan, leak detection
and UBSan.

To exercise the same ten checks with Neuro's original exporter, run

```sh
bash tests/downstream/run-neuro-metrics.sh /path/to/Neuro-Net-DLL --bridge
```

Only the JSON dependency changes in this temporary Neuro export. The
metrics writer deletes its generation array before deleting the individual
fields it saved in a separate list. The default bridge would already have
destroyed the original fields when each local generation went out of scope.

For this executable alone, the bridge borrows the fields of objects built
by the caller. Copies retain the same pointers and Neuro must keep them
alive through serialization and delete them exactly once. Objects returned
by parsing still own their fields and make independent copies. Two extra
tests check field lifetimes across generation copies and the ownership of
parsed and constructed objects after a swap.

This assumes the pinned exporter keeps parsed and caller-built maps
separate. It does not cover arbitrary map edits, cleanup after allocation
failure or direct substitution of the standalone parser.

## Exchange model and vocabulary files with unmodified Neuro

```sh
bash tests/downstream/run-neuro-interchange.sh /path/to/Neuro-Net-DLL
```

This offline check requires Bash, Git, tar, GCC with OpenMP and sanitizers,
GoogleTest and the German UTF-8 numeric locale. It prints both commit IDs and
exports the same Neuro pin as above and the parser sources from the current
Git HEAD. Uncommitted parser edits are excluded.

Neuro saves a one-layer model using its own vendored JSON implementation.
A separate executable built with the standalone parser reads and rewrites
both the model and the vocabulary under C and German numeric locales. Only
this executable runs under ASan, leak detection and UBSan. Neuro stays in
the C locale and loads each pair of rewritten files in a fresh process.

Expect three passing GoogleTest invocations, one save and two reloads.
They check weights, bias, activation, persisted sequence length, token
mapping, padding and two predictions. The parameters are exactly representable
at six decimal places. This check covers file interchange only.

### Exchange models with the ownership adapter

```sh
bash tests/downstream/run-neuro-interchange.sh /path/to/Neuro-Net-DLL --adapted
```

This mode also requires GNU sed. It builds the unmodified Neuro consumer
first, then applies only the production hunks of the core JSON patch to the
temporary export. The adapted binary links the pinned standalone parser
and runs under ASan, leak detection and UBSan. The standalone tree owns
its children throughout save, load and vocabulary processing. The unmodified
binary keeps its vendored parser and runs in the C locale without sanitizers.

Expect nine model exchanges, two failed-load checks and two subnormal
parameter checks in separate processes.
Unmodified Neuro saves once. In each of the C and German numeric locales, the adapted binary
loads that model and saves a new model in a fresh directory. Both binaries
then load the new model. Each exchange loads the original exponent-form
vocabulary, checks predictions and verifies that the numeric locale stays
active. No intermediate rewrite is involved. This checks migration in both
directions for this fixture only. It does not qualify a drop-in replacement.

In both numeric locales the sanitized candidate also saves and reloads a
one-input, one-output model with no activation, weight 1 and bias 0. Input 2
must yield 2 before and after reload. The test replaces only the saved bias
data with `["bad"]` and requires the pinned loader's layer-zero nonnumeric
bias error. This reaches the exception path after weights have been installed.
A fresh load of the valid file must still work in that process. Leak detection
runs at process exit.

In each locale, the parameter test writes exponent tokens directly to a
one-layer model file. The loader must wrap both underflow to zero and
overflow as number range errors, then load a valid file at the same path.
The smallest binary32 subnormal weight times `2^23` must produce the smallest
normal float. The negative minimum binary64 subnormal is nonzero in the
parser and becomes negative zero in Neuro's float bias. This tests loading
only. Saving with six fractional digits would round both parameters to zero.

### Run unchanged Neuro code with a test-only ownership bridge

```sh
bash tests/downstream/run-neuro-interchange.sh /path/to/Neuro-Net-DLL --bridge
```

This mode replaces only the JSON dependency in the temporary Neuro export.
The model, vocabulary, legacy Matrix and upstream test sources stay unchanged.
The runner compiles the standalone parser from the printed commit with two
type names remapped to avoid collisions. The bridge copies parsed values into
a separate tree and converts back for serialization. All parsing and writing
in the bridged binary use the standalone implementation.

Neuro manually deletes children in some paths and leaves the model tree
intact in others. Each object child in the bridge points back to its map
slot and nulls it on destruction. The parent deletes remaining children.
This relies on the pinned code clearing maps only after manual deletion.
The bridge supports this specific use of the API. It adds copies, cannot
support arbitrary map mutation and provides no binary compatibility.

Expect 40 upstream tests (17 vocabulary and 23 core JSON), nine vocabulary
checks including parse failures and early returns, and the same nine
fresh-process exchanges, two failed-load checks and two subnormal parameter
checks described above. The upstream tests, vocabulary checks, six bridged
exchange invocations and all four parameter and recovery checks use ASan,
leak detection and UBSan. The three vendored invocations remain
unsanitized. A pass qualifies only these paths
through the bridge. Keep the direct check separate.

### Check ownership and error handling together

```sh
bash tests/downstream/run-neuro-interchange.sh /path/to/Neuro-Net-DLL --bridge --neuro-errors
```

This adds Neuro's 48 unchanged JSON tests to the same sanitized executable
as the 40 upstream model and vocabulary tests. Both bridge modes also run
three diagnostic tests. One calls the standalone parser directly. The other
two check what Neuro rethrows for a missing brace in matrix input and a
malformed exponent in string input after loading a vocabulary. The runner
requires each test count, plus the vocabulary, exchange and failed-load
checks. Vendored controls still use Neuro's original dependency.

Both modes keep the standalone exception header intact. Plain `--bridge`
reports the full location in `what()`. With `--neuro-errors`, the bridge
catches a standalone parse error and throws a derived exception whose
`what()` returns only the reason from `GetReason()`. A caller catching
`const JsonParseException&` can still read `GetLine()`, `GetColumn()` and
the original `error.JsonParseException::what()`. This applies to exceptions
rethrown by reference. Neuro's model file loader instead creates a new
runtime error from the text, and its vocabulary loader returns false.

The JSON-only comparison below still tests a separate header replacement.
All interchange modes take the parser, fixtures and patch from the printed
parser commit. Commit fixture changes before running.

### Isolate model loading without copying the JSON tree

```sh
bash tests/downstream/run-neuro-interchange.sh /path/to/Neuro-Net-DLL --load-only
```

This mode uses GNU sed to add a mutable `GetObject()` overload forwarding
to `GetObJect()` in the temporary standalone header. Unrelated cleanup
code needs it to compile. Neuro sources stay unchanged. The model loader
reads the standalone tree directly and leaves destruction to the parser.
There is no ownership bridge or diagnostic translation.

Expect one unsanitized save by vendored Neuro in C and six sanitized
loader checks. In C and de_DE.utf8, reload the saved model, check its
parameters and sequence length, then feed the numeric row [25, 0, 1]
and require the prediction 13.625. Each locale also runs the subnormal
parameter and range-error recovery case above. For the invalid-bias check,
the fixture writes the identity model directly as JSON. The loader must
reject the nonnumeric bias after installing weights, then reload the valid
model and predict 2 for input 2 in the same process.

The overload alone cannot make manual deletion safe. The loader binary
must skip saving, vocabulary loading and string input. Keep the separate
`--direct` check below as the test of the unmodified parser API.

### Direct model and vocabulary exchange with Neuro PR 328

```sh
bash tests/downstream/run-neuro-interchange.sh /path/to/Neuro-Net-DLL --neuro-328
```

This comparison needs a local copy of Neuro commit
`95157900462bf5dd36ba5bfb4795c4ba953ee656` from
[PR 328](https://github.com/JacobBorden/Neuro-Net-DLL/pull/328).
Both binaries use that revision. Its model and vocabulary code leaves
child destruction to the JSON tree. The candidate replaces only the
vendored dependency, using the standalone parser and its original headers
without a mutable accessor, copying bridge or diagnostic adapter.

Two output tests still delete children and call `GetObject().clear()`.
Those calls fail to compile against the const map. In the temporary export
the runner uses GNU sed to trim trailing whitespace in `test_neuronet.cpp`
and applies only that file's hunks from `neuro-core-json.patch`. These
redirect the includes and remove the two cleanup blocks. All assertions,
the vocabulary tests and both production callers stay unchanged.

Expect 40 core and vocabulary tests, nine vocabulary checks, nine exchanges
and four recovery and subnormal checks. The candidate runs under ASan,
leak detection and UBSan in C and, for the locale fixtures, de_DE.utf8.
Three exchange controls use the unsanitized vendored parser in C.
This comparison covers a separate consumer revision. It does not resolve
the cleanup conflict on the original pin below, qualify PR 328 as a whole
or test the full Neuro suite.

### Check Neuro PR 328 diagnostics with the native JSON tree

```sh
bash tests/downstream/run-neuro-interchange.sh /path/to/Neuro-Net-DLL --neuro-328 --neuro-errors
```

Use this separate mode to check Neuro's reason-only exception messages
alongside model reload and vocabulary handling. It wraps only the parser
entry point using the same test adapter as the JSON-only comparison.
The owning value type, production callers and all 52 upstream JSON tests
stay unchanged. The two output tests still need the cleanup patch above.

Expect 52 JSON tests (including four ownership tests) and three diagnostic
checks in addition to the counts above. The checks verify that the original
parser still reports the location and that both Neuro input paths expose
the reason while retaining the coordinates and full base exception message.
Without the adapter, the separate JSON suite passes 51 of 52 cases.
`JsonLibTest.ParseErrorUnexpectedEndObject` expects the reason without
`at line 1, column 16`. A passing adapter run does not establish direct
diagnostic compatibility.

### Direct dependency check

```sh
bash tests/downstream/run-neuro-interchange.sh /path/to/Neuro-Net-DLL --direct
```

This separate check substitutes the standalone implementation at Neuro's
vendored header paths and enables sanitizers on the consumer too. It leaves
the consumer code unchanged and returns a failure if the build or tests fail.
The pinned Neuro code calls `GetObject().clear()`, while the standalone
`GetObject()` returns a const reference. The build currently fails there.
Enabling mutation alone is unsafe. Neuro manually deletes nested children
that the standalone tree owns. Keep direct integration blocked until both
the API and lifetime contracts agree.

### Compare the two parsers with Neuro's unchanged JSON tests

```sh
bash tests/downstream/run-neuro-json.sh /path/to/Neuro-Net-DLL
```

This offline check runs all 48 cases in the pinned `tests/test_json.cpp`
first with Neuro's vendored parser and then with the standalone parser
from the printed commit. Only the header paths change in the temporary
export. The standalone run enables ASan, leak detection and UBSan.
No ownership bridge or model code is involved.

Both runs must pass all 48 tests for the command to succeed. The direct
check still fails `JsonLibTest.ParseErrorUnexpectedEndObject`. After a
complete member value, the two parsers now report the same missing-brace
reason. The standalone message also includes the position (`at line 1,
column 16` in this case), while Neuro compares the whole message exactly.

To isolate the difference in exception formatting, run a separate comparison.

```sh
bash tests/downstream/run-neuro-json.sh /path/to/Neuro-Net-DLL --neuro-errors
```

This mode uses the same reason-only adapter as the ownership bridge.
The runner renames the parser class to let the adapter wrap `Parse`. It
keeps the standalone value type, owning tree and exception header intact.
The adapter returns successful parses directly. On failure it copies the
exception into a derived error that reports `GetReason()` through `what()`.
The base message and coordinates remain available to callers catching by
reference. Expect 48 passes in each run. The standalone CTest
`test_error_handling` checks both forms of the diagnostic. Neither
comparison exercises Neuro's model ownership or establishes ABI compatibility.
