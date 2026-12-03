#include "transformer/transformer_model.h"

#include <gtest/gtest.h>
#include <clocale>

#include <fstream>
#include <iterator>
#include <stdexcept>
#include <string>

namespace {

using NeuroNet::Transformer::TransformerModel;
constexpr char model_path[] = "transformer-fixture.json";

class TransformerNumericLocale : public testing::TestWithParam<const char*> {};

TEST_P(TransformerNumericLocale, RoundTripsWeightsAndPrediction)
{
    const char* current_locale = std::setlocale(LC_NUMERIC, nullptr);
    ASSERT_NE(current_locale, nullptr);
    struct RestoreNumericLocale {
        std::string name;
        ~RestoreNumericLocale() { std::setlocale(LC_NUMERIC, name.c_str()); }
    } restore{current_locale};

    const bool comma_decimal = std::string(GetParam()) == "de_DE";
    const char* active_locale = std::setlocale(LC_NUMERIC, comma_decimal ? "de_DE.utf8" : "C");
    if (active_locale == nullptr && comma_decimal)
        active_locale = std::setlocale(LC_NUMERIC, "de_DE.UTF-8");
    ASSERT_NE(active_locale, nullptr);
    const std::string locale_name(active_locale);
    ASSERT_STREQ(std::localeconv()->decimal_point, comma_decimal ? "," : ".");

    TransformerModel original(4, 4, 4, 1, 2, 8, 0, 0, 0.125f);
    auto fixed_weights = [](std::size_t rows, std::size_t cols, std::size_t offset) {
        Matrix::Matrix<float> weights(rows, cols);
        for (std::size_t row = 0; row < rows; ++row) {
            for (std::size_t col = 0; col < cols; ++col) {
                const auto n = (row * cols + col + offset) % 9;
                weights[row][col] = static_cast<float>(n) / 16 - 0.25f;
            }
        }
        return weights;
    };
    const auto weights = fixed_weights(4, 4, 0);
    original.get_embedding_layer().set_weights(weights);
    auto& layer = original.get_encoder_layers().front();
    auto& attention = layer.get_multi_head_attention_module();
    attention.set_wq(fixed_weights(4, 4, 1));
    attention.set_wk(fixed_weights(4, 4, 2));
    attention.set_wv(fixed_weights(4, 4, 3));
    attention.set_wo(fixed_weights(4, 4, 4));
    auto& ffn = layer.get_ffn_module();
    ffn.set_W1(fixed_weights(4, 8, 5));
    ffn.set_b1(fixed_weights(1, 8, 6));
    ffn.set_W2(fixed_weights(8, 4, 7));
    ffn.set_b2(fixed_weights(1, 4, 8));

    Matrix::Matrix<float> tokens(1, 2);
    tokens[0][0] = 1;
    tokens[0][1] = 2;
    const auto expected = original.forward(tokens);

    ASSERT_TRUE(original.save_model(model_path));
    auto restored = TransformerModel::load_model(model_path);
    EXPECT_EQ(restored.get_vocab_size(), 4);
    EXPECT_EQ(restored.get_num_encoder_layers(), 1);
    EXPECT_FLOAT_EQ(restored.get_layer_norm_epsilon(), 0.125f);

    const auto& embedding = restored.get_embedding_layer().get_weights();
    ASSERT_EQ(embedding.rows(), 4u);
    ASSERT_EQ(embedding.cols(), 4u);
    for (std::size_t row = 0; row < 4; ++row) {
        for (std::size_t col = 0; col < 4; ++col) {
            EXPECT_FLOAT_EQ(embedding[row][col], weights[row][col]);
        }
    }

    const auto actual = restored.forward(tokens);
    ASSERT_EQ(actual.rows(), expected.rows());
    ASSERT_EQ(actual.cols(), expected.cols());
    for (std::size_t row = 0; row < actual.rows(); ++row) {
        for (std::size_t col = 0; col < actual.cols(); ++col) {
            EXPECT_NEAR(actual[row][col], expected[row][col], 1e-4f);
        }
    }
    EXPECT_EQ(locale_name, std::setlocale(LC_NUMERIC, nullptr));
}

INSTANTIATE_TEST_SUITE_P(NumericLocales, TransformerNumericLocale, testing::Values("C", "de_DE"));

TEST(TransformerPersistence, RejectsMissingLayerMatrixAfterParsing)
{
    TransformerModel model(4, 4, 4, 1, 2, 8);
    ASSERT_TRUE(model.save_model(model_path));
    std::string json;
    {
        std::ifstream file(model_path);
        ASSERT_TRUE(file);
        json.assign(std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>());
    }
    const auto key = json.find("\"ffn_b2\"");
    ASSERT_NE(key, std::string::npos);
    json.replace(key, sizeof("\"ffn_b2\"") - 1, "\"extra_matrix\"");
    {
        std::ofstream file(model_path);
        ASSERT_TRUE(file << json);
    }

    try {
        TransformerModel::load_model(model_path);
        FAIL() << "Expected a missing matrix error";
    } catch (const std::runtime_error& error) {
        EXPECT_EQ(std::string(error.what()), "Missing matrix 'ffn_b2' in encoder layer 0");
    }
}

TEST(TransformerPersistence, FailedSaveReleasesNestedValues)
{
    TransformerModel model(4, 4, 4, 1, 2, 8);
    EXPECT_FALSE(model.save_model("missing-directory/model.json"));
}

} // namespace
