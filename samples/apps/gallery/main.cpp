#include "../../../tools/test_windows.inc"
#include <windows.h>
#include <shellapi.h>
#include <cstdio>

import std;
import aurora;

// Aurora UI gallery: showcase application used for visual review + screenshots.
//
// Interactive:  gallery.exe
// Headless:     gallery.exe --screenshot <directory>
//               Renders light/dark, 1x/1.5x and interaction-state PNGs without
//               showing a window (works on CI / headless agents).



namespace ui = aurora;

namespace {

constexpr float kDesignWidth = 1180.0f;
constexpr float kDesignHeight = 820.0f;

ui::Color hexColor(std::string_view text) {
    return ui::Color::fromHex(text).value_or(ui::Color{});
}

ui::Color accentColor(int index, bool hover, bool pressed) {
    switch (index) {
        case 1:  // Violet
            return hexColor(pressed ? "#6D28D9" : hover ? "#7C3AED" : "#8B5CF6");
        case 2:  // Emerald
            return hexColor(pressed ? "#047857" : hover ? "#059669" : "#10B981");
        case 3:  // Amber
            return hexColor(pressed ? "#B45309" : hover ? "#D97706" : "#F59E0B");
        default:  // Aurora blue
            return hexColor(pressed ? "#1849C4" : hover ? "#1F5AF0" : "#2F6BFF");
    }
}

// Logo: a crescent "aurora" mark.
class AuroraMark : public ui::Widget {
public:
    explicit AuroraMark(float size = 40.0f) : ui::Widget("AuroraMark") { setFixedSize({size, size}); }

    void paintEvent(ui::PaintEvent& event) override {
        ui::Painter& painter = event.painter();
        const ui::Color accent = theme().palette.accent;
        const ui::Rect box = rect();
        painter.fillCircle(box.center(), box.width * 0.46f, accent);
        painter.fillCircle({box.center().x + box.width * 0.16f, box.center().y - box.height * 0.12f},
                           box.width * 0.34f, theme().palette.surface);
        painter.fillCircle({box.center().x - box.width * 0.06f, box.center().y + box.height * 0.30f},
                           box.width * 0.11f, accent.withAlpha(220));
    }
};

// Decorative "mini window" illustration on the hero card.
class HeroArt : public ui::Widget {
public:
    HeroArt() : ui::Widget("HeroArt") { setFixedSize({300.0f, 176.0f}); }

    void paintEvent(ui::PaintEvent& event) override {
        ui::Painter& painter = event.painter();
        const ui::Theme& t = theme();
        const ui::Rect area = rect();
        painter.fillRoundedRect(area, 18.0f, t.palette.surfaceAlt);

        const ui::Point center = area.center();
        painter.fillCircle({center.x + 74.0f, center.y - 32.0f}, 54.0f, t.palette.accent.withAlpha(26));
        painter.fillCircle({center.x + 92.0f, center.y - 6.0f}, 34.0f, t.palette.accent.withAlpha(48));

        const ui::Rect mock{center.x - 96.0f, center.y - 56.0f, 192.0f, 118.0f};
        painter.fillRoundedRect(mock, 12.0f, t.palette.surface);
        painter.drawRoundedRect(mock, 12.0f, t.palette.border, 1.0f);
        painter.fillCircle({mock.x + 15.0f, mock.y + 15.0f}, 3.2f, t.palette.danger);
        painter.fillCircle({mock.x + 27.0f, mock.y + 15.0f}, 3.2f, t.palette.warning);
        painter.fillCircle({mock.x + 39.0f, mock.y + 15.0f}, 3.2f, t.palette.success);
        painter.fillRoundedRect({mock.x + 16.0f, mock.y + 30.0f, 108.0f, 8.0f}, 4.0f, t.palette.accent);
        painter.fillRoundedRect({mock.x + 16.0f, mock.y + 46.0f, 150.0f, 6.0f}, 3.0f, t.palette.borderStrong);
        painter.fillRoundedRect({mock.x + 16.0f, mock.y + 58.0f, 84.0f, 6.0f}, 3.0f, t.palette.border);
        painter.fillRoundedRect({mock.x + 16.0f, mock.y + 78.0f, 62.0f, 22.0f}, 6.0f, t.palette.accent);
        painter.fillRoundedRect({mock.x + 86.0f, mock.y + 78.0f, 62.0f, 22.0f}, 6.0f,
                                t.palette.surfaceAlt);
    }
};

class GalleryRoot : public ui::Panel {
public:
    GalleryRoot(ui::Window& window, bool screenshot)
        : ui::Panel("GalleryRoot"), window_(window), screenshot_(screenshot) {}

    void build();
    void setDarkTheme(bool dark);
    void applyThemeNow();
    void setStatus(std::string text);
    [[nodiscard]] ui::Button& heroPrimaryButton() { return *hero_primary_; }
    [[nodiscard]] ui::TextBox& nameTextBox() { return *name_box_; }
    void renderDialogScreenshot(const std::filesystem::path& file);

private:
    void buildHeader(ui::Panel& root);
    void buildSidebar(ui::Panel& body);
    void buildMain(ui::Panel& body);
    void buildMenuBar(ui::Panel& root);
    void buildStatusBar(ui::Panel& root);
    void buildOverviewPage(ui::TabView& tabs);
    void buildInputsPage(ui::TabView& tabs);
    void buildDataPage(ui::TabView& tabs);
    void buildAdvancedPage(ui::TabView& tabs);
    void buildMenus();
    void showAboutDialog();
    void applyAccentToTheme(ui::Theme& theme) const;
    void updateThemeWidgets();

    static ui::Panel& addCard(ui::Widget& parent);
    static void addEyebrow(ui::Widget& card, std::string text);

    ui::Window& window_;
    bool screenshot_;
    ui::Application* application_ = nullptr;

