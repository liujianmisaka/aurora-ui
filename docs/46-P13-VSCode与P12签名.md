# 46 · P13 VS Code 扩展与 P12 发布签名工具

## 1. VS Code 扩展

位置：[editors/vscode](../editors/vscode)

- 无第三方依赖（不依赖 `vscode-languageclient`）；
- 自实现 JSON-RPC/Content-Length LSP 客户端；
- 接入 `aurora_lsp`：
  - diagnostics；
  - completion；
  - hover；
  - formatting；
- 命令：
  - `Aurora: Preview Current Form`；
  - `Aurora: Compile Current Form`；
- 工具路径自动搜索 `build/msvc-release/bin`，也可通过设置覆盖；
- `node --check` 与 JSON 配置校验通过。

### 本地验证

```powershell
node --check editors/vscode/extension.js
node -e "JSON.parse(require('fs').readFileSync('editors/vscode/package.json'))"
```

> 真实 VS Code Extension Host 验证需要安装 VS Code，当前仓库只做静态校验。

## 2. P12 发布签名工具

新增 [`scripts/sign-artifacts.ps1`](../scripts/sign-artifacts.ps1)：

- 支持 PFX + 密码或证书存储 thumbprint；
- SHA256 文件摘要 + RFC3161 时间戳；
- 自动查找 Windows SDK `signtool.exe`；
- 签名后 `signtool verify /pa /all` 验证；
- 适用于 portable EXE/ZIP 或安装器。

### 仍需外部条件

- 可信代码签名证书（PFX 或 thumbprint）；
- 可访问时间戳服务器；
- 干净 Windows 10/11 VM 安装验证；
- Narrator/NVDA 人工验收；
- 1.0 版本/API/ABI 签字。

这些是 **P12 发布签字项**，没有证书/人工环境无法由代码闭环。
