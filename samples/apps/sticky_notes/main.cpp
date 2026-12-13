#include <windows.h>
#include <shellapi.h>
#include <cstdio>
#include <shellapi.h>
#include <cstdlib>

import std;
import aurora;

// Aurora Notes: a small local-first sticky-note kanban built with Aurora UI.
//
// - three fixed kanban columns (Backlog / Doing / Done)
// - drag a card to another column, or use the editor arrows
// - select a card to edit title/content; add/delete/save
// - persisted to %APPDATA%/AuroraNotes/board.dat (line oriented, escaped)
//
// The board is a custom-painted widget so dynamic cards do not create/destroy
// child windows from inside click callbacks.

namespace {

namespace ui = aurora;

constexpr std::array<std::string_view, 3> kColumnNames{"Backlog", "Doing", "Done"};
constexpr std::array<ui::Color, 5> kAccents{
    ui::Color{0x4F, 0x8C, 0xFF}, ui::Color{0xF2, 0x9D, 0x38}, ui::Color{0x58, 0xC2, 0x8A},
    ui::Color{0xE0, 0x5D, 0x75}, ui::Color{0x9B, 0x7A, 0xE8}};

struct Note {
    int id = 0;
    int column = 0;
    std::string title;
    std::string body;
    int accent = 0;
};

std::string escapeField(std::string_view value) {
    std::string result;
    result.reserve(value.size());
    for (const char character : value) {
        switch (character) {
            case '\\':
                result += "\\\\";
                break;
            case '\t':
                result += "\\t";
                break;
            case '\n':
                result += "\\n";
                break;
            case '\r':
                result += "\\r";
                break;
            default:
                result += character;
                break;
        }
    }
    return result;
}

std::string unescapeField(std::string_view value) {
    std::string result;
    result.reserve(value.size());
    for (std::size_t index = 0; index < value.size(); ++index) {
        if (value[index] != '\\' || index + 1 >= value.size()) {
            result += value[index];
            continue;
        }
        const char next = value[++index];
        result += next == 't' ? '\t' : next == 'n' ? '\n' : next == 'r' ? '\r' : next;
    }
    return result;
}

std::filesystem::path dataFile() {
    std::filesystem::path directory;
    char* appdata = nullptr;
    std::size_t appdata_size = 0;
    if (::_dupenv_s(&appdata, &appdata_size, "APPDATA") == 0 && appdata != nullptr &&
        appdata[0] != '\0') {
        directory = std::filesystem::path(appdata) / "AuroraNotes";
    } else {
        directory = std::filesystem::current_path();
    }
    std::free(appdata);
    std::error_code error;
    std::filesystem::create_directories(directory, error);
    return directory / "board.dat";
}

class KanbanBoard final : public ui::Widget {
public:
    KanbanBoard() : Widget("KanbanBoard") { setFocusPolicy(ui::FocusPolicy::Click); }

    [[nodiscard]] ui::Size sizeHint() const override { return {760.0f, 560.0f}; }

    void setNotes(std::vector<Note>* notes) { notes_ = notes; }
    void setSelectedId(int id) {
        selected_id_ = id;
        update();
    }
    [[nodiscard]] int selectedId() const noexcept { return selected_id_; }

    std::function<void(int)> onSelect;
    std::function<void(int)> onMove;

