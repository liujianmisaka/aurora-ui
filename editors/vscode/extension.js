// Aurora UI VS Code extension: dependency-free LSP client for aurora_lsp plus
// preview/compile commands for .aurora.ui resources.
const vscode = require("vscode");
const cp = require("child_process");
const fs = require("fs");
const path = require("path");

let outputChannel;
let diagnostics;
let client;

function workspaceRoot() {
    const folder = vscode.workspace.workspaceFolders && vscode.workspace.workspaceFolders[0];
    return folder ? folder.uri.fsPath : process.cwd();
}

function resolveExecutable(configKey, name) {
    const configured = vscode.workspace.getConfiguration("aurora").get(configKey, "");
    if (configured && fs.existsSync(configured)) {
        return configured;
    }
    const candidates = [
        path.join(workspaceRoot(), "build", "msvc-release", "bin", name),
        path.join(workspaceRoot(), "build", "msvc", "bin", name),
        name
    ];
    for (const candidate of candidates) {
        if (candidate === name || fs.existsSync(candidate)) {
            return candidate;
        }
    }
    return name;
}

class LspClient {
    constructor(executable) {
        this.executable = executable;
        this.nextId = 1;
        this.pending = new Map();
        this.buffer = Buffer.alloc(0);
        this.process = null;
        this.ready = false;
        this.onDiagnostics = null;
        this.onError = null;
    }

    async start() {
        this.process = cp.spawn(this.executable, [], {
            stdio: ["pipe", "pipe", "pipe"],
            windowsHide: true
        });
        this.process.stdout.on("data", (chunk) => this.onData(chunk));
        this.process.stderr.on("data", (chunk) => {
            if (outputChannel) {
                outputChannel.append(chunk.toString());
            }
        });
        this.process.on("error", (error) => {
            if (this.onError) {
                this.onError(error);
            }
        });
        this.process.on("exit", () => {
            this.ready = false;
            for (const [, pending] of this.pending) {
                pending.reject(new Error("aurora_lsp exited"));
            }
            this.pending.clear();
        });
        await this.request("initialize", {
            processId: process.pid,
            rootUri: vscode.Uri.file(workspaceRoot()).toString(),
            capabilities: {
                textDocument: {
                    synchronization: { didSave: false },
                    completion: { completionItem: { snippetSupport: false } },
                    hover: { contentFormat: ["markdown", "plaintext"] },
                    documentSymbol: {},
                    formatting: {}
                }
            }
        });
        this.notify("initialized", {});
        this.ready = true;
    }

    stop() {
        if (this.process && !this.process.killed) {
            this.notify("shutdown", {});
            this.notify("exit", {});
            this.process.kill();
        }
        this.process = null;
        this.ready = false;
    }

    send(json) {
        if (!this.process || !this.process.stdin.writable) {
            return;
        }
        const body = Buffer.from(JSON.stringify(json), "utf8");
        this.process.stdin.write(`Content-Length: ${body.length}\r\n\r\n`);
        this.process.stdin.write(body);
    }

    notify(method, params) {
        this.send({ jsonrpc: "2.0", method, params });
    }

    request(method, params) {
        const id = this.nextId++;
        return new Promise((resolve, reject) => {
            this.pending.set(id, { resolve, reject });
            this.send({ jsonrpc: "2.0", id, method, params });
        });
    }

    onData(chunk) {
        this.buffer = Buffer.concat([this.buffer, chunk]);
        for (;;) {
            const headerEnd = this.buffer.indexOf("\r\n\r\n");
            if (headerEnd < 0) {
                return;
            }
            const header = this.buffer.slice(0, headerEnd).toString("utf8");
            const match = /Content-Length:\s*(\d+)/i.exec(header);
            if (!match) {
                this.buffer = this.buffer.slice(headerEnd + 4);
                continue;
            }
            const length = Number(match[1]);
            if (this.buffer.length < headerEnd + 4 + length) {
                return;
            }
            const body = this.buffer.slice(headerEnd + 4, headerEnd + 4 + length).toString("utf8");
            this.buffer = this.buffer.slice(headerEnd + 4 + length);
            let message;
            try {
                message = JSON.parse(body);
            } catch (error) {
                continue;
            }
            this.dispatch(message);
        }
    }

    dispatch(message) {
        if (Object.prototype.hasOwnProperty.call(message, "id") && !message.method) {
            const pending = this.pending.get(message.id);
            if (!pending) {
                return;
            }
            this.pending.delete(message.id);
            if (message.error) {
                pending.reject(new Error(message.error.message || "LSP error"));
            } else {
                pending.resolve(message.result);
            }
            return;
        }
        if (message.method === "textDocument/publishDiagnostics" && message.params && this.onDiagnostics) {
            this.onDiagnostics(message.params);
        }
    }
}

function publishDiagnostics(params) {
    if (!diagnostics) {
        return;
    }
    const uri = vscode.Uri.parse(params.uri);
    const items = (params.diagnostics || []).map((entry) => {
        const range = new vscode.Range(
            entry.range.start.line,
            entry.range.start.character,
            entry.range.end.line,
            entry.range.end.character
        );
        const severity = entry.severity === 2
            ? vscode.DiagnosticSeverity.Warning
            : vscode.DiagnosticSeverity.Error;
        const item = new vscode.Diagnostic(range, entry.message || "Aurora UI diagnostic", severity);
        item.source = "aurora";
        return item;
    });
    diagnostics.set(uri, items);
}

function documentParams(document) {
    return { textDocument: { uri: document.uri.toString() } };
}

