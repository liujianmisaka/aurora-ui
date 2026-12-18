module;
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <roapi.h>
#include <winrt/Windows.Data.Json.h>
#include <winrt/Windows.Foundation.Collections.h>

module manager.domain;
import std;

namespace manager {
namespace {
using namespace winrt::Windows::Data::Json;
using winrt::to_hstring;
using winrt::to_string;
struct Apartment {
    HRESULT result = RoInitialize(RO_INIT_SINGLETHREADED);
    ~Apartment() {
        if (SUCCEEDED(result))
            RoUninitialize();
    }
};
void set(JsonObject& o, const wchar_t* k, const string& v) {
    o.SetNamedValue(k, JsonValue::CreateStringValue(to_hstring(v)));
}
string text(const JsonObject& o, const wchar_t* k) {
    return to_string(o.GetNamedString(k));
}
int integer(const JsonObject& o, const wchar_t* k) {
    double d = o.GetNamedNumber(k);
    require(d >= -100000 && d <= 100000 && d == static_cast<int>(d), "Bad integer");
    return static_cast<int>(d);
}
template <class Read> auto decode(const fs::path& file, Read read) {
    Apartment apartment;
    try {
        std::ifstream in(file, std::ios::binary);
        require(in.good() && fs::file_size(file) <= 16 * 1024 * 1024, "Unreadable or oversized document");
        string bytes(std::istreambuf_iterator<char>{in}, {});
        auto o = JsonObject::Parse(to_hstring(bytes));
        require(o.GetNamedNumber(L"version") == 1, "Unsupported document version");
        return read(o);
    } catch (const winrt::hresult_error&) {
        throw std::runtime_error("Invalid JSON or missing field in " + file.filename().string());
    }
}
template <class Write> void encode(const fs::path& file, Write write) {
    Apartment apartment;
    JsonObject o;
    o.SetNamedValue(L"version", JsonValue::CreateNumberValue(1));
    write(o);
    auto bytes = to_string(o.Stringify());
    require(bytes.size() <= 16 * 1024 * 1024, "Document too large");
    fs::create_directories(file.parent_path());
    auto tmp = file;
    tmp += L"." + std::to_wstring(GetCurrentProcessId()) + L".tmp";
    std::ofstream out(tmp, std::ios::binary);
    out << bytes;
    out.close();
    try {
        require(out.good(), "Could not write document");
        if (fs::exists(file)) {
            require(fs::is_regular_file(file), "Document path is occupied");
            auto backup = file;
            backup += L".bak";
            fs::copy_file(file, backup, fs::copy_options::overwrite_existing);
        }
        require(MoveFileExW(tmp.c_str(), file.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH) != 0,
                "Cannot replace " + file.filename().string());
    } catch (...) {
        DeleteFileW(tmp.c_str());
        throw;
    }
}
} // namespace
Catalog Store::load() const {
    auto file = folder / "devices.json";
    if (!fs::exists(file))
        return demo();
    return decode(file, [](const JsonObject& o) {
        Catalog c;
        for (auto v : o.GetNamedArray(L"groups")) {
            auto g = v.GetObject();
            c.groups.push_back({text(g, L"id"), text(g, L"name"), text(g, L"parent")});
        }
        for (auto v : o.GetNamedArray(L"devices")) {
            auto d = v.GetObject();
            c.devices.push_back({text(d, L"id"), text(d, L"name"), text(d, L"group"), text(d, L"type"),
                                 text(d, L"address"), text(d, L"port"), text(d, L"protocol"), text(d, L"notes"),
                                 d.GetNamedBoolean(L"enabled")});
            if (d.HasKey(L"threshold"))
                c.devices.back().threshold = integer(d, L"threshold");
        }
        c.validate();
        return c;
    });
}
void Store::save(const Catalog& c) const {
    c.validate();
    encode(folder / "devices.json", [&](JsonObject& o) {
        JsonArray groups, devices;
        for (auto& g : c.groups) {
            JsonObject v;
            set(v, L"id", g.id);
            set(v, L"name", g.name);
            set(v, L"parent", g.parent);
            groups.Append(v);
        }
        for (auto& d : c.devices) {
            JsonObject v;
            set(v, L"id", d.id);
            set(v, L"name", d.name);
            set(v, L"group", d.group);
            set(v, L"type", d.type);
            set(v, L"address", d.address);
            set(v, L"port", d.port);
            set(v, L"protocol", d.protocol);
            set(v, L"notes", d.notes);
            v.SetNamedValue(L"enabled", JsonValue::CreateBooleanValue(d.enabled));
            if (d.threshold)
                v.SetNamedValue(L"threshold", JsonValue::CreateNumberValue(*d.threshold));
            devices.Append(v);
        }
        o.SetNamedValue(L"groups", groups);
        o.SetNamedValue(L"devices", devices);
    });
}
Settings Store::preferences() const {
    auto f = folder / "settings.json";
    if (!fs::exists(f))
        return {};
    return decode(f, [](const JsonObject& o) {
        Settings s{o.GetNamedBoolean(L"auto"), o.GetNamedBoolean(L"restore"), integer(o, L"seconds"),
                   integer(o, L"threshold")};
        check(s);
        return s;
    });
}
void Store::save(const Settings& s) const {
    check(s);
    encode(folder / "settings.json", [&](JsonObject& o) {
        o.SetNamedValue(L"auto", JsonValue::CreateBooleanValue(s.automatic));
        o.SetNamedValue(L"restore", JsonValue::CreateBooleanValue(s.restore));
        o.SetNamedValue(L"seconds", JsonValue::CreateNumberValue(s.seconds));
        o.SetNamedValue(L"threshold", JsonValue::CreateNumberValue(s.threshold));
    });
}
Layout Store::layout() const {
    return decode(folder / "layout.json", [](const JsonObject& o) {
        return Layout{integer(o, L"x"), integer(o, L"y"), integer(o, L"w"),
                      integer(o, L"h"), text(o, L"left"), text(o, L"bottom"), o.HasKey(L"columns") ? text(o, L"columns") : ""};
    });
}
void Store::save(const Layout& l) const {
    encode(folder / "layout.json", [&](JsonObject& o) {
        o.SetNamedValue(L"x", JsonValue::CreateNumberValue(l.x));
        o.SetNamedValue(L"y", JsonValue::CreateNumberValue(l.y));
        o.SetNamedValue(L"w", JsonValue::CreateNumberValue(l.w));
        o.SetNamedValue(L"h", JsonValue::CreateNumberValue(l.h));
        set(o, L"left", l.left);
        set(o, L"bottom", l.bottom);
        set(o, L"columns", l.columns);
    });
}
void Store::log(const string& message) const noexcept {
    try {
        fs::create_directories(folder / "logs");
        std::ofstream(folder / "logs/events.log", std::ios::app) << std::time(nullptr) << " " << message << "\n";
    } catch (...) {
    }
}
Catalog importLegacy(const fs::path& file) {
    std::ifstream in(file);
    string line;
    require(std::getline(in, line) && line == "Aurora devices 1", "Invalid legacy header");
    Catalog c;
    while (std::getline(in, line)) {
        std::istringstream row(line);
        string enabled;
        Device d;
        row >> std::quoted(d.id) >> std::quoted(d.type) >> std::quoted(d.name) >> std::quoted(d.port) >>
            std::quoted(d.address) >> std::quoted(enabled);
        require(row && (enabled == "true" || enabled == "false"), "Invalid legacy data");
        d.enabled = enabled == "true";
        row >> std::ws;
        if (row.eof())
            d.protocol = "tcp";
        else {
            require(bool(row >> std::quoted(d.protocol)), "Invalid protocol");
            row >> std::ws;
            require(row.eof(), "Trailing data");
        }
        c.devices.push_back(d);
    }
    require(in.eof(), "Cannot read legacy data");
    c.validate();
    return c;
}
} // namespace manager
