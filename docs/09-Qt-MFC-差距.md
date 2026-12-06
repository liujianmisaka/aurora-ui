# 09 · Aurora UI 与 Qt / MFC 的差距

> 这份文档回答一个问题：**Aurora UI 现在离 Qt / MFC 还有多远，差距主要在什么地方。**
>
> 结论先说：Aurora 是一个**可运行、可测试、可扩展的 Windows 自绘 UI 工具包与学习/内部工具框架**，
> 但在控件广度、文本/无障碍、工具链、框架服务与 ABI 成熟度上，仍不是 Qt/MFC 的生产级替代品。
> 下面的评分是主观成熟度（1–5），用于排序，不是精确 benchmark。

## 1. 三者定位不同

| | Qt | MFC | Aurora UI |
|---|---|---|---|
| 定位 | 跨平台应用/UI 框架 | Windows 原生 C++ 类库 | Windows-only 自绘 UI 工具包 |
| 年龄/生态 | 数十年，完整生态 | 数十年，微软维护 | 新项目，P0 收尾 |
| 语言 | C++（含 moc 元对象） | C++ + Win32 消息映射 | C++23 modules，无 moc |
| 平台 | Windows/macOS/Linux/嵌入式 | Windows | Windows |
| 成熟度 | 生产级 | 维护级/遗留 | 原型、内部工具、教学 |
| 本仓库态度 | 学习其 API 结构与控件模型 | 理解 Win32 生命周期与消息模型 | 不追求 1:1 复刻 |

## 2. 总览矩阵

| 维度 | Qt | MFC | Aurora | 说明 |
|---|---:|---:|---:|---|
| 平台覆盖 | 5 | 2 | 1 | Aurora 明确只做 Windows |
| 编译器/工具链支持 | 5 | 3 | 2 | 仅 MSVC 19.40+ + Ninja + `import std` |
| 控件广度 | 5 | 3 | 1 | Aurora 约 20 个基础控件；无富文本/图表/媒体/Web 等 |
| 布局系统 | 5 | 2 | 3 | Aurora 有 Box/Grid/Flow + stretch/alignment；无完整 sizePolicy |
| 主题/样式 | 5 | 3 | 3 | Aurora 自绘主题统一；无 stylesheet/QSS、无设计 token 体系 |
| 渲染后端 | 5 | 2 | 2 | Aurora 默认 GDI+；D2D WIC 批处理 opt-in；无 GPU/compositor |
| 文本/复杂文本 | 5 | 3 | 2 | DirectWrite 布局/回退；无 BiDi、字形簇 caret、富文本编辑器 |
| IME | 5 | 3 | 2 | 有组合串与候选窗定位；缺复杂输入法/字符边界 |
| Model/View | 5 | 3 | 2 | Table/Tree 基础；缺完整 selection/sort/filter/虚拟化模型契约 |
| 无障碍 | 5 | 3 | 2 | 有 UIA fragment/Invoke/Toggle/Value/ExpandCollapse；缺完整 Pattern、屏幕阅读器验收 |
| 窗口/对话框 | 5 | 4 | 3 | 有窗口/弹窗/对话框；缺多窗口、打印、原生菜单/任务栏集成 |
| 图形/动画 | 5 | 3 | 1 | 无动画调度、合成器、变换/透明度/特效 |
| 框架服务 | 5 | 4 | 1 | 无网络、数据库、多媒体、设置、插件、i18n、打印、OLE |
| 工具链/设计器 | 5 | 4 | 1 | 无可视化设计器、资源编译器、翻译工具、部署工具 |
| ABI/部署 | 5 | 3 | 2 | 静态库优先；shared 实验性；C++ module ABI 不稳定 |
| 文档/社区 | 5 | 4 | 1 | 本仓库文档较完整，但没有外部生态 |
| 测试/稳定性 | 5 | 4 | 3 | 131 用例 / 1379 checks；缺少长期兼容与大规模回归 |

## 3. 关键差距（按影响排序）

### 3.1 控件与组件广度：最大的体感差距
- Qt 的控件/组件是数百个类的生态：模型、排序过滤、富文本、图片、表格、树、图表、Web、媒体、打印预览等。
- MFC 至少提供 Win32 原生控件封装、文档/视图、Ribbon、属性表、打印、OLE。
- Aurora 当前约 20 个基础控件，能完成“表单 + 设置页 + 简单看板”，但复杂业务会很快需要：
  - 富文本/多行编辑、表格编辑、树表拖拽、列排序/过滤；
  - 日期/时间、颜色选择、文件对话框封装、通知、进度/任务；
  - 图表、图片查看、媒体、打印；
  - Ribbon/工具栏、原生菜单、系统托盘、任务栏进度。

### 3.2 文本与 IME：中文桌面应用的硬门槛
- 已有：DirectWrite 布局/度量/字体回退、组合串、inline composition、候选窗定位。
- 缺：
  - BiDi/双向文本、字形簇级 caret/selection；
  - 多行/富文本编辑器、Undo/Redo、查找替换；
  - 复杂输入法的手工验收、候选翻页、光标跟随边界；
  - emoji/彩色字体与复杂脚本的视觉一致性。

