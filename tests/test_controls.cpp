#include "../tools/test_windows.inc"
#include <cstdio>

import std;
import aurora;

#include "aurora_test.inc"

// Control-level integration tests for the basic interactive widgets:
// Button, CheckBox, RadioButton, Slider and ProgressBar.
//
// Every test creates a hidden window (the single Application instance is owned
// by test_main.cpp) and drives the widgets through the synthetic input
// dispatchers, exactly like test_window.cpp does. Controls are positioned with
// fixed geometry inside the window content, so no layout run is required before
// hit testing; mapToWindow() translates local coordinates for the dispatcher.



namespace {

namespace ui = aurora;

constexpr float kWindowWidth = 320.0f;
constexpr float kWindowHeight = 240.0f;

ui::WindowOptions makeOptions() {
    return ui::WindowOptions{
        .title = "Aurora UI control test window",
        .size = {kWindowWidth, kWindowHeight},
        .minimumSize = {160.0f, 120.0f},
        .resizable = false,
        .centered = false,  // never touch the desktop / monitor configuration
        .startMaximized = false,
        .darkTitleBar = false,
        .frame = ui::WindowFrame::Standard,
        .topMost = false,
        .toolWindow = true,
    };
}

// Center of a widget in window (content) coordinates.
ui::Point centerInWindow(const ui::Widget& widget) {
    return widget.mapToWindow(widget.rect().center());
}

// One full left-button click at a window-space position: press then release.
void clickAt(ui::Window& window, ui::Point position) {
    window.dispatchMousePress(position);
    window.dispatchMouseRelease(position);
}

}  // namespace

TEST_CASE("controls.button_mouse_click") {
    ui::Window window(makeOptions());
    auto& button = window.content().emplaceChild<ui::Button>("OK");
    button.setGeometry({40.0f, 40.0f, 120.0f, 36.0f});

    int clicks = 0;
    ui::Connection connection = button.clicked.connect([&clicks] { ++clicks; });
    CHECK(connection.connected());

    const ui::Point center = centerInWindow(button);
    CHECK(window.widgetAt(center) == &button);

    // Press inside, release outside: the press is cancelled, no click.
    window.dispatchMousePress(center);
    CHECK(button.isPressed());
    window.dispatchMouseRelease({250.0f, 210.0f});
    CHECK(!button.isPressed());
    CHECK_EQ(clicks, 0);

    // Press + release inside: exactly one click.
    clickAt(window, center);
    CHECK_EQ(clicks, 1);

    // Keyboard activation while focused: Space and Enter both click.
    button.setFocus();
    CHECK(button.hasFocus());
    window.dispatchKeyPress(ui::Key::Space);
    CHECK_EQ(clicks, 2);
    window.dispatchKeyPress(ui::Key::Enter);
    CHECK_EQ(clicks, 3);
    window.dispatchKeyRelease(ui::Key::Enter);
    CHECK_EQ(clicks, 3);

    // Disabled buttons are not hit-tested, do not take focus and never click.
    button.setEnabled(false);
    CHECK(!button.isEnabled());
    CHECK(!button.hasFocus());
    CHECK(window.widgetAt(center) != &button);
    clickAt(window, center);
    window.dispatchKeyPress(ui::Key::Space);
    window.dispatchKeyPress(ui::Key::Enter);
    CHECK_EQ(clicks, 3);

    button.setEnabled(true);
    CHECK(window.widgetAt(center) == &button);
    clickAt(window, center);
    CHECK_EQ(clicks, 4);
}

TEST_CASE("controls.button_properties_and_painting") {
    ui::Window window(makeOptions());
    auto& button = window.content().emplaceChild<ui::Button>("Save");
    CHECK_EQ(button.text(), std::string("Save"));
    button.setText("Cancel");
    CHECK_EQ(button.text(), std::string("Cancel"));
    CHECK_EQ(button.variant(), ui::ButtonVariant::Default);

    button.setVariant(ui::ButtonVariant::Primary);
    CHECK_EQ(button.variant(), ui::ButtonVariant::Primary);
    CHECK(!button.isDefault());
    button.setDefault(true);
    CHECK(button.isDefault());

    // Height follows the theme's control metric; the width never goes below
    // the hard minimum so short captions stay clickable.
    CHECK_NEAR(button.sizeHint().height, window.theme().metrics.controlHeight, 0.01f);
    CHECK(button.sizeHint().width >= 76.0f);

    button.setGeometry({20.0f, 20.0f, 120.0f, 36.0f});
    const ui::Image image = window.renderToImage(1.0f);
    REQUIRE(!image.isNull());
    CHECK_EQ(aurora::roundToInt(image.size().width), aurora::roundToInt(window.size().width));
    // A primary button paints its accent fill, so the button area differs from
    // the window background.
    CHECK(image.pixelAt(30, 30) != window.theme().palette.window);
}

TEST_CASE("controls.checkbox_toggle_and_signals") {
    ui::Window window(makeOptions());
    auto& check = window.content().emplaceChild<ui::CheckBox>("Enable animations");
    check.setGeometry({20.0f, 20.0f, 180.0f, 24.0f});

    std::vector<bool> toggles;
    int clicks = 0;
    ui::Connection toggled_connection =
        check.toggled.connect([&toggles](bool state) { toggles.push_back(state); });
    ui::Connection clicked_connection = check.clicked.connect([&clicks] { ++clicks; });
    CHECK(toggled_connection.connected());
    CHECK(clicked_connection.connected());
    CHECK(!check.isChecked());

    const ui::Point center = centerInWindow(check);
    clickAt(window, center);
    CHECK(check.isChecked());
    CHECK_EQ(clicks, 1);
    REQUIRE(toggles.size() == 1);
    CHECK(toggles[0]);

    // The click moved focus to the check box; Space toggles it back.
    CHECK(check.hasFocus());
    window.dispatchKeyPress(ui::Key::Space);
    CHECK(!check.isChecked());
    REQUIRE(toggles.size() == 2);
    CHECK(!toggles[1]);

    // Programmatic changes emit, identical values are a no-op.
    check.setChecked(true);
    CHECK_EQ(toggles.size(), 3);
    check.toggle();
    CHECK_EQ(toggles.size(), 4);

    // Press inside + release outside is a cancel: state and signals unchanged.
    window.dispatchMousePress(center);
    window.dispatchMouseRelease({250.0f, 210.0f});
    CHECK_EQ(toggles.size(), 4);

    // Disabled check boxes ignore mouse and keyboard input.
    check.setEnabled(false);
    clickAt(window, center);
    window.dispatchKeyPress(ui::Key::Space);
    CHECK_EQ(toggles.size(), 4);
    CHECK(!check.hasFocus());
}

TEST_CASE("controls.radio_button_group_exclusive") {
    ui::Window window(makeOptions());
    auto& first = window.content().emplaceChild<ui::RadioButton>("Free");
    auto& second = window.content().emplaceChild<ui::RadioButton>("Pro");
    first.setGeometry({20.0f, 20.0f, 140.0f, 24.0f});
    second.setGeometry({20.0f, 60.0f, 140.0f, 24.0f});

    using Toggle = std::pair<std::string, bool>;
    std::vector<Toggle> events;
    first.toggled.connect([&events](bool state) { events.emplace_back("first", state); });
    second.toggled.connect([&events](bool state) { events.emplace_back("second", state); });

    CHECK(!first.isChecked());
    CHECK(!second.isChecked());

    clickAt(window, centerInWindow(first));
    CHECK(first.isChecked());
    CHECK(!second.isChecked());
    REQUIRE(events.size() == 1);
    CHECK_EQ(events[0].first, std::string("first"));
    CHECK(events[0].second);

    // Checking the second radio unchecks its sibling first: the sibling emits
    // toggled(false) before the newly checked radio emits toggled(true).
    clickAt(window, centerInWindow(second));
    CHECK(second.isChecked());
    CHECK(!first.isChecked());
    REQUIRE(events.size() == 3);
    CHECK_EQ(events[1].first, std::string("first"));
    CHECK(!events[1].second);
    CHECK_EQ(events[2].first, std::string("second"));
    CHECK(events[2].second);

    // Re-checking the already checked radio emits nothing.
    second.setFocus();
    CHECK(second.hasFocus());
    window.dispatchKeyPress(ui::Key::Space);
    CHECK_EQ(events.size(), 3);

    // Space on another focused radio moves the selection.
    first.setFocus();
    window.dispatchKeyPress(ui::Key::Space);
    CHECK(first.isChecked());
    CHECK(!second.isChecked());
    REQUIRE(events.size() == 5);
    CHECK_EQ(events[3].first, std::string("second"));
    CHECK(!events[3].second);
    CHECK_EQ(events[4].first, std::string("first"));
    CHECK(events[4].second);

    // Radios under different parents belong to independent groups.
    auto& left = window.content().emplaceChild<ui::Panel>();
    auto& right = window.content().emplaceChild<ui::Panel>();
    left.setGeometry({20.0f, 100.0f, 120.0f, 80.0f});
    right.setGeometry({160.0f, 100.0f, 120.0f, 80.0f});
    auto& left_radio = left.emplaceChild<ui::RadioButton>("A");
    auto& right_radio = right.emplaceChild<ui::RadioButton>("B");
    left_radio.setGeometry({0.0f, 0.0f, 110.0f, 24.0f});
    right_radio.setGeometry({0.0f, 0.0f, 110.0f, 24.0f});
    left_radio.setChecked(true);
    right_radio.setChecked(true);
    CHECK(left_radio.isChecked());
    CHECK(right_radio.isChecked());
}

TEST_CASE("controls.slider_mouse_drag_keyboard") {
    ui::Window window(makeOptions());
    auto& slider = window.content().emplaceChild<ui::Slider>();
    slider.setGeometry({20.0f, 40.0f, 200.0f, 28.0f});
    slider.setRange(0.0f, 100.0f);
    slider.setStep(1.0f);
    slider.setValue(0.0f);

    std::vector<float> values;
    ui::Connection connection = slider.valueChanged.connect([&values](float value) { values.push_back(value); });
    CHECK(connection.connected());

    // The horizontal track is inset by the thumb radius (8 DIP each side), so
    // the middle of the track sits at local x = 8 + 184 * 0.5 = 100.
    const ui::Point middle = slider.mapToWindow({100.0f, 14.0f});
    clickAt(window, middle);
    CHECK_NEAR(slider.value(), 50.0f, 1.0f);
    REQUIRE(!values.empty());
    CHECK_NEAR(values.back(), slider.value(), 1.0e-4f);

    // Press and drag past both ends: the value clamps to [minimum, maximum].
    window.dispatchMousePress(middle);
    window.dispatchMouseMove(slider.mapToWindow({-60.0f, 14.0f}));
    CHECK_EQ(slider.value(), 0.0f);
    window.dispatchMouseMove(slider.mapToWindow({300.0f, 14.0f}));
    CHECK_EQ(slider.value(), 100.0f);
    window.dispatchMouseRelease(slider.mapToWindow({300.0f, 14.0f}));
    CHECK_EQ(slider.value(), 100.0f);

    // Keyboard stepping uses setStep().
    slider.setValue(50.0f);
    slider.setFocus();
    CHECK(slider.hasFocus());
    window.dispatchKeyPress(ui::Key::Right);
    CHECK_NEAR(slider.value(), 51.0f, 1.0e-3f);
    window.dispatchKeyPress(ui::Key::Left);
    CHECK_NEAR(slider.value(), 50.0f, 1.0e-3f);
    window.dispatchKeyPress(ui::Key::Up);
    CHECK_NEAR(slider.value(), 51.0f, 1.0e-3f);
    window.dispatchKeyPress(ui::Key::Down);
    CHECK_NEAR(slider.value(), 50.0f, 1.0e-3f);
    window.dispatchKeyPress(ui::Key::Home);
    CHECK_EQ(slider.value(), 0.0f);
    window.dispatchKeyPress(ui::Key::End);
    CHECK_EQ(slider.value(), 100.0f);
    window.dispatchKeyPress(ui::Key::PageDown);
    CHECK_EQ(slider.value(), 90.0f);
    window.dispatchKeyPress(ui::Key::PageUp);
    CHECK_EQ(slider.value(), 100.0f);

    // setValue() clamps but does not snap to the step.
    slider.setValue(-25.0f);
    CHECK_EQ(slider.value(), 0.0f);
    slider.setValue(250.0f);
    CHECK_EQ(slider.value(), 100.0f);
    slider.setValue(42.5f);
    CHECK_NEAR(slider.value(), 42.5f, 1.0e-4f);

    // A reversed range is normalized by swapping the bounds.
    slider.setRange(80.0f, 20.0f);
    CHECK_EQ(slider.minimum(), 20.0f);
    CHECK_EQ(slider.maximum(), 80.0f);
    CHECK_NEAR(slider.value(), 42.5f, 1.0e-4f);
}

