// Aurora UI: runtime translation catalog.
module aurora;

import std;
import :internal;

namespace aurora {

namespace {

Translator g_translator;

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

void Translator::setLanguage(std::string language) {
    if (!language.empty()) {
        language_ = std::move(language);
    }
}

void Translator::addCatalog(std::string language,
                            std::unordered_map<std::string, std::string> messages) {
    catalogs_[std::move(language)] = std::move(messages);
}

Status Translator::loadCatalogFromString(std::string language, std::string_view text) {
    std::unordered_map<std::string, std::string> messages;
    std::size_t position = 0;
    while (position <= text.size()) {
        const std::size_t end = text.find('\n', position);
        const std::string_view line =
            text.substr(position, end == std::string_view::npos ? text.size() - position
                                                                : end - position);
        const std::string_view trimmed = trim(line);
        if (!trimmed.empty() && trimmed.front() != '#' && trimmed.front() != ';') {
            const std::size_t separator = trimmed.find('=');
            if (separator == std::string_view::npos) {
                return std::unexpected(
                    Error::make(ErrorCode::InvalidFormat, "i18n: expected key=value"));
            }
            messages[std::string(trim(trimmed.substr(0, separator)))] =
                std::string(trim(trimmed.substr(separator + 1)));
        }
        if (end == std::string_view::npos) {
            break;
        }
        position = end + 1;
    }
    catalogs_[std::move(language)] = std::move(messages);
    return {};
}

Status Translator::loadCatalogFromFile(const std::filesystem::path& file) {
    std::ifstream stream(file, std::ios::binary);
    if (!stream) {
        return std::unexpected(Error::make(ErrorCode::Io, "i18n: cannot open catalog"));
    }
    const std::string text((std::istreambuf_iterator<char>(stream)),
                           std::istreambuf_iterator<char>());
    std::string language = file.stem().string();
    if (language.empty()) {
        language = "en";
    }
    return loadCatalogFromString(std::move(language), text);
}

std::string Translator::translate(std::string_view key) const {
    const auto language_iterator = catalogs_.find(language_);
    if (language_iterator != catalogs_.end()) {
        const auto message_iterator = language_iterator->second.find(std::string(key));
        if (message_iterator != language_iterator->second.end()) {
            return message_iterator->second;
        }
    }
    return std::string(key);
}

void Translator::clear() {
    catalogs_.clear();
}

Translator& translator() {
    return g_translator;
}

std::string tr(std::string_view key) {
    return g_translator.translate(key);
}

}  // namespace aurora
