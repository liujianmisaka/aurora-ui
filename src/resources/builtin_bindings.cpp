module aurora.ui;

import std;

namespace aurora {
Date parseUiDate(std::string_view text) {
    const auto part = [&](int first, int end) {
        int value{};
        const auto result = std::from_chars(text.data() + first, text.data() + end, value);
        if (result.ec != std::errc{} || result.ptr != text.data() + end) throw std::invalid_argument("invalid date");
        return value;
    };
    if (text.size() != 10 || text[4] != '-' || text[7] != '-') throw std::invalid_argument("expected YYYY-MM-DD");
    Date date{part(0, 4), part(5, 7), part(8, 10)};
    if (date.year < 1900 || date.year > 2200 || date.month < 1 || date.day < 1 ||
        !(std::chrono::year{date.year} / date.month / date.day).ok())
        throw std::invalid_argument("invalid calendar date");
    return date;
}

namespace {
std::string formatDate(Date d) {
    return std::format("{:04}-{:02}-{:02}", d.year, d.month, d.day);
}

Status validDate(const Widget&, std::string_view text) {
    try {
        (void)parseUiDate(text);
        return {};
    } catch (const std::exception& e) {
        return std::unexpected(Error::make(ErrorCode::InvalidArgument, e.what()));
    }
}

template <class T> UiPropertyBinding textProperty() {
    UiPropertyBinding result;
    result.write = [](Widget& w, const std::string& text) { dynamic_cast<T&>(w).setText(text); };
    if constexpr (requires(T& t) { t.textChanged; }) {
        result.observe = [](Widget& w, UiPropertyBinding::WriteBack emit) {
            auto& box = dynamic_cast<T&>(w);
            return box.textChanged.connect([&box, emit] { emit(box.text()); });
        };
    }
    if constexpr (std::same_as<T, TextBox>) {
        result.validate = [](const Widget& widget, std::string_view text) -> Status {
            const int limit = dynamic_cast<const TextBox&>(widget).maxLength();
            if (limit && utf8ToWide(text).size() > static_cast<size_t>(limit))
                return std::unexpected(Error::make(ErrorCode::InvalidArgument, "text exceeds maxLength"));
            return {};
        };
    }
    return result;
}

template <class T> UiPropertyBinding selection(bool byValue) {
    return {.write =
                [byValue](Widget& w, const std::string& v) {
                    auto& list = dynamic_cast<T&>(w);
                    list.setCurrentIndex(byValue ? list.indexOfValue(v) : std::stoi(v));
                },
            .observe =
                [byValue](Widget& w, UiPropertyBinding::WriteBack emit) {
                    auto& list = dynamic_cast<T&>(w);
                    if constexpr (std::same_as<T, ListBox>) {
                        if (!byValue)
                            return list.currentIndexChanged.connect([emit](int i) { emit(std::to_string(i)); });
                    }
                    return list.currentChanged.connect([&list, emit, byValue](int index) {
                        emit(byValue ? list.currentValue() : std::to_string(index));
                    });
                },
            .validate = [byValue](const Widget& w, std::string_view v) -> Status {
                const auto& list = dynamic_cast<const T&>(w);
                if (byValue ? !v.empty() && list.indexOfValue(v) < 0 : std::stoi(std::string(v)) >= list.count())
                    return std::unexpected(Error::make(ErrorCode::InvalidArgument, "invalid selection"));
                return {};
            }};
}

Status inRange(std::string_view v, float lo, float hi) {
    const auto value = std::stof(std::string(v));
    if (value < lo || value > hi)
        return std::unexpected(Error::make(ErrorCode::InvalidArgument, "value outside control range"));
    return {};
}
} // namespace

void UiRegistry::installBindings() {
    registerBinding("label", "text", textProperty<Label>()).value();
    registerBinding("button", "text", textProperty<Button>()).value();
    registerBinding("textbox", "text", textProperty<TextBox>()).value();
    registerBinding("textarea", "text", textProperty<TextArea>()).value();
    registerBinding("checkbox", "text", textProperty<CheckBox>()).value();
    registerBinding(
        "checkbox", "checked",
        {.write = [](Widget& w, const std::string& v) { dynamic_cast<CheckBox&>(w).setChecked(v == "true"); },
         .observe =
             [](Widget& w, UiPropertyBinding::WriteBack emit) {
                 return dynamic_cast<CheckBox&>(w).toggled.connect([emit](bool on) { emit(on ? "true" : "false"); });
             }})
        .value();
    registerBinding("combobox", "current", selection<ComboBox>(false)).value();
    registerBinding("listbox", "current", selection<ListBox>(false)).value();
    registerBinding("combobox", "value", selection<ComboBox>(true)).value();
    registerBinding("listbox", "value", selection<ListBox>(true)).value();
    registerBinding(
        "radiobutton", "checked",
        {.write = [](Widget& w, const std::string& v) { dynamic_cast<RadioButton&>(w).setChecked(v == "true"); },
         .observe =
             [](Widget& w, UiPropertyBinding::WriteBack emit) {
                 return dynamic_cast<RadioButton&>(w).toggled.connect([emit](bool on) { emit(on ? "true" : "false"); });
             }})
        .value();
    registerBinding("radiobutton", "text", textProperty<RadioButton>()).value();
    registerBinding("statusbar", "text", textProperty<StatusBar>()).value();
    registerBinding("statusbar", "rightText",
                    {.write = [](Widget& w, const std::string& v) { dynamic_cast<StatusBar&>(w).setRightText(v); }})
        .value();
    registerBinding(
        "tabview", "current",
        {.write = [](Widget& w, const std::string& v) { dynamic_cast<TabView&>(w).setCurrentIndex(std::stoi(v)); },
         .observe =
             [](Widget& w, UiPropertyBinding::WriteBack emit) {
                 return dynamic_cast<TabView&>(w).currentChanged.connect([emit](int i) { emit(std::to_string(i)); });
             },
         .validate = [](const Widget& w, std::string_view v) -> Status {
             if (std::stoi(std::string(v)) >= dynamic_cast<const TabView&>(w).tabCount())
                 return std::unexpected(Error::make(ErrorCode::InvalidArgument, "invalid tab"));
             return {};
         }})
        .value();
    registerBinding(
        "scrollbar", "value",
        {.write = [](Widget& w, const std::string& v) { dynamic_cast<ScrollBar&>(w).setValue(std::stof(v)); },
         .observe =
             [](Widget& w, UiPropertyBinding::WriteBack emit) {
                 return dynamic_cast<ScrollBar&>(w).valueChanged.connect(
                     [emit](float x) { emit(std::format("{}", x)); });
             },
         .validate = [](const Widget& w,
                        std::string_view v) { return inRange(v, 0, dynamic_cast<const ScrollBar&>(w).range()); }})
        .value();
    registerBinding(
        "datepicker", "date",
        {.write = [](Widget& w, const std::string& v) { dynamic_cast<DatePicker&>(w).setDate(parseUiDate(v)); },
         .observe =
             [](Widget& w, UiPropertyBinding::WriteBack emit) {
                 return dynamic_cast<DatePicker&>(w).dateChanged.connect([emit](Date d) { emit(formatDate(d)); });
             },
         .validate = validDate})
        .value();
    for (bool start : {true, false}) {
        registerBinding("daterangepicker", start ? "start" : "end",
                        {.write =
                             [start](Widget& w, const std::string& v) {
                                 auto& picker = dynamic_cast<DateRangePicker&>(w);
                                 if (start)
                                     picker.setStartDate(parseUiDate(v));
                                 else
                                     picker.setEndDate(parseUiDate(v));
                             },
                         .observe =
                             [start](Widget& w, UiPropertyBinding::WriteBack emit) {
                                 return dynamic_cast<DateRangePicker&>(w).rangeChanged.connect(
                                     [emit, start](Date a, Date b) { emit(formatDate(start ? a : b)); });
                             },
                         .validate = validDate})
            .value();
    }
    registerBinding("slider", "value",
                    {.write = [](Widget& w, const std::string& v) { dynamic_cast<Slider&>(w).setValue(std::stof(v)); },
                     .observe =
                         [](Widget& w, UiPropertyBinding::WriteBack emit) {
                             return dynamic_cast<Slider&>(w).valueChanged.connect(
                                 [emit](float v) { emit(std::format("{}", v)); });
                         },
                     .validate =
                         [](const Widget& w, std::string_view v) {
                             const auto& slider = dynamic_cast<const Slider&>(w);
                             return inRange(v, slider.minimum(), slider.maximum());
                         }})
        .value();
    registerBinding(
        "progress", "value",
        {.write = [](Widget& w, const std::string& v) { dynamic_cast<ProgressBar&>(w).setValue(std::stof(v)); },
         .validate = [](const Widget&, std::string_view v) { return inRange(v, 0, 1); }})
        .value();
}
} // namespace aurora
