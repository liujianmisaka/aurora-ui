# 09 · Aurora UI 现状与 Qt / MFC 差距

> **P5–P12 更新提示**：本文的“当前仓库快照/能力现状”写于 P4（v0.4）时代，其中“无网络/SQL/多媒体/WebView/图表/属性表/停靠/托盘”等结论已过时；P10 后模块架构也由 13 partitions 变为 7 个 primary modules。最新架构与交付状态以 [docs/40-P10-验收报告.md](40-P10-验收报告.md)、[docs/41-P11-便携应用EXE.md](41-P11-便携应用EXE.md)、[docs/42-P12-发布检查清单.md](42-P12-发布检查清单.md) 为准。

> 更新时间：2026-12-07
> 当前版本：`v0.4.0`；P0 / P1 / P2 / P3 的**代码级目标**已完成，真实语音验收、完整 BiDi/复杂脚本、D2D GPU 合成器与拖拽设计器列为 P4/外部 QA。
>
> 结论先说：Aurora 已经是一个**可构建、可安装、可测试、可扩展的 Windows 自绘 UI 工具包**，
> 不再是“玩具 demo”；但在控件生态、复杂文本、无障碍实机验收、工具链/设计器、
> 框架服务与社区生态上，仍不是 Qt / MFC 的生产级替代品。
> 下表的 1–5 分是**主观成熟度/覆盖度**，用于排序，不是 benchmark。

## 1. 当前仓库快照

| 指标 | 当前值 |
|---|---|
| 源码 | 75 个文件 / 约 18,972 行（`src/**`） |
| 测试 | 33 个文件 / 约 6,300 行；196 用例 / 1,717 checks；10 个 CTest |
| 文档 | 15 篇 Markdown（含本文件） |
| 公共 module partitions | 13 个：`core / events / i18n / system / animation / paint / theme / layout / widget / controls / model_view / app / dialog` |
| 私有/独立模块 | `aurora:internal`、`aurora.abi` |
| CTest | 8 个（单元、module gate、module smoke、Notes smoke、stress、soak、fuzz、memory） |
| 构建 | MSVC 19.51 + Windows SDK 10.0.26100 + CMake + Ninja + `import std`；Debug/Release `/W4 /WX` 零警告 |
| 分发 | CPack ZIP；static install consumer、shared DLL consumer 均通过 |
| 稳定 ABI | `aurora.abi` C ABI v2；C++ module 走源码兼容策略（见 docs/12） |
| 渲染 | 默认 GDI+；D2D WIC 批处理 opt-in；DXGI GPU 呈现 / D2D HwndRenderTarget 呈现 opt-in |
| 控件 | 约 30 个基础控件 + TableView/TreeView/Model + Dialog 族 |

**当前明确不在仓库内**：网络/HTTP、SQL、多媒体、WebView、图表、系统托盘、
OLE/COM 对象托管、拖拽式可视化设计器、跨平台后端。

## 2. Aurora 能力现状

图例：✅ 已落地并有测试/证据；🟡 基础可用但有明确边界；⛔ 未实现或非目标。

