#include "optimization/genetic_algorithm.h"
#include <gtest/gtest.h>
#include <clocale>
#include <cstdlib>
#include <fstream>
#include <iterator>
#include <string>
#include <vector>

namespace {

TEST(NeuroMetrics, ReloadEmbeddedModel)
{
    // The runner starts a separate process for each numeric locale.
    const char* requested = std::getenv("LC_ALL");
    ASSERT_NE(requested, nullptr);
    const std::string locale = requested;
    ASSERT_NE(std::setlocale(LC_NUMERIC, requested), nullptr);
    ASSERT_STREQ(std::localeconv()->decimal_point, locale == "C" ? "." : ",");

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
    EXPECT_EQ(locale, std::setlocale(LC_NUMERIC, nullptr));
}

} // namespace