    void paintEvent(ui::PaintEvent& event) override {
        ui::Painter& painter = event.painter();
        const ui::Theme& current_theme = theme();
        const ui::Rect area = rect();
        painter.fillRoundedRect(area, 18.0f, current_theme.palette.window);

        for (int column = 0; column < 3; ++column) {
            const ui::Rect column_rect = columnRect(column);
            painter.fillRoundedRect(column_rect, 14.0f, current_theme.palette.surfaceAlt);
            painter.drawRoundedRect(column_rect, 14.0f, current_theme.palette.border);
            painter.drawText({column_rect.x + 14.0f, column_rect.y + 12.0f,
                              column_rect.width - 28.0f, 22.0f},
                             std::string(kColumnNames[static_cast<std::size_t>(column)]),
                             current_theme.fonts.bodyStrong, current_theme.palette.text,
                             ui::TextAlignment{ui::TextHAlign::Left, ui::TextVAlign::Middle});

            const int count = countInColumn(column);
            painter.drawText({column_rect.x + 14.0f, column_rect.y + 34.0f,
                              column_rect.width - 28.0f, 18.0f},
                             std::to_string(count) + (count == 1 ? " note" : " notes"),
                             current_theme.fonts.smallText, current_theme.palette.textSecondary,
                             ui::TextAlignment{ui::TextHAlign::Left, ui::TextVAlign::Middle});

            const ui::Rect body = columnBody(column);
            painter.save();
            painter.clipRect(body);
            const auto cards = cardRects();
            bool any_in_column = false;
            for (const CardLayout& card : cards) {
                if (card.column != column || card.index < 0) {
                    continue;
                }
                any_in_column = true;
                const Note& note = (*notes_)[static_cast<std::size_t>(card.index)];
                const ui::Color accent = kAccents[static_cast<std::size_t>(
                    std::clamp(note.accent, 0, static_cast<int>(kAccents.size()) - 1))];
                painter.fillRoundedRect(card.rect, 10.0f, current_theme.palette.surface);
                painter.fillRoundedRect({card.rect.x, card.rect.y, 5.0f, card.rect.height}, 2.5f,
                                        accent);
                const bool selected = note.id == selected_id_;
                if (selected) {
                    painter.drawRoundedRect(card.rect, 10.0f, current_theme.palette.accent, 2.0f);
                } else {
                    painter.drawRoundedRect(card.rect, 10.0f, current_theme.palette.border);
                }
                painter.drawText({card.rect.x + 14.0f, card.rect.y + 10.0f,
                                  card.rect.width - 26.0f, 22.0f},
                                 note.title.empty() ? "Untitled" : note.title,
                                 current_theme.fonts.bodyStrong, current_theme.palette.text,
                                 ui::TextAlignment{ui::TextHAlign::Left, ui::TextVAlign::Middle},
                                 false, true);
                painter.drawText({card.rect.x + 14.0f, card.rect.y + 34.0f,
                                  card.rect.width - 26.0f, 52.0f},
                                 note.body.empty() ? "No content" : note.body,
                                 current_theme.fonts.body,
                                 note.body.empty() ? current_theme.palette.textDisabled
                                                   : current_theme.palette.textSecondary,
                                 ui::TextAlignment{ui::TextHAlign::Left, ui::TextVAlign::Top}, true,
                                 true);
                painter.drawText({card.rect.x + 14.0f, card.rect.bottom() - 24.0f,
                                  card.rect.width - 26.0f, 18.0f},
                                 std::string(kColumnNames[static_cast<std::size_t>(note.column)]),
                                 current_theme.fonts.smallText, current_theme.palette.textSecondary,
                                 ui::TextAlignment{ui::TextHAlign::Left, ui::TextVAlign::Middle});
            }
            if (!any_in_column) {
                painter.drawText(body.deflated(ui::Insets::all(18.0f)), "Drop a card here or\ncreate a new note",
                                 current_theme.fonts.body, current_theme.palette.textDisabled,
                                 ui::TextAlignment{ui::TextHAlign::Center, ui::TextVAlign::Middle},
                                 true, false);
            }
            painter.restore();
        }
    }

protected:
    void mousePressEvent(ui::MouseEvent& event) override {
        if (event.button() != ui::MouseButton::Left || notes_ == nullptr) {
            ui::Widget::mousePressEvent(event);
            return;
        }
        const auto cards = cardRects();
        for (const CardLayout& card : cards) {
            if (card.index >= 0 && card.rect.contains(event.position())) {
                dragged_index_ = card.index;
                dragged_column_ = card.column;
                selected_id_ = (*notes_)[static_cast<std::size_t>(card.index)].id;
                update();
                if (onSelect) {
                    onSelect(selected_id_);
                }
                event.accept();
                return;
            }
        }
        ui::Widget::mousePressEvent(event);
    }

