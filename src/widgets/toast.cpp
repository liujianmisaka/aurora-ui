// Aurora module implementation unit: toast notification widget.
module aurora.ui;

import std;

namespace aurora {

namespace {
constexpr float kToastPadding = 14.0f;
constexpr float kToastGap = 8.0f;
constexpr float kToastMinWidth = 240.0f;
constexpr float kToastMaxWidth = 420.0f;
constexpr float kToastActionWidth = 72.0f;
}  // namespace

Toast::Toast(std::string message, std::chrono::milliseconds duration)
    : Widget("Toast"), message_(std::move(message)), duration_(duration) {
    setFocusPolicy(FocusPolicy::None);
    timer_.setSingleShot(true);
    timer_connection_ = timer_.timeout.connect([this] { dismiss(); });
}

void Toast::setTitle(std::string title) {
    title_ = std::move(title);
    update();
}

void Toast::setMessage(std::string message) {
    message_ = std::move(message);
    update();
}

void Toast::setActionText(std::string text) {
    action_text_ = std::move(text);
    setFocusPolicy(hasAction() ? FocusPolicy::StrongFocus : FocusPolicy::None);
    if (!hasAction()) {
        setPressed(false);
        clearFocus();
    }
    update();
}

void Toast::present() {
    if (presented_) {
        return;
    }
    presented_ = true;
    show();
    raise();
    if (duration_.count() > 0) {
        timer_.start(duration_);
    }
    update();
}

void Toast::dismiss() {
    timer_.stop();
    if (!presented_) {
        return;
    }
    setPressed(false);
    presented_ = false;
    hide();
    dismissed.emit();
}

void Toast::activateAction() {
    if (activating_ || !isEnabled() || !hasAction() || !presented_) {
        return;
    }
    // Keep action-before-dismiss order even when a slot calls activateAction().
    struct Reset {
        bool& flag;
        ~Reset() { flag = false; }
    } reset{activating_};
    activating_ = true;
    actionTriggered.emit();
    dismiss();
}

Rect Toast::actionRect() const noexcept {
    if (!hasAction()) {
        return {};
    }
    const Rect area = rect();
    const float width = std::min(kToastActionWidth, std::max(0.0f, area.width - kToastPadding * 2.0f));
    return {area.right() - kToastPadding - width, area.y + kToastPadding, width,
            std::max(0.0f, area.height - kToastPadding * 2.0f)};
}

Size Toast::sizeHint() const {
    const float text_width =
        measureText(message_.empty() ? title_ : message_, theme().fonts.body, kToastMaxWidth).width;
    const float width = std::clamp(text_width + kToastPadding * 2.0f +
                                       (hasAction() ? kToastActionWidth + kToastGap : 0.0f),
                                   kToastMinWidth, kToastMaxWidth);
    const float height = title_.empty() ? 58.0f : 78.0f;
    return {width, height};
}

void Toast::paintEvent(PaintEvent& event) {
    Painter& painter = event.painter();
    const Rect area = rect();
    if (area.isEmpty()) {
        return;
    }
    const Theme& current = theme();
    painter.fillRoundedRect(area, 8.0f, current.palette.surfaceAlt);
    painter.drawRoundedRect(area, 8.0f,
                            current.palette.border, 1.0f);

    Rect content = area.deflated(Insets::all(kToastPadding));
    if (hasAction()) {
        content.width = std::max(0.0f, content.width - actionRect().width - kToastGap);
    }
    float text_top = content.y;
    if (!title_.empty()) {
        const float title_height = std::max(18.0f, textLineHeight(current.fonts.bodyStrong));
        painter.drawText({content.x, text_top, content.width, title_height}, title_,
                         current.fonts.bodyStrong, current.palette.text,
                         TextAlignment{TextHAlign::Left, TextVAlign::Middle}, false, true);
        text_top += title_height + 2.0f;
    }
    const Rect message_rect{content.x, text_top, content.width, content.bottom() - text_top};
    painter.drawText(message_rect, message_, current.fonts.body, current.palette.textSecondary,
                     TextAlignment{TextHAlign::Left, TextVAlign::Top}, true, true);

    if (hasAction()) {
        const Rect action = actionRect().deflated(Insets::all(4.0f));
        painter.drawText(action, action_text_, current.fonts.bodyStrong, current.palette.accent,
                         TextAlignment{TextHAlign::Right, TextVAlign::Middle}, false, true);
    }
}

void Toast::mousePressEvent(MouseEvent& event) {
    if (event.button() != MouseButton::Left) {
        Widget::mousePressEvent(event);
        return;
    }
    if (isEnabled() && presented_ && hasAction() && actionRect().contains(event.position())) {
        setFocus();
        setPressed(true);
        event.accept();
        return;
    }
    Widget::mousePressEvent(event);
}

void Toast::mouseReleaseEvent(MouseEvent& event) {
    if (event.button() != MouseButton::Left || !isPressed()) {
        Widget::mouseReleaseEvent(event);
        return;
    }
    setPressed(false);
    event.accept();
    if (actionRect().contains(event.position())) {
        activateAction();
    }
}

void Toast::keyPressEvent(KeyEvent& event) {
    if (hasAction() && (event.key() == Key::Enter || event.key() == Key::Space)) {
        event.accept();
        activateAction();
        return;
    }
    Widget::keyPressEvent(event);
}

AccessibleInfo Toast::accessibility() {
    AccessibleInfo info;
    info.role = AccessibleRole::Text;
    if (isPresented() && hasAction()) {
        info.role = AccessibleRole::Button;
        info.default_name = actionText();
        info.invoke = [this] { activateAction(); };
    }
    return info;
}

}  // namespace aurora
