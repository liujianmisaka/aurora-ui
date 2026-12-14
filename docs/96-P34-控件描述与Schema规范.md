# P34 控件描述与 Schema 规范

[公开接口](../src/resources.ixx)的 `UiRegistry::Control` 将静态描述 `info` 和运行时代码 `factory`、`bindings`、`events` 放在一起。`registerControls` 对副本进行整批校验，成功才替换当前注册表。注册或重新加载后，调用方应重新获取 `describe(type)` 指针。缺少扩展描述的内置控件仍可通过原属性接口查询。

## 格式

推荐从已经注册的工厂调用 `exportSchema(type, 3)`。无版本参数的调用保持原行为。读取器继续接受第一、第二版，第二版包含数值区间。第三版示例取自 [EndpointEditor](../templates/controls/registry.cpp)。

```text
AuroraSchema 3 endpointeditor 1 424 132 "Endpoint editor" "Device" "Address, port and transport"
address text 2 "Connection" "" 1 "" 0 0
onChange command 0 "" "" 0 0 0
onTest command 0 "" "" 0 0 0
port text 2 "Connection" "" 1 "502" 0 0
protocol text 2 "Connection" "" 1 "tcp" 0 2 "tcp" "udp"
```

- 首行依次为标记、版本、类型、角色、默认宽高、标题、分类和说明。角色 0 表示叶控件，1 表示自行管理内部子树的组合控件，2 表示允许用户添加子节点的容器。尺寸各为 1 至 16384。
- 每个属性依次写入键、类型、绑定模式、分类、说明、默认值标志和可选值、区间标志和可选的两个端点、选项数及各选项。字符串使用 C++ `std::quoted`。默认值缺失与默认空字符串不同。
- 模式 0、1、2、3 依次对应 Static、Read、WriteBack、Unknown。真实工厂按绑定回调确定模式。command 属性要求事件处理函数，无默认值。文本枚举最多 1024 个选项，要求非空且唯一。默认值必须为合法字面量。
- 按目录读取 `*.aurora.schema` 时，单文件上限为 65536 字节。导出第三版有相同上限。新格式不能交给只支持旧版本的工具。

工具用代理显示结构。描述不会执行用户工厂或携带可执行回调。导入后用 `isProxy` 判断，真实应用单独注册。[解析与导出](../src/resources/ui_tooling.cpp)、[注册校验](../src/resources/ui_controls.cpp)和[回归测试](../tests/test_control_library.cpp)规定边界行为。
