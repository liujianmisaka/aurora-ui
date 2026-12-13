// Read plain design examples only. Neither the runtime nor the compiler uses them.
static aurora::UiBindings previewData(std::filesystem::path source) {
    source += ".preview";
    aurora::UiBindings result;
    if (std::filesystem::is_regular_file(source) && std::filesystem::file_size(source) <= 65536) {
        std::ifstream input(source);
        for (std::string line; std::getline(input, line);) {
            const auto separator = line.find('=');
            if (separator != std::string::npos && separator > 0)
                result[line.substr(0, separator)] = line.substr(separator + 1);
        }
    }
    return result;
}

// The editor viewport must never be used as the form client size.
static aurora::Size formSize(const aurora::UiNode& root, const aurora::UiBindings& data) {
    const auto dimension = [&](const char* name, float fallback) {
        auto raw = root.attribute(name);
        if (raw.size() > 3 && (raw.starts_with("${") || raw.starts_with("@{")) && raw.back() == '}') {
            auto found = data.find(raw.substr(2, raw.size() - 3));
            if (found != data.end())
                raw = found->second;
        }
        if (raw.empty())
            return fallback;
        const float value = std::stof(raw);
        if (!std::isfinite(value) || value < 1)
            throw std::runtime_error("Invalid form size");
        return value;
    };
    return {dimension("width", 640), dimension("height", 420)};
}
