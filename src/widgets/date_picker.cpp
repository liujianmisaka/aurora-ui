// Aurora UI: date picker with a month-grid popup.
module aurora.ui;

import std;
import :internal;

namespace aurora {

namespace {

using namespace std::chrono;

Date todayDate() {
    const year_month_day today{floor<days>(system_clock::now())};
    return Date{static_cast<int>(today.year()), static_cast<int>(static_cast<unsigned>(today.month())),
                static_cast<int>(static_cast<unsigned>(today.day()))};
}

int daysInMonth(int year, int month) {
    const year_month_day_last last{std::chrono::year{year}, month_day_last{std::chrono::month{
                                                                     static_cast<unsigned>(month)}}};
    return static_cast<int>(static_cast<unsigned>(last.day()));
}

Date clampDate(Date date) {
    date.year = std::clamp(date.year, 1900, 2200);
    date.month = std::clamp(date.month, 1, 12);
    date.day = std::clamp(date.day, 1, daysInMonth(date.year, date.month));
    return date;
}

Date addMonths(Date date, int delta) {
    int total = date.year * 12 + (date.month - 1) + delta;
    date.year = total / 12;
    date.month = total % 12 + 1;
    if (date.month < 1) {
        date.month += 12;
        --date.year;
    }
    date.day = std::min(date.day, daysInMonth(date.year, date.month));
    return clampDate(date);
}

Date addDays(Date date, int delta) {
    const year_month_day current{std::chrono::year{date.year},
                                 std::chrono::month{static_cast<unsigned>(date.month)},
                                 std::chrono::day{static_cast<unsigned>(date.day)}};
    const sys_days shifted = sys_days{current} + days{delta};
    const year_month_day result{shifted};
    return Date{static_cast<int>(result.year()), static_cast<int>(static_cast<unsigned>(result.month())),
                static_cast<int>(static_cast<unsigned>(result.day()))};
}

std::string isoText(const Date& date) {
    return std::format("{:04d}-{:02d}-{:02d}", date.year, date.month, date.day);
}

}  // namespace

class DatePicker::CalendarPopup final : public Widget {
public:
    explicit CalendarPopup(DatePicker& owner) : Widget("DatePickerPopup"), owner_(owner) {
        setFocusPolicy(FocusPolicy::StrongFocus);
    }

    void setDate(Date date) {
        date_ = date;
        update();
    }

    [[nodiscard]] Size sizeHint() const override { return {280.0f, 240.0f}; }

    void paintEvent(PaintEvent& event) override {
        Painter& painter = event.painter();
        const Theme& current_theme = theme();
        const Rect area = rect();
        painter.fillRect(area, current_theme.palette.surface);
        painter.drawRect(area, current_theme.palette.border);

        const float header_height = 34.0f;
        painter.fillRect({area.x, area.y, area.width, header_height},
                         current_theme.palette.surfaceAlt);
        const std::string title = std::format("{:04d}-{:02d}", date_.year, date_.month);
        painter.drawText({area.x + 30.0f, area.y, area.width - 60.0f, header_height}, title,
                         current_theme.fonts.bodyStrong, current_theme.palette.text,
                         TextAlignment{TextHAlign::Center, TextVAlign::Middle}, false, false);
        painter.drawText({area.x + 4.0f, area.y, 24.0f, header_height}, "<",
                         current_theme.fonts.bodyStrong, current_theme.palette.text,
                         TextAlignment{TextHAlign::Center, TextVAlign::Middle}, false, false);
        painter.drawText({area.right() - 28.0f, area.y, 24.0f, header_height}, ">",
                         current_theme.fonts.bodyStrong, current_theme.palette.text,
                         TextAlignment{TextHAlign::Center, TextVAlign::Middle}, false, false);

        const float weekday_top = area.y + header_height;
        const float weekday_height = 22.0f;
        static constexpr std::array<std::string_view, 7> weekdays{"Su", "Mo", "Tu", "We",
                                                                  "Th", "Fr", "Sa"};
        const float cell_width = area.width / 7.0f;
        for (int index = 0; index < 7; ++index) {
            painter.drawText({area.x + index * cell_width, weekday_top, cell_width, weekday_height},
                             weekdays[static_cast<std::size_t>(index)],
                             current_theme.fonts.smallText, current_theme.palette.textSecondary,
                             TextAlignment{TextHAlign::Center, TextVAlign::Middle}, false, false);
        }

        const year_month_day first{std::chrono::year{date_.year},
                                   std::chrono::month{static_cast<unsigned>(date_.month)}, std::chrono::day{1}};
        const int start_weekday = static_cast<int>(weekday{sys_days{first}}.c_encoding());
        const int day_count = daysInMonth(date_.year, date_.month);
        const float grid_top = weekday_top + weekday_height;
        const float cell_height = (area.height - (grid_top - area.y)) / 6.0f;
        for (int index = 0; index < 42; ++index) {
            const int day = index - start_weekday + 1;
            if (day < 1 || day > day_count) {
                continue;
            }
            const int column = index % 7;
            const int row = index / 7;
            const Rect cell{area.x + column * cell_width, grid_top + row * cell_height, cell_width,
                            cell_height};
            if (day == date_.day) {
                painter.fillRoundedRect(cell.deflated(Insets::all(2.0f)), 4.0f,
                                        current_theme.palette.accent);
            }
            painter.drawText(cell, std::to_string(day), current_theme.fonts.body,
                             day == date_.day ? current_theme.palette.onAccent
                                              : current_theme.palette.text,
                             TextAlignment{TextHAlign::Center, TextVAlign::Middle}, false, false);
        }
    }

