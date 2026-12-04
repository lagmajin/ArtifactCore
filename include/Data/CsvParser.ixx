module;

#include <string>
#include <string_view>
#include <vector>
#include <filesystem>

export module Data.CsvParser;

import Core.ArtifactString;

export namespace ArtifactCore {

enum class CsvParseError {
    None,
    FileNotFound,
    FileReadError,
    EmptyFile,
    EncodingError,
    MalformedRow,
    InconsistentColumnCount
};

inline const char* csvParseErrorToString(CsvParseError err) {
    switch (err) {
    case CsvParseError::None: return "None";
    case CsvParseError::FileNotFound: return "FileNotFound";
    case CsvParseError::FileReadError: return "FileReadError";
    case CsvParseError::EmptyFile: return "EmptyFile";
    case CsvParseError::EncodingError: return "EncodingError";
    case CsvParseError::MalformedRow: return "MalformedRow";
    case CsvParseError::InconsistentColumnCount: return "InconsistentColumnCount";
    }
    return "Unknown";
}

enum class CsvDelimiter {
    Comma,
    Semicolon,
    Tab,
    Pipe,
    Auto
};

inline char csvDelimiterToChar(CsvDelimiter d) {
    switch (d) {
    case CsvDelimiter::Comma: return ',';
    case CsvDelimiter::Semicolon: return ';';
    case CsvDelimiter::Tab: return '\t';
    case CsvDelimiter::Pipe: return '|';
    case CsvDelimiter::Auto: return ',';
    }
    return ',';
}

struct CsvParseOptions {
    CsvDelimiter delimiter = CsvDelimiter::Auto;
    bool hasHeader = true;
    bool trimWhitespace = true;
    bool skipEmptyRows = true;
    char quoteChar = '"';
    char escapeChar = '\0';
};

struct CsvParseResult {
    std::vector<std::vector<String>> rows;
    std::vector<String> headers;
    CsvParseError error = CsvParseError::None;
    std::string errorMessage;
    int rowCount = 0;
    int columnCount = 0;

    bool ok() const { return error == CsvParseError::None; }
};

class CsvParser {
public:
    static CsvParseResult parseFile(const std::filesystem::path& path,
                                    const CsvParseOptions& options = CsvParseOptions());
    static CsvParseResult parseString(std::string_view input,
                                      const CsvParseOptions& options = CsvParseOptions());
    static char detectDelimiter(std::string_view input);

private:
    static std::vector<std::vector<std::string>> parseRows(
        std::string_view input, char delimiter, const CsvParseOptions& options);
};

} // namespace ArtifactCore
