#pragma once

#include <memory>
#include <string>
#include <string_view>
#include <vector>

#include "aurora/core/signal.hpp"
#include "aurora/widgets/widget.hpp"

namespace aurora {

// Tabbed page container. Pages are ordinary widgets owned by the TabView; only
// the current page is visible. The tab strip is self-painted and can be aligned
// to the start, the center or the end of the widget (or stretched to fill it).
//
// Interaction:
//  - Left click on a tab activates it.
//  - Mouse hover highlights the tab under the cursor.
//  - With keyboard focus: Left/Right/Home/End change the current tab and
//    Ctrl+Tab / Ctrl+Shift+Tab cycle through the pages.
class TabView : public Widget {
public:
    TabView();
    ~TabView() override;

    // Appends a page, takes ownership and returns its index. The first page
    // becomes current automatically.
    int addTab(std::string title, std::unique_ptr<Widget> page);
    // Removes the tab at `index` (the page is destroyed). Returns false when the
    // index is out of range.
    bool removeTab(int index);
    // Removes and destroys every tab.
    void clearTabs();

    [[nodiscard]] int tabCount() const noexcept;
    [[nodiscard]] std::string_view tabTitle(int index) const;
    void setTabTitle(int index, std::string title);

    // -1 means "no page"; values above the last index clamp to the last page.
    void setCurrentIndex(int index);
    [[nodiscard]] int currentIndex() const noexcept;
    [[nodiscard]] Widget* currentPage() const noexcept;
    // Page widget at `index`, or nullptr when the index is out of range.
    [[nodiscard]] Widget* page(int index) const noexcept;

    void setTabAlignment(Align alignment);
    [[nodiscard]] Align tabAlignment() const noexcept { return alignment_; }

    // Height of the tab strip in DIPs (theme.metrics.tabHeight).
    [[nodiscard]] float tabHeaderHeight() const;

    // Emitted whenever the current index changes (including -1 when the last
    // tab is removed). The argument is the new current index.
    Signal<void(int)> currentChanged;

    [[nodiscard]] Size sizeHint() const override;
    void paintEvent(PaintEvent& event) override;

protected:
    void mousePressEvent(MouseEvent& event) override;
    void mouseMoveEvent(MouseEvent& event) override;
    void mouseLeaveEvent(MouseEvent& event) override;
    void keyPressEvent(KeyEvent& event) override;
    void layoutEvent() override;

private:
    struct Tab {
        std::string title;
        Widget* page = nullptr;
    };

    // Recomputes the cached tab rectangles for the current geometry/alignment.
    void ensureTabRects() const;
    void markTabRectsDirty();
    void layoutPages();
    void updatePageVisibility();
    void synchronizeCurrentIndex(bool emit_change);
    [[nodiscard]] int tabIndexAt(Point point) const;
    [[nodiscard]] Rect headerRect() const;
    [[nodiscard]] Rect pageRect() const;

    std::vector<Tab> tabs_;
    int current_index_ = -1;
    int hover_index_ = -1;
    Align alignment_ = Align::Start;

    // Cached tab strip layout; mutable so painting and hit testing can refresh
    // it without logical state changes.
    mutable std::vector<Rect> tab_rects_;
    mutable bool tab_rects_dirty_ = true;
};

}  // namespace aurora
