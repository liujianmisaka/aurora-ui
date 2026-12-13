// Aurora UI: INI-backed settings persistence.
module aurora.core;

import std;

namespace aurora {

namespace {

std::string_view trim(std::string_view text) {
    while (!text.empty() && std::isspace(static_cast<unsigned char>(text.front())) != 0) {
        text.remove_prefix(1);
    }
    while (!text.empty() && std::isspace(static_cast<unsigned char>(text.back())) != 0) {
        text.remove_suffix(1);
    }
    return text;
}

}  // namespace

Settings::Settings(std::filesystem::path file) : file_(std::move(file)) {
    if (file_.has_parent_path()) {
        std::error_code error;
        std::filesystem::create_directories(file_.parent_path(), error);
    }
    reload();
}

void Settings::reload() {
    values_.clear();
    if (file_.empty()) {
        return;
    }
    std::ifstream stream(file_, std::ios::binary);
    if (!stream) {
        return;
    }
    std::string line;
    bool in_section = false;
    while (std::getline(stream, line)) {
        const std::string_view trimmed = trim(line);
        if (trimmed.empty() || trimmed.front() == ';' || trimmed.front() == '#') {
            continue;
        }
        if (trimmed.front() == '[') {
            const std::size_t close = trimmed.find(']');
            in_section = close != std::string_view::npos &&
                         trimmed.substr(1, close - 1) == "aurora";
            continue;
        }
        if (!in_section) {
            continue;
        }
        const std::size_t separator = trimmed.find('=');
        if (separator == std::string_view::npos) {
            continue;
        }
        values_[std::string(trim(trimmed.substr(0, separator)))] =
            std::string(trim(trimmed.substr(separator + 1)));
    }
}

std::string Settings::value(std::string_view key, std::string_view fallback) const {
    const auto iterator = values_.find(std::string(key));
    return iterator != values_.end() ? iterator->second : std::string(fallback);
}

int Settings::intValue(std::string_view key, int fallback) const {
    const std::string text = value(key);
    if (text.empty()) {
        return fallback;
    }
    try {
        std::size_t consumed = 0;
        const int parsed = std::stoi(text, &consumed);
        return consumed == text.size() ? parsed : fallback;
    } catch (...) {
        return fallback;
    }
}

bool Settings::boolValue(std::string_view key, bool fallback) const {
    const std::string text = value(key);
    if (text.empty()) {
        return fallback;
    }
    return text == "1" || text == "true" || text == "yes" || text == "on";
}

void Settings::setValue(std::string_view key, std::string_view value) {
    values_[std::string(key)] = std::string(value);
}

void Settings::setIntValue(std::string_view key, int value) {
    setValue(key, std::to_string(value));
}

void Settings::setBoolValue(std::string_view key, bool value) {
    setValue(key, value ? "1" : "0");
}

void Settings::remove(std::string_view key) {
    values_.erase(std::string(key));
}

Status Settings::sync() {
    if (file_.empty()) {
        return std::unexpected(Error::make(ErrorCode::Io, "settings: empty file path"));
    }
    if (file_.has_parent_path()) {
        std::error_code error;
        std::filesystem::create_directories(file_.parent_path(), error);
    }
    std::ofstream stream(file_, std::ios::binary | std::ios::trunc);
    if (!stream) {
        return std::unexpected(Error::make(ErrorCode::Io, "settings: cannot write file"));
    }
    stream << "[aurora]\n";
    for (const auto& [key, value] : values_) {
        stream << key << '=' << value << '\n';
    }
    stream.close();
    if (!stream) {
        return std::unexpected(Error::make(ErrorCode::Io, "settings: write failed"));
    }
    return {};
}

}  // namespace aurora

