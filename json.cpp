#include "json.h"
#include <cerrno>
#include <cfenv>
#include <clocale>
#include <cstdlib>
#include <limits>

#ifdef __GLIBC__
#include <langinfo.h>
#endif

JsonValue JsonParser::Parse(const std::string& json_string)
{
	size_t index =0;
	SkipComment(json_string, index);
	JsonValue value = ParseValue(json_string, index);
	SkipWhitespace(json_string, index);
	if (index != json_string.size())
		ThrowError("Unexpected trailing input", json_string, index);
	return value;
}

JsonValue JsonParser::ParseValue(const std::string& json_string, size_t& index)
{
	SkipWhitespace(json_string, index);
	if (index >= json_string.size()) ThrowError("Expected a value", json_string, index);
	switch(json_string[index])
	{
		case 'n':
		{
			ParseNull(json_string, index);
			JsonValue value(JsonValueType::Null);
			return value;
		}
		case 't':
		case 'f':
		{
			JsonValue value(JsonValueType::Boolean);
			value.boolean_value = ParseBoolean(json_string, index);
			return value;
		}
		case '"':
		{
			JsonValue value(JsonValueType::String);
			value.string_value = ParseString(json_string, index);
			return value;
		}
		case '{':
		{
			JsonValue value(JsonValueType::Object);
			value.object_value = ParseObject(json_string, index);
			return value;
		}
		case '[':
		{
			JsonValue value(JsonValueType::Array);
			value.array_value = ParseArray(json_string, index);
			return value;
		}
		default:
		{
			JsonValue value(JsonValueType::Number);
			value.number_value = ParseNumber(json_string, index);
			return value;
		}
	}
}
			
void JsonParser::SkipWhitespace(const std::string& json_string, size_t& index)
{
	while(index < json_string.length() && isspace(json_string[index])){
		++index;
	}
}

void JsonParser::ParseNull(const std::string& json_string, size_t& index){
	ExpectString(json_string, index, "null");
}

bool JsonParser::ParseBoolean(const std::string& json_string, size_t& index)
{
	if (json_string[index] == 't')
	{
		ExpectString(json_string, index, "true");
		return true;
	}
	else
	{
		ExpectString(json_string, index, "false");
		return false;
	}
}

std::string JsonParser::ParseString(const std::string& json_string, size_t& index)
{
	std::string result;
	
	// Parse opening quations mark.
	ExpectChar(json_string, index, '"');

	//Parse string characters.
	while(index < json_string.length() && json_string[index] != '"')
	{
		char c = json_string[index];
		if (c == '\\')
				{
				//Parse escape sequence.
				++index;
				if(index >= json_string.length())
				{
					ThrowError("Unexpected end of character string", json_string, index);
				}
				c = json_string[index];
				switch(c)
				{
					case '"':
						result +='"';
						break;
					case '\\':
						result +='\\';
						break;
					case '/':
						result += '/';
						break;
					case 'b':
						result +='\b';
						break;
					case 'f':
						result +='\f';
						break;
					case 'n':
						result +='\n';
						break;
					case 'r':
						result += '\r';
						break;
					case 't':
						result += '\t';
						break;
					case 'u':
						{
						++index;
						if(index +4 >=json_string.length())
						{
								ThrowError("Unexpected end of string", json_string, index);
						}
						std::string hex_string = json_string.substr(index, 4);
						if (hex_string.find_first_not_of("0123456789abcdefABCDEF") != std::string::npos)
						{
								ThrowError("Invalid Unicode escape sequence", json_string, index);
						}
							int code_point = 0;
						try
						{
								size_t parsed_characters = 0;
								code_point = std::stoi(hex_string, &parsed_characters, 16);
								if (parsed_characters != hex_string.length())
								{
										ThrowError("Invalid Unicode escape sequence", json_string, index);
								}
						}
						catch (const std::invalid_argument& ex)
						{
								ThrowError("Invalid Unicode escape sequence", json_string, index);
						}
						index +=4;

							if (code_point >= 0xD800 && code_point <= 0xDBFF) {
								if (index + 6 > json_string.length() || json_string[index] != '\\' || json_string[index + 1] != 'u') {
										ThrowError("Expected low surrogate", json_string, index);
								}
								std::string low_hex = json_string.substr(index + 2, 4);
								if (low_hex.find_first_not_of("0123456789abcdefABCDEF") != std::string::npos)
								{
										ThrowError("Invalid Unicode escape sequence", json_string, index);
								}
								int low_surrogate = 0;
								try {
									size_t parsed_characters = 0;
									low_surrogate = std::stoi(low_hex, &parsed_characters, 16);
									if (parsed_characters != low_hex.length())
									{
											ThrowError("Invalid Unicode escape sequence", json_string, index);
									}
								} catch (const std::invalid_argument& ex) {
										ThrowError("Invalid Unicode escape sequence", json_string, index);
								}

								if (low_surrogate < 0xDC00 || low_surrogate > 0xDFFF) {
										ThrowError("Invalid low surrogate", json_string, index);
								}
								code_point = 0x10000 + ((code_point - 0xD800) << 10) + (low_surrogate - 0xDC00);
								index += 6;
							} else if (code_point >= 0xDC00 && code_point <= 0xDFFF) {
									ThrowError("Invalid unpaired low surrogate", json_string, index);
							}

							result += UnicodeCodePointToUtf8(code_point);
							// Decrease index by 1 so that the ++index at the end of the loop
							// places it at the next character to be parsed.
							--index;
						break;
						}
					default:
							ThrowError("Invalid escape sequence", json_string, index);
				}
			}	

		else
		{
			result += c;
		}
			
		++index;
	}			

	
	ExpectChar(json_string, index, '"');
	return result;
}

