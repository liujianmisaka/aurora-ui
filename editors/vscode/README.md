# Aurora UI for VS Code

Use this extension alone in a trusted workspace. It includes the snippets and grammar from `tools/vscode-aurora`. Disable that older extension before switching. Existing `aurora.validateForm` commands, `aurora.schemaDirectory` and `aurora.resourceCompilerPath` continue to work. Compiled `.auroraui` files are binary. Edit the `.aurora.ui` sources.

For a tools ZIP opened at the kit root, build either device sample first. Add these workspace settings.

```json
{
  "aurora.toolsDirectory": "bin",
  "aurora.schemaDirectory": "out/monitor/schema"
}
```

For a source build use `build/msvc-release/bin`. A per-tool setting (`aurora.lsp.path`, `aurora.designerPreview.path`, `aurora.designerEditor.path` or `aurora.resourceCompiler.path`) takes precedence. An invalid override reports the attempted path. Clear it or select a valid executable. Use one workspace folder per configuration.

Open a form to get diagnostics, completion, hover and formatting. Save validates using the configured compiler. **Validate Form**, **Preview Current Form**, **Open Designer** and **Compile Current Form** use the same schema directory. Compilation validates before writing the binary. **Restart Language Server** reloads metadata after rebuilding. Designer tools use placeholder controls. The application links the actual control factory.

For local development use `code --extensionDevelopmentPath="$PWD/editors/vscode" .`. No npm dependencies are required. The archive contains the extension source. It has not been published to the Marketplace.