    void mouseReleaseEvent(ui::MouseEvent& event) override {
        if (event.button() != ui::MouseButton::Left || notes_ == nullptr || dragged_index_ < 0) {
            ui::Widget::mouseReleaseEvent(event);
            return;
        }
        const int target = columnAt(event.position());
        if (target >= 0 && target != dragged_column_ &&
            dragged_index_ < static_cast<int>(notes_->size())) {
            Note& note = (*notes_)[static_cast<std::size_t>(dragged_index_)];
            note.column = target;
            selected_id_ = note.id;
            update();
            if (onMove) {
                onMove(note.id);
            }
            event.accept();
        }
        dragged_index_ = -1;
        dragged_column_ = -1;
    }

    void wheelEvent(ui::WheelEvent& event) override {
        const int column = columnAt(event.position());
        if (column < 0) {
            return;
        }
        const float content_height = contentHeight(column);
        const float viewport = columnBody(column).height;
        const float maximum = std::max(0.0f, content_height - viewport);
        scroll_[static_cast<std::size_t>(column)] =
            std::clamp(scroll_[static_cast<std::size_t>(column)] - event.deltaY() * 70.0f, 0.0f,
                       maximum);
        update();
        event.accept();
    }

private:
    struct CardLayout {
        ui::Rect rect;
        int index = -1;
        int column = 0;
    };

    [[nodiscard]] ui::Rect columnRect(int column) const {
        const ui::Rect area = rect();
        const float gap = 14.0f;
        const float width = (area.width - gap * 2.0f) / 3.0f;
        return {area.x + static_cast<float>(column) * (width + gap), area.y, width, area.height};
    }

    [[nodiscard]] ui::Rect columnBody(int column) const {
        const ui::Rect column_rect = columnRect(column);
        return {column_rect.x + 10.0f, column_rect.y + 58.0f, column_rect.width - 20.0f,
                std::max(0.0f, column_rect.height - 68.0f)};
    }

    [[nodiscard]] int columnAt(ui::Point position) const {
        for (int column = 0; column < 3; ++column) {
            if (columnRect(column).contains(position)) {
                return column;
            }
        }
        return -1;
    }

    [[nodiscard]] int countInColumn(int column) const {
        int count = 0;
        if (notes_ != nullptr) {
            for (const Note& note : *notes_) {
                count += note.column == column ? 1 : 0;
            }
        }
        return count;
    }

    [[nodiscard]] float contentHeight(int column) const {
        if (notes_ == nullptr) {
            return 0.0f;
        }
        int count = 0;
        for (const Note& note : *notes_) {
            count += note.column == column ? 1 : 0;
        }
        return count == 0 ? 0.0f : static_cast<float>(count) * kCardHeight +
                                          static_cast<float>(count - 1) * kCardGap + 8.0f;
    }

    [[nodiscard]] std::vector<CardLayout> cardRects() const {
        std::vector<CardLayout> result;
        if (notes_ == nullptr) {
            return result;
        }
        for (int column = 0; column < 3; ++column) {
            const ui::Rect body = columnBody(column);
            float y = body.y + 4.0f - scroll_[static_cast<std::size_t>(column)];
            for (std::size_t index = 0; index < notes_->size(); ++index) {
                const Note& note = (*notes_)[index];
                if (note.column != column) {
                    continue;
                }
                result.push_back(
                    {ui::Rect{body.x, y, body.width, kCardHeight}, static_cast<int>(index), column});
                y += kCardHeight + kCardGap;
            }
        }
        return result;
    }

    static constexpr float kCardHeight = 112.0f;
    static constexpr float kCardGap = 10.0f;

