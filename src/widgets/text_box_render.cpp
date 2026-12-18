// Display text, hit testing, geometry and painting.
module aurora.ui;

import std;
import :control_style;
import :editing;

namespace aurora {

using detail::isHighSurrogate;
using detail::isLowSurrogate;

namespace {

constexpr float kHorizontalPadding = 10.0f;
constexpr float kVerticalPadding = 4.0f;
constexpr float kCaretWidth = 1.5f;

// Keep the existing metrics and raster path for plain ASCII fields.
bool needsShaping(std::wstring_view display) {
    return std::ranges::any_of(display, [](wchar_t c) { return c > 0x7f; });
}

[[nodiscard]] float measureWidePrefix(const Font& font, std::wstring_view text) {
    if (text.empty()) {
        return 0.0f;
    }
    return measureText(wideToUtf8(text), font).width;
}

}  // namespace

float TextBox::unitWidth() const {
    return !numeric_ || numeric_->unit.empty() ? 0.0f :
        std::min(rect().width / 2, measureText(numeric_->unit, font()).width + 6);
}

Size TextBox::sizeHint() const {
    const float height = std::max(1.0f, theme().metrics.inputHeight);
    return {220.0f, height};
}

std::wstring TextBox::displayText() const {
    if (!password_ || text_.empty()) {
        return text_;
    }
    std::wstring display;
    display.reserve(text_.size());
    for (std::size_t index = 0; index < text_.size(); ++index) {
        display.push_back(L'\u25CF');
        if (isHighSurrogate(text_[index]) && index + 1 < text_.size() && isLowSurrogate(text_[index + 1])) {
            ++index;
        }
    }
    return display;
}

int TextBox::displayIndex(int caret) const {
    const int clamped = std::clamp(caret, 0, static_cast<int>(text_.size()));
    if (!password_) {
        return clamped;
    }
    int display_index = 0;
    for (int position = 0; position < clamped; ++position) {
        if (isHighSurrogate(text_[static_cast<std::size_t>(position)]) && position + 1 < clamped &&
            isLowSurrogate(text_[static_cast<std::size_t>(position) + 1])) {
            ++position;
        }
        ++display_index;
    }
    return display_index;
}

float TextBox::textOriginX() const {
    const Rect area = rect();
    const Rect text_area = area.deflated(Insets{kHorizontalPadding, kVerticalPadding, kHorizontalPadding + unitWidth(), kVerticalPadding});
    if (text_area.width <= 0.0f) {
        return text_area.x;
    }
    const std::wstring display = displayText();
    const float total_width = password_ || !needsShaping(display) ? measureWidePrefix(font(), display)
        : TextLayout(wideToUtf8(display), font(), 1000000.f).size().width;
    if (display.empty() || total_width <= text_area.width) {
        switch (alignment_) {
            case TextHAlign::Left:
                return text_area.x;
            case TextHAlign::Center:
                return text_area.x + (text_area.width - total_width) * 0.5f;
            case TextHAlign::Right:
                return text_area.right() - total_width;
        }
        return text_area.x;
    }
    return text_area.x - scroll_offset_;
}

int TextBox::caretForPositionX(float x) const {
    const std::wstring display = displayText();
    if (display.empty()) {
        return 0;
    }
    const float origin = textOriginX();
    const float target = x - origin;

    if (!password_ && needsShaping(display)) {
        TextLayout layout(wideToUtf8(display), font(), 1000000.f);
        if (layout.valid()) return layout.hitTest({target, 0.5f * layout.size().height});
    }

    // Map display-unit boundaries back to UTF-16 caret boundaries so password
    // dots (one per code point) and surrogate pairs stay consistent.
    std::vector<int> caret_at(display.size() + 1, 0);
    if (!password_) {
        for (std::size_t index = 0; index < caret_at.size(); ++index) {
            caret_at[index] = static_cast<int>(index);
        }
    } else {
        std::size_t display_index = 0;
        int caret_position = 0;
        const int text_length = static_cast<int>(text_.size());
        while (caret_position < text_length && display_index < display.size()) {
            ++caret_position;
            if (caret_position < text_length && isLowSurrogate(text_[static_cast<std::size_t>(caret_position)]) &&
                isHighSurrogate(text_[static_cast<std::size_t>(caret_position) - 1])) {
                ++caret_position;
            }
            ++display_index;
            caret_at[display_index] = caret_position;
        }
    }

    const Font& text_font = font();
    // Prefix widths are monotonic, so binary search the nearest display
    // boundary instead of measuring every prefix (O(log n) instead of O(n)).
    int low = 0;
    int high = static_cast<int>(display.size());
    while (low < high) {
        const int middle = (low + high + 1) / 2;
        const float width =
            measureWidePrefix(text_font, std::wstring_view(display).substr(0, static_cast<std::size_t>(middle)));
        if (width <= target) {
            low = middle;
        } else {
            high = middle - 1;
        }
    }
    int best_index = low;
    if (low + 1 < static_cast<int>(display.size())) {
        const float current_width =
            measureWidePrefix(text_font, std::wstring_view(display).substr(0, static_cast<std::size_t>(low)));
        const float next_width = measureWidePrefix(
            text_font, std::wstring_view(display).substr(0, static_cast<std::size_t>(low + 1)));
        if (std::fabs(next_width - target) < std::fabs(current_width - target)) {
            best_index = low + 1;
        }
    }
    return detail::clusterStart(text_, caret_at[static_cast<std::size_t>(best_index)]);
}

void TextBox::paintEvent(PaintEvent& event) {
    const detail::EditableTextScope editable;
    Painter& painter = event.painter();
    const Theme& current_theme = theme();
    const Rect area = rect();
    if (area.isEmpty()) {
        return;
    }

    const bool enabled = isEnabled();
    detail::ControlVisualState state;
    state.hovered = isHovered() && enabled;
    state.pressed = isPressed();
    state.focused = hasFocus();
    state.enabled = enabled;

    const Color fill = detail::interactiveFill(current_theme.palette.surfaceAlt, current_theme, state);
    Color border = current_theme.palette.border;
    if (enabled) {
        if (state.focused) {
            border = current_theme.palette.accent;
        } else if (state.hovered) {
            border = current_theme.palette.borderStrong;
        }
    }
    if (!input_error_.empty()) border = current_theme.palette.danger;
    const float radius = current_theme.metrics.controlRadius;
    const StyleProperties style = resolvedStyle();
    detail::paintSurface(painter, area, style.radius.value_or(radius),
                         style.background.value_or(fill),
                         style.border.has_value() ? style.border : std::optional<Color>(border),
                         current_theme);

    const Rect text_area =
        area.deflated(Insets{kHorizontalPadding, kVerticalPadding, kHorizontalPadding + unitWidth(), kVerticalPadding});
    if (text_area.width <= 0.0f || text_area.height <= 0.0f) {
        return;
    }

    if (auto width = unitWidth(); width > 0)
        painter.drawText({text_area.right(), text_area.y, width, text_area.height}, numeric_->unit, font(),
                         current_theme.palette.textSecondary, {TextHAlign::Right, TextVAlign::Middle}, false, true);
    const Font& text_font = style.font.value_or(font());
    const float line_height = textLineHeight(text_font);
    const float line_top = text_area.y + (text_area.height - line_height) * 0.5f;
    const std::wstring display = displayText();
    std::optional<TextLayout> layout;
    if (!password_ && needsShaping(display)) {
        layout.emplace(wideToUtf8(display), text_font, 1000000.f);
        if (!layout->valid()) layout.reset();
    }
    const float total_width = layout ? layout->size().width : measureWidePrefix(text_font, display);
    const int caret_display = displayIndex(caret_);

    const auto prefix_width = [&](int display_index) -> float {
        if (display_index <= 0) {
            return 0.0f;
        }
        const std::size_t count =
            static_cast<std::size_t>(std::min(display_index, static_cast<int>(display.size())));
        if (count == 0) {
            return 0.0f;
        }
        return painter.measureText(wideToUtf8(std::wstring_view(display).substr(0, count)), text_font).width;
    };
    const float caret_offset = layout ? layout->caretRect(caret_display).x : prefix_width(caret_display);

    // Horizontal scrolling: keep the caret inside the visible text area.
    float origin = text_area.x;
    if (!display.empty() && total_width > text_area.width) {
        if (caret_offset - scroll_offset_ > text_area.width - 2.0f) {
            scroll_offset_ = caret_offset - text_area.width + 2.0f;
        }
        if (caret_offset - scroll_offset_ < 0.0f) {
            scroll_offset_ = caret_offset;
        }
        scroll_offset_ = clampf(scroll_offset_, 0.0f, total_width - text_area.width);
        origin = text_area.x - scroll_offset_;
    } else {
        scroll_offset_ = 0.0f;
        if (!display.empty()) {
            switch (alignment_) {
                case TextHAlign::Left:
                    origin = text_area.x;
                    break;
                case TextHAlign::Center:
                    origin = text_area.x + (text_area.width - total_width) * 0.5f;
                    break;
                case TextHAlign::Right:
                    origin = text_area.right() - total_width;
                    break;
            }
        }
    }
    cached_text_origin_ = origin;
    cached_caret_x_ = origin + caret_offset;

    painter.save();
    painter.clipRect(text_area);
    if (state.focused && hasSelection() && layout) {
        for (auto box : layout->selectionRects(selectionStart(), selectionEnd())) {
            box.x += origin;
            box.y += line_top;
            painter.fillRect(box, current_theme.palette.selection);
        }
    } else if (state.focused && hasSelection()) {
        const float selection_a = prefix_width(displayIndex(selectionStart()));
        const float selection_b = prefix_width(displayIndex(selectionEnd()));
        const Rect selection_rect{origin + selection_a, line_top, selection_b - selection_a, line_height};
        painter.fillRect(selection_rect, current_theme.palette.selection);
    }

    const Color text_color = enabled ? current_theme.palette.text : current_theme.palette.textDisabled;
    if (!display.empty()) {
        const std::string display_utf8 = wideToUtf8(display);
        const Rect text_bounds{origin, line_top, total_width + 4.0f, line_height};
        if (!layout || !painter.drawLayout({origin, line_top}, *layout, text_color))
            painter.drawText(text_bounds, display_utf8, text_font, text_color,
                         TextAlignment{TextHAlign::Left, TextVAlign::Middle}, false, false);
    } else if (!placeholder_.empty()) {
        painter.drawText(text_area, wideToUtf8(placeholder_), text_font, current_theme.palette.textDisabled,
                         TextAlignment{alignment_, TextVAlign::Middle}, false, true);
    }

    if (state.focused && (caret_visible_ || isComposing()) && enabled) {
        float caret_x = origin + caret_offset;
        if (!composition_.empty()) {
            const std::wstring preedit = password_ ? std::wstring(composition_.size(), L'\u25CF') : composition_;
            const TextLayout input(wideToUtf8(preedit), text_font, 1000000.f);
            const float composition_width = input.size().width;
            const float composition_caret = input.caretRect(composition_cursor_).x;
            painter.drawLayout({caret_x, line_top}, input, text_color);
            painter.drawLine({caret_x, line_top + line_height}, {caret_x + composition_width, line_top + line_height},
                             text_color, 1.0f);
            caret_x += composition_caret;
            cached_caret_x_ = caret_x;
        }
        painter.drawLine({caret_x, line_top}, {caret_x, line_top + line_height}, current_theme.palette.text,
                         kCaretWidth);
    }
    painter.restore();
}

Rect TextBox::caretRect() const {
    const Rect area = boundsInWindow();
    const float line_height = textLineHeight(font());
    const float text_top =
        area.y + kVerticalPadding + std::max(0.0f, area.height - kVerticalPadding * 2.0f - line_height) * 0.5f;
    const float local_x = cached_caret_x_ > 0.0f ? cached_caret_x_ : kHorizontalPadding;
    return Rect{area.x + local_x, text_top, kCaretWidth, line_height};
}

}  // namespace aurora
