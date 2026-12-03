#include "vocabulary.h"

#include <clocale>
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <string>
#include <vector>

namespace {

std::string VocabularyJson(const std::string& metadata, bool include_special_tokens = true)
{
    std::string json = R"({"word_to_token":{"<unk>":0,"<pad>":1,"hello":2.5e1},
        "token_to_word":{"0":"<unk>","1":"<pad>","25":"hello"},
        "config":{"max_sequence_length":3.2e1})";
    if (include_special_tokens) {
        json += R"(,"special_tokens":{"unknown_token":"<unk>","padding_token":"<pad>"})";
    }
    return json + R"(,"metadata":{"nested":[{"number":)" + metadata + "}]}}";
}

bool WriteFixture(const std::string& json)
{
    std::ofstream file("vocabulary-fixture.json");
    file << json;
    file.close();
    return static_cast<bool>(file);
}

bool CheckVocabulary(const NeuroNet::Vocabulary& vocabulary)
{
    return vocabulary.get_token_id("HELLO") == 25 &&
           vocabulary.get_word(25) == "hello" &&
           vocabulary.get_unknown_token_id() == 0 &&
           vocabulary.get_padding_token_id() == 1 &&
           vocabulary.get_max_sequence_length() == 32 &&
           vocabulary.tokenize_sequence("Hello missing") == std::vector<int>{25, 0};
}

} // namespace

int main()
{
    if (!std::setlocale(LC_NUMERIC, "C")) {
        return 2;
    }

    int passed = 0;
    int checks = 0;
    const auto check = [&](bool ok, const char* description) {
        ++checks;
        if (ok) {
            ++passed;
        } else {
            std::cerr << "FAIL: " << description << '\n';
        }
    };

    NeuroNet::Vocabulary vocabulary;
    const auto load = [&](const std::string& json) {
        if (!WriteFixture(json)) {
            std::cerr << "Could not write vocabulary-fixture.json\n";
            std::exit(2);
        }
        return vocabulary.load_from_json("vocabulary-fixture.json");
    };

    check(load(VocabularyJson("0")) && CheckVocabulary(vocabulary),
          "C locale maps decimal-exponent token IDs and sequence length");
    check(load(VocabularyJson("5e-324")) && CheckVocabulary(vocabulary),
          "nested minimum subnormal permits loading the vocabulary");
    check(!load(VocabularyJson("1e309")) && CheckVocabulary(vocabulary),
          "numeric overflow reaches the loader's parse-error path");
    check(!load(VocabularyJson("2e-325")) && CheckVocabulary(vocabulary),
          "numeric underflow to zero reaches the loader's parse-error path");
    check(!load(VocabularyJson("1e")) && CheckVocabulary(vocabulary),
          "invalid exponent reaches the loader's parse-error path");
    check(!load(VocabularyJson("0", false)),
          "missing mandatory special tokens reaches the post-parse early return");
    check(load(VocabularyJson("0")) && CheckVocabulary(vocabulary),
          "successful reload after post-parse early return");

    if (!std::setlocale(LC_NUMERIC, "de_DE.utf8") &&
        !std::setlocale(LC_NUMERIC, "de_DE.UTF-8")) {
        std::cerr << "German UTF-8 numeric locale is required\n";
        return 2;
    }
    const std::string active_locale = std::setlocale(LC_NUMERIC, nullptr);
    check(load(VocabularyJson("0")) && CheckVocabulary(vocabulary),
          "comma locale maps decimal-exponent token IDs and sequence length");
    check(active_locale == std::setlocale(LC_NUMERIC, nullptr),
          "loader preserves the selected numeric locale");

    std::cout << passed << '/' << checks << " vocabulary checks passed\n";
    return passed == checks ? 0 : 1;
}
