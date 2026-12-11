# 48 · P14 Benchmark 基线

> 环境：Windows x64，MSVC 19.51，Release，本机单次运行；数字用于回归趋势，不是跨机器绝对基准。

## 运行

```powershell
cmake --preset msvc-release
cmake --build --preset msvc-release --target render_benchmark
.\scripts\p14-gate.ps1
```

输出：

```text
build/p14-gate.json
```

## 本机参考值

| 场景 | 指标 | 参考值 |
|---|---|---|
| 601 Widget scale 1.0 | `render_ms` | ~4–6 ms |
| 601 Widget scale 2.5 | `render_ms` | ~18–20 ms |
| 100k 行 TableView | `render_ms` | ~2–3 ms |\n| 100k 行 × 30 列 TableView | `render_ms` | ~12–15 ms |
| 打印分页 | `print_render_ms` | ~11–13 ms |
| 100 个 D2D Widget | `render_ms` | ~6–7 ms |\n| 2048×1536 大画布 / 1000 Widget | `render_ms` | ~11–14 ms |\n| 512×512 Gaussian blur | `blur_ms` | ~180–220 ms |\n| 8000 字符 TextBox 点击 | `us/op` | ~430 µs |\n| 8000 字符 TextArea 点击 | `us/op` | ~310 µs |

## 回归门禁

- `p14-gate.ps1` 必须通过；
- shared facade/ABI consumer 必须通过；
- 若 `render_ms`/`print_render_ms` 明显回退，需要在 PR 中记录原因；
- 不以单次绝对值为硬阈值，优先看趋势与场景对比。

## 剩余

- 与 Qt/MFC 同场景外部对比；
- 多 GPU / 多 DPI / 冷启动基线；
- 长时运行内存/句柄趋势。









