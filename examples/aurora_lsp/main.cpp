// Aurora UI minimal Language Server for .aurora.ui (JSON-RPC over stdio).
//
// Supports initialize, initialized, textDocument/didOpen|didChange,
// textDocument/completion, shutdown and exit. Diagnostics use
// aurora::UiLanguageService; this is intentionally dependency-free.
#include <cstdio>
#ifdef _WIN32
#include <fcntl.h>
#include <io.h>
#endif
#include <iostream>
#include <string>

import std;
import aurora;

namespace {

std::string jsonEscape(std::string_view text) {
    std::string output;
    output.reserve(text.size() + 8);
    for (const char c : text) {
        switch (c) {
            case '"':
                output += "\\\"";
                break;
            case '\\':
                output += "\\\\";
                break;
            case '\n':
                output += "\\n";
                break;
            case '\r':
                output += "\\r";
                break;
            case '\t':
                output += "\\t";
                break;
            default:
                if (static_cast<unsigned char>(c) >= 0x20) {
                    output += c;
                }
                break;
        }
    }
    return output;
}

std::string jsonUnescape(std::string_view text) {
    std::string output;
    for (std::size_t index = 0; index < text.size(); ++index) {
        if (text[index] != '\\' || index + 1 >= text.size()) {
            output += text[index];
            continue;
        }
        const char escape = text[++index];
        switch (escape) {
            case 'n':
                output += '\n';
                break;
            case 'r':
                output += '\r';
                break;
            case 't':
                output += '\t';
                break;
            case '"':
                output += '"';
                break;
            case '\\':
                output += '\\';
                break;
            case '/':
                output += '/';
                break;
            default:
                output += escape;
                break;
        }
    }
    return output;
}

std::string extractString(const std::string& body, std::string_view key) {
    const std::string needle = "\"" + std::string(key) + "\"";
    const std::size_t key_position = body.find(needle);
    if (key_position == std::string::npos) {
        return {};
    }
    const std::size_t colon = body.find(':', key_position + needle.size());
    if (colon == std::string::npos) {
        return {};
    }
    const std::size_t quote = body.find('"', colon + 1);
    if (quote == std::string::npos) {
        return {};
    }
    std::string raw;
    for (std::size_t index = quote + 1; index < body.size(); ++index) {
        if (body[index] == '\\' && index + 1 < body.size()) {
            raw += body[index];
            raw += body[++index];
            continue;
        }
        if (body[index] == '"') {
            break;
        }
        raw += body[index];
    }
    return jsonUnescape(raw);
}

std::string extractId(const std::string& body) {
    const std::size_t position = body.find("\"id\"");
    if (position == std::string::npos) {
        return "null";
    }
    const std::size_t colon = body.find(':', position + 4);
    if (colon == std::string::npos) {
        return "null";
    }
    std::size_t start = colon + 1;
    while (start < body.size() && (body[start] == ' ' || body[start] == '\t')) {
        ++start;
    }
    std::size_t end = start;
    while (end < body.size() &&
           ((body[end] >= '0' && body[end] <= '9') || body[end] == '-' || body[end] == '"' ||
            body[end] == 'n' || body[end] == 'u' || body[end] == 'l' || body[end] == 'l')) {
        if (body[end] == '"') {
            ++end;
            while (end < body.size() && body[end] != '"') {
                ++end;
            }
            if (end < body.size()) {
                ++end;
            }
            break;
        }
        ++end;
    }
    return body.substr(start, end - start);
}

void sendJson(const std::string& body) {
    std::cout << "Content-Length: " << body.size() << "\r\n\r\n" << body;
    std::cout.flush();
}

void sendResult(const std::string& id, std::string_view result_json) {
    sendJson("{\"jsonrpc\":\"2.0\",\"id\":" + id + ",\"result\":" + std::string(result_json) + "}");
}

void publishDiagnostics(const std::string& uri, const std::vector<aurora::UiDiagnostic>& diagnostics) {
    std::string body = "{\"jsonrpc\":\"2.0\",\"method\":\"textDocument/publishDiagnostics\",\"params\":{\"uri\":\"" +
                       jsonEscape(uri) + "\",\"diagnostics\":[";
    for (std::size_t index = 0; index < diagnostics.size(); ++index) {
        if (index > 0) {
            body += ',';
        }
        const aurora::UiDiagnostic& diagnostic = diagnostics[index];
        const int line = std::max(0, diagnostic.line - 1);
        const int column = std::max(0, diagnostic.column - 1);
        body += "{\"range\":{\"start\":{\"line\":" + std::to_string(line) +
                ",\"character\":" + std::to_string(column) + "},\"end\":{\"line\":" +
                std::to_string(line) + ",\"character\":" + std::to_string(column + 1) +
                "}},\"severity\":" + (diagnostic.severity == "warning" ? "2" : "1") +
                ",\"source\":\"aurora\",\"message\":\"" + jsonEscape(diagnostic.message) + "\"}";
    }
    body += "]}}";
    sendJson(body);
}

constexpr std::string_view kZeroRange =
    R"({"start":{"line":0,"character":0},"end":{"line":0,"character":0}})";

void appendDocumentSymbol(std::string& output, const aurora::UiNode& node) {
    output += "{\"name\":\"" +
              jsonEscape(node.attribute("name", node.type)) +
              "\",\"detail\":\"" + jsonEscape(node.type) +
              "\",\"kind\":5,\"range\":" + std::string(kZeroRange) +
              ",\"selectionRange\":" + std::string(kZeroRange) + ",\"children\":[";
    for (std::size_t index = 0; index < node.children.size(); ++index) {
        if (index > 0) {
            output += ',';
        }
        appendDocumentSymbol(output, node.children[index]);
    }
    output += "]}";
}

std::string documentSymbols(std::string_view text) {
    const auto resource = aurora::UiResource::parse(text);
    if (!resource.has_value()) {
        return "[]";
    }
    std::string result = "[";
    appendDocumentSymbol(result, resource->root());
    result += "]";
    return result;
}

std::string hoverFor(std::string_view text) {
    const auto resource = aurora::UiResource::parse(text);
    if (!resource.has_value() || resource->root().type.empty()) {
        return "null";
    }
    const std::string value = "Aurora UI node `" + resource->root().type +
                              "`\n\nName: `" + resource->root().attribute("name", "") +
                              "`\n\nChildren: " +
                              std::to_string(resource->root().children.size());
    return "{\"contents\":{\"kind\":\"markdown\",\"value\":\"" + jsonEscape(value) + "\"}}";
}

std::string formattingEdits(std::string_view text) {
    const auto resource = aurora::UiResource::parse(text);
    if (!resource.has_value()) {
        return "null";
    }
    const std::string formatted = aurora::UiResource::serialize(resource->root());
    std::size_t line = 0;
    std::size_t last_line_length = 0;
    for (const char c : text) {
        if (c == '\n') {
            ++line;
            last_line_length = 0;
        } else {
            ++last_line_length;
        }
    }
    return "[{\"range\":{\"start\":{\"line\":0,\"character\":0},\"end\":{\"line\":" +
           std::to_string(line) + ",\"character\":" + std::to_string(last_line_length) +
           "}},\"newText\":\"" + jsonEscape(formatted) + "\"}]";
}

std::string definitionLocation(std::string_view uri) {
    return "{\"uri\":\"" + jsonEscape(uri) + "\",\"range\":" + std::string(kZeroRange) + "}";
}

std::string referencesFor(std::string_view uri) {
    return "[" + definitionLocation(uri) + "]";
}

std::string completionPrefix(std::string_view text, int line, int character) {
    if (line < 0 || character < 0) {
        return {};
    }
    std::size_t start = 0;
    for (int current = 0; current < line; ++current) {
        const std::size_t next = text.find('\n', start);
        if (next == std::string_view::npos) {
            return {};
        }
        start = next + 1;
    }
    const std::size_t end = std::min(text.size(), start + static_cast<std::size_t>(character));
    std::string_view line_text = text.substr(start, end - start);
    const std::size_t split = line_text.find_last_of(" \t=");
    if (split != std::string_view::npos) {
        line_text.remove_prefix(split + 1);
    }
    return std::string(line_text);
}

std::string_view attributeOwner(std::string_view text, int line, int character) {
    if (line < 0 || character < 0) return {};
    while (line-- > 0) {
        const auto next = text.find('\n');
        if (next == text.npos) return {};
        text.remove_prefix(next + 1);
    }
    auto before = text.substr(0, std::min(text.find('\n'), static_cast<std::size_t>(character)));
    const auto start = before.find_first_not_of(" \t");
    if (start == before.npos) return {};
    before.remove_prefix(start);
    const auto space = before.find_first_of(" \t");
    if (space == before.npos || before.substr(before.find_last_of(" \t") + 1).contains('=')) return {};
    return before.substr(0, space);
}

std::string attributeCompletionItems(const aurora::UiRegistry& registry, std::string_view type,
                                     const std::string& prefix) {
    std::string result = "[";
    bool first = true;
    for (const auto& entry : registry.attributes(type)) {
        const auto attribute = entry.first + "=";
        if (!prefix.empty() && !attribute.starts_with(prefix)) {
            continue;
        }
        if (!first) {
            result += ',';
        }
        first = false;
        result += "{\"label\":\"" + jsonEscape(attribute) + "\",\"kind\":14";
        if (auto* meta = registry.describe(type); meta && meta->properties.contains(entry.first)) {
            const auto& property = meta->properties.at(entry.first);
            std::string detail = property.category;
            if (property.mode == aurora::UiBindingMode::Read) detail += " (read)";
            if (property.mode == aurora::UiBindingMode::WriteBack) detail += " (two-way)";
            for (auto& option : property.choices) detail += " " + option;
            result += ",\"detail\":\"" + jsonEscape(detail) + "\",\"documentation\":\"" +
                      jsonEscape(property.description) + "\"";
        }
        result += "}";
    }
    result += "]";
    return result;
}

int extractInt(const std::string& body, std::string_view key) {
    const std::string needle = "\"" + std::string(key) + "\":";
    const std::size_t position = body.find(needle);
    if (position == std::string::npos) {
        return 0;
    }
    return std::atoi(body.c_str() + position + needle.size());
}
std::string completionItems(const aurora::UiRegistry& registry, const std::string& prefix) {
    std::string result = "[";
    bool first = true;
    for (const std::string& item : registry.completions()) {
        if (!prefix.empty() && !item.starts_with(prefix)) {
            continue;
        }
        if (!first) {
            result += ',';
        }
        first = false;
        result += "{\"label\":\"" + jsonEscape(item) + "\",\"kind\":14}";
    }
    result += "]";
    return result;
}

int runSelfTest() {
    const std::string valid = "panel name=root width=400 height=200\n";
    if (!aurora::UiLanguageService::diagnostics(valid).empty()) {
        return 1;
    }
    const std::string invalid = "bad width=nope\n";
    if (aurora::UiLanguageService::diagnostics(invalid).empty()) {
        return 2;
    }
    if (aurora::UiLanguageService::completions("lab").empty()) {
        return 3;
    }
    if (documentSymbols(valid).find("panel") == std::string::npos) {
        return 4;
    }
    if (formattingEdits(valid) == "null") {
        return 5;
    }
    if (hoverFor(valid) == "null") {
        return 6;
    }
    if (definitionLocation("file:///test.aurora.ui").find("file:///test.aurora.ui") == std::string::npos) {
        return 7;
    }
    if (referencesFor("file:///test.aurora.ui").front() != '[') {
        return 8;
    }
    return 0;
}

int runStdio(const aurora::UiRegistry& registry) {
#ifdef _WIN32
    // LSP uses explicit CRLF delimiters and UTF-8 byte lengths on the wire.
    if (_setmode(_fileno(stdin), _O_BINARY) == -1 ||
        _setmode(_fileno(stdout), _O_BINARY) == -1) {
        return 1;
    }
#endif
    std::unordered_map<std::string, std::string> documents;
    std::string line;
    while (std::getline(std::cin, line)) {
        if (!line.empty() && line.back() == '\r') {
            line.pop_back();
        }
        std::size_t content_length = 0;
        if (line.starts_with("Content-Length:")) {
            content_length = static_cast<std::size_t>(
                std::stoul(line.substr(std::string("Content-Length:").size())));
        }
        std::string header = line;
        while (std::getline(std::cin, header)) {
            if (!header.empty() && header.back() == '\r') {
                header.pop_back();
            }
            if (header.empty()) {
                break;
            }
        }
        if (content_length == 0) {
            continue;
        }
        std::string body(content_length, '\0');
        std::cin.read(body.data(), static_cast<std::streamsize>(content_length));
        if (std::cin.gcount() != static_cast<std::streamsize>(content_length)) {
            break;
        }
        const std::string method = extractString(body, "method");
        const std::string id = extractId(body);
        if (method == "initialize") {
            sendResult(id,
                       R"({"capabilities":{"textDocumentSync":1,"completionProvider":{"triggerCharacters":["="]},"hoverProvider":true,"documentSymbolProvider":true,"documentFormattingProvider":true,"definitionProvider":true,"referencesProvider":true},"serverInfo":{"name":"aurora-lsp","version":"0.3"}})");
        } else if (method == "initialized") {
            // no response
        } else if (method == "textDocument/didOpen" || method == "textDocument/didChange") {
            const std::string uri = extractString(body, "uri");
            const std::string text = extractString(body, "text");
            if (!uri.empty() && !text.empty()) {
                documents[uri] = text;
            }
            publishDiagnostics(uri, registry.diagnostics(text));
        } else if (method == "textDocument/hover") {
            const std::string uri = extractString(body, "uri");
            const auto found = documents.find(uri);
            sendResult(id, found == documents.end() ? "null" : hoverFor(found->second));
        } else if (method == "textDocument/documentSymbol") {
            const std::string uri = extractString(body, "uri");
            const auto found = documents.find(uri);
            sendResult(id, found == documents.end() ? "[]" : documentSymbols(found->second));
        } else if (method == "textDocument/formatting") {
            const std::string uri = extractString(body, "uri");
            const auto found = documents.find(uri);
            sendResult(id, found == documents.end() ? "null" : formattingEdits(found->second));
        } else if (method == "textDocument/definition") {
            const std::string uri = extractString(body, "uri");
            const auto found = documents.find(uri);
            sendResult(id, found == documents.end() ? "null" : definitionLocation(uri));
        } else if (method == "textDocument/references") {
            const std::string uri = extractString(body, "uri");
            const auto found = documents.find(uri);
            sendResult(id, found == documents.end() ? "[]" : referencesFor(uri));
        } else if (method == "textDocument/completion") {
            const std::string uri = extractString(body, "uri");
            const int cursor_line = extractInt(body, "line");
            const int cursor_character = extractInt(body, "character");
            const std::string prefix =
                documents.contains(uri)
                    ? completionPrefix(documents[uri], cursor_line, cursor_character)
                    : std::string{};
            const auto owner = documents.contains(uri)
                ? attributeOwner(documents[uri], cursor_line, cursor_character) : std::string_view{};
            sendResult(id, owner.empty() ? completionItems(registry, prefix)
                                         : attributeCompletionItems(registry, owner, prefix));
        } else if (method == "shutdown") {
            sendResult(id, "null");
        } else if (method == "exit") {
            return 0;
        } else if (!method.empty() && id != "null") {
            sendJson("{\"jsonrpc\":\"2.0\",\"id\":" + id +
                     ",\"error\":{\"code\":-32601,\"message\":\"method not found\"}}");
        }
    }
    return 0;
}

}  // namespace

int main(int argc, char** argv) {
    try {
        aurora::Application application("Aurora UI Language Server");
        auto registry = aurora::desktopRegistry();
        for (int index = 1; index < argc; ++index) {
            if (std::string_view(argv[index]) == "--schema-dir" && index + 1 < argc) {
                if (auto ok = registry.discoverSchemas(argv[++index]); !ok) throw std::runtime_error(ok.error().message);
                continue;
            }
            if (std::string_view(argv[index]) == "--self-test") {
                return runSelfTest();
            }
        }
        return runStdio(registry);
    } catch (const std::exception& error) {
        std::fprintf(stderr, "aurora_lsp: %s\n", error.what());
        return 2;
    }
}



