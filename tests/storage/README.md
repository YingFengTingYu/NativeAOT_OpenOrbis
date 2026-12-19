# 应用内 PRX 与存储

在 Windows x64 上使用已安装的独立 SDK，运行 `./tests/storage/test.ps1 -Sdk $Sdk`。脚本先构建一个只有加法函数的 OpenOrbis 自制库和一个 C 对照程序，再从 `dotnet new openorbis` 创建独立项目，执行 `dotnet publish`，校验 PKG 并用 shadPS4 启动解出的程序。脚本核对两边使用的 PRX 文件哈希及加载日志，并对托管主程序执行 ELF 审计。模块对象文件另做指令检查。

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