    std::vector<Note>* notes_ = nullptr;
    std::array<float, 3> scroll_{0.0f, 0.0f, 0.0f};
    int selected_id_ = -1;
    int dragged_index_ = -1;
    int dragged_column_ = -1;
};

class StickyNotesApp {
public:
    explicit StickyNotesApp(ui::Application& application, bool show_window = true)
        : application_(application), window_(makeOptions()) {
        load();
        if (notes_.empty()) {
            createWelcomeNotes();
        }
        buildUi();
        selected_id_ = notes_.front().id;
        refreshUi();
        if (show_window) {
            window_.show();
        }
    }

    [[nodiscard]] ui::Window& window() noexcept { return window_; }
    [[nodiscard]] int run() { return application_.run(); }

    // Headless functional smoke test used by `--self-test`:
    // add -> edit -> move -> delete, with persistence enabled.
    [[nodiscard]] bool selfTest() {
        const std::size_t before = notes_.size();
        addNote();
        if (notes_.size() != before + 1 || selected_id_ < 0) {
            return false;
        }
        title_box_->setText("Self test note");
        content_box_->setText("Self test body");
        saveSelected();
        const int index = indexOf(selected_id_);
        if (index < 0 || notes_[static_cast<std::size_t>(index)].title != "Self test note" ||
            notes_[static_cast<std::size_t>(index)].body != "Self test body") {
            return false;
        }
        const int before_column = notes_[static_cast<std::size_t>(index)].column;
        moveSelected(1);
        if (notes_[static_cast<std::size_t>(index)].column !=
            std::min(2, before_column + 1)) {
            return false;
        }
        deleteSelected();
        return notes_.size() == before;
    }

private:
    static ui::WindowOptions makeOptions() {
        return ui::WindowOptions{
            .title = "Aurora Notes — Kanban",
            .size = {1240.0f, 820.0f},
            .minimumSize = {900.0f, 600.0f},
            .resizable = true,
            .centered = true,
            .startMaximized = false,
            .darkTitleBar = false,
            .frame = ui::WindowFrame::Standard,
            .topMost = false,
            .toolWindow = false,
        };
    }

