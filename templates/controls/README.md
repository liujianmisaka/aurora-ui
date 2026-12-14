# DeviceControls 1.0.0

独立构建时用 Aurora UI 0.8.0 的同批次 Windows x64 SDK。用开发工具包的 `aurora.ps1 pack -Project <本目录> -Sdk <SDK目录>` 构建，运行 `aurora.ps1 run -Project <本目录> -SelfTest` 检查组合控件。发布给其他开发者的是 `dist` 下的源码 ZIP 和 SHA-256。请检查压缩包，避免把无关文件放在源码目录。

- `device.controls.ixx` 实现仪表、状态指示和地址编辑器，`registry.cpp` 提供注册与 Schema 导出。`forms/endpointeditor.aurora.ui` 是每个实例单独构造的内部表单。连接测试仅校验输入。
- `preview.cpp` 是显式启用的预览程序。用设计器打开 `examples/pair.aurora.ui`，指定 `--schema-dir <本目录>/out/Release/schema`、`--controls-source <本目录>/forms`。信任该构建后可加 `--preview-host <本目录>/out/Release/control_preview.exe`。
- 在应用中设置 `DeviceControls_DIR` 指向 `cmake` 目录，用 `find_package(DeviceControls CONFIG REQUIRED)` 引入 `DeviceControls::controls`。对应用调用 `device_deploy(目标名)`，构建默认目标以复制表单。在创建页面之前调用 `device::registerLibrary(registry, 资源目录)` 并检查返回值。随应用分发 `resources/endpointeditor.aurora.ui`。

源码与构建脚本均须可信，预览进程使用当前用户权限。许可证见 LICENSE。
