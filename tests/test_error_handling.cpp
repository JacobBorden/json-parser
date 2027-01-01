#include "../json.h"
#include <iostream>
#include <stdexcept>

void CheckError(const std::string& json, const std::string& expected_reason, size_t expected_line, size_t expected_col) {
    try {
        JsonParser::Parse(json);
        throw std::runtime_error("Expected parse exception for JSON:\n" + json);
    } catch (const JsonParseException& e) {
        if (e.GetReason() != expected_reason) {
            throw std::runtime_error("Reason mismatch: " + e.GetReason());
        }
        if (e.GetLine() != expected_line || e.GetColumn() != expected_col) {
            std::cerr << "FAILED: " << e.what() << "\n";
            std::cerr << "Expected line " << expected_line << " col " << expected_col << " but got line " << e.GetLine() << " col " << e.GetColumn() << "\n";
            throw std::runtime_error("Line/col mismatch");
        }
        const std::string expected = expected_reason + " at line " + std::to_string(expected_line)
            + ", column " + std::to_string(expected_col);
        if (e.what() != expected) {
            std::cerr << "FAILED: " << e.what() << "\nExpected: " << expected << "\n";
            throw std::runtime_error("Message mismatch");
        }
    }
}

int main() {
    try {
        const std::string reason = "Failure at line 12, column 34";
        const JsonParseException unlocated(reason);
        const JsonParseException located(reason, 12, 34);
        if (unlocated.GetReason() != reason || unlocated.what() != reason ||
            located.GetReason() != reason || located.what() != reason + " at line 12, column 34" ||
            !JsonParseException("", 1, 1).GetReason().empty()) {
            throw std::runtime_error("Reason must preserve the original message");
        }
        CheckError("{\n  \"a\": 1,\n  \"b\": \n}", "Expected number", 4, 1);
        CheckError("{\n  \"a\": 1\n  \"b\": 2\n}", "Expected ',' or '}' while parsing object", 3, 3);
        CheckError(R"({"a":1,})", "Expected object key", 1, 8);
        CheckError("{\"a\":[{\"b\":2}],\r\n  }", "Expected object key", 2, 3);
        CheckError(R"({"a":1,"b":{"c":3, }})", "Expected object key", 1, 20);
        const std::string missing_brace = "Unexpected end of object definition, missing '}'";
        CheckError(R"({"key": "value")", missing_brace, 1, 16);
        CheckError("{\"a\":{\"b\":2}\r\n  ", missing_brace, 2, 3);
        CheckError(R"([{"a":[1,2])", missing_brace, 1, 12);
        CheckError("{", "Unexpected character", 1, 2);
        CheckError(R"({"a":)", "Expected a value", 1, 6);
        CheckError(R"({"a":1,)", "Unexpected character", 1, 8);
        CheckError("[\n  1,\n  2\n  3\n]", "Expected ',' or ']' while parsing arraay", 4, 3);
        CheckError("{\n\n\n  \"a\": 1z\n}", "Expected ',' or '}' while parsing object", 4, 9);
        CheckError("{\n\"key\": \"value\\n\\uXYZW\"\n}", "Invalid Unicode escape sequence", 2, 18);
        CheckError("true\rfalse", "Unexpected trailing input", 2, 1);
        CheckError("true\nfalse", "Unexpected trailing input", 2, 1);
        CheckError("true\r\nfalse", "Unexpected trailing input", 2, 1);
        std::cout << "All error handling tests passed.\n";
    } catch (const std::exception& e) {
        std::cerr << e.what() << "\n";
        return 1;
    }
    return 0;
}
