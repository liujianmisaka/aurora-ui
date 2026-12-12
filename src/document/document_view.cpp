// Aurora UI: Document model and DocumentView.
module;

#include <windows.h>

module aurora.ui;

import std;
import :internal;

#include "atomic_save.inc"

namespace aurora {

namespace {

constexpr float kPadding = 8.0f;
constexpr float kTitleHeight = 26.0f;

}  // namespace

Document::Document(std::string title) : title_(std::move(title)) {}

void Document::setTitle(std::string title) {
    title_ = std::move(title);
    changed.emit();
}

void Document::setFilePath(std::filesystem::path path) {
    file_path_ = std::move(path);
    changed.emit();
}

void Document::setContent(std::string content) {
    if (content == content_) {
        return;
    }
    content_ = std::move(content);
    modified_ = true;
    changed.emit();
}

void Document::setModified(bool modified) {
    if (modified_ == modified) {
        return;
    }
    modified_ = modified;
    changed.emit();
}

Status Document::save() {
    if (file_path_.empty()) {
        return std::unexpected(Error::make(ErrorCode::InvalidArgument, "document has no path"));
    }
    return saveAs(file_path_);
}

Status Document::saveAs(std::filesystem::path path) {
    if (auto result = saveAtomically(path, content_); !result) {
        return result;
    }
    file_path_ = std::move(path);
    modified_ = false;
    changed.emit();
    return {};
}

Status Document::loadFrom(std::filesystem::path path) {
    std::ifstream stream(path, std::ios::binary);
    if (!stream) {
        return std::unexpected(Error::make(ErrorCode::Io, "cannot open document for reading"));
    }
    std::string content((std::istreambuf_iterator<char>(stream)),
                        std::istreambuf_iterator<char>());
    if (!stream.good() && !stream.eof()) {
        return std::unexpected(Error::make(ErrorCode::Io, "cannot read document"));
    }
    content_ = std::move(content);
    file_path_ = std::move(path);
    modified_ = false;
    changed.emit();
    return {};
}

DocumentView::DocumentView(std::shared_ptr<Document> document) : Widget("DocumentView") {
    title_ = &emplaceChild<Label>("Untitled");
    title_->setFont(theme().fonts.bodyStrong);
    editor_ = &emplaceChild<TextArea>();
    editor_->textChanged.connect([this] {
        if (syncing_ || document_ == nullptr) {
            return;
        }
        syncing_ = true;
        document_->setContent(editor_->text());
        syncing_ = false;
    });
    if (document != nullptr) {
        setDocument(std::move(document));
    }
}

DocumentView::~DocumentView() = default;

void DocumentView::setDocument(std::shared_ptr<Document> document) {
    document_changed_.disconnect();
    const bool switched = document_ != document;
    document_ = std::move(document);
    if (document_) {
        document_changed_ = document_->changed.connect([this] { syncFromDocument(); });
    }
    // Switching documents must reset undo history even for identical contents.
    if (switched) {
        syncing_ = true;
        editor_->setText(document_ ? document_->content() : std::string{});
        syncing_ = false;
    }
    syncFromDocument();
}

void DocumentView::syncFromDocument() {
    title_->setText(document_ ? document_->title() + (document_->isModified() ? " *" : "")
                             : "Untitled");
    if (!syncing_ && document_ && editor_->text() != document_->content()) {
        syncing_ = true;
        editor_->setText(document_->content());
        syncing_ = false;
    }
}

Size DocumentView::sizeHint() const {
    return {560.0f, 420.0f};
}

void DocumentView::resizeEvent(ResizeEvent& event) {
    const Rect area = rect();
    if (title_ != nullptr) {
        title_->setGeometry({area.x + kPadding, area.y + kPadding, area.width - kPadding * 2.0f,
                             kTitleHeight});
    }
    if (editor_ != nullptr) {
        editor_->setGeometry({area.x + kPadding, area.y + kPadding * 2.0f + kTitleHeight,
                              area.width - kPadding * 2.0f,
                              area.height - kPadding * 3.0f - kTitleHeight});
    }
    Widget::resizeEvent(event);
}

void DocumentView::paintEvent(PaintEvent& event) {
    event.painter().fillRoundedRect(rect(), theme().metrics.controlRadius,
                                    theme().palette.surface);
    event.painter().drawRoundedRect(rect(), theme().metrics.controlRadius,
                                    theme().palette.border);
}

DocumentHost::DocumentHost() : Widget("DocumentHost") {
    setFocusPolicy(FocusPolicy::Click);
}

DocumentHost::~DocumentHost() = default;

DocumentView& DocumentHost::addDocument(std::shared_ptr<Document> document) {
    auto& view = emplaceChild<DocumentView>(std::move(document));
    documents_.push_back(&view);
    if (current_ < 0) {
        current_ = 0;
    }
    arrangeDocuments();
    updateVisibility();
    return view;
}

void DocumentHost::removeDocument(int index) {
    if (index < 0 || index >= static_cast<int>(documents_.size())) {
        return;
    }
    DocumentView* removed = documents_[static_cast<std::size_t>(index)];
    const int old_current = current_;
    documents_.erase(documents_.begin() + index);
    current_ = index < current_ ? current_ - 1
                               : std::min(current_, static_cast<int>(documents_.size()) - 1);
    removeChild(*removed);
    updateVisibility();
    if (index <= old_current) {
        currentChanged.emit(current_);
    }
}

void DocumentHost::clearDocuments() {
    if (documents_.empty()) {
        return;
    }
    current_ = -1;
    for (DocumentView* view : std::exchange(documents_, {})) {
        removeChild(*view);
    }
    update();
    currentChanged.emit(-1);
}

DocumentView* DocumentHost::documentAt(int index) const {
    return index >= 0 && index < static_cast<int>(documents_.size()) ? documents_[index]
                                                                     : nullptr;
}

void DocumentHost::setCurrentIndex(int index) {
    if (documents_.empty()) {
        current_ = -1;
        return;
    }
    current_ = std::clamp(index, 0, static_cast<int>(documents_.size()) - 1);
    updateVisibility();
    currentChanged.emit(current_);
}

Size DocumentHost::sizeHint() const {
    return {640.0f, 460.0f};
}

Rect DocumentHost::tabRect(int index) const {
    const Rect area = rect();
    constexpr float kTabHeight = 30.0f;
    constexpr float kTabWidth = 140.0f;
    return {area.x + static_cast<float>(index) * kTabWidth, area.y, kTabWidth, kTabHeight};
}

void DocumentHost::updateVisibility() {
    for (int index = 0; index < static_cast<int>(documents_.size()); ++index) {
        if (documents_[static_cast<std::size_t>(index)] != nullptr) {
            documents_[static_cast<std::size_t>(index)]->setVisible(index == current_);
        }
    }
    update();
}

void DocumentHost::paintEvent(PaintEvent& event) {
    Painter& painter = event.painter();
    const Theme& current_theme = theme();
    const Rect area = rect();
    painter.fillRect(area, current_theme.palette.surface);
    for (int index = 0; index < static_cast<int>(documents_.size()); ++index) {
        const Rect tab = tabRect(index);
        const bool active = index == current_;
        painter.fillRect(tab, active ? current_theme.palette.surfaceAlt
                                      : current_theme.palette.surface);
        painter.drawText(tab.deflated(Insets::all(6.0f)), "Document " + std::to_string(index + 1),
                         current_theme.fonts.body, current_theme.palette.text,
                         TextAlignment{TextHAlign::Left, TextVAlign::Middle}, false, true);
        painter.drawLine({tab.right() - 1.0f, tab.y}, {tab.right() - 1.0f, tab.bottom()},
                         current_theme.palette.border);
    }
    painter.drawLine({area.x, area.y + 30.0f}, {area.right(), area.y + 30.0f},
                     current_theme.palette.border);
}

void DocumentHost::mousePressEvent(MouseEvent& event) {
    if (event.button() == MouseButton::Left) {
        for (int index = 0; index < static_cast<int>(documents_.size()); ++index) {
            if (tabRect(index).contains(event.position())) {
                setCurrentIndex(index);
                event.accept();
                return;
            }
        }
    }
    Widget::mousePressEvent(event);
}

void DocumentHost::resizeEvent(ResizeEvent& event) {
    arrangeDocuments();
    Widget::resizeEvent(event);
}

void DocumentHost::arrangeDocuments() {
    const Rect area = rect();
    constexpr float kTabHeight = 30.0f;
    for (DocumentView* view : documents_) {
        if (view != nullptr) {
            view->setGeometry({area.x, area.y + kTabHeight, area.width,
                               std::max(0.0f, area.height - kTabHeight)});
        }
    }
}

}  // namespace aurora
