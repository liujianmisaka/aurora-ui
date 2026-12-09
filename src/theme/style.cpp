// Aurora UI: strongly typed style sheet.
module aurora.ui;

import std;
import :internal;

namespace aurora {

namespace {

StyleSheet g_style_sheet;

void merge(StyleProperties& target, const StyleProperties& source) {
    if (source.background) {
        target.background = source.background;
    }
    if (source.text) {
        target.text = source.text;
    }
    if (source.border) {
        target.border = source.border;
    }
    if (source.radius) {
        target.radius = source.radius;
    }
    if (source.padding) {
        target.padding = source.padding;
    }
    if (source.font) {
        target.font = source.font;
    }
}

}  // namespace

void StyleSheet::addRule(std::string selector, StyleState state, StyleProperties properties) {
    rules_.push_back(Rule{std::move(selector), state, std::move(properties)});
}

void StyleSheet::clear() noexcept {
    rules_.clear();
}

StyleProperties StyleSheet::resolve(std::string_view widget_class, StyleState state) const {
    StyleProperties result;
    for (const Rule& rule : rules_) {
        if (rule.state == StyleState::Normal && (rule.selector == "*" || rule.selector == widget_class)) {
            merge(result, rule.properties);
        }
    }
    for (const Rule& rule : rules_) {
        if (rule.state == state && state != StyleState::Normal &&
            (rule.selector == "*" || rule.selector == widget_class)) {
            merge(result, rule.properties);
        }
    }
    return result;
}

Status StyleSheet::loadFromString(std::string_view source) {
    const auto trim = [](std::string_view text) {
        while (!text.empty() && std::isspace(static_cast<unsigned char>(text.front())) != 0) {
            text.remove_prefix(1);
        }
        while (!text.empty() && std::isspace(static_cast<unsigned char>(text.back())) != 0) {
            text.remove_suffix(1);
        }
        return text;
    };
    std::size_t position = 0;
    while (position < source.size()) {
        while (position < source.size() &&
               std::isspace(static_cast<unsigned char>(source[position])) != 0) {
            ++position;
        }
        if (position >= source.size()) {
            break;
        }
        if (source[position] == '/' && position + 1 < source.size() &&
            source[position + 1] == '/') {
            position += 2;
            while (position < source.size() && source[position] != '\n') {
                ++position;
            }
            continue;
        }
        const std::size_t selector_start = position;
        while (position < source.size() && source[position] != '{') {
            ++position;
        }
        if (position >= source.size()) {
            return std::unexpected(Error::make(ErrorCode::InvalidFormat, "style: missing '{'"));
        }
        std::string selector(source.substr(selector_start, position - selector_start));
        while (!selector.empty() && std::isspace(static_cast<unsigned char>(selector.back())) != 0) {
            selector.pop_back();
        }
        ++position;
        StyleState state = StyleState::Normal;
        const std::size_t colon = selector.find(':');
        if (colon != std::string::npos) {
            const std::string state_name = selector.substr(colon + 1);
            selector.resize(colon);
            if (state_name == "hover") {
                state = StyleState::Hover;
            } else if (state_name == "pressed") {
                state = StyleState::Pressed;
            } else if (state_name == "focused") {
                state = StyleState::Focused;
            } else if (state_name == "disabled") {
                state = StyleState::Disabled;
            } else if (state_name != "normal") {
                return std::unexpected(
                    Error::make(ErrorCode::InvalidFormat, "style: unknown state"));
            }
        }
        const std::size_t body_start = position;
        while (position < source.size() && source[position] != '}') {
            ++position;
        }
        if (position >= source.size()) {
            return std::unexpected(Error::make(ErrorCode::InvalidFormat, "style: missing '}'"));
        }
        const std::string_view body = source.substr(body_start, position - body_start);
        ++position;

        StyleProperties properties;
        std::size_t cursor = 0;
        while (cursor < body.size()) {
            while (cursor < body.size() &&
                   (std::isspace(static_cast<unsigned char>(body[cursor])) != 0 ||
                    body[cursor] == ';')) {
                ++cursor;
            }
            if (cursor >= body.size()) {
                break;
            }
            const std::size_t declaration_start = cursor;
            while (cursor < body.size() && body[cursor] != ';') {
                ++cursor;
            }
            const std::string_view declaration =
                body.substr(declaration_start, cursor - declaration_start);
            const std::size_t separator = declaration.find(':');
            if (separator == std::string_view::npos) {
                return std::unexpected(
                    Error::make(ErrorCode::InvalidFormat, "style: invalid declaration"));
            }
            const std::string_view key = trim(declaration.substr(0, separator));
            const std::string_view value = trim(declaration.substr(separator + 1));
            if (key == "background" || key == "text" || key == "border") {
                const std::optional<Color> color = Color::fromHex(value);
                if (!color) {
                    return std::unexpected(
                        Error::make(ErrorCode::InvalidFormat, "style: invalid color"));
                }
                if (key == "background") {
                    properties.background = *color;
                } else if (key == "text") {
                    properties.text = *color;
                } else {
                    properties.border = *color;
                }
            } else if (key == "radius") {
                try {
                    properties.radius = std::stof(std::string(value));
                } catch (...) {
                    return std::unexpected(
                        Error::make(ErrorCode::InvalidFormat, "style: invalid radius"));
                }
            } else {
                return std::unexpected(
                    Error::make(ErrorCode::InvalidFormat, "style: unknown property"));
            }
        }
        addRule(std::move(selector), state, std::move(properties));
    }
    return {};
}

void setGlobalStyleSheet(StyleSheet style_sheet) {
    g_style_sheet = std::move(style_sheet);
}

const StyleSheet& globalStyleSheet() {
    return g_style_sheet;
}

void clearGlobalStyleSheet() {
    g_style_sheet.clear();
}

Result<StyleSheet> loadStyleSheetFromFile(const std::filesystem::path& file) {
    std::ifstream stream(file, std::ios::binary);
    if (!stream) {
        return std::unexpected(Error::make(ErrorCode::Io, "style: cannot open file"));
    }
    const std::string text((std::istreambuf_iterator<char>(stream)),
                           std::istreambuf_iterator<char>());
    StyleSheet sheet;
    const Status status = sheet.loadFromString(text);
    if (!status) {
        return std::unexpected(status.error());
    }
    return sheet;
}

}  // namespace aurora

