module;

#include <cstddef>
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

// Hand-scanned equivalents of the former std::regex full matches:
//   date:     \d{4}[-/]\d{1,2}[-/]\d{1,2} | \d{1,2}[-/]\d{1,2}[-/]\d{4}
//   time:     \d{1,2}:\d{2}(:\d{2})?(\.\d+)?
//   datetime: \d{4}[-/]\d{1,2}[-/]\d{1,2}[T ]<time>
// Digit counts and separators are checked exactly as the regexes did; no
// range validation happens (month 13 still counts as a date).

bool isDigitChar(const char c) { return c >= '0' && c <= '9'; }

// Consumes between minCount and maxCount digits. Fails when fewer than
// minCount digits are present, or when another digit follows maxCount
// digits (the regex would then demand a separator or end-of-input and
// fail at the same position).
bool takeDigits(std::string_view& s, const std::size_t minCount,
                const std::size_t maxCount) {
    std::size_t count = 0;
    while (count < maxCount && !s.empty() && isDigitChar(s.front())) {
        s.remove_prefix(1);
        ++count;
    }
    if (count < minCount) return false;
    if (!s.empty() && isDigitChar(s.front())) return false;
    return true;
}

bool takeChar(std::string_view& s, const char expected) {
    if (s.empty() || s.front() != expected) return false;
    s.remove_prefix(1);
    return true;
}

bool takeSeparator(std::string_view& s) {
    if (s.empty() || (s.front() != '-' && s.front() != '/')) return false;
    s.remove_prefix(1);
    return true;
}

bool consumeYearFirstDate(std::string_view& s) {
    return takeDigits(s, 4, 4) && takeSeparator(s) && takeDigits(s, 1, 2) &&
           takeSeparator(s) && takeDigits(s, 1, 2);
}

bool isDate(std::string_view s) {
    std::string_view rest = s;
    if (consumeYearFirstDate(rest) && rest.empty()) return true;
    rest = s;
    return takeDigits(rest, 1, 2) && takeSeparator(rest) &&
           takeDigits(rest, 1, 2) && takeSeparator(rest) &&
           takeDigits(rest, 4, 4) && rest.empty();
}

bool isTime(std::string_view s) {
    std::string_view rest = s;
    if (!takeDigits(rest, 1, 2) || !takeChar(rest, ':') ||
        !takeDigits(rest, 2, 2)) {
        return false;
    }
    if (!rest.empty() && rest.front() == ':') {
        rest.remove_prefix(1);
        if (!takeDigits(rest, 2, 2)) return false;
    }
    if (!rest.empty() && rest.front() == '.') {
        rest.remove_prefix(1);
        if (!takeDigits(rest, 1, std::string_view::npos)) return false;
    }
    return rest.empty();
}

bool isDateTime(std::string_view s) {
    std::string_view rest = s;
    if (!consumeYearFirstDate(rest)) return false;
    if (rest.empty() || (rest.front() != 'T' && rest.front() != ' ')) {
        return false;
    }
    rest.remove_prefix(1);
    return isTime(rest);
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
