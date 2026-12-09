// Aurora module implementation unit: defines exported entities of module aurora.
module;

#include <windows.h>
#include <objidl.h>
#include <gdiplus.h>
#include <dwmapi.h>
#include <windowsx.h>
#include <shellapi.h>
#include <uxtheme.h>
#include <imm.h>
#include <objbase.h>

module aurora.ui;

import std;
import :internal;


namespace aurora {

namespace {

constexpr float kTabPaddingHorizontal = 18.0f;
constexpr float kMinTabWidth = 64.0f;

}  // namespace

TabView::TabView() : Widget("TabView") {
    setFocusPolicy(FocusPolicy::StrongFocus);
    setCursor(CursorShape::Hand);
}

TabView::~TabView() = default;

int TabView::addTab(std::string title, std::unique_ptr<Widget> page) {
    if (!page) {
        return -1;
    }
    Widget& page_widget = addChild(std::move(page));
    const bool first_page = tabs_.empty();
    tabs_.push_back(Tab{std::move(title), &page_widget});
    markTabRectsDirty();
    if (first_page) {
        current_index_ = 0;
    }
    updatePageVisibility();
    layoutPages();
    invalidateLayout();
    update();
    if (first_page) {
        currentChanged.emit(current_index_);
    }
    return static_cast<int>(tabs_.size()) - 1;
}

int TabView::addTabKey(std::string title_key, std::unique_ptr<Widget> page) {
    const int index = addTab(tr(title_key), std::move(page));
    if (index >= 0) {
        tab_keys_.resize(tabs_.size());
        tab_keys_[static_cast<std::size_t>(index)] = std::move(title_key);
    }
    return index;
}

void TabView::retranslate() {
    for (std::size_t index = 0; index < tab_keys_.size() && index < tabs_.size(); ++index) {
        if (!tab_keys_[index].empty()) {
            tabs_[index].title = tr(tab_keys_[index]);
        }
    }
    update();
}

bool TabView::removeTab(int index) {
    if (index < 0 || index >= tabCount()) {
        return false;
    }
    Widget* page_widget = tabs_[static_cast<std::size_t>(index)].page;
    if (page_widget != nullptr) {
        if (auto owned = takeChild(*page_widget)) {
            owned.reset();
        }
    }
    tabs_.erase(tabs_.begin() + index);
    if (hover_index_ >= tabCount()) {
        hover_index_ = -1;
    }
    const int old_current = current_index_;
    if (tabs_.empty()) {
        current_index_ = -1;
        hover_index_ = -1;
    } else if (index < current_index_) {
        --current_index_;
    } else if (index == current_index_) {
        current_index_ = std::min(index, tabCount() - 1);
    }
    markTabRectsDirty();
    updatePageVisibility();
    layoutPages();
    invalidateLayout();
    update();
    if (current_index_ != old_current) {
        currentChanged.emit(current_index_);
    }
    return true;
}

void TabView::clearTabs() {
    const bool had_tabs = !tabs_.empty();
    tabs_.clear();
    clearChildren();
    const int old_current = current_index_;
    current_index_ = -1;
    hover_index_ = -1;
    markTabRectsDirty();
    layoutPages();
    invalidateLayout();
    update();
    if (had_tabs && old_current != current_index_) {
        currentChanged.emit(current_index_);
    }
}

int TabView::tabCount() const noexcept {
    return static_cast<int>(tabs_.size());
}

std::string_view TabView::tabTitle(int index) const {
    if (index < 0 || index >= tabCount()) {
        return {};
    }
    return tabs_[static_cast<std::size_t>(index)].title;
}

void TabView::setTabTitle(int index, std::string title) {
    if (index < 0 || index >= tabCount()) {
        return;
    }
    if (index < static_cast<int>(tab_keys_.size())) {
        tab_keys_[static_cast<std::size_t>(index)].clear();
    }
    Tab& tab = tabs_[static_cast<std::size_t>(index)];
    if (tab.title == title) {
        return;
    }
    tab.title = std::move(title);
    markTabRectsDirty();
    invalidateLayout();
    update();
}

void TabView::setCurrentIndex(int index) {
    const int old_current = current_index_;
    if (tabs_.empty() || index < 0) {
        current_index_ = -1;
    } else {
        current_index_ = std::min(index, tabCount() - 1);
    }
    if (current_index_ == old_current) {
        return;
    }
    updatePageVisibility();
    layoutPages();
    update();
    currentChanged.emit(current_index_);
}

int TabView::currentIndex() const noexcept {
    return current_index_;
}

Widget* TabView::currentPage() const noexcept {
    return page(current_index_);
}

Widget* TabView::page(int index) const noexcept {
    if (index < 0 || index >= tabCount()) {
        return nullptr;
    }
    return tabs_[static_cast<std::size_t>(index)].page;
}

void TabView::setTabAlignment(Align alignment) {
    if (alignment_ == alignment) {
        return;
    }
    alignment_ = alignment;
    markTabRectsDirty();
    update();
}

float TabView::tabHeaderHeight() const {
    return theme().metrics.tabHeight;
}

Size TabView::sizeHint() const {
    const Font& text_font = theme().fonts.body;
    float header_width = 0.0f;
    Size body_size{0.0f, 0.0f};
    for (const Tab& tab : tabs_) {
        const float text_width = measureText(tab.title, text_font).width;
        header_width += std::max(kMinTabWidth, text_width + 2.0f * kTabPaddingHorizontal);
        if (tab.page != nullptr) {
            body_size = body_size.expandedTo(tab.page->sizeHint());
        }
    }
    const float width = std::max({header_width, body_size.width, 240.0f});
    const float height = tabHeaderHeight() + std::max(body_size.height, 120.0f);
    return {width, height};
}

void TabView::paintEvent(PaintEvent& event) {
    Painter& painter = event.painter();
    const Theme& current_theme = theme();
    const Rect area = rect();
    const Rect header = headerRect();
    if (header.isEmpty()) {
        return;
    }
    const StyleProperties style = resolvedStyle();
    painter.fillRect(header, style.background.value_or(current_theme.palette.surfaceAlt));
    ensureTabRects();
    const Font& text_font = style.font.value_or(current_theme.fonts.body);
    const bool widget_enabled = isEnabled();
    const TextAlignment centered{TextHAlign::Center, TextVAlign::Middle};
    const float pill_inset = 5.0f;
    for (std::size_t index = 0; index < tabs_.size() && index < tab_rects_.size(); ++index) {
        const Rect& tab_rect = tab_rects_[index];
        if (tab_rect.width <= 0.0f || tab_rect.height <= 0.0f) {
            continue;
        }
        const bool active = static_cast<int>(index) == current_index_;
        const bool hovered = static_cast<int>(index) == hover_index_;
        const Rect pill{tab_rect.x + 2.0f, tab_rect.y + pill_inset, std::max(0.0f, tab_rect.width - 4.0f),
                        std::max(0.0f, tab_rect.height - 2.0f * pill_inset)};
        if (active) {
            painter.fillRoundedRect(pill, current_theme.metrics.controlRadius, current_theme.palette.surface);
        } else if (hovered && widget_enabled) {
            painter.fillRoundedRect(pill, current_theme.metrics.controlRadius, current_theme.palette.surfaceHover);
        }
        Color text_color = style.text.value_or(current_theme.palette.textSecondary);
        if (!widget_enabled) {
            text_color = current_theme.palette.textDisabled;
        } else if (active) {
            text_color = current_theme.palette.text;
        }
        painter.drawText(tab_rect, tabs_[index].title, text_font, text_color, centered);
        if (active && widget_enabled) {
            const float indicator_width = std::max(0.0f, tab_rect.width - 20.0f);
            if (indicator_width > 0.0f) {
                const Rect indicator{tab_rect.x + 10.0f, tab_rect.y + tab_rect.height - 3.0f, indicator_width, 3.0f};
                painter.fillRoundedRect(indicator, 1.5f, current_theme.palette.accent);
            }
        }
        if (active && hasFocus() && widget_enabled) {
            detail::paintFocusRing(painter, pill, current_theme.metrics.controlRadius, current_theme);
        }
    }
    painter.drawLine({0.0f, header.height - 0.5f}, {area.width, header.height - 0.5f},
                     current_theme.palette.border, current_theme.metrics.borderWidth);
}

void TabView::mousePressEvent(MouseEvent& event) {
    Widget::mousePressEvent(event);
    if (event.button() != MouseButton::Left || !isEnabled()) {
        return;
    }
    const int index = tabIndexAt(event.position());
    if (index >= 0) {
        setCurrentIndex(index);
        event.accept();
    }
}

void TabView::mouseMoveEvent(MouseEvent& event) {
    const int index = isEnabled() ? tabIndexAt(event.position()) : -1;
    if (index != hover_index_) {
        hover_index_ = index;
        update();
    }
}

void TabView::mouseLeaveEvent(MouseEvent& event) {
    (void)event;
    if (hover_index_ != -1) {
        hover_index_ = -1;
        update();
    }
}

void TabView::keyPressEvent(KeyEvent& event) {
    if (tabs_.empty() || !isEnabled()) {
        return;
    }
    const int last_index = tabCount() - 1;
    const int current = current_index_ >= 0 ? current_index_ : 0;
    bool handled = true;
    switch (event.key()) {
        case Key::Left:
            setCurrentIndex(std::max(0, current - 1));
            break;
        case Key::Right:
            setCurrentIndex(std::min(last_index, current + 1));
            break;
        case Key::Home:
            setCurrentIndex(0);
            break;
        case Key::End:
            setCurrentIndex(last_index);
            break;
        case Key::Tab:
            if (hasModifier(event.modifiers(), Modifier::Control)) {
                const bool backwards = hasModifier(event.modifiers(), Modifier::Shift);
                const int next = backwards ? (current - 1 + tabCount()) % tabCount() : (current + 1) % tabCount();
                setCurrentIndex(next);
            } else {
                handled = false;
            }
            break;
        default:
            handled = false;
            break;
    }
    if (handled) {
        event.accept();
    }
}

void TabView::layoutEvent() {
    markTabRectsDirty();
    layoutPages();
}

void TabView::ensureTabRects() const {
    if (!tab_rects_dirty_ && tab_rects_.size() == tabs_.size()) {
        return;
    }
    tab_rects_.assign(tabs_.size(), Rect{});
    tab_rects_dirty_ = false;
    if (tabs_.empty()) {
        return;
    }
    const float width = std::max(0.0f, rect().width);
    const float header = headerRect().height;
    const Font& text_font = theme().fonts.body;
    std::vector<float> natural_widths;
    natural_widths.reserve(tabs_.size());
    float total_width = 0.0f;
    for (const Tab& tab : tabs_) {
        const float text_width = measureText(tab.title, text_font).width;
        const float tab_width = std::max(kMinTabWidth, text_width + 2.0f * kTabPaddingHorizontal);
        natural_widths.push_back(tab_width);
        total_width += tab_width;
    }
    if (alignment_ == Align::Stretch) {
        const float each = width / static_cast<float>(tabs_.size());
        float x = 0.0f;
        for (std::size_t index = 0; index < tab_rects_.size(); ++index) {
            tab_rects_[index] = {x, 0.0f, each, header};
            x += each;
        }
        return;
    }
    float x = 0.0f;
    if (alignment_ == Align::Center) {
        x = (width - total_width) * 0.5f;
    } else if (alignment_ == Align::End) {
        x = width - total_width;
    }
    x = std::max(x, 0.0f);
    for (std::size_t index = 0; index < tab_rects_.size(); ++index) {
        tab_rects_[index] = {x, 0.0f, natural_widths[index], header};
        x += natural_widths[index];
    }
}

void TabView::markTabRectsDirty() {
    tab_rects_dirty_ = true;
}

void TabView::layoutPages() {
    const Rect page_area = pageRect();
    for (const Tab& tab : tabs_) {
        if (tab.page != nullptr) {
            tab.page->setGeometry(page_area);
        }
    }
}

void TabView::updatePageVisibility() {
    for (std::size_t index = 0; index < tabs_.size(); ++index) {
        if (tabs_[index].page != nullptr) {
            tabs_[index].page->setVisible(static_cast<int>(index) == current_index_);
        }
    }
}

int TabView::tabIndexAt(Point point) const {
    ensureTabRects();
    for (std::size_t index = 0; index < tab_rects_.size(); ++index) {
        if (tab_rects_[index].contains(point)) {
            return static_cast<int>(index);
        }
    }
    return -1;
}

Rect TabView::headerRect() const {
    const Size current_size = size();
    return {0.0f, 0.0f, std::max(0.0f, current_size.width), std::min(std::max(0.0f, current_size.height), tabHeaderHeight())};
}

Rect TabView::pageRect() const {
    const Rect header = headerRect();
    const Size current_size = size();
    return {0.0f, header.height, std::max(0.0f, current_size.width),
            std::max(0.0f, current_size.height - header.height)};
}

}  // namespace aurora
