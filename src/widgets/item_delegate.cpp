module aurora.ui;

import std;

namespace aurora {

void ItemDelegate::paint(Painter& painter, const Rect& cell,
                         const ItemDelegatePaintContext& context, const Theme& theme) const {
    if (context.selected) {
        painter.fillRect(cell, theme.palette.selection);
    }
    painter.drawText(cell, context.text, theme.fonts.body,
                     context.selected ? theme.palette.onAccent : theme.palette.text,
                     TextAlignment{TextHAlign::Left, TextVAlign::Middle}, false, true);
}

}  // namespace aurora
