# 09 · Aurora UI 与 Qt / MFC 差距（P19 模块化与可扩展性）

> 本文替代 P4 时代的旧版差距快照。当前架构与能力以 [README](../README.md)、[docs/01](01-架构与设计.md)、[docs/40](archive/40-P10-验收报告.md)、[docs/53](53-P15-验收报告.md)、[docs/54](54-P17-库生产化计划.md) 为准。
>
> 结论：Aurora 是 **Windows-only、静态库优先、现代 C++ 的 UI 库**，不是 Qt/MFC 的完整替代品。

## 1. 总体定位

| 维度 | Qt | MFC | Aurora |
|---|---|---|---|
| 平台 | Windows/Linux/macOS/嵌入式 | Windows | **仅 Windows** |
| 工具链 | 多编译器/多 IDE | VS 为主 | MSVC + Ninja + C++23 modules |
| 分发 | 源码/二进制/商业支持 | VS/系统组件 | 静态库 + CMake package |
| 生态 | 极大 | 二十年 Win32/COM | 自包含、外部生态小 |
| 设计期工具 | Designer/Creator/QML | VS 资源编辑器 | 自研 `designer_editor`（基础） |
| 渲染 | RHI/Quick GPU | GDI/D2D | GDI+ 默认，D2D/DXGI opt-in |
| ABI | 成熟兼容策略 | 长期稳定 | C ABI 稳定；C++ module 源码兼容 |

## 2. Aurora 已具备

- C++23 modules + `import std`，无 moc/代码生成；
- `Signal` / `Result` / `Status` / `ScopedConnection`；
- 窗口、Widget 树、事件冒泡、焦点、鼠标捕获；
- Box/Grid/Flow 布局；
- 主题/StyleSheet/高对比度；
- per-monitor v2 DPI；
- GDI+ 双缓冲、脏矩形、离屏截图；
- 约 30 个基础控件 + TableView/TreeView + Dialog 族；
- 文本/IME/Undo/Redo/基础 BiDi；
- UIA provider 与 audit 工具；
- network/data/media/com/webview 可选模块；
- [P18](61-P18-稳定性与发布可靠性计划.md) 覆盖退出、文档、嵌套子树、模型刷新及文本边界，测试数字由当次报告提供。
- 静态/组件 consumer、CMake package、SBOM、文档门禁。

## 3. 主要差距

### 3.1 结构性

1. 仅 Windows；
2. 仅 MSVC + Ninja + modules；
3. 无跨平台工具链/IDE/生态；
4. 无 Qt 级设计器与商业支持；
5. 无完整 GPU 合成器/RHI；
6. 0.7.x 提供同 MINOR 源码兼容与独立 C ABI v2，长期兼容历史短。
7. shared DLL 完整 C++ module 导出未解决。

### 3.2 控件与产品能力

| 已实现 | 仍需补齐 |
|---|---|
| PropertyGrid 文本、布尔、选项、只读与 UIA 编辑 | 自定义编辑器、校验和复杂属性模型 |
| DockContainer 固定停靠、TabView、文档多视图和安全保存 | 浮动、停靠布局恢复、复杂工作区管理 |
| TableView 筛选、分页、冻结列、共享行选择和编辑 | 稳定行标识、分组、树与表通用代理、跨排序保持选择 |
| [P19](63-P19-模块化与可扩展性计划.md) 提供独立模型组件、应用内节点注册、控件无障碍能力和插件生命周期 | 设计器和语言服务器跨进程发现第三方节点、通用集合无障碍接口、长期插件兼容承诺 |
| TextArea 查找替换、代理对和组合符处理、基础富文本 | 完整 Unicode 字素和双向文本、块级文档、TextBox 查找替换 |
| Chart 折线和柱形、Wizard、TrayIcon、Toast 操作 | 复杂图表、通知队列、完整工作流与系统集成 |
| 可选媒体、打印及预览 | 设备矩阵、编辑器级工具、复杂打印分页 |

### 3.3 无障碍与实机验证

- UIA 客户端测试已有；
- Narrator/NVDA 实机遍历、朗读顺序、高对比度人工验收未完成；
- 多 GPU/多 DPI/Windows 10/11 实机矩阵未完成。

### 3.4 工具链

- 设计器只有基础能力；
- 无资源编辑器/完整翻译工具/IDE 插件实机验证；
- 无 Qt Designer/Creator 对应物。

## 4. 相对优势

- 现代 C++23 modules，无 moc；
- 代码量小、无第三方 UI 依赖；
- 强类型 API、主题/DPI 现代；
- 自动化测试/门禁密度高；
- 静态库 + CMake package 集成简单；
- UIA audit 工具链。

## 5. 适用边界

适合：

- Windows 内部工具；
- 配置器/设置页/看板；
- 开发工具；
- 需要现代 C++ 和自绘一致性的中小型桌面应用。

不适合（现阶段）：

- 跨平台产品；
- 大型复杂桌面套件；
- 需要成熟设计器/生态/商业支持的项目；
- 需要长期二进制兼容的第三方闭源插件生态。

## 6. 后续方向

优先级：

1. 扩展读屏、混合 DPI、多 GPU 及 Windows 实机验收。
2. 深化文本、模型、停靠和属性编辑，补齐复杂业务场景。
3. 改进设计器、部署和性能诊断。C++ DLL 与 GPU 合成器另行评估。
