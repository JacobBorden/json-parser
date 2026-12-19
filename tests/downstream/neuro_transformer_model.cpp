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

void CheckMatrix(const char* name, const Matrix::Matrix<float>& expected,
                 const Matrix::Matrix<float>& actual)
{
    SCOPED_TRACE(name);
    ASSERT_EQ(actual.rows(), expected.rows());
    ASSERT_EQ(actual.cols(), expected.cols());
    for (std::size_t row = 0; row < expected.rows(); ++row) {
        for (std::size_t col = 0; col < expected.cols(); ++col) {
            EXPECT_EQ(actual[row][col], expected[row][col]) << "row " << row << ", column " << col;
        }
    }
}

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

    // All fixture values are exact multiples of 1/16. A matching prediction
    // alone can hide a dropped or interchanged parameter.
    CheckMatrix("embedding", weights, restored.get_embedding_layer().get_weights());
    ASSERT_EQ(restored.get_encoder_layers().size(), 1u);
    const auto& loaded = restored.get_encoder_layers().front();
    const auto& loaded_attention = loaded.get_multi_head_attention_module();
    CheckMatrix("mha_Wq", attention.get_wq(), loaded_attention.get_wq());
    CheckMatrix("mha_Wk", attention.get_wk(), loaded_attention.get_wk());
    CheckMatrix("mha_Wv", attention.get_wv(), loaded_attention.get_wv());
    CheckMatrix("mha_Wo", attention.get_wo(), loaded_attention.get_wo());
    const auto& loaded_ffn = loaded.get_ffn_module();
    CheckMatrix("ffn_W1", ffn.get_W1(), loaded_ffn.get_W1());
    CheckMatrix("ffn_b1", ffn.get_b1(), loaded_ffn.get_b1());
    CheckMatrix("ffn_W2", ffn.get_W2(), loaded_ffn.get_W2());
    CheckMatrix("ffn_b2", ffn.get_b2(), loaded_ffn.get_b2());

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