    void buildUi() {
        auto root = std::make_unique<ui::Panel>();
        root->setBackgroundRole(ui::ColorRole::Window);
        root->setPadding(ui::Insets::all(18.0f));
        root->setLayout<ui::BoxLayout>(ui::Orientation::Vertical, 14.0f);

        auto& header = root->emplaceChild<ui::Panel>();
        header.setBackgroundRole(ui::ColorRole::Surface);
        header.setCornerRadius(14.0f);
        header.setPadding(ui::Insets{18.0f, 12.0f, 18.0f, 12.0f});
        header.setLayout<ui::BoxLayout>(ui::Orientation::Horizontal, 12.0f);
        auto& title = header.emplaceChild<ui::Label>("Aurora Notes");
        title.setFont(window_.theme().fonts.title);
        title.setFixedSize({168.0f, 32.0f});
        auto& subtitle = header.emplaceChild<ui::Label>("Local kanban · drag cards to move");
        subtitle.setFont(window_.theme().fonts.smallText);
        subtitle.setColorRole(ui::ColorRole::TextSecondary);
        subtitle.setFixedSize({250.0f, 22.0f});
        auto& spacer = header.emplaceChild<ui::Spacer>();
        spacer.setLayoutStretch(1);
        count_label_ = &header.emplaceChild<ui::Label>("0 notes");
        count_label_->setFont(window_.theme().fonts.smallText);
        count_label_->setColorRole(ui::ColorRole::TextSecondary);
        count_label_->setFixedSize({70.0f, 22.0f});
        auto& add = header.emplaceChild<ui::Button>("+ New note");
        add.setVariant(ui::ButtonVariant::Primary);
        add.setFixedSize({122.0f, 36.0f});
        add.clicked.connect([this] { addNote(); });

        auto& body = root->emplaceChild<ui::Panel>();
        body.setBackgroundRole(std::nullopt);
        body.setLayout<ui::BoxLayout>(ui::Orientation::Horizontal, 16.0f);
        body.setLayoutStretch(1);
        board_ = &body.emplaceChild<KanbanBoard>();
        board_->setLayoutStretch(1);
        board_->setNotes(&notes_);
        board_->onSelect = [this](int id) {
            selected_id_ = id;
            syncEditor();
        };
        board_->onMove = [this](int id) {
            selected_id_ = id;
            save();
            refreshUi();
        };

        editor_ = &body.emplaceChild<ui::Panel>();
        editor_->setBackgroundRole(ui::ColorRole::Surface);
        editor_->setCornerRadius(14.0f);
        editor_->setPadding(ui::Insets::all(18.0f));
        editor_->setMinimumSize({300.0f, 260.0f});
        editor_->setMaximumSize({320.0f, 10000.0f});
        editor_->setLayoutStretch(0);
        editor_->setLayout<ui::BoxLayout>(ui::Orientation::Vertical, 10.0f);

        auto& heading = editor_->emplaceChild<ui::Label>("NOTE DETAILS");
        heading.setFont(window_.theme().fonts.smallText);
        heading.setColorRole(ui::ColorRole::TextSecondary);
        title_box_ = &editor_->emplaceChild<ui::TextBox>();
        title_box_->setPlaceholder("Title");
        title_box_->setFixedSize({282.0f, 36.0f});
        content_box_ = &editor_->emplaceChild<ui::TextArea>();
        content_box_->setPlaceholder("Write something…");
        content_box_->setFixedSize({282.0f, 110.0f});

        auto& action_row = editor_->emplaceChild<ui::Panel>();
        action_row.setBackgroundRole(std::nullopt);
        action_row.setLayout<ui::BoxLayout>(ui::Orientation::Horizontal, 8.0f);
        save_button_ = &action_row.emplaceChild<ui::Button>("Save");
        save_button_->setVariant(ui::ButtonVariant::Primary);
        save_button_->setFixedSize({86.0f, 34.0f});
        save_button_->clicked.connect([this] { saveSelected(); });
        delete_button_ = &action_row.emplaceChild<ui::Button>("Delete");
        delete_button_->setVariant(ui::ButtonVariant::Danger);
        delete_button_->setFixedSize({86.0f, 34.0f});
        delete_button_->clicked.connect([this] { deleteSelected(); });

        auto& move_row = editor_->emplaceChild<ui::Panel>();
        move_row.setBackgroundRole(std::nullopt);
        move_row.setLayout<ui::BoxLayout>(ui::Orientation::Horizontal, 8.0f);
        auto& move_label = move_row.emplaceChild<ui::Label>("Move");
        move_label.setColorRole(ui::ColorRole::TextSecondary);
        move_label.setFixedSize({60.0f, 32.0f});
        auto& left = move_row.emplaceChild<ui::Button>("←");
        left.setFixedSize({42.0f, 32.0f});
        left.clicked.connect([this] { moveSelected(-1); });
        auto& right = move_row.emplaceChild<ui::Button>("→");
        right.setFixedSize({42.0f, 32.0f});
        right.clicked.connect([this] { moveSelected(1); });
        column_label_ = &move_row.emplaceChild<ui::Label>("Backlog");
        column_label_->setColorRole(ui::ColorRole::TextSecondary);
        column_label_->setLayoutStretch(1);
        column_label_->setTextAlignment(
            ui::TextAlignment{ui::TextHAlign::Right, ui::TextVAlign::Middle});

        auto& hint = editor_->emplaceChild<ui::Label>(
            "Drag a card between columns. Select a card to edit its title and content.");
        hint.setWrap(true);
        hint.setFont(window_.theme().fonts.smallText);
        hint.setColorRole(ui::ColorRole::TextSecondary);
        auto& hint_spacer = editor_->emplaceChild<ui::Spacer>();
        hint_spacer.setLayoutStretch(1);
        status_label_ = &editor_->emplaceChild<ui::Label>("Ready");
        status_label_->setFont(window_.theme().fonts.smallText);
        status_label_->setColorRole(ui::ColorRole::TextSecondary);

        window_.setContent(std::move(root));
    }

