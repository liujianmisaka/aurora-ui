// Aurora UI: print preview dialog.
module aurora.ui;

import std;
import :internal;

namespace aurora {

PrintPreviewDialog::PrintPreviewDialog(Window& source, std::string title)
    : PrintPreviewDialog(std::vector<Image>{source.renderToImage(1.0f)}, std::move(title)) {}

PrintPreviewDialog::PrintPreviewDialog(std::vector<Image> pages, std::string title)
    : Dialog(std::move(title), {900.0f, 700.0f}), pages_(std::move(pages)) {
    auto view = std::make_unique<ImageView>();
    view_ = view.get();
    view_->setStretch(false);
    setBodyWidget(std::move(view));

    auto& previous = addActionButton("Previous");
    previous.clicked.connect([this] { setPage(page_index_ - 1); });
    auto& next = addActionButton("Next");
    next.clicked.connect([this] { setPage(page_index_ + 1); });
    auto& print = addButton("Print", DialogResult::Accepted);
    print.clicked.connect([this] { printRequested.emit(); });
    addButton("Close", DialogResult::Rejected);
    updatePage();
}

const Image& PrintPreviewDialog::previewImage() const {
    static const Image empty;
    if (page_index_ < 0 || page_index_ >= static_cast<int>(pages_.size())) {
        return empty;
    }
    return pages_[static_cast<std::size_t>(page_index_)];
}

void PrintPreviewDialog::setPages(std::vector<Image> pages) {
    pages_ = std::move(pages);
    page_index_ = std::clamp(page_index_, 0, std::max(0, static_cast<int>(pages_.size()) - 1));
    updatePage();
}

void PrintPreviewDialog::setPage(int index) {
    if (pages_.empty()) {
        return;
    }
    page_index_ = std::clamp(index, 0, static_cast<int>(pages_.size()) - 1);
    updatePage();
}

void PrintPreviewDialog::updatePage() {
    if (view_ != nullptr) {
        view_->setImage(previewImage());
    }
    if (!pages_.empty()) {
        setTitle(std::format("Print Preview - {}/{}", page_index_ + 1, pages_.size()));
    }
}

}  // namespace aurora

