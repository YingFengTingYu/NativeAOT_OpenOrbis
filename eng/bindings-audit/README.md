# 绑定导入审计

在仓库根目录运行。需要 Python 3.10 或更高版本、.NET 11 SDK 和仓库锁定的 LLVM 与 OpenOrbis 工具链。设置 `OO_PS4_TOOLCHAIN` 并把 LLVM 的 `bin` 目录加入 `PATH`，也可以显式传入 `--toolchain` 与 `--llvm-bin`。

```powershell
python -B eng/bindings-audit/audit.py --assembly "$package/lib/OpenOrbis.Bindings.dll" --coverage "$package/coverage.csv" --modules "$package/modules.json" --out artifacts/bindings-audit
python -B eng/bindings-audit/selftest.py --out artifacts/bindings-audit-tests
```

用 `$package` 指向 `eng/build-bindings.ps1` 的输出目录。也可省略 `--modules` 并传入多份清单，例如 `--coverage first.csv generated.csv`。每份 `coverage.csv` 都需有 `module,header,symbol,reason` 四列。`reason` 为空的行应与 DLL 中的 P/Invoke 逐项对应。传入 `modules.json` 后还会核对发包使用的模块名、导入符号和对应库的 SHA-256。命令成功时退出码为 0，审计失败时为 1。

1. 元数据读取器直接解析 PE 和 ECMA-335 表。它校验命名空间、公开静态类、方法名、目标模块、入口点、`ExactSpelling` 与 Cdecl 调用约定。工具不加载待审 DLL。只有[逐项列出的模拟器绑定](../bindings/shadps4/review.json)可以出现在 `OpenOrbis.ShadPS4` 命名空间，而且必须保留 OpenOrbis 原声明的拒绝原因。其他绑定必须属于 `OpenOrbis`。
2. 每个模块独立检查 `lib<module>.so` 的公开动态函数导出。例如 `ScePad` 对应 `libScePad.so`，`kernel` 对应 `libkernel.so`。
3. Clang 为该模块的导入生成 x64 PS4 地址表。LLD 只链接目标模块，禁止未解析符号。审计检查 ELF 的唯一 `DT_NEEDED`、未定义动态函数符号和逐项 `R_X86_64_64` 地址重定位，并拒绝动态解释器或额外搜索路径。地址表没有程序入口，不能作为应用运行。

`coverage.md` 汇总模块，`imports.csv` 逐项列出托管方法和 C 入口。`report.json` 保留输入哈希、方法元数据、清单位置、模块检查结果和失败原因。每个模块的 `imports.s`、`imports.o`、`imports.elf`、链接日志和 ELF 检查结果保存在 `modules/` 下。

**验证导入只说明符号可由指定 OpenOrbis 链接库解析。** 本工具不调用任何 API，不能确认参数类型、结构体布局、模拟器实现或真机行为。ABI 校验与实际调用日志需单独保存。自测包含清单错误、调用约定错误、跨库错误映射和 ELF 检查的反例。
