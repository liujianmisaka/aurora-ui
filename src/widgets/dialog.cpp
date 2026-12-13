module aurora.ui;

import std;

namespace aurora::detail {

namespace {

constexpr float kMinButtonWidth = 84.0f;
constexpr float kMinDialogWidth = 300.0f;
constexpr float kMinDialogHeight = 120.0f;

}  // namespace

// Root content widget of a Dialog: paints the themed surface, keeps the body
// widget and the bottom-right button row laid out manually (dialogs have a
// fixed geometry, so a fixed layout is simpler than a generic Layout).
class DialogRoot final : public Widget {
public:
    DialogRoot() : Widget("DialogRoot") {}
    ~DialogRoot() override = default;

    void setBody(std::unique_ptr<Widget> body) {
        if (!body) {
            return;
        }
        if (body_ != nullptr) {
            removeChild(*body_);
            body_ = nullptr;
        }
        Widget& added = addChild(std::move(body));
        added.lower();
        body_ = &added;
        layoutChildren();
        invalidateLayout();
        update();
    }

    [[nodiscard]] Widget* body() const noexcept { return body_; }

    void addButton(std::unique_ptr<Button> button) {
        Button* raw = button.get();
        if (raw == nullptr) {
            return;
        }
        addChild(std::move(button));
        buttons_.push_back(raw);
        if (raw->isDefault()) {
            default_button_ = raw;
        }
        layoutChildren();
        invalidateLayout();
        update();
    }

    [[nodiscard]] Button* defaultButton() const noexcept { return default_button_; }

    [[nodiscard]] Size sizeHint() const override {
        const Theme& current_theme = theme();
        const float padding = current_theme.metrics.padding;
        Size body_size{0.0f, 0.0f};
        if (body_ != nullptr) {
            body_size = body_->sizeHint();
        }
        float height = 2.0f * padding + body_size.height;
        if (!buttons_.empty()) {
            height += current_theme.metrics.spacing + current_theme.metrics.controlHeight;
        }
        return {std::max(kMinDialogWidth, body_size.width + 2.0f * padding),
                std::max(kMinDialogHeight, height)};
    }

    void paintEvent(PaintEvent& event) override {
        Painter& painter = event.painter();
        const Theme& current_theme = theme();
        const Rect area = rect();
        painter.fillRect(area, current_theme.palette.surface);
        if (buttons_.empty()) {
            return;
        }
        const float separator_y = area.height - current_theme.metrics.padding -
                                  current_theme.metrics.controlHeight -
                                  current_theme.metrics.spacing * 0.5f;
        painter.drawLine({current_theme.metrics.padding, separator_y},
                         {area.width - current_theme.metrics.padding, separator_y},
                         current_theme.palette.separator, current_theme.metrics.borderWidth);
    }

protected:
    void resizeEvent(ResizeEvent& event) override {
        Widget::resizeEvent(event);
        layoutChildren();
    }

private:
    void layoutChildren() {
        const Theme& current_theme = theme();
        const float padding = current_theme.metrics.padding;
        const float spacing = current_theme.metrics.spacing;
        const float control_height = current_theme.metrics.controlHeight;
        const Rect area = rect();
        const float content_width = std::max(0.0f, area.width - 2.0f * padding);
        const float content_top = padding;
        float body_height = std::max(0.0f, area.height - 2.0f * padding);
        if (!buttons_.empty()) {
            const float button_top = std::max(content_top, area.height - padding - control_height);
            body_height = std::max(0.0f, button_top - spacing - content_top);
            std::vector<float> widths;
            widths.reserve(buttons_.size());
            float total_width = spacing * static_cast<float>(buttons_.size() - 1);
            for (const Button* button : buttons_) {
                const float width = std::max(button->sizeHint().width, kMinButtonWidth);
                widths.push_back(width);
                total_width += width;
            }
            float x = area.width - padding - total_width;
            for (std::size_t index = 0; index < buttons_.size(); ++index) {
                buttons_[index]->setGeometry({x, button_top, widths[index], control_height});
                x += widths[index] + spacing;
            }
        }
        if (body_ != nullptr) {
            body_->setGeometry({padding, content_top, content_width, body_height});
        }
    }

    Widget* body_ = nullptr;
    std::vector<Button*> buttons_;
    Button* default_button_ = nullptr;
};

}  // namespace aurora::detail

