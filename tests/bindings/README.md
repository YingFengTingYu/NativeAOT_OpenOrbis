# OpenOrbis 绑定动态验收

先安装包含新版 `OpenOrbis.Bindings` 的独立工作负载和固定版 shadPS4。在仓库根目录用 PowerShell 7.3 以上运行，`$sdk` 指向安装目录。每次指定不存在的新输出目录。

```powershell
./tests/bindings/test-devices.ps1 -Sdk $sdk -Out ./artifacts/devices
```

[原生对照](Devices/native.c)和[纯 C# 样例](Devices/Program.cs)分别启动，使用相互独立的模拟器用户目录。脚本先验证原生调用，再执行 `dotnet new openorbis` 和 `dotnet publish`，检查 PKG、解包、运行，核对包和可执行文件哈希。C# 项目只启用不安全代码，无需自定义原生入口、导入声明或链接参数。

设备样例用默认关闭的键鼠设置验证断开状态、错误句柄及错误数量，创建专用存档并核对 96 块容量，普通卸载后检查重复卸载报错。不会接管输入，也不会访问已有存档。模拟器自述为 `STUBBED` 或 `DUMMY` 的调用单独标记。备份卸载仅测试错误路径。设备事件、真实存档备份和真机行为均未据此确认。

脚本的 `evidence` 子目录保留精简输出、退出码、实际链接和执行分级。完整模拟器日志可能包含本机信息，留在本地测试目录。静态生成检查见[绑定生成器](../../eng/bindings)及[导入审计](../../eng/bindings-audit)。
