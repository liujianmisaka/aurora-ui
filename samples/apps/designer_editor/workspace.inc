class WorkArea final : public aurora::Widget {
public:
    WorkArea() : Widget("DesignerWorkspace") {}
    std::function<void(Size)> arrange;
    void resizeEvent(aurora::ResizeEvent& e) override {
        Widget::resizeEvent(e);
        if (arrange)
            arrange(size());
    }
};

// All rows use the same minimum workspace and remain visible at 760 x 520.
using Slot = std::pair<aurora::Widget*, float>;
void row(float left, float top, float width, std::initializer_list<Slot> slots) {
    float total = 0;
    for (const auto& slot : slots)
        total += slot.second;
    const float scale = (width - 5 * (slots.size() - 1)) / total;
    for (auto [item, weight] : slots) {
        const float span = std::floor(weight * scale);
        item->setGeometry({left, top, span, 30});
        left += span + 5;
    }
}

class Outline final : public aurora::ListBox {
public:
    std::function<void(int)> fold;
    std::function<void(int, int, int)> drop;
    std::function<void(int)> reorder;
    std::function<void()> cancel;
    void cancelInteraction() override {
        ListBox::cancelInteraction();
        source_ = -1;
        dest_ = -1;
        update();
    }
    void paintEvent(aurora::PaintEvent& event) override {
        ListBox::paintEvent(event);
        if (dest_ < 0)
            return;
        auto r = itemRect(dest_);
        if (side_ == 0)
            event.painter().drawRect(r, theme().palette.accent, 2);
        else
            event.painter().fillRect({0, side_ < 0 ? r.y : r.bottom() - 2, r.width, 2},
                                     theme().palette.accent);
    }

protected:
    void mousePressEvent(aurora::MouseEvent& e) override {
        cancelInteraction();
        const auto prior = count();
        ListBox::mousePressEvent(e);
        if (count() != prior) {
            cancelInteraction();
            return;
        }
        if (e.button() != aurora::MouseButton::Left || e.position().x > size().width - 15)
            return;
        source_ = index(e.position());
        origin_ = e.position();
        if (source_ >= 0 && e.position().x < 24 && fold) {
            auto i = source_;
            cancelInteraction();
            fold(i);
        }
    }
    void mouseMoveEvent(aurora::MouseEvent& e) override {
        if (source_ < 0 || std::abs(origin_.y - e.position().y) < 5) {
            if (dest_ >= 0)
                update();
            dest_ = -1;
            ListBox::mouseMoveEvent(e);
            return;
        }
        // Step the existing list viewport near its edges. Never change the source selection.
        if (e.position().y < 8 || e.position().y > size().height - 8) {
            aurora::WheelEvent step(e.position(), e.globalPosition(), 0, e.position().y < 8 ? 1.0f : -1.0f,
                                    aurora::Modifier::None);
            ListBox::wheelEvent(step);
        }
        dest_ = index(e.position());
        if (dest_ >= 0) {
            auto bounds = itemRect(dest_);
            float fraction = (e.position().y - bounds.y) / bounds.height;
            side_ = fraction < 0.27f ? -1 : fraction > 0.73f ? 1 : 0;
        }
        update();
        e.accept();
    }
    void mouseReleaseEvent(aurora::MouseEvent& e) override {
        auto src = source_, dst = dest_;
        ListBox::mouseReleaseEvent(e);
        cancelInteraction();
        if (src >= 0 && dst >= 0 && src != dst && dst == index(e.position()) && drop)
            drop(src, dst, side_);
    }
    void keyPressEvent(aurora::KeyEvent& e) override {
        using K = aurora::Key;
        const auto k = e.key();
        if (k == K::Escape) {
            cancelInteraction();
            if (cancel)
                cancel();
        } else if (k == K::Space && currentIndex() >= 0 && fold)
            fold(currentIndex());
        else if ((k == K::Up || k == K::Down) &&
                 (e.modifiers() & aurora::Modifier::Control) != aurora::Modifier::None && reorder)
            reorder(k == K::Up ? -1 : 1);
        else {
            ListBox::keyPressEvent(e);
            return;
        }
        e.accept();
    }

private:
    int index(Point p) const {
        if (rect().contains(p))
            for (int i = 0; i < count(); ++i)
                if (itemRect(i).contains(p))
                    return i;
        return -1;
    }
    int source_ = -1, dest_ = -1, side_ = 0;
    Point origin_{};
};