| 领域 | 状态 | 现状与边界 |
|---|---|---|
| 模块化 | ✅ | 真实 C++23 modules + `import std`；13 个分层 partitions；无 `.hpp`、无 moc/代码生成 |
| 构建/部署 | ✅ | Ninja + MSVC；Debug/Release、CPack、static/shared consumer、module gate |
| 窗口/生命周期 | 🟡 | Window/Application、DPI、暗色标题栏、延迟销毁、模态/弹窗、透明度/淡入淡出；无多文档/停靠面板 |
| 布局 | 🟡 | Box/Grid/Flow、stretch/alignment、sizeHint；无 Qt sizePolicy/布局动画 |
| 控件 | 🟡 | 约 30 个基础控件：Panel/Label/ImageView/Button/CheckBox/RadioButton/ProgressBar/Slider/GroupBox/TextBox/TextArea/ListBox/ComboBox/ScrollView/ScrollBar/TabView/Ribbon/ToolBar/StatusBar/DatePicker/MenuBar/TableView/TreeView/RichText…；无图表/属性表/向导/停靠/托盘/通知 |
| 文本/IME | 🟡 | DirectWrite 文本、多行 TextArea、UTF-8/16、选区/光标、IME composition + 候选窗定位、Undo/Redo、代理对/组合字符导航、基础 RTL；无完整 BiDi/复杂脚本整形、无查找替换 |
| 富文本 | 🟡 | `RichTextLabel` + `RichTextEditor`（单段落 runs、选区粗体/斜体/颜色、鼠标拖选/Shift 扩选）；无段落/列表/图片、富文本 IME、查找替换 |
| Model/View | 🟡 | TableModel/TableView/TreeView、选择/排序、`FilteredTableModel` 过滤、内联编辑 + 校验、列宽、cell painter delegate、editor factory、`visibleRowRange()` 虚拟化；无完整模型层分页/索引契约 |
| 主题/样式 | ✅ | Light/Dark/HighContrast；`StyleSheet` + 资源文本 parser + 全局/局部覆盖；主要标准控件已接入 |
| 动画/过渡 | 🟡 | `Animation`/easing/`AnimationGroup`、Application 16 ms 驱动、Widget 几何过渡、Window 透明度；无多控件合成器/转场编排 |
| 无障碍 | 🟡 | UIA fragment 树 + Text/Scroll/Selection/Table/Grid/ExpandCollapse 等 Pattern；`uia_audit` 工具；Narrator/NVDA 实机遍历仍待人工验收 |
| i18n | ✅ | `aurora:i18n`：Translator/`tr()`、文本 catalog、文件加载；Window title、TabView、Label/Button、TextBox placeholder 支持 retranslate |
| Settings | ✅ | INI 持久化；窗口几何保存/恢复；主题保存/恢复 |
| 打印/预览 | 🟡 | `Window::print()`；多页 `PrintPreviewDialog` + ImageView；无分页/页边距/打印机选择细化 |
| 插件/COM | 🟡 | `Plugin` DLL 加载、符号解析、`aurora_plugin_init` + ABI 校验；`ComApartment`；无插件依赖注入/热加载/清单、无 OLE/COM 对象托管封装 |
| 渲染/GPU | 🟡 | GDI+ 默认；D2D WIC 批处理；DXGI/D2D Hwnd 呈现 opt-in；`D2DRenderer` 直接矢量/文本；窗口 overlay 合成；无 Widget 级 D2D 绘制/GPU 合成器 |
| 资源/设计器 | 🟡 | 样式资源 + `gallery --style`；`examples/designer_preview` 从 `.aurora.ui` 构建表单；无拖拽设计器/资源编译器 |
| ABI | 🟡 | C ABI v2 稳定；C++ module 源码兼容，不承诺跨编译器/跨版本二进制兼容 |
| 测试/稳定性 | ✅ | 196 用例 / 1,717 checks；10 CTest（含 UIA audit/benchmark）；Debug/Release；stress/soak/fuzz/memory smoke |

## 3. 与 Qt / MFC 总览

评分含义：1 = 基本没有；2 = 有明显缺口；3 = 可用但生态/深度不足；4 = 成熟；5 = 行业标杆。

| 维度 | Qt | MFC | Aurora | 说明 |
|---|---:|---:|---:|---|
| 平台覆盖 | 5 | 2 | 1 | Aurora 明确只做 Windows |
| 编译器/工具链 | 5 | 3 | 2 | MSVC + Ninja + `import std`；VS 生成器/跨编译器不支持 |
| 控件广度 | 5 | 3 | 2 | 约 30 个基础控件；无图表/属性表/停靠/托盘/通知/Web |
| 布局 | 5 | 2 | 3 | Box/Grid/Flow；无完整 sizePolicy |
| 主题/样式 | 5 | 3 | 3 | 强类型 StyleSheet；无 QSS 完整选择器/伪状态/动画样式 |
| 文本/复杂文本 | 5 | 3 | 2 | 多行/IME/Undo/基础 RTL/富文本选区格式；无完整 BiDi/复杂脚本 |
| IME | 5 | 3 | 2 | composition + 候选窗定位；缺翻页/复杂输入法手工验收 |
| Model/View | 5 | 3 | 3 | 选择/排序/过滤/编辑/列宽/ delegate/editor factory/基础虚拟化；缺完整模型层分页契约 |
| 无障碍 | 5 | 3 | 3 | Pattern 与客户端 audit 已有；Narrator/NVDA 实机验收未完成 |
| 窗口/对话框 | 5 | 4 | 3 | Window/Dialog/FileDialog/PrintPreview；无多文档/停靠/托盘 |
| 图形/动画 | 5 | 2 | 2 | 有动画/透明度/D2D 呈现；无 GPU 合成器/特效/矢量 D2D |
| 框架服务 | 5 | 4 | 2 | i18n/Settings/插件/COM 边界/打印；无网络/SQL/多媒体/OLE |
| 工具链/设计器 | 5 | 4 | 2 | 资源预览；无设计器/资源编译器/翻译工具/IDE 集成 |
| ABI/部署 | 5 | 3 | 3 | C ABI 稳定 + ZIP/consumer；C++ module 源码级 |
| 文档/社区 | 5 | 4 | 2 | 仓库文档较完整；无外部生态 |
| 测试/稳定性 | 5 | 4 | 3 | 184/1,659 全绿；缺长期兼容/规模验证 |

