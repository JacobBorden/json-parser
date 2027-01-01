#include "optimization/genetic_algorithm.h"
#include <gtest/gtest.h>
#include <clocale>
#include <cstdlib>
#include <fstream>
#include <iterator>
#include <limits>
#include <string>
#include <utility>
#include <vector>

namespace {

#ifdef NEURO_METRICS_CALLER_OWNED
TEST(NeuroMetricsOwnership, CopiedGenerationBorrowsFields)
{
    JsonValue fitness;
    fitness.SetNumber(0.25);
    {
        std::vector<JsonValue> generations;
        {
            JsonValue generation(JsonValueType::Object);
            generation.InsertIntoObject("fitness", &fitness);
            generations.push_back(generation);
        }
        EXPECT_EQ(generations.front().GetObject().at("fitness"), &fitness);
    }
    EXPECT_DOUBLE_EQ(fitness.GetNumber(), 0.25);
}

TEST(NeuroMetricsOwnership, ParsedAndConstructedMapsKeepTheirOwnershipOnSwap)
{
    JsonValue field;
    field.SetNumber(0.5);
    JsonValue constructed(JsonValueType::Object);
    constructed.InsertIntoObject("fitness", &field);
    auto parsed = JsonParser::Parse(R"({"fitness":0.25})");
    auto copy = parsed;
    std::swap(constructed, parsed);
    EXPECT_EQ(parsed.GetObject().at("fitness"), &field);
    constructed.GetObject().at("fitness")->SetNumber(0.75);
    EXPECT_DOUBLE_EQ(copy.GetObject().at("fitness")->GetNumber(), 0.25);
}
#endif

class NeuroMetrics : public ::testing::Test
{
protected:
    void SetUp() override
    {
        // The runner starts a separate process for each numeric locale.
        const char* requested = std::getenv("LC_ALL");
        ASSERT_NE(requested, nullptr);
        locale = requested;
        ASSERT_NE(std::setlocale(LC_NUMERIC, requested), nullptr);
        ASSERT_STREQ(std::localeconv()->decimal_point, locale == "C" ? "." : ",");
    }

    void TearDown() override
    {
        EXPECT_EQ(locale, std::setlocale(LC_NUMERIC, nullptr));
    }

private:
    std::string locale;
};

TEST_F(NeuroMetrics, UnconfiguredModelError)
{
    NeuroNet::NeuroNet shape;
    ASSERT_EQ(shape.getLayerCount(), 0);
    Optimization::GeneticAlgorithm ga(1, 0.0, 0.0, 0, shape);
    int calls = 0;
    ga.run_evolution(0, [&](NeuroNet::NeuroNet&) {
        ++calls;
        return 1.0;
    });
    EXPECT_EQ(calls, 0);

    // Neuro has already destroyed the temporary error object and its child.
    ga.export_training_metrics_json("unconfigured.json");
    std::ifstream file("unconfigured.json");
    ASSERT_TRUE(file);
    const std::string content{std::istreambuf_iterator<char>(file), {}};
    const auto metrics = JsonParser::Parse(content);
    ASSERT_TRUE(metrics.IsObject());
    const auto& fields = metrics.GetObject();
    ASSERT_EQ(fields.at("total_generations")->type, JsonValueType::Number);
    EXPECT_EQ(fields.at("total_generations")->GetNumber(), 0.0);
    ASSERT_TRUE(fields.at("generation_data")->IsArray());
    EXPECT_TRUE(fields.at("generation_data")->GetArray().empty());
    ASSERT_EQ(fields.at("overall_best_fitness")->type, JsonValueType::Number);
    EXPECT_EQ(fields.at("overall_best_fitness")->GetNumber(), std::numeric_limits<double>::lowest());

    const auto* embedded = fields.at("best_model_architecture_params_custom_json_string");
    ASSERT_EQ(embedded->type, JsonValueType::String);
    const auto model = JsonParser::Parse(embedded->GetString());
    ASSERT_TRUE(model.IsObject());
    const auto* error = model.GetObject().at("error");
    ASSERT_EQ(error->type, JsonValueType::String);
    EXPECT_EQ(error->GetString(), "Best individual was not properly configured or found.");
}

TEST_F(NeuroMetrics, ReloadEmbeddedModel)
{
    NeuroNet::NeuroNet shape;
    shape.SetInputSize(1);
    shape.ResizeNeuroNet(1);
    ASSERT_TRUE(shape.ResizeLayer(0, 1));
    Optimization::GeneticAlgorithm ga(4, 0.0, 0.0, shape);
    ga.set_seed(42);
    // Use exactly representable parameters instead of comparing rounded random weights.
    ga.run_evolution(2, [](NeuroNet::NeuroNet& candidate) {
        auto& layer = candidate.getLayer(0);
        layer.SetActivationFunction(NeuroNet::ActivationFunctionType::None);
        EXPECT_TRUE(layer.SetWeights({1, {1.25f}}));
        EXPECT_TRUE(layer.SetBiases({1, {-0.125f}}));
        return 0.625;
    });

    ga.export_training_metrics_json("metrics.json");
    std::ifstream file("metrics.json");
    ASSERT_TRUE(file);
    const std::string content{std::istreambuf_iterator<char>(file), {}};
    const auto metrics = JsonParser::Parse(content);
    const auto& fields = metrics.GetObject();
    EXPECT_DOUBLE_EQ(fields.at("overall_best_fitness")->GetNumber(), 0.625);
    const auto& generations = fields.at("generation_data")->GetArray();
    ASSERT_EQ(generations.size(), 2u);
    for (const auto& generation : generations)
    {
        const auto& values = generation.GetObject();
        EXPECT_DOUBLE_EQ(values.at("average_fitness")->GetNumber(), 0.625);
        EXPECT_EQ(values.at("loss")->type, JsonValueType::Null);
        EXPECT_EQ(values.at("accuracy")->type, JsonValueType::Null);
    }

    std::ofstream saved("best.json");
    saved << fields.at("best_model_architecture_params_custom_json_string")->GetString();
    saved.close();
    ASSERT_TRUE(saved);
    auto model = NeuroNet::NeuroNet::load_model("best.json");
    ASSERT_EQ(model.GetInputSize(), 1);
    ASSERT_EQ(model.getLayerCount(), 1);
    const auto& layer = model.getLayer(0);
    EXPECT_EQ(layer.get_activation_type(), NeuroNet::ActivationFunctionType::None);
    EXPECT_EQ(layer.get_weights().WeightsVector, std::vector<float>{1.25f});
    EXPECT_EQ(layer.get_biases().BiasVector, std::vector<float>{-0.125f});
    Matrix::Matrix<float> input(1, 1);
    input[0][0] = 2.0f;
    ASSERT_TRUE(model.SetInput(input));
    auto output = model.GetOutput();
    ASSERT_EQ(output.rows(), 1);
    ASSERT_EQ(output.cols(), 1);
    EXPECT_FLOAT_EQ(output[0][0], 2.375f);
}

} // namespace
