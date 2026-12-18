# 55 · API 稳定性与兼容策略

> P17 库生产化契约。目标：让消费者知道哪些 API 可以依赖，哪些会变，变更如何被发现。

## 1. 稳定性分级

| 级别 | 范围 | 承诺 |
|---|---|---|
| **Stable** | `aurora.core`、`aurora.models`、`aurora.ui`、`aurora.abi` 的公开 API | 0.8.x 内保持源码兼容，跨 MINOR 请核对迁移说明 |
| **Preview** | `aurora.network` / `aurora.data` / `aurora.media` / `aurora.com` / `aurora.webview` | 可能随 MINOR 调整；文档标注 Preview |
| **Internal** | `src/detail/*.ixx`、`detail` 命名空间、未导出符号、`.cpp` 实现 | 不承诺；消费者不得使用 |
| **Experimental** | `AURORA_BUILD_SHARED=ON` 的 C++ module DLL | 不承诺跨 DLL ABI；0.8.0 候选只支持静态库 |

## 2. 版本策略

0.x 阶段以同一 MINOR 为源码兼容范围。PATCH 修正实现和行为，跨 MINOR 检查迁移说明。`SameMinorVersion` 接受同一主次版本、不低于请求版本的包。0.7.2 可消费 0.7.0 的示例，拒绝 0.6.0 版本请求。尚未做出 1.0 的二进制兼容承诺。

### 从 0.6.0 和 0.7.0 升级

0.6.0 的 `PropertyEntry` 只有 `category`、`name`、`value` 三个成员。0.7.0 增加 `key`、`read_only`、`choices`。原三字段聚合初始化可继续使用。三变量结构化绑定 `auto& [category, name, value] = entry;` 无法编译，请改成 `entry.category`、`entry.name`、`entry.value`，避免绑定字段数量。

0.7.1 保留公开方法签名、组件名及 C ABI v2。`Widget`、`DocumentView`、`TableView` 与 `TabView` 的私有状态有变化，`Toast` 覆盖既有虚函数以处理释放和键盘事件。升级时清理旧 BMI，重新编译所有 C++ 调用方并链接同一套静态库。旧 C++ 对象文件不能与新布局混用。原先按下即生效的 Toast 操作现在要求在操作区内释放，拖出会取消。

### 从 0.7.1 升级

清理 BMI 并重新编译所有 C++ 模块与静态库调用方。模型声明移入 `aurora.models`，原来的 `aurora.ui` 与 `aurora` 均可访问这些类型。`Widget` 的虚函数表新增 `accessibility()`，自定义控件已有同名无参函数时需检查返回类型。`ServiceRegistry` 支持模板重载，取原成员函数地址时请指定签名。C ABI v2 和插件 ABI 1 相互独立，C++ 插件也要重编。

检查应用是否依赖以下行为。表格编辑被模型拒绝时只发出 `editRejected`。UI 资源对未知属性、类型和无效数值进行校验。密码框不再提供明文 UIA 文本接口。插件宿主核对清单与 DLL 描述符，详见 [P19](63-P19-模块化与可扩展性计划.md)。

### 从 0.7.2 升至 0.8.0

P19 与 P24 的包号相同，需用提交和完整 SHA-256 区分。见[固定样本](../tests/fixtures/sdk-history.json)。0.8.0 延续 `SameMinorVersion`。对于使用 `0.7.0` 或 `0.7.2` 下限的工程，改为 `find_package(Aurora 0.8.0 CONFIG REQUIRED COMPONENTS aurora aurora_abi)`，按实际使用保留组件。在空构建目录重编全部模块、插件和消费者，禁止混用旧 BMI、目标文件与新静态库。

