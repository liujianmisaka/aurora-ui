module aurora.ui;

import std;

namespace aurora {
namespace {
class DesignRows final : public TableModel {
  public:
    explicit DesignRows(std::vector<TableColumnSpec> columns, UiRows rows)
        : columns_(std::move(columns)), rows_(std::move(rows)) {}
    int columnCount() const override { return static_cast<int>(columns_.size()); }
    int rowCount() const override { return static_cast<int>(rows_.size()); }
    std::string headerText(int column) const override { return columns_.at(column).title; }
    std::string cellText(int row, int col) const override { return rows_.at(row).at(col); }

  private:
    std::vector<TableColumnSpec> columns_;
    UiRows rows_;
};

class ActionButton final : public Button {
  public:
    ActionButton(std::string text, std::string hint)
        : Button(text), caption_(std::move(text)), hint_(std::move(hint)) {}
    void mouseEnterEvent(MouseEvent& e) override {
        Button::mouseEnterEvent(e);
        if (!hint_.empty()) setText(hint_);
    }
    void mouseLeaveEvent(MouseEvent& e) override {
        Button::mouseLeaveEvent(e);
        setText(caption_);
    }

  private:
    std::string caption_, hint_;
};
} // namespace

Status UiRegistry::configureCollection(Widget& widget, const UiNode& n,
                                       const std::shared_ptr<CommandRouter>& commands) {
    if (n.type == "tableview" && n.has("columnsSpec")) {
        auto& table = dynamic_cast<TableView&>(widget);
        auto rows = parseUiRows("columnsSpec", n.attribute("columnsSpec"));
        if (!rows) return std::unexpected(rows.error());
        std::vector<TableColumnSpec> columns;
        for (auto& r : *rows) {
            auto align = r[3] == "left" ? TextHAlign::Left : r[3] == "center" ? TextHAlign::Center : TextHAlign::Right;
            columns.push_back({r[0], r[1], std::stof(r[2]), align, r[4] == "true", r[5] == "true"});
        }
        if (auto ok = table.setColumnSpecs(columns); !ok) return ok;
        auto samples = parseUiRows("sampleRows", n.attribute("sampleRows"));
        if (!samples) return std::unexpected(samples.error());
        if (!columns.empty()) table.setModel(std::make_shared<DesignRows>(columns, std::move(*samples)));
    } else if (n.type == "menubar") {
        auto& bar = dynamic_cast<MenuBar&>(widget);
        auto rows = parseUiRows("menus", n.attribute("menus"));
        if (!rows) return std::unexpected(rows.error());
        std::map<std::string, Menu*> menus;
        for (auto& r : *rows) {
            auto& menu = menus[r[0]];
            if (!menu) menu = &bar.addMenu(r[0]);
            if (r[1] == "-")
                menu->addSeparator();
            else if (commands)
                menu->addCommand(r[1], commands, r[2], r[3]);
            else
                menu->addItem(r[1], {}, r[3]);
        }
    } else if (n.type == "toolbar") {
        auto& bar = dynamic_cast<ToolBar&>(widget);
        auto rows = parseUiRows("actions", n.attribute("actions"));
        if (!rows) return std::unexpected(rows.error());
        for (auto& r : *rows) {
            if (r[0] == "-") {
                bar.addSeparator();
                continue;
            }
            auto& action = bar.emplaceChild<ActionButton>(r[3].empty() ? r[0] : r[3] + " " + r[0], r[4]);
            action.setName(r[1]);
            action.setMinimumSize({72, 30});
            if (commands) bindCommand(action, commands, r[1]);
        }
    }
    return {};
}
} // namespace aurora
