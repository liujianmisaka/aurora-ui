const vscode = require('vscode');
const { execFile } = require('child_process');

function validateDocument(document) {
    if (document.languageId !== 'aurora-ui') {
        return;
    }
    const compiler = vscode.workspace
        .getConfiguration('aurora')
        .get('resourceCompilerPath', 'resource_compiler');
    if (!compiler) {
        return;
    }
    const args = ['--validate', document.uri.fsPath];
    const schemas = vscode.workspace.getConfiguration('aurora').get('schemaDirectory', '');
    if (schemas) args.push('--schema-dir', schemas);
    execFile(compiler, args, { timeout: 10000 }, (error, stdout, stderr) => {
        if (error) {
            const message = (stderr || stdout || error.message).toString().trim();
            vscode.window.showErrorMessage(`Aurora UI: ${message}`);
        }
    });
}

function activate(context) {
    context.subscriptions.push(
        vscode.workspace.onDidSaveTextDocument(validateDocument)
    );
    context.subscriptions.push(
        vscode.commands.registerCommand('aurora.validateForm', () => {
            const editor = vscode.window.activeTextEditor;
            if (editor) {
                validateDocument(editor.document);
            }
        })
    );
}

function deactivate() {}

module.exports = { activate, deactivate };
