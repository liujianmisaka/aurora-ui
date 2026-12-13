module;
#include <windows.h>

export module aurora.ui:win_window;

import std;
import aurora.core;
import aurora.models;
import :events;
import :widget;
import :advanced_controls;
import :model_view;

export namespace aurora::detail {

// Converts a Win32 virtual-key code to the public Key enum (values are
// intentionally identical; unknown codes map to Key::Unknown).
[[nodiscard]] Key keyFromVirtualKey(WPARAM virtual_key);

// Window class name shared by Application (registration) and Window (creation).
inline constexpr wchar_t kTopLevelWindowClass[] = L"AuroraUI.TopLevelWindow";

// Native trampoline and access to implementation details shared by UIA providers.
struct WindowPrivate {
    // UIA retains these coordinates across calls. Visibility may change
    // independently of identity. Never reinterpret a stale row as its successor.
    struct TableRecord {
        explicit TableRecord(const TableView* table, int row) {
            if (!table || !table->item_model_) return;
            dataset = DatasetRef(*table->item_model_);
            revision = table->model_revision_;
            key = table->item_model_->rowKey(row);
        }
        bool valid(const TableView& table, int row) const {
            const auto& model = table.item_model_;
            return model && revision == table.model_revision_ && dataset.current() &&
                   row >= 0 && row < model->rowCount() && (!key || model->rowKey(row) == key);
        }
    private:
        DatasetRef dataset;
        std::size_t revision = 0;
        std::optional<std::string> key;
    };

    static Rect tableRowRect(const TableView& table, int row) {
        return table.visibleRowRect(row);
    }
    static Rect tableCellRect(const TableView& table, int row, int column) {
        return table.visibleCellRect(row, column);
    }
    static Rect propertyRowRect(PropertyGrid& grid, int row) {
        return grid.rowRect(row);
    }
    static std::weak_ptr<int> uiaAttachment(Widget* widget) {
        if (!widget->uia_attachment_) {
            widget->uia_attachment_ = std::make_shared<int>(0);
        }
        return widget->uia_attachment_;
    }
    static LRESULT CALLBACK wndProc(HWND hwnd, UINT message, WPARAM wparam, LPARAM lparam);
};

}  // namespace aurora::detail