std::unordered_map<std::string, JsonValue*> JsonParser::ParseObject(const std::string& json_string, size_t& index)
{
	std::unordered_map <std::string, JsonValue*> object;
	SkipWhitespace(json_string, index);
	ExpectChar(json_string, index, '{');
	SkipWhitespace(json_string,index);

	try {
		while(index < json_string.length() && json_string[index] != '}')
		{
			std::string key = ParseString(json_string, index);
			SkipWhitespace(json_string, index);
			ExpectChar(json_string, index, ':');
			SkipWhitespace(json_string, index);

			std::unique_ptr<JsonValue> value(new JsonValue(ParseValue(json_string,index)));
			auto result = object.emplace(key, value.get());
			if (result.second)
			{
				value.release();
			}
			else
			{
				delete result.first->second;
				result.first->second = value.release();
			}

			SkipWhitespace(json_string, index);

			if (index >= json_string.size())
				ThrowError("Unexpected end of object definition, missing '}'", json_string, index);

			const char c = json_string[index];
			if (c == ',')
			{
				++index;
				SkipWhitespace(json_string, index);
				if (index < json_string.size() && json_string[index] == '}')
					ThrowError("Expected object key", json_string, index);
			}
			else if (c == '}')
				break;
			else ThrowError("Expected ',' or '}' while parsing object", json_string, index);
		}
		ExpectChar(json_string, index, '}');
	} catch (...) {
		for (auto& kv : object) {
			delete kv.second;
		}
		throw;
	}
	return object;
}

std::vector<JsonValue> JsonParser::ParseArray(const std::string& json_string, size_t& index)
{
	std::vector<JsonValue> array;
	SkipWhitespace(json_string, index);
	ExpectChar(json_string, index,'[');
	SkipWhitespace(json_string, index);
	while(index < json_string.length() && json_string[index] != ']')
	{
		JsonValue value = ParseValue(json_string, index);
		array.push_back(value);
		SkipWhitespace(json_string, index);

		if(index < json_string.length())
		{
			char c =json_string[index];
			if (c == ',')
			{
				++index;
				SkipWhitespace(json_string, index);
				if (index >= json_string.size() || json_string[index] == ']') ThrowError("Expected array value", json_string, index);
			}
			else if (c == ']')
				break;
			else ThrowError("Expected ',' or ']' while parsing arraay", json_string, index);
		}
	}
	ExpectChar(json_string, index, ']');
	return array;
}