namespace aurora {

Dialog::Dialog(std::string title, Size size)
    : Window(WindowOptions{.title = std::move(title),
                           .size = size,
                           .minimumSize = {260.0f, 140.0f},
                           .resizable = false,
                           .centered = true,
                           .darkTitleBar = true}) {
    auto root = std::make_unique<detail::DialogRoot>();
    root_ = root.get();
    setContent(std::move(root));
    key_pressed_ = keyPressed.connect([this](Key key, Modifier modifiers) {
        if (key == Key::Enter && !hasModifier(modifiers, Modifier::Shift)) {
            activateDefaultButton();
        }
    });
}

Result<std::unique_ptr<Dialog>> Dialog::fromForm(
    const UiRegistry& registry, const UiNode& root, std::shared_ptr<UiBindingContext> fields,
    std::shared_ptr<CommandRouter> commands, std::function<bool()> submit) {
    if (root.type != "panel" || root.attribute("dialog") != "true" || !submit)
        return std::unexpected(Error::make(ErrorCode::InvalidArgument, "expected dialog panel and submit callback"));
    auto body = registry.buildLive(root, fields, commands);
    if (!body) return std::unexpected(body.error());
    const auto size = (*body)->size();
    auto dialog = std::make_unique<Dialog>(root.attribute("title"), Size{size.width + 32, size.height + 84});
    dialog->setMinimumSize({std::stof(root.attribute("minWidth","260")),std::stof(root.attribute("minHeight","140"))});
    dialog->setCommandRouter(std::move(commands));
    dialog->setBodyWidget(std::move(*body));
    auto accept = std::make_unique<Button>(root.attribute("acceptText","OK"));
    accept->setDefault(true);
    accept->setVariant(ButtonVariant::Primary);
    accept->clicked.connect([d=dialog.get(), fields, submit] { if (submit()) d->accept(); });
    dialog->root_->addButton(std::move(accept));
    dialog->bodyWidget()->forEachPreorder([host=dialog.get()](Widget& w) {
        if (auto* box=dynamic_cast<TextBox*>(&w))
            box->submitted.connect([host] { host->activateDefaultButton(); });
    });
    if (root.has("applyText"))
        dialog->addActionButton(root.attribute("applyText")).clicked.connect([submit] { (void)submit(); });
    dialog->addButton(root.attribute("cancelText","Cancel"),DialogResult::Rejected);
    return dialog;
}

Dialog::~Dialog() = default;

void Dialog::setBodyWidget(std::unique_ptr<Widget> body) {
    if (root_ != nullptr) {
        root_->setBody(std::move(body));
    }
}

Widget* Dialog::bodyWidget() const noexcept {
    return root_ != nullptr ? root_->body() : nullptr;
}

Button& Dialog::addButton(std::string text, DialogResult result) {
    auto button = std::make_unique<Button>(std::move(text));
    Button* raw = button.get();
    if (result == DialogResult::Accepted) {
        button->setVariant(ButtonVariant::Primary);
        if (root_ == nullptr || root_->defaultButton() == nullptr) {
            button->setDefault(true);
        }
    }
    raw->clicked.connect([this, result] {
        setDialogResult(result);
        close();
    });
    root_->addButton(std::move(button));
    return *raw;
}

Button& Dialog::addActionButton(std::string text) {
    auto button = std::make_unique<Button>(std::move(text));
    Button* raw = button.get();
    root_->addButton(std::move(button));
    return *raw;
}

DialogResult Dialog::exec(Window* owner) {
    return showModal(owner);
}

void Dialog::activateDefaultButton() {
    if (root_ == nullptr) {
        return;
    }
    if (Button* button = root_->defaultButton(); button != nullptr) {
        if (button->isEnabled() && button->isVisible()) {
            button->clicked.emit();
        }
    }
}

DialogResult MessageDialog::show(Window* owner, std::string title, std::string text, MessageBoxButtons buttons) {
    static const Theme& fallback_theme = defaultTheme();
    const Application* application = Application::instance();
    const Theme& current_theme = application != nullptr ? application->theme() : fallback_theme;
    const float dialog_width = 420.0f;
    const float content_width = std::max(1.0f, dialog_width - 2.0f * current_theme.metrics.padding);
    const Size text_size = measureText(text, current_theme.fonts.body, content_width);
    const float body_height = std::max(text_size.height, textLineHeight(current_theme.fonts.body));
    const float dialog_height =
        std::max(150.0f, 2.0f * current_theme.metrics.padding + body_height + current_theme.metrics.spacing +
                             current_theme.metrics.controlHeight);
    Dialog dialog(std::move(title), {dialog_width, dialog_height});
    auto body = std::make_unique<Label>(std::move(text));
    body->setWrap(true);
    dialog.setBodyWidget(std::move(body));
    switch (buttons) {
        case MessageBoxButtons::Ok:
            dialog.addButton("OK", DialogResult::Accepted);
            break;
        case MessageBoxButtons::OkCancel:
            dialog.addButton("OK", DialogResult::Accepted);
            dialog.addButton("Cancel", DialogResult::Rejected);
            break;
    }
    return dialog.exec(owner);
}

}  // namespace aurora