TEST_CASE("controls.slider_vertical_orientation") {
    ui::Window window(makeOptions());
    auto& slider = window.content().emplaceChild<ui::Slider>(ui::Orientation::Vertical);
    slider.setGeometry({40.0f, 20.0f, 28.0f, 200.0f});
    slider.setRange(0.0f, 100.0f);
    slider.setStep(1.0f);
    slider.setValue(50.0f);

    // Vertical sliders grow upwards: minimum at the bottom, maximum at the top.
    clickAt(window, slider.mapToWindow({14.0f, 4.0f}));
    CHECK_NEAR(slider.value(), 100.0f, 1.0f);
    clickAt(window, slider.mapToWindow({14.0f, 196.0f}));
    CHECK_EQ(slider.value(), 0.0f);
    clickAt(window, slider.mapToWindow({14.0f, 100.0f}));
    CHECK_NEAR(slider.value(), 50.0f, 1.0f);
}

TEST_CASE("controls.progress_bar_clamps") {
    ui::Window window(makeOptions());
    auto& bar = window.content().emplaceChild<ui::ProgressBar>();
    bar.setGeometry({20.0f, 20.0f, 200.0f, 8.0f});

    CHECK_EQ(bar.value(), 0.0f);
    bar.setValue(-1.0f);
    CHECK_EQ(bar.value(), 0.0f);
    bar.setValue(2.0f);
    CHECK_EQ(bar.value(), 1.0f);
    bar.setValue(0.25f);
    CHECK_NEAR(bar.value(), 0.25f, 1.0e-6f);
    bar.setValue(0.25f);
    CHECK_NEAR(bar.value(), 0.25f, 1.0e-6f);

    CHECK(!bar.showText());
    CHECK_NEAR(bar.sizeHint().height, 8.0f, 0.01f);
    bar.setShowText(true);
    CHECK(bar.showText());
    CHECK_NEAR(bar.sizeHint().height, 20.0f, 0.01f);

    const ui::Image image = window.renderToImage(1.0f);
    REQUIRE(!image.isNull());
    // Outside the bar the window background is untouched.
    CHECK_EQ(image.pixelAt(10, 10), window.theme().palette.window);
}

TEST_CASE("controls.delete_later_from_click_callback") {
    ui::Window window(makeOptions());
    auto& panel = window.content().emplaceChild<ui::Panel>();
    panel.setGeometry({0.0f, 0.0f, kWindowWidth, kWindowHeight});
    auto& button = panel.emplaceChild<ui::Button>("Delete me");
    button.setGeometry({20.0f, 20.0f, 120.0f, 36.0f});
    button.clicked.connect([&button] { button.deleteLater(); });

    const ui::Point center = button.mapToWindow({60.0f, 18.0f});
    window.dispatchMousePress(center);
    window.dispatchMouseRelease(center);
    CHECK_EQ(panel.childCount(), 1);

    if (ui::Application* application = ui::Application::instance(); application != nullptr) {
        (void)application->processEvents();
    }
    CHECK_EQ(panel.childCount(), 0);
}

TEST_CASE("controls.tool_bar_composition") {
    ui::Window window(makeOptions());
    auto& bar = window.content().emplaceChild<ui::ToolBar>();
    bar.setGeometry({0.0f, 0.0f, 300.0f, 48.0f});
    auto& run = bar.addButton("Run");
    bar.addSeparator();
    bar.addSpacer();
    CHECK_EQ(bar.childCount(), 3);
    CHECK_EQ(run.text(), std::string("Run"));
    CHECK_EQ(run.parent(), &bar);
    const ui::Image image = window.renderToImage(1.0f);
    REQUIRE(!image.isNull());
}

TEST_CASE("controls.ribbon_tab_contains_toolbar") {
    ui::Window window(makeOptions());
    auto& ribbon = window.content().emplaceChild<ui::Ribbon>();
    ribbon.setGeometry({0.0f, 0.0f, 320.0f, 100.0f});
    auto& home = ribbon.addTab("Home");
    auto& run = home.addButton("Run");
    CHECK_EQ(ribbon.tabCount(), 1);
    CHECK_EQ(ribbon.tabTitle(0), std::string_view("Home"));
    CHECK_EQ(home.childCount(), 1);
    CHECK_EQ(run.text(), std::string("Run"));
    const ui::Image image = window.renderToImage(1.0f);
    REQUIRE(!image.isNull());
}

TEST_CASE("controls.rich_text_label_runs") {
    ui::Window window(makeOptions());
    auto& label = window.content().emplaceChild<ui::RichTextLabel>();
    label.setGeometry({10.0f, 10.0f, 280.0f, 24.0f});
    label.setRuns({
        ui::TextRun{.text = "Normal "},
        ui::TextRun{.text = "bold", .bold = true},
        ui::TextRun{.text = " red", .color = ui::Color::fromRgb(200, 0, 0)},
    });
    CHECK_EQ(label.runs().size(), 3u);
    CHECK(label.sizeHint().width > 0.0f);
    label.appendRun(ui::TextRun{.text = "!"});
    CHECK_EQ(label.runs().size(), 4u);
    const ui::Image image = window.renderToImage(1.0f);
    REQUIRE(!image.isNull());
}

TEST_CASE("controls.rich_text_editor_editing") {
    ui::Window window(makeOptions());
    auto& editor = window.content().emplaceChild<ui::RichTextEditor>();
    editor.setGeometry({10.0f, 10.0f, 300.0f, 36.0f});
    editor.setRuns({
        ui::TextRun{.text = "Hello "},
        ui::TextRun{.text = "world", .bold = true},
    });
    CHECK_EQ(editor.text(), std::string("Hello world"));
    editor.setFocus();
    window.dispatchKeyPress(ui::Key::End);
    editor.setBold(false);
    editor.setColor(ui::Color::fromRgb(200, 0, 0));
    window.dispatchTextInput("!");
    CHECK_EQ(editor.text(), std::string("Hello world!"));
    CHECK_EQ(editor.runs().size(), 3u);
    CHECK(editor.runs().back().color.has_value());
    window.dispatchKeyPress(ui::Key::Backspace);
    CHECK_EQ(editor.text(), std::string("Hello world"));
    const ui::Image image = window.renderToImage(1.0f);
    REQUIRE(!image.isNull());
}

TEST_CASE("controls.cxx_api_version") {
    static_assert(ui::kCxxApiVersion == 400);
    CHECK_EQ(ui::kCxxApiVersion, 400u);
}

TEST_CASE("controls.dxgi_present_smoke") {
    ui::WindowOptions options = makeOptions();
    options.dxgi_present = true;
    ui::Window window(options);
    auto& label = window.content().emplaceChild<ui::Label>("DXGI present");
    label.setGeometry({10.0f, 10.0f, 200.0f, 24.0f});
    window.show();
    if (auto* application = ui::Application::instance(); application != nullptr) {
        (void)application->processEvents();
    }
    const ui::Image image = window.renderToImage(1.0f);
    REQUIRE(!image.isNull());
    window.hide();
}

TEST_CASE("controls.window_opacity") {
    ui::WindowOptions options = makeOptions();
    options.opacity = 0.5f;
    ui::Window window(options);
    CHECK_NEAR(window.opacity(), 0.5f, 1.0e-6f);
    window.show();
    window.setOpacity(0.25f);
    CHECK_NEAR(window.opacity(), 0.25f, 1.0e-6f);
    window.setOpacity(2.0f);
    CHECK_NEAR(window.opacity(), 1.0f, 1.0e-6f);
    window.hide();
}

TEST_CASE("controls.window_fade_transition") {
    ui::WindowOptions options = makeOptions();
    options.opacity = 1.0f;
    ui::Window window(options);
    std::unique_ptr<ui::Animation> fade =
        window.fadeTo(0.0f, std::chrono::milliseconds{100});
    ui::tickAnimations(std::chrono::milliseconds{50});
    CHECK_NEAR(window.opacity(), 0.25f, 0.02f);
    ui::tickAnimations(std::chrono::milliseconds{60});
    CHECK_NEAR(window.opacity(), 0.0f, 1.0e-6f);
}

TEST_CASE("controls.print_preview_dialog") {
    ui::Window source(makeOptions());
    auto& label = source.content().emplaceChild<ui::Label>("Preview source");
    label.setGeometry({10.0f, 10.0f, 200.0f, 24.0f});
    ui::PrintPreviewDialog dialog(source);
    CHECK(!dialog.previewImage().isNull());
    const ui::Image image = dialog.renderToImage(1.0f);
    REQUIRE(!image.isNull());

    ui::ImageView view;
    view.setImage(dialog.previewImage());
    view.setStretch(false);
    CHECK(!view.image().isNull());
    CHECK(!view.stretch());
}

TEST_CASE("controls.print_preview_pages") {
    ui::Window source(makeOptions());
    auto& label = source.content().emplaceChild<ui::Label>("Page source");
    label.setGeometry({10.0f, 10.0f, 200.0f, 24.0f});
    const ui::Image page = source.renderToImage(1.0f);
    ui::PrintPreviewDialog dialog(std::vector<ui::Image>{page, page});
    CHECK_EQ(dialog.pageCount(), 2);
    CHECK_EQ(dialog.pageIndex(), 0);
    dialog.setPage(1);
    CHECK_EQ(dialog.pageIndex(), 1);
    CHECK(!dialog.previewImage().isNull());
    dialog.setPage(99);
    CHECK_EQ(dialog.pageIndex(), 1);
    dialog.setPage(-5);
    CHECK_EQ(dialog.pageIndex(), 0);
    const ui::Image image = dialog.renderToImage(1.0f);
    REQUIRE(!image.isNull());
}

TEST_CASE("controls.d2d_present_smoke") {
    ui::WindowOptions options = makeOptions();
    options.d2d_present = true;
    ui::Window window(options);
    auto& label = window.content().emplaceChild<ui::Label>("D2D present");
    label.setGeometry({10.0f, 10.0f, 200.0f, 24.0f});
    window.show();
    if (auto* application = ui::Application::instance(); application != nullptr) {
        (void)application->processEvents();
    }
    const ui::Image image = window.renderToImage(1.0f);
    REQUIRE(!image.isNull());
    window.hide();
}

TEST_CASE("controls.d2d_vector_renderer") {
    ui::Window window(makeOptions());
    window.show();
    if (auto* application = ui::Application::instance(); application != nullptr) {
        (void)application->processEvents();
    }
    ui::D2DRenderer renderer;
    const bool began = renderer.begin(window.nativeHandle(), {240.0f, 120.0f});
    CHECK(began);
    if (began) {
        renderer.clear(ui::Color::fromRgb(20, 20, 20));
        renderer.fillRect({10.0f, 10.0f, 100.0f, 40.0f}, ui::Color::fromRgb(40, 90, 200));
        renderer.drawRect({10.0f, 10.0f, 100.0f, 40.0f}, ui::Color::fromRgb(240, 240, 240));
        renderer.drawLine({0.0f, 0.0f}, {200.0f, 100.0f}, ui::Color::fromRgb(255, 0, 0));
        renderer.drawText({10.0f, 60.0f, 200.0f, 30.0f}, "Aurora D2D", ui::Color::fromRgb(255, 255, 255));
        renderer.end();
    }
    window.hide();
}

