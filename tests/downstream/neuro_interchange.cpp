#include "neural_network/neuronet.h"
#include <gtest/gtest.h>
#include <clocale>
#include <cmath>
#include <cstdlib>
#include <fstream>
#include <iterator>
#include <limits>
#include <stdexcept>
#include <string>
#include <vector>

namespace {

const std::vector<float> weights{0.5f, -0.25f, 1.25f};
const std::vector<float> biases{-0.125f};

#ifndef NEURO_LOAD_ONLY
void CheckOutput(NeuroNet::NeuroNet& model, const char* input, float expected)
{
    ASSERT_TRUE(model.SetStringsInput(input));
    auto output = model.GetOutput();
    ASSERT_EQ(output.rows(), 1);
    ASSERT_EQ(output.cols(), 1);
    EXPECT_FLOAT_EQ(output[0][0], expected);
}

void CheckPredictions(NeuroNet::NeuroNet& model)
{
    const auto& vocabulary = model.getVocabulary();
    EXPECT_EQ(vocabulary.get_max_sequence_length(), 3);
    EXPECT_EQ(vocabulary.get_token_id("HELLO"), 25);
    EXPECT_EQ(vocabulary.get_word(25), "hello");
    EXPECT_EQ(vocabulary.get_unknown_token_id(), 0);
    EXPECT_EQ(vocabulary.get_padding_token_id(), 1);

    // Neuro takes a single row per call. Padded inputs are [25, 0, 1] and [25, 25, 1].
    CheckOutput(model, R"({"input_batch":["Hello missing"]})", 13.625f);
    CheckOutput(model, R"({"input_batch":["hello hello"]})", 7.375f);
}
#endif

class NeuroInterchange : public ::testing::Test
{
protected:
    void SetUp() override
    {
        const char* requested = std::getenv("LC_ALL");
        ASSERT_NE(requested, nullptr);
        ASSERT_NE(std::setlocale(LC_NUMERIC, requested), nullptr);
        numeric_locale = std::setlocale(LC_NUMERIC, nullptr);
        ASSERT_STREQ(std::localeconv()->decimal_point, std::string(requested) == "C" ? "." : ",");
    }

    void TearDown() override
    {
        EXPECT_EQ(numeric_locale, std::setlocale(LC_NUMERIC, nullptr));
    }

