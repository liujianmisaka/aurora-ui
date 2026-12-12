# Changelog

## 0.7.1 — P18 稳定性与发布可靠性

- 修复应用退出后的异步投递、UIA 子树引用失效和属性回调重入。属性表支持自动化读写，Toast 可用键盘激活或拖出取消。
- 文档通过同目录临时文件保存，共享视图同步编辑，关闭页签和清理停靠区会释放对应子树。修复标签翻译键、筛选选择与分页越界。
- 修复换行替换、基本组合符和代理对导航、超大文本光栅裁切。编辑控件绕过静态文字光栅缓存。
- 静态包保留七模块入口和 C ABI v2。重新编译所有 C++ 消费者。WebView2 Loader 需要部署到 EXE 旁，SDK 不再泄漏到导出目标。
- 发布检查增加两种 ZIP 消费、版本和 SBOM 一致性、API 换行检验、截图差异、宽表七次中位数及文档样例。

## 0.7.0 — P16 技术补齐

### Added

- 静态文本光栅缓存（bounded LRU、DPI/主题失效、benchmark A/B 约 73–74% 提升）；
- `Toast` 瞬时通知卡（action、timeout、dismissed）；
- `PropertyGrid` 可编辑能力（bool/choice/内联文本、read-only、valueChanged）；
- `scripts/bench-gate.ps1` 性能阈值；
- `docs/58` P16 计划、`docs/59` 验收、`docs/60` API 参考；
- UIA 映射：PropertyGrid/Toast/Notification/DockContainer。

### Changed

- `DockContainer` / `Notification` / `TrayIcon` / Model 代理 / WebView2 / RichText find-replace 完成验证；
- 版本 `0.6.0` → `0.7.0`；
- 测试 296 用例 / 2,509 checks。

### Compatibility

- 静态库优先；shared DLL 仍 experimental；
- C ABI v2 不变；
- C++ module 仍为源码兼容。

## 0.6.0 — P17 库生产化

### Added

- 公共 API baseline（`cmake/api-baseline.txt`、`scripts/api-baseline.ps1`）；
- `find_package(Aurora CONFIG COMPONENTS ...)` 组件查询；
- `consumer_minimal` / `consumer_components` / `consumer_abi`；
- `scripts/library-gate.ps1` 与 `msvc-library` preset；
- `docs/54` P17 计划、`docs/55` API 策略、`docs/56` 支持矩阵、`docs/57` 验收；
- 安装包 LICENSE。

### Changed

- 版本从 `0.5.0` 进入 `0.6.0`；
- 库定位文档重写：README、docs/07、docs/09；
- 应用/实验示例移入 `samples/`；
- 历史 P0–P17 阶段文档归档到 `docs/archive/`；
- CI 改为 library-gate。

### Removed

- 根目录生成产物：`dist-*`、`gcm.cache`、`compile_commands.json`；
- 库构建/发布链路中的 portable app/MSIX/签名步骤。

### Compatibility

- 静态库优先；1.0 前不承诺 shared DLL C++ ABI；
- C ABI v2 保持不变；
- C++ module 为源码兼容，需要同工具链重建。


