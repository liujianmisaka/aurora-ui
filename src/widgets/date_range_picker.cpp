// Aurora UI: DateRangePicker (two DatePicker fields).
module;

#include <windows.h>

module aurora.ui;

import std;
import :internal;

namespace aurora {

namespace {

constexpr float kPadding = 8.0f;
constexpr float kGap = 8.0f;

}  // namespace

DateRangePicker::DateRangePicker() : Widget("DateRangePicker") {
    setFocusPolicy(FocusPolicy::None);
    auto start = std::make_unique<DatePicker>(start_);
    start_picker_ = start.get();
    addChild(std::move(start));
    auto end = std::make_unique<DatePicker>(end_);
    end_picker_ = end.get();
    addChild(std::move(end));
    start_picker_->dateChanged.connect([this](Date date) {
        start_ = date;
        applyDateChange();
    });
    end_picker_->dateChanged.connect([this](Date date) {
        end_ = date;
        applyDateChange();
    });
}

DateRangePicker::~DateRangePicker() = default;

void DateRangePicker::setRange(Date start, Date end) {
    start_ = start;
    end_ = end;
    if (start_picker_ != nullptr) {
        start_picker_->setDate(start_);
    }
    if (end_picker_ != nullptr) {
        end_picker_->setDate(end_);
    }
    update();
}

void DateRangePicker::setStartDate(Date date) {
    start_ = date;
    if (start_picker_ != nullptr) {
        start_picker_->setDate(date);
    }
    update();
}

void DateRangePicker::setEndDate(Date date) {
    end_ = date;
    if (end_picker_ != nullptr) {
        end_picker_->setDate(date);
    }
    update();
}

void DateRangePicker::applyDateChange() {
    update();
    rangeChanged.emit(start_, end_);
}

Size DateRangePicker::sizeHint() const {
    return {360.0f, 36.0f};
}

void DateRangePicker::resizeEvent(ResizeEvent& event) {
    const Rect area = rect();
    const float field_width = std::max(80.0f, (area.width - kPadding * 2.0f - kGap) * 0.5f);
    if (start_picker_ != nullptr) {
        start_picker_->setGeometry({area.x + kPadding, area.y + kPadding, field_width,
                                    area.height - kPadding * 2.0f});
    }
    if (end_picker_ != nullptr) {
        end_picker_->setGeometry(
            {area.x + kPadding + field_width + kGap, area.y + kPadding, field_width,
             area.height - kPadding * 2.0f});
    }
    Widget::resizeEvent(event);
}

void DateRangePicker::paintEvent(PaintEvent& event) {
    Painter& painter = event.painter();
    const Theme& current_theme = theme();
    painter.fillRoundedRect(rect(), current_theme.metrics.controlRadius,
                            current_theme.palette.surfaceAlt);
    painter.drawRoundedRect(rect(), current_theme.metrics.controlRadius,
                            current_theme.palette.border);
}

}  // namespace aurora

