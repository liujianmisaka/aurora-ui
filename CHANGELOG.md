# Changelog

## 1.0.0-rc.1 — P17 库生产化

### Added

- 公共 API baseline（`cmake/api-baseline.txt`、`scripts/api-baseline.ps1`）；
- `find_package(Aurora CONFIG COMPONENTS ...)` 组件查询；
- `consumer_minimal` / `consumer_components` / `consumer_abi`；
- `scripts/library-gate.ps1` 与 `msvc-library` preset；
- `docs/54` P17 计划、`docs/55` API 策略、`docs/56` 支持矩阵、`docs/57` 验收；
- 安装包 LICENSE。

### Changed

- 版本从 `0.5.0` 进入 `1.0.0-rc.1`；
- 库定位文档重写：README、docs/07、docs/09；
- 应用/实验示例移入 `samples/`；
- 历史 P0–P17 阶段文档归档到 `docs/archive/`；
- CI 改为 library-gate。

### Removed

- 根目录生成产物：`dist-*`、`gcm.cache`、`compile_commands.json`；
- 库构建/发布链路中的 portable app/MSIX/签名步骤。

### Compatibility

- 静态库优先；1.0 不承诺 shared DLL C++ ABI；
- C ABI v2 保持不变；
- C++ module 为源码兼容，需要同工具链重建。
