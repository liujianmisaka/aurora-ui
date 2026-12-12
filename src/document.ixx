// Aurora UI module partition: document model/view.
export module aurora.ui:document;

import std;
import aurora.core;
import :widget;
import :basic_controls;
import :text_controls;
import :containers;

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
    ScopedConnection document_changed_;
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

// Type-erased model and view factory. A session can have several open views.
class DocumentSession final {
public:
    using Factory = std::function<std::unique_ptr<Widget>()>;
    using Dirty = std::function<bool()>;
    using Save = std::function<Status()>;
    DocumentSession(std::string title, Factory factory, Dirty modified, Save save);
    DocumentSession(const DocumentSession&) = delete;
    DocumentSession& operator=(const DocumentSession&) = delete;
    static std::shared_ptr<DocumentSession> text(std::shared_ptr<Document> document);
    [[nodiscard]] std::string title() const;
    [[nodiscard]] bool isModified() const;
    [[nodiscard]] std::shared_ptr<CommandTarget> commands() const { return commands_; }
    [[nodiscard]] const std::string& lastError() const noexcept { return error_; }
    Status save();
    void invalidate();
    Signal<void()> changed;
private:
    friend class DocumentWorkspace;
    std::string title_;
    Factory factory_;
    Dirty dirty_;
    Save save_;
    std::string error_;
    bool saving_ = false;
    std::shared_ptr<Document> text_;
    std::shared_ptr<CommandTarget> commands_ = std::make_shared<CommandTarget>();
    ScopedConnection text_change_;
};

enum class ClosePolicy { RefuseDirty, Save, Discard };

class DocumentWorkspace final : public Widget {
public:
    explicit DocumentWorkspace(std::shared_ptr<CommandRouter> router = {});
    ~DocumentWorkspace() override;
    int open(std::shared_ptr<DocumentSession> session, std::shared_ptr<CommandTarget> view = {});
    bool close(int index, ClosePolicy policy = ClosePolicy::RefuseDirty);
    [[nodiscard]] int count() const;
    void setCurrentIndex(int index);
    [[nodiscard]] int currentIndex() const;
    [[nodiscard]] std::shared_ptr<DocumentSession> currentSession() const;
    [[nodiscard]] Widget* currentView() const;
    [[nodiscard]] std::shared_ptr<CommandRouter> commandRouter() const { return router_; }
    Status saveAll();
    Signal<void(int)> currentChanged;
private:
    struct Page {
        std::shared_ptr<DocumentSession> session;
        std::shared_ptr<CommandTarget> view;
        ScopedConnection change;
    };
    void activate();
    void refreshTitles();
    TabView* tabs_ = nullptr;
    std::vector<Page> pages_;
    std::shared_ptr<CommandRouter> router_;
    ScopedConnection switched_;
    bool updating_ = false;
};

// Application-level document manager: new/open/save/close, dirty aggregation,
// recent files and document templates.
class DocumentTemplate {
public:
    using Factory = std::function<std::shared_ptr<Document>()>;

    DocumentTemplate(std::string name, Factory factory)
        : name_(std::move(name)), factory_(std::move(factory)) {}
    [[nodiscard]] const std::string& name() const noexcept { return name_; }
    [[nodiscard]] std::shared_ptr<Document> create() const {
        return factory_ ? factory_() : std::make_shared<Document>();
    }

private:
    std::string name_;
    Factory factory_;
};

class DocumentManager {
public:
    DocumentManager() = default;

    void registerTemplate(std::shared_ptr<DocumentTemplate> document_template);
    [[nodiscard]] std::vector<std::shared_ptr<DocumentTemplate>> templates() const;
    Document& createFromTemplate(std::string_view template_name);
    Document& create(std::string title = "Untitled");
    Status open(const std::filesystem::path& path);
    [[nodiscard]] int count() const noexcept { return static_cast<int>(documents_.size()); }
    [[nodiscard]] Document* documentAt(int index) const;
    [[nodiscard]] std::vector<std::shared_ptr<Document>> documents() const { return documents_; }
    [[nodiscard]] bool hasUnsavedChanges() const;
    Status saveAll();
    void closeAll();
    void setCurrentIndex(int index);
    [[nodiscard]] int currentIndex() const noexcept { return current_; }

    void addRecentFile(std::string path);
    [[nodiscard]] const std::vector<std::string>& recentFiles() const noexcept {
        return recent_files_;
    }

    Signal<void()> documentsChanged;
    Signal<void(int)> currentChanged;

private:
    std::vector<std::shared_ptr<Document>> documents_;
    std::vector<std::shared_ptr<DocumentTemplate>> templates_;
    std::vector<std::string> recent_files_;
    int current_ = -1;
};

struct PrintPage {
    int index = 0;
    std::string header;
    std::string footer;
    std::vector<std::string> lines;
};

// Text pagination for print preview: page size, margins, line height,
// repeating header/footer and page numbering.
class PrintLayout {
public:
    void setPageSize(Size size);
    [[nodiscard]] Size pageSize() const noexcept { return page_size_; }
    void setMargins(Insets margins);
    [[nodiscard]] Insets margins() const noexcept { return margins_; }
    void setLineHeight(float line_height);
    [[nodiscard]] float lineHeight() const noexcept { return line_height_; }
    void setHeader(std::string header);
    [[nodiscard]] const std::string& header() const noexcept { return header_; }
    void setFooter(std::string footer);
    [[nodiscard]] const std::string& footer() const noexcept { return footer_; }
    void setShowPageNumbers(bool show);
    [[nodiscard]] bool showPageNumbers() const noexcept { return show_page_numbers_; }

    [[nodiscard]] int linesPerPage() const;
    [[nodiscard]] std::vector<PrintPage> paginate(std::string_view text) const;
    [[nodiscard]] int pageCount(std::string_view text) const;

private:
    Size page_size_{794.0f, 1123.0f};  // A4 at 96 DPI
    Insets margins_{72.0f, 72.0f, 72.0f, 72.0f};
    float line_height_ = 18.0f;
    std::string header_;
    std::string footer_;
    bool show_page_numbers_ = true;
};

// Minimal PDF writer for print/preview export. Pages embed uncompressed RGB
// images, so the output is dependency-free and deterministic.
class PdfDocument {
public:
    void addImagePage(const Image& image, Size page_size = {});
    [[nodiscard]] int pageCount() const noexcept;
    [[nodiscard]] Status save(const std::filesystem::path& file) const;

private:
    struct Page {
        int width = 0;
        int height = 0;
        Size page_size{};
        std::vector<std::uint8_t> rgb;
    };
    std::vector<Page> pages_;
};

}  // namespace aurora
}

