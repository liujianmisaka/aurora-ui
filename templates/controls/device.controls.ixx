// Reusable controls. Applications supply the directory of deployed forms.
export module device.controls;
import std;
import aurora.core;
import aurora.ui;

export namespace device {
namespace ui = aurora;

inline constexpr double minimumPercent = 0;
inline constexpr double maximumPercent = 100;

inline ui::Status checkPercent(std::string_view text) {
    double value{};
    const auto end = text.data() + text.size();
    auto result = std::from_chars(text.data(), end, value);
    if (result.ec != std::errc{} || result.ptr != end || !std::isfinite(value) || value < minimumPercent ||
        value > maximumPercent)
        return std::unexpected(
            ui::Error::make(ui::ErrorCode::InvalidArgument,
                            std::format("Enter a number from {} to {}", minimumPercent, maximumPercent)));
    return {};
}

class Gauge final : public ui::ProgressBar {
  public:
    explicit Gauge(std::string_view value) {
        setShowText(true);
        updatePercent(value);
    }
    void updatePercent(std::string_view value) {
        setValue(static_cast<float>(std::stod(std::string(value)) / maximumPercent));
    }
    int percent() const { return static_cast<int>(std::lround(value() * 100)); }
    double low = 0, high = 100, warning = 100;
    std::string unit = "%";
    void paintEvent(ui::PaintEvent& e) override {
        if (low == 0 && high == 100 && warning == 100 && unit == "%") {
            ProgressBar::paintEvent(e);
            return;
        }
        const auto area = rect();
        auto& p = e.painter();
        p.fillRoundedRect(area, 5, theme().palette.surfaceAlt);
        auto fill = area;
        fill.width *= value();
        const auto reading = low + (high - low) * value();
        if (fill.width > 0)
            p.fillRoundedRect(fill, 5, reading >= warning ? theme().palette.warning : theme().palette.accent);
        if (showText())
            p.drawText(area, std::format("{:.1f}{}", reading, unit), theme().fonts.smallText, theme().palette.text,
                       {ui::TextHAlign::Center, ui::TextVAlign::Middle}, false, false);
    }
};

class StatusIndicator final : public ui::Label {
  public:
    explicit StatusIndicator(std::string state) { setState(std::move(state)); }
    void setState(std::string state) {
        state_ = std::move(state);
        setText(state_);
        update();
    }
    void paintEvent(ui::PaintEvent& event) override {
        const auto& colors = theme().palette;
        auto& p = event.painter();
        const auto color = state_ == "online"  ? colors.success
                           : state_ == "alarm" ? colors.danger
                                               : colors.textSecondary;
        p.fillRoundedRect({4, rect().height / 2 - 6, 12, 12}, 6, color);
        p.drawText({24, 0, rect().width - 24, rect().height}, text(), theme().fonts.body, colors.text,
                   {ui::TextHAlign::Left, ui::TextVAlign::Middle}, false, true);
    }

  private:
    std::string state_;
};

class EndpointEditor final : public ui::Panel, public ui::UiFormField {
  public:
    explicit EndpointEditor(const std::filesystem::path& file, const ui::UiNode& node) {
        auto form = ui::UiResource::load(file);
        if (!form) throw std::runtime_error(form.error().message);
        auto built = ui::UiRegistry::defaults().build(form->root());
        if (!built) throw std::runtime_error(built.error().message);
        addChild(std::move(*built));
        setNameScope(true);
        address().setText(node.attribute("address"));
        port().setText(node.attribute("port"));
        protocol().setCurrentIndex(protocol().indexOfValue(node.attribute("protocol")));
        address().textChanged.connect([this] { changed.emit(); });
        port().textChanged.connect([this] { changed.emit(); });
        protocol().currentChanged.connect([this](int) { changed.emit(); });
        child<ui::Button>("test").clicked.connect([this] { testRequested.emit(); });
    }
    ui::TextBox& address() { return child<ui::TextBox>("host"); }
    ui::TextBox& port() { return child<ui::TextBox>("port"); }
    ui::ComboBox& protocol() { return child<ui::ComboBox>("protocol"); }
    ui::Signal<void()> changed, testRequested;

    ui::Status validateInput() override {
        if (address().text().find_first_not_of(" \t\r\n") == std::string::npos) {
            address().setFocus();
            return std::unexpected(ui::Error::make(ui::ErrorCode::InvalidArgument, "Address required"));
        }
        const auto text = port().text();
        unsigned value = 0;
        const auto end = text.data() + text.size();
        const auto parsed = std::from_chars(text.data(), end, value);
        if (parsed.ec != std::errc{} || parsed.ptr != end || value < 1 || value > 65535) {
            port().setFocus();
            return std::unexpected(ui::Error::make(ui::ErrorCode::InvalidArgument, "Port must be 1 to 65535"));
        }
        return {};
    }

  private:
    template <class T> T& child(std::string_view name) {
        auto* item = dynamic_cast<T*>(findByName(name));
        if (!item) throw std::runtime_error("Missing or mistyped endpoint field: " + std::string(name));
        return *item;
    }
};

ui::Status registerLibrary(ui::UiRegistry& registry, const std::filesystem::path& resources);
void registerGauge(ui::UiRegistry& registry);
bool exportSchema(const ui::UiRegistry& registry);
} // namespace device
