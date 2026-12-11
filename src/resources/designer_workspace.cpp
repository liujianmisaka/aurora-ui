// Aurora UI: multi-document designer workspace.
module;

#include <windows.h>

module aurora.ui;

import std;
import :internal;

namespace aurora {

std::unique_ptr<UiDesigner> DesignerWorkspace::makeEmpty() {
    auto resource = UiResource::parse(
        "panel name=root title=\"Designer\" width=640 height=420\n");
    if (!resource.has_value()) {
        return nullptr;
    }
    return std::make_unique<UiDesigner>(std::move(*resource));
}

std::string DesignerWorkspace::serialize(const UiDesigner& designer) {
    return UiResource::serialize(designer.resource().root());
}

UiDesigner& DesignerWorkspace::create(std::string title, std::filesystem::path path) {
    Entry entry;
    entry.designer = makeEmpty();
    entry.title = std::move(title);
    entry.path = std::move(path);
    entry.saved_text = serialize(*entry.designer);
    documents_.push_back(std::move(entry));
    current_ = static_cast<int>(documents_.size()) - 1;
    documentsChanged.emit();
    currentChanged.emit(current_);
    return *documents_.back().designer;
}

Result<UiDesigner*> DesignerWorkspace::open(const std::filesystem::path& path) {
    auto resource = UiResource::load(path);
    if (!resource.has_value()) {
        return std::unexpected(resource.error());
    }
    Entry entry;
    entry.designer = std::make_unique<UiDesigner>(std::move(*resource));
    entry.title = path.filename().string();
    entry.path = path;
    entry.saved_text = serialize(*entry.designer);
    documents_.push_back(std::move(entry));
    current_ = static_cast<int>(documents_.size()) - 1;
    documentsChanged.emit();
    currentChanged.emit(current_);
    return documents_.back().designer.get();
}

Status DesignerWorkspace::save(int index) {
    if (index < 0 || index >= count()) {
        return std::unexpected(Error::make(ErrorCode::NotFound, "designer document not found"));
    }
    Entry& entry = documents_[static_cast<std::size_t>(index)];
    if (entry.path.empty()) {
        return std::unexpected(
            Error::make(ErrorCode::InvalidArgument, "designer document has no path"));
    }
    const Status result = entry.designer->save(entry.path);
    if (result) {
        entry.saved_text = serialize(*entry.designer);
        documentsChanged.emit();
    }
    return result;
}

Status DesignerWorkspace::saveCurrent() {
    return save(current_);
}

void DesignerWorkspace::close(int index) {
    if (index < 0 || index >= count()) {
        return;
    }
    documents_.erase(documents_.begin() + index);
    if (documents_.empty()) {
        current_ = -1;
    } else if (current_ >= count()) {
        current_ = count() - 1;
    }
    documentsChanged.emit();
    currentChanged.emit(current_);
}

void DesignerWorkspace::closeAll() {
    documents_.clear();
    current_ = -1;
    documentsChanged.emit();
    currentChanged.emit(-1);
}

void DesignerWorkspace::setCurrentIndex(int index) {
    if (index < 0 || index >= count() || index == current_) {
        return;
    }
    current_ = index;
    currentChanged.emit(current_);
}

UiDesigner* DesignerWorkspace::documentAt(int index) const {
    if (index < 0 || index >= count()) {
        return nullptr;
    }
    return documents_[static_cast<std::size_t>(index)].designer.get();
}

std::string DesignerWorkspace::titleAt(int index) const {
    if (index < 0 || index >= count()) {
        return {};
    }
    return documents_[static_cast<std::size_t>(index)].title;
}

std::filesystem::path DesignerWorkspace::pathAt(int index) const {
    if (index < 0 || index >= count()) {
        return {};
    }
    return documents_[static_cast<std::size_t>(index)].path;
}

bool DesignerWorkspace::isDirty(int index) const {
    if (index < 0 || index >= count()) {
        return false;
    }
    const Entry& entry = documents_[static_cast<std::size_t>(index)];
    return serialize(*entry.designer) != entry.saved_text;
}

bool DesignerWorkspace::hasUnsavedChanges() const {
    for (int index = 0; index < count(); ++index) {
        if (isDirty(index)) {
            return true;
        }
    }
    return false;
}

}  // namespace aurora
