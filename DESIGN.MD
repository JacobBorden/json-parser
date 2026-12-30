# Architecture and Design

## Overview
The `json_parser` library is a straightforward, recursive descent parser for JSON strings. It parses an input string entirely in-memory and returns a `JsonValue` tree representing the JSON object.

## Components

### `JsonValue`
A variant-like type representing any valid JSON value:
- **Null**: Contains no data.
- **Boolean**: Contains a `bool`.
- **Number**: Contains a `double`.
- **String**: Contains a `std::string`.
- **Array**: Contains a `std::vector<JsonValue>`.
- **Object**: Contains a `std::unordered_map<std::string, JsonValue*>`.

It includes simple accessor/setter methods for these types and a recursive `ToString()` method to serialize the object back to a JSON string.

### `JsonParser`
A stateless class with a main entry point:
- `static JsonValue Parse(const std::string& json_string)`

Internally, it utilizes recursive descent parsing. The `ParseValue` method determines the type based on the current character (`n`, `t`, `f`, `"`, `{`, `[`, or a number) and delegates to specific parsing functions:
- `ParseNull`, `ParseBoolean`, `ParseString`, `ParseNumber`, `ParseArray`, `ParseObject`.

The parser maintains a mutable `index` representing the current cursor position in the `json_string` being parsed.

### Numeric Compatibility

`JsonParser::Parse` stores JSON numbers as `double`. Conversion uses the
caller's active numeric locale and floating-point rounding mode. JSON input
always uses a period for the decimal point. The parser adapts that period
for conversion and leaves the caller's locale and rounding mode in effect.
Applications must synchronize changes to the process-wide locale with
parsing. Concurrent parsing under fixed per-thread numeric locales is
covered on glibc.

Finite nonzero subnormal results are accepted, including when conversion
reports a range error. An explicit negative zero retains its sign. A range
error from underflow to zero or overflow raises `JsonParseException` at the
cursor after the number. On binary64, the parser also rejects input at or
above the nearest-rounding overflow midpoint when directed rounding would
otherwise return a signed finite maximum. A value below that midpoint can
still overflow if the active rounding mode rounds it outward.

A caller that previously used a parse exception to detect subnormal inputs
must check the returned value with `std::fpclassify`. In a comma-decimal
locale, a JSON decimal now yields its full value where an earlier parser
could return only its integer prefix. These rules apply to parsing through
`JsonParser::Parse`, including numbers in arrays and objects.

### Numeric Serialization

For finite numbers, both `JsonValue::ToString` modes use a period as the
decimal separator, omit digit grouping, and emit six fractional digits.
Formatting leaves the caller's locale in effect and preserves the sign of
negative zero. The fixed precision can round small nonzero values to zero
on output, even when the parser accepted them as nonzero.

### Error Handling
The parser uses C++ exceptions. The `JsonParseException` class (derived from `std::exception`) is thrown whenever the parser encounters malformed JSON, such as unexpected characters or truncated inputs.

Use `GetReason()` for the original message without a generated location.
It returns a string by value and preserves location-like text in the input
message. `what()` still includes the location when a line was supplied.
The accessor adds no fields or virtual methods.

A comma in an object must separate two members. A closing brace after a comma
and optional whitespace raises `JsonParseException` at the brace, including
inside nested objects. Empty objects remain valid.

End of input after a complete member value and any whitespace reports
`Unexpected end of object definition, missing '}'` instead of the generic
`Unexpected character`. The exception still includes the one-based position
of the end of input in both `what()` and `GetLine()` / `GetColumn()`. A
missing value or an unfinished member after a comma keeps its own error.

## Design Decisions
- **In-Memory Parsing**: The parser currently only accepts an entire string, meaning it loads the whole JSON structure into memory at once. It is not a streaming parser. This favors simplicity but increases memory footprint for large JSON files.
- **Numbers as Doubles**: All JSON numbers are parsed and stored as `double`. There is no distinction between integer and floating-point types internally.
- **Raw Pointers in Objects**: Objects store their values as dynamically allocated `JsonValue*` pointers. This avoids incomplete type errors and excessive copying but requires careful memory management. (See `TODO.MD` for pending memory leak fixes regarding this).

## Future Design Considerations
- **`std::variant`**: Transitioning `JsonValue` to use `std::variant` for its internal storage would dramatically reduce its memory footprint and eliminate the need for manual dynamic allocations and raw pointers in object maps.
- **Streaming Support**: For larger datasets, implementing a SAX-style (Simple API for XML/JSON) streaming parser in addition to the current DOM-style parser could be beneficial.