TEST_CASE("controls.pdf_export") {
    const std::filesystem::path path = "aurora-p17-export.pdf";
    std::filesystem::remove(path);
    ui::PdfDocument empty_document;
    CHECK(!empty_document.save(path).has_value());

    ui::PdfDocument document;
    const ui::Image image = ui::Image::create(32, 24);
    REQUIRE(!image.isNull());
    document.addImagePage(image, {32.0f, 24.0f});
    document.addImagePage(ui::Image{});
    CHECK_EQ(document.pageCount(), 1);
    REQUIRE(document.save(path).has_value());
    REQUIRE(std::filesystem::exists(path));
    std::string bytes;
    {
        std::ifstream stream(path, std::ios::binary);
        bytes.assign(std::istreambuf_iterator<char>(stream), std::istreambuf_iterator<char>());
    }
    CHECK(bytes.starts_with("%PDF-1.4"));
    CHECK(bytes.find("/Count 1") != std::string::npos);
    CHECK(bytes.find("/MediaBox [0 0 32 24]") != std::string::npos);
    CHECK(bytes.find("/Root 1 0 R") != std::string::npos);
    CHECK(bytes.ends_with("%%EOF\n"));

    const auto validate_xref = [](const std::string& content, int pages) {
        const std::size_t startxref = content.rfind("startxref\n");
        REQUIRE(startxref != std::string::npos);
        const std::size_t offset = std::stoull(content.substr(startxref + 10));
        REQUIRE(offset < content.size());
        CHECK(content.compare(offset, 5, "xref\n") == 0);
        const std::size_t header_end = content.find('\n', offset + 5);
        REQUIRE(header_end != std::string::npos);
        std::istringstream header(content.substr(offset + 5, header_end - offset - 5));
        int first_object = -1;
        int object_count = 0;
        header >> first_object >> object_count;
        CHECK_EQ(first_object, 0);
        CHECK_EQ(object_count, 3 + pages * 3);
        std::size_t entry = header_end + 1 + 20;  // skip the object-0 free entry
        for (int index = 1; index < object_count; ++index) {
            REQUIRE(entry + 20 <= content.size());
            const std::size_t object_offset =
                std::stoull(content.substr(entry, 10));
            const std::string prefix = std::to_string(index) + " 0 obj";
            REQUIRE(object_offset + prefix.size() <= content.size());
            CHECK(content.compare(object_offset, prefix.size(), prefix) == 0);
            entry += 20;
        }
    };
    validate_xref(bytes, 1);

    document.addImagePage(image);
    CHECK_EQ(document.pageCount(), 2);
    REQUIRE(document.save(path).has_value());
    std::string two_bytes;
    {
        std::ifstream two_pages(path, std::ios::binary);
        two_bytes.assign(std::istreambuf_iterator<char>(two_pages),
                         std::istreambuf_iterator<char>());
    }
    CHECK(two_bytes.find("/Count 2") != std::string::npos);
    validate_xref(two_bytes, 2);
    std::filesystem::remove(path);
}

TEST_CASE("controls.toast_lifecycle") {
    ui::Window window(makeOptions());
    auto& toast = window.content().emplaceChild<ui::Toast>("Board archived", std::chrono::milliseconds{5000});
    toast.setTitle("Aurora Notes");
    toast.setActionText("Undo");
    toast.setGeometry({40.0f, 40.0f, 360.0f, 78.0f});
    int dismissed = 0;
    int actions = 0;
    const ui::Connection dismissed_connection = toast.dismissed.connect([&] { ++dismissed; });
    const ui::Connection action_connection = toast.actionTriggered.connect([&] { ++actions; });
    CHECK(!toast.isPresented());
    toast.present();
    CHECK(toast.isPresented());
    CHECK(toast.isVisible());
    const ui::Image image = window.renderToImage(1.0f);
    REQUIRE(!image.isNull());
    toast.dismiss();
    CHECK(!toast.isPresented());
    CHECK(!toast.isVisible());
    CHECK_EQ(dismissed, 1);
    toast.dismiss();
    CHECK_EQ(dismissed, 1);
    toast.present();
    toast.activateAction();
    CHECK_EQ(actions, 1);
    CHECK(!toast.isVisible());
    (void)dismissed_connection;
    (void)action_connection;
}

TEST_CASE("controls.print_pagination") {
    ui::Window window(makeOptions());
    window.setSize({320.0f, 1200.0f});
    window.content().emplaceChild<ui::Panel>().setGeometry({0.0f, 0.0f, 320.0f, 1200.0f});
    ui::PrintPageSettings settings;
    CHECK_EQ(settings.first_page, 0);
    CHECK_EQ(settings.last_page, -1);
    CHECK_EQ(settings.copies, 1);
    settings.page_size = {400.0f, 400.0f};
    settings.margins = {20.0f, 20.0f, 20.0f, 20.0f};
    std::vector<ui::Image> pages = window.renderPrintPages(settings);
    CHECK(pages.size() >= 3);
    if (!pages.empty()) {
        CHECK_EQ(pages.front().size().width, 400.0f);
        CHECK_EQ(pages.front().size().height, 400.0f);
    }
    ui::PrintPreviewDialog dialog(std::move(pages));
    CHECK(dialog.pageCount() >= 3);
    dialog.setPage(1);
    CHECK_EQ(dialog.pageIndex(), 1);
}

TEST_CASE("controls.rich_text_selection_formatting") {
    ui::Window window(makeOptions());
    auto& editor = window.content().emplaceChild<ui::RichTextEditor>();
    editor.setGeometry({10.0f, 10.0f, 320.0f, 36.0f});
    editor.setRuns({ui::TextRun{.text = "Hello world"}});
    editor.setSelectionRange(0, 5);
    CHECK(editor.hasSelection());
    CHECK_EQ(editor.selectedText(), std::string("Hello"));
    CHECK_EQ(editor.selectionStart(), 0);
    CHECK_EQ(editor.selectionEnd(), 5);
    editor.setSelectionBold(true);
    CHECK(editor.runs().size() >= 2u);
    CHECK(editor.runs().front().bold);
    CHECK_EQ(editor.selectedText(), std::string("Hello"));
    editor.selectAll();
    CHECK_EQ(editor.selectedText(), std::string("Hello world"));
    editor.setSelectionColor(ui::Color::fromRgb(200, 0, 0));
    CHECK(editor.runs().front().color.has_value());
    editor.clearSelection();
    CHECK(!editor.hasSelection());
    const ui::Image image = window.renderToImage(1.0f);
    REQUIRE(!image.isNull());
}

TEST_CASE("controls.gpu_adapter_enumeration") {
    const std::vector<ui::GpuAdapterInfo> adapters = ui::enumerateGpuAdapters();
    CHECK(!adapters.empty());
    for (const ui::GpuAdapterInfo& adapter : adapters) {
        CHECK(!adapter.name.empty());
    }
}

TEST_CASE("controls.window_overlay_composition") {
    ui::WindowOptions options = makeOptions();
    ui::Window overlay_source(options);
    auto& overlay_panel = overlay_source.content().emplaceChild<ui::Panel>();
    overlay_panel.setGeometry({0.0f, 0.0f, 320.0f, 200.0f});
    overlay_panel.setBackgroundColor(ui::Color::fromRgb(0, 0, 255));
    const ui::Image blue = overlay_source.renderToImage(1.0f);

    ui::Window base(options);
    auto& base_panel = base.content().emplaceChild<ui::Panel>();
    base_panel.setGeometry({0.0f, 0.0f, 320.0f, 200.0f});
    base_panel.setBackgroundColor(ui::Color::fromRgb(255, 0, 0));
    base.setOverlayImage(blue, 0.5f);
    CHECK_NEAR(base.overlayOpacity(), 0.5f, 1.0e-6f);
    const ui::Image composite = base.renderToImage(1.0f);
    REQUIRE(!composite.isNull());
    const ui::Color pixel = composite.pixelAt(20, 20);
    CHECK(pixel.r > 80);
    CHECK(pixel.b > 0);
    base.clearOverlayImage();
    CHECK_NEAR(base.overlayOpacity(), 1.0f, 1.0e-6f);
}




TEST_CASE("controls.dxgi_gpu_adapter_present_smoke") {
    ui::WindowOptions options = makeOptions();
    options.dxgi_present = true;
    options.gpu_adapter = 0;
    ui::Window window(options);
    auto& label = window.content().emplaceChild<ui::Label>("Adapter 0");
    label.setGeometry({10.0f, 10.0f, 200.0f, 24.0f});
    window.show();
    if (auto* application = ui::Application::instance(); application != nullptr) {
        (void)application->processEvents();
    }
    const ui::Image image = window.renderToImage(1.0f);
    REQUIRE(!image.isNull());
    window.hide();
}

TEST_CASE("controls.rich_text_ime_and_find_replace") {
    ui::Window window(makeOptions());
    auto& editor = window.content().emplaceChild<ui::RichTextEditor>();
    editor.setGeometry({10.0f, 10.0f, 320.0f, 36.0f});
    editor.setRuns({ui::TextRun{.text = "Hello world hello"}});
    editor.setFocus();
    window.dispatchComposition("\xE4\xBD\xA0\xE5\xA5\xBD", 2);
    CHECK(editor.isComposing());
    CHECK_EQ(editor.composition(), std::string("\xE4\xBD\xA0\xE5\xA5\xBD"));
    CHECK_EQ(editor.text(), std::string("Hello world hello"));
    window.dispatchTextInput("\xE4\xBD\xA0\xE5\xA5\xBD");
    CHECK(!editor.isComposing());
    CHECK_EQ(editor.text(), std::string("\xE4\xBD\xA0\xE5\xA5\xBDHello world hello"));
    CHECK(editor.findText("world"));
    CHECK_EQ(editor.selectedText(), std::string("world"));
    CHECK(editor.findText("Hello", false));
    CHECK_EQ(editor.selectedText(), std::string("Hello"));
    CHECK(editor.findNext(false));
    CHECK_EQ(editor.selectedText(), std::string("hello"));
    CHECK_EQ(editor.replaceAll("hello", "bye", false), 2);
    CHECK_EQ(editor.text(), std::string("\xE4\xBD\xA0\xE5\xA5\xBD") + "bye world bye");
}


TEST_CASE("controls.rich_text_paragraphs") {
    ui::Window window(makeOptions());
    auto& editor = window.content().emplaceChild<ui::RichTextEditor>();
    editor.setGeometry({10.0f, 10.0f, 320.0f, 80.0f});
    editor.setRuns({ui::TextRun{.text = "a\nbb"}});
    editor.setFocus();
    CHECK_EQ(editor.text(), std::string("a\nbb"));
    const ui::Image image = window.renderToImage(1.0f);
    REQUIRE(!image.isNull());
    window.dispatchKeyPress(ui::Key::Down);
    window.dispatchTextInput("X");
    CHECK_EQ(editor.text(), std::string("a\nXbb"));
    window.dispatchKeyPress(ui::Key::End);
    window.dispatchKeyPress(ui::Key::Enter);
    window.dispatchTextInput("c");
    CHECK_EQ(editor.text(), std::string("a\nXbb\nc"));
    CHECK(!window.renderToImage(1.0f).isNull());
}

TEST_CASE("controls.rich_text_label_multiline") {
    ui::Window window(makeOptions());
    auto& label = window.content().emplaceChild<ui::RichTextLabel>();
    label.setGeometry({10.0f, 10.0f, 240.0f, 80.0f});
    label.setRuns({ui::TextRun{.text = "first\nsecond\nthird"}});
    const ui::Size compact = label.sizeHint();
    label.setLineSpacing(12.0f);
    label.setParagraphSpacing(4.0f);
    const ui::Size spaced = label.sizeHint();
    CHECK(spaced.height > compact.height);
    label.setListStyle(ui::ListStyle::Bullet);
    const ui::Size bulleted = label.sizeHint();
    CHECK(bulleted.width > spaced.width);
    label.setTextAlignment(ui::TextHAlign::Center);
    CHECK(label.textAlignment() == ui::TextHAlign::Center);
    CHECK_EQ(label.lineSpacing(), 12.0f);
    CHECK_EQ(label.paragraphSpacing(), 4.0f);
    CHECK(label.listStyle() == ui::ListStyle::Bullet);
    const ui::Image rendered = window.renderToImage(1.0f);
    REQUIRE(!rendered.isNull());
}

TEST_CASE("controls.rich_text_inline_image") {
    ui::D2DRenderer image_renderer;
    REQUIRE(image_renderer.beginOffscreen({16.0f, 16.0f}));
    image_renderer.clear(ui::Color::fromRgb(255, 0, 0));
    image_renderer.end();
    const ui::Image image = image_renderer.toImage();
    REQUIRE(!image.isNull());

    ui::Window window(makeOptions());
    auto& label = window.content().emplaceChild<ui::RichTextLabel>();
    label.setGeometry({10.0f, 10.0f, 100.0f, 24.0f});
    label.appendRun(ui::TextRun{.text = "A"});
    label.appendImage(image, {16.0f, 16.0f});
    const ui::Image rendered = window.renderToImage(1.0f);
    REQUIRE(!rendered.isNull());
    const ui::Color pixel = rendered.pixelAt(30, 20);
    CHECK_EQ(pixel, ui::Color::fromRgb(255, 0, 0));
}


