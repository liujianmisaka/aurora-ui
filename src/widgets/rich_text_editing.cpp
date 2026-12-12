// Text runs, selection and editing operations.
module aurora.ui;

import std;
import :editing;

namespace aurora {

namespace {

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
    for (auto& run : runs_) if (run.image) run.text = "\xEF\xBF\xBC";
    formats_.assign(1 + std::ranges::count(text(), '\n'), ParagraphFormat{list_style_, direction_});
    composition_.clear();
    composition_cursor_ = 0;
    history_.clear();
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
        const int first = static_cast<int>(index);
        const int last = first + static_cast<int>(needle.size());
        if ((match_case ? candidate == needle : equalsIgnoreCase(candidate, needle)) &&
            detail::utf8ClusterStart(flattened, first) == first &&
            detail::utf8ClusterStart(flattened, last) == last) {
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
        const int first = static_cast<int>(index);
        const int last = first + static_cast<int>(needle.size());
        if ((match_case ? candidate == needle : equalsIgnoreCase(candidate, needle)) &&
            detail::utf8ClusterStart(flattened, first) == first &&
            detail::utf8ClusterStart(flattened, last) == last) {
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
    const auto stops = graphemeBoundaries(flattened);
    std::vector<int> matches;
    int end = 0;
    for (const int start : stops) {
        if (start < end || start + needle.size() > flattened.size()) continue;
        const int limit = start + static_cast<int>(needle.size());
        if (!std::binary_search(stops.begin(), stops.end(), limit)) continue;
        const auto candidate = std::string_view(flattened).substr(start, needle.size());
        if (match_case ? candidate == needle : equalsIgnoreCase(candidate, needle)) {
            matches.push_back(start);
            end = limit;
        }
    }
    if (matches.empty()) return 0;
    auto before = snapshot();
    const std::string copy(replacement);
    for (const int start : std::views::reverse(matches)) {
        const auto at = positionAt(start);
        int index = at.run;
        if (at.offset == static_cast<int>(runs_[index].text.size()) && index + 1 < static_cast<int>(runs_.size()))
            ++index;
        const auto& style = runs_[index];
        splice(start, start + static_cast<int>(needle.size()),
               {.text = copy, .color = style.color, .bold = style.bold, .italic = style.italic});
    }
    record(std::move(before));
    return static_cast<int>(matches.size());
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
    int remaining = detail::utf8ClusterStart(text(), absolute_offset);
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
    auto before = snapshot();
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
    record(std::move(before));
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

void RichTextEditor::insertText(std::string value) {
    if (value.empty()) return;
    auto before = snapshot();
    splice(selectionStart(), selectionEnd(), {.text = std::move(value),
           .color = color_, .bold = bold_, .italic = italic_});
    record(std::move(before));
}

void RichTextEditor::insertImage(Image image, Size image_size) {
    if (image.isNull()) return;
    const Size size = image_size.isEmpty() ? image.size() : image_size;
    auto before = snapshot();
    splice(selectionStart(), selectionEnd(), {.text = "\xEF\xBF\xBC", .bold = bold_,
           .italic = italic_, .image = std::move(image), .image_size = size});
    record(std::move(before));
}

void RichTextEditor::setListStyle(ListStyle style) {
    list_style_ = style;
    for (auto& format : formats_) format.list = style;
    update();
}

void RichTextEditor::setTextDirection(TextDirection direction) {
    direction_ = direction;
    for (auto& format : formats_) format.direction = direction;
    update();
}

void RichTextEditor::backspace() {
    const int end = selectionEnd();
    const int begin = hasSelection() ? selectionStart() :
        static_cast<int>(detail::previousUtf8Offset(text(), end));
    if (begin == end) return;
    auto before = snapshot();
    splice(begin, end, {});
    record(std::move(before));
}

void RichTextEditor::clear() {
    if (runs_.empty()) return;
    auto before = snapshot();
    splice(0, static_cast<int>(text().size()), {});
    record(std::move(before));
}

}  // namespace aurora
