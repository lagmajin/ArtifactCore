module;

#include <cstddef>
#include <regex>
#include <string>
#include <string_view>
#include <vector>

module Data.TypeInference;

namespace ArtifactCore {
namespace {

bool isBool(std::string_view s) {
    return s == "true" || s == "false" || s == "1" || s == "0" ||
           s == "yes" || s == "no" || s == "TRUE" || s == "FALSE" ||
           s == "Yes" || s == "No";
}

bool isInt(std::string_view s) {
    if (s.empty()) return false;
    std::size_t start = 0;
    if (s[0] == '-' || s[0] == '+') start = 1;
    if (start >= s.size()) return false;
    for (std::size_t i = start; i < s.size(); ++i) {
        if (s[i] < '0' || s[i] > '9') return false;
    }
    return true;
}

bool isFloat(std::string_view s) {
    if (s.empty()) return false;
    std::size_t start = 0;
    if (s[0] == '-' || s[0] == '+') start = 1;
    if (start >= s.size()) return false;
    bool hasDot = false;
    bool hasDigit = false;
    for (std::size_t i = start; i < s.size(); ++i) {
        if (s[i] == '.') {
            if (hasDot) return false;
            hasDot = true;
        } else if (s[i] >= '0' && s[i] <= '9') {
            hasDigit = true;
        } else if (s[i] == 'e' || s[i] == 'E') {
            if (i + 1 >= s.size()) return false;
            if (s[i + 1] == '-' || s[i + 1] == '+') ++i;
            if (i + 1 >= s.size()) return false;
            for (std::size_t j = i + 1; j < s.size(); ++j) {
                if (s[j] < '0' || s[j] > '9') return false;
            }
            return hasDigit;
        } else {
            return false;
        }
    }
    return hasDigit;
}

bool isDate(std::string_view s) {
    static const std::regex dateRegex(R"(\d{4}[-/]\d{1,2}[-/]\d{1,2})");
    static const std::regex dateRegex2(R"(\d{1,2}[-/]\d{1,2}[-/]\d{4})");
    return std::regex_match(std::string(s), dateRegex) ||
           std::regex_match(std::string(s), dateRegex2);
}

bool isTime(std::string_view s) {
    static const std::regex timeRegex(R"(\d{1,2}:\d{2}(:\d{2})?(\.\d+)?)");
    return std::regex_match(std::string(s), timeRegex);
}

bool isDateTime(std::string_view s) {
    static const std::regex dtRegex(R"(\d{4}[-/]\d{1,2}[-/]\d{1,2}[T ]\d{1,2}:\d{2}(:\d{2})?(\.\d+)?)");
    return std::regex_match(std::string(s), dtRegex);
}

} // namespace

ColumnType TypeInference::inferFromValues(const std::vector<String>& values) {
    bool allBool = true;
    bool allInt = true;
    bool allFloat = true;
    bool allDate = true;
    bool allTime = true;
    bool allDateTime = true;
    bool hasValid = false;

    for (const auto& v : values) {
        if (v.isEmpty()) continue;
        const std::string_view value(v.data(), v.length());
        hasValid = true;

        if (allBool && !isBool(value)) allBool = false;
        if (allInt && !isInt(value)) allInt = false;
        if (allFloat && !isFloat(value)) allFloat = false;
        if (allDate && !isDate(value)) allDate = false;
        if (allTime && !isTime(value)) allTime = false;
        if (allDateTime && !isDateTime(value)) allDateTime = false;

        if (!allBool && !allInt && !allFloat && !allDate && !allTime && !allDateTime) {
            return ColumnType::String;
        }
    }

    if (!hasValid) return ColumnType::Unknown;
    if (allDateTime) return ColumnType::DateTime;
    if (allDate) return ColumnType::Date;
    if (allTime) return ColumnType::Time;
    if (allBool) return ColumnType::Bool;
    if (allInt) return ColumnType::Int;
    if (allFloat) return ColumnType::Float;
    return ColumnType::String;
}

} // namespace ArtifactCore
