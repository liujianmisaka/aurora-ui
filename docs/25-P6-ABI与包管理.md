# 25 · P6 ABI 与包管理策略

## 1. C++ module ABI 边界

- 源码兼容：`import aurora;` 的 C++23 module 接口；同一 MSVC 工具集 + 同一 `import std` 配置下可重建。
- 稳定边界：`aurora.abi` 模块提供 C ABI（见 [docs/12](12-C++-ABI策略.md)）；跨编译器/跨版本交付优先使用 C ABI。
- 静态库是默认交付；shared DLL 通过 `WINDOWS_EXPORT_ALL_SYMBOLS` 导出，但仍不承诺跨编译器 C++ ABI。

## 2. 版本与包

- CMake 包：`find_package(Aurora CONFIG REQUIRED)`，导入目标 `Aurora::aurora`、`Aurora::aurora_abi`。
- 版本：`Aurora_VERSION` 由 `AuroraConfigVersion.cmake` 提供；当前 `0.5.0`。
- 包格式：
  - portable ZIP：`aurora-ui-<version>-win64.zip`
  - MSIX：`aurora-ui-gallery-<version>.msix`（full-trust desktop）
- 安装清单：`install-manifest.json`（`scripts/install.ps1` 生成），`scripts/uninstall.ps1` 按清单移除。

## 3. 依赖策略

| 依赖 | 策略 |
|---|---|
| MSVC runtime | 由消费端工具链提供；安装包不复制 VC runtime |
| WebView2 | 可选；Runtime 由系统/安装器提供，Loader DLL 随包复制 |
| winsqlite3 | Windows 10+ 系统组件；`SqliteDatabase` 动态加载 |
| MCI/MCIWnd | Windows 系统组件；音频/视频播放 |
| WinHTTP | Windows 系统组件；HTTP 客户端 |

## 4. 兼容性检查清单

- [ ] 同一工具集 Debug/Release 构建通过；
- [ ] `aurora_module_layers` gate 通过；
- [ ] static/shared consumer 通过；
- [ ] `ctest` 17/17；
- [ ] MSIX 包可在干净 Windows 10/11 安装；
- [ ] 跨工具集升级需重新编译消费端。


