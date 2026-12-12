// Aurora UI: document manager, templates and print pagination.
module aurora.ui;

import std;

namespace aurora {

void DocumentManager::registerTemplate(std::shared_ptr<DocumentTemplate> document_template) {
    if (document_template == nullptr) {
        return;
    }
    templates_.push_back(std::move(document_template));
}

std::vector<std::shared_ptr<DocumentTemplate>> DocumentManager::templates() const {
    return templates_;
}

Document& DocumentManager::createFromTemplate(std::string_view template_name) {
    for (const auto& document_template : templates_) {
        if (document_template != nullptr && document_template->name() == template_name) {
            auto instance = document_template->create();
            if (!instance) return create(std::string(template_name));
            documents_.push_back(instance);
            current_ = static_cast<int>(documents_.size()) - 1;
            documentsChanged.emit();
            currentChanged.emit(current_);
            return *instance;
        }
    }
    return create(std::string(template_name));
}

Document& DocumentManager::create(std::string title) {
    auto document = std::make_shared<Document>(std::move(title));
    documents_.push_back(document);
    current_ = static_cast<int>(documents_.size()) - 1;
    documentsChanged.emit();
    currentChanged.emit(current_);
    return *document;
}

Status DocumentManager::open(const std::filesystem::path& path) {
    auto document = std::make_shared<Document>(path.filename().string());
    const Status loaded = document->loadFrom(path);
    if (!loaded) {
        return loaded;
    }
    documents_.push_back(std::move(document));
    current_ = static_cast<int>(documents_.size()) - 1;
    addRecentFile(path.string());
    documentsChanged.emit();
    currentChanged.emit(current_);
    return {};
}

Document* DocumentManager::documentAt(int index) const {
    if (index < 0 || index >= static_cast<int>(documents_.size())) {
        return nullptr;
    }
    return documents_[static_cast<std::size_t>(index)].get();
}

bool DocumentManager::hasUnsavedChanges() const {
    return std::any_of(documents_.begin(), documents_.end(),
                       [](const auto& document) { return document->isModified(); });
}

Status DocumentManager::saveAll() {
    for (auto& document : documents_) {
        if (!document->isModified()) {
            continue;
        }
        const Status result = document->save();
        if (!result) {
            return result;
        }
    }
    return {};
}

void DocumentManager::closeAll() {
    documents_.clear();
    current_ = -1;
    documentsChanged.emit();
    currentChanged.emit(-1);
}

void DocumentManager::setCurrentIndex(int index) {
    const int clamped = std::clamp(index, documents_.empty() ? -1 : 0,
                                   static_cast<int>(documents_.size()) - 1);
    if (clamped == current_) {
        return;
    }
    current_ = clamped;
    currentChanged.emit(current_);
}

void DocumentManager::addRecentFile(std::string path) {
    if (path.empty()) {
        return;
    }
    const auto found = std::find(recent_files_.begin(), recent_files_.end(), path);
    if (found != recent_files_.end()) {
        recent_files_.erase(found);
    }
    recent_files_.insert(recent_files_.begin(), std::move(path));
    constexpr std::size_t kMaxRecentFiles = 10;
    if (recent_files_.size() > kMaxRecentFiles) {
        recent_files_.resize(kMaxRecentFiles);
    }
}

void PrintLayout::setPageSize(Size size) {
    page_size_ = {std::max(50.0f, size.width), std::max(50.0f, size.height)};
}

void PrintLayout::setMargins(Insets margins) {
    margins_ = margins;
}

void PrintLayout::setLineHeight(float line_height) {
    line_height_ = std::max(1.0f, line_height);
}

void PrintLayout::setHeader(std::string header) {
    header_ = std::move(header);
}

void PrintLayout::setFooter(std::string footer) {
    footer_ = std::move(footer);
}

void PrintLayout::setShowPageNumbers(bool show) {
    show_page_numbers_ = show;
}

int PrintLayout::linesPerPage() const {
    const float usable = page_size_.height - margins_.top - margins_.bottom;
    const int reserved = (!header_.empty() ? 1 : 0) +
                         (!footer_.empty() || show_page_numbers_ ? 1 : 0);
    const float text_height = usable - static_cast<float>(reserved) * line_height_;
    return std::max(1, static_cast<int>(std::floor(text_height / line_height_)));
}

std::vector<PrintPage> PrintLayout::paginate(std::string_view text) const {
    std::vector<std::string> lines;
    std::size_t start = 0;
    while (start <= text.size()) {
        const std::size_t end = text.find('\n', start);
        lines.emplace_back(text.substr(start, end == std::string_view::npos
                                                  ? text.size() - start
                                                  : end - start));
        if (end == std::string_view::npos) {
            break;
        }
        start = end + 1;
    }
    if (lines.empty()) {
        lines.emplace_back();
    }
    const int per_page = linesPerPage();
    std::vector<PrintPage> pages;
    for (std::size_t offset = 0; offset < lines.size();) {
        PrintPage page;
        page.index = static_cast<int>(pages.size()) + 1;
        page.header = header_;
        page.footer = footer_;
        const std::size_t end = std::min(lines.size(), offset + static_cast<std::size_t>(per_page));
        page.lines.assign(lines.begin() + static_cast<std::ptrdiff_t>(offset),
                          lines.begin() + static_cast<std::ptrdiff_t>(end));
        pages.push_back(std::move(page));
        offset = end;
    }
    if (show_page_numbers_) {
        for (PrintPage& page : pages) {
            const std::string number =
                "Page " + std::to_string(page.index) + " / " + std::to_string(pages.size());
            page.footer = page.footer.empty() ? number : page.footer + "  " + number;
        }
    }
    return pages;
}

int PrintLayout::pageCount(std::string_view text) const {
    return static_cast<int>(paginate(text).size());
}

}  // namespace aurora
