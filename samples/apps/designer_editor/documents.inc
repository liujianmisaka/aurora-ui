// Keep the raw disk baseline separate from canonical undo snapshots (comments and CRLF).
using File = std::filesystem::path;
std::optional<std::string> diskBytes(const File& path) {
    if (path.empty() || !std::filesystem::exists(path))
        return {};
    std::ifstream in(path, std::ios::binary);
    if (!in)
        throw std::runtime_error("Cannot read " + path.string());
    std::string text{std::istreambuf_iterator<char>(in), {}};
    if (in.bad())
        throw std::runtime_error("Read failed for " + path.string());
    return text;
}

bool sameFile(const File& a, const File& b) {
    if (a.empty() || b.empty())
        return false;
    std::error_code ec;
    if (std::filesystem::equivalent(a, b, ec))
        return true;
    return std::filesystem::weakly_canonical(std::filesystem::absolute(a)) ==
           std::filesystem::weakly_canonical(std::filesystem::absolute(b));
}

struct FormTab {
    File path;
    std::string title;
    std::optional<std::string> disk;
    std::string saved;
    std::optional<aurora::UiDesigner> parked;
    SelectionHistory history;
    NodePath selected;
    std::string examples;

    FormTab(File file, std::string label, std::optional<std::string> source, const aurora::UiDesigner& model)
        : path(std::move(file)), title(std::move(label)), disk(std::move(source)),
          saved(aurora::UiResource::serialize(model.resource().root())) {}

    bool dirty(const aurora::UiDesigner& model) const {
        return saved != aurora::UiResource::serialize(model.resource().root());
    }
};

struct FormFiles {
    std::vector<FormTab> tabs;
    int current = 0;
    aurora::UiDesigner& active;
    std::function<std::optional<File>(int)> choose;
    std::function<bool(const File&)> confirmOverwrite;
    std::string message;
    explicit FormFiles(aurora::UiDesigner& model) : active(model) {}

    FormTab& tab() { return tabs[current]; }
    aurora::UiDesigner& at(int i) { return i == current ? active : *tabs[i].parked; }
    int find(const File& path) const {
        for (int i = 0; i < static_cast<int>(tabs.size()); ++i)
            if (sameFile(path, tabs[i].path))
                return i;
        return -1;
    }
    bool anyDirty() {
        for (int i = 0; i < static_cast<int>(tabs.size()); ++i)
            if (tabs[i].dirty(at(i)))
                return true;
        return false;
    }
    void activate(int index, DesignerCanvas& canvas) {
        if (index == current)
            return;
        canvas.cancelInteraction();
        canvas.leaveRunMode();
        tab().parked.emplace(std::move(active));
        tab().selected = canvas.selection();
        tab().history = std::move(canvas.history);
        current = index;
        active = std::move(*tab().parked);
        tab().parked.reset();
        canvas.history = std::move(tab().history);
    }
    bool save(int i, bool as = false) {
        auto& doc = tabs[i];
        auto& model = at(i);
        try {
            File path = doc.path;
            if (as || path.empty()) {
                auto chosen = choose(i);
                if (!chosen) {
                    message = "Save cancelled. Kept draft.";
                    return false;
                }
                path = *chosen;
            }
            const auto owner = find(path);
            if (owner >= 0 && owner != i) {
                message = "Already open in another tab";
                return false;
            }
            auto bytes = diskBytes(path);
            const bool same = sameFile(doc.path, path);
            if ((same && bytes != doc.disk) || (!same && bytes)) {
                if (!confirmOverwrite(path)) {
                    message = "Disk changed. Draft kept. Use Save As or Reload.";
                    return false;
                }
                if (diskBytes(path) != bytes) {
                    message = "File changed again. Save cancelled.";
                    return false;
                }
            } else if (same && bytes && !doc.dirty(model)) {
                message = "Unchanged: " + doc.title;
                return true;
            }
            if (auto result = model.save(path); !result) {
                message = result.error().message;
                return false;
            }
            doc.path = path;
            doc.title = path.filename().string();
            doc.saved = aurora::UiResource::serialize(model.resource().root());
            doc.disk = doc.saved;
            message = "Saved " + doc.title;
            return true;
        } catch (const std::exception& ex) {
            message = ex.what();
            return false;
        }
    }
    bool saveAll() {
        std::string done;
        for (int i = 0; i < static_cast<int>(tabs.size()); ++i) {
            if (!save(i)) {
                std::string rest;
                for (auto j = i + 1; j < static_cast<int>(tabs.size()); ++j)
                    rest += " " + tabs[j].title;
                message = tabs[i].title + " — " + message + " | Done:" + done + " | Pending:" + rest;
                return false;
            }
            done += " " + tabs[i].title;
        }
        message = "Saved or unchanged:" + done;
        return true;
    }
};
