// Aurora UI module partition: document model/view.
export module aurora:document;

import std;
import :core;
import :widget;
import :controls;

export {
namespace aurora {

// Editable text document with title, file path, modified flag and plain-text
// persistence. Views observe `changed` and write back through setContent().
class Document {
public:
    explicit Document(std::string title = "Untitled");

    [[nodiscard]] const std::string& title() const noexcept { return title_; }
    void setTitle(std::string title);

    [[nodiscard]] const std::filesystem::path& filePath() const noexcept { return file_path_; }
    void setFilePath(std::filesystem::path path);

    [[nodiscard]] const std::string& content() const noexcept { return content_; }
    void setContent(std::string content);

    [[nodiscard]] bool isModified() const noexcept { return modified_; }
    void setModified(bool modified);

    Status save();
    Status saveAs(std::filesystem::path path);
    Status loadFrom(std::filesystem::path path);

    Signal<void()> changed;

private:
    std::string title_;
    std::filesystem::path file_path_;
    std::string content_;
    bool modified_ = false;
};

// Document view: title bar, modified marker and a TextArea editor bound to a
// Document. Markdown/rich rendering is intentionally out of scope here.
class DocumentView final : public Widget {
public:
    explicit DocumentView(std::shared_ptr<Document> document = nullptr);
    ~DocumentView() override;

    void setDocument(std::shared_ptr<Document> document);
    [[nodiscard]] std::shared_ptr<Document> document() const noexcept { return document_; }
    [[nodiscard]] TextArea& editor() noexcept { return *editor_; }

    [[nodiscard]] Size sizeHint() const override;
    void paintEvent(PaintEvent& event) override;

protected:
    void resizeEvent(ResizeEvent& event) override;

private:
    void syncFromDocument();

    std::shared_ptr<Document> document_;
    TextArea* editor_ = nullptr;
    Label* title_ = nullptr;
    bool syncing_ = false;
};

// Multi-document host: tab strip + one DocumentView per tab.
class DocumentHost final : public Widget {
public:
    DocumentHost();
    ~DocumentHost() override;

    DocumentView& addDocument(std::shared_ptr<Document> document);
    void removeDocument(int index);
    void clearDocuments();
    [[nodiscard]] int count() const noexcept {
        return static_cast<int>(documents_.size());
    }
    [[nodiscard]] int currentIndex() const noexcept { return current_; }
    void setCurrentIndex(int index);
    [[nodiscard]] DocumentView* documentAt(int index) const;

    [[nodiscard]] Size sizeHint() const override;
    void paintEvent(PaintEvent& event) override;

    Signal<void(int)> currentChanged;

protected:
    void mousePressEvent(MouseEvent& event) override;
    void resizeEvent(ResizeEvent& event) override;

private:
    void updateVisibility();
    void arrangeDocuments();
    [[nodiscard]] Rect tabRect(int index) const;

    std::vector<DocumentView*> documents_;
    int current_ = -1;
};

}  // namespace aurora
}
