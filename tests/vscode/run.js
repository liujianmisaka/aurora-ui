const vscode = require("vscode");
const fs = require("node:fs");
const path = require("node:path");
const assert = require("node:assert/strict");

exports.run = async () => {
    const root = vscode.workspace.workspaceFolders[0].uri.fsPath;
    const log = message => fs.appendFileSync(path.join(root, "host.log"), message + "\n");
    const command = vscode.commands.executeCommand;
    const waitFor = async (predicate, message) => {
        for (let i = 0; i < 100; ++i) {
            if (await predicate()) return;
            await new Promise(resolve => setTimeout(resolve, 100));
        }
        throw new Error(message);
    };
    try {
        const extension = vscode.extensions.getExtension("aurora-ui.aurora-ui");
        assert(extension, "development extension");
        await extension.activate();
        log("VS Code " + vscode.version + " extension " + extension.packageJSON.version);
        for (const name of ["monitor","settings"]) {
            const file = path.join(root, name + ".aurora.ui");
            const doc = await vscode.workspace.openTextDocument(file);
            const editor = await vscode.window.showTextDocument(doc);
            assert.equal(doc.languageId, "aurora-ui");
            const pos = doc.positionAt(doc.getText().indexOf("percent=") + 3);
            const complete = async () => {
                const result = await command("vscode.executeCompletionItemProvider",doc.uri,pos);
                return result.items.some(item => item.label === "percent=");
            };
            const errors = () => vscode.languages.getDiagnostics(doc.uri).filter(d => d.source === "aurora");
            await waitFor(complete,"missing percent= in " + name);
            const index = doc.getText().indexOf("percent=") + 8;
            const expression = doc.getText().slice(index).match(/^\S+/)[0];
            const replace = async (old, value) => {
                const range = new vscode.Range(doc.positionAt(index),doc.positionAt(index + old.length));
                assert(await editor.edit(builder => builder.replace(range,value)));
                assert(await doc.save());
            };
            await replace(expression,"125");
            await waitFor(() => errors().some(d => d.message.includes("[0, 100]")), "range diagnostic");
            await replace("125","oops");
            await waitFor(() => errors().some(d => d.message.includes("numeric")), "numeric diagnostic");
            assert.equal(await command("aurora.validateForm"),false);
            assert.equal(await command("aurora.compile"),false);
            const output = file.replace(/\.aurora\.ui$/, ".auroraui");
            assert(!fs.existsSync(output));
            await replace("oops","72");
            await waitFor(() => errors().length === 0,"diagnostics did not clear");
            assert.equal(await command("aurora.restart"),true);
            await waitFor(complete,"restart lost metadata");
            assert.equal(await command("aurora.validateForm"),true);
            assert.equal(await command("aurora.compile"),true);
            assert(fs.statSync(output).size > 0);
            assert.equal(await command("aurora.preview",true),true);
            assert(fs.statSync(file+".preview.png").size > 0);
            log("PASS " + name + " completion, edit, save, diagnostics, repair, restart, compile, preview");
        }
        const config = vscode.workspace.getConfiguration("aurora");
        await config.update("resourceCompilerPath","./missing-compiler.exe",vscode.ConfigurationTarget.Workspace);
        assert.equal(await command("aurora.validateForm"),false);
        await config.update("resourceCompilerPath",undefined,vscode.ConfigurationTarget.Workspace);
        assert.equal(await command("aurora.validateForm"),true);
        log("PASS missing tool and recovery");
        log("HOST VERIFIED");
    } catch (error) {
        log(error.stack);
        throw error;
    }
};