TEST_CASE("controls.rich_text_editor_image") {
    ui::D2DRenderer image_renderer;
    REQUIRE(image_renderer.beginOffscreen({16.0f, 16.0f}));
    image_renderer.clear(ui::Color::fromRgb(0, 200, 0));
    image_renderer.end();
    const ui::Image image = image_renderer.toImage();
    REQUIRE(!image.isNull());
    ui::Window window(makeOptions());
    auto& editor = window.content().emplaceChild<ui::RichTextEditor>();
    editor.setGeometry({20.0f, 20.0f, 320.0f, 60.0f});
    editor.insertImage(image, {16.0f, 16.0f});
    CHECK_EQ(editor.runs().size(), 1u);
    CHECK(editor.runs().front().image.has_value());
    editor.selectAll();
    editor.setSelectionBold(true);
    editor.setSelectionItalic(true);
    editor.setSelectionColor(ui::Color{255, 0, 0});
    REQUIRE(editor.runs().size() == 1u);
    CHECK(editor.runs().front().image.has_value());
    CHECK_EQ(editor.runs().front().image_size.width, 16.0f);
    const ui::Image rendered = window.renderToImage(1.0f);
    REQUIRE(!rendered.isNull());
    CHECK_EQ(rendered.pixelAt(35, 35), ui::Color::fromRgb(0, 200, 0));
}

TEST_CASE("controls.rich_text_list_style") {
    ui::Window window(makeOptions());
    auto& editor = window.content().emplaceChild<ui::RichTextEditor>();
    editor.setGeometry({20.0f, 20.0f, 320.0f, 80.0f});
    editor.setRuns({ui::TextRun{.text = "one\ntwo"}});
    editor.setListStyle(ui::ListStyle::Bullet);
    CHECK(editor.listStyle() == ui::ListStyle::Bullet);
    const ui::Image bullets = window.renderToImage(1.0f);
    REQUIRE(!bullets.isNull());
    int dark = 0;
    for (int y = 25; y < 60; ++y) {
        for (int x = 22; x < 40; ++x) {
            if (bullets.pixelAt(x, y).r < 160) {
                ++dark;
            }
        }
    }
    CHECK(dark > 0);
    editor.setListStyle(ui::ListStyle::Numbered);
    CHECK(editor.listStyle() == ui::ListStyle::Numbered);
    REQUIRE(!window.renderToImage(1.0f).isNull());
}

TEST_CASE("controls.window_backdrop_smoke") {
    ui::WindowOptions options = makeOptions();
    options.backdrop = ui::WindowBackdrop::Mica;
    ui::Window window(options);
    auto& label = window.content().emplaceChild<ui::Label>("Mica");
    label.setGeometry({10.0f, 10.0f, 120.0f, 24.0f});
    window.show();
    if (auto* application = ui::Application::instance(); application != nullptr) {
        (void)application->processEvents();
    }
    REQUIRE(!window.renderToImage(1.0f).isNull());
    window.hide();
    options.backdrop = ui::WindowBackdrop::Acrylic;
}

TEST_CASE("controls.rich_text_rtl_direction") {
    ui::Window window(makeOptions());
    auto& editor = window.content().emplaceChild<ui::RichTextEditor>();
    editor.setGeometry({20.0f, 20.0f, 320.0f, 60.0f});
    editor.setRuns({ui::TextRun{.text = "\xD9\x85\xD8\xB1\xD8\xAD\xD8\xA8\xD8\xA7"}});
    editor.setTextDirection(ui::TextDirection::RightToLeft);
    CHECK(editor.textDirection() == ui::TextDirection::RightToLeft);
    const ui::Image image = window.renderToImage(1.0f);
    REQUIRE(!image.isNull());
    int min_x = 1000;
    int max_x = 0;
    int dark = 0;
    for (int y = 25; y < 65; ++y) {
        for (int x = 25; x < 335; ++x) {
            if (image.pixelAt(x, y).r < 128) {
                ++dark;
                min_x = std::min(min_x, x);
                max_x = std::max(max_x, x);
            }
        }
    }
    CHECK(dark > 0);
    CHECK(min_x > 150);
    CHECK(max_x > 200);
}


TEST_CASE("controls.rich_text_label_rtl_mixed") {
    ui::Window window(makeOptions());
    auto& label = window.content().emplaceChild<ui::RichTextLabel>();
    label.setGeometry({20.0f, 20.0f, 400.0f, 30.0f});
    label.appendRun(ui::TextRun{.text = "\xD9\x85\xD8\xB1\xD8\xAD\xD8\xA8\xD8\xA7"});
    label.appendRun(ui::TextRun{.text = " ABC"});
    label.setTextDirection(ui::TextDirection::RightToLeft);
    CHECK(label.textDirection() == ui::TextDirection::RightToLeft);
    const ui::Image image = window.renderToImage(1.0f);
    REQUIRE(!image.isNull());
    int max_x = 0;
    int min_x = 1000;
    for (int y = 20; y < 50; ++y) {
        for (int x = 20; x < 420; ++x) {
            if (image.pixelAt(x, y).r < 128) {
                max_x = std::max(max_x, x);
                min_x = std::min(min_x, x);
            }
        }
    }
    CHECK(max_x > 250);
    CHECK(min_x > 20);
}

TEST_CASE("controls.rich_text_editor_rtl_mixed_runs") {
    ui::Window window(makeOptions());
    auto& editor = window.content().emplaceChild<ui::RichTextEditor>();
    editor.setGeometry({20.0f, 20.0f, 320.0f, 60.0f});
    editor.setRuns({ui::TextRun{.text = "\xD9\x85\xD8\xB1\xD8\xAD\xD8\xA8\xD8\xA7"},
                    ui::TextRun{.text = " ABC"}});
    editor.setTextDirection(ui::TextDirection::RightToLeft);
    CHECK(editor.textDirection() == ui::TextDirection::RightToLeft);
    const ui::Image image = window.renderToImage(1.0f);
    REQUIRE(!image.isNull());
    int max_x = 0;
    int dark = 0;
    for (int y = 20; y < 70; ++y) {
        for (int x = 20; x < 340; ++x) {
            if (image.pixelAt(x, y).r < 128) {
                max_x = std::max(max_x, x);
                ++dark;
            }
        }
    }
    CHECK(dark > 0);
    CHECK(max_x > 200);
}

TEST_CASE("controls.rich_text_label_uniform_bidi") {
    ui::Window window(makeOptions());
    auto& label = window.content().emplaceChild<ui::RichTextLabel>();
    label.setGeometry({20.0f, 20.0f, 400.0f, 30.0f});
    label.appendRun(ui::TextRun{.text = "\xD9\x85\xD8\xB1\xD8\xAD\xD8\xA8\xD8\xA7 ABC"});
    const ui::Image image = window.renderToImage(1.0f);
    REQUIRE(!image.isNull());
    int max_x = 0;
    int dark = 0;
    for (int y = 20; y < 50; ++y) {
        for (int x = 20; x < 420; ++x) {
            if (image.pixelAt(x, y).r < 128) {
                max_x = std::max(max_x, x);
                ++dark;
            }
        }
    }
    CHECK(dark > 0);
    CHECK(max_x > 200);
}

TEST_CASE("controls.rich_text_label_multi_run_bidi") {
    ui::Window window(makeOptions());
    auto& label = window.content().emplaceChild<ui::RichTextLabel>();
    label.setGeometry({20.0f, 20.0f, 400.0f, 30.0f});
    label.appendRun(ui::TextRun{.text = "\xD9\x85\xD8\xB1\xD8\xAD\xD8\xA8\xD8\xA7 "});
    label.appendRun(ui::TextRun{.text = "ABC", .bold = true});
    const ui::Image image = window.renderToImage(1.0f);
    REQUIRE(!image.isNull());
    int dark = 0;
    for (int y = 20; y < 50; ++y) {
        for (int x = 20; x < 420; ++x) {
            if (image.pixelAt(x, y).r < 128) {
                ++dark;
            }
        }
    }
    CHECK(dark > 0);
}

TEST_CASE("controls.rich_text_editor_rtl_three_runs") {
    ui::Window window(makeOptions());
    auto& editor = window.content().emplaceChild<ui::RichTextEditor>();
    editor.setGeometry({20.0f, 20.0f, 400.0f, 60.0f});
    editor.setRuns({ui::TextRun{.text = "\xD9\x85\xD8\xB1\xD8\xAD\xD8\xA8\xD8\xA7"},
                    ui::TextRun{.text = " ABC "},
                    ui::TextRun{.text = "\xD7\x90\xD7\x91\xD7\x92"}});
    editor.setTextDirection(ui::TextDirection::RightToLeft);
    const ui::Image image = window.renderToImage(1.0f);
    REQUIRE(!image.isNull());
    int dark = 0;
    for (int y = 20; y < 80; ++y) {
        for (int x = 20; x < 420; ++x) {
            if (image.pixelAt(x, y).r < 128) {
                ++dark;
            }
        }
    }
    CHECK(dark > 0);
}

TEST_CASE("controls.rich_text_editor_caret_rect") {
    ui::Window window(makeOptions());
    auto& editor = window.content().emplaceChild<ui::RichTextEditor>();
    editor.setGeometry({20.0f, 20.0f, 300.0f, 40.0f});
    editor.setRuns({ui::TextRun{.text = "caret"}});
    editor.setFocus();
    editor.setSelectionRange(0, 0);
    REQUIRE(!window.renderToImage(1.0f).isNull());
    const ui::Rect caret = editor.caretRect();
    CHECK(caret.width > 0.0f);
    CHECK(caret.height > 0.0f);
    CHECK(caret.x >= 20.0f);
    CHECK(caret.x <= 320.0f);
}

TEST_CASE("controls.rich_text_editor_rtl_caret") {
    ui::Window window(makeOptions());
    auto& editor = window.content().emplaceChild<ui::RichTextEditor>();
    editor.setGeometry({20.0f, 20.0f, 300.0f, 40.0f});
    const std::string arabic = "\xD9\x85\xD8\xB1\xD8\xAD\xD8\xA8\xD8\xA7";
    editor.setRuns({ui::TextRun{.text = arabic}});
    editor.setTextDirection(ui::TextDirection::RightToLeft);
    editor.setFocus();
    editor.setSelectionRange(0, 0);
    REQUIRE(!window.renderToImage(1.0f).isNull());
    const float start_x = editor.caretRect().x;
    editor.setSelectionRange(static_cast<int>(arabic.size()),
                             static_cast<int>(arabic.size()));
    REQUIRE(!window.renderToImage(1.0f).isNull());
    const float end_x = editor.caretRect().x;
    CHECK(start_x > end_x + 20.0f);
}



TEST_CASE("controls.rich_text_editor_rtl_hit_test") {
    ui::Window window(makeOptions());
    auto& editor = window.content().emplaceChild<ui::RichTextEditor>();
    editor.setGeometry({20.0f, 20.0f, 300.0f, 40.0f});
    const std::string arabic = "\xD9\x85\xD8\xB1\xD8\xAD\xD8\xA8\xD8\xA7";
    editor.setRuns({ui::TextRun{.text = arabic}});
    CHECK_EQ(editor.text().size(), 10u);
    editor.setTextDirection(ui::TextDirection::RightToLeft);
    editor.setFocus();
    window.dispatchMousePress(editor.mapToWindow({290.0f, 25.0f}));
    window.dispatchMouseRelease(editor.mapToWindow({290.0f, 25.0f}));
    CHECK_EQ(editor.selectionStart(), 0);
    window.dispatchMousePress(editor.mapToWindow({30.0f, 25.0f}));
    window.dispatchMouseRelease(editor.mapToWindow({30.0f, 25.0f}));
    CHECK_EQ(editor.selectionStart(), static_cast<int>(arabic.size()));
}