    void createWelcomeNotes() {
        notes_ = {
            Note{1, 0, "Welcome to Aurora Notes", "A local-first kanban board built with Aurora UI.", 0},
            Note{2, 0, "Drag cards", "Grab a card and release it over another column.", 1},
            Note{3, 1, "Edit a note", "Select a card, then edit title/content on the right.", 2},
            Note{4, 2, "Ship something", "Mark a card as done when it is finished.", 3},
        };
        next_id_ = 5;
    }

    void load() {
        std::ifstream file(dataFile());
        if (!file) {
            return;
        }
        std::string line;
        if (!std::getline(file, line) || line.rfind("AuroraNotes\t", 0) != 0) {
            return;
        }
        notes_.clear();
        while (std::getline(file, line)) {
            if (line.empty()) {
                continue;
            }
            std::array<std::string, 5> fields;
            std::size_t field = 0;
            std::size_t start = 0;
            while (field < fields.size()) {
                const std::size_t separator = line.find('\t', start);
                if (field == fields.size() - 1) {
                    fields[field++] = line.substr(start);
                    break;
                }
                if (separator == std::string::npos) {
                    break;
                }
                fields[field++] = line.substr(start, separator - start);
                start = separator + 1;
            }
            if (field != fields.size()) {
                continue;
            }
            try {
                Note note;
                note.id = std::stoi(fields[0]);
                note.column = std::clamp(std::stoi(fields[1]), 0, 2);
                note.accent = std::clamp(std::stoi(fields[2]), 0, 4);
                note.title = unescapeField(fields[3]);
                note.body = unescapeField(fields[4]);
                notes_.push_back(std::move(note));
                next_id_ = std::max(next_id_, note.id + 1);
            } catch (...) {
                // Ignore malformed lines; the next save rewrites the file.
            }
        }
    }

    void save() {
        std::ofstream file(dataFile(), std::ios::trunc);
        if (!file) {
            if (status_label_ != nullptr) {
                status_label_->setText("Could not save board");
            }
            return;
        }
        file << "AuroraNotes\t1\n";
        for (const Note& note : notes_) {
            file << note.id << '\t' << note.column << '\t' << note.accent << '\t'
                 << escapeField(note.title) << '\t' << escapeField(note.body) << '\n';
        }
        if (status_label_ != nullptr) {
            status_label_->setText("Saved locally");
        }
    }

    [[nodiscard]] int indexOf(int id) const {
        for (std::size_t index = 0; index < notes_.size(); ++index) {
            if (notes_[index].id == id) {
                return static_cast<int>(index);
            }
        }
        return -1;
    }

    void syncEditor() {
        const int index = indexOf(selected_id_);
        const bool has = index >= 0;
        editor_->setEnabled(has);
        if (!has) {
            title_box_->setText({});
            content_box_->setText({});
            column_label_->setText("No note selected");
            return;
        }
        const Note& note = notes_[static_cast<std::size_t>(index)];
        title_box_->setText(note.title);
        title_box_->setCaretPosition(0);
        content_box_->setText(note.body);
        content_box_->setCursorPosition(0, 0);
        column_label_->setText(std::string(kColumnNames[static_cast<std::size_t>(note.column)]));
    }

    void refreshUi() {
        board_->setSelectedId(selected_id_);
        board_->update();
        count_label_->setText(std::to_string(notes_.size()) +
                              (notes_.size() == 1 ? " note" : " notes"));
        if (const int index = indexOf(selected_id_); index < 0) {
            selected_id_ = notes_.empty() ? -1 : notes_.front().id;
        }
        syncEditor();
    }

    void addNote() {
        const int accent = static_cast<int>(notes_.size() % kAccents.size());
        notes_.push_back(Note{next_id_++, 0, "New note", "", accent});
        selected_id_ = notes_.back().id;
        save();
        refreshUi();
        title_box_->setFocus();
    }

