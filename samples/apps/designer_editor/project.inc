namespace project {
namespace fs = std::filesystem;
using std::string;

string text(const File &path) {
    const auto bytes = path.u8string();
    return {bytes.begin(), bytes.end()};
}
File pathOf(const string &s) {
    return File(std::u8string(s.begin(), s.end()));
}
void check(bool valid, const string &reason) {
    if (!valid)
        throw std::runtime_error(reason);
}
void plain(const File &p) {
    auto attr = GetFileAttributesW(p.c_str());
    check(attr == INVALID_FILE_ATTRIBUTES || !(attr & FILE_ATTRIBUTE_REPARSE_POINT), "Linked path: " + text(p));
}
File uniquePath(const File &dir) {
    return dir / std::format("aurora-{}-{}.tmp", GetCurrentProcessId(),
                             std::chrono::steady_clock::now().time_since_epoch().count());
}
void write(const File &dest, const string &data, bool replace = false) {
    plain(dest);
    auto tmp = uniquePath(dest.parent_path());
    std::ofstream out(tmp, std::ios::binary);
    out << data;
    out.close();
    if (!out || !MoveFileExW(tmp.c_str(), dest.c_str(),
                             MOVEFILE_WRITE_THROUGH | (replace ? MOVEFILE_REPLACE_EXISTING : 0))) {
        std::error_code ec;
        fs::remove(tmp, ec);
        throw std::runtime_error("Cannot save " + text(dest));
    }
}
bool valid(const string &name) {
    static const std::regex format("^(forms/[A-Za-z][A-Za-z0-9_-]*[.]aurora[.]ui|images/"
                                   "[A-Za-z][A-Za-z0-9_-]*[.](png|bmp|jpg|jpeg|ico))$");
    static const std::regex reserved("^(con|prn|aux|nul|com[1-9]|lpt[1-9]|endpointeditor)[.]",
                                     std::regex::icase);
    return std::regex_match(name, format) && !std::regex_search(name.substr(name.find('/') + 1), reserved);
}
struct Project {
    File root;
    std::optional<string> baseline;
    std::vector<string> entries;
    File index() const { return root / "aurora.resources"; }
    static Project open(File path) {
        Project p;
        p.root = fs::absolute(path).lexically_normal();
        check(fs::is_regular_file(p.root / "aurora-app.json"), "Select a project containing aurora-app.json");
        plain(p.index());
        p.baseline = diskBytes(p.index());
        std::set<string> seen;
        std::istringstream in(p.baseline.value_or(""));
        for (string line; std::getline(in, line);) {
            if (line.ends_with('\r'))
                line.pop_back();
            if (line.empty() || line.front() == '#')
                continue;
            check(valid(line), "Invalid entry: " + line);
            auto file = p.root / line;
            plain(file.parent_path());
            plain(file);
            string key = line;
            std::ranges::transform(key, key.begin(), [](unsigned char c) { return char(std::tolower(c)); });
            check(seen.insert(key).second && !fs::exists(p.root / file.filename()),
                  "Duplicate resource: " + line);
            p.entries.push_back(line);
        }
        return p;
    }
    std::vector<File> fixedForms() const {
        std::vector<File> result;
        for (auto &dir : {root, root / "forms"}) {
            if (dir != root && baseline)
                continue;
            plain(dir);
            if (fs::is_directory(dir))
                for (auto &f : fs::directory_iterator(dir))
                    if (f.is_regular_file() && text(f.path().filename()).ends_with(".aurora.ui")) {
                        plain(f.path());
                        result.push_back(f.path());
                    }
        }
        return result;
    }
    // Legacy projects keep all hand-maintained lists. Preview never executes CMake.
    string migration() const {
        string proposal = "Preview only. Keep original project. Copy forms into a fresh managed template, then "
                          "port commands.\n";
        for (auto &f : fixedForms())
            proposal += "forms/" + text(f.filename()) + "\n";
        return proposal;
    }
    // Remove only detaches from the index. Rename includes the optional preview sidecar.
    void change(string old, string next, const string &contents = {}, bool attach = false) {
        check(baseline.has_value(), "Read-only legacy inventory. Use Migration.");
        plain(index());
        check(diskBytes(index()) == baseline, "Index changed externally. Reopen project.");
        auto updated = entries;
        if (!old.empty()) {
            check(valid(old) && std::erase(updated, old) == 1, "Select a managed resource");
            plain((root / old).parent_path());
            plain(root / old);
        }
        if (!next.empty()) {
            check(valid(next),
                  "Use an ASCII name, starting with a letter. Supported: forms, PNG, BMP, JPEG, ICO");
            const File target = root / next;
            plain(target.parent_path());
            plain(target);
            check(!fs::exists(root / target.filename()), "Template name already in use");
            check(attach ? old.empty() && fs::is_regular_file(target) : !fs::exists(target),
                  attach ? "Select a file in forms or images" : "Name already in use");
            for (auto &item : entries)
                check(_stricmp(item.c_str(), next.c_str()) != 0, "Duplicate name");
            if (old.empty())
                updated.push_back(next);
            else {
                check((root / old).parent_path() == target.parent_path() &&
                          target.extension() == File(old).extension(),
                      "Keep resource type");
                updated = entries;
                *std::ranges::find(updated, old) = next;
            }
        }
        string data = "# Aurora application resources\n";
        for (auto &item : updated)
            data += item + "\n";
        bool moved = false, sidecar = false;
        const auto dest = root / next, src = root / old;
        try {
            if (!next.empty() && !attach) {
                fs::create_directories(dest.parent_path());
                if (old.empty())
                    write(dest, contents);
                else
                    check(MoveFileW(src.c_str(), dest.c_str()) != 0, "Rename failed");
                moved = true;
                if (!old.empty() && fs::exists(root / (old + ".preview"))) {
                    check(MoveFileW((root / (old + ".preview")).c_str(),
                                    (root / (next + ".preview")).c_str()) != 0,
                          "Preview rename failed");
                    sidecar = true;
                }
            }
            check(diskBytes(index()) == baseline, "Index changed externally");
            write(index(), data, true);
        } catch (...) {
            if (sidecar)
                MoveFileW((root / (next + ".preview")).c_str(), (root / (old + ".preview")).c_str());
            if (moved && !old.empty())
                MoveFileW(dest.c_str(), src.c_str());
            if (moved && old.empty())
                DeleteFileW(dest.c_str());
            throw;
        }
        entries = std::move(updated);
        baseline = std::move(data);
    }
};
struct Recents {
    File file;
    std::vector<File> items;
    explicit Recents(File data) {
        if (data.empty())
            return;
        file = data / "AuroraDesigner" / "projects.txt";
        std::ifstream in(file);
        for (string line; items.size() < 8 && std::getline(in, line);)
            if (!line.empty())
                items.push_back(pathOf(line));
    }
    void remember(const File &path) {
        std::erase(items, path);
        items.insert(items.begin(), path);
        if (items.size() > 8)
            items.resize(8);
        if (file.empty())
            return;
        fs::create_directories(file.parent_path());
        string data;
        for (auto &p : items)
            data += text(p) + "\n";
        write(file, data, true);
    }
};
} // namespace project
