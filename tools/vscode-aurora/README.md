# Aurora UI VS Code Tools

Provides `.aurora.ui` syntax highlighting, snippets and a starter form snippet.

## Install (development)

```powershell
Copy-Item tools/vscode-aurora "$env:USERPROFILE\.vscode\extensions\aurora-ui-tools-0.1.0" -Recurse
```

Reload VS Code, then create a `.aurora.ui` file and type `aurora-form`.

## Notes

- This is a lightweight extension manifest; it does not ship a language server yet.
- `.aurora.ui` is parsed by `aurora:resources` at runtime; `resource_compiler` validates/compiles it.
- Task templates for building an Aurora app are in `templates/hello`.
