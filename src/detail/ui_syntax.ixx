export module aurora.ui:ui_syntax;

import std;
import aurora.core;

export namespace aurora::detail {

inline void appendUnescaped(std::string& output, char escaped) {
    switch (escaped) {
        case 'n':
            output.push_back('\n');
            break;
        case 'r':
            output.push_back('\r');
            break;
        case 't':
            output.push_back('\t');
            break;
        default:
            output.push_back(escaped);
            break;
    }
}

inline Result<std::vector<std::string>> tokenize(std::string_view line) {
    std::vector<std::string> tokens;
    std::size_t index = 0;
    while (index < line.size()) {
        while (index < line.size() &&
               std::isspace(static_cast<unsigned char>(line[index])) != 0) {
            ++index;
        }
        if (index >= line.size()) {
            break;
        }
        if (line[index] == '"') {
            ++index;
            std::string value;
            while (index < line.size() && line[index] != '"') {
                if (line[index] == '\\' && index + 1 < line.size()) {
                    appendUnescaped(value, line[index + 1]);
                    index += 2;
                    continue;
                }
                value.push_back(line[index]);
                ++index;
            }
            if (index == line.size()) {
                return std::unexpected(Error::make(ErrorCode::InvalidFormat, "unterminated string"));
            }
            ++index;
            tokens.push_back(std::move(value));
            continue;
        }
        const std::size_t key_start = index;
        while (index < line.size() &&
               std::isspace(static_cast<unsigned char>(line[index])) == 0 &&
               line[index] != '=') {
            ++index;
        }
        if (index < line.size() && line[index] == '=') {
            std::string token = std::string(line.substr(key_start, index - key_start)) + "=";
            ++index;
            if (index < line.size() && line[index] == '"') {
                ++index;
                while (index < line.size() && line[index] != '"') {
                    if (line[index] == '\\' && index + 1 < line.size()) {
                        appendUnescaped(token, line[index + 1]);
                        index += 2;
                        continue;
                    }
                    token.push_back(line[index]);
                    ++index;
                }
                if (index == line.size()) {
                    return std::unexpected(Error::make(ErrorCode::InvalidFormat, "unterminated string"));
                }
                ++index;
            } else {
                while (index < line.size() &&
                       std::isspace(static_cast<unsigned char>(line[index])) == 0) {
                    token.push_back(line[index]);
                    ++index;
                }
            }
            tokens.push_back(std::move(token));
            continue;
        }
        tokens.emplace_back(line.substr(key_start, index - key_start));
    }
    return tokens;
}

inline bool isBinding(std::string_view value) {
    return value.size() >= 4 && (value.starts_with("@{") || value.starts_with("${")) &&
           value.ends_with('}');
}

}  // namespace aurora::detail