namespace
{
// The token has already passed the JSON number grammar and converted to a
// signed maximum. Compare its magnitude with the exact binary64 midpoint.
bool AtOrAboveBinary64OverflowMidpoint(const std::string& token, size_t start,
    size_t point, size_t mantissa_end, size_t end)
{
    static constexpr char midpoint[] =
        "1797693134862315807937289714053034150799341327100378269361737789"
        "8044496829276475094664901797758720709633028641669288791094655554"
        "7851940402630657488671505820681908902000708383676273854845817711"
        "5317644757302700698555713669596228429148198608349364752927190741"
        "68444365510704342711559699508093042880177904174497792";

    if (token[start] == '-') ++start;
    const size_t first = token.find_first_not_of("0.", start);
    if (first >= mantissa_end) return false;

    // Determine the explicit exponent that would align the leading digit
    // with the midpoint. Compare exponent digits without integer overflow.
    const size_t midpoint_exponent = sizeof(midpoint) - 2;
    const size_t leading_power = first < point ? point - first - 1 : 0;
    const size_t fractional_shift = first > point ? first - point : 0;
    const size_t target_power = midpoint_exponent + fractional_shift;
    const bool target_negative = leading_power > target_power;
    const size_t target_magnitude = target_negative
        ? leading_power - target_power : target_power - leading_power;

    size_t exponent = mantissa_end;
    bool negative_exponent = false;
    if (exponent < end)
    {
        ++exponent;
        negative_exponent = token[exponent] == '-';
        if (negative_exponent || token[exponent] == '+') ++exponent;
        while (exponent < end && token[exponent] == '0') ++exponent;
    }
    if (exponent == end)
    {
        if (target_magnitude != 0) return target_negative;
    }
    else
    {
        if (negative_exponent != target_negative) return target_negative;
        const std::string target = std::to_string(target_magnitude);
        const size_t exponent_length = end - exponent;
        if (exponent_length != target.size())
            return negative_exponent ? exponent_length < target.size()
                                     : exponent_length > target.size();
        const int order = token.compare(exponent, exponent_length, target);
        if (order != 0) return negative_exponent ? order < 0 : order > 0;
    }

    // With the leading digits aligned, compare the significands. A matching
    // prefix that ends before the midpoint's last nonzero digit is smaller.
    size_t digit = first;
    for (size_t i = 0; i < sizeof(midpoint) - 1; ++i)
    {
        if (digit == point && digit < mantissa_end) ++digit;
        if (digit == mantissa_end) return false;
        if (token[digit] != midpoint[i]) return token[digit] > midpoint[i];
        ++digit;
    }
    return true;
}
}

double JsonParser::ParseNumber(const std::string& json_string, size_t& index)
{
    const size_t start = index;
    if (index < json_string.size() && json_string[index] == '-') ++index;
    if (index >= json_string.size() || !IsDigit(json_string[index]))
        ThrowError("Expected number", json_string, index);
    if (json_string[index] == '0') ++index;
    else while (index < json_string.size() && IsDigit(json_string[index])) ++index;
    const size_t point = index;
    if (index < json_string.size() && json_string[index] == '.')
    {
        ++index;
        const size_t digits = index;
        while (index < json_string.size() && IsDigit(json_string[index])) ++index;
        if (index == digits) ThrowError("Expected fractional digits", json_string, index);
    }
    const size_t mantissa_end = index;
    if (index < json_string.size() && (json_string[index] == 'e' || json_string[index] == 'E'))
    {
        ++index;
        if (index < json_string.size() && (json_string[index] == '+' || json_string[index] == '-')) ++index;
        const size_t digits = index;
        while (index < json_string.size() && IsDigit(json_string[index])) ++index;
        if (index == digits) ThrowError("Expected exponent digits", json_string, index);
    }
    std::string number = json_string.substr(start, index - start);
    if (point < mantissa_end)
    {
#ifdef __GLIBC__
        // localeconv shares mutable result storage between threads on glibc.
        const char* decimal_point = nl_langinfo(RADIXCHAR);
#else
        const char* decimal_point = std::localeconv()->decimal_point;
#endif
        if (decimal_point != nullptr && decimal_point[0] != '\0')
            number.replace(point - start, 1, decimal_point);
    }
    errno = 0;
    char* end = nullptr;
    const double value = std::strtod(number.c_str(), &end);
    const int conversion_errno = errno;
    const double max_double = std::numeric_limits<double>::max();
    if (end != number.c_str() + number.size() || !std::isfinite(value) ||
        (conversion_errno == ERANGE && (value == 0.0 || std::abs(value) == max_double)))
        ThrowError("Number out of range", json_string, index);

    // Directed rounding can clamp overflow to a signed maximum without
    // ERANGE. For binary64, compare the original locale-independent token.
    if (std::abs(value) == max_double && std::fegetround() != FE_TONEAREST)
    {
        if (std::numeric_limits<double>::radix == 2 &&
            std::numeric_limits<double>::digits == 53 &&
            std::numeric_limits<double>::max_exponent == 1024)
        {
            if (AtOrAboveBinary64OverflowMidpoint(
                    json_string, start, point, mantissa_end, index))
                ThrowError("Number out of range", json_string, index);
        }
        else if (std::numeric_limits<long double>::digits >
                 std::numeric_limits<double>::digits)
        {
            const long double wide_max = max_double;
            const long double overflow_threshold = wide_max +
                (wide_max - std::nextafter(max_double, 0.0)) / 2;
            if (std::abs(std::strtold(number.c_str(), nullptr)) >= overflow_threshold)
                ThrowError("Number out of range", json_string, index);
        }
    }
    return value;
}