    ui::MenuBar* menu_bar_ = nullptr;
    ui::Button* theme_button_ = nullptr;
    ui::CheckBox* dark_check_ = nullptr;
    ui::ComboBox* accent_combo_ = nullptr;
    ui::TabView* tabs_ = nullptr;
    ui::StatusBar* status_bar_ = nullptr;
    ui::Button* hero_primary_ = nullptr;
    ui::Label* counter_label_ = nullptr;
    ui::TextBox* name_box_ = nullptr;
    ui::TextBox* password_box_ = nullptr;
    ui::CheckBox* password_toggle_ = nullptr;
    ui::Label* echo_label_ = nullptr;
    ui::Slider* slider_ = nullptr;
    ui::Slider* volume_slider_ = nullptr;
    ui::ProgressBar* progress_ = nullptr;
    ui::Label* slider_label_ = nullptr;
    ui::ListBox* list_box_ = nullptr;

    int click_count_ = 0;
    bool dark_ = false;
    int accent_index_ = 0;
    bool syncing_ui_ = false;
    ui::Timer animation_timer_;
};

ui::Panel& GalleryRoot::addCard(ui::Widget& parent) {
    auto& card = parent.emplaceChild<ui::Panel>();
    card.setBackgroundRole(ui::ColorRole::Surface);
    card.setBorderRole(ui::ColorRole::Border);
    card.setCornerRadius(14.0f);
    card.setPadding(ui::Insets::all(18.0f));
    card.setLayout<ui::BoxLayout>(ui::Orientation::Vertical, 10.0f);
    return card;
}

void GalleryRoot::addEyebrow(ui::Widget& card, std::string text) {
    auto& label = card.emplaceChild<ui::Label>(std::move(text));
    label.setFont(label.theme().fonts.smallText.withWeight(ui::FontWeight::SemiBold));
    label.setColorRole(ui::ColorRole::Accent);
}

void GalleryRoot::build() {
    application_ = ui::Application::instance();
    setPadding(ui::Insets::all(0.0f));
    setBackgroundRole(std::nullopt);
    auto* layout = setLayout<ui::BoxLayout>(ui::Orientation::Vertical, 0.0f);
    layout->setMargins(ui::Insets::all(0.0f));

    buildMenuBar(*this);

    // Thin separator between the menu strip and the branded header.
    emplaceChild<ui::Separator>();

    auto& header = emplaceChild<ui::Panel>();
    header.setBackgroundRole(ui::ColorRole::Surface);
    header.setBorderRole(ui::ColorRole::Border);
    header.setCornerRadius(0.0f);
    header.setPadding(ui::Insets{24.0f, 12.0f, 24.0f, 12.0f});
    auto* header_layout = header.setLayout<ui::BoxLayout>(ui::Orientation::Horizontal, 14.0f);
    header_layout->setMargins(ui::Insets::all(0.0f));

    auto& mark = header.emplaceChild<AuroraMark>(40.0f);
    mark.setLayoutAlignment(ui::Align::Center);

    auto& title_column = header.emplaceChild<ui::Panel>();
    title_column.setMinimumSize({210.0f, 0.0f});
    title_column.setPadding(ui::Insets::all(0.0f));
    title_column.setLayout<ui::BoxLayout>(ui::Orientation::Vertical, 0.0f);
    title_column.setLayoutAlignment(ui::Align::Center);
    auto& title = title_column.emplaceChild<ui::Label>("Aurora UI");
    title.setFont(title.theme().fonts.title);
    auto& subtitle = title_column.emplaceChild<ui::Label>("C++23 · Win32 · GDI+");
    subtitle.setFont(subtitle.theme().fonts.smallText);
    subtitle.setColorRole(ui::ColorRole::TextSecondary);

    auto& header_spacer = header.emplaceChild<ui::Spacer>();
    header_spacer.setLayoutStretch(1);

    theme_button_ = &header.emplaceChild<ui::Button>("Dark mode");
    theme_button_->setVariant(ui::ButtonVariant::Ghost);
    theme_button_->setLayoutAlignment(ui::Align::Center);
    theme_button_->clicked.connect([this] { setDarkTheme(!dark_); });

    auto& about_button = header.emplaceChild<ui::Button>("About");
    about_button.setVariant(ui::ButtonVariant::Ghost);
    about_button.setLayoutAlignment(ui::Align::Center);
    about_button.clicked.connect([this] { showAboutDialog(); });

    auto& body = emplaceChild<ui::Panel>();
    body.setBackgroundRole(std::nullopt);
    body.setPadding(ui::Insets::all(0.0f));
    body.setLayoutStretch(1);
    auto* body_layout = body.setLayout<ui::BoxLayout>(ui::Orientation::Horizontal, 18.0f);
    body_layout->setMargins(ui::Insets{24.0f, 20.0f, 24.0f, 20.0f});

    buildSidebar(body);
    buildMain(body);
    buildStatusBar(*this);

    buildMenus();
    updateThemeWidgets();

    // A tiny animation so the gallery feels alive in interactive mode.
    animation_timer_.start(std::chrono::milliseconds(80));
    animation_timer_.timeout.connect([this] {
        if (progress_ == nullptr) {
            return;
        }
        const float phase = static_cast<float>(GetTickCount64() % 4000) / 4000.0f;
        progress_->setValue(0.55f + 0.35f * std::sin(phase * 6.2831853f));
    });
}

void GalleryRoot::buildMenuBar(ui::Panel& root) {
    menu_bar_ = &root.emplaceChild<ui::MenuBar>();
}

void GalleryRoot::buildMenus() {
    if (menu_bar_ == nullptr) {
        return;
    }
    ui::Menu& file = menu_bar_->addMenu("File");
    file.addItem("About Aurora UI", [this] { showAboutDialog(); });
    file.addSeparator();
    file.addItem("Quit", [this] { window_.close(); }, "Alt+F4");

    ui::Menu& view = menu_bar_->addMenu("View");
    view.addItem("Light theme", [this] { setDarkTheme(false); });
    view.addItem("Dark theme", [this] { setDarkTheme(true); });
    view.addSeparator();
    view.addItem("Reset accent", [this] {
        accent_index_ = 0;
        if (accent_combo_ != nullptr) {
            syncing_ui_ = true;
            accent_combo_->setCurrentIndex(0);
            syncing_ui_ = false;
        }
        applyThemeNow();
        setStatus("Accent reset to Aurora Blue");
    });

    ui::Menu& help = menu_bar_->addMenu("Help");
    help.addItem("Show about dialog", [this] { showAboutDialog(); });
}

void GalleryRoot::buildSidebar(ui::Panel& body) {
    auto& sidebar = body.emplaceChild<ui::Panel>();
    sidebar.setBackgroundRole(ui::ColorRole::Surface);
    sidebar.setBorderRole(ui::ColorRole::Border);
    sidebar.setCornerRadius(14.0f);
    sidebar.setPadding(ui::Insets::all(16.0f));
    sidebar.setMinimumSize({248.0f, 0.0f});
    sidebar.setMaximumSize({248.0f, 1.0e7f});
    sidebar.setLayout<ui::BoxLayout>(ui::Orientation::Vertical, 10.0f);

    auto& nav_label = sidebar.emplaceChild<ui::Label>("NAVIGATION");
    nav_label.setFont(nav_label.theme().fonts.smallText.withWeight(ui::FontWeight::SemiBold));
    nav_label.setColorRole(ui::ColorRole::TextSecondary);

    const char* nav_titles[] = {"Overview", "Inputs", "Data & scrolling"};
    for (int index = 0; index < 3; ++index) {
        auto& nav = sidebar.emplaceChild<ui::Button>(nav_titles[index]);
        nav.setVariant(ui::ButtonVariant::Ghost);
        nav.clicked.connect([this, index] {
            if (tabs_ != nullptr) {
                tabs_->setCurrentIndex(index);
                setStatus(std::format("Switched to \"{}\"", tabs_->tabTitle(index)));
            }
        });
    }

    sidebar.emplaceChild<ui::Separator>();

    auto& appearance_label = sidebar.emplaceChild<ui::Label>("APPEARANCE");
    appearance_label.setFont(appearance_label.theme().fonts.smallText.withWeight(ui::FontWeight::SemiBold));
    appearance_label.setColorRole(ui::ColorRole::TextSecondary);

    dark_check_ = &sidebar.emplaceChild<ui::CheckBox>("Dark appearance");
    dark_check_->toggled.connect([this](bool checked) {
        if (syncing_ui_) {
            return;
        }
        setDarkTheme(checked);
    });

    auto& accent_label = sidebar.emplaceChild<ui::Label>("Accent color");
    accent_label.setFont(accent_label.theme().fonts.smallText);
    accent_label.setColorRole(ui::ColorRole::TextSecondary);

    accent_combo_ = &sidebar.emplaceChild<ui::ComboBox>();
    accent_combo_->addItem("Aurora Blue");
    accent_combo_->addItem("Violet");
    accent_combo_->addItem("Emerald");
    accent_combo_->addItem("Amber");
    accent_combo_->setCurrentIndex(0);
    accent_combo_->currentChanged.connect([this](int index) {
        if (syncing_ui_) {
            return;
        }
        accent_index_ = index;
        applyThemeNow();
        setStatus(std::format("Accent: {}", accent_combo_->currentText()));
    });

    auto& tips = sidebar.emplaceChild<ui::Panel>();
    tips.setBackgroundRole(ui::ColorRole::SurfaceAlt);
    tips.setCornerRadius(10.0f);
    tips.setPadding(ui::Insets::all(12.0f));
    tips.setLayout<ui::BoxLayout>(ui::Orientation::Vertical, 5.0f);
    auto& tips_title = tips.emplaceChild<ui::Label>("QUICK TIPS");
    tips_title.setFont(tips_title.theme().fonts.smallText.withWeight(ui::FontWeight::SemiBold));
    tips_title.setColorRole(ui::ColorRole::TextSecondary);
    for (const char* tip : {"Tab / Shift+Tab: focus", "Space: activate control", "Ctrl+Tab: switch page",
                            "Menus open with a click"}) {
        auto& line = tips.emplaceChild<ui::Label>(std::format("• {}", tip));
        line.setFont(line.theme().fonts.smallText);
        line.setColorRole(ui::ColorRole::TextSecondary);
    }

    auto& spacer = sidebar.emplaceChild<ui::Spacer>();
    spacer.setLayoutStretch(1);

    const float scale = window_.scale();
    const int dpi = window_.dpi();
    auto& dpi_label = sidebar.emplaceChild<ui::Label>(
        screenshot_ ? "Offscreen preview" : std::format("{} DPI · {:.0f}% scaling", dpi, scale * 100.0f));
    dpi_label.setFont(dpi_label.theme().fonts.smallText);
    dpi_label.setColorRole(ui::ColorRole::TextSecondary);

    auto& version_label = sidebar.emplaceChild<ui::Label>("Aurora UI " AURORA_GALLERY_VERSION " · MIT");
    version_label.setFont(version_label.theme().fonts.smallText);
    version_label.setColorRole(ui::ColorRole::TextDisabled);
}

void GalleryRoot::buildMain(ui::Panel& body) {
    auto& main = body.emplaceChild<ui::Panel>();
    main.setBackgroundRole(std::nullopt);
    main.setPadding(ui::Insets::all(0.0f));
    main.setLayoutStretch(1);
    main.setLayout<ui::BoxLayout>(ui::Orientation::Vertical, 16.0f);

    auto& hero = main.emplaceChild<ui::Panel>();
    hero.setBackgroundRole(ui::ColorRole::Surface);
    hero.setBorderRole(ui::ColorRole::Border);
    hero.setCornerRadius(16.0f);
    hero.setPadding(ui::Insets::all(24.0f));
    auto* hero_layout = hero.setLayout<ui::BoxLayout>(ui::Orientation::Horizontal, 24.0f);
    hero_layout->setMargins(ui::Insets::all(0.0f));

    auto& hero_left = hero.emplaceChild<ui::Panel>();
    hero_left.setBackgroundRole(std::nullopt);
    hero_left.setPadding(ui::Insets::all(0.0f));
    hero_left.setLayoutStretch(1);
    hero_left.setLayout<ui::BoxLayout>(ui::Orientation::Vertical, 10.0f);

    addEyebrow(hero_left, "C++23 · NATIVE WINDOWS · GDI+");
    auto& heading = hero_left.emplaceChild<ui::Label>("Native Windows UIs, modern C++.");
    heading.setFont(heading.theme().fonts.heading);
    auto& description = hero_left.emplaceChild<ui::Label>(
        "Aurora is a from-scratch retained-mode widget toolkit: a real widget tree, "
        "layout engine, event bubbling, theming and DPI-aware GDI+ painting.");
    description.setWrap(true);
    description.setFont(description.theme().fonts.body);
    description.setColorRole(ui::ColorRole::TextSecondary);
    description.setFixedSize({500.0f, 44.0f});

    auto& hero_buttons = hero_left.emplaceChild<ui::Panel>();
    hero_buttons.setBackgroundRole(std::nullopt);
    hero_buttons.setPadding(ui::Insets::all(0.0f));
    hero_buttons.setLayout<ui::BoxLayout>(ui::Orientation::Horizontal, 10.0f);

    hero_primary_ = &hero_buttons.emplaceChild<ui::Button>("Increment");
    hero_primary_->setVariant(ui::ButtonVariant::Primary);
    hero_primary_->clicked.connect([this] {
        ++click_count_;
        if (counter_label_ != nullptr) {
            counter_label_->setText(std::format("Clicks: {}", click_count_));
        }
        setStatus(std::format("Primary button clicked {} time(s)", click_count_));
    });

    auto& ghost = hero_buttons.emplaceChild<ui::Button>("Reset");
    ghost.setVariant(ui::ButtonVariant::Ghost);
    ghost.clicked.connect([this] {
        click_count_ = 0;
        if (counter_label_ != nullptr) {
            counter_label_->setText("Clicks: 0");
        }
        setStatus("Counter reset");
    });

    auto& danger = hero_buttons.emplaceChild<ui::Button>("Ask first");
    danger.setVariant(ui::ButtonVariant::Danger);
    danger.clicked.connect([this] {
        const ui::DialogResult result = ui::MessageDialog::show(
            &window_, "Confirm action", "Delete the demo project?\nThis cannot be undone.",
            ui::MessageBoxButtons::OkCancel);
        setStatus(result == ui::DialogResult::Accepted ? "Dialog accepted" : "Dialog cancelled");
    });

    auto& stats = hero_left.emplaceChild<ui::Label>("Widgets   ·   layouts   ·   themes");
    stats.setFont(stats.theme().fonts.smallText);
    stats.setColorRole(ui::ColorRole::TextSecondary);

    auto& art = hero.emplaceChild<HeroArt>();
    art.setLayoutAlignment(ui::Align::Center);

    tabs_ = &main.emplaceChild<ui::TabView>();
    tabs_->setLayoutStretch(1);
    buildOverviewPage(*tabs_);
    buildInputsPage(*tabs_);
    buildDataPage(*tabs_);
    buildAdvancedPage(*tabs_);
    tabs_->currentChanged.connect([this](int index) {
        if (index >= 0) {
            setStatus(std::format("Tab: {}", tabs_->tabTitle(index)));
        }
    });
}

void GalleryRoot::buildOverviewPage(ui::TabView& tabs) {
    auto page = std::make_unique<ui::Panel>();
    page->setBackgroundRole(std::nullopt);
    page->setPadding(ui::Insets::all(0.0f));
    page->setLayout<ui::GridLayout>(4, 14.0f);
    ui::Panel* page_ptr = page.get();
    tabs.addTab("Overview", std::move(page));

    auto& buttons_card = addCard(*page_ptr);
    buttons_card.setMinimumSize({154.0f, 0.0f});
    addEyebrow(buttons_card, "BUTTONS");
    auto& buttons_title = buttons_card.emplaceChild<ui::Label>("Button styles");
    buttons_title.setFont(buttons_title.theme().fonts.bodyStrong);
    const std::pair<const char*, ui::ButtonVariant> variants[] = {
        {"Default", ui::ButtonVariant::Default},
        {"Primary", ui::ButtonVariant::Primary},
        {"Ghost", ui::ButtonVariant::Ghost},
        {"Danger", ui::ButtonVariant::Danger},
    };
    for (const auto& [title_text, variant] : variants) {
        auto& button = buttons_card.emplaceChild<ui::Button>(title_text);
        button.setVariant(variant);
        button.clicked.connect([this, name = std::string(title_text)] {
            setStatus(std::format("{} button clicked", name));
        });
    }
    counter_label_ = &buttons_card.emplaceChild<ui::Label>("Clicks: 0");
    counter_label_->setFont(counter_label_->theme().fonts.smallText);
    counter_label_->setColorRole(ui::ColorRole::TextSecondary);
    auto& buttons_hint = buttons_card.emplaceChild<ui::Label>("Space / Enter");
    buttons_hint.setFont(buttons_hint.theme().fonts.smallText);
    buttons_hint.setColorRole(ui::ColorRole::TextDisabled);

    auto& selection_card = addCard(*page_ptr);
    selection_card.setMinimumSize({166.0f, 0.0f});
    addEyebrow(selection_card, "SELECTION");
    auto& selection_title = selection_card.emplaceChild<ui::Label>("Checks & radios");
    selection_title.setFont(selection_title.theme().fonts.bodyStrong);
    auto& animations = selection_card.emplaceChild<ui::CheckBox>("Animations");
    animations.setChecked(true);
    animations.toggled.connect([this](bool checked) {
        setStatus(checked ? "Animations enabled" : "Animations disabled");
    });
    selection_card.emplaceChild<ui::CheckBox>("Compact");
    auto& plan_label = selection_card.emplaceChild<ui::Label>("Plan");
    plan_label.setFont(plan_label.theme().fonts.smallText);
    plan_label.setColorRole(ui::ColorRole::TextSecondary);
    auto& free = selection_card.emplaceChild<ui::RadioButton>("Free");
    auto& pro = selection_card.emplaceChild<ui::RadioButton>("Pro");
    auto& enterprise = selection_card.emplaceChild<ui::RadioButton>("Team");
    pro.setChecked(true);
    for (auto* radio : {&free, &pro, &enterprise}) {
        radio->toggled.connect([this, radio](bool checked) {
            if (checked) {
                setStatus(std::format("Plan: {}", radio->text()));
            }
        });
    }
    auto& selection_hint = selection_card.emplaceChild<ui::Label>("Choose one plan");
    selection_hint.setFont(selection_hint.theme().fonts.smallText);
    selection_hint.setColorRole(ui::ColorRole::TextDisabled);

    auto& inputs_card = addCard(*page_ptr);
    addEyebrow(inputs_card, "TEXT INPUT");
    auto& inputs_title = inputs_card.emplaceChild<ui::Label>("Text input");
    inputs_title.setFont(inputs_title.theme().fonts.bodyStrong);
    name_box_ = &inputs_card.emplaceChild<ui::TextBox>();
    name_box_->setPlaceholder("Your name…");
    name_box_->setText("Ada");
    echo_label_ = &inputs_card.emplaceChild<ui::Label>("Hello, Ada");
    echo_label_->setFont(echo_label_->theme().fonts.smallText);
    echo_label_->setColorRole(ui::ColorRole::Accent);
    name_box_->textChanged.connect([this] {
        echo_label_->setText(std::format("Hello, {}", name_box_->text()));
        setStatus("Text changed");
    });
    password_box_ = &inputs_card.emplaceChild<ui::TextBox>();
    password_box_->setPlaceholder("Password");
    password_box_->setPassword(true);
    password_box_->setText("hunter2");
    password_box_->setEnabled(false);
    password_toggle_ = &inputs_card.emplaceChild<ui::CheckBox>("Enable password");
    password_toggle_->toggled.connect([this](bool checked) {
        password_box_->setEnabled(checked);
        setStatus(checked ? "Password field enabled" : "Password field disabled");
    });
    auto& input_hint = inputs_card.emplaceChild<ui::Label>("Caret, selection & clipboard");
    input_hint.setFont(input_hint.theme().fonts.smallText);
    input_hint.setColorRole(ui::ColorRole::TextDisabled);

    auto& feedback_card = addCard(*page_ptr);
    addEyebrow(feedback_card, "FEEDBACK");
    auto& feedback_title = feedback_card.emplaceChild<ui::Label>("Slider & progress");
    feedback_title.setFont(feedback_title.theme().fonts.bodyStrong);
    slider_ = &feedback_card.emplaceChild<ui::Slider>();
    slider_->setRange(0.0f, 100.0f);
    slider_->setValue(64.0f);
    slider_->setStep(1.0f);
    slider_label_ = &feedback_card.emplaceChild<ui::Label>("64%");
    slider_label_->setFont(slider_label_->theme().fonts.smallText);
    slider_label_->setColorRole(ui::ColorRole::TextSecondary);
    progress_ = &feedback_card.emplaceChild<ui::ProgressBar>();
    progress_->setShowText(true);
    progress_->setValue(0.64f);
    slider_->valueChanged.connect([this](float value) {
        progress_->setValue(value / 100.0f);
        slider_label_->setText(std::format("{:.0f}%", value));
        setStatus(std::format("Slider value {:.0f}", value));
    });
    auto& feedback_hint = feedback_card.emplaceChild<ui::Label>("Drag or use arrow keys");
    feedback_hint.setFont(feedback_hint.theme().fonts.smallText);
    feedback_hint.setColorRole(ui::ColorRole::TextDisabled);
}

void GalleryRoot::buildInputsPage(ui::TabView& tabs) {
    auto page = std::make_unique<ui::Panel>();
    page->setBackgroundRole(std::nullopt);
    page->setPadding(ui::Insets::all(0.0f));
    page->setLayout<ui::BoxLayout>(ui::Orientation::Horizontal, 16.0f);
    ui::Panel* page_ptr = page.get();
    tabs.addTab("Inputs", std::move(page));

    auto& form_card = addCard(*page_ptr);
    form_card.setLayoutStretch(1);
    addEyebrow(form_card, "FORM");
    auto& form_title = form_card.emplaceChild<ui::Label>("A small settings form");
    form_title.setFont(form_title.theme().fonts.bodyStrong);

    auto& form = form_card.emplaceChild<ui::Panel>();
    form.setBackgroundRole(std::nullopt);
    form.setPadding(ui::Insets::all(0.0f));
    form.setLayoutStretch(1);
    form.setLayout<ui::GridLayout>(2, 10.0f);

    const auto add_form_label = [&form](const char* text) -> ui::Label& {
        auto& label = form.emplaceChild<ui::Label>(text);
        label.setColorRole(ui::ColorRole::TextSecondary);
        label.setLayoutAlignment(ui::Align::Center);
        return label;
    };
    add_form_label("Display name");
    auto& display_name = form.emplaceChild<ui::TextBox>();
    display_name.setPlaceholder("Ada Lovelace");
    add_form_label("Email");
    auto& email = form.emplaceChild<ui::TextBox>();
    email.setPlaceholder("ada@example.com");
    add_form_label("Role");
    auto& role = form.emplaceChild<ui::ComboBox>();
    role.addItem("Engineer");
    role.addItem("Designer");
    role.addItem("Researcher");
    role.setCurrentIndex(0);
    add_form_label("Notifications");
    auto& notifications = form.emplaceChild<ui::CheckBox>("Email me about releases");
    notifications.setChecked(true);
    add_form_label("Volume");
    volume_slider_ = &form.emplaceChild<ui::Slider>();
    volume_slider_->setRange(0.0f, 100.0f);
    volume_slider_->setValue(72.0f);
    volume_slider_->valueChanged.connect([this](float value) {
        setStatus(std::format("Volume {:.0f}", value));
    });

    auto& actions = form_card.emplaceChild<ui::Panel>();
    actions.setBackgroundRole(std::nullopt);
    actions.setPadding(ui::Insets::all(0.0f));
    actions.setLayout<ui::BoxLayout>(ui::Orientation::Horizontal, 10.0f);
    auto& save = actions.emplaceChild<ui::Button>("Save settings");
    save.setVariant(ui::ButtonVariant::Primary);
    save.clicked.connect([this] { setStatus("Settings saved (demo only)"); });
    auto& cancel = actions.emplaceChild<ui::Button>("Cancel");
    cancel.setVariant(ui::ButtonVariant::Ghost);
    cancel.clicked.connect([this] { setStatus("Changes discarded"); });
}

void GalleryRoot::buildDataPage(ui::TabView& tabs) {
    auto page = std::make_unique<ui::Panel>();
    page->setBackgroundRole(std::nullopt);
    page->setPadding(ui::Insets::all(0.0f));
    page->setLayout<ui::BoxLayout>(ui::Orientation::Horizontal, 16.0f);
    ui::Panel* page_ptr = page.get();
    tabs.addTab("Data & scrolling", std::move(page));

    auto& list_card = addCard(*page_ptr);
    list_card.setLayoutStretch(1);
    addEyebrow(list_card, "LIST");
    auto& list_title = list_card.emplaceChild<ui::Label>("Installed components");
    list_title.setFont(list_title.theme().fonts.bodyStrong);
    list_box_ = &list_card.emplaceChild<ui::ListBox>();
    list_box_->setLayoutStretch(1);
    for (const char* item : {"Application", "Window", "Widget", "BoxLayout", "GridLayout", "FlowLayout",
                             "Painter", "Theme", "Label", "Button", "CheckBox", "RadioButton", "TextBox",
                             "Slider", "ProgressBar", "ScrollView", "TabView", "MenuBar", "Dialog"}) {
        list_box_->addItem(item);
    }
    list_box_->setCurrentIndex(0);
    list_box_->currentChanged.connect([this](int index) {
        if (index >= 0) {
            setStatus(std::format("Selected: {}", list_box_->items()[static_cast<std::size_t>(index)]));
        }
    });

    auto& notes_card = addCard(*page_ptr);
    notes_card.setLayoutStretch(1);
    addEyebrow(notes_card, "SCROLL VIEW");
    auto& notes_title = notes_card.emplaceChild<ui::Label>("Release notes");
    notes_title.setFont(notes_title.theme().fonts.bodyStrong);

    auto& scroll = notes_card.emplaceChild<ui::ScrollView>();
    scroll.setLayoutStretch(1);
    auto content = std::make_unique<ui::Panel>();
    content->setBackgroundRole(std::nullopt);
    content->setPadding(ui::Insets::all(0.0f));
    content->setLayout<ui::BoxLayout>(ui::Orientation::Vertical, 8.0f);
    auto* content_ptr = content.get();
    for (int index = 0; index < 10; ++index) {
        auto& line = content_ptr->emplaceChild<ui::Label>(std::format(
            "0.1.{}  —  Widget #{:02d} is part of the initial Aurora UI preview build.", index, index + 1));
        line.setFont(line.theme().fonts.smallText);
        line.setColorRole(index % 2 == 0 ? ui::ColorRole::Text : ui::ColorRole::TextSecondary);
    }
    auto& footer = content_ptr->emplaceChild<ui::Label>("EOF · thank you for scrolling");
    footer.setFont(footer.theme().fonts.smallText);
    footer.setColorRole(ui::ColorRole::TextDisabled);
    scroll.setContent(std::move(content));
}

void GalleryRoot::buildAdvancedPage(ui::TabView& tabs) {
    auto page = std::make_unique<ui::Panel>();
    page->setBackgroundRole(std::nullopt);
    page->setPadding(ui::Insets::all(0.0f));
    page->setLayout<ui::BoxLayout>(ui::Orientation::Horizontal, 16.0f);
    ui::Panel* page_ptr = page.get();
    tabs.addTab("Advanced controls", std::move(page));

    auto& chart_card = addCard(*page_ptr);
    chart_card.setLayoutStretch(1);
    addEyebrow(chart_card, "CHART");
    auto& chart_title = chart_card.emplaceChild<ui::Label>("Weekly activity");
    chart_title.setFont(chart_title.theme().fonts.bodyStrong);
    auto& chart = chart_card.emplaceChild<ui::Chart>();
    chart.setLayoutStretch(1);
    chart.setChartType(ui::ChartType::Bar);
    chart.setValues({12.0, 28.0, 19.0, 35.0, 24.0, 41.0, 30.0});
    chart.valuesChanged.connect([this] { setStatus("Chart values updated"); });

    auto& props_card = addCard(*page_ptr);
    props_card.setLayoutStretch(1);
    addEyebrow(props_card, "PROPERTY GRID");
    auto& props_title = props_card.emplaceChild<ui::Label>("Component properties");
    props_title.setFont(props_title.theme().fonts.bodyStrong);
    auto& grid = props_card.emplaceChild<ui::PropertyGrid>();
    grid.setLayoutStretch(1);
    grid.setProperties({{"Appearance", "Background", "#FFFFFF"},
                        {"Appearance", "Foreground", "#1F2937"},
                        {"Layout", "Width", "320 px"},
                        {"Layout", "Height", "180 px"},
                        {"Behavior", "Visible", "true"}});
    grid.selectionChanged.connect([this](int index) {
        setStatus(std::format("Property row {}", index));
    });

    auto& color_card = addCard(*page_ptr);
    addEyebrow(color_card, "COLOR PICKER");
    auto& color_title = color_card.emplaceChild<ui::Label>("Accent palette");
    color_title.setFont(color_title.theme().fonts.bodyStrong);
    auto& picker = color_card.emplaceChild<ui::ColorPicker>();
    picker.colorChanged.connect([this](ui::Color color) {
        setStatus(std::format("Accent RGB({}, {}, {})", color.r, color.g, color.b));
    });
}

void GalleryRoot::buildStatusBar(ui::Panel& root) {
    status_bar_ = &root.emplaceChild<ui::StatusBar>();
    status_bar_->setText("Ready · use the menus, tabs and controls");
    status_bar_->setRightText(screenshot_ ? "Aurora UI " AURORA_GALLERY_VERSION :
        std::format("Aurora UI " AURORA_GALLERY_VERSION "   ·   {} DPI   ·   {:.0f}% scaling", window_.dpi(),
                                          window_.scale() * 100.0f));
}

void GalleryRoot::applyAccentToTheme(ui::Theme& theme) const {
    theme.palette.accent = accentColor(accent_index_, false, false);
    theme.palette.accentHover = accentColor(accent_index_, true, false);
    theme.palette.accentPressed = accentColor(accent_index_, false, true);
    theme.palette.selection = theme.palette.accent.withAlphaF(0.25f);
    theme.palette.focusRing = theme.palette.accent.withAlphaF(0.40f);
}

void GalleryRoot::applyThemeNow() {
    if (application_ == nullptr) {
        return;
    }
    ui::Theme theme = dark_ ? ui::Theme::dark() : ui::Theme::light();
    applyAccentToTheme(theme);
    application_->setTheme(std::move(theme));  // Applies to every live window.
    updateThemeWidgets();
    window_.update();
}

void GalleryRoot::setDarkTheme(bool dark) {
    if (dark_ == dark) {
        return;
    }
    dark_ = dark;
    applyThemeNow();
    setStatus(dark ? "Dark theme applied" : "Light theme applied");
}

void GalleryRoot::updateThemeWidgets() {
    syncing_ui_ = true;
    if (dark_check_ != nullptr) {
        dark_check_->setChecked(dark_);
    }
    if (theme_button_ != nullptr) {
        theme_button_->setText(dark_ ? "Light mode" : "Dark mode");
    }
    syncing_ui_ = false;
}

void GalleryRoot::setStatus(std::string text) {
    if (status_bar_ != nullptr) {
        status_bar_->setText(std::move(text));
    }
}

void GalleryRoot::showAboutDialog() {
    ui::Dialog dialog("About Aurora UI", {480.0f, 300.0f});
    auto body = std::make_unique<ui::Panel>();
    body->setBackgroundRole(std::nullopt);
    body->setPadding(ui::Insets::all(0.0f));
    body->setLayout<ui::BoxLayout>(ui::Orientation::Vertical, 12.0f);
    auto& title = body->emplaceChild<ui::Label>("Aurora UI");
    title.setFont(title.theme().fonts.heading);
    auto& version = body->emplaceChild<ui::Label>("Version " AURORA_GALLERY_VERSION " · MIT licensed");
    version.setFont(version.theme().fonts.smallText);
    version.setColorRole(ui::ColorRole::TextSecondary);
    auto& description = body->emplaceChild<ui::Label>(
        "A C++23 Windows UI toolkit written from scratch: widget tree, layout engine, "
        "event bubbling, focus management, theming, DPI-aware GDI+ rendering and a "
        "growing set of self-painted controls.");
    description.setWrap(true);
    description.setFont(description.theme().fonts.body);
    description.setFixedSize({400.0f, 92.0f});
    dialog.setBodyWidget(std::move(body));
    dialog.addButton("Close", ui::DialogResult::Rejected);
    (void)dialog.exec(&window_);
    setStatus("About dialog closed");
}

void GalleryRoot::renderDialogScreenshot(const std::filesystem::path& file) {
    ui::Dialog dialog("About Aurora UI", {480.0f, 300.0f});
    auto body = std::make_unique<ui::Panel>();
    body->setBackgroundRole(std::nullopt);
    body->setPadding(ui::Insets::all(0.0f));
    body->setLayout<ui::BoxLayout>(ui::Orientation::Vertical, 12.0f);
    auto& title = body->emplaceChild<ui::Label>("Aurora UI");
    title.setFont(title.theme().fonts.heading);
    auto& version = body->emplaceChild<ui::Label>("Version " AURORA_GALLERY_VERSION " · MIT licensed");
    version.setFont(version.theme().fonts.smallText);
    version.setColorRole(ui::ColorRole::TextSecondary);
    auto& description = body->emplaceChild<ui::Label>(
        "A C++23 Windows UI toolkit written from scratch: widget tree, layout engine, "
        "event bubbling, focus management, theming, DPI-aware GDI+ rendering and a "
        "growing set of self-painted controls.");
    description.setWrap(true);
    description.setFont(description.theme().fonts.body);
    description.setFixedSize({400.0f, 92.0f});
    dialog.setBodyWidget(std::move(body));
    dialog.addButton("Close", ui::DialogResult::Rejected);
    const ui::Status status = dialog.saveScreenshot(file, 1.0f);
    if (!status) {
        std::fprintf(stderr, "dialog screenshot failed: %s\n", status.error().toString().c_str());
    }
}

int runScreenshotMode(ui::Window& window, GalleryRoot& gallery, const std::filesystem::path& output_dir) {
    std::error_code error;
    std::filesystem::create_directories(output_dir, error);
    if (error) {
        std::fprintf(stderr, "cannot create screenshot directory '%s'\n", output_dir.string().c_str());
        return 1;
    }
    // Force a first layout pass so widget coordinates are valid.
    (void)window.renderToImage(1.0f);

    const auto capture = [&](const std::string& name, float scale) {
        const std::filesystem::path file = output_dir / (name + ".png");
        const ui::Status status = window.saveScreenshot(file, scale);
        if (!status) {
            std::fprintf(stderr, "screenshot '%s' failed: %s\n", file.string().c_str(),
                         status.error().toString().c_str());
        }
    };

    for (const bool dark : {false, true}) {
        gallery.setDarkTheme(dark);
        (void)window.renderToImage(1.0f);  // relayout after the theme switch
        const std::string prefix = dark ? "gallery-dark" : "gallery-light";
        capture(prefix, 1.0f);
        capture(prefix + "@1.5x", 1.5f);
    }

    gallery.setDarkTheme(false);
    (void)window.renderToImage(1.0f);
    const ui::Point primary = gallery.heroPrimaryButton().mapToWindow(
        gallery.heroPrimaryButton().rect().center());
    window.dispatchMouseMove(primary);
    capture("gallery-light-hover", 1.0f);
    (void)window.renderToImage(1.0f);

    const ui::Point text_box = gallery.nameTextBox().mapToWindow(gallery.nameTextBox().rect().center());
    window.dispatchMousePress(text_box);
    window.dispatchMouseRelease(text_box);
    (void)window.renderToImage(1.0f);
    capture("gallery-light-focus", 1.0f);

    gallery.setDarkTheme(true);
    (void)window.renderToImage(1.0f);
    window.dispatchMouseMove(primary);
    capture("gallery-dark-hover", 1.0f);

    gallery.setDarkTheme(false);
    (void)window.renderToImage(1.0f);
    gallery.renderDialogScreenshot(output_dir / "gallery-dialog.png");

    std::printf("screenshots written to %s\n", output_dir.string().c_str());
    return 0;
}

int runInteractive(ui::Application& application, ui::Window& window) {
    // Fit the window to the current monitor in DIPs.
    RECT work{};
    if (::SystemParametersInfoW(SPI_GETWORKAREA, 0, &work, 0) != FALSE) {
        const float scale = window.scale();
        const float available_width = static_cast<float>(work.right - work.left) / scale;
        const float available_height = static_cast<float>(work.bottom - work.top) / scale;
        const ui::Size target{std::max(920.0f, std::min(kDesignWidth, available_width - 32.0f)),
                              std::max(580.0f, std::min(kDesignHeight, available_height - 32.0f))};
        window.setSize(target);
        window.centerOnScreen();
    }
    window.show();
    return application.run();
}

}  // namespace