### 3.3 无障碍与屏幕阅读器
- 已有：UIA root provider、fragment 树、Invoke/Toggle/Value/ExpandCollapse、焦点/名称事件；客户端测试可枚举子元素。
- 缺：
  - Selection/Scroll/Table/Tree/Text 等 Pattern 的完整实现；
  - Narrator/NVDA 实际遍历与朗读验收；
  - 富文本 caret/selection 的 UIA TextPattern；
  - 高对比度/强制色的完整角色映射。

### 3.4 渲染与动画
- Qt：Raster/OpenGL/Vulkan/D3D 多后端，QML 合成器、动画框架、变换/透明度/特效。
- MFC：主要 GDI（现代版本可 D2D 互操作），但成熟稳定。
- Aurora：默认 GDI+ CPU；D2D 批处理 opt-in；无 GPU 窗口后端、动画时间线、合成层、特效。
- 影响：高帧率动画、视频、复杂视觉效果、超大画布会出现明显性能/能力差距。

### 3.5 框架服务
Qt/MFC 提供的不只是“画控件”：

| 服务 | Qt | MFC | Aurora |
|---|---|---|---|
| 文档/视图 | 有 | 有 | 无（只有 Window 内容树） |
| 打印/预览 | 有 | 有 | 无 |
| 网络/HTTP/WebSocket | 有 | 无（可 WinHTTP） | 无 |
| 数据库 | 有 | 有（DAO/ODBC） | 无 |
| 多媒体 | 有 | 有限 | 无 |
| 国际化/翻译 | 有 | 有 | 无（预留） |
| 设置/持久化 | 有 | 有 | 无（应用自写） |
| 插件/COM/OLE | 有 | 有 | 无（nativeHandle 是逃逸口） |
| 资源系统 | `.qrc` + rcc | `.rc` + 资源编辑器 | “代码即资源” |
| 设计器 | Qt Designer/Qt Creator | 资源编辑器/对话框编辑器 | 无 |

### 3.6 ABI、部署与工具链
- Qt：稳定二进制兼容策略、安装器、部署工具、跨编译器。
- MFC：Windows 原生、资源编辑器、成熟调试体验。
- Aurora：
  - 仅 MSVC + Ninja + `import std`；Visual Studio 生成器不支持；
  - 静态库优先，shared DLL 实验性；C++ module ABI 不稳定；
  - 有 `aurora.abi` 稳定 C ABI（版本/查询），但功能面很小；
  - 无安装包制作、无调试可视化器、无 IDE 集成。

## 4. Aurora 已经具备的相对优势

不是“全面落后”；在特定边界内，Aurora 有明显取舍优势：

1. **真实 C++23 modules + `import std`**
   - 没有 moc/代码生成/头文件 facade；模块分成 11 个分层 partition；
   - 对学习现代 C++ 模块工程有直接价值。
2. **零第三方依赖**
   - 只依赖 Win32 + GDI+/DirectWrite；静态库；构建链短。
3. **Windows-only 的专注**
   - per-monitor DPI、暗色标题栏、UIA、IME、GDI+/D2D 可以按 Windows 生态做到位，
     不需要跨平台抽象税。
4. **自绘一致性**
   - 主题、DPI、暗色、控件状态统一；不会出现原生控件与自绘混排的视觉割裂。
5. **源码透明**
   - 20 个控件的实现、测试、截图、性能基准都在仓库内，便于定制与教学。
6. **可验证的工程基线**
   - 131 用例 / 1379 checks；Debug/Release 7 个 CTest；install + consumer；
   - 相比“玩具框架”，已经具备可回归的工程骨架。

## 5. 如果要对标，路线图

> v0.4.0 已完成 P0 工程基线（安全销毁、多行文本、文件对话框、ToolBar、UIA Scroll/Selection、ABI v2、CPack、soak）；剩余项见 [docs/10-P0-验收.md](10-P0-验收.md)。

### P0 · 生产可用门槛
- 完整 UIA Pattern + Narrator/NVDA 验收；
- 多行/富文本编辑器 + BiDi/字形簇 caret + IME 手工验收；
- 控件补齐：表格编辑、树表拖拽、日期/时间、文件对话框、工具栏/Ribbon、打印；
- 稳定 C++ API/ABI 策略与版本化安装包；
- 延迟销毁/生命周期、异常/错误边界、长期 stress/soak。

### P1 · 开发者体验
- 动画/过渡与合成器；
- 样式系统（类似 QSS 的 token/状态/选择器，或强类型样式 API）；
- 可视化设计器/资源系统（工作量大，可先做代码预览）；
- 更完整的 Model/View 契约（selection/sort/filter/虚拟化/编辑器）；
- GPU D2D/DXGI 窗口后端。

### P2 · 框架生态
- 网络/SQL/多媒体/i18n/设置/插件；
- 打印/预览、OLE/COM 互操作；
- 跨平台（但当前明确是非目标）。

## 6. 使用建议

- **适合**：Windows 内部工具、配置/运维面板、原型、教学、需要完全自绘一致性与零依赖的小型桌面应用。
- **不适合直接替代**：需要富文本/复杂表格/图表/媒体/打印/国际化的商业桌面产品；
  这些场景优先 Qt（跨平台/生态）或 MFC（已有 Windows 原生资产）。
- 若产品必须用 Aurora：先按 P0 补齐无障碍、文本/IME、控件与部署，再谈“替代”。



