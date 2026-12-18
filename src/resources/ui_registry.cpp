// Control creation and metadata for applications and tooling.
module aurora.ui;

import std;
import :ui_syntax;

namespace aurora {
void installFormShortcuts(const UiNode&, CommandRouter&);
namespace {

std::string trim(std::string_view text) {
    std::size_t start = 0;
    while (start < text.size() && std::isspace(static_cast<unsigned char>(text[start])) != 0) {
        ++start;
    }
    std::size_t end = text.size();
    while (end > start && std::isspace(static_cast<unsigned char>(text[end - 1])) != 0) {
        --end;
    }
    return std::string(text.substr(start, end - start));
}

bool applyGeometry(Widget& widget, const UiNode& node, std::string& error) {
    if (!node.has("x") && !node.has("y") && !node.has("width") && !node.has("height")) {
        return true;
    }
    try {
        widget.setGeometry({std::stof(node.attribute("x", "0")),
                            std::stof(node.attribute("y", "0")),
                            std::stof(node.attribute("width", "100")),
                            std::stof(node.attribute("height", "30"))});
    } catch (const std::exception&) {
        error = "invalid geometry on node: " + node.type;
        return false;
    }
    return true;
}

using Kind = UiAttributeKind;

const UiRegistry::Attributes& commonAttributes() {
    static const UiRegistry::Attributes attrs{
        {"name", Kind::Text}, {"title", Kind::Text}, {"x", Kind::Number}, {"y", Kind::Number},
        {"width", Kind::Number}, {"height", Kind::Number}, {"visible", Kind::Boolean},
        {"enabled", Kind::Boolean}, {"stretch", Kind::Index}, {"tabIndex", Kind::Index}, {"dock", Kind::Dock}, {"dockSize", Kind::Index}};
    return attrs;
}

bool identifier(std::string_view name) {
    return !name.empty() && !std::isdigit(static_cast<unsigned char>(name.front())) &&
           std::ranges::all_of(name, [](unsigned char c) {
               return std::isalnum(c) || c == '_' || c == '-';
           });
}

bool numeric(std::string_view value, bool wide = false) {
    const std::string text(value);
    char* end = nullptr;
    const double parsed = wide ? std::strtod(text.c_str(), &end) : std::strtof(text.c_str(), &end);
    return end != text.c_str() && end == text.c_str() + text.size() && std::isfinite(parsed);
}

Status validate(Kind kind, std::string_view key, std::string_view value) {
    if (kind == Kind::Columns || kind == Kind::Index) {
        int n = 0;
        const auto parsed = std::from_chars(value.data(), value.data() + value.size(), n);
        if (parsed.ec != std::errc{} || parsed.ptr != value.data() + value.size() ||
            (key == "dockSize" && (n < 40 || n > 1200)) ||
            n < (kind == Kind::Columns ? 1 : key == "current" ? -1 : 0) || n > 65535)
            return std::unexpected(Error::make(ErrorCode::InvalidFormat, "invalid integer: " + std::string(key)));
    }
    if ((kind == Kind::Spacing && (!numeric(value) || std::strtod(std::string(value).c_str(), nullptr) < 0)) ||
        (kind == Kind::Layout && value != "absolute" && value != "horizontal" && value != "vertical" &&
         value != "grid" && value != "flow") ||
        (kind == Kind::Command && (value.empty() || !std::ranges::all_of(value, [](unsigned char c) {
            return std::isalnum(c) || c == '_' || c == '-' || c == '.';
        }))) ||
        (kind == Kind::Dock && value != "left" && value != "right" && value != "top" &&
         value != "bottom" && value != "fill")) {
        return std::unexpected(Error::make(ErrorCode::InvalidFormat, "invalid attribute: " + std::string(key)));
    }
    if (kind == Kind::Number) {
        if (!numeric(value) || ((key == "width" || key == "height") &&
                                std::strtod(std::string(value).c_str(), nullptr) < 1)) {
            return std::unexpected(Error::make(ErrorCode::InvalidFormat,
                "numeric attribute expected: " + std::string(key)));
        }
    } else if (kind == Kind::NumberList) {
        for (auto part : std::views::split(value, ',')) {
            const auto item = trim(std::string_view(part.begin(), part.end()));
            if (!item.empty() && !numeric(item, true)) {
                return std::unexpected(Error::make(ErrorCode::InvalidFormat, "invalid number list"));
            }
        }
    } else if (kind == Kind::Boolean && value != "true" && value != "false") {
        return std::unexpected(Error::make(ErrorCode::InvalidFormat, "invalid boolean: " + std::string(key)));
    }
    return {};
}
}  // namespace

const UiRegistry& UiRegistry::defaults() {
    static const UiRegistry registry;
    return registry;
}

UiRegistry::UiRegistry() {
    installControls();
    registerType("label", {{"text", Kind::Text}},
        [](const UiNode& node) {
            const auto text = node.attribute("text");
            return std::make_unique<Label>(text);
        }).value();
    registerType("button", {{"text", Kind::Text}, {"variant", Kind::Text}, {"default", Kind::Boolean}},
        [](const UiNode& node) {
            const auto text = node.attribute("text");
            auto button = std::make_unique<Button>(text);
            button->setDefault(node.attribute("default") == "true");
            if (node.has("variant")) {
                const auto variant = node.attribute("variant");
                button->setVariant(variant == "primary" ? ButtonVariant::Primary
                                 : variant == "ghost" ? ButtonVariant::Ghost
                                 : variant == "danger" ? ButtonVariant::Danger : ButtonVariant::Default);
            }
            return button;
        }).value();
    registerType("checkbox", {{"text", Kind::Text}, {"checked", Kind::Boolean}},
        [](const UiNode& node) {
            const auto text = node.attribute("text");
            auto check = std::make_unique<CheckBox>(text);
            check->setChecked(node.attribute("checked") == "true");
            return check;
        }).value();
    registerType("textbox", {{"text", Kind::Text}, {"placeholder", Kind::Text},
        {"readOnly", Kind::Boolean}, {"password", Kind::Boolean}, {"maxLength", Kind::Index},
        {"integer", Kind::Boolean}, {"unit", Kind::Text},
        {"required", Kind::Boolean}, {"minLength", Kind::Index}, {"minimum", Kind::Number}, {"maximum", Kind::Number}},
        [](const UiNode& node) {
            const auto text = node.attribute("text");
            auto box = std::make_unique<TextBox>();
            if (node.has("integer") || node.has("unit")) {
                NumericInput spec{std::stod(node.attribute("minimum")), std::stod(node.attribute("maximum")),
                                  node.attribute("integer") == "true", node.attribute("required") == "true",
                                  node.attribute("unit")};
                box->setNumericInput(std::move(spec)).value();
            }
            box->setPlaceholder(node.attribute("placeholder"));
            box->setReadOnly(node.attribute("readOnly") == "true");
            box->setPassword(node.attribute("password") == "true");
            box->setMaxLength(std::stoi(node.attribute("maxLength", "0")));
            if (box->maxLength() && utf8ToWide(text).size() > static_cast<size_t>(box->maxLength()))
                throw std::invalid_argument("text exceeds maxLength");
            box->setText(text);
            return box;
        }).value();
    registerType("textarea", {{"text", Kind::Text}, {"placeholder", Kind::Text}, {"readOnly", Kind::Boolean}},
        [](const UiNode& node) {
            const auto text = node.attribute("text");
            auto area = std::make_unique<TextArea>(text);
            area->setReadOnly(node.attribute("readOnly") == "true");
            area->setPlaceholder(node.attribute("placeholder"));
            return area;
        }).value();
    registerType("slider", {{"min", Kind::Number}, {"max", Kind::Number}, {"step", Kind::Number}, {"value", Kind::Number}},
        [](const UiNode& node) {
            auto slider = std::make_unique<Slider>();
            if (node.has("step")) slider->setStep(std::stof(node.attribute("step")));
            if (node.has("min") || node.has("max")) {
                slider->setRange(std::stof(node.attribute("min", "0")),
                                 std::stof(node.attribute("max", "100")));
            }
            if (node.has("value")) {
                slider->setValue(std::stof(node.attribute("value")));
            }
            return slider;
        }).value();
    registerType("progress", {{"value", Kind::Number}, {"showText", Kind::Boolean}},
        [](const UiNode& node) {
            auto progress = std::make_unique<ProgressBar>();
            if (node.has("showText")) progress->setShowText(node.attribute("showText") == "true");
            if (node.has("value")) {
                progress->setValue(std::stof(node.attribute("value")));
            }
            return progress;
        }).value();
    registerType("chart", {{"values", Kind::NumberList}},
        [](const UiNode& node) {
            auto chart = std::make_unique<Chart>();
            const std::string values = node.attribute("values");
            std::vector<double> parsed;
            std::size_t start = 0;
            while (start <= values.size()) {
                const std::size_t comma = values.find(',', start);
                const std::string item =
                    trim(std::string_view(values).substr(start, comma == std::string::npos
                                                                   ? std::string::npos
                                                                   : comma - start));
                if (!item.empty()) {
                    parsed.push_back(std::stod(item));
                }
                if (comma == std::string::npos) {
                    break;
                }
                start = comma + 1;
            }
            if (!parsed.empty()) {
                chart->setValues(std::move(parsed));
            }
            return chart;
        }).value();
    registerType<ColorPicker>("colorpicker").value();
    registerType("richtextlabel", {{"text", Kind::Text}},
        [](const UiNode& node) {
            const auto text = node.attribute("text");
            auto label = std::make_unique<RichTextLabel>();
            label->appendRun(TextRun{.text = text});
            return label;
        }).value();
    setNumberRange("progress", "value", {0,1}).value();
    setNumberRange("slider", "step", {0,std::numeric_limits<float>::max()}).value();
    installBindings();
    registerEvent("button", "onClick", [](Widget& widget, auto commands, std::string id) {
        bindCommand(static_cast<Button&>(widget), std::move(commands), std::move(id));
    }).value();
    const auto event = [this]<class T, class S>(std::string_view type, S T::* signal,
                                                std::string name = "onChange") {
        registerEvent(type, std::move(name), [signal](Widget& widget, auto commands, std::string id) {
            (static_cast<T&>(widget).*signal).connect([commands, id](auto&&...) { commands->execute(id); });
        }).value();
    };
    event("textbox", &TextBox::submitted, "onSubmit");
    event("textbox", &TextBox::textChanged);
    event("textarea", &TextArea::textChanged);
    event("richtexteditor", &RichTextEditor::textChanged);
    event("checkbox", &CheckBox::toggled);
    event("radiobutton", &RadioButton::toggled);
    event("slider", &Slider::valueChanged);
    event("scrollbar", &ScrollBar::valueChanged);
    event("combobox", &ComboBox::currentChanged);
    event("listbox", &ListBox::currentChanged);
    event("tableview", &TableView::rowActivated, "onActivate");
    event("listbox", &ListBox::itemActivated, "onActivate");
    event("tableview", &TableView::currentChanged);
    event("treeview", &TreeView::checksChanged, "onCheck");
    event("treeview", &TreeView::currentChanged);
    event("treeview", &TreeView::activated, "onActivate");
    event("tabview", &TabView::currentChanged);
    event("datepicker", &DatePicker::dateChanged);
    event("daterangepicker", &DateRangePicker::rangeChanged);
    event("colorpicker", &ColorPicker::colorChanged);
    event("colorpickerbutton", &ColorPickerButton::colorChanged);
    event("propertygrid", &PropertyGrid::valueChanged);
    event("wizard", &Wizard::pageChanged);
}

Status UiRegistry::registerType(std::string name, Attributes attrs, Factory factory) {
    if (!identifier(name) || name == "end" || !factory || entries_.contains(name)) {
        return std::unexpected(Error::make(ErrorCode::InvalidArgument, "invalid or duplicate type: " + name));
    }
    for (const auto& attr : attrs) {
        if (!identifier(attr.first) || commonAttributes().contains(attr.first)) {
            return std::unexpected(Error::make(ErrorCode::InvalidArgument, "invalid attribute: " + attr.first));
        }
    }
    attrs.insert(commonAttributes().begin(), commonAttributes().end());
    entries_.emplace(std::move(name), Entry{std::move(attrs), std::move(factory), {}, {}, {}});
    return {};
}

Status UiNumberRange::validate(std::string_view key, std::string_view value) const {
    double number{};
    const auto end = value.data() + value.size();
    auto parsed = std::from_chars(value.data(), end, number);
    if (parsed.ec != std::errc{} || parsed.ptr != end || !std::isfinite(number) ||
        !(minimum <= number && number <= maximum))
        return std::unexpected(Error::make(ErrorCode::InvalidArgument,
            std::format("{} requires a number in [{}, {}]", key, minimum, maximum)));
    return {};
}

Status UiRegistry::setNumberRange(std::string_view type, std::string property, UiNumberRange range) {
    auto it = entries_.find(type);
    if (it == entries_.end() || !it->second.attributes.contains(property) || descriptions_.contains(type) ||
        it->second.attributes.at(property) != Kind::Number || commonAttributes().contains(property) ||
        !std::isfinite(range.minimum) || !std::isfinite(range.maximum) || range.minimum > range.maximum ||
        !it->second.ranges.emplace(property, range).second)
        return std::unexpected(Error::make(ErrorCode::InvalidArgument, "invalid or duplicate range: " + property));
    return {};
}

UiBindingMode UiRegistry::bindingMode(std::string_view type, std::string_view key) const {
    auto it = entries_.find(type);
    if (it == entries_.end() || !it->second.attributes.contains(key)) return UiBindingMode::Unknown;
    if (key == "enabled" || key == "visible") return UiBindingMode::Read;
    if (auto* info = describe(type); info && info->properties.contains(key))
        return info->properties.find(key)->second.mode;
    auto field = it->second.bindings.find(key);
    if (field != it->second.bindings.end())
        return field->second.observe ? UiBindingMode::WriteBack : UiBindingMode::Read;
    return proxies_.contains(type) ? UiBindingMode::Unknown : UiBindingMode::Static;
}

UiRegistry::Attributes UiRegistry::attributes(std::string_view type) const {
    const auto found = entries_.find(type);
    return found == entries_.end() ? commonAttributes() : found->second.attributes;
}

Status UiRegistry::validateAttribute(std::string_view type, std::string_view key,
                                     std::string_view value) const {
    const auto entry = entries_.find(type);
    const auto& schema = entry == entries_.end() ? commonAttributes() : entry->second.attributes;
    const auto found = schema.find(key);
    if (found == schema.end() || detail::isBinding(value)) return {};
    if (auto ok = validate(found->second, key, value); !ok) return ok;
    if (entry != entries_.end()) {
        if (auto* info = describe(type); info && info->properties.contains(key)) {
            const auto& options = info->properties.find(key)->second.choices;
            if (!options.empty() && std::ranges::find(options, value) == options.end())
                return std::unexpected(Error::make(ErrorCode::InvalidFormat, "invalid choice: " + std::string(key)));
        }
        auto limit = entry->second.ranges.find(key);
        if (limit != entry->second.ranges.end()) return limit->second.validate(key, value);
    }
    return {};
}

Status UiRegistry::registerEvent(std::string_view type, std::string name, EventBinder binder) {
    auto it = entries_.find(type);
    if (!identifier(name) || !binder || descriptions_.contains(type) || it == entries_.end() || it->second.attributes.contains(name))
        return std::unexpected(Error::make(ErrorCode::InvalidArgument, "invalid event: " + name));
    it->second.attributes.emplace(name, Kind::Command);
    it->second.events.emplace(std::move(name), std::move(binder));
    return {};
}

Status UiRegistry::registerBinding(std::string_view type, std::string property, UiPropertyBinding binding) {
    auto it = entries_.find(type);
    if (!binding.write || descriptions_.contains(type) || it == entries_.end() || !it->second.attributes.contains(property) ||
        it->second.bindings.contains(property))
        return std::unexpected(Error::make(ErrorCode::InvalidArgument, "invalid binding: " + property));
    const auto kind = it->second.attributes.at(property);
    binding.validate = [kind, property, check = std::move(binding.validate)](
                           const Widget& w, std::string_view value) -> Status {
        if (auto ok = validate(kind, property, value); !ok) return ok;
        return check ? check(w, value) : Status{};
    };
    it->second.bindings.emplace(std::move(property), std::move(binding));
    return {};
}

Result<std::unique_ptr<Widget>> UiRegistry::build(const UiNode& node, const UiBindings& bindings) const {
    return build(node, bindings, {});
}

Result<std::unique_ptr<Widget>> UiRegistry::build(
    const UiNode& node, const UiBindings& bindings, std::shared_ptr<CommandRouter> commands) const {
    if (auto valid = validateForm(node); !valid) return std::unexpected(valid.error());
    if (auto ok = checkFields(node); !ok) return std::unexpected(ok.error());
    auto result = buildNode(node, bindings, nullptr, commands);
    if (result && commands) installFormShortcuts(node, *commands);
    return result;
}

Result<std::unique_ptr<Widget>> UiRegistry::buildLive(
    const UiNode& node, const std::shared_ptr<UiBindingContext>& context) const {
    return buildLive(node, context, {});
}

Result<std::unique_ptr<Widget>> UiRegistry::buildLive(
    const UiNode& node, const std::shared_ptr<UiBindingContext>& context,
    std::shared_ptr<CommandRouter> commands) const {
    if (!context) return std::unexpected(Error::make(ErrorCode::InvalidArgument, "missing binding context"));
    if (auto valid = validateForm(node); !valid) return std::unexpected(valid.error());
    if (auto ok = checkFields(node); !ok) return std::unexpected(ok.error());
    auto schema = parseUiFields(node.attribute("fields"));
    if (auto ok = context->define(*schema); !ok) return std::unexpected(ok.error());
    auto owner = context;
    auto result = buildNode(node, owner->values(), owner.get(), commands);
    if (result && commands) installFormShortcuts(node, *commands);
    return result;
}

Result<std::unique_ptr<Widget>> UiRegistry::buildNode(
    const UiNode& node, const UiBindings& bindings, UiBindingContext* context,
    const std::shared_ptr<CommandRouter>& commands) const {
    const auto entry = entries_.find(node.type);
    if (entry == entries_.end()) {
        return std::unexpected(Error::make(ErrorCode::InvalidFormat, "unsupported UI node type: " + node.type));
    }
    UiNode resolved{node.type, node.attributes, {}};
    const auto* info = describe(node.type);
    if (info) {
        if (!node.children.empty() && !isContainer(node.type))
            return std::unexpected(Error::make(ErrorCode::InvalidFormat, node.type + " cannot contain children"));
        for (const auto& [key, prop] : info->properties)
            if (prop.initial) resolved.attributes.try_emplace(key, *prop.initial);
        resolved.attributes.try_emplace("width", std::format("{}", info->size.width));
        resolved.attributes.try_emplace("height", std::format("{}", info->size.height));
    }
    const auto& schema = entry->second.attributes;
    for (auto& [key, value] : resolved.attributes) {
        if (detail::isBinding(value)) {
            const auto binding = bindings.find(value.substr(2, value.size() - 3));
            if (binding != bindings.end()) value = binding->second;
            else if (context)
                return std::unexpected(Error::make(ErrorCode::NotFound, "missing value: " + value));
        }
        if (schema.contains(key)) {
            if (detail::isBinding(value)) {
                // A field value may itself look like an expression. Never re-resolve it.
                if (auto ok = validate(schema.at(key), key, value); !ok) return std::unexpected(ok.error());
                if (info && info->properties.contains(key) && !info->properties.at(key).choices.empty())
                    return std::unexpected(Error::make(ErrorCode::InvalidArgument, "invalid choice: " + key));
            } else if (auto ok = validateAttribute(node.type, key, value); !ok)
                return std::unexpected(ok.error());
        }
    }
    std::unique_ptr<Widget> widget;
    try {
        // Guard nested factory calls, not normal nested container instances.
        static thread_local std::vector<std::string> active;
        if (active.size() >= 64 || std::ranges::find(active, node.type) != active.end())
            return std::unexpected(Error::make(ErrorCode::InvalidFormat, "recursive control: " + node.type));
        active.push_back(node.type);
        struct Pop { std::vector<std::string>& stack; ~Pop() { stack.pop_back(); } } pop{active};
        auto made = entry->second.factory(resolved);
        if (!made) return std::unexpected(made.error());
        widget = std::move(*made);
    } catch (const std::exception& exception) {
        return std::unexpected(Error::make(ErrorCode::InvalidFormat, node.type + ": " + exception.what()));
    }
    if (!widget) return std::unexpected(Error::make(ErrorCode::InvalidFormat, "empty UI factory result"));
    std::string error;
    if (info && info->role == UiControlRole::Composite) widget->setNameScope(true);
    if (resolved.has("name")) {
        widget->setName(resolved.attribute("name"));
    }
    if (resolved.has("enabled")) {
        widget->setEnabled(resolved.attribute("enabled", "true") != "false");
    }
    if (resolved.has("visible")) {
        widget->setVisible(resolved.attribute("visible", "true") != "false");
    }
    if (!applyGeometry(*widget, resolved, error)) {
        return std::unexpected(Error::make(ErrorCode::InvalidFormat, std::move(error)));
    }
    if (resolved.has("tabIndex")) widget->setTabIndex(std::stoi(resolved.attribute("tabIndex")));
    if (resolved.has("stretch")) widget->setLayoutStretch(std::stoi(resolved.attribute("stretch")));
    if (auto ok = configureCollection(*widget, resolved, commands); !ok) return std::unexpected(ok.error());
    for (const UiNode& child : node.children) {
        Result<std::unique_ptr<Widget>> child_widget = buildNode(child, bindings, context, commands);
        if (!child_widget.has_value()) {
            return std::unexpected(child_widget.error());
        }
        const auto resolveChild = [&](std::string_view key, std::string_view fallback) {
            auto value = child.attribute(key, fallback);
            if (detail::isBinding(value)) {
                if (auto it = bindings.find(value.substr(2, value.size() - 3)); it != bindings.end())
                    return it->second;
            }
            return value;
        };
        if (auto* tabs = dynamic_cast<TabView*>(widget.get())) {
            tabs->addTab(resolveChild("title", child.type), std::move(*child_widget));
        } else if (auto* scroll = dynamic_cast<ScrollView*>(widget.get())) {
            if (node.children.size() > 1)
                return std::unexpected(Error::make(ErrorCode::InvalidFormat, "scrollview expects one child"));
            scroll->setContent(std::move(*child_widget));
        } else if (auto* dock = dynamic_cast<DockContainer*>(widget.get())) {
            const auto side = resolveChild("dock", "fill");
            auto edge = side == "left" ? DockSide::Left : side == "top" ? DockSide::Top
                : side == "right" ? DockSide::Right : side == "bottom" ? DockSide::Bottom : DockSide::Fill;
            const auto size = resolveChild("dockSize","160");
            float extent = 0;
            auto parsed = std::from_chars(size.data(),size.data()+size.size(),extent);
            if (parsed.ec != std::errc{} || parsed.ptr != size.data()+size.size() ||
                !(extent >= 40 && extent <= 1200))
                return std::unexpected(Error::make(ErrorCode::InvalidArgument, "dockSize requires 40 to 1200"));
            auto id=resolveChild("name","");
            if (edge != DockSide::Fill && !id.empty() && child.has("dockSize")) {
                if (!dock->dockNamed(id,std::move(*child_widget),edge,extent))
                    return std::unexpected(Error::make(ErrorCode::InvalidArgument,"invalid dock name: "+id));
            } else dock->dock(std::move(*child_widget),edge,extent);
        } else {
            widget->addChild(std::move(*child_widget));
        }
    }
    if (node.type == "tabview" && resolved.has("current")) {
        auto& tabs = static_cast<TabView&>(*widget);
        const int index = std::stoi(resolved.attribute("current"));
        if (index >= tabs.tabCount())
            return std::unexpected(Error::make(ErrorCode::InvalidArgument, "tab index out of range"));
        tabs.setCurrentIndex(index);
    }
    if (context) {
        for (const auto& [name, expression] : node.attributes) {
            if (!detail::isBinding(expression)) continue;
            UiPropertyBinding binding;
            if (const auto prop = entry->second.bindings.find(name); prop != entry->second.bindings.end()) {
                binding = prop->second;
                if (info && info->properties.contains(name) && !info->properties.at(name).choices.empty()) {
                    binding.validate = [opts = info->properties.at(name).choices, check = std::move(binding.validate)]
                        (const Widget& w, std::string_view value) -> Status {
                        if (std::ranges::find(opts, value) == opts.end())
                            return std::unexpected(Error::make(ErrorCode::InvalidArgument, "invalid choice"));
                        return check(w, value);
                    };
                }
                // The context may outlive the registry. Capture limits by value.
                auto limit = entry->second.ranges.find(name);
                if (limit != entry->second.ranges.end()) {
                    binding.validate = [range = limit->second, name, check = std::move(binding.validate)]
                        (const Widget& w, std::string_view v) -> Status {
                        if (auto ok = range.validate(name, v); !ok) return ok;
                        return check(w, v);
                    };
                }
            } else if (name == "enabled" || name == "visible") {
                binding.write = [name](Widget& w, const std::string& v) {
                    if (name == "enabled") w.setEnabled(v == "true");
                    else w.setVisible(v == "true");
                };
                binding.validate = [name](const Widget&, std::string_view v) {
                    return validate(Kind::Boolean, name, v);
                };
            } else if (proxies_.contains(node.type)) {
                continue; // Metadata-only preview. No real factory or observer.
            } else {
                return std::unexpected(Error::make(ErrorCode::InvalidArgument,
                                                   "unsupported live property: " + node.type + "." + name));
            }
            if (expression.front() == '$') binding.observe = {};
            auto ok = context->attach(*widget, expression.substr(2, expression.size() - 3), std::move(binding));
            if (!ok) return std::unexpected(ok.error());
        }
    }
    if (commands) {
        for (const auto& [event, bind] : entry->second.events) {
            if (resolved.has(event)) bind(*widget, commands, resolved.attribute(event));
        }
    }
    return widget;
}

}  // namespace aurora
