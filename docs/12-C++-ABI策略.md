# 12 · C++ API 与 ABI 发布策略

Aurora 同时提供两条边界：

| 边界 | 稳定性 | 适用场景 |
|---|---|---|
| `aurora.abi`（C ABI） | **稳定** | DLL 探测、版本查询、跨语言/跨工具链的最小契约 |
| `aurora`（C++ modules） | **源码级稳定策略** | 使用同一 MSVC/Windows SDK/模块构建环境的 C++ 消费者 |
| `aurora.dll`（C++ shared） | **实验性** | 内部集成；不承诺跨编译器/跨版本二进制兼容 |

## 1. C ABI（稳定）

`export module aurora.abi;` 是独立模块，不依赖 C++ 实现模块：

- C linkage + `aurora_abi.def` 显式导出；
- `aurora_abi_version()` / `aurora_abi_info()` / `aurora_abi_compatible()`；
- `aurora_abi_product_version()` 返回 `MAJOR/MINOR/PATCH/ABI`；
- 新增符号只追加，不改变已有结构布局；ABI 变更递增 `kAbiVersion`；
- static/shared consumer 在 CI 中验证。

## 2. C++ API（源码级）

- `kCxxApiVersion` = `MAJOR*10000 + MINOR*100 + PATCH`，当前 `400`（0.4.0）；
- 同一 `MINOR` 内尽量保持源码兼容；`MAJOR` 允许破坏性变更；
- 消费者必须使用**同一 MSVC 工具集、同一 Windows SDK、同一 C++ 标准级别**重建；
- 不承诺跨编译器、跨 STL、跨 `import std` 实现的 BMI 兼容；
- 所有公共声明位于 module partitions；消费者只 `import aurora;`。

## 3. shared DLL（实验性）

- `AURORA_BUILD_SHARED=ON` 构建 `aurora.dll`；
- 符号通过 `WINDOWS_EXPORT_ALL_SYMBOLS`/显式导出处理，但 C++ module 的 BMI 与实现版本必须匹配；
- 生产环境优先静态库；需要稳定二进制边界时只使用 `aurora.abi`。

## 4. 发布检查清单

```text
[ ] Debug ctest 8/8
[ ] Release ctest 8/8
[ ] aurora_module_layers 通过
[ ] install + static consumer 通过
[ ] shared consumer 通过
[ ] CPack ZIP 生成
[ ] 更新 kCxxApiVersion / kAbiVersion（如有 ABI 变更）
```

> 结论：**C ABI 稳定；C++ module API 是源码兼容策略，不是跨编译器二进制 ABI。** 这是 Windows + C++23 modules 的现实边界，不应在发布说明中混淆。