    void mousePressEvent(MouseEvent& event) override {
        const Rect area = rect();
        const float header_height = 34.0f;
        if (event.position().y < area.y + header_height) {
            owner_.changeMonth(event.position().x < area.center().x ? -1 : 1);
            date_ = owner_.date();
            update();
            event.accept();
            return;
        }
        const float weekday_top = area.y + header_height + 22.0f;
        if (event.position().y < weekday_top) {
            return;
        }
        const float cell_width = area.width / 7.0f;
        const float cell_height = (area.height - (weekday_top - area.y)) / 6.0f;
        const int column = std::clamp(static_cast<int>((event.position().x - area.x) / cell_width), 0, 6);
        const int row = std::clamp(static_cast<int>((event.position().y - weekday_top) / cell_height), 0, 5);
        const year_month_day first{std::chrono::year{date_.year},
                                   std::chrono::month{static_cast<unsigned>(date_.month)}, std::chrono::day{1}};
        const int start_weekday = static_cast<int>(weekday{sys_days{first}}.c_encoding());
        const int day = row * 7 + column - start_weekday + 1;
        if (day >= 1 && day <= daysInMonth(date_.year, date_.month)) {
            owner_.setDate(Date{date_.year, date_.month, day});
            owner_.closePopup();
            event.accept();
        }
    }

private:
    DatePicker& owner_;
    Date date_;
};

DatePicker::DatePicker(Date date) : Widget("DatePicker"), date_(clampDate(date)) {
    if (date_.year <= 0) {
        date_ = todayDate();
    }
    setFocusPolicy(FocusPolicy::StrongFocus);
}

DatePicker::~DatePicker() {
    closePopup();
    popup_.reset();
}

void DatePicker::setDate(Date date) {
    const Date clamped = clampDate(date);
    if (clamped == date_) {
        return;
    }
    date_ = clamped;
    if (calendar_ != nullptr) {
        calendar_->setDate(date_);
    }
    update();
    dateChanged.emit(date_);
}

bool DatePicker::isPopupOpen() const noexcept {
    return popup_ != nullptr && popup_->isVisible();
}

void DatePicker::openPopup() {
    if (popup_ == nullptr) {
        WindowOptions options;
        options.title = "Select date";
        options.size = {280.0f, 240.0f};
        options.minimumSize = {240.0f, 200.0f};
        options.resizable = false;
        options.centered = false;
        options.frame = WindowFrame::Borderless;
        options.toolWindow = true;
        options.darkTitleBar = false;
        popup_ = std::make_unique<Window>(options);
        auto content = std::make_unique<CalendarPopup>(*this);
        calendar_ = content.get();
        popup_->setContent(std::move(content));
        popup_->deactivated.connect([this] { closePopup(); });
    }
    calendar_->setDate(date_);
    const Point origin = window() != nullptr
                             ? window()->contentToScreen({0.0f, rect().height + 2.0f})
                             : Point{0.0f, rect().height + 2.0f};
    popup_->setPosition(origin);
    popup_->show();
}

void DatePicker::closePopup() {
    if (popup_ != nullptr) {
        popup_->hide();
    }
}

void DatePicker::changeMonth(int delta) {
    setDate(addMonths(date_, delta));
}

void DatePicker::changeDay(int delta) {
    setDate(addDays(date_, delta));
}

Size DatePicker::sizeHint() const {
    return {160.0f, 34.0f};
}

void DatePicker::paintEvent(PaintEvent& event) {
    Painter& painter = event.painter();
    const Theme& current_theme = theme();
    const Rect area = rect();
    painter.fillRoundedRect(area, current_theme.metrics.controlRadius,
                            current_theme.palette.surfaceAlt);
    painter.drawRoundedRect(area, current_theme.metrics.controlRadius,
                            hasFocus() ? current_theme.palette.accent
                                       : current_theme.palette.border);
    painter.drawText(area.deflated(Insets{10.0f, 0.0f, 26.0f, 0.0f}), isoText(date_),
                     font(), current_theme.palette.text,
                     TextAlignment{TextHAlign::Left, TextVAlign::Middle}, false, false);
    const Point center{area.right() - 13.0f, area.center().y};
    painter.drawLine({center.x - 4.0f, center.y - 2.0f}, {center.x, center.y + 2.0f},
                     current_theme.palette.textSecondary, 1.5f);
    painter.drawLine({center.x, center.y + 2.0f}, {center.x + 4.0f, center.y - 2.0f},
                     current_theme.palette.textSecondary, 1.5f);
}

void DatePicker::mousePressEvent(MouseEvent& event) {
    if (event.button() == MouseButton::Left) {
        setFocus();
        if (isPopupOpen()) {
            closePopup();
        } else {
            openPopup();
        }
        event.accept();
    }
}

void DatePicker::keyPressEvent(KeyEvent& event) {
    switch (event.key()) {
        case Key::Up:
            changeDay(1);
            break;
        case Key::Down:
            changeDay(-1);
            break;
        case Key::Left:
            changeDay(-1);
            break;
        case Key::Right:
            changeDay(1);
            break;
        case Key::Enter:
        case Key::Space:
            openPopup();
            break;
        case Key::Escape:
            closePopup();
            break;
        default:
            Widget::keyPressEvent(event);
            return;
    }
    event.accept();
}

}  // namespace aurora