    void saveSelected() {
        const int index = indexOf(selected_id_);
        if (index < 0) {
            return;
        }
        Note& note = notes_[static_cast<std::size_t>(index)];
        note.title = title_box_->text().empty() ? "Untitled" : title_box_->text();
        note.body = content_box_->text();
        save();
        refreshUi();
    }

    void deleteSelected() {
        const int index = indexOf(selected_id_);
        if (index < 0) {
            return;
        }
        notes_.erase(notes_.begin() + index);
        selected_id_ = notes_.empty() ? -1 : notes_.front().id;
        save();
        refreshUi();
    }

    void moveSelected(int direction) {
        const int index = indexOf(selected_id_);
        if (index < 0) {
            return;
        }
        Note& note = notes_[static_cast<std::size_t>(index)];
        note.column = std::clamp(note.column + direction, 0, 2);
        save();
        refreshUi();
    }

    ui::Application& application_;
    ui::Window window_;
    std::vector<Note> notes_;
    int next_id_ = 1;
    int selected_id_ = -1;
    KanbanBoard* board_ = nullptr;
    ui::Panel* editor_ = nullptr;
    ui::TextBox* title_box_ = nullptr;
    ui::TextArea* content_box_ = nullptr;
    ui::Button* save_button_ = nullptr;
    ui::Button* delete_button_ = nullptr;
    ui::Label* count_label_ = nullptr;
    ui::Label* column_label_ = nullptr;
    ui::Label* status_label_ = nullptr;
};

}  // namespace

int WINAPI wWinMain(HINSTANCE /*instance*/, HINSTANCE /*previous*/, PWSTR /*command_line*/,
                    int /*show*/) {
    int argument_count = 0;
    LPWSTR* arguments = ::CommandLineToArgvW(::GetCommandLineW(), &argument_count);
    std::filesystem::path screenshot_path;
    bool self_test = false;
    if (arguments != nullptr) {
        for (int index = 1; index < argument_count; ++index) {
            if (std::wstring_view(arguments[index]) == L"--screenshot" && index + 1 < argument_count) {
                screenshot_path = arguments[index + 1];
            } else if (std::wstring_view(arguments[index]) == L"--self-test") {
                self_test = true;
            }
        }
        ::LocalFree(arguments);
    }

    std::filesystem::path temporary_appdata;
    if (self_test) {
        temporary_appdata = std::filesystem::temp_directory_path() / "aurora-notes-self-test";
        std::error_code error;
        std::filesystem::create_directories(temporary_appdata, error);
        ::_putenv_s("APPDATA", temporary_appdata.string().c_str());
    }

    try {
        ui::Application application("Aurora Notes");
        StickyNotesApp notes(application, screenshot_path.empty() && !self_test);
        if (self_test) {
            const bool passed = notes.selfTest();
            std::error_code error;
            std::filesystem::remove_all(temporary_appdata, error);
            return passed ? 0 : 1;
        }
        if (!screenshot_path.empty()) {
            std::error_code error;
            if (screenshot_path.has_extension()) {
                std::filesystem::create_directories(screenshot_path.parent_path(), error);
            } else {
                std::filesystem::create_directories(screenshot_path, error);
                screenshot_path /= "sticky-notes.png";
            }
            const ui::Status status = notes.window().saveScreenshot(screenshot_path, 1.0f);
            if (!status) {
                std::fprintf(stderr, "screenshot failed: %s\n",
                             status.error().toString().c_str());
                return 1;
            }
            return 0;
        }
        return notes.run();
    } catch (const std::exception& error) {
        if (self_test || !screenshot_path.empty()) {
            std::fprintf(stderr, "Aurora Notes: %s\n", error.what());
        } else {
            MessageBoxA(nullptr, error.what(), "Aurora Notes — error", MB_OK | MB_ICONERROR);
        }
        return 1;
    }
}