TEST_CASE("controls.rich_text_editor_rtl_selection_paint") {
    ui::Window window(makeOptions());
    auto& editor = window.content().emplaceChild<ui::RichTextEditor>();
    editor.setGeometry({20.0f, 20.0f, 300.0f, 40.0f});
    const std::string arabic = "\xD9\x85\xD8\xB1\xD8\xAD\xD8\xA8\xD8\xA7";
    editor.setRuns({ui::TextRun{.text = arabic}});
    editor.setTextDirection(ui::TextDirection::RightToLeft);
    editor.setFocus();
    editor.setSelectionRange(0, 4);
    const ui::Image selected = window.renderToImage(1.0f);
    editor.clearSelection();
    const ui::Image plain = window.renderToImage(1.0f);
    REQUIRE(!selected.isNull());
    REQUIRE(!plain.isNull());
    int changed = 0;
    for (int y = 20; y < 60; ++y) {
        for (int x = 20; x < 320; ++x) {
            const ui::Color left = selected.pixelAt(x, y);
            const ui::Color right = plain.pixelAt(x, y);
            if (left.r != right.r || left.g != right.g || left.b != right.b) {
                ++changed;
            }
        }
    }
    CHECK(changed > 0);
}

TEST_CASE("controls.color_picker") {
    ui::Window window(makeOptions());
    auto& picker = window.content().emplaceChild<ui::ColorPicker>();
    picker.setGeometry({20.0f, 20.0f, 220.0f, 100.0f});
    picker.setColor({0, 0, 0});
    CHECK_EQ(static_cast<int>(picker.color().r), 0);
    CHECK_EQ(static_cast<int>(picker.color().g), 0);
    int emitted = 0;
    ui::Color last{};
    const ui::Connection connection =
        picker.colorChanged.connect([&](ui::Color color) {
            ++emitted;
            last = color;
        });
    REQUIRE(!window.renderToImage(1.0f).isNull());
    picker.setFocus();
    window.dispatchKeyPress(ui::Key::Right);
    CHECK_EQ(emitted, 1);
    CHECK_EQ(static_cast<int>(last.r), 64);
    CHECK_EQ(static_cast<int>(picker.color().r), 64);
    (void)connection;
}



TEST_CASE("controls.chart") {
    ui::Window window(makeOptions());
    auto& chart = window.content().emplaceChild<ui::Chart>();
    chart.setGeometry({20.0f, 20.0f, 300.0f, 160.0f});
    chart.setChartType(ui::ChartType::Bar);
    int changed = 0;
    const ui::Connection connection = chart.valuesChanged.connect([&]() { ++changed; });
    chart.setValues({1.0, 4.0, 2.0, 6.0});
    CHECK_EQ(changed, 1);
    CHECK_EQ(chart.values().size(), 4u);
    CHECK(chart.maximum() == 6.0);
    const ui::Image bars = window.renderToImage(1.0f);
    REQUIRE(!bars.isNull());
    int dark = 0;
    for (int y = 20; y < 180; ++y) {
        for (int x = 20; x < 320; ++x) {
            if (bars.pixelAt(x, y).r < 128) {
                ++dark;
            }
        }
    }
    CHECK(dark > 0);
    chart.setValues({});
    CHECK_EQ(chart.values().size(), 0u);
    CHECK(chart.maximum() == 0.0);
    REQUIRE(!window.renderToImage(1.0f).isNull());
    chart.setValues({-3.0, -1.0});
    CHECK(chart.maximum() == 0.0);
    REQUIRE(!window.renderToImage(1.0f).isNull());
    chart.setChartType(ui::ChartType::Line);
    REQUIRE(!window.renderToImage(1.0f).isNull());
    (void)connection;
}

TEST_CASE("controls.wizard") {
    ui::Window window(makeOptions());
    auto& wizard = window.content().emplaceChild<ui::Wizard>();
    wizard.setGeometry({20.0f, 20.0f, 440.0f, 280.0f});
    int page_changes = 0;
    int finished = 0;
    const ui::Connection pages_connection = wizard.pageChanged.connect([&](int) {
        ++page_changes;
    });
    const ui::Connection finish_connection = wizard.finished.connect([&]() { ++finished; });
    wizard.setPages({{"Welcome", "First page"}, {"Options", "Second page"}});
    CHECK_EQ(wizard.currentIndex(), 0);
    CHECK(!wizard.isLastPage());
    CHECK(wizard.next());
    CHECK_EQ(wizard.currentIndex(), 1);
    CHECK(wizard.isLastPage());
    wizard.finish();
    CHECK_EQ(finished, 1);
    CHECK(wizard.back());
    CHECK_EQ(wizard.currentIndex(), 0);
    REQUIRE(!window.renderToImage(1.0f).isNull());
    CHECK(page_changes >= 3);
    (void)pages_connection;
    (void)finish_connection;
}

TEST_CASE("controls.property_grid") {
    ui::Window window(makeOptions());
    auto& grid = window.content().emplaceChild<ui::PropertyGrid>();
    grid.setGeometry({20.0f, 20.0f, 360.0f, 220.0f});
    int selected = -1;
    const ui::Connection connection =
        grid.selectionChanged.connect([&](int index) { selected = index; });
    grid.setProperties({{"Appearance", "Name", "Aurora"},
                        {"Appearance", "Theme", "Light"},
                        {"Behavior", "Visible", "true"}});
    CHECK_EQ(grid.properties().size(), 3u);
    CHECK_EQ(grid.selectedIndex(), 0);
    CHECK_EQ(selected, 0);
    grid.setFocus();
    window.dispatchKeyPress(ui::Key::Down);
    CHECK_EQ(grid.selectedIndex(), 1);
    window.dispatchKeyPress(ui::Key::End);
    CHECK_EQ(grid.selectedIndex(), 2);
    grid.setSelectedIndex(99);
    CHECK_EQ(grid.selectedIndex(), 2);
    grid.setSelectedIndex(-1);
    CHECK_EQ(grid.selectedIndex(), 0);
    REQUIRE(!window.renderToImage(1.0f).isNull());
    (void)connection;
}

TEST_CASE("controls.property_grid_editing") {
    ui::Window window(makeOptions());
    auto& grid = window.content().emplaceChild<ui::PropertyGrid>();
    grid.setGeometry({20.0f, 20.0f, 360.0f, 180.0f});
    grid.setProperties({{"General", "Name", "Aurora", "name"},
                        {"General", "Visible", "true", "visible"},
                        {"General", "Mode", "Light", "mode", false, {"Light", "Dark"}},
                        {"General", "ReadOnly", "fixed", "readonly", true}});
    std::string changed_key;
    std::string changed_value;
    const ui::Connection connection =
        grid.valueChanged.connect([&](const std::string& key, const std::string& value) {
            changed_key = key;
            changed_value = value;
        });
    CHECK_EQ(grid.propertyCount(), 4);
    grid.activate(1);
    CHECK_EQ(grid.value("visible"), std::string("false"));
    CHECK_EQ(changed_key, std::string("visible"));
    grid.activate(2);
    CHECK_EQ(grid.value("mode"), std::string("Dark"));
    CHECK(!grid.setValue("readonly", "changed"));
    grid.beginEdit(0);
    window.dispatchTextInput("Beta");
    window.dispatchKeyPress(ui::Key::Enter);
    CHECK_EQ(grid.value("name"), std::string("Beta"));
    CHECK_EQ(changed_key, std::string("name"));
    REQUIRE(!window.renderToImage(1.0f).isNull());
    (void)connection;
}

TEST_CASE("controls.date_range_picker") {
    ui::Window window(makeOptions());
    auto& picker = window.content().emplaceChild<ui::DateRangePicker>();
    picker.setGeometry({20.0f, 20.0f, 400.0f, 44.0f});
    picker.setRange({2026, 3, 1}, {2026, 3, 31});
    const auto range = picker.range();
    CHECK_EQ(range.first.year, 2026);
    CHECK_EQ(range.first.month, 3);
    CHECK_EQ(range.first.day, 1);
    CHECK_EQ(range.second.day, 31);
    picker.setStartDate({2026, 2, 1});
    picker.setEndDate({2026, 2, 28});
    const auto updated = picker.range();
    CHECK_EQ(updated.first.month, 2);
    CHECK_EQ(updated.second.day, 28);
    REQUIRE(!window.renderToImage(1.0f).isNull());
}

TEST_CASE("controls.notification") {
    ui::Window window(makeOptions());
    auto& notification = window.content().emplaceChild<ui::Notification>();
    notification.setGeometry({20.0f, 20.0f, 340.0f, 80.0f});
    notification.setTitle("Saved");
    notification.setMessage("Your changes were saved.");
    notification.setSeverity(ui::NotificationSeverity::Success);
    CHECK_EQ(notification.title(), std::string("Saved"));
    CHECK_EQ(notification.message(), std::string("Your changes were saved."));
    CHECK(notification.severity() == ui::NotificationSeverity::Success);
    notification.setSeverity(ui::NotificationSeverity::Error);
    CHECK(notification.severity() == ui::NotificationSeverity::Error);
    notification.setTitle("Failed");
    notification.setMessage("Retry");
    CHECK_EQ(notification.title(), std::string("Failed"));
    CHECK_EQ(notification.message(), std::string("Retry"));
    const ui::Image image = window.renderToImage(1.0f);
    REQUIRE(!image.isNull());
    int dark = 0;
    for (int y = 20; y < 100; ++y) {
        for (int x = 20; x < 360; ++x) {
            if (image.pixelAt(x, y).r < 128) {
                ++dark;
            }
        }
    }
    CHECK(dark > 0);
}

TEST_CASE("controls.dock_container") {
    ui::Window window(makeOptions());
    auto& docks = window.content().emplaceChild<ui::DockContainer>();
    docks.setGeometry({20.0f, 20.0f, 600.0f, 400.0f});
    auto& left = docks.emplaceDock<ui::Panel>(ui::DockSide::Left, 120.0f);
    auto& top = docks.emplaceDock<ui::Panel>(ui::DockSide::Top, 60.0f);
    auto& fill = docks.emplaceDock<ui::Panel>(ui::DockSide::Fill);
    CHECK_EQ(docks.dockCount(), 3u);
    CHECK_EQ(left.geometry().width, 120.0f);
    CHECK_EQ(top.geometry().height, 60.0f);
    CHECK_EQ(fill.geometry().width, 479.0f);
    CHECK_EQ(fill.geometry().height, 339.0f);
    REQUIRE(!window.renderToImage(1.0f).isNull());
    window.dispatchMousePress(docks.mapToWindow({120.0f, 100.0f}));
    window.dispatchMouseMove(docks.mapToWindow({170.0f, 100.0f}));
    window.dispatchMouseRelease(docks.mapToWindow({170.0f, 100.0f}));
    CHECK_EQ(left.geometry().width, 170.0f);
    docks.clearDocks();
    CHECK_EQ(docks.dockCount(), 0u);
}

TEST_CASE("controls.tray_icon") {
    ui::TrayIcon tray;
    const bool shown = tray.show("Aurora P5");
    if (shown) {
        CHECK(tray.isVisible());
        if (!aurora_test::backgroundWindows()) {
            (void)tray.showNotification("Aurora", "Tray icon test");
        }
    }
    tray.hide();
    CHECK(!tray.isVisible());
    tray.hide();
    CHECK(!tray.isVisible());
}

TEST_CASE("controls.sqlite_database") {
    ui::SqliteDatabase database;
    REQUIRE(database.open(":memory:"));
    CHECK(database.isOpen());
    const auto schema = database.execute(
        "CREATE TABLE items (id INTEGER PRIMARY KEY, name TEXT, qty INTEGER)");
    REQUIRE(schema.has_value());
    const auto insert = database.execute("INSERT INTO items (name, qty) VALUES ('widget', 3)");
    REQUIRE(insert.has_value());
    CHECK_EQ(insert->changes, 1);
    CHECK_EQ(insert->last_insert_rowid, 1);
    const auto rows = database.query("SELECT id, name, qty FROM items");
    REQUIRE(rows.has_value());
    REQUIRE(rows->size() == 1u);
    REQUIRE(rows->front().size() == 3u);
    CHECK_EQ(rows->front()[0], std::string("1"));
    CHECK_EQ(rows->front()[1], std::string("widget"));
    CHECK_EQ(rows->front()[2], std::string("3"));
    const auto invalid = database.execute("THIS IS NOT SQL");
    CHECK(!invalid.has_value());
    database.close();
    CHECK(!database.isOpen());

    std::unique_ptr<ui::SqlDatabase> driver = std::make_unique<ui::SqliteDatabase>();
    CHECK_EQ(driver->driver(), std::string_view("sqlite"));
    REQUIRE(driver->open(":memory:"));
    CHECK(driver->isOpen());
    const auto driver_rows = driver->query("SELECT 7 AS value");
    REQUIRE(driver_rows.has_value());
    REQUIRE(driver_rows->size() == 1u);
    CHECK_EQ(driver_rows->front()[0], std::string("7"));
    driver->close();
    CHECK(!driver->isOpen());
}


