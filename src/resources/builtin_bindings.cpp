module aurora.ui;

import std;

namespace aurora {
namespace {
template<class T>
UiPropertyBinding textProperty() {
    UiPropertyBinding result;
    result.write = [](Widget& w, const std::string& text) { dynamic_cast<T&>(w).setText(text); };
    if constexpr (requires(T& t) { t.textChanged; }) {
        result.observe = [](Widget& w, UiPropertyBinding::WriteBack emit) {
            auto& box = dynamic_cast<T&>(w);
            return box.textChanged.connect([&box, emit] { emit(box.text()); });
        };
    }
    return result;
}

Status inRange(std::string_view v, float lo, float hi) {
    const auto value = std::stof(std::string(v));
    if (value < lo || value > hi)
        return std::unexpected(Error::make(ErrorCode::InvalidArgument, "value outside control range"));
    return {};
}
}  // namespace

void UiRegistry::installBindings() {
    registerBinding("label", "text", textProperty<Label>()).value();
    registerBinding("button", "text", textProperty<Button>()).value();
    registerBinding("textbox", "text", textProperty<TextBox>()).value();
    registerBinding("textarea", "text", textProperty<TextArea>()).value();
    registerBinding("checkbox", "text", textProperty<CheckBox>()).value();
    registerBinding("checkbox", "checked", {
        .write = [](Widget& w, const std::string& v) { dynamic_cast<CheckBox&>(w).setChecked(v == "true"); },
        .observe = [](Widget& w, UiPropertyBinding::WriteBack emit) {
            return dynamic_cast<CheckBox&>(w).toggled.connect([emit](bool on) { emit(on ? "true" : "false"); });
        }}).value();
    registerBinding("slider", "value", {
        .write = [](Widget& w, const std::string& v) { dynamic_cast<Slider&>(w).setValue(std::stof(v)); },
        .observe = [](Widget& w, UiPropertyBinding::WriteBack emit) {
            return dynamic_cast<Slider&>(w).valueChanged.connect([emit](float v) { emit(std::format("{}", v)); });
        },
        .validate = [](const Widget& w, std::string_view v) {
            const auto& slider = dynamic_cast<const Slider&>(w);
            return inRange(v, slider.minimum(), slider.maximum());
        }}).value();
    registerBinding("progress", "value", {
        .write = [](Widget& w, const std::string& v) { dynamic_cast<ProgressBar&>(w).setValue(std::stof(v)); },
        .validate = [](const Widget&, std::string_view v) { return inRange(v, 0, 1); }}).value();
}
}  // namespace aurora
