#pragma once

// Test-only replacement for the pinned Neuro JSON header. Use distinct names
// for the standalone types in both this header and the parser translation unit.
#define JsonValue StandaloneValue
#define JsonParser StandaloneParser
#include "json.h"
#undef JsonParser
#undef JsonValue

#include <utility>

// Neuro deletes individual children during vocabulary/input cleanup but leaves
// the model tree intact on return. Keep its pointers separate from the parser's
// owning tree. Only the operations used by this pinned consumer are supported.
class JsonValue
{
public:
    JsonValue() = default;
    explicit JsonValue(JsonValueType initial_type) : type(initial_type) {}

    explicit JsonValue(const StandaloneValue& source) : JsonValue()
    {
        // Parsed children always belong to the bridge, even when the
        // exporter is responsible for fields it constructs itself.
        owns_fields = true;
        type = source.type;
        switch (type)
        {
        case JsonValueType::Number: number = source.GetNumber(); break;
        case JsonValueType::Boolean: boolean = source.GetBoolean(); break;
        case JsonValueType::String: string = source.GetString(); break;
        case JsonValueType::Array:
            for (const auto& element : source.GetArray())
                array.emplace_back(element);
            break;
        case JsonValueType::Object:
            for (const auto& entry : source.GetObject())
                InsertIntoObject(entry.first, new JsonValue(*entry.second));
            break;
        case JsonValueType::Null: break;
        }
    }

    // Neuro copies a layer into its array before destroying the local layer.
    JsonValue(const JsonValue& other) : JsonValue()
    {
        type = other.type;
        number = other.number;
        boolean = other.boolean;
        string = other.string;
        array = other.array;
        owns_fields = other.owns_fields;
        if (!owns_fields)
        {
            // The metrics writer retains the original pointers for cleanup.
            object = other.object;
            return;
        }
        for (const auto& entry : other.object)
            if (entry.second)
                InsertIntoObject(entry.first, new JsonValue(*entry.second));
    }

    JsonValue(JsonValue&& other) noexcept { Swap(other); }
    JsonValue& operator=(JsonValue other)
    {
        Swap(other);
        return *this;
    }

    ~JsonValue()
    {
        if (parent_slot)
            *parent_slot = nullptr;
        if (owns_fields)
            for (const auto& entry : object)
                delete entry.second;
    }

    void InsertIntoObject(const std::string& key, JsonValue* child)
    {
        if (!owns_fields)
        {
            // A borrowed child can outlive this map. Never bind a parent slot.
            object[key] = child;
            return;
        }
        std::unique_ptr<JsonValue> incoming(child);
        auto& slot = object[key];
        delete slot;
        slot = incoming.release();
        // Map element addresses survive rehash and swap. Neuro clears the
        // map only after deleting its children, never while a slot is live.
        slot->parent_slot = &slot;
    }

    JsonValueType type = JsonValueType::Null;
    void SetBoolean(bool value) { type = JsonValueType::Boolean; boolean = value; }
    void SetNumber(double value) { type = JsonValueType::Number; number = value; }
    void SetString(const std::string& value) { type = JsonValueType::String; string = value; }
    void SetObject() { type = JsonValueType::Object; }
    void SetArray() { type = JsonValueType::Array; }
    bool IsObject() const { return type == JsonValueType::Object; }
    bool IsArray() const { return type == JsonValueType::Array; }
    bool GetBoolean() const { return boolean; }
    double GetNumber() const { return number; }
    const std::string& GetString() const { return string; }
    auto& GetArray() { return array; }
    const auto& GetArray() const { return array; }
    auto& GetObject() { return object; }
    const auto& GetObject() const { return object; }
    std::string ToString() const { return ToStandalone().ToString(); }

private:
#ifdef NEURO_METRICS_CALLER_OWNED
    bool owns_fields = false;
#else
    bool owns_fields = true;
#endif
    JsonValue** parent_slot = nullptr;
    double number = 0;
    bool boolean = false;
    std::string string;
    std::vector<JsonValue> array;
    std::unordered_map<std::string, JsonValue*> object;

    void Swap(JsonValue& other) noexcept
    {
        // The parent slot belongs to this address, not to its contents.
        std::swap(type, other.type);
        std::swap(number, other.number);
        std::swap(boolean, other.boolean);
        string.swap(other.string);
        array.swap(other.array);
        std::swap(owns_fields, other.owns_fields);
        object.swap(other.object);
    }

    StandaloneValue ToStandalone() const
    {
        StandaloneValue result(type);
        result.number_value = number;
        result.boolean_value = boolean;
        result.string_value = string;
        for (const auto& element : array)
            result.GetArray().push_back(element.ToStandalone());
        for (const auto& entry : object)
            if (entry.second)
                result.InsertIntoObject(entry.first, new StandaloneValue(entry.second->ToStandalone()));
        return result;
    }
};

#ifdef NEURO_REASON_ONLY
// Keep the complete diagnostic in the base. Only remove the exact suffix
// the standalone exception generates for these coordinates.
class NeuroParseError final : public JsonParseException
{
public:
    explicit NeuroParseError(const JsonParseException& error)
        : JsonParseException(error), reason(error.what())
    {
        const std::string suffix = JsonParseException("", GetLine(), GetColumn()).what();
        if (reason.size() >= suffix.size() &&
            reason.compare(reason.size() - suffix.size(), suffix.size(), suffix) == 0)
            reason.resize(reason.size() - suffix.size());
    }

    const char* what() const noexcept override { return reason.c_str(); }

private:
    std::string reason;
};
#endif

struct JsonParser
{
    static JsonValue Parse(const std::string& input)
    {
#ifdef NEURO_REASON_ONLY
        try
        {
            return JsonValue(StandaloneParser::Parse(input));
        }
        catch (const JsonParseException& error)
        {
            throw NeuroParseError(error);
        }
#else
        return JsonValue(StandaloneParser::Parse(input));
#endif
    }
};
