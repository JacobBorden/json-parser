#include "neural_network/neuronet.h"
#include <gtest/gtest.h>
#include <clocale>
#include <cstdlib>
#include <string>
#include <vector>

namespace {

const std::vector<float> weights{0.5f, -0.25f, 1.25f};
const std::vector<float> biases{-0.125f};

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
    ASSERT_TRUE(model.LoadVocabulary("vocabulary.json"));
    CheckPredictions(model);
}

} // namespace
