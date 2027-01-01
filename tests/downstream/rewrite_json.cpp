#include "json.h"
#include <clocale>
#include <iostream>
#include <iterator>
#include <string>

int main(int argc, char** argv)
{
    if (argc != 2 || !std::setlocale(LC_NUMERIC, argv[1])) {
        std::cerr << "Requested numeric locale unavailable\n";
        return 2;
    }
    const std::string separator = std::string(argv[1]) == "C" ? "." : ",";
    if (std::localeconv()->decimal_point != separator) {
        std::cerr << "Unexpected decimal separator for " << argv[1] << '\n';
        return 2;
    }
    const std::string input{std::istreambuf_iterator<char>(std::cin), {}};
    try {
        std::cout << JsonParser::Parse(input).ToString() << std::endl;
    } catch (const JsonParseException& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
    return std::cout ? 0 : 1;
}
