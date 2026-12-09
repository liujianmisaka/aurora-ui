// Aurora UI public partition: lightweight runtime translation.
export module aurora.core:i18n;

import std;
import :core;

export {
// ===== i18n/translator.hpp =====
namespace aurora {

// Simple key-based translation catalog. Lookup falls back to the key itself,
// then to the language catalog, so missing translations never throw.
class Translator {
public:
    void setLanguage(std::string language);
    [[nodiscard]] const std::string& language() const noexcept { return language_; }

    void addCatalog(std::string language, std::unordered_map<std::string, std::string> messages);

    Status loadCatalogFromString(std::string language, std::string_view text);

    Status loadCatalogFromFile(const std::filesystem::path& file);

    [[nodiscard]] std::string translate(std::string_view key) const;

    void clear();

private:
    std::string language_ = "en";
    std::unordered_map<std::string, std::unordered_map<std::string, std::string>> catalogs_;
};

[[nodiscard]] Translator& translator();

[[nodiscard]] std::string tr(std::string_view key);

}  // namespace aurora
}  // export

