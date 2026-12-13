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

// A preview owns its fields and routes only to local trace callbacks.
struct PreviewSession {
    std::shared_ptr<aurora::UiBindingContext> fields;
    std::shared_ptr<aurora::CommandRouter> router = std::make_shared<aurora::CommandRouter>();
    std::vector<std::string> log;
    std::function<void(const std::string&)> output;
    void note(std::string text) {
        if (log.size() == 80) log.erase(log.begin());
        log.push_back(text);
        if (output) output(text);
    }
    PreviewSession(const aurora::UiRegistry& registry, const aurora::UiNode& form, aurora::UiBindings values) {
        fields = std::make_shared<aurora::UiBindingContext>(std::move(values));
        auto target = std::make_shared<aurora::CommandTarget>();
        auto bind = [&](std::string id) {
            target->add(id, [this,id] { note("Event " + id); return true; });
        };
        auto scan = [&](auto&& self,const aurora::UiNode& n) -> void {
            for (auto& [key,kind] : registry.attributes(n.type)) {
                if (!n.has(key)) continue;
                if (kind == aurora::UiAttributeKind::Command) bind(n.attribute(key));
                if (key == "menus" || key == "actions") {
                    auto rows = aurora::parseUiRows(key,n.attribute(key));
                    if (rows) for (auto& row : *rows) bind(row[key=="menus" ? 2 : 1]);
                }
                const auto mode = registry.bindingMode(n.type,key);
                const auto value = n.attribute(key);
                if (value.starts_with("@{") || value.starts_with("${")) {
                    const std::string direction = mode == aurora::UiBindingMode::Unknown ? "proxy, unverified" :
                        mode == aurora::UiBindingMode::WriteBack && value.starts_with("@") ? "two-way" :
                        mode == aurora::UiBindingMode::Static ? "static" : "read";
                    note(n.attribute("name",n.type)+"."+key+" "+value+" ("+direction+")");
                }
            }
            for (auto& child : n.children) self(self,child);
        };
        scan(scan, form);
        router->setApplication(target);
        changed = fields->changed.connect([this](const auto& key,const auto& value){ note(key+" = "+value); });
        rejected = fields->validationFailed.connect([this](const auto& key,const auto& why){ note(key+": "+why); });
    }
    aurora::ScopedConnection changed, rejected;
    std::string report() const {
        std::string result = "Fields\n";
        for (auto& [key,value] : fields->values()) result += key+" = "+value+"\n";
        result += "\nBindings and events\n";
        for (auto& entry : log) result += entry+"\n";
        return result;
    }
};