void JsonParser::ThrowError(const std::string& message, const std::string& json_string, size_t index)
{
	size_t line = 1;
	size_t column = 1;
	for (size_t i = 0; i < index && i < json_string.length(); ++i)
	{
		if (json_string[i] == '\r')
		{
			++line;
			column = 1;
		}
		else if (json_string[i] == '\n')
		{
			if (i == 0 || json_string[i - 1] != '\r')
				++line;
			column = 1;
		}
		else
		{
			++column;
		}
	}
	throw JsonParseException(message, line, column);
}

bool JsonParser::IsDigit(char c)
{
	return c >='0' && c<= '9';
}

void JsonParser::ExpectChar(const std::string& json_string, size_t& index, char expected_char)
{
	if(index >= json_string.length() || json_string[index] != expected_char)
	{
		ThrowError("Unexpected character", json_string, index);
	}
	++index;
}

void JsonParser::ExpectString(const std::string& json_string, size_t& index, const std::string& expected_string)
{
	for(char c: expected_string)
	{
		if(index >= json_string.length() || json_string[index] != c)
		{
			ThrowError("Unexpected character", json_string, index);
		}
		++index;
	}
}

std::string JsonParser::UnicodeCodePointToUtf8(int code_point)
{
	if (code_point < 0 || code_point > 0x10FFFF) 
	{
    		throw JsonParseException("Invalid Unicode code point");
  	}
  	std::string result;
  	if (code_point <= 0x7F) {
    // One-byte encoding.
    		result += static_cast<char>(code_point);
  	} else if (code_point <= 0x7FF) {
    // Two-byte encoding.
    		result += static_cast<char>(0xC0 | (code_point >> 6));
    		result += static_cast<char>(0x80 | (code_point & 0x3F));
  	} else if (code_point <= 0xFFFF) {
    // Three-byte encoding.
    		result += static_cast<char>(0xE0 | (code_point >> 12));
    		result += static_cast<char>(0x80 | ((code_point >> 6) & 0x3F));
    		result += static_cast<char>(0x80 | (code_point & 0x3F));
  	} else {
    // Four-byte encoding.
    		result += static_cast<char>(0xF0 | (code_point >> 18));
    		result += static_cast<char>(0x80 | ((code_point >> 12) & 0x3F));
    		result += static_cast<char>(0x80 | ((code_point >> 6) & 0x3F));
    		result += static_cast<char>(0x80 | (code_point & 0x3F));
  	}
  	return result;
}

void JsonParser::SkipComment(const std::string& json_string, size_t& index)
{
	while (index < json_string.size())
	{
		char c = json_string[index];
		if(c == '/' && index + 1 < json_string.size() && json_string[index +1] == '/')
		{
			while (index < json_string.size() && json_string[index] != '\n')
					++index;
		}
		else if (c == '/' && index + 1 < json_string.size() && json_string[index+1] =='*')
		{
			index +=2;
			while (index + 1 < json_string.size() && !(json_string[index] == '*' && json_string[index + 1] == '/'))
				++index;
			if (index + 1 >= json_string.size()) ThrowError("Unterminated comment", json_string, index);
			index +=2;
		}
		else break;
	}
}	
