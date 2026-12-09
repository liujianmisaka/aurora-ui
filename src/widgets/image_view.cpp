// Aurora UI: image display widget.
module aurora.ui;

import std;
import :internal;

namespace aurora {

ImageView::ImageView() : Widget("ImageView") {}

void ImageView::setImage(Image image) {
    image_ = std::move(image);
    update();
}

void ImageView::setStretch(bool stretch) {
    stretch_ = stretch;
    update();
}

Size ImageView::sizeHint() const {
    if (image_.isNull()) {
        return {160.0f, 120.0f};
    }
    const Size pixels = image_.size();
    return {pixels.width, pixels.height};
}

void ImageView::paintEvent(PaintEvent& event) {
    Painter& painter = event.painter();
    const Rect area = rect();
    if (image_.isNull() || area.isEmpty()) {
        return;
    }
    if (stretch_) {
        painter.drawImage(area, image_, true);
        return;
    }
    const Size pixels = image_.size();
    const float scale = std::min(area.width / std::max(1.0f, pixels.width),
                                 area.height / std::max(1.0f, pixels.height));
    const float width = pixels.width * scale;
    const float height = pixels.height * scale;
    const Rect target{area.x + (area.width - width) * 0.5f, area.y + (area.height - height) * 0.5f,
                      width, height};
    painter.drawImage(target, image_, true);
}

}  // namespace aurora