| 核对项 | 迁移要求 |
|---|---|
| 入口和增量模型 | 保留 `aurora`、`aurora.core`、`aurora.ui`、`aurora.models` 和 `aurora.abi`。`commands` 是模块分区，经公开入口使用。旧模型仍可通知完整变化，增量事件和稳定行键按需接入 |
| 聚合与布局 | `PropertyEntry` 的六个字段与 P19 相同。已增加控件状态、绑定与命令能力，二进制布局不作跨版本保证。优先具名成员访问 |
| 回调 | 活动目标变化时重新路由命令，页面销毁释放属性绑定。由业务代码持有的信号连接使用 `ScopedConnection`，回调捕获的 UI 必须仍然存活 |
| 资源与部署 | 既有表单使用同一语法。工具在编译前检查未知控件、属性与数值，请提供同一份 `.aurora.schema` 目录并重新编译表单。运行时显式注册工厂。UI 链接目标携带 Windows ICU 依赖 |
| ABI | C ABI v2 和插件描述符 ABI 1 分别验证。旧 C ABI 源码可重编，未承诺任意既有 C++ DLL 可直接换库 |

原始消费者的具体适用范围见[P25 测试矩阵](74-P25-验收报告.md)。遇到迁移问题可按[安装与恢复](07-ABI与发布.md)切回已验证的上一版。

### 从 P25 切换到 P26 候选

两者都标为 0.8.0。按[受测包的提交与哈希](76-P26-验收报告.md)区分，在空目录重编 C++ 模块、应用和相关插件。`TableView` 增加了私有状态，覆盖既有的 `resizeEvent` 以定位编辑器。子类重写时应调用 `TableView::resizeEvent(event)`。既有模型列索引和有效单元格的逻辑坐标保持原语义。自定义绘制受冻结区边界限制。C ABI 和插件描述符版本不变。

### 从 P34 切换到 P35 候选

仍为 0.8.0，更新 SDK 与工具包后请在新目录重编全部 C++ 消费者。TreeNode 增加键，TreeView 增加 activated 和按键操作。对象布局有变，C ABI v2 保持原版本。原有 addChild 和按路径定义 nodes 的用法保留。成功调用 replaceNodes 后请用稳定键重新获取非根节点。设计器支持将节点放入停靠容器、页签和单内容滚动视图。新属性 dockSize 与树的 onActivate 需配套工具。参阅[复杂布局与树表联动](103-P35-复杂布局与树表联动指南.md)。

完整设备管理应用另设数据目录，旧 devices 工程继续可用。导入旧设备文件需要显式指定新数据目录。已发布的 DeviceControls 源码包记录了 UI 库哈希，请以本批 SDK 重建后再引用。

### 从 P33 切换到 P34 候选

仍为 0.8.0。核对同批 SDK 和工具包的提交与 SHA-256，清理旧 BMI 后重编应用、静态控件库及插件。`Widget` 和 `UiRegistry` 的布局改变，C ABI 版本保持不变。`FormSession::apply` 增加可选根控件参数，普通两参数调用保持有效。显式声明旧成员函数指针类型的调用方需更新签名。需要组合控件校验时传页面根节点。

旧的工厂注册和第一、第二版 Schema 仍可使用。第三版携带组合角色、默认值、选项和绑定能力，要求配套的设计器和语言服务。组合控件内部名称仅在实例内部查找。设备目录读取旧记录时默认协议为 tcp。旧工程可独立保留原源码。采用新模板时同时迁移 `controls` 和 `support`，重新导出描述，检查运行目录有内部表单。详见[控件库集成](98-P34-控件库集成与预览指南.md)。

### 从 P30 切换到 P31 候选

- 两批均为 0.8.0。核对[本批提交及哈希](87-P31-验收报告.md)，使用同一批的 SDK 和开发工具，清空构建缓存或在新目录重编 C++ 模块、应用和插件。`UiRegistry` 内部布局变化。C ABI v2、插件描述符 ABI 1 和包版本约定不变。
- `UiNumberRange`、`UiRegistry::setNumberRange`、双参数 `exportSchema` 和 `UiDesigner::reparent` 为新增接口。原有 `exportSchema(type)` 继续输出 v1。依赖取成员函数地址的代码需显式选择重载。旧工具请使用 v1 描述，数值范围仍由真实应用校验。新旧格式不要在同一描述目录重复声明同一类型。
- `UiResource::serialize` 按属性名稳定输出，保存旧表单时文本顺序可能变化。编辑器复制具有重复名称的节点时添加数字后缀，重命名时拒绝重复。绑定表达式和命令保持原值。已有平铺表单和显式 `UiResource::load(path)` 不改变解析路径。
- 两个[模板](../templates/README.md)从 EXE 旁 `resources` 加载表单，字段直接写在表单中。旧项目采用时一并更新表单、控件、构建部署步骤和配置读写代码。应用不再通过重写表单保存阈值。旧示例的 `saved.aurora.ui` 不会自动导入，需把想保留的值通过新设置页保存。
- 发布脚本面向 Windows x64、MSVC、Ninja 的独立工程。脚本的调试配置为带符号、禁用优化并匹配 Release SDK 的 `/MD`。保持原有源码构建的 Debug / Release 两套测试。

