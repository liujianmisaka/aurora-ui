# Aurora UI VS Code extension

Dependency-free VS Code extension for Aurora UI `.aurora.ui` resources.

## Features

- language registration (`aurora-ui`);
- `aurora_lsp` JSON-RPC client:
  - diagnostics;
  - completion (node types + attribute context);
  - hover;
  - formatting;
- commands:
  - `Aurora: Preview Current Form` → `designer_preview.exe --form <file>`;
  - `Aurora: Compile Current Form` → `resource_compiler.exe <file> <file>.auroraui`.

## Setup

1. Build Aurora UI (Release recommended):

```powershell
cmake --preset msvc-release
cmake --build --preset msvc-release --target aurora_lsp designer_preview resource_compiler
```

2. Open this folder (`editors/vscode`) in VS Code.
3. Press `F5` to launch an Extension Development Host, or package it:

```powershell
npm install -g @vscode/vsce
vsce package
```

4. Open a `.aurora.ui` file.

The extension auto-detects tools under:

```text
<workspace>/build/msvc-release/bin/
<workspace>/build/msvc/bin/
```

or configure:

```json
{
  "aurora.lsp.path": "C:/path/to/aurora_lsp.exe",
  "aurora.designerPreview.path": "C:/path/to/designer_preview.exe",
  "aurora.resourceCompiler.path": "C:/path/to/resource_compiler.exe"
}
```

## Limitations

- No semantic colors or go-to-definition in the editor client yet;
- preview/compile tools must be built separately;
- extension is a source tree component, not published to the Marketplace.