TEST_CASE("controls.document_model_view") {
    const std::filesystem::path path = "aurora-p5-document.txt";
    std::filesystem::remove(path);
    ui::Document document("Notes");
    document.setContent("hello document");
    CHECK(document.isModified());
    CHECK_EQ(document.content(), std::string("hello document"));
    const ui::Status saved = document.saveAs(path);
    REQUIRE(saved.has_value());
    CHECK(!document.isModified());
    CHECK(std::filesystem::exists(path));

    ui::Document loaded("Loaded");
    REQUIRE(loaded.loadFrom(path).has_value());
    CHECK_EQ(loaded.content(), std::string("hello document"));
    CHECK_EQ(loaded.filePath().filename().string(), std::string("aurora-p5-document.txt"));

    ui::Window window(makeOptions());
    auto view_document = std::make_shared<ui::Document>("View");
    view_document->setContent("");
    auto& view = window.content().emplaceChild<ui::DocumentView>(view_document);
    view.setGeometry({20.0f, 20.0f, 400.0f, 240.0f});
    REQUIRE(!window.renderToImage(1.0f).isNull());
    view.editor().setText("edited text");
    CHECK_EQ(view.document()->content(), std::string("edited text"));
    std::filesystem::remove(path);
}





TEST_CASE("controls.printer_enumeration") {
    const std::vector<ui::PrinterInfo> printers = ui::enumeratePrinters();
    int defaults = 0;
    for (const ui::PrinterInfo& printer : printers) {
        CHECK(!printer.name.empty());
        if (printer.is_default) {
            ++defaults;
        }
    }
    CHECK(defaults <= 1);
}

TEST_CASE("controls.designer_workspace") {
    const std::filesystem::path path = "aurora-p17-designer-workspace.ui";
    std::filesystem::remove(path);
    ui::DesignerWorkspace workspace;
    ui::UiDesigner& first = workspace.create("One", path);
    CHECK_EQ(workspace.count(), 1);
    CHECK_EQ(workspace.currentIndex(), 0);
    CHECK(!workspace.isDirty(0));
    CHECK(workspace.pathAt(0) == path);
    CHECK(first.setAttribute({}, "title", "Workspace").has_value());
    CHECK(workspace.isDirty(0));
    CHECK(workspace.hasUnsavedChanges());
    CHECK(workspace.saveCurrent().has_value());
    CHECK(!workspace.isDirty(0));
    CHECK(!workspace.hasUnsavedChanges());

    ui::UiDesigner& second = workspace.create("Two");
    CHECK_EQ(workspace.count(), 2);
    CHECK_EQ(workspace.currentIndex(), 1);
    CHECK_EQ(workspace.titleAt(0), std::string("One"));
    (void)second;
    workspace.setCurrentIndex(0);
    CHECK_EQ(workspace.currentIndex(), 0);
    auto reopened = workspace.open(path);
    REQUIRE(reopened.has_value());
    CHECK_EQ(workspace.count(), 3);
    CHECK_EQ(workspace.currentIndex(), 2);
    workspace.close(2);
    CHECK_EQ(workspace.count(), 2);
    workspace.closeAll();
    CHECK_EQ(workspace.count(), 0);
    CHECK_EQ(workspace.currentIndex(), -1);
    CHECK(!workspace.open("aurora-missing-designer.ui").has_value());
    std::filesystem::remove(path);
    (void)first;
}

TEST_CASE("controls.image_rgb_pixels") {
    ui::D2DRenderer renderer;
    REQUIRE(renderer.beginOffscreen({4.0f, 2.0f}));
    renderer.clear(ui::Color::fromRgb(255, 0, 0));
    renderer.end();
    const ui::Image image = renderer.toImage();
    REQUIRE(!image.isNull());
    const auto pixels = image.copyRgbPixels();
    REQUIRE(pixels.has_value());
    REQUIRE(pixels->size() == 4u * 2u * 3u);
    CHECK_EQ((*pixels)[0], 255);
    CHECK_EQ((*pixels)[1], 0);
    CHECK_EQ((*pixels)[2], 0);
    CHECK_EQ((*pixels)[(*pixels).size() - 1], 0);
}

TEST_CASE("controls.animation_outlives_owner") {
    std::unique_ptr<ui::Animation> window_animation;
    {
        auto window = std::make_unique<ui::Window>(makeOptions());
        window_animation = window->fadeTo(0.5f, std::chrono::milliseconds{100});
        REQUIRE(window_animation != nullptr);
    }
    window_animation->advance(std::chrono::milliseconds{200});
    CHECK(!window_animation->isRunning());

    std::unique_ptr<ui::Animation> widget_animation;
    {
        auto window = std::make_unique<ui::Window>(makeOptions());
        auto& panel = window->content().emplaceChild<ui::Panel>();
        panel.setGeometry({10.0f, 10.0f, 100.0f, 40.0f});
        widget_animation =
            panel.animateGeometry({20.0f, 20.0f, 120.0f, 50.0f},
                                   std::chrono::milliseconds{100});
        REQUIRE(widget_animation != nullptr);
    }
    widget_animation->advance(std::chrono::milliseconds{200});
    CHECK(!widget_animation->isRunning());
}

TEST_CASE("controls.ui_resource_escape_roundtrip") {
    const std::string source =
        "panel name=root title=\"Editor\" width=400 height=200\n"
        "  label text=\"Say \\\"Hi\\\"\" x=10 y=10 width=180 height=24\n"
        "  label text=\"C:\\\\Program Files\" x=10 y=40 width=180 height=24\n";
    auto parsed = ui::UiResource::parse(source);
    REQUIRE(parsed.has_value());
    const std::string serialized = ui::UiResource::serialize(parsed->root());
    auto reparsed = ui::UiResource::parse(serialized);
    REQUIRE(reparsed.has_value());
    CHECK_EQ(reparsed->root().children[0].attribute("text"), std::string("Say \"Hi\""));
    CHECK_EQ(reparsed->root().children[1].attribute("text"), std::string("C:\\Program Files"));
    CHECK_EQ(reparsed->root().attribute("title"), std::string("Editor"));
    CHECK_EQ(serialized.find("Say \\\"Hi\\\""), serialized.find("Say \\\"Hi\\\""));
}

TEST_CASE("controls.ui_designer_transaction") {
    auto resource = ui::UiResource::parse(
        "panel name=root width=400 height=200\n  label text=A x=10 y=10 width=80 height=24\n");
    REQUIRE(resource.has_value());
    ui::UiDesigner designer(std::move(*resource));
    const int path[] = {0};
    const std::size_t depth = designer.undoDepth();
    designer.beginTransaction();
    CHECK(designer.setAttribute(path, "x", "40").has_value());
    CHECK(designer.setAttribute(path, "y", "50").has_value());
    CHECK(designer.endTransaction());
    CHECK_EQ(designer.undoDepth(), depth + 1);
    CHECK(designer.undo());
    CHECK_EQ(designer.nodeAt(path)->attribute("x"), std::string("10"));
    CHECK_EQ(designer.nodeAt(path)->attribute("y"), std::string("10"));
    CHECK(designer.redo());
    CHECK_EQ(designer.nodeAt(path)->attribute("x"), std::string("40"));

    designer.beginTransaction();
    CHECK(!designer.endTransaction());
    CHECK_EQ(designer.undoDepth(), depth + 1);
}

TEST_CASE("controls.ui_designer_validation") {
    auto resource = ui::UiResource::parse(
        "panel name=root width=400 height=200\n  label text=A x=10 y=10 width=80 height=24\n");
    REQUIRE(resource.has_value());
    ui::UiDesigner designer(std::move(*resource));
    const int path[] = {0};
    const std::string before = designer.nodeAt(path)->attribute("x");
    CHECK(!designer.setAttribute(path, "x", "abc").has_value());
    CHECK_EQ(designer.nodeAt(path)->attribute("x"), before);
    CHECK(!designer.setAttribute(path, "width", "").has_value());
    CHECK(!designer.setAttribute(path, "height", "-5").has_value());
    CHECK(designer.setAttribute(path, "x", "32").has_value());
    CHECK_EQ(designer.nodeAt(path)->attribute("x"), std::string("32"));
    const int bad_up[] = {99};
    const int bad_negative[] = {-1};
    CHECK(!designer.removeNode(bad_up).has_value());
    CHECK(!designer.removeNode(bad_negative).has_value());
    CHECK_EQ(designer.resource().root().children.size(), 1u);
}

TEST_CASE("controls.ui_resource") {
    const std::string source =
        "panel name=root x=0 y=0 width=400 height=200\n"
        "  label text=\"Hello World\" x=10 y=10 width=200 height=30\n"
        "  button text=\"OK\" x=10 y=50 width=80 height=30\n"
        "end\n";
    ui::Result<ui::UiResource> resource = ui::UiResource::parse(source);
    REQUIRE(resource.has_value());
    CHECK_EQ(resource->root().type, std::string("panel"));
    CHECK_EQ(resource->root().children.size(), 2u);
    auto built = ui::UiBuilder::build(resource->root());
    REQUIRE(built.has_value());
    CHECK_EQ((*built)->className(), std::string("Panel"));
    CHECK_EQ((*built)->children().size(), 2u);
    CHECK_EQ((*built)->children()[0]->className(), std::string("Label"));
    CHECK_EQ((*built)->children()[1]->className(), std::string("Button"));
    CHECK_EQ((*built)->children()[0]->geometry().x, 10.0f);
    const auto bound_resource = ui::UiResource::parse(
        "panel name=root width=200 height=80\n"
        "  label text=@{title} x=10 y=10 width=120 height=24\n");
    REQUIRE(bound_resource.has_value());
    auto bound = ui::UiBuilder::build(bound_resource->root(), {{"title", "Bound"}});
    REQUIRE(bound.has_value());
    auto* bound_label = dynamic_cast<ui::Label*>((*bound)->children()[0]);
    REQUIRE(bound_label != nullptr);
    CHECK_EQ(bound_label->text(), std::string("Bound"));
    const auto typed_resource = ui::UiResource::parse(
        "panel name=root width=240 height=120\n"
        "  button text=Go variant=primary enabled=false x=8 y=8 width=80 height=32\n"
        "  checkbox text=Agree checked=true x=8 y=48 width=100 height=24\n"
        "  textbox placeholder=Name x=8 y=80 width=120 height=24\n");
    REQUIRE(typed_resource.has_value());
    auto typed = ui::UiBuilder::build(typed_resource->root());
    REQUIRE(typed.has_value());
    auto* typed_button = dynamic_cast<ui::Button*>((*typed)->children()[0]);
    auto* typed_check = dynamic_cast<ui::CheckBox*>((*typed)->children()[1]);
    auto* typed_textbox = dynamic_cast<ui::TextBox*>((*typed)->children()[2]);
    REQUIRE(typed_button != nullptr);
    REQUIRE(typed_check != nullptr);
    REQUIRE(typed_textbox != nullptr);
    CHECK(typed_button->variant() == ui::ButtonVariant::Primary);
    CHECK(!typed_button->isEnabled());
    CHECK(typed_check->isChecked());
    CHECK_EQ(typed_textbox->placeholder(), std::string("Name"));
    const auto invalid = ui::UiResource::parse("label text\n");
    REQUIRE(!invalid.has_value());
}

TEST_CASE("controls.plugin_manifest_crlf") {
    const std::filesystem::path path = "aurora-p15-plugin.plugin.json";
    {
        std::ofstream stream(path, std::ios::binary | std::ios::trunc);
        stream << "name=crlf-plugin\r\nversion=1.0.0\r\nentry=aurora_plugin_init\r\n"
                  "abi=1\r\n";
    }
    const auto manifest = ui::loadPluginManifest(path);
    REQUIRE(manifest.has_value());
    CHECK_EQ(manifest->name, std::string("crlf-plugin"));
    CHECK_EQ(manifest->entry, std::string("aurora_plugin_init"));
    CHECK_EQ(manifest->abi_version, 1u);
    std::filesystem::remove(path);

    ui::PluginHost host("aurora-p15-missing-plugins");
    const auto missing = host.loadAll();
    CHECK(!missing.has_value());
}