### 从 P29 切换到 P30 候选

两批均为 0.8.0，按[包清单](85-P30-验收报告.md)核对构建提交、WebView2 选项及 SHA-256。使用独立安装前缀和空构建目录重编模块、应用与插件。公共模块、C ABI v2、插件描述符 ABI 1 和 `HttpClient::sendAsync` 的语义保持不变。仅使用 SDK 的程序无需修改调用方式。

复制设备示例时，连同 `reads.ixx`、`alerts.ixx` 及对应 CMake 模块清单一起更新。保留两参数 `withPanel` 适配入口，默认给该面板单独创建队列并提供离线告警。需要跨窗口限流时由应用持有队列，使用[显式注入方式](67-P20-数据与应用架构.md#p30-设备告警与共享请求)。旧服务只实现 `/load` 时详情仍可用，打开告警需要新增 `/alerts`。不要依赖示例模块的源码或二进制兼容性。

### 从 P28 切换到 P29 候选

两批均为 0.8.0。先按[P29 清单](82-P29-验收报告.md)核对完整提交和 SHA-256，在新前缀和空构建目录重建 BMI、应用与插件。`aurora.network` 的公共模块基线因注释更新而变化，公开签名、句柄布局、C ABI v2 和插件描述符 ABI 1 保持不变。设备刷新策略只在示例中提供。

- 以前若用 `wait()` 加一次 `processEvents()` 判断通知已经执行，请分别等待结果和观察回调。UI 线程继续处理事件。无界面消费者直接读取结果，避免跨线程操作 `completed`。
- 取消时由接收方结束加载状态。旧请求可能仍有结果，或因取消而没有完成信号。需要保护用户编辑时，在 UI 写入前核对本次请求与页面状态。参见[取消时序](60-API参考.md#p29-异步-http-与取消)。

### 从 P27 切换到 P28 候选

核对[P28 包清单](80-P28-验收报告.md)中的受测提交及 SHA-256。两批 SDK 同为 0.8.0。`Widget` 的私有布局改变，请换用新的安装前缀，在空构建目录重新生成 BMI，重新编译、链接所有 C++ 应用、派生控件与插件。模块基线变化限于 `aurora.ui:application`、`aurora.ui:widget` 和 `aurora.core:signal`。`aurora::detail::DispatchScope` 为内部实现。受支持的公开签名、C ABI v2 和插件描述符 ABI 1 保持不变。

- 检查在输入回调内投递的销毁操作。普通任务可以在 `exec()` 中开始。对父容器持有的控件改用 `deleteLater()`。取出后若仍需删除，请在重新挂载后再次请求。
- 若某任务依赖模态结果，在 `exec()` 返回后投递。跨回调核对接收者寿命，避免捕获临时变量的引用。退出请求只需在 UI 线程发一次。详见[事件处理与模态窗口](60-API参考.md#p28-事件处理与模态窗口)。

### 从 P26 切换到 P27 候选

两批 SDK 均标为 0.8.0。按[P27 交付清单](78-P27-验收报告.md)核对完整提交和 SHA-256。`ItemModel`、`TableModel` 和 `TableView` 的私有布局已变更。换用新的安装前缀和空构建目录，重新生成 BMI，重新编译并链接应用、派生类与 C++ 插件。模块基线的变化限于 `aurora.models` 和 `aurora.ui:model_view`。供框架跨模块传递身份的 `aurora::detail::DatasetRef` 属于实现细节。C ABI v2 与插件描述符版本保持不变。

- 同一数据集的刷新使用 `notifyChanged()`。替换整套记录时调用 `notifyReset()`，即使新旧编号和值全都相同。原有历史、编辑器、范围起点失效。旧 `TableModel` 的监听者仍收到一次 `changed`。
- 按文档或设备上下文切换活动命令目标。历史重放失败时栈位置保持原样，`canUndo()` 为真也可能因记录不可见、已重置或值冲突而拒绝。
- 结构变化后重新查询 UI Automation 元素。应用接收 `cellEdited` 后应按提交前保存的键和数据集重新定位。详见[表格与记录约定](60-API参考.md)及[旧模型限制](67-P20-数据与应用架构.md)。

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

- 公共 module 文件清单与 SHA-256。路径统一为 `/`，文本解码为 UTF-8 后去 BOM，换行统一为 LF。注释及私有成员变化也会触发检查，需另行审查是否改变公开契约。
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
- 在 0.x 阶段，跨 MINOR 移除需提供迁移说明。
- C ABI 只增不减，删除需新 ABI 版本；
- 内部 API 不提供废弃期。

## 6. 消费者边界

- 只通过 `import aurora;`、`import aurora.<component>;`、`import aurora.abi;` 使用；
- 不导入框架私有分区，也不依赖 `src/detail` 下的实现类型。
- 不得依赖安装目录的 `.cpp` 或私有实现。

## 7. shared DLL

- `AURORA_BUILD_SHARED=ON` 仅用于开发和 facade/ABI 实验；
- 0.8.0 候选包只包含静态库；
- 完整 UI C++ module 跨 DLL 导出不是 P17 目标；
- 如有需要，后续以显式 `__declspec` 导出层重新设计。

## 8. 变更检查清单

- [ ] 公共 module 是否变化？
- [ ] 是否更新 `api-baseline.txt`？
- [ ] 是否新增/删除 C ABI 符号？
- [ ] 是否影响 Stable 源码兼容？
- [ ] 是否更新 changelog / 迁移说明？
- [ ] consumer 矩阵是否通过？

## P37 字段兼容性

沿用 0.8.0 和现有 C ABI。UiBindingContext 增加字段声明及依赖状态，需使用同一批次的 SDK、设计器、资源编译器和控件库，在新构建目录重新编译 C++ 模块和所有消费者。原有字符串接口、未声明字段的旧表单和即时校验机制保留。根面板的 fields 属性用于显式选择新语义。此前用此名称保存扩展数据的工程需要先改名。设备管理器的可选 threshold 字段和旧程序回退注意事项见[迁移与示例](109-P37-强类型字段与批量阈值.md)。

## P38 业务控件

0.8.0 的 C ABI v2 不变。aurora.ui 的 containers、text_controls 和 model_view 模块有对象布局变化。使用同批 SDK、资源编译器和设计器，在新目录重新编译模块、应用和 C++ 插件。TreeItem 在末尾增加状态字段，依赖结构化绑定的调用方需同步检查成员数量。新增声明需配套工具。数值编辑规则由 integer 或 unit 开启，旧表单单独使用 minimum / maximum 仍按原规则提交校验。

映射表格双击可编辑列直接进入编辑，原先依赖该列 onActivate 打开对话框的程序可改用独立命令。启用编辑的表格用 F2 进入首个可编辑列。设备管理器将整机编辑改为 Ctrl+E。旧 layout.json 缺少 columns 时使用默认列布局。详见[业务控件与批量选择](111-P38-业务控件与批量选择指南.md)。

## P39 模型与选择兼容性

继续使用 0.8.0、C ABI v2。aurora.models 和 aurora.ui:model_view 有新增接口及对象布局变化，请配套使用同批工具包与 SDK，在空目录重建模块、C++ 插件和应用。已有表单无需改格式。默认选择仍随过滤移除，保留隐藏键需显式提供完整数据源的存在性判断。在共享选择之前调用 TableView::prepareColumnFilters。已有 P38 工程如未接入新 API，不会自动获得隐藏项与修订保护。设备管理器没有改变磁盘格式。参阅[共享选择与安全提交](113-P39-共享选择与安全提交.md)。
