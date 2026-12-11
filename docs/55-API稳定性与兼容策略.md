# 55 · API 稳定性与兼容策略

> P17 库生产化契约。目标：让消费者知道哪些 API 可以依赖，哪些会变，变更如何被发现。

## 1. 稳定性分级

| 级别 | 范围 | 承诺 |
|---|---|---|
| **Stable** | `aurora.core`、`aurora.ui`、`aurora.abi` 的公开 API | 0.6.x 内保持源码兼容；破坏性变更需 MAJOR |
| **Preview** | `aurora.network` / `aurora.data` / `aurora.media` / `aurora.com` / `aurora.webview` | 可能随 MINOR 调整；文档标注 Preview |
| **Internal** | `aurora:internal`、`detail` 命名空间、未导出符号、`.cpp` 实现 | 不承诺；消费者不得使用 |
| **Experimental** | `AURORA_BUILD_SHARED=ON` 的 C++ module DLL | 不承诺跨 DLL ABI；0.6.0 只支持静态库 |

## 2. 版本策略

- `MAJOR.MINOR.PATCH`；
- MAJOR：Stable 源码不兼容；
- MINOR：新增 API / 可兼容行为调整；
- PATCH：修复，不改变 API；
- `AuroraConfigVersion.cmake` 使用 `SameMinorVersion`，与“同 MINOR 源码兼容”一致。

## 3. C ABI

`aurora.abi` 是独立稳定边界：

- C linkage；
- 显式导出；
- `aurora_abi_version()` / `aurora_abi_compatible()`；
- 新增符号递增 ABI 版本；
- 删除/改变布局属于破坏性变更；
- C ABI consumer 在 CI 中验证。

## 4. 公共 API 基线

`scripts/api-baseline.ps1` 记录：

- 公共 module 文件清单与 SHA-256；
- 导出的 module 名称；
- `aurora.abi` 源文件哈希；
- 稳定 C ABI 函数签名。

`library-gate.ps1` 默认校验基线。任何公共 module 改动都会失败，直到：

```powershell
.\scripts\api-baseline.ps1 -Update
```

并人工评审 diff。基线文件：`cmake/api-baseline.txt`。

## 5. 废弃策略

- 先文档标注 `deprecated`，保留至少一个 MINOR；
- 下一个 MAJOR 才删除；
- C ABI 只增不减，删除需新 ABI 版本；
- 内部 API 不提供废弃期。

## 6. 消费者边界

- 只通过 `import aurora;`、`import aurora.<component>;`、`import aurora.abi;` 使用；
- 不得 `import :internal`；
- 不得依赖 `src/internal.ixx` 中的类型；
- 不得依赖安装目录的 `.cpp` 或私有实现。

## 7. shared DLL

- `AURORA_BUILD_SHARED=ON` 仅用于开发和 facade/ABI 实验；
- 0.6.0 发布包只包含静态库；
- 完整 UI C++ module 跨 DLL 导出不是 P17 目标；
- 如有需要，后续以显式 `__declspec` 导出层重新设计。

## 8. 变更检查清单

- [ ] 公共 module 是否变化？
- [ ] 是否更新 `api-baseline.txt`？
- [ ] 是否新增/删除 C ABI 符号？
- [ ] 是否影响 Stable 源码兼容？
- [ ] 是否更新 changelog / 迁移说明？
- [ ] consumer 矩阵是否通过？

