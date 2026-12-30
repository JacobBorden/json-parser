#pragma once

// Test-only adapter shared by the native value and ownership bridge checks.
// Include after defining JsonValue and the renamed StandaloneParser.
class NeuroParseError final : public JsonParseException
{
public:
    explicit NeuroParseError(const JsonParseException& error)
        : JsonParseException(error), reason(error.GetReason()) {}

    const char* what() const noexcept override { return reason.c_str(); }

private:
    std::string reason;
};

struct JsonParser
{
    static JsonValue Parse(const std::string& input)
    {
        try
        {
            return JsonValue(StandaloneParser::Parse(input));
        }
        catch (const JsonParseException& error)
        {
            throw NeuroParseError(error);
        }
    }
};
