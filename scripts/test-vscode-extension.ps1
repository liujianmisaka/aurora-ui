# Static validation for the Aurora UI VS Code extension (no VS Code required).
param(
    [string]$ExtensionDir = "editors/vscode"
)

$ErrorActionPreference = "Stop"
$root = Split-Path -Parent (Split-Path -Parent $MyInvocation.MyCommand.Path)
Set-Location $root
if (-not (Get-Command node -ErrorAction SilentlyContinue)) {
    throw "node is required for extension validation"
}
$dir = Join-Path $root $ExtensionDir
foreach ($file in @("package.json", "language-configuration.json", "extension.js")) {
    if (-not (Test-Path (Join-Path $dir $file))) {
        throw "missing extension file: $file"
    }
}
node --check (Join-Path $dir "extension.js")
if ($LASTEXITCODE -ne 0) { throw "extension.js syntax check failed" }
node -e @"
const fs = require('fs');
const path = require('path');
const dir = process.argv[1];
const pkg = JSON.parse(fs.readFileSync(path.join(dir, 'package.json'), 'utf8'));
JSON.parse(fs.readFileSync(path.join(dir, 'language-configuration.json'), 'utf8'));
if (!pkg.contributes || !pkg.contributes.languages || !pkg.contributes.commands) {
    throw new Error('package.json contributions incomplete');
}
const commands = pkg.contributes.commands.map(c => c.command);
if (!commands.includes('aurora.preview') || !commands.includes('aurora.compile')) {
    throw new Error('missing aurora.preview/aurora.compile');
}
for (const id of ['aurora.validateForm', 'aurora.design', 'aurora.restart']) {
    if (!commands.includes(id)) throw new Error('missing command ' + id);
}
const props = pkg.contributes.configuration.properties;
for (const setting of ['schemaDirectory','toolsDirectory','resourceCompilerPath','designerEditor.path']) {
    if (!props['aurora.' + setting]) throw new Error('missing setting ' + setting);
}
console.log('vscode extension static check ok');
"@ $dir
if ($LASTEXITCODE -ne 0) { throw "extension static check failed" }
