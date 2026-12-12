module aurora.ui;

import std;

namespace aurora {
namespace {

void appendStyled(std::vector<TextRun>& runs, TextRun run) {
    if (run.text.empty()) return;
    if (!runs.empty() && !run.image && !runs.back().image && runs.back().bold == run.bold &&
        runs.back().italic == run.italic && runs.back().color == run.color)
        runs.back().text += run.text;
    else
        runs.push_back(std::move(run));
}

}  // namespace

RichTextEditor::Snapshot RichTextEditor::snapshot() const {
    return {runs_, formats_, caret_, anchor_};
}

void RichTextEditor::record(Snapshot before) {
    const auto restore = [this](const Snapshot& state) {
        runs_ = state.runs;
        formats_ = state.formats;
        caret_ = state.caret;
        anchor_ = state.anchor;
        composition_.clear();
        composition_cursor_ = 0;
        notifyChanged();
        return true;
    };
    history_.execute({"Rich text", [restore, after = snapshot()] { return restore(after); },
                      [restore, old = std::move(before)] { return restore(old); }});
}

void RichTextEditor::setParagraphs(std::vector<RichParagraph> paragraphs) {
    std::vector<TextRun> runs;
    std::vector<ParagraphFormat> formats;
    for (auto& paragraph : paragraphs) {
        if (!formats.empty()) runs.push_back({.text = "\n"});
        formats.push_back(paragraph.format);
        for (auto& run : paragraph.runs) {
            if (!run.image) formats.insert(formats.end(), std::ranges::count(run.text, '\n'), paragraph.format);
            runs.push_back(std::move(run));
        }
    }
    setRuns(std::move(runs));
    if (!formats.empty()) formats_ = std::move(formats);
}

std::vector<RichParagraph> RichTextEditor::paragraphs() const {
    std::vector<RichParagraph> result(1);
    for (const auto& run : runs_) {
        std::size_t start = 0;
        for (;;) {
            const auto end = run.text.find('\n', start);
            if (end != start) {
                auto part = run;
                part.text = run.text.substr(start, end - start);
                appendStyled(result.back().runs, std::move(part));
            }
            if (end == std::string::npos) break;
            result.emplace_back();
            start = end + 1;
        }
    }
    for (std::size_t i = 0; i < result.size(); ++i)
        result[i].format = i < formats_.size() ? formats_[i] : ParagraphFormat{list_style_, direction_};
    return result;
}

bool RichTextEditor::setParagraphFormat(int index, ParagraphFormat format) {
    if (formats_.empty()) formats_.push_back({list_style_, direction_});
    if (index < 0 || index >= static_cast<int>(formats_.size()) ||
        !std::isfinite(format.indent) || format.indent < 0.f) return false;
    auto before = snapshot();
    formats_[index] = format;
    record(std::move(before));
    return true;
}

// The caller supplies complete grapheme boundaries in UTF-8 coordinates.
void RichTextEditor::splice(int first, int last, TextRun replacement) {
    const std::string flat = text();
    const auto paragraph = std::count(flat.begin(), flat.begin() + first, '\n');
    const auto removed = std::count(flat.begin() + first, flat.begin() + last, '\n');
    const auto inserted = std::ranges::count(replacement.text, '\n');
    if (formats_.empty()) formats_.push_back({list_style_, direction_});
    const auto inherit = formats_[paragraph];
    const auto after = formats_.begin() + paragraph + 1;
    formats_.erase(after, after + removed);
    formats_.insert(formats_.begin() + paragraph + 1, inserted, inherit);

    std::vector<TextRun> next;
    const auto copy = [&](int from, int to) {
        int offset = 0;
        for (const auto& run : runs_) {
            const int end = offset + static_cast<int>(run.text.size());
            const int a = std::max(from, offset), b = std::min(to, end);
            if (a < b) {
                auto part = run;
                part.text = run.text.substr(a - offset, b - a);
                appendStyled(next, std::move(part));
            }
            offset = end;
        }
    };
    const int cursor = first + static_cast<int>(replacement.text.size());
    copy(0, first);
    appendStyled(next, std::move(replacement));
    copy(last, static_cast<int>(flat.size()));
    runs_ = std::move(next);
    anchor_ = caret_ = positionAt(cursor);
}

}  // namespace aurora
