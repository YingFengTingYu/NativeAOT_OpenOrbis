# NativeAOT_OpenOrbis

在 Windows x64 上用 **.NET 11 和纯 C#** 编写 PS4 自制程序。安装本地工作负载后，使用 `dotnet new openorbis` 和 `dotnet publish` 默认生成一个包含程序、图标、标题和资源的 `.pkg`。需要单独的 `eboot.bin` 时加 `-p:OpenOrbisFormat=Eboot`。SDK 处理原生入口、运行时、导入选择、链接、SELF 转换、静态检查和打包。

**[下载 Windows x64 预览版 11.0.1-preview.4](https://github.com/YingFengTingYu/NativeAOT_OpenOrbis/releases/tag/v11.0.1-preview.4)** · [本版验收日志](evidence/preview.4) · [绑定覆盖表](evidence/bindings/coverage.md) · [第三方来源](NOTICE.md)

`net11.0-openorbis` 是社区工作负载注册的目标框架。名称指向实际使用的公开工具链，运行时标识为 `openorbis-x64`。微软和索尼均未提供此目标的官方支持。当前在固定版本的 shadPS4 上验证，**PS4 真机未验证**。无需商业 SDK、主机固件或游戏。

## 安装到系统 dotnet

在 Windows x64 安装 **.NET SDK 11.0.101**（含 11.0.1 运行时）和 **PowerShell 7.3 以上**。从[预发布页](https://github.com/YingFengTingYu/NativeAOT_OpenOrbis/releases/tag/v11.0.1-preview.4)下载 [install-openorbis.ps1](https://github.com/YingFengTingYu/NativeAOT_OpenOrbis/releases/download/v11.0.1-preview.4/install-openorbis.ps1) 和[校验文件](https://github.com/YingFengTingYu/NativeAOT_OpenOrbis/releases/download/v11.0.1-preview.4/install-openorbis.ps1.sha256)。在管理员 PowerShell 7 中核对脚本后安装一次。

已安装 preview.3 时，先关闭使用该工作负载的构建进程，再将下面的命令改为 `./install-openorbis.ps1 -System -Upgrade`。安装器只接受由配套脚本安装并通过归属检查的 preview.3，在新文件就绪后切换，失败时回滚。更早的版本需先用对应版本的安装器执行 `./install-openorbis.ps1 -System -Uninstall`。

```powershell
$expected = '17c73cc393eeb99bc0db0b199e582ce6415d6627a43f67e124d884b352b0647e'
if ((Get-FileHash ./install-openorbis.ps1).Hash -ne $expected) { throw 'SHA-256 mismatch' }
./install-openorbis.ps1 -System
```

此后在任意新开的普通终端中执行以下命令，无需激活脚本或另外配置工具链。

```powershell
dotnet workload list
dotnet new openorbis -n HelloPS4
cd HelloPS4
dotnet publish
```

输出为 `bin/Release/net11.0-openorbis/publish/HelloPS4.pkg`。系统安装与 Vita 和 libnx 共存。[本版验收](evidence/preview.4)覆盖 19 个模板应用、15 项原生对照、[6 项文件服务测试](tests/file-services)、18 个配置反例、两种发布格式切换，以及升级和卸载回滚。

- [安装器](install-openorbis.ps1)校验固定版本的 SDK ZIP、两个 NuGet 包、OpenOrbis v0.5.4 与 LLVM-MinGW 18.1.8。在 `%ProgramFiles%\dotnet` 下安装 SDK pack、模板和清单。工作负载 ID 为 `openorbis`，清单版本为 `11.0.1/11.0.100`，包版本为 `11.0.1-preview.4`。清单版本与 libnx 和 Vita 一致。`11.0.100` 表示 .NET SDK 功能带，宿主 SDK 版本为 `11.0.101`。
- Windows MSI 版 .NET 的安装记录写入 HKLM 的独立 `openorbis` 项。交叉编译器和目标库放在 pack 内，仅在发布子进程中生效。安装器不修改全局 PATH。此社区包没有微软发布的 MSI，请用同一脚本管理。在管理员 PowerShell 中运行 `./install-openorbis.ps1 -System -Uninstall` 卸载。关闭使用该包的构建进程后再操作。
- 无管理员权限时，可用 `-DotNetRoot 'C:/my-dotnet'` 代替 `-System`，为已有的文件版 .NET SDK 11.0.101 安装。也可以选下方独立安装方式。
- 离线安装用 `-Archive` 指定发布 ZIP，并用 `-ToolchainCache` 指定存放 `toolchain-llvm-18.tar.gz` 和 `llvm-mingw-20240619-ucrt-x86_64.zip` 的目录。[下载地址和校验值](eng/versions.json)已锁定。对下载脚本进行本地解锁前请核实来源与哈希。
- 模拟器单独安装。在源码仓库运行 `./eng/install-shadps4.ps1` 后，使用 `./eng/run-shadps4.ps1 <pkg 或 eboot.bin 路径>`。独立安装也可以直接提供模拟器和运行器。

## 独立目录安装

只想在一个终端使用预览版时，下载 ZIP 和对应的 `.sha256`，核对散列后解压。在解压目录用 `pwsh` 运行以下命令。安装目录须为空。

```powershell
$root = "$env:LOCALAPPDATA/NativeAOT_OpenOrbis/11.0.1-preview.4"
./install.ps1 -Root $root -WithEmulator
. "$root/activate.ps1"
dotnet new openorbis -n HelloPS4
dotnet publish ./HelloPS4 -c Release -o ./out
& "$root/run-shadps4.ps1" ./out/HelloPS4.pkg -Expect 'Hello from HelloPS4!'
```

安装器复制独立的 .NET CLI 并校验下载的 OpenOrbis 和 LLVM-MinGW。只编译时可省略 `-WithEmulator`。运行器需要 Vulkan 设备和约 9 GiB 可用系统提交额度。新终端重新运行 `. "$root/activate.ps1"` 即可。详见[安装说明](workload/README.md)和[从 ZIP 启动的结果](evidence/preview.4/zip)。

## 选择发布格式

应用使用 `Microsoft.NET.Sdk`，无需设置 RID、`PublishAot` 或 `--self-contained`。在模板项目目录运行以下命令，可分别保留两种输出。

```powershell
dotnet publish -o ./package
dotnet publish -p:OpenOrbisFormat=Eboot -o ./loose
```

- 默认的 `Pkg` 模式输出 `<程序集名>.pkg`。SDK 按 MSBuild 发布清单收集资源，校验包的完整性并解包比对可执行文件和每个应用资源的 SHA-256。中间目录的 `openorbis/package.json` 记录文件清单，以及包、可执行文件和图标的哈希。
- `Eboot` 模式也接受 `-p:OpenOrbisFormat=eboot.bin`。把 `eboot.bin` 和发布目录里的资源一起复制。
- 默认标题来自 `ApplicationTitle` 或程序集名。默认开发 ID 根据程序集名生成，可能与其他项目重复。可以显式设置 `OpenOrbisTitleId`、`OpenOrbisContentId`、`OpenOrbisTitle`、`OpenOrbisVersion`、`OpenOrbisIcon` 和本地化标题。包内路径限可打印 ASCII，中文源文件名可通过 `Link` 或 `TargetPath` 映射。详见[配置示例](workload/README.md#发布与运行)。

PKG 使用 [OpenOrbis 的公开工具](https://github.com/OpenOrbis/OpenOrbis-PS4-Toolchain/blob/b458dfd9d2f5c40aa249b127c9b9b4488afdc686/samples/SDL2/Makefile#L50-L75)生成，限自制软件。只向运行器传入可信的自建包。固定的 shadPS4 SDL 版通过可执行文件启动，运行器先校验并解包到测试输出目录的 `package/uroot`，再运行其中的 `eboot.bin`。这项测试没有验证主机安装流程。

可向运行器加上 `-GameArguments @('--frames','180')`。第一个应用参数会传到 C# 的 `args[0]`。最多传入 31 个应用参数，运行器会把这些参数写入测试日志，请勿传入隐私信息。

## C# 原生绑定

工作负载自动引用独立程序集 `OpenOrbis.Bindings.dll`。例如将下列代码保存为模板的 `Program.cs` 再次发布。

```csharp
using OpenOrbis;

var start = Kernel.sceKernelGetProcessTime();
if (Kernel.sceKernelUsleep(2000) != 0) return 1;
Console.WriteLine($"Elapsed {Kernel.sceKernelGetProcessTime() - start} us");
return 0;
```

SDK 根据 AOT 对象和原生对象中的未定义符号选择所需模块并核对导入库。使用已有绑定无需再写 P/Invoke 或链接配置。指针接口需在项目开启 `AllowUnsafeBlocks`，调用方负责缓冲区大小、固定、生命周期和返回码。[五模块样例](eng/ilc/BindingsProbe/Program.cs)演示手柄、音频、用户服务、系统状态和视频输出。[生成接口样例](eng/ilc/GeneratedProbe/Program.cs)演示时钟和 GNM 命令初始化。

| 验证层级 | 预览版结果 |
| --- | --- |
| 已映射并编译 | 55 个逐项审核接口、342 个直接从 OpenOrbis 头文件生成的接口和 175 个另行标记的 shadPS4 专用签名，共 34 个库 |
| ABI 与链接 | [387 项手写类型 ABI 检查](evidence/preview.4/abi.log)，[生成的 130 个布局和 512 个字段](evidence/bindings/generated-abi.log)。572 个导入均核对 .NET 元数据、导出和目标 ELF 链接 |
| 只编译和链接 | 专用绑定样例未执行的 497 个接口 |
| 模拟器已跑 | [四个专用样例](evidence/bindings)在 19 个库中调用 75 个接口。62 个核对了常规结果，11 个涉及占位或固定返回值，2 个只验证错误路径 |
| 真机未验证 | 全部模块 |

[按接口查执行状态](evidence/bindings/binding-status.csv) · [按声明查头文件和未映射原因](evidence/bindings/coverage.csv) · [按模块查静态核对结果](evidence/bindings/report.json)

静态清单记录 14,504 行，其中跳过 13,932 行。记录包含原型缺失、占位符和无法解析的声明，不能直接用来计算 API 覆盖率。397 个接口来自锁定的 OpenOrbis 头文件，另 175 个签名仅适用于[锁定的 shadPS4 版本](eng/shadps4.lock.json)。缺少可靠签名、目标导出或存在 ABI 冲突时保留原因。特权和安全敏感接口不在范围内。参见[生成器与布局检查](eng/bindings)、[静态导入检查](eng/bindings-audit)和[设备及服务验收](tests/bindings)。

## 模拟器验收

[本版的 19 项 PKG 发布测试](evidence/preview.4/summary.json)和[15 项原生对照](evidence/preview.4/native)记录了每次运行的镜像 SHA-256、预期值、客体退出码和宿主状态。每个 SDK 测试都通过同一模板和发布路径构建。以下项目均为**模拟器已跑，真机未验证**。

| 项目 | 实际观察 |
| --- | --- |
| [原生基线](evidence/preview.4/native/control/guest.log) | 读取 CPUID 与 XCR0，验证堆栈、回调、线程、TLS 析构和内存映射 |
| [托管入口与 GC](eng/ilc/Smoke/Program.cs) | 强制压缩回收，检查计数增加、弱引用死亡、保留数组逐字节不变 |
| [线程、异常、泛型、回调](evidence/preview.4/sdk/Smoke/guest.log) | 子线程独立的值和引用 TLS，跨帧 throw/catch/finally，泛型方法，C# → C → C# 返回 42 |
| [GC 压力](evidence/preview.4/sdk/GcStress/guest.log)与[委托](evidence/preview.4/sdk/Delegates/guest.log) | 递归、自旋和多入口循环中的回收，1,100 个闭包跨 GC，原生线程嵌套反向调用，终结器 |
| [异常对照](evidence/preview.1/exceptions)与[尾调用](evidence/preview.4/sdk/TailDispatch/guest.log) | 原生故障与托管显式检查分开记录。托管空引用、除零、溢出和泛型虚调用通过 |
| [后台 GC](evidence/preview.4/sdk/BackgroundGC/guest.log) | 十轮并发 Gen2 回收，检查在写入的对象及引用 |
| [原生算术信号](evidence/preview.4/native/signals/guest.log)与[托管硬件异常](evidence/preview.4/sdk/HardwareArithmetic/guest.log) | x64 整数除法触发 28 次真实异常，在主线程、子线程及 GC 后检查 catch/finally |
| [IPv4](evidence/preview.4/sdk/NetProbe/guest.log)与[原生对照](evidence/preview.4/native/net/guest.log) | TCP 连接、取消读取、64 次双向收发、轮询、EOF、拒绝连接，以及 UDP 收发 |
| [宿主随机源](evidence/preview.4/sdk/EntropyProbe/guest.log) | 仅可信模拟器会话显式启用，核对长缓冲区、并发 8,192 个 GUID 与启动参数 |
| [ICU](evidence/preview.4/sdk/Globalization/guest.log) | 623 个具体区域性、大小写、数字和日期、排序、NFC、IDN、时区 ID 转换及并行切换 |
| [存储与 PRX](tests/storage) | 应用自带的 PRX、临时目录、时间戳、共享文件视图、私有副本、匿名映射和 32 轮回收 |
| [系统服务](evidence/preview.4/sdk/SystemProbe/guest.log)与[平台限制](evidence/preview.4/sdk/PlatformProbe/guest.log) | 控制台、线程池、定时器、UTC、文件读写、复制、重命名和不支持能力的错误路径 |
| [反例](evidence/preview.4/rejections.json) | 18 组错误的包元数据、资源路径、发布或 ILC 配置被拒绝 |

两个原生负例保留非零退出码。原链接脚本未收集 Clang 的构造器，退出 51。[链接修正](eng/orbis-linker.ps1)后构造器探针退出 0。另一个探针在 [unlink 返回成功后仍能查到文件](evidence/preview.4/native/unlink/guest.log)，退出 40，托管文件层对此报告 I/O 错误。

固定版本 [shadPS4 的 exit 实现](https://github.com/shadps4-emu/shadPS4/blob/11557f2eb60b3b00712c8887c30852de7615d6df/src/core/libraries/kernel/process.cpp#L325-L328) 打印客体退出码后触发断点，Windows 宿主状态为 `0x80000003`。运行器要求精确匹配这条退出日志、预期客体状态和所有检查标志，同时拒绝超时及其他严重错误。仅有断点不算成功。每次测试使用独立配置和日志目录。

## 代码生成和运行时

- 目标程序和 ILC 的产品标识为 `11.0.1-openorbis`。实际源码版本由 [runtime 提交锁](eng/versions.json)决定。
- [runtime 基线 81b3306](https://github.com/dotnet/runtime/commit/81b3306e17ccc2f3f29c7ffa492fa03a46fca299) 与 NativeAOT_libnx 首次移植前的提交相同。由该版本构建 ILC、Windows 交叉 RyuJIT、目标运行时、4 个私有程序集和目标的 System.Security.Cryptography。其余框架托管 DLL 取自[锁定的 .NET 11.0.1 包](eng/ilc/ilc.lock.json)。只提取托管库，不引入 Linux 的原生对象。
- [ILC 目标](eng/ilc/generate-target.ps1)接受 `--targetos:openorbis --targetarch:x64`，复用 RyuJIT 的 FreeBSD System V x64 ELF ABI。固定 `base,-optimistic`、128 位向量和非内联 TLS。原生代码使用 `x86_64-ps4-elf` 和保守的 `x86-64-v2`。目标端由 [OpenOrbis 平台层](native)提供线程、ELF TLS、16 KiB 页的直接内存映射、同步、时钟、文件和 DWARF 展开。
- [AMD Family 16h 规格](https://www.amd.com/content/dam/amd/en/documents/archived-tech-docs/datasheets/53509_E-Series_Product_Data_Sheet.pdf#page=4)及[架构手册](https://www.amd.com/content/dam/amd/en/documents/archived-tech-docs/programmer-references/48751_16h_bkdg.pdf)用于核对 Jaguar。支持 AVX、F16C、BMI1，不能依赖 AVX2、FMA、BMI2。本次模拟器的 CPUID 额外暴露了后三项。发布时逐个检查原生和托管可执行节，拒绝不兼容指令、无效解码和待人工确认的指令。静态检查的边界见 [OrbisAudit](tools/OrbisAudit)。
- [示例审计](evidence/preview.4/sdk/Smoke/audit.log)验证原始 ELF 无解释器，依赖仅为 Orbis 导入库，链接图中的 CRT 与静态 libc 来自 OpenOrbis。转换后 OELF 的解释器为 `/libexec/ld-elf.so.1`，依赖为 `.prx`。检查器还比对映射范围、零填充、TLS、SELF 头和对应段内容。未误链宿主 Linux libc 或其动态加载器。

### 运行时选项

普通 C# 项目可以按需设置标准 MSBuild 属性。

```xml
<PropertyGroup>
  <ConcurrentGarbageCollection>true</ConcurrentGarbageCollection>
  <InvariantGlobalization>false</InvariantGlobalization>
</PropertyGroup>
```

默认关闭后台 GC，采用不变区域性。完整区域性会额外静态链接 ICU 78.1 和数据，分发时请保留 SDK 包里的 `notices/LICENSE-ICU.txt`。时区 ID 转换不表示目标系统具备完整的时区数据库。

开发环境中需要 `Guid.NewGuid()`、`RandomNumberGenerator.Fill` 或 `ClientWebSocket` 时，仅对本机可信程序使用运行器的 `-HostEntropy`。以下命令从仓库根目录运行，前提是已执行 `./eng/setup.ps1 -WithEmulator`。

```powershell
dotnet new openorbis -n RngDemo -o ./artifacts/RngDemo
Copy-Item ./eng/ilc/EntropyProbe/Program.cs ./artifacts/RngDemo/Program.cs
dotnet publish ./artifacts/RngDemo -o ./artifacts/RngDemo/out
./eng/run-shadps4.ps1 ./artifacts/RngDemo/out/RngDemo.pkg -HostEntropy -Expect 'ENTROPY.CS PASS exit=0' -GameArguments @('keep','two words')
```

运行器通过本机 IPv4 回环连接按需提供 Windows 系统随机源产生的数据。连接标记是公开的会话标识。仅用于可信开发环境，不能用于生产凭据或不受信任的共享主机。未主动启用时，安全随机数 API [明确报错](evidence/preview.4/sdk/PlatformProbe/guest.log)。模拟器内置的随机源不满足该要求。

### 当前边界

- [文件锁和存储空间](tests/file-services)支持进程内协作式区间锁、已挂载目录枚举及已挂载存档的容量和剩余配额。锁不跨进程，也不会强制阻止普通读写。对缺少真实统计的挂载点，查询容量会报错。管道仍不可用。

- 工作站 GC 可以选择并发或非并发，未启用服务器 GC。GC 安全点覆盖已测循环和递归路径。默认 `OpenOrbisGcRegionSizeMiB` 为 512，可设置为 64 至 4096 之间的 2 的幂。委托反向调用使用预编译的只读可执行跳板，容量有限。
- 支持托管展开、编译器显式空引用检查和已验证的整数算术故障。模拟器未提供可靠的访存故障地址，非法原生指针等错误仍可能终止进程。
- 已测 IPv4 回环 TCP、UDP 和本地 `ws://`。IPv6 传输、TLS、HTTPS、WSS 和真机安全随机源尚未验证或不可用。[SHA-256 路径](evidence/preview.4/sdk/HashProbe/guest.log)在处理增量输入时需缓冲数据。绑定存在不代表对应 BCL 功能可用。
- [应用内 PRX 与映射](tests/storage)有明确限制。模拟器的卸载为占位，文件共享写映射的范围按 16 KiB 上取整后须在文件之内。文件可见性已测，断电持久性未验证。
- [WindEngine PS4 后端](https://github.com/YingFengTingYu/WindEngine/tree/main/src/platforms/WindEngine.Platforms.PS4)和 [Flipside 离线与联机回归](https://github.com/YingFengTingYu/FlipsideReloaded/tree/main/tests/Flipside.PS4.Replay)分别在各自仓库维护，SDK 不包含游戏或素材。

## 从源码复现

在未激活其他社区工作负载的 Windows x64 PowerShell 7.3 以上终端，准备 .NET SDK 11.0.101、Git、Python 3.10 以上、tar.exe，以及带 x64 C++ 工具、CMake 和 Ninja 的 Visual Studio。构建脚本使用 vswhere 定位工具。首次构建需要访问 GitHub 和 NuGet。建议使用短路径和新的输出目录。

只跑原生对照可执行以下命令。

```powershell
./eng/setup.ps1 -WithEmulator
./eng/build-probe.ps1
./eng/run-shadps4.ps1 ./artifacts/control/eboot.bin -Expect 'NATIVE PASS exit=0'
```

完整流程先构建锁定的 ICU4C，再跑原生测试和审计反例，再生成绑定、构建目标运行时及编译器、安装工作负载并用模板发布各项测试。默认自动取出指定 runtime 提交，已有对应干净源码时可传 `-Runtime`。

```powershell
$out = 'C:/oo/build'
$cache = 'C:/oo/cache'
./eng/build.ps1 -Artifacts $out -ToolchainCache $cache -Test -Jobs 4
./eng/collect-results.ps1 -Artifacts $out -Destination "$out/evidence"
./eng/release.ps1 -Artifacts $out
$zip = (Get-ChildItem "$out/release/*.zip").FullName
./eng/test-release.ps1 -Zip $zip -Out "$out/zip-test" -ToolchainCache $cache
```

[工具链锁](eng/versions.json)固定 OpenOrbis v0.5.4、LLVM-MinGW 18.1.8 和 ICU4C 78.1。[模拟器锁](eng/shadps4.lock.json)固定 shadPS4 Windows SDL v.0.21.0 及二进制 SHA-256。每项测试保留 `guest.log` 和 `result.json`，完整运行日志在输出目录的 `user/log/` 下。可复现构建和测试步骤，未保证不同机器重新编译产生逐字节相同的二进制。

以下可选诊断会在模拟器中刻意运行原生空指针和算术故障。脚本要求故障类别与日志匹配，并保留缺少客体退出码的原始失败记录。

```powershell
./eng/setup.ps1 -Root $cache -WithEmulator
./eng/ilc/test-implicit-exceptions.ps1 -Ilc "$out/ilc/bin/ilc/ilc.exe" `
    -Pack "$out/ilc/pack/runtimes/linux-x64" -Runtime "$out/native" `
    -Out "$out/fault-tests" -IncludeFaultControls
```
