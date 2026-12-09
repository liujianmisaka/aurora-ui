// Aurora UI: Chart implementation (single-series line/bar).
module;

#include <windows.h>

module aurora.ui;

import std;
import :internal;

namespace aurora {

namespace {

constexpr float kPadding = 10.0f;

}  // namespace

Chart::Chart() : Widget("Chart") {}

Chart::~Chart() = default;

void Chart::setValues(std::vector<double> values) {
    values_ = std::move(values);
    update();
    valuesChanged.emit();
}

double Chart::maximum() const noexcept {
    double maximum = 0.0;
    for (double value : values_) {
        maximum = std::max(maximum, value);
    }
    return maximum;
}

void Chart::setChartType(ChartType type) {
    type_ = type;
    update();
}

Size Chart::sizeHint() const {
    return {240.0f, 140.0f};
}

void Chart::paintEvent(PaintEvent& event) {
    Painter& painter = event.painter();
    const Theme& current_theme = theme();
    const Rect area = rect();
    painter.fillRoundedRect(area, current_theme.metrics.controlRadius,
                            current_theme.palette.surfaceAlt);
    painter.drawRoundedRect(area, current_theme.metrics.controlRadius,
                            current_theme.palette.border);
    if (values_.empty()) {
        return;
    }
    const Rect plot{area.x + kPadding, area.y + kPadding, area.width - kPadding * 2.0f,
                    area.height - kPadding * 2.0f};
    if (plot.width <= 0.0f || plot.height <= 0.0f) {
        return;
    }
    painter.drawLine({plot.x, plot.bottom()}, {plot.right(), plot.bottom()},
                     current_theme.palette.border);
    painter.drawLine({plot.x, plot.y}, {plot.x, plot.bottom()}, current_theme.palette.border);
    const double max_value = std::max(1.0, maximum());
    const int count = static_cast<int>(values_.size());
    if (type_ == ChartType::Bar) {
        const float slot = plot.width / static_cast<float>(count);
        for (int index = 0; index < count; ++index) {
            const float value = static_cast<float>(values_[static_cast<std::size_t>(index)]);
            const float bar_height = plot.height * (value / static_cast<float>(max_value));
            const float bar_width = std::max(2.0f, slot * 0.6f);
            painter.fillRect({plot.x + static_cast<float>(index) * slot +
                                  (slot - bar_width) * 0.5f,
                              plot.bottom() - bar_height, bar_width, bar_height},
                             current_theme.palette.accent);
        }
        return;
    }
    Point previous{};
    for (int index = 0; index < count; ++index) {
        const float x = plot.x + (count == 1 ? plot.width * 0.5f
                                             : plot.width * static_cast<float>(index) /
                                                   static_cast<float>(count - 1));
        const float value = static_cast<float>(values_[static_cast<std::size_t>(index)]);
        const Point point{x, plot.bottom() - plot.height * (value / static_cast<float>(max_value))};
        if (index > 0) {
            painter.drawLine(previous, point, current_theme.palette.accent, 2.0f);
        }
        previous = point;
    }
}

}  // namespace aurora