int WINAPI wWinMain(HINSTANCE /*instance*/, HINSTANCE /*previous*/, PWSTR /*command_line*/, int /*show*/) {
    int wide_argc = 0;
    LPWSTR* wide_argv = ::CommandLineToArgvW(::GetCommandLineW(), &wide_argc);
    std::vector<std::string> args;
    if (wide_argv != nullptr) {
        for (int index = 1; index < wide_argc; ++index) {
            args.push_back(ui::wideToUtf8(wide_argv[index]));
        }
        ::LocalFree(wide_argv);
    }
    std::filesystem::path screenshot_dir;
    std::filesystem::path style_path;
    bool direct2d = false;
    bool dxgi = false;
    bool d2d_present = false;
    for (std::size_t index = 0; index < args.size(); ++index) {
        if (args[index] == "--screenshot" && index + 1 < args.size()) {
            screenshot_dir = args[index + 1];
        } else if (args[index] == "--style" && index + 1 < args.size()) {
            style_path = args[index + 1];
        } else if (args[index] == "--direct2d") {
            direct2d = true;
        }
    }

    try {
        if (!screenshot_dir.empty()) aurora_test::backgroundWindows();
        ui::Application application("Aurora UI Gallery");
        if (!style_path.empty()) {
            const ui::Result<ui::StyleSheet> style = ui::loadStyleSheetFromFile(style_path);
            if (!style) {
                std::fprintf(stderr, "style load failed: %s\n", style.error().message.c_str());
                return 1;
            }
            ui::setGlobalStyleSheet(*style);
        }
        ui::Window window(ui::WindowOptions{
            .title = "Aurora UI — Gallery",
            .size = {kDesignWidth, kDesignHeight},
            .minimumSize = {900.0f, 560.0f},
            .resizable = true,
            .centered = true,
            .direct2d_text = direct2d,
            .dxgi_present = dxgi,
            .d2d_present = d2d_present,
        });
        auto gallery = std::make_unique<GalleryRoot>(window, !screenshot_dir.empty());
        GalleryRoot* gallery_ptr = gallery.get();
        window.setContent(std::move(gallery));
        gallery_ptr->build();
        gallery_ptr->applyThemeNow();

        if (!screenshot_dir.empty()) {
            return runScreenshotMode(window, *gallery_ptr, screenshot_dir);
        }
        return runInteractive(application, window);
    } catch (const std::exception& error) {
        std::fprintf(stderr, "gallery failed: %s\n", error.what());
        if (screenshot_dir.empty()) ::MessageBoxA(nullptr, error.what(), "Aurora UI Gallery — error", MB_OK | MB_ICONERROR);
        return 1;
    }
}