TEST_CASE("controls.plugin_resolver") {
    const auto version = ui::SemanticVersion::parse("1.2.3");
    REQUIRE(version.has_value());
    CHECK_EQ(version->major, 1);
    CHECK_EQ(version->minor, 2);
    CHECK_EQ(version->patch, 3);
    CHECK(version->satisfies(">=1.0.0"));
    CHECK(version->satisfies("<2.0.0"));
    CHECK(!version->satisfies(">=2.0.0"));
    CHECK(!ui::SemanticVersion::parse("1.x.3").has_value());

    ui::PluginResolver resolver;
    ui::PluginManifest core;
    core.name = "core";
    core.version = "1.2.0";
    ui::PluginManifest ui_plugin;
    ui_plugin.name = "ui";
    ui_plugin.version = "1.0.0";
    ui_plugin.dependencies = {"core>=1.0.0"};
    ui::PluginManifest app;
    app.name = "app";
    app.version = "2.0.0";
    app.dependencies = {"ui", "core<2.0.0"};
    resolver.add(core);
    resolver.add(ui_plugin);
    resolver.add(app);
    const auto order = resolver.resolve();
    REQUIRE(order.has_value());
    REQUIRE(order->size() == 3u);
    CHECK_EQ(order->at(0), std::string("core"));
    CHECK_EQ(order->at(1), std::string("ui"));
    CHECK_EQ(order->at(2), std::string("app"));

    ui::PluginResolver missing;
    ui::PluginManifest broken;
    broken.name = "broken";
    broken.version = "1.0.0";
    broken.dependencies = {"does-not-exist"};
    missing.add(broken);
    CHECK(!missing.resolve().has_value());

    ui::PluginResolver mismatch;
    mismatch.add(core);
    ui::PluginManifest needs_new;
    needs_new.name = "needs_new";
    needs_new.version = "1.0.0";
    needs_new.dependencies = {"core>=9.0.0"};
    mismatch.add(needs_new);
    CHECK(!mismatch.resolve().has_value());
}

TEST_CASE("controls.audio_player") {
    const std::filesystem::path path = "aurora-p5-audio.wav";
    std::ofstream stream(path, std::ios::binary);
    REQUIRE(stream.good());
    const std::uint32_t data_size = 4000;
    const std::uint32_t riff_size = 36 + data_size;
    const auto write_u32 = [&stream](std::uint32_t value) {
        const char bytes[4] = {static_cast<char>(value & 0xFF),
                               static_cast<char>((value >> 8) & 0xFF),
                               static_cast<char>((value >> 16) & 0xFF),
                               static_cast<char>((value >> 24) & 0xFF)};
        stream.write(bytes, 4);
    };
    const auto write_u16 = [&stream](std::uint16_t value) {
        const char bytes[2] = {static_cast<char>(value & 0xFF),
                               static_cast<char>((value >> 8) & 0xFF)};
        stream.write(bytes, 2);
    };
    stream.write("RIFF", 4);
    write_u32(riff_size);
    stream.write("WAVEfmt ", 8);
    write_u32(16);
    write_u16(1);
    write_u16(1);
    write_u32(8000);
    write_u32(8000);
    write_u16(1);
    write_u16(8);
    stream.write("data", 4);
    write_u32(data_size);
    for (std::uint32_t index = 0; index < data_size; ++index) {
        stream.put(static_cast<char>(128));
    }
    stream.close();

    ui::AudioPlayer player;
    const bool opened = player.open(path);
    if (opened) {
        CHECK(player.isOpen());
        CHECK(player.durationSeconds() > 0.0);
        CHECK(player.play());
        player.stop();
    } else {
        CHECK(!player.lastError().empty());
    }
    player.close();
    CHECK(!player.isOpen());
    (void)std::filesystem::remove(path);
}

TEST_CASE("controls.resource_compiler_and_watcher") {
    const std::filesystem::path source = "aurora-p5-resource.ui";
    const std::filesystem::path compiled = "aurora-p5-resource.auroraui";
    {
        std::ofstream stream(source, std::ios::binary | std::ios::trunc);
        stream << "panel name=root width=200 height=100\n"
                  "  label text=\"compiled\" x=10 y=10 width=100 height=20\n";
    }
    const ui::Status compiled_status = ui::UiResource::compileFile(source, compiled);
    REQUIRE(compiled_status.has_value());
    CHECK(std::filesystem::exists(compiled));
    const ui::Result<ui::UiResource> loaded = ui::UiResource::loadCompiled(compiled);
    REQUIRE(loaded.has_value());
    CHECK_EQ(loaded->root().type, std::string("panel"));
    CHECK_EQ(loaded->root().children.size(), 1u);

    ui::ResourceWatcher watcher(source);
    int changes = 0;
    const ui::Connection connection = watcher.changed.connect([&]() { ++changes; });
    CHECK(watcher.hasResource());
    const int initial = changes;
    std::this_thread::sleep_for(std::chrono::milliseconds(20));
    {
        std::ofstream stream(source, std::ios::binary | std::ios::trunc);
        stream << "panel name=root width=240 height=120\n";
    }
    watcher.poll();
    CHECK(changes > initial);
    CHECK_EQ(watcher.resource()->root().attribute("width"), std::string("240"));
    std::filesystem::remove(source);
    std::filesystem::remove(compiled);
    (void)connection;
}


TEST_CASE("controls.document_host") {
    ui::Window window(makeOptions());
    auto& host = window.content().emplaceChild<ui::DocumentHost>();
    host.setGeometry({20.0f, 20.0f, 640.0f, 420.0f});
    auto first = std::make_shared<ui::Document>("First");
    first->setContent("one");
    auto second = std::make_shared<ui::Document>("Second");
    second->setContent("two");
    auto& first_view = host.addDocument(first);
    auto& second_view = host.addDocument(second);
    CHECK_EQ(host.count(), 2);
    CHECK_EQ(host.currentIndex(), 0);
    CHECK(first_view.isVisible());
    CHECK(!second_view.isVisible());
    int changed = -1;
    const ui::Connection connection = host.currentChanged.connect([&](int index) {
        changed = index;
    });
    window.dispatchMousePress(host.mapToWindow({150.0f, 15.0f}));
    window.dispatchMouseRelease(host.mapToWindow({150.0f, 15.0f}));
    CHECK_EQ(host.currentIndex(), 1);
    CHECK_EQ(changed, 1);
    CHECK(second_view.isVisible());
    REQUIRE(!window.renderToImage(1.0f).isNull());
    (void)connection;
}

TEST_CASE("controls.color_picker_button") {
    ui::Window window(makeOptions());
    auto& button = window.content().emplaceChild<ui::ColorPickerButton>();
    button.setGeometry({20.0f, 20.0f, 180.0f, 36.0f});
    button.setColor({10, 20, 30});
    CHECK_EQ(static_cast<int>(button.color().r), 10);
    REQUIRE(!window.renderToImage(1.0f).isNull());
    button.openPopup();
    CHECK(button.isPopupOpen());
    button.closePopup();
    CHECK(!button.isPopupOpen());
}

TEST_CASE("controls.webview2_widget") {
    ui::Window window(makeOptions());
    auto& webview = window.content().emplaceChild<ui::WebView>();
    webview.setGeometry({20.0f, 20.0f, 320.0f, 200.0f});
    if (!webview.isAvailable()) {
        SKIP_TEST("WebView2 runtime is unavailable");
    }
    window.show();
    auto* application = ui::Application::instance();
    REQUIRE(application != nullptr);
    webview.setHtml("<html><body><h1>WebView2</h1></body></html>");
    for (int attempt = 0; attempt < 150 && !webview.isReady(); ++attempt) {
        (void)application->processEvents();
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }
    CHECK(webview.isReady());
    CHECK(webview.isAvailable());
    webview.navigate("about:blank");
    (void)application->processEvents();
    REQUIRE(!window.renderToImage(1.0f).isNull());
}

TEST_CASE("controls.video_player") {
    const std::filesystem::path path = "aurora-p5-video.wav";
    {
        std::ofstream stream(path, std::ios::binary | std::ios::trunc);
        REQUIRE(stream.good());
        const std::uint32_t data_size = 2000;
        const auto write_u32 = [&stream](std::uint32_t value) {
            const char bytes[4] = {static_cast<char>(value & 0xFF),
                                   static_cast<char>((value >> 8) & 0xFF),
                                   static_cast<char>((value >> 16) & 0xFF),
                                   static_cast<char>((value >> 24) & 0xFF)};
            stream.write(bytes, 4);
        };
        const auto write_u16 = [&stream](std::uint16_t value) {
            const char bytes[2] = {static_cast<char>(value & 0xFF),
                                   static_cast<char>((value >> 8) & 0xFF)};
            stream.write(bytes, 2);
        };
        stream.write("RIFF", 4);
        write_u32(36 + data_size);
        stream.write("WAVEfmt ", 8);
        write_u32(16);
        write_u16(1);
        write_u16(1);
        write_u32(8000);
        write_u32(8000);
        write_u16(1);
        write_u16(8);
        stream.write("data", 4);
        write_u32(data_size);
        for (std::uint32_t index = 0; index < data_size; ++index) {
            stream.put(static_cast<char>(128));
        }
    }
    ui::Window window(makeOptions());
    window.show();
    auto& player = window.content().emplaceChild<ui::VideoPlayer>();
    player.setGeometry({20.0f, 20.0f, 320.0f, 200.0f});
    if (player.open(path)) {
        CHECK(player.isOpen());
        player.play();
        player.pause();
        player.stop();
        player.close();
    }
    CHECK(!player.isOpen());
    std::filesystem::remove(path);
}

TEST_CASE("controls.ui_designer_model") {
    const std::string source =
        "panel name=root width=400 height=200\n"
        "  label text=\"Hello\" x=10 y=10 width=120 height=24\n";
    auto resource = ui::UiResource::parse(source);
    REQUIRE(resource.has_value());
    ui::UiDesigner designer(std::move(*resource));
    const int child_path[] = {0};
    REQUIRE(designer.moveNode(child_path, 10.0f, 20.0f).has_value());
    CHECK_EQ(designer.nodeAt(child_path)->attribute("x"), std::string("20"));
    CHECK_EQ(designer.nodeAt(child_path)->attribute("y"), std::string("30"));
    designer.setGridSize(8.0f);
    REQUIRE(designer.moveNode(child_path, 3.0f, 4.0f).has_value());
    CHECK_EQ(designer.nodeAt(child_path)->attribute("x"), std::string("24"));
    CHECK_EQ(designer.nodeAt(child_path)->attribute("y"), std::string("32"));
    REQUIRE(designer.resizeNode(child_path, 200.0f, 40.0f).has_value());
    CHECK_EQ(designer.nodeAt(child_path)->attribute("width"), std::string("200"));
    CHECK_EQ(designer.nodeAt(child_path)->attribute("height"), std::string("40"));
    REQUIRE(designer.duplicateNode(child_path).has_value());
    CHECK_EQ(designer.resource().root().children.size(), 2u);
    CHECK(designer.undo());
    CHECK_EQ(designer.resource().root().children.size(), 1u);
    CHECK(designer.redo());
    CHECK_EQ(designer.resource().root().children.size(), 2u);
    const int duplicate_path[] = {1};
    REQUIRE(designer.reorderNode(duplicate_path, 0).has_value());
    CHECK_EQ(designer.resource().root().children[0].attribute("text"), std::string("Hello"));
    const int moved_original_path[] = {0};
    REQUIRE(designer.reorderNode(moved_original_path, 1).has_value());
    CHECK_EQ(designer.resource().root().children[1].attribute("text"), std::string("Hello"));
    REQUIRE(designer.removeNode(duplicate_path).has_value());
    CHECK_EQ(designer.resource().root().children.size(), 1u);
    REQUIRE(designer.setAttribute(child_path, "text", "Edited").has_value());
    CHECK_EQ(designer.nodeAt(child_path)->attribute("text"), std::string("Edited"));
    ui::UiNode added;
    added.type = "button";
    added.attributes["text"] = "OK";
    REQUIRE(designer.addChild({}, std::move(added)).has_value());
    CHECK_EQ(designer.resource().root().children.size(), 2u);
    const int remove_path[] = {1};
    REQUIRE(designer.removeNode(remove_path).has_value());
    CHECK_EQ(designer.resource().root().children.size(), 1u);

    const std::filesystem::path path = "aurora-p5-designer.ui";
    REQUIRE(designer.save(path).has_value());
    const auto reloaded = ui::UiResource::load(path);
    REQUIRE(reloaded.has_value());
    CHECK_EQ(reloaded->root().children.size(), 1u);
    CHECK_EQ(reloaded->root().children[0].attribute("text"), std::string("Edited"));
    std::filesystem::remove(path);
}