## 4. 关键差距（按影响排序）

### 4.1 控件与组件生态：最大体感差距
Qt 是数百个类 + 完整模型/视图/图表/Web/媒体生态；MFC 至少有 Win32 原生控件封装、文档/视图、Ribbon、属性表、打印、OLE。Aurora 约 30 个基础控件，能把“表单 + 设置页 + 简单看板”做完，但复杂业务会马上遇到：

- 图表、仪表盘、属性表、向导、停靠面板、系统托盘、通知/Toast；
- 富文本/复杂表格/树表拖拽列、编辑器工厂、代理 delegate；
- 颜色/时间/日期范围、文件/目录选择、打印分页；
- 媒体、WebView、PDF、图片编辑器。

这部分不是“再补一个控件”就能追平，而是控件矩阵 + 交互契约 + 视觉规范的长期积累。

### 4.2 文本、富文本与复杂脚本：中文桌面应用的硬门槛
已有 DirectWrite 文本、多行编辑、IME composition/candidate 定位、Undo/Redo、代理对/组合字符导航、基础 RTL、`RichTextEditor` 单段落 runs。

仍缺：

- 完整 BiDi/混合方向排版、复杂脚本整形；
- 富文本选区格式、段落/列表/图片、富文本 IME；
- 查找替换、拼写检查、只读富文本渲染的完整布局；
- 屏幕阅读器对 TextPattern 的实机验收。

### 4.3 无障碍：代码契约已成形，实机验收未完成
UIA 客户端 audit 已覆盖 Invoke/Value/Text/Selection/Table/Grid/Scroll/ExpandCollapse，且 TextPattern 已实现。但：

- Narrator/NVDA 真实遍历/朗读未验收；
- 高对比度/强制色下的角色映射仍需人工确认；
- 富文本 caret/selection 的 UIA 信息仍有限。

### 4.4 渲染与 GPU：有呈现路径，缺硬件绘制与合成器
- 默认 GDI+ CPU；D2D WIC 批处理 opt-in；
- DXGI GPU 呈现、D2D HwndRenderTarget 呈现 opt-in；
- 已有独立 `D2DRenderer` 直接矢量/文本绘制；但尚未接入 Widget/Painter，仍无 GPU 合成器、特效、视频/大画布优化。
- 高帧率动画、复杂视觉效果、超大 UI 与 Qt 的 RHI/合成器仍有明显差距。

### 4.5 工具链、设计器与资源系统
- 没有 Qt Designer/Qt Creator、MFC 资源编辑器/对话框编辑器；
- 目前只有样式资源 + `gallery --style` + `examples/designer_preview` 的**代码级预览**；
- 没有资源编译器、可视化布局编辑、翻译工具、IDE 插件、调试可视化器。

### 4.6 框架服务
| 服务 | Qt | MFC | Aurora |
|---|---|---|---|
| 网络/HTTP/WebSocket | 有 | 无（WinHTTP） | 无 |
| SQL/数据库 | 有 | 有（DAO/ODBC） | 无 |
| 多媒体/WebView | 有 | 有限 | 无 |
| 文档/视图 | 有 | 有 | 无 |
| 插件/COM/OLE | 有 | 有 | 只有 DLL 加载/入口 ABI/ComApartment；无 OLE 对象托管 |
| 打印/预览 | 有 | 有 | 单/多页预览 + 打印对话框；无完整分页 |
| 国际化/设置 | 有 | 有 | 基础 i18n/Settings 已有 |

### 4.7 ABI、部署与生态
- Qt 有稳定二进制兼容与部署工具；MFC 有 Windows 原生资产与资源编辑器；
- Aurora 的稳定边界是 `aurora.abi` C ABI；C++ module 采用源码兼容策略，不承诺跨编译器/跨版本二进制兼容；
- shared DLL 仍是实验性；没有安装器/IDE 集成/外部生态；
- 文档集中在仓库内，社区与第三方生态为 0。

