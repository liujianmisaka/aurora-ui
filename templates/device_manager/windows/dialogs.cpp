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
    if (name == "batch") {
        initial["limit"] = std::to_string(prefs.threshold);
        initial["result"] = std::format("{} visible devices", model->rowCount());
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
    actions->add("previewBatch", [&] {
        try {
            int limit = number(child<ui::TextBox>(*active->bodyWidget(), "limit").text(), 1, 100);
            int alarms = 0;
            for (int row = 0; row < model->rowCount(); ++row) {
                auto id = model->rowKey(row);
                if (const auto* d = id ? catalog.device(*id) : nullptr)
                    alarms += state(*d, tick, limit) == "alarm";
            }
            field("error", "");
            field("result", std::format("{} of {} visible devices would alarm at {}%", alarms, model->rowCount(), limit));
        } catch (const std::exception& e) {
            field("result", "");
            field("error", e.what());
        }
        return true;
    });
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
                                               row.at("enabled") == "true"});
                        else
                            next.update(Group{id, row.at("name"), owner});
                        commit(std::move(next), deviceForm ? id : "", deviceForm ? owner : id);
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
        child<ui::TextBox>(body, "limit").setFocus();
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