function completionProvider() {
    return {
        async provideCompletionItems(document, position) {
            if (!client || !client.ready) {
                return undefined;
            }
            const result = await client.request("textDocument/completion", {
                ...documentParams(document),
                position: { line: position.line, character: position.character }
            });
            if (!Array.isArray(result)) {
                return undefined;
            }
            return result.map((entry) => new vscode.CompletionItem(
                entry.label,
                entry.kind === 14 ? vscode.CompletionItemKind.Keyword : vscode.CompletionItemKind.Text
            ));
        }
    };
}

function hoverProvider() {
    return {
        async provideHover(document, position) {
            if (!client || !client.ready) {
                return undefined;
            }
            const result = await client.request("textDocument/hover", {
                ...documentParams(document),
                position: { line: position.line, character: position.character }
            });
            if (!result || !result.contents) {
                return undefined;
            }
            const value = typeof result.contents === "string"
                ? result.contents
                : result.contents.value || "";
            return new vscode.Hover(new vscode.MarkdownString(value));
        }
    };
}

function formattingProvider() {
    return {
        async provideDocumentFormattingEdits(document) {
            if (!client || !client.ready) {
                return undefined;
            }
            const result = await client.request("textDocument/formatting", {
                ...documentParams(document),
                options: { tabSize: 2, insertSpaces: true }
            });
            if (!Array.isArray(result)) {
                return undefined;
            }
            return result.map((edit) => new vscode.TextEdit(
                new vscode.Range(
                    edit.range.start.line,
                    edit.range.start.character,
                    edit.range.end.line,
                    edit.range.end.character
                ),
                edit.newText
            ));
        }
    };
}

function runTool(executable, args) {
    const child = cp.spawn(executable, args, {
        cwd: workspaceRoot(),
        windowsHide: false
    });
    child.on("error", (error) => vscode.window.showErrorMessage(`Aurora: ${error.message}`));
    return child;
}

function activeDocument() {
    const editor = vscode.window.activeTextEditor;
    if (!editor || editor.document.languageId !== "aurora-ui") {
        vscode.window.showWarningMessage("Aurora: open an .aurora.ui file first");
        return null;
    }
    return editor.document;
}

async function startClient() {
    const executable = resolveExecutable("lsp.path", "aurora_lsp.exe");
    client = new LspClient(executable);
    client.onDiagnostics = publishDiagnostics;
    client.onError = (error) => {
        outputChannel.appendLine(`aurora_lsp error: ${error.message}`);
        vscode.window.showErrorMessage(`Aurora LSP failed to start: ${error.message}`);
    };
    try {
        await client.start();
        outputChannel.appendLine(`aurora_lsp started: ${executable}`);
    } catch (error) {
        outputChannel.appendLine(`aurora_lsp initialize failed: ${error.message}`);
        vscode.window.showErrorMessage(`Aurora LSP initialize failed: ${error.message}`);
    }
}

function activate(context) {
    outputChannel = vscode.window.createOutputChannel("Aurora UI");
    diagnostics = vscode.languages.createDiagnosticCollection("aurora-ui");
    context.subscriptions.push(outputChannel, diagnostics);

    startClient().then(() => {
        for (const document of vscode.workspace.textDocuments) {
            if (document.languageId === "aurora-ui" && client && client.ready) {
                client.notify("textDocument/didOpen", {
                    textDocument: {
                        uri: document.uri.toString(),
                        languageId: document.languageId,
                        version: document.version,
                        text: document.getText()
                    }
                });
            }
        }
    });

    context.subscriptions.push(
        vscode.languages.registerCompletionItemProvider("aurora-ui", completionProvider(), "=", " "),
        vscode.languages.registerHoverProvider("aurora-ui", hoverProvider()),
        vscode.languages.registerDocumentFormattingEditProvider("aurora-ui", formattingProvider())
    );

    context.subscriptions.push(vscode.workspace.onDidOpenTextDocument((document) => {
        if (document.languageId !== "aurora-ui" || !client || !client.ready) {
            return;
        }
        client.notify("textDocument/didOpen", {
            textDocument: {
                uri: document.uri.toString(),
                languageId: document.languageId,
                version: document.version,
                text: document.getText()
            }
        });
    }));

    context.subscriptions.push(vscode.workspace.onDidChangeTextDocument((event) => {
        if (event.document.languageId !== "aurora-ui" || !client || !client.ready) {
            return;
        }
        client.notify("textDocument/didChange", {
            textDocument: {
                uri: event.document.uri.toString(),
                version: event.document.version
            },
            contentChanges: [{ text: event.document.getText() }]
        });
    }));

    context.subscriptions.push(vscode.commands.registerCommand("aurora.preview", () => {
        const document = activeDocument();
        if (!document) {
            return;
        }
        const executable = resolveExecutable("designerPreview.path", "designer_preview.exe");
        outputChannel.appendLine(`Aurora preview: ${executable} --form ${document.fileName}`);
        runTool(executable, ["--form", document.fileName]);
    }));

    context.subscriptions.push(vscode.commands.registerCommand("aurora.compile", () => {
        const document = activeDocument();
        if (!document) {
            return;
        }
        const executable = resolveExecutable("resourceCompiler.path", "resource_compiler.exe");
        const output = document.fileName.replace(/\.aurora\.ui$/i, ".auroraui");
        outputChannel.appendLine(`Aurora compile: ${document.fileName} -> ${output}`);
        const child = runTool(executable, [document.fileName, output]);
        child.on("exit", (code) => {
            if (code === 0) {
                vscode.window.showInformationMessage(`Aurora: compiled ${path.basename(output)}`);
            } else {
                vscode.window.showErrorMessage(`Aurora compile failed (exit ${code})`);
            }
        });
    }));
}

function deactivate() {
    if (client) {
        client.stop();
    }
}

module.exports = { activate, deactivate };
