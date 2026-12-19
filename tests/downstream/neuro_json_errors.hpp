#pragma once
#include <cstddef>

// Test-only replacement for json_exception.h in the exported parser.
// Keep Neuro's original what() implementation and pass through every reason.
#define JsonParseException NeuroParseException
#include "src/utilities/json/json_exception.hpp"
#undef JsonParseException

class JsonParseException : public NeuroParseException
{
public:
    using NeuroParseException::NeuroParseException;

    JsonParseException(const std::string& reason, std::size_t, std::size_t)
        : NeuroParseException(reason) {}
};
