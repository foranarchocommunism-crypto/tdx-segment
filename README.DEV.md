# TDXSegment 开发说明

[使用说明](docs/user/usage.md) · [算法图解](docs/algorithm/guide.md) · [验证与性能](docs/release/validation.md) · [接口协议](docs/development/interface.md) · [架构](docs/development/architecture.md) · [打包](docs/development/build.md)

Windows C++17，MSVC 静态运行库，兼容通达信 RegisterTdxFunc。正式公式保留原笔表达式，线段输入为逐 K 线的笔端点、高价和低价。事件数组由 DLL 一次写回，公式分别绘制笔与已确认段。

| 函数 | 输入 | 用途 |
|---|---|---|
| 1 | PENEVENT、H、L | 正式策略 43/13/13，供 02 至 04 使用 |
| 99 | PENEVENT、H、L | 01 接线自检和错误定位 |
| 2 | PENEVENT、H、L | 43/13/9 实验 |
| 10、11 | C、DAY、C 和 H、L、上下文 | 05 [笔迁移对照](docs/development/pen-migration.md)，实机与通达信存在差异 |

## 在仓库根目录构建

需要支持 C++17 的 Visual Studio、CMake 和 Python 3.12。只构建 DLL 时使用 `-DllOnly`，不需要 Python。

```powershell
./scripts/build.ps1 -BuildRoot build/v1
./scripts/test.ps1 -BuildRoot build/v1
python -X utf8 -B scripts/check_public_tree.py
./scripts/check_formula_identifiers.ps1
```

验证入口在 `tests`，Python 实现在 `reference`。更改判定时同步审计与事件对拍，新增最小复现例，检查方向镜像与前缀时序。开发数据和商用参考 DLL 不进公共仓库。

## 实际 DLL 基准

在对应架构的 VS 开发命令行运行。输入文件依次存放窗口，每窗为一个小端 int32 长度，接三组该长度的小端 float32 数组，依次为标记、最高和最低。路径按实际位置替换。第一列 DLL 编号 0 是基线，1 是候选。返回 9 表示预检输出不一致。

```powershell
cl.exe /nologo /O2 /MT /utf-8 /EHsc /DNOMINMAX /Icompat/tdx /Fobuild/bench.obj /Febuild/bench.exe tests/benchmark_dll.cpp
./build/bench.exe snapshot.bin 11424 5 baseline.dll candidate.dll
```

原始回放输入保存在开发归档。公开用户可自行提供相同格式的合法端点序列。性能测试需先确认实际窗口数，使用相同输入、位数与构建类型。公开的回归按固定种子生成，无需私有数据。

[参与贡献](CONTRIBUTING.md) · [来源](docs/release/provenance.md) · [MIT](LICENSE) · [持续集成](https://github.com/foranarchocommunism-crypto/tdx-segment/actions)