TEST_CASE("controls.document_manager") {
    const std::filesystem::path path = "aurora-p7-document.txt";
    {
        std::ofstream stream(path, std::ios::binary | std::ios::trunc);
        stream << "hello document";
    }
    ui::DocumentManager manager;
    CHECK_EQ(manager.count(), 0);
    manager.registerTemplate(std::make_shared<ui::DocumentTemplate>(
        "Text", [] { return std::make_shared<ui::Document>("Text"); }));
    CHECK_EQ(manager.templates().size(), 1u);
    ui::Document& created = manager.createFromTemplate("Text");
    CHECK_EQ(created.title(), std::string("Text"));
    CHECK_EQ(manager.count(), 1);
    REQUIRE(manager.open(path).has_value());
    CHECK_EQ(manager.count(), 2);
    CHECK_EQ(manager.documentAt(1)->content(), std::string("hello document"));
    CHECK_EQ(manager.recentFiles().size(), 1u);
    manager.documentAt(0)->setModified(true);
    CHECK(manager.hasUnsavedChanges());
    const auto save = manager.saveAll();
    CHECK(!save.has_value());
    manager.closeAll();
    CHECK_EQ(manager.count(), 0);
    std::filesystem::remove(path);
}

TEST_CASE("controls.print_layout") {
    ui::PrintLayout layout;
    layout.setPageSize({200.0f, 100.0f});
    layout.setMargins({10.0f, 10.0f, 10.0f, 10.0f});
    layout.setLineHeight(10.0f);
    layout.setHeader("Header");
    layout.setFooter("Footer");
    CHECK_EQ(layout.linesPerPage(), 6);
    std::string text;
    for (int line = 0; line < 100; ++line) {
        text += "line " + std::to_string(line) + "\n";
    }
    const std::vector<ui::PrintPage> pages = layout.paginate(text);
    CHECK_EQ(pages.size(), 17u);
    CHECK_EQ(pages[0].lines.size(), 6u);
    CHECK_EQ(pages[0].index, 1);
    CHECK_EQ(pages[0].header, std::string("Header"));
    CHECK(pages[0].footer.find("Page 1 / 17") != std::string::npos);
    CHECK(layout.pageCount(text) == 17);
}


TEST_CASE("controls.ui_designer_undo_align") {
    const std::string source =
        "panel name=root width=400 height=200\n"
        "  label text=\"A\" x=10 y=10 width=100 height=20\n"
        "  label text=\"B\" x=120 y=80 width=60 height=20\n";
    auto resource = ui::UiResource::parse(source);
    REQUIRE(resource.has_value());
    ui::UiDesigner designer(std::move(*resource));
    const int first[] = {0};
    const int second[] = {1};
    REQUIRE(designer.moveNode(first, 10.0f, 0.0f).has_value());
    CHECK(designer.canUndo());
    CHECK(designer.undo());
    CHECK_EQ(designer.nodeAt(first)->attribute("x"), std::string("10"));
    CHECK(designer.redo());
    CHECK_EQ(designer.nodeAt(first)->attribute("x"), std::string("20"));

    const std::vector<std::vector<int>> paths{{0}, {1}};
    REQUIRE(designer.align(paths, ui::DesignerAlignment::Left).has_value());
    CHECK_EQ(designer.nodeAt(second)->attribute("x"), std::string("20"));
    REQUIRE(designer.align(paths, ui::DesignerAlignment::Top).has_value());
    CHECK_EQ(designer.nodeAt(second)->attribute("y"), std::string("10"));
}

TEST_CASE("controls.ui_language_service") {
    const auto valid = ui::UiLanguageService::diagnostics(
        "panel name=root width=400 height=200\n"
        "  label text=\"Hello\" x=10 y=10 width=120 height=24\n");
    CHECK(valid.empty());
    const auto invalid = ui::UiLanguageService::diagnostics(
        "panel name=root width=abc\n"
        "  unknown text=\"x\" x=1 y=1 width=10 height=10\n");
    CHECK(!invalid.empty());
    CHECK(invalid.size() >= 2u);
    CHECK_EQ(invalid[0].line, 1);
    CHECK(invalid[0].severity == "error");
    bool has_unknown_type = false;
    bool has_numeric_error = false;
    for (const auto& diagnostic : invalid) {
        if (diagnostic.message.find("unknown node type") != std::string::npos) {
            has_unknown_type = true;
        }
        if (diagnostic.message.find("numeric attribute") != std::string::npos) {
            has_numeric_error = true;
        }
    }
    CHECK(has_unknown_type);
    CHECK(has_numeric_error);
    const auto types = ui::UiLanguageService::nodeTypes();
    CHECK(std::find(types.begin(), types.end(), std::string("label")) != types.end());
    const auto completions = ui::UiLanguageService::completions("but");
    CHECK(std::find(completions.begin(), completions.end(), std::string("button")) !=
          completions.end());
    const auto attributes = ui::UiLanguageService::completions("x");
    CHECK(std::find(attributes.begin(), attributes.end(), std::string("x=")) != attributes.end());
}

TEST_CASE("controls.p18.property_callbacks_can_rebuild") {
    ui::Window window(makeOptions());
    auto& grid = window.content().emplaceChild<ui::PropertyGrid>();
    grid.setGeometry({0, 0, 280, 150});
    const auto reset = [&] { grid.setProperties({{"", "a", "true"}, {"", "b", "false"}}); };
    reset();
    bool clear = false;
    auto selection = grid.selectionChanged.connect([&](int row) {
        if (row == 1) {
            if (clear) {
                grid.setProperties({});
            } else {
                grid.setProperties({{"", "b", "false"}, {"", "a", "true"}});
            }
        }
    });
    const auto click = [&] {
        window.dispatchMousePress({80, 50});
        window.dispatchMouseRelease({80, 50});
    };
    click();
    REQUIRE(grid.value("a") == "true");
    CHECK_EQ(grid.value("b"), std::string("false"));
    clear = true;
    click();
    CHECK_EQ(grid.propertyCount(), 0);
    selection.disconnect();

    reset();
    grid.valueChanged.connect([&](const std::string&, const std::string&) {
        grid.setProperties({{"", "other", "value"}});
    });
    std::string observed;
    grid.valueChanged.connect([&](const std::string& key, const std::string& value) {
        observed = key + "=" + value;
    });
    CHECK(grid.setValue("a", "false"));
    CHECK_EQ(observed, std::string("a=false"));
}

TEST_CASE("controls.p18.shared_document_tracks_edits_and_save") {
    ui::Window window(makeOptions());
    auto doc = std::make_shared<ui::Document>("One");
    auto& a = window.content().emplaceChild<ui::DocumentView>(doc);
    auto& b = window.content().emplaceChild<ui::DocumentView>(doc);
    a.setGeometry({0, 0, 140, 150});
    b.setGeometry({150, 0, 140, 150});
    a.editor().setFocus();
    window.dispatchTextInput("new");
    REQUIRE(doc->content() == "new");
    CHECK_EQ(b.editor().text(), std::string("new"));
    const auto* label = dynamic_cast<const ui::Label*>(b.children().front());
    REQUIRE(label != nullptr);
    CHECK_EQ(label->text(), std::string("One *"));
    doc->setTitle("Edited");
    CHECK_EQ(label->text(), std::string("Edited *"));
    const auto path = std::filesystem::current_path() /
        std::format("aurora-doc-{}.txt", std::chrono::steady_clock::now().time_since_epoch().count());
    REQUIRE(doc->saveAs(path).has_value());
    std::filesystem::remove(path);
    CHECK_EQ(label->text(), std::string("Edited"));
    CHECK_EQ(a.editor().cursorColumn(), 3);
    CHECK(a.editor().canUndo());
    b.setDocument(std::make_shared<ui::Document>("Other"));
    a.editor().undo();
    doc->setContent("changed");
    CHECK_EQ(a.editor().text(), std::string("changed"));
    CHECK(b.editor().text().empty());
    CHECK_EQ(label->text(), std::string("Other"));
}

TEST_CASE("controls.p18.document_close_removes_subtree") {
    ui::Window window(makeOptions());
    auto& host = window.content().emplaceChild<ui::DocumentHost>();
    host.setGeometry({0, 0, 300, 230});
    auto& first = host.addDocument(std::make_shared<ui::Document>("A"));
    auto& second = host.addDocument(std::make_shared<ui::Document>("B"));
    first.editor().setFocus();
    const auto point = centerInWindow(first.editor());
    REQUIRE(window.focusWidget() == &first.editor());
    host.removeDocument(0);
    CHECK_EQ(host.count(), 1);
    CHECK_EQ(host.currentIndex(), 0);
    CHECK_EQ(host.children().size(), 1u);
    CHECK(window.focusWidget() == nullptr);
    CHECK(second.isVisible());
    CHECK(window.widgetAt(point) == &second.editor());
    auto& third = host.addDocument(std::make_shared<ui::Document>("C"));
    host.addDocument(std::make_shared<ui::Document>("D"));
    host.setCurrentIndex(1);
    host.removeDocument(0);
    CHECK(host.documentAt(host.currentIndex()) == &third);
    CHECK(third.isVisible());
    third.editor().setFocus();
    host.clearDocuments();
    CHECK_EQ(host.count(), 0);
    CHECK_EQ(host.currentIndex(), -1);
    CHECK(host.children().empty());
    CHECK(window.focusWidget() == nullptr);
    CHECK(window.widgetAt(point) == &host);
}

TEST_CASE("controls.p18.clear_docks_during_drag") {
    ui::Window window(makeOptions());
    auto& docks = window.content().emplaceChild<ui::DockContainer>();
    docks.setGeometry({0, 0, 300, 220});
    auto& other = docks.emplaceChild<ui::Label>("ordinary");
    docks.emplaceDock<ui::Panel>(ui::DockSide::Left, 120.0f);
    window.dispatchMousePress({120, 80});
    docks.clearDocks();
    docks.clearDocks();
    CHECK_EQ(docks.dockCount(), 0u);
    REQUIRE(docks.children().size() == 1u);
    CHECK(docks.children().front() == &other);
    auto& panel = docks.emplaceDock<ui::Panel>(ui::DockSide::Left, 110.0f);
    window.dispatchMouseMove({180, 80});
    window.dispatchMouseRelease({180, 80});
    CHECK_EQ(panel.geometry().width, 110.0f);
    CHECK(window.widgetAt({10, 80}) == &panel);
}

TEST_CASE("controls.p18.toast_action_is_keyboard_accessible_and_cancellable") {
    ui::Window window(makeOptions());
    auto& toast = window.content().emplaceChild<ui::Toast>("Status", std::chrono::milliseconds{0});
    toast.setGeometry({0, 0, 300, 80});
    toast.setActionText("Undo");
    int actions = 0, dismissals = 0;
    toast.actionTriggered.connect([&] {
        if (++actions == 1) toast.activateAction();  // synchronous re-entry
    });
    toast.dismissed.connect([&] { ++dismissals; });
    toast.present();
    window.dispatchMousePress({260, 40});
    CHECK_EQ(actions, 0);
    window.dispatchMouseRelease({5, 40});
    CHECK_EQ(actions, 0);
    toast.setFocus();
    CHECK(toast.hasFocus());
    window.dispatchKeyPress(ui::Key::Enter);
    CHECK_EQ(actions, 1);
    CHECK_EQ(dismissals, 1);
    toast.present();
    toast.setFocus();
    window.dispatchKeyPress(ui::Key::Space);
    CHECK_EQ(actions, 2);
    toast.present();
    window.dispatchMousePress({260, 40});
    window.dispatchMouseRelease({260, 40});
    toast.activateAction();
    CHECK_EQ(actions, 3);
    CHECK_EQ(dismissals, 3);
}

TEST_CASE("rich_editor.p19.run_boundaries") {
    ui::RichTextEditor editor;
    editor.setRuns({ui::TextRun{.text = "abc", .bold = true}});
    editor.setSelectionRange(1, 1);
    editor.insertText("X");
    CHECK_EQ(editor.text(), "aXbc");
    REQUIRE(editor.runs().size() == 3u);
    CHECK(editor.runs().back().bold);
    editor.backspace();
    CHECK_EQ(editor.text(), "abc");
    editor.backspace();
    CHECK_EQ(editor.text(), "bc");
}