    std::string numeric_locale;
};

#ifndef NEURO_LOAD_ONLY
TEST_F(NeuroInterchange, Save)
{
    NeuroNet::NeuroNet model;
    model.SetInputSize(3);
    model.ResizeNeuroNet(1);
    ASSERT_TRUE(model.ResizeLayer(0, 1));
    auto& layer = model.getLayer(0);
    layer.SetActivationFunction(NeuroNet::ActivationFunctionType::ReLU);
    ASSERT_TRUE(layer.SetWeights({3, weights}));
    ASSERT_TRUE(layer.SetBiases({1, biases}));
    ASSERT_TRUE(model.LoadVocabulary("vocabulary.json"));
    ASSERT_NO_FATAL_FAILURE(CheckPredictions(model));
    ASSERT_TRUE(model.save_model("model.json"));
}
#endif

TEST_F(NeuroInterchange, Reload)
{
    auto model = NeuroNet::NeuroNet::load_model("model.json");
    ASSERT_EQ(model.GetInputSize(), 3);
    ASSERT_EQ(model.getLayerCount(), 1);
    const auto& layer = model.getLayer(0);
    EXPECT_EQ(layer.LayerSize(), 1);
    EXPECT_EQ(layer.get_activation_type(), NeuroNet::ActivationFunctionType::ReLU);
    EXPECT_EQ(layer.get_weights().WeightsVector, weights);
    EXPECT_EQ(layer.get_biases().BiasVector, biases);
    // Check the persisted setting before loading vocabulary can overwrite it.
    EXPECT_EQ(model.getVocabulary().get_max_sequence_length(), 3);
#ifdef NEURO_LOAD_ONLY
    // Feed the padded row directly. Vocabulary and string input perform
    // manual cleanup that conflicts with the standalone tree's ownership.
    Matrix::Matrix<float> input(1, 3);
    input[0][0] = 25.0f;
    input[0][1] = 0.0f;
    input[0][2] = 1.0f;
    ASSERT_TRUE(model.SetInput(input));
    auto output = model.GetOutput();
    ASSERT_EQ(output.rows(), 1);
    ASSERT_EQ(output.cols(), 1);
    EXPECT_FLOAT_EQ(output[0][0], 13.625f);
#else
    ASSERT_TRUE(model.LoadVocabulary("vocabulary.json"));
    CheckPredictions(model);
#endif
}

TEST_F(NeuroInterchange, SubnormalParameters)
{
    // Write the tokens directly. Six-place serialization would erase both.
    const std::string prefix = R"({"input_size":1,"layer_count":1,"layers":[{
        "input_size":1,"layer_size":1,"activation_function":"None",
        "weights":{"rows":1,"cols":1,"data":[1.401298464324817e-45]},
        "biases":{"rows":1,"cols":1,"data":[
)";
    const auto write_model = [](const std::string& content) {
        std::ofstream file("tiny.json");
        file << content;
        file.close();
        return static_cast<bool>(file);
    };

    for (const std::string bias : {"2e-325", "1e309"})
    {
        SCOPED_TRACE(bias);
        ASSERT_TRUE(write_model(prefix + bias + "]}}]}"));
        try
        {
            NeuroNet::NeuroNet::load_model("tiny.json");
            FAIL() << "Accepted an out-of-range bias";
        }
        catch (const std::runtime_error& error)
        {
            std::string expected = "Failed to parse JSON from model file: tiny.json\nErrors: Number out of range";
#ifndef NEURO_REASON_ONLY
            expected += " at line 5, column " + std::to_string(bias.size() + 1);
#endif
            EXPECT_EQ(error.what(), expected);
        }
    }

    // Reload in the same process. The bias is nonzero until Neuro narrows it.
    const auto content = prefix + "-4.9406564584124654e-324]}}]}";
    const auto root = JsonParser::Parse(content);
    const auto& first = root.GetObject().at("layers")->GetArray().at(0);
    const auto& data = first.GetObject().at("biases")->GetObject().at("data")->GetArray();
    EXPECT_EQ(data.at(0).GetNumber(), -std::numeric_limits<double>::denorm_min());
    ASSERT_TRUE(write_model(content));
    auto model = NeuroNet::NeuroNet::load_model("tiny.json");
    const auto& layer = model.getLayer(0);
    EXPECT_EQ(layer.get_weights().WeightsVector, std::vector<float>{std::numeric_limits<float>::denorm_min()});
    const auto values = layer.get_biases().BiasVector;
    ASSERT_EQ(values.size(), 1u);
    EXPECT_EQ(values.front(), 0.0f);
    EXPECT_TRUE(std::signbit(values.front()));

    // Scaling the smallest binary32 subnormal by 2^23 gives the smallest normal.
    Matrix::Matrix<float> input(1, 1);
    input[0][0] = 0x1p23f;
    ASSERT_TRUE(model.SetInput(input));
    auto output = model.GetOutput();
    ASSERT_EQ(output.rows(), 1);
    ASSERT_EQ(output.cols(), 1);
    EXPECT_EQ(output[0][0], std::numeric_limits<float>::min());
}

void CheckIdentityModel(NeuroNet::NeuroNet& model)
{
    ASSERT_EQ(model.GetInputSize(), 1);
    ASSERT_EQ(model.getLayerCount(), 1);
    const auto& layer = model.getLayer(0);
    EXPECT_EQ(layer.LayerSize(), 1);
    EXPECT_EQ(layer.get_activation_type(), NeuroNet::ActivationFunctionType::None);
    EXPECT_EQ(layer.get_weights().WeightsVector, std::vector<float>{1.0f});
    EXPECT_EQ(layer.get_biases().BiasVector, std::vector<float>{0.0f});

    Matrix::Matrix<float> input(1, 1);
    input[0][0] = 2.0f;
    ASSERT_TRUE(model.SetInput(input));
    auto output = model.GetOutput();
    ASSERT_EQ(output.rows(), 1);
    ASSERT_EQ(output.cols(), 1);
    EXPECT_FLOAT_EQ(output[0][0], 2.0f);
}

TEST_F(NeuroInterchange, InvalidBiasAfterWeights)
{
#ifdef NEURO_LOAD_ONLY
    // Neuro's writer manually deletes children. Supply its identity model
    // as JSON so only the owning loader runs in this binary.
    std::ofstream identity("identity.json");
    identity << R"({"input_size":1,"layer_count":1,"layers":[{
        "input_size":1,"layer_size":1,"activation_function":"None",
        "weights":{"rows":1,"cols":1,"data":[1]},
        "biases":{"rows":1,"cols":1,"data":[0]}}]})";
    identity.close();
    ASSERT_TRUE(identity);
#else
    NeuroNet::NeuroNet model;
    model.SetInputSize(1);
    model.ResizeNeuroNet(1);
    ASSERT_TRUE(model.ResizeLayer(0, 1));
    auto& layer = model.getLayer(0);
    layer.SetActivationFunction(NeuroNet::ActivationFunctionType::None);
    ASSERT_TRUE(layer.SetWeights({1, {1.0f}}));
    ASSERT_TRUE(layer.SetBiases({1, {0.0f}}));
    ASSERT_NO_FATAL_FAILURE(CheckIdentityModel(model));
    ASSERT_TRUE(model.save_model("identity.json"));
#endif

    auto loaded = NeuroNet::NeuroNet::load_model("identity.json");
    ASSERT_NO_FATAL_FAILURE(CheckIdentityModel(loaded));

    // Change only the bias element, independent of object order or number formatting.
    std::ifstream saved("identity.json");
    ASSERT_TRUE(saved);
    const std::string content{std::istreambuf_iterator<char>(saved), {}};
    auto root = JsonParser::Parse(content);
    auto& first = root.GetObject().at("layers")->GetArray().at(0);
    auto& data = first.GetObject().at("biases")->GetObject().at("data")->GetArray();
    ASSERT_EQ(data.size(), 1u);
    data.front().SetString("bad");
    std::ofstream invalid("invalid-bias.json");
    invalid << root.ToString();
    invalid.close();
    ASSERT_TRUE(invalid);

    // The pinned loader installs weights before validating the bias array.
    // A file, syntax or shape error must not satisfy this check.
    try
    {
        NeuroNet::NeuroNet::load_model("invalid-bias.json");
        FAIL() << "Accepted a nonnumeric bias";
    }
    catch (const std::runtime_error& error)
    {
        EXPECT_STREQ(error.what(), "Non-numeric bias value in layer 0");
    }

    auto recovered = NeuroNet::NeuroNet::load_model("identity.json");
    CheckIdentityModel(recovered);
}

} // namespace
