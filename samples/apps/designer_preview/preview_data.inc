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
