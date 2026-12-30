#include "neural_network/neuronet.h"
#include <gtest/gtest.h>
#include <string>

namespace {

const std::string input = "{\"input_matrix\":[[1]]\r\n  ";
const std::string reason = "Unexpected end of object definition, missing '}'";

TEST(NeuroBridgeErrors, StandaloneKeepsLocation)
{
    try
    {
        StandaloneParser::Parse(input);
        FAIL() << "Accepted an incomplete object";
    }
    catch (const JsonParseException& error)
    {
        EXPECT_EQ(error.what(), reason + " at line 2, column 3");
        EXPECT_EQ(error.GetLine(), 2u);
        EXPECT_EQ(error.GetColumn(), 3u);
    }
}

void CheckConsumerError(const JsonParseException& error, const std::string& message,
                        size_t line, size_t column)
{
    const auto full = message + " at line " + std::to_string(line) +
                      ", column " + std::to_string(column);
#ifdef NEURO_REASON_ONLY
    EXPECT_EQ(error.what(), message);
#else
    EXPECT_EQ(error.what(), full);
#endif
    EXPECT_EQ(error.GetReason(), message);
    EXPECT_EQ(error.GetLine(), line);
    EXPECT_EQ(error.GetColumn(), column);
    EXPECT_EQ(error.JsonParseException::what(), full);
}

TEST(NeuroBridgeErrors, MatrixInputRethrowsMissingBrace)
{
    NeuroNet::NeuroNet model;
    try
    {
        model.SetInputJSON(input);
        FAIL() << "Accepted an incomplete matrix input";
    }
    catch (const JsonParseException& error)
    {
        CheckConsumerError(error, reason, 2, 3);
    }
}

TEST(NeuroBridgeErrors, StringInputRethrowsMalformedExponent)
{
    NeuroNet::NeuroNet model;
    ASSERT_TRUE(model.LoadVocabulary("vocabulary.json"));
    try
    {
        model.SetStringsInput("{\"input_batch\":[\"hello\",\n  1e]}");
        FAIL() << "Accepted an incomplete exponent";
    }
    catch (const JsonParseException& error)
    {
        CheckConsumerError(error, "Expected exponent digits", 2, 5);
    }
}

} // namespace
