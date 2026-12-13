// Editor creation, validation, commit and cancellation.
module aurora.ui;

import std;

namespace aurora {

void TableView::beginEdit(int row, int column) {
    if (column >= 0 && std::cmp_less(column, mapped_.size()) && !mapped_[column].editable) return;
    if (!editable_ || model_ == nullptr || isGroupRow(row) || row < 0 || row >= model_->rowCount()) {
        return;
    }
    if (column < 0 || column >= model_->columnCount()) {
        return;
    }
    const auto target = model_;
    const detail::DatasetRef dataset(*item_model_);
    if (!dataset.current()) return;
    const auto revision = model_revision_;
    finishEditing(false);
    if (!dataset.current() || revision != model_revision_) return;
    setCurrentRow(row);
    // Selection listeners can unbind the model, change the row, or start an edit.
    if (!editable_ || !dataset.current() || target != model_ || current_row_ != row || edit_row_ >= 0 ||
        revision != model_revision_ || row >= target->rowCount() || column >= target->columnCount()) return;
    edit_dataset_ = dataset;
    edit_row_ = row;
    edit_column_ = column;
    if (editor_factory_) {
        editor_session_ = std::make_shared<int>(0);
        const std::weak_ptr<int> session = editor_session_;
        CellEditorContext context{
            row, column, model_->cellText(row, column),
            [this, row, column, session, dataset](std::string value) {
                if (!session.expired()) {
                    finishEditingWithValue(row, column, std::move(value), dataset);
                }
            },
            [this, session] {
                if (!session.expired()) {
                    finishEditing(false);
                }
            }};
        std::unique_ptr<Widget> custom = editor_factory_(context);
        if (session.expired()) {
            return;
        }
        if (!custom) {
            editor_session_.reset();
            edit_row_ = -1;
            edit_column_ = -1;
            return;
        }
        custom_editor_ = &addChild(std::move(custom));
        positionEditor();
        if (custom_editor_ && custom_editor_->isVisible()) custom_editor_->setFocus();
        update();
        return;
    }
    editor_ = &emplaceChild<TextBox>(model_->cellText(row, column));
    // deleteLater keeps a retired child alive until the next event loop turn.
    editor_->submitted.connect([this, source = editor_] {
        if (editor_ == source) commitEdit();
    });
    positionEditor();
    if (editor_ && editor_->isVisible()) editor_->setFocus();
    update();
}

void TableView::finishEditingWithValue(int row, int column, std::string value, detail::DatasetRef dataset) {
    detail::DispatchScope dispatch;
    editor_session_.reset();
    if (custom_editor_ != nullptr) {
        custom_editor_->hide();
        custom_editor_->deleteLater();
        custom_editor_ = nullptr;
    }
    edit_row_ = -1;
    edit_column_ = -1;
    if (auto target = model_; dataset.current() && target && row >= 0 && column >= 0) {
        const auto revision = model_revision_;
        const auto key = item_model_->rowKey(row);
        if (edit_validator_ && !edit_validator_(row, column, value)) {
            editRejected.emit(row, column);
            update();
            return;
        }
        if (!dataset.current() || target != model_ || row >= target->rowCount() || column >= target->columnCount()) return;
        if (revision != model_revision_ || (key && item_model_->rowKey(row) != key)) {
            editRejected.emit(row, column);
            return;
        }
        const bool accepted = target->setCellText(row, column, value);
        if (!dataset.current() || target != model_) return;
        if (!accepted) {
            editRejected.emit(row, column);
        } else {
            refresh();
            cellEdited.emit(row, column, value);
        }
    }
    update();
}

void TableView::setCellEditorFactory(CellEditorFactory factory) {
    editor_factory_ = std::move(factory);
    finishEditing(false);
}

void TableView::clearCellEditorFactory() {
    editor_factory_ = {};
    finishEditing(false);
}

void TableView::setCellPainter(CellPainter painter) {
    cell_painter_ = std::move(painter);
    update();
}

void TableView::clearCellPainter() {
    cell_painter_ = {};
    update();
}

void TableView::finishEditing(bool commit) {
    editor_session_.reset();
    if (custom_editor_ != nullptr) {
        custom_editor_->hide();
        custom_editor_->deleteLater();
        custom_editor_ = nullptr;
        edit_row_ = -1;
        edit_column_ = -1;
        update();
        return;
    }
    if (editor_ == nullptr) {
        return;
    }
    TextBox* editor = editor_;
    editor_ = nullptr;
    const std::string value = editor->text();
    const int row = edit_row_;
    const int column = edit_column_;
    const auto dataset = edit_dataset_;
    edit_row_ = -1;
    edit_column_ = -1;
    editor->hide();
    editor->deleteLater();
    if (commit) {
        finishEditingWithValue(row, column, value, dataset);
    } else {
        update();
    }
}

void TableView::setCellEditValidator(CellEditValidator validator) {
    edit_validator_ = std::move(validator);
}

void TableView::clearCellEditValidator() {
    edit_validator_ = {};
}

void TableView::commitEdit() {
    finishEditing(true);
}

void TableView::cancelEdit() {
    finishEditing(false);
}

}  // namespace aurora
