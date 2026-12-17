module manager.workspace;
import std;
import aurora.core;
import aurora.ui;
import device.app;
import manager.domain;
import manager.directory;

namespace manager {
void Workspace::dialog(string name, bool create) {
    const bool deviceForm = name == "device", groupForm = name == "group";
    auto parent = group == "-" ? "" : group;
    auto id = create ? catalog.nextId() : (deviceForm ? selected : group);
    Row initial{{"error", ""}};
    std::vector<string> batch;
    if (name == "batch") {
        for (int i = 0; i < model->rowCount(); ++i)
            batch.push_back(model->rowKey(i).value());
        require(!batch.empty(), "No devices in scope");
        initial["limit"] = std::to_string(prefs.threshold);
        initial["inherit"] = "false";
        initial["scope"] = std::format("{} devices in scope   /   Global default {}%", batch.size(), prefs.threshold);
        initial["result"] = "Preview to see the expected alarm count.";
    }
    if (deviceForm) {
        auto d = create ? Device{id, "", parent, "plc", "", "502", "tcp", ""} : *catalog.device(id);
        parent = d.group;
        initial.insert({{"name", d.name},
                        {"kind", d.type},
                        {"address", d.address},
                        {"port", d.port},
                        {"enabled", d.enabled ? "true" : "false"},
                        {"protocol", d.protocol},
                        {"notes", d.notes}});
    } else if (groupForm) {
        if (!create)
            parent = catalog.group(id)->parent;
        initial["name"] = create ? "" : catalog.group(id)->name;
    } else if (name == "settings") {
        initial.insert({{"auto", prefs.automatic ? "true" : "false"},
                        {"restore", prefs.restore ? "true" : "false"},
                        {"seconds", std::to_string(prefs.seconds)},
                        {"threshold", std::to_string(prefs.threshold)},
                        {"display", std::to_string(prefs.threshold)}});
    }
    ui::FormSession draft(std::move(initial));
    auto local = std::make_shared<ui::CommandRouter>();
    auto actions = std::make_shared<ui::CommandTarget>();
    local->setApplication(actions);
    ui::Dialog* active = nullptr;
    auto field = [&](string key, string value) { draft.fields()->set(key, value).value(); };
    actions->add("checkEndpoint", [&] {
        auto valid = child<device::EndpointEditor>(*active->bodyWidget(), "endpoint").validateInput();
        field("error", valid ? "Valid input (offline check)" : valid.error().message);
        return true;
    });
    ui::ScopedConnection updateBatch;
    if (name == "batch") {
        auto context = draft.fields();
        context->derive("manual", {"inherit"}, [](const Row& r) {
            return r.at("inherit") == "true" ? "false" : "true";
        }).value();
        context->derive("ready", {"manual","limit"}, [](const Row& r) {
            if (r.at("manual") == "false") return r.at("limit").empty() ? "true" : "false";
            int n{};
            const auto& text = r.at("limit");
            auto end = text.data() + text.size();
            auto parsed = std::from_chars(text.data(), end, n);
            return parsed.ec == std::errc{} && parsed.ptr == end && n >= 1 && n <= 100 ? "true" : "false";
        }).value();
        draft.addRule("limit", [](const Row& row) -> ui::Status {
            if (row.at("ready") == "true") return {};
            return std::unexpected(ui::Error::make(ui::ErrorCode::InvalidArgument, "Enter an integer from 1 to 100"));
        });
        actions->add("previewBatch", [&, context] {
            auto value = context->typedValue("limit").value();
            int limit = std::holds_alternative<std::monostate>(value)
                            ? prefs.threshold : static_cast<int>(std::get<std::int64_t>(value));
            int alarms = 0;
            for (const auto& key : batch) {
                auto* d = catalog.device(key);
                if (!d) {
                    field("error", "Device missing. Reopen the dialog.");
                    return true;
                }
                alarms += state(*d, tick, limit) == "alarm";
            }
            field("error", "");
            field("result", std::format("{} of {} devices would alarm at {}%", alarms, batch.size(), limit));
            return true;
        }, [context] { return context->value("ready") == "true"; });
        updateBatch = context->changed.connect([&](const string& key, const string&) {
            if (key == "ready") actions->invalidate();
            if (key == "limit" || key == "inherit") {
                field("result", "");
                field("error", draft.fields()->value("ready") == "true" ? "" : "Enter an integer from 1 to 100");
            }
        });
    }
    actions->add("defaults", [&] {
        field("auto", "true");
        field("restore", "true");
        field("threshold", "75");
        field("seconds", "3");
        return true;
    });
    require(forms.contains(name), "Form not deployed: " + name);
    const auto& form = forms.at(name).root();
    auto submit = [&] {
        auto& body = *active->bodyWidget();
        field("error", "");
        auto result = draft.apply(
            form,
            [&](const Row& row) -> ui::Status {
                try {
                    if (deviceForm || groupForm) {
                        auto key = child<ui::ComboBox>(body, "parent").currentValue();
                        require(!key.empty(), "Select a group");
                        auto owner = key == "root" ? string{} : key.substr(2);
                        Catalog next = catalog;
                        if (deviceForm)
                            next.update(Device{id, row.at("name"), owner, row.at("kind"), row.at("address"),
                                               row.at("port"), row.at("protocol"), row.at("notes"),
                                               row.at("enabled") == "true",
                                               create ? std::nullopt : catalog.device(id)->threshold});
                        else
                            next.update(Group{id, row.at("name"), owner});
                        commit(std::move(next), deviceForm ? id : "", deviceForm ? owner : id);
                    } else if (name == "batch") {
                        std::optional<int> limit;
                        if (row.at("inherit") != "true")
                            limit = number(row.at("limit"), 1, 100);
                        commit(catalog.withThresholds(batch, limit), selected, group, true);
                        message(std::format("Saved thresholds for {} devices", batch.size()));
                    } else if (name == "settings") {
                        Settings next{row.at("auto") == "true", row.at("restore") == "true",
                                      number(row.at("seconds"), 1, 300), number(row.at("threshold"), 1, 100)};
                        if (!transient)
                            store.save(next);
                        prefs = next;
                        configureTimer();
                        refresh();
                        message("Preferences saved");
                    }
                    return {};
                } catch (const std::exception& e) {
                    return std::unexpected(ui::Error::make(ui::ErrorCode::InvalidArgument, e.what()));
                }
            },
            &body);
        if (!result) {
            field("error", result.error().message);
            if (draft.invalidControl() != "endpoint")
                if (auto* invalid = body.findByName(draft.invalidControl()))
                    invalid->setFocus();
            if (!transient)
                store.log(result.error().message);
        }
        return result.has_value();
    };
    auto built = ui::Dialog::fromForm(registry, form, draft.fields(), local, submit);
    if (!built)
        throw std::runtime_error(built.error().message);
    active = built->get();
    auto& body = *active->bodyWidget();
    if (name == "batch") {
        auto image = ui::Image::loadFromFile(device::appDirectory() / "resources" / "threshold.png");
        require(bool(image), "Missing or invalid threshold.png");
        child<ui::ImageView>(body, "icon").setImage(std::move(*image));
        auto& limit = child<ui::TextBox>(body, "limit");
        child<ui::CheckBox>(body, "inherit").toggled.connect([&](bool inherit) {
            field("limit", inherit ? "" : std::to_string(prefs.threshold));
        });
        limit.setFocus();
    }
    if (groupForm || deviceForm) {
        auto& combo = child<ui::ComboBox>(body, "parent");
        for (auto& g : catalog.groups)
            if (!groupForm || create || !catalog.within(g.id, id))
                combo.addChoice("g:" + g.id, catalog.path(g.id));
        combo.setCurrentIndex(combo.indexOfValue(parent.empty() ? "root" : "g:" + parent));
        child<ui::TextBox>(body, "editor").setFocus();
    }
    if (name == "settings") {
        auto& box = child<ui::TextBox>(body, "threshold");
        box.textChanged.connect([&] {
            try {
                field("display", std::to_string(number(box.text(), 1, 100)));
            } catch (const std::exception&) {
                field("display", "0");
            }
        });
    }
    (void)active->exec(&window);
}
} // namespace manager
