// Text runs, selection and editing operations.
module aurora.ui;

import std;
import :editing;

namespace aurora {

namespace {

bool sameStyle(const TextRun& run, bool bold, bool italic, const std::optional<Color>& color) {
    return run.bold == bold && run.italic == italic && run.color == color;
}

char lowerAscii(char value) {
    return value >= 'A' && value <= 'Z' ? static_cast<char>(value - 'A' + 'a') : value;
}

bool equalsIgnoreCase(std::string_view left, std::string_view right) {
    if (left.size() != right.size()) {
        return false;
    }
    for (std::size_t index = 0; index < left.size(); ++index) {
        if (lowerAscii(left[index]) != lowerAscii(right[index])) {
            return false;
        }
    }
    return true;
}

}  // namespace

void RichTextEditor::setRuns(std::vector<TextRun> runs) {
    runs_ = std::move(runs);
    anchor_ = caret_ = {0, 0};
    update();
}

std::string RichTextEditor::composition() const {
    return wideToUtf8(composition_);
}

bool RichTextEditor::findText(std::string_view needle, bool match_case) {
    if (needle.empty()) {
        return false;
    }
    const std::string flattened = text();
    std::size_t found = std::string::npos;
    for (std::size_t index = 0; index + needle.size() <= flattened.size(); ++index) {
        const std::string_view candidate =
            std::string_view(flattened).substr(index, needle.size());
        if (match_case ? candidate == needle : equalsIgnoreCase(candidate, needle)) {
            found = index;
            break;
        }
    }
    if (found == std::string::npos) {
        return false;
    }
    setSelectionRange(static_cast<int>(found), static_cast<int>(found + needle.size()));
    return true;
}

bool RichTextEditor::findNext(bool match_case) {
    if (!hasSelection()) {
        return false;
    }
    const std::string needle = selectedText();
    const int start = std::max(absoluteOffset(anchor_), absoluteOffset(caret_));
    const std::string flattened = text();
    if (start >= static_cast<int>(flattened.size())) {
        return false;
    }
    for (int index = start; index + static_cast<int>(needle.size()) <=
                                  static_cast<int>(flattened.size());
         ++index) {
        const std::string_view candidate = std::string_view(flattened).substr(
            static_cast<std::size_t>(index), needle.size());
        if (match_case ? candidate == needle : equalsIgnoreCase(candidate, needle)) {
            setSelectionRange(index, index + static_cast<int>(needle.size()));
            return true;
        }
    }
    return false;
}

int RichTextEditor::replaceAll(std::string_view needle, std::string_view replacement,
                               bool match_case) {
    if (needle.empty()) {
        return 0;
    }
    const std::string flattened = text();
    std::string result;
    int count = 0;
    std::size_t index = 0;
    while (index < flattened.size()) {
        const std::string_view remaining = std::string_view(flattened).substr(index);
        const bool match =
            remaining.size() >= needle.size() &&
            (match_case ? remaining.substr(0, needle.size()) == needle
                        : equalsIgnoreCase(remaining.substr(0, needle.size()), needle));
        if (match) {
            result += replacement;
            index += needle.size();
            ++count;
        } else {
            result += flattened[index];
            ++index;
        }
    }
    if (count > 0) {
        runs_.clear();
        runs_.push_back(TextRun{.text = std::move(result), .color = color_, .bold = bold_,
                                .italic = italic_});
        caret_ = positionAt(static_cast<int>(text().size()));
        anchor_ = caret_;
        notifyChanged();
    }
    return count;
}

std::string RichTextEditor::text() const {
    std::string result;
    for (const TextRun& run : runs_) {
        result += run.text;
    }
    return result;
}

void RichTextEditor::setBold(bool bold) {
    bold_ = bold;
}

void RichTextEditor::setItalic(bool italic) {
    italic_ = italic;
}

void RichTextEditor::setColor(std::optional<Color> color) {
    color_ = color;
}

void RichTextEditor::ensureRun() {
    if (runs_.empty()) {
        runs_.push_back(TextRun{.text = {}, .color = color_, .bold = bold_, .italic = italic_});
        caret_ = {0, 0};
    }
}

RichTextEditor::Position RichTextEditor::clampPosition(Position position) const {
    if (runs_.empty()) {
        return {0, 0};
    }
    position.run = std::clamp(position.run, 0, static_cast<int>(runs_.size()) - 1);
    const int length = static_cast<int>(runs_[static_cast<std::size_t>(position.run)].text.size());
    position.offset = std::clamp(position.offset, 0, length);
    return position;
}

int RichTextEditor::absoluteOffset(Position position) const {
    if (runs_.empty()) {
        return 0;
    }
    const Position clamped = clampPosition(position);
    int offset = 0;
    for (int index = 0; index < clamped.run; ++index) {
        offset += static_cast<int>(runs_[static_cast<std::size_t>(index)].text.size());
    }
    return offset + clamped.offset;
}

RichTextEditor::Position RichTextEditor::positionAt(int absolute_offset) const {
    if (runs_.empty()) {
        return {0, 0};
    }
    int remaining = std::clamp(absolute_offset, 0, static_cast<int>(text().size()));
    for (int index = 0; index < static_cast<int>(runs_.size()); ++index) {
        const int length = static_cast<int>(runs_[static_cast<std::size_t>(index)].text.size());
        if (remaining <= length) {
            return {index, remaining};
        }
        remaining -= length;
    }
    return {static_cast<int>(runs_.size()) - 1,
            static_cast<int>(runs_.back().text.size())};
}

bool RichTextEditor::hasSelection() const {
    return absoluteOffset(caret_) != absoluteOffset(anchor_);
}

std::string RichTextEditor::selectedText() const {
    if (!hasSelection()) {
        return {};
    }
    int start = absoluteOffset(anchor_);
    int end = absoluteOffset(caret_);
    if (start > end) {
        std::swap(start, end);
    }
    const std::string flattened = text();
    return flattened.substr(static_cast<std::size_t>(start),
                            static_cast<std::size_t>(end - start));
}

int RichTextEditor::selectionStart() const {
    return std::min(absoluteOffset(anchor_), absoluteOffset(caret_));
}

int RichTextEditor::selectionEnd() const {
    return std::max(absoluteOffset(anchor_), absoluteOffset(caret_));
}

void RichTextEditor::setSelectionRange(int start, int end) {
    anchor_ = positionAt(start);
    caret_ = positionAt(end);
    update();
}

void RichTextEditor::selectAll() {
    if (runs_.empty()) {
        return;
    }
    anchor_ = positionAt(0);
    caret_ = positionAt(static_cast<int>(text().size()));
    update();
}

void RichTextEditor::clearSelection() {
    anchor_ = clampPosition(caret_);
    update();
}

void RichTextEditor::applySelectionStyle(const std::function<void(TextRun&)>& edit) {
    const int anchor = absoluteOffset(anchor_);
    const int caret = absoluteOffset(caret_);
    const auto [start, end] = std::minmax(anchor, caret);
    std::vector<TextRun> result;
    int offset = 0;
    for (const TextRun& run : runs_) {
        const int limit = offset + static_cast<int>(run.text.size());
        const int left = std::max(start, offset);
        const int right = std::min(end, limit);
        if (left >= right) {
            result.push_back(run);
        } else if (run.image || (left == offset && right == limit)) {
            result.push_back(run);
            edit(result.back());
        } else {
            const auto copy = [&](int from, int to) {
                TextRun& piece = result.emplace_back(run);
                piece.text = run.text.substr(static_cast<std::size_t>(from - offset),
                                             static_cast<std::size_t>(to - from));
            };
            if (offset < left) copy(offset, left);
            copy(left, right);
            edit(result.back());
            if (right < limit) copy(right, limit);
        }
        offset = limit;
    }
    runs_ = std::move(result);
    setSelectionRange(anchor, caret);
    notifyChanged();
}

void RichTextEditor::setSelectionBold(bool bold) {
    if (!hasSelection()) return setBold(bold);
    applySelectionStyle([bold](TextRun& run) { run.bold = bold; });
}

void RichTextEditor::setSelectionItalic(bool italic) {
    if (!hasSelection()) return setItalic(italic);
    applySelectionStyle([italic](TextRun& run) { run.italic = italic; });
}

void RichTextEditor::setSelectionColor(std::optional<Color> color) {
    if (!hasSelection()) return setColor(color);
    applySelectionStyle([color](TextRun& run) { run.color = color; });
}

void RichTextEditor::insertText(std::string text) {
    if (text.empty()) {
        return;
    }
    ensureRun();
    caret_ = clampPosition(caret_);
    TextRun& run = runs_[static_cast<std::size_t>(caret_.run)];
    const int length = static_cast<int>(text.size());
    if (!run.image && sameStyle(run, bold_, italic_, color_)) {
        run.text.insert(static_cast<std::size_t>(caret_.offset), text);
        caret_.offset += length;
    } else {
        int index = caret_.run;
        if (caret_.offset > 0) {
            ++index;
            if (!run.image && caret_.offset < static_cast<int>(run.text.size())) {
                // Insertion may reallocate the vector. Finish accessing run first.
                TextRun tail = run;
                tail.text.erase(0, static_cast<std::size_t>(caret_.offset));
                run.text.resize(static_cast<std::size_t>(caret_.offset));
                runs_.insert(runs_.begin() + index, std::move(tail));
            }
        }
        runs_.insert(runs_.begin() + index, TextRun{.text = std::move(text),
                     .color = color_, .bold = bold_, .italic = italic_});
        caret_ = {index, length};
    }
    anchor_ = caret_;
    notifyChanged();
}

void RichTextEditor::insertImage(Image image, Size image_size) {
    if (image.isNull()) {
        return;
    }
    const Size size = image_size.isEmpty() ? image.size() : image_size;
    runs_.push_back(TextRun{.text = "\xEF\xBF\xBC", .color = {}, .bold = bold_,
                            .italic = italic_, .image = std::move(image),
                            .image_size = size});
    caret_ = {static_cast<int>(runs_.size()) - 1, static_cast<int>(runs_.back().text.size())};
    anchor_ = caret_;
    notifyChanged();
}

void RichTextEditor::setListStyle(ListStyle style) {
    list_style_ = style;
    update();
}

void RichTextEditor::setTextDirection(TextDirection direction) {
    direction_ = direction;
    update();
}

void RichTextEditor::backspace() {
    if (runs_.empty()) return;
    caret_ = clampPosition(caret_);
    while (caret_.offset == 0 && caret_.run > 0) {
        --caret_.run;
        caret_.offset = static_cast<int>(runs_[static_cast<std::size_t>(caret_.run)].text.size());
    }
    if (caret_.offset == 0) return;
    TextRun& run = runs_[static_cast<std::size_t>(caret_.run)];
    const auto end = static_cast<std::size_t>(caret_.offset);
    const auto previous = detail::previousUtf8Offset(run.text, end);
    run.text.erase(previous, end - previous);
    caret_.offset = static_cast<int>(previous);
    if (run.image || run.text.empty()) {
        const int offset = absoluteOffset({caret_.run, 0});
        runs_.erase(runs_.begin() + caret_.run);
        caret_ = positionAt(offset);
    }
    anchor_ = caret_;
    notifyChanged();
}

void RichTextEditor::clear() {
    runs_.clear();
    anchor_ = caret_ = {0, 0};
    notifyChanged();
}

}  // namespace aurora
