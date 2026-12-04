module;

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>
#include <string_view>
#include <vector>

module Data.CsvParser;

import Container.NamedVector;

namespace ArtifactCore {

CsvParseResult CsvParser::parseFile(const std::filesystem::path& path,
                                 const CsvParseOptions& options) {
    CsvParseResult result;

    std::ifstream file(path, std::ios::binary);
    if (!file.is_open()) {
        result.error = CsvParseError::FileNotFound;
        result.errorMessage = std::string("Cannot open file: ") + path.string();
        return result;
    }

    std::string content((std::istreambuf_iterator<char>(file)),
                         std::istreambuf_iterator<char>());
    if (content.empty()) {
        result.error = CsvParseError::EmptyFile;
        result.errorMessage = "File is empty";
        return result;
    }

    return parseString(content, options);
}

CsvParseResult CsvParser::parseString(std::string_view input,
                                   const CsvParseOptions& options) {
    CsvParseResult result;

    if (input.empty()) {
        result.error = CsvParseError::EmptyFile;
        result.errorMessage = "Input is empty";
        return result;
    }

    char delim = options.delimiter == CsvDelimiter::Auto
                     ? detectDelimiter(input)
                     : csvDelimiterToChar(options.delimiter);

    std::vector<std::vector<std::string>> rawRows = parseRows(input, delim, options);

    if (rawRows.empty()) {
        result.error = CsvParseError::EmptyFile;
        result.errorMessage = "No rows found";
        return result;
    }

    if (options.skipEmptyRows) {
        rawRows.erase(
            std::remove_if(rawRows.begin(), rawRows.end(),
                           [](const std::vector<std::string>& row) {
                               return row.empty() ||
                                      (row.size() == 1 && row[0].empty());
                           }),
            rawRows.end());
    }

    if (rawRows.empty()) {
        result.error = CsvParseError::EmptyFile;
        result.errorMessage = "No data rows after filtering";
        return result;
    }

    int expectedCols = static_cast<int>(rawRows[0].size());
    for (size_t i = 1; i < rawRows.size(); ++i) {
        if (static_cast<int>(rawRows[i].size()) != expectedCols) {
            result.error = CsvParseError::InconsistentColumnCount;
            result.errorMessage =
                std::string("Row ") + std::to_string(i + 1) +
                " has " + std::to_string(rawRows[i].size()) +
                " columns, expected " + std::to_string(expectedCols);
            return result;
        }
    }

    if (options.hasHeader && !rawRows.empty()) {
        result.headers.reserve(rawRows[0].size());
        for (const auto& header : rawRows[0]) {
            result.headers.emplace_back(header);
        }
        result.rows.reserve(rawRows.size() - 1);
        for (size_t rowIndex = 1; rowIndex < rawRows.size(); ++rowIndex) {
            auto& outputRow = result.rows.emplace_back();
            outputRow.reserve(rawRows[rowIndex].size());
            for (const auto& value : rawRows[rowIndex]) {
                outputRow.emplace_back(value);
            }
        }
    } else {
        result.rows.reserve(rawRows.size());
        for (const auto& rawRow : rawRows) {
            auto& outputRow = result.rows.emplace_back();
            outputRow.reserve(rawRow.size());
            for (const auto& value : rawRow) {
                outputRow.emplace_back(value);
            }
        }
    }

    result.rowCount = static_cast<int>(result.rows.size());
    result.columnCount = result.headers.empty()
                             ? (result.rows.empty() ? 0 : static_cast<int>(result.rows[0].size()))
                             : static_cast<int>(result.headers.size());

    return result;
}

char CsvParser::detectDelimiter(std::string_view input) {
    int commaCount = 0;
    int semicolonCount = 0;
    int tabCount = 0;
    int pipeCount = 0;

    bool inQuotes = false;
    for (char c : input) {
        if (c == '"') {
            inQuotes = !inQuotes;
            continue;
        }
        if (inQuotes) continue;

        if (c == ',') ++commaCount;
        else if (c == ';') ++semicolonCount;
        else if (c == '\t') ++tabCount;
        else if (c == '|') ++pipeCount;
    }

    int maxCount = commaCount;
    char best = ',';

    if (semicolonCount > maxCount) { maxCount = semicolonCount; best = ';'; }
    if (tabCount > maxCount) { maxCount = tabCount; best = '\t'; }
    if (pipeCount > maxCount) { maxCount = pipeCount; best = '|'; }

    return best;
}

std::vector<std::vector<std::string>> CsvParser::parseRows(
    std::string_view input, char delimiter, const CsvParseOptions& options)
{
    NamedVector<std::vector<std::string>> rows;
    NamedVector<std::string> currentRow;
    std::string currentField;
    bool inQuotes = false;
    bool fieldStarted = false;

    size_t i = 0;
    const size_t len = input.size();

    auto finishField = [&]() {
        std::string field = currentField;
        if (options.trimWhitespace) {
            size_t start = field.find_first_not_of(" \t\r\n");
            size_t end = field.find_last_not_of(" \t\r\n");
            if (start == std::string::npos) {
                field = "";
            } else {
                field = field.substr(start, end - start + 1);
            }
        }
        currentRow.push_back(field);
        currentField.clear();
        fieldStarted = false;
    };

    auto finishRow = [&]() {
        if (!currentRow.empty() || fieldStarted) {
            finishField();
            rows.push_back(currentRow.toStdVector());
            currentRow.clear();
        }
    };

    while (i < len) {
        char c = input[i];

        if (inQuotes) {
            if (c == options.quoteChar) {
                if (i + 1 < len && input[i + 1] == options.quoteChar) {
                    currentField += options.quoteChar;
                    ++i;
                } else {
                    inQuotes = false;
                }
            } else if (options.escapeChar != '\0' && c == options.escapeChar) {
                if (i + 1 < len) {
                    currentField += input[i + 1];
                    ++i;
                }
            } else {
                currentField += c;
            }
        } else {
            if (c == options.quoteChar && !fieldStarted) {
                inQuotes = true;
                fieldStarted = true;
            } else if (c == delimiter) {
                finishField();
            } else if (c == '\r') {
                if (i + 1 < len && input[i + 1] == '\n') {
                    finishRow();
                    ++i;
                } else {
                    finishRow();
                }
            } else if (c == '\n') {
                finishRow();
            } else {
                currentField += c;
                fieldStarted = true;
            }
        }

        ++i;
    }

    finishRow();

    return rows.toStdVector();
}

} // namespace ArtifactCore