### 4.8 性能与长期稳定性
- 已有 soak/stress/fuzz/memory smoke、局部重绘、脏矩形；
- 缺大规模控件树、长时运行、内存/句柄泄漏的长期数据；
- 缺与 Qt/MFC 同场景的客观 benchmark；
- 缺多版本 Windows/多 DPI/多显卡矩阵验证。

## 5. Aurora 的相对优势

1. **真实 C++23 modules + `import std`**：13 个分层 partitions，无 `.hpp`、无 moc、无代码生成；对学习现代 C++ 模块工程有直接价值。
2. **零第三方依赖**：只依赖 Win32 + GDI+/DirectWrite/D2D/DXGI（均由系统提供），静态库构建链短。
3. **Windows-only 专注**：per-monitor DPI、暗色标题栏、UIA、IME、文件对话框、打印、COM 可以按 Windows 生态做深，不背跨平台抽象税。
4. **自绘一致性**：主题、DPI、暗色、控件状态统一；样式系统可覆盖主要控件。
5. **源码透明、可验证**：控件实现、测试、截图、性能/压力测试都在仓库内，便于定制/教学/审计。
6. **工程基线完整**：Debug/Release `/W4 /WX`、8 个 CTest、CPack、static/shared consumer、module gate、C ABI 版本查询。
7. **已具备 P0/P1/P2 代码级能力**：多行文本/IME/Undo/RTL、富文本基础、表格/树编辑/排序/过滤/列宽、UIA Pattern、i18n、Settings、打印预览、插件入口、D2D/DXGI 呈现。

## 6. 适用与不适用

**适合：**

- Windows 内部工具、配置/运维面板、原型、教学；
- 需要完全自绘一致性、零第三方依赖、源码可控的小型桌面应用；
- 需要现代 C++ modules 工程示例或二次开发基础。

**不适合直接替代：**

- 需要完整控件生态、图表、WebView、多媒体、SQL、复杂文档/打印的商业产品；
- 需要成熟无障碍认证、完整 BiDi/复杂脚本、拖拽设计器、长期 ABI 兼容的产品；
- 需要跨平台的产品（Aurora 明确非目标）。

## 7. 路线图

### P0 / P1 / P2 / P3：代码级已完成
- P0：安全销毁、多行文本、文件对话框、ToolBar、UIA 基础 Pattern、C ABI v2、CPack、soak；
- P1：animation/style/ModelView 增强、DXGI/D2D 呈现、Widget 过渡；
- P2：i18n、Settings、多页打印预览、插件入口/加载、ComApartment、D2D Hwnd 呈现、资源驱动设计预览；\n- P3：UIA audit、富文本选区格式、Model/View delegate/editor factory/虚拟化、D2D 直接绘制、overlay 合成、插件热加载/DI/清单、打印分页、多 scale/多 GPU 枚举 benchmark。
- 具体证据见 [docs/10](10-P0-验收.md)、[docs/14](14-P1-进度.md)、[docs/15](15-P2-进度.md)。

### P3 · 生产硬化（代码级已完成）
- UIA audit 工具、富文本选区格式、Model/View delegate/editor factory/虚拟化、D2D 直接绘制、overlay 合成、插件热加载/DI/清单、打印分页、多 scale/多 GPU 枚举 benchmark。
- 证据见 [docs/16](16-P3-进度.md)。

### P4 · 外部 QA 与深度能力
1. **Narrator/NVDA 实机语音验收 + 高对比度矩阵**；
2. **完整 BiDi/复杂脚本**；
3. **D2D GPU 合成器/硬件特效、Widget 级 D2D 绘制**；
4. **多 GPU 适配器选择/绑定**；
5. **模型层分页/索引/大数据虚拟化**；
6. **大规模/长时/多显卡/多 DPI 性能矩阵**；
7. 拖拽式可视化设计器 + 资源编译器；
8. 网络/SQL/多媒体/WebView/OLE（按产品需要裁剪）。
## 8. 证据索引

- 架构/模块：[docs/01](01-架构与设计.md)、[docs/05](05-性能与模块化.md)
- 控件契约：[docs/03](03-控件与实现约定.md)
- ABI/发布：[docs/07](07-ABI与发布.md)、[docs/12](12-C++-ABI策略.md)
- P0/P1/P2/P3 验收：[docs/10](10-P0-验收.md)、[docs/14](14-P1-进度.md)、[docs/15](15-P2-进度.md)、[docs/16](16-P3-进度.md)
- 屏幕阅读器：[docs/13](13-屏幕阅读器验收.md)
- 示例：`examples/gallery`、`examples/sticky_notes`、`examples/designer_preview`





