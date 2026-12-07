// Aurora UI: one-page print preview dialog.
module aurora;

import std;
import :internal;

namespace aurora {

PrintPreviewDialog::PrintPreviewDialog(Window& source, std::string title)
    : Dialog(std::move(title), {900.0f, 700.0f}) {
    preview_ = source.renderToImage(1.0f);
    auto view = std::make_unique<ImageView>();
    view_ = view.get();
    view_->setImage(preview_);
    view_->setStretch(false);
    setBodyWidget(std::move(view));
    auto& print = addButton("Print", DialogResult::Accepted);
    print.clicked.connect([this] { printRequested.emit(); });
    addButton("Close", DialogResult::Rejected);
}

}  // namespace aurora
