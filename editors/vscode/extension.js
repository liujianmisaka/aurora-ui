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

function toolArguments() {
    const configured = vscode.workspace.getConfiguration("aurora").get("schemaDirectory", "");
    if (!configured) return [];
    const folder = path.resolve(workspaceRoot(), configured);
    if (!fs.existsSync(folder) || !fs.statSync(folder).isDirectory() ||
        !fs.readdirSync(folder).some(entry => entry.endsWith(".aurora.schema"))) {
        throw new Error("Generate .aurora.schema files in " + folder + " or fix aurora.schemaDirectory");
    }
    return ["--schema-dir", folder];
}

function resolveExecutable(configKey, name) {
    const config = vscode.workspace.getConfiguration("aurora");
    const legacy = configKey === "resourceCompiler.path" && config.get("resourceCompilerPath", "");
    const configured = config.get(configKey, "") || legacy;
    const folder = config.get("toolsDirectory", "");
    const search = (process.env.PATH || "").split(path.delimiter).filter(Boolean);
    const candidates = [];
    if (configured) {
        candidates.push(path.resolve(workspaceRoot(), configured));
        if (path.basename(configured) === configured) {
            const file = path.extname(configured) ? configured : configured + ".exe";
            candidates.push(...search.map(dir => path.join(dir, file)));
        }
    } else if (folder) {
        candidates.push(path.resolve(workspaceRoot(), folder, name));
    } else {
        for (const build of ["msvc-release","msvc"]) {
            candidates.push(path.join(workspaceRoot(), "build", build, "bin", name));
        }
        candidates.push(path.resolve(__dirname, "../bin", name), ...search.map(dir => path.join(dir, name)));
    }
    const exe = candidates.find(file => fs.existsSync(file) && fs.statSync(file).isFile());
    if (!exe) throw new Error("Missing " + name + " at " + candidates.join(", ") +
        ". Set aurora.toolsDirectory or aurora." + configKey + " and restart Aurora.");
    return exe;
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
        this.process = cp.spawn(this.executable, toolArguments(), {
            stdio: ["pipe", "pipe", "pipe"],
            windowsHide: true
        });
        this.process.stdout.on("data", (chunk) => this.onData(chunk));
        this.process.stdin.on("error", error => outputChannel.appendLine(error.message));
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
        this.process.on("close", () => {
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
            const timeout = setTimeout(() => {
                this.pending.delete(id);
                reject(new Error("Timeout waiting for " + method));
            }, 10000);
            this.pending.set(id, {
                resolve: value => { clearTimeout(timeout); resolve(value); },
                reject: error => { clearTimeout(timeout); reject(error); }
            });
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

function runTool(key, name, args) {
    const exe = resolveExecutable(key, name);
    const options = [...args, ...toolArguments()];
    outputChannel.appendLine(exe + " " + options.join(" "));
    return new Promise((resolve, reject) => {
        const proc = cp.spawn(exe, options, {cwd: workspaceRoot(), windowsHide: true});
        let errors = "";
        proc.stdout.on("data", data => outputChannel.append(data.toString()));
        proc.stderr.on("data", data => { errors += data.toString(); });
        proc.on("error", reject);
        proc.on("close", code => {
            if (code === 0) resolve(true);
            else reject(new Error(name + " exited " + code + " " + errors.trim()));
        });
    });
}

function report(error) {
    outputChannel.appendLine(error.message);
    vscode.window.showErrorMessage("Aurora UI " + error.message);
    return false;
}

function validate(document) {
    return runTool("resourceCompiler.path", "resource_compiler.exe", ["--validate", document.fileName]);
}

async function invoke(command, previewImage = false) {
    const doc = activeDocument();
    if (!doc || !doc.fileName.toLowerCase().endsWith(".aurora.ui")) return false;
    try {
        if (doc.isDirty && !(await doc.save())) return false;
        const file = doc.fileName;
        if (command === "validateForm") return await validate(doc);
        if (command === "compile") {
            await validate(doc);
            return await runTool("resourceCompiler.path", "resource_compiler.exe",
                [file, file.replace(/\.aurora\.ui$/i, ".auroraui")]);
        }
        const args = ["--form", file];
        if (command === "design") return await runTool("designerEditor.path", "designer_editor.exe", args);
        if (previewImage === true) args.push("--screenshot", file + ".preview.png");
        return await runTool("designerPreview.path", "designer_preview.exe", args);
    } catch (error) { return report(error); }
}

function activeDocument() {
    const editor = vscode.window.activeTextEditor;
    if (!editor || editor.document.languageId !== "aurora-ui") {
        vscode.window.showWarningMessage("Aurora: open an .aurora.ui file first");
        return null;
    }
    return editor.document;
}

function openDocument(document) {
    if (document.languageId === "aurora-ui" && client && client.ready) {
        client.notify("textDocument/didOpen", {
            textDocument: {uri: document.uri.toString(), languageId: document.languageId,
                           version: document.version, text: document.getText()}
        });
    }
}

async function startClient() {
    if (client) client.stop();
    diagnostics.clear();
    let instance;
    try {
        const executable = resolveExecutable("lsp.path", "aurora_lsp.exe");
        instance = new LspClient(executable);
        client = instance;
        instance.onDiagnostics = params => {
            if (client === instance) publishDiagnostics(params);
        };
        instance.onError = error => outputChannel.appendLine(error.message);
        await instance.start();
        if (instance !== client) return false;
        outputChannel.appendLine("Started " + executable);
        for (const document of vscode.workspace.textDocuments) openDocument(document);
        return true;
    } catch (error) {
        if (instance !== client && instance) return false;
        if (instance) instance.stop();
        client = null;
        return report(error);
    }
}

function activate(context) {
    outputChannel = vscode.window.createOutputChannel("Aurora UI");
    diagnostics = vscode.languages.createDiagnosticCollection("aurora-ui");
    context.subscriptions.push(outputChannel, diagnostics);
    context.subscriptions.push(vscode.commands.registerCommand("aurora.restart", startClient));
    context.subscriptions.push(vscode.workspace.onDidChangeConfiguration(event => {
        if (event.affectsConfiguration("aurora")) void startClient();
    }));
    context.subscriptions.push(vscode.workspace.onDidSaveTextDocument(doc => {
        if (doc.languageId === "aurora-ui" && doc.uri.scheme === "file") validate(doc).catch(report);
    }));
    for (const command of ["preview", "compile", "design", "validateForm"]) {
        context.subscriptions.push(vscode.commands.registerCommand("aurora." + command, arg => invoke(command, arg)));
    }

    context.subscriptions.push(
        vscode.languages.registerCompletionItemProvider("aurora-ui", completionProvider(), "=", " "),
        vscode.languages.registerHoverProvider("aurora-ui", hoverProvider()),
        vscode.languages.registerDocumentFormattingEditProvider("aurora-ui", formattingProvider())
    );

    context.subscriptions.push(vscode.workspace.onDidOpenTextDocument(openDocument));
    context.subscriptions.push(vscode.workspace.onDidCloseTextDocument(doc => {
        if (doc.languageId !== "aurora-ui") return;
        diagnostics.delete(doc.uri);
        if (client && client.ready) client.notify("textDocument/didClose", documentParams(doc));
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

    return startClient();
}

function deactivate() {
    if (client) {
        client.stop();
    }
}

module.exports = { activate, deactivate };
