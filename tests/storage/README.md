# 应用内 PRX 与存储

在 Windows x64 上安装带模拟器的独立 SDK，并把 `$Sdk` 设为其安装目录。从仓库根目录运行以下 PowerShell 命令。两个输出目录均需是新路径。

```powershell
./tests/storage/test.ps1 -Sdk $Sdk -Out ./artifacts/storage-test
./tests/storage/collect.ps1 -Out ./artifacts/storage-test -Destination ./artifacts/storage-evidence
```

脚本先构建一个只有加法函数的 OpenOrbis 自制库和两个 C 对照程序，再从 `dotnet new openorbis` 创建独立项目，执行 `dotnet publish`，校验 PKG 并用 shadPS4 启动解出的程序。脚本核对两边使用的 PRX 文件哈希及加载日志，并对托管主程序执行 ELF 审计。模块对象文件另做指令检查。

下面的数据出自独立 SDK `11.0.1-preview.3` 和 Windows 版 shadPS4 `v.0.21.0`。所有项目均为真机未验证。

| 验收项 | 模拟器结果 | 证据 |
| --- | --- | --- |
| C 对照 | 已跑，退出 0。检查动态导出、排他创建、时间戳、文件共享视图和直接内存别名 | [日志](../../evidence/storage/native/guest.log) |
| C# 模板发布的 PKG | 已跑，退出 0。检查 PRX、文件复制、移动时的覆盖规则、临时目录、时间戳和映射生命周期 | [日志](../../evidence/storage/managed/guest.log) · [ELF 审计](../../evidence/storage/managed/audit.log) · [32 轮分配和释放](../../evidence/storage/managed/reuse.json) |
| 文件删除负例 | 已跑，退出 40。打开与关闭状态下的 `sceKernelUnlink`、POSIX `unlink` 和 C `remove` 都返回成功，但路径仍在。C# `File.Delete` 抛出 `IOException`，错误为 `EIO` | [原生日志](../../evidence/storage/unlink/guest.log) · [退出码](../../evidence/storage/unlink/result.json) |

预期退出 40 表示复现了指定版本的模拟器缺陷。若更新模拟器后删除成功，需要重新核对原生对照与托管断言。[导出脚本](collect.ps1) 会核对程序、包和模块的哈希，只保存测试摘要。构建和模拟器目录可在导出后清理。

## 临时目录和文件时间戳

`Path.GetTempPath()` 默认返回 Orbis 的 `/temp/`，也可使用 `TMPDIR` 环境变量指定已存在且可写的目录。`Path.GetTempFileName()` 以排他方式创建空文件，`Directory.CreateTempSubdirectory()` 创建新目录。名称用来避免冲突，不应当作保密凭证。测试使用隔离的模拟器用户目录，文件不会写入用户已有的存档目录。

`File.SetLastAccessTimeUtc` 和 `File.SetLastWriteTimeUtc` 支持按路径或 `SafeFileHandle` 调用。PAL 把纳秒转换成内核接受的微秒。Windows 版 shadPS4 通过 `_wutime64` 写入，实测回读精度为秒。未对创建时间做额外承诺。空目录可删除。文件删除仍受模拟器的 `unlink` 问题影响，删除后仍存在同一个文件时报告 I/O 错误。

## 纯 C# 调用已有自制库

将可信的 OpenOrbis 自制库放在项目的 `plugins` 子目录中，用户项目只需把文件作为发布内容。SDK 的内置 OpenOrbis 绑定继续使用静态导入。

```xml
<ItemGroup>
  <None Update="plugins/*.prx" CopyToPublishDirectory="Always" />
</ItemGroup>
```

```csharp
using System.Runtime.InteropServices;

Console.WriteLine(Add(17, 25));

[DllImport("/app0/plugins/storage.prx", EntryPoint = "storage_add")]
static extern int Add(int left, int right);
```

也可显式使用 `NativeLibrary.Load("plugins/storage.prx")` 和 `NativeLibrary.GetExport`，并在使用完成后调用 `NativeLibrary.Free`。见[两条调用路径](Program.cs)。需要原生函数指针的样例开启了 `AllowUnsafeBlocks`。

- 加载范围限定在 `/app0` 内，接受相对路径或完整路径，使用正斜杠。文件名由英文字母、数字、下划线、短横线和点组成，扩展名为小写 `.prx`，各路径段不能以点开头或结尾。全路径最多 255 字节。
- 公开的 libkernel 接口处理模块启动和导出查找。加载前检查 SELF 容器与内嵌 ELF 的基本格式。开发者应确保模块来源可信，并使用正确的调用约定和参数类型。不会搜索系统库或可写目录，也不提供全局默认符号查找。
- shadPS4 v.0.21.0 在日志中把 `sceKernelStopUnloadModule` 标为占位。程序会释放托管调用所持的 PAL 句柄，并请求内核停止模块。模块是否实际卸载、终止函数是否执行均未验证。真机未验证。

## MemoryMappedFile

可直接使用 .NET 的文件映射接口。例如读取打包资源的指定区间。

```csharp
using System.IO.MemoryMappedFiles;

using var mapped = MemoryMappedFile.CreateFromFile("/app0/plugins/storage.prx",
    FileMode.Open, null, 0, MemoryMappedFileAccess.Read);
using var bytes = mapped.CreateViewAccessor(16389, 32, MemoryMappedFileAccess.Read);
Console.WriteLine(bytes.ReadByte(0));
```

| 类型 | 实现与边界 |
| --- | --- |
| 只读文件 | 使用 `sceKernelMmap`，支持任意偏移和末尾短页。Windows 版模拟器会把只读映射初始化成文件内容副本，无法保证其他句柄的后续修改可见。单个只读视图按页对齐后的大小最多为 32 位无符号整数可表示的长度 |
| 共享读写文件 | 同一文件上的读写视图可共享数据。Windows 模拟器要求读写描述符的视图按 16 KiB 向上取整后仍在文件内，超出时返回 `ENOTSUP`，保持文件长度。只读资源建议显式指定 `MemoryMappedFileAccess.Read` |
| 刷新和生命周期 | `Flush()` 对读写文件调用 `sceKernelFsync` 后逐段读取并核实内容，包括非页对齐偏移。模拟器的 `msync` 是占位。验证覆盖文件可见性，未验证断电持久性。已创建的视图在父映射和文件句柄释放后仍可用 |
| `CopyOnWrite` | 创建视图时立即复制，私有修改不会回写。每个视图额外占用相应大小的灵活内存 |
| `CreateNew(null, size)` | 由可共享的直接内存支持。视图映射整个物理分配并暴露指定区间，最后一个引用释放时回收。C# 测试连续申请、读写和释放 32 轮。Unix 框架会为可写匿名映射生成 GUID，测试脚本只为自行构建的可信样例启用 `-HostEntropy`。只读匿名映射和文件映射无需该参数 |

匿名对象句柄只供 .NET 映射层使用，不能作为 libkernel 文件描述符传给其他库。命名映射、跨进程共享、可执行映射、描述符继承以及手动传入未经 PAL 打开的文件描述符均不支持。原生控制对照了共享文件读回、文件游标、直接内存别名和释放顺序。
