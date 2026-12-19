# OpenOrbis.Bindings 自动生成

生成器使用锁定的 [OpenOrbis v0.5.4](https://github.com/OpenOrbis/OpenOrbis-PS4-Toolchain/releases/tag/v0.5.4) 公开头文件与同包的导入库。目标是游戏使用的静态 C 接口。Windows x64 需要 .NET SDK 11.0.101、PowerShell 7.3 以上和仓库锁定的 LLVM-MinGW 18.1.8。生成、交叉检查和 C# 验证只用本地文件，无需安装 Python 或 libclang。

使用 SDK 的 `activate.ps1` 设置当前进程环境，或按仓库说明准备工具链。在仓库根目录指定独立的生成目录。

```powershell
./eng/bindings/generate.ps1 -Output ./artifacts/bindings/generated
./eng/bindings/Test-Bindings.ps1 -Output ./artifacts/bindings/tests
```

`-Toolchain` 默认读取 `OO_PS4_TOOLCHAIN`，指向包含 `include` 和 `lib` 的根目录。`-Llvm` 接受包含 `clang.exe` 和 `llvm-nm.exe` 的目录，默认取 PATH 中首个 clang。`-Jobs` 控制并行处理的头文件数量，默认 3。工具会核对归档中 `include/` 的全部文件与 `lib/*.so` 的组合 SHA-256。锁值由按序号排序的相对路径、换行和对应文件的 SHA-256 原始字节依次计算，路径用 `/` 分隔。

## 产物和验收

- 输出目录下的 `*.g.cs` 可并入允许 unsafe 的 C# 项目。重复生成会清理带本生成器标记的过期模块。请保留生成源在构建输出目录内。
- `coverage.csv` 按模块和符号唯一记录 `module,header,symbol,reason,profile,headerRejection`。只有 `reason` 为空才表示生成。`profile` 区分原始声明与仅适用于固定模拟器的 ABI。后一类在 `headerRejection` 保留拒绝 OpenOrbis 原声明的原因。缺少可解析 C 声明的头可用空 `symbol` 记录头级原因。手工映射 Pad、AudioOut、UserService、SystemService、VideoOut 不重复计入。
- 同级 `generated.work/` 中的 `abi.csv` 汇总各模块，`native/` 保存 C 断言与解析诊断，`checks/` 保存 C# 验证代码，`managed-abi.log` 记录宿主测试。使用别的输出目录名时，工作目录同样加 `.work` 后缀。
- 自动处理 159 个头共 13,811 条记录，其中 342 个导入直接来自 OpenOrbis 公开 C 原型，175 个使用下述模拟器专用声明。生成阶段共核对 130 项类型布局、512 项字段，包括两个命名空间共享的布局。自测会比较两次生成的文件，覆盖不同并发数、目录名中的空格、过期文件、未复核的 ABI 改动和多类拒绝项。
- 合并 693 条手工核对记录中的 55 个导入后，SDK 记录 14,504 条，覆盖 34 个实际链接库、572 个绑定。SystemService 的手写接口和生成接口在两个命名空间中各有分工，主键始终是库名与符号。
- 这些数值代表编译、导出和 ABI 检查。模拟器实际调用范围以对应探针日志为准。真机未验证。

## ABI 边界

Clang 以 `--target=x86_64-ps4-elf` 和 GNU C11 解析 AST。禁用宿主 include 路径，预先引入同包的整数、大小和布尔类型。仅接受直接声明、有完整参数原型且出现在对应 `.so` 动态导出表的符号。生成的 C 文件使用 `__builtin_types_compatible_p`、静态断言及目标常量表，检查函数原型、标量宽度和符号位、大小、对齐及字段偏移。托管侧独立编译并实际测量类型与字段的内存位置。内核虚拟内存查询中的单比特字段还需 Clang 的位布局输出。

命名保留原始 C 符号，类型嵌入相应模块，例如 `OpenOrbis.Kernel.OrbisKernelSwVersion` 和 `OpenOrbis.GnmDriver.OrbisGnmDrawFlags`。C `char*` 映射为 `sbyte*`，`uint8_t*` 为 `byte*`，`size_t` 为 `nuint`，C 布尔量使用单字节值。调用约定为 Cdecl。回调使用 unmanaged 函数指针。调用方持有并固定所需缓冲区，负责字符串编码、空终止、对象生命周期和检查原生返回码。

不完整结构只作为具名指针目标，禁止按值分配或解引用。pthread 的不透明存储按目标大小与对齐生成，其内部成员不对外开放。USB 零长尾数组只暴露偏移。GNM 绘制标志通过公开联合体的 `asuint` 成员传递。

## 拒绝项

空参数列表 `f()`、可变参数、未确认的占位、缺少导出、未经审查的模块、特权及敏感接口均不生成。对 `JpegEnc.h` 中引用不存在类型的单行声明，先记录拒绝，再对删除该行的临时副本重新解析。不会修改工具链原件或生成猜测的替代签名。

`Conflicts.cs` 保存与 [shadPS4 v.0.21.0 对应固定提交的公开实现](https://github.com/shadps4-emu/shadPS4/tree/11557f2eb60b3b00712c8887c30852de7615d6df/src/core/libraries) 逐项复核时发现的冲突。例子包括 RTC 日历的微秒字段、pthread 属性存储、目录 stat 布局和 GNM 绘制参数。原始 `OpenOrbis` 命名空间继续拒绝这些声明。

## 仅限 shadPS4 的补充绑定

`OpenOrbis.ShadPS4` 是显式选择的独立命名空间。它只收录 OpenOrbis v0.5.4 已有同名头文件记录及同库导出、且固定的模拟器确实有可核对实现的函数。签名和布局来自[独立编写的 ABI 描述](shadps4/)，只用于模拟器，未经验证的真机应用请勿依赖。每项必须列入 `review.json`，且生成器会检查 [source-check.json](shadps4/source-check.json) 中已经过源码比对的声明哈希。SDK 不含模拟器源码或实现。

例如，键盘读取用 `OpenOrbis.ShadPS4.Keyboard.ReadState(handle, out var state)`。固定模拟器只更新键数与键码，可能按全部 512 个 SDL 扫描码写入。封装在临时缓冲区中保留完整空间，只返回前 32 个键。原始 `sceKeyboardReadState` 的输出指针也必须指向扩展缓冲区。SaveData 挂载使用 64 字节并按 8 字节对齐的结果结构，保留挂载点和目录名与原有绑定的互操作。初始化参数用空指针，状态值按 OpenOrbis 约定保留完整的 32 位错误码。

| 模块和数量 | 使用范围 |
|---|---|
| Keyboard 1、Mouse 4、SaveData 5 | [设备与挂载样例](../../tests/bindings/Devices/Program.cs)演示与 `OpenOrbis.Keyboard`、`OpenOrbis.SaveData` 共用的类型及调用。 |
| GnmDriver 36 | 命令编码的长度单位为 32 位字。调用方需自行保证缓冲区大小、对齐及地址有效期。 |
| Net 19、Http 31 | 地址转换与事件队列、URI 与 HTTP。IPv4 转换的 flags 保持 0。 |
| Rtc 34 | `OrbisRtcDateTime.microsecond` 为 32 位。固定模拟器的 `sceRtcGetTick` 可能改动输入，建议传副本。其 `sceRtcCompareTick(a,b)` 返回 `a <= b` 的布尔值。 |
| Audio3d 15、AudioIn 5 | Audio3d 核对两种实现的共同 ABI。打开输入与实际录音未验证。 |
| CommonDialog 2、ErrorDialog 5、SaveDataDialog 7、MsgDialog 1、ImeDialog 8、SystemService 2 | 生命周期、状态、安全区及事件查询。输入法的 `Init`、`GetResult` 仍取自 `OpenOrbis.ImeDialog`，前者的扩展参数可传 `null`。 |

完整原型见[核对记录](shadps4/source-check.json)及每个模块的 C 声明。[服务样例](../../tests/bindings/Services/Program.cs)使用显式命名空间与固定长度缓冲区。网络地址、存档路径及输入法等共享类型优先使用基础命名空间，不必强制转换两份相似结构。

重新核对时使用 Python 3.10+、Git 和锁定工具链。下面的 `$source` 是包含目标提交的公开 shadPS4 源码仓库。脚本仅从对应 Git 对象读取，验证 SysV 调用约定、函数注册、参数、返回类型、结构体大小、对齐及所列字段的偏移、宽度和类型，并校验 SDL 头文件的哈希。Clang 只通过标准输入接收临时声明。重新生成不会将模拟器源文件写入 SDK。

类型比对会递归处理指针、数组和回调签名。三处标量差异逐字段锁定，分别为系统事件的原始字节缓冲区、鼠标连接标志的单字节布尔值、输入法用户 ID 的 32 位位模式。后者在 OpenOrbis 的结构里为无符号整数，在模拟器里为有符号整数。

```powershell
$sdl = 'https://raw.githubusercontent.com/shadexternals/sdl3/d5af35e3fbb5bb6555ed00e69740d52af2a4e877/include/SDL3/SDL_scancode.h'
New-Item -ItemType Directory -Force ./artifacts/bindings | Out-Null
Invoke-WebRequest $sdl -OutFile ./artifacts/bindings/SDL_scancode.h
python -B eng/bindings/verify-shadps4.py --source $source --scancodes ./artifacts/bindings/SDL_scancode.h --out ./artifacts/bindings/source-check.json
git diff --no-index eng/bindings/shadps4/source-check.json ./artifacts/bindings/source-check.json
```
