# 文件区域锁与存档容量

Windows x64 复现需要带 shadPS4 的独立 SDK、匹配 [versions.json](../../eng/versions.json) 的 .NET runtime 源码和 PowerShell 7.3 以上版本。将 `$Sdk` 设为安装目录，`$Runtime` 设为 runtime 源码根目录，从本仓库根目录执行。两个输出目录需为新路径。

```powershell
./tests/file-services/test.ps1 -Sdk $Sdk -Runtime $Runtime -Out ./artifacts/file-check
./tests/file-services/collect.ps1 -Out ./artifacts/file-check -Destination ./artifacts/file-evidence
```

原生对照先运行。三个托管项目都由 `dotnet new openorbis` 创建并用 `dotnet publish` 生成 PKG。只有存档样例需要 SDK 提供的指针绑定，所有项目均无需原生源文件或手工链接参数。每次运行都使用独立模拟器用户目录，存档随测试目录一起清理。导出仅包含日志、退出码、包元数据和导入审计。

## 验证记录

本次记录使用独立 SDK 的本地测试副本，替换了本轮构建的 `mapping.c.o`、`mount.c.o` 及对应链接和工具链校验配置。模拟器为 Windows 版 shadPS4 `v.0.21.0`。下列项目均在模拟器已跑，真机未验证。

| 入口 | 来宾退出码 | 实际结果 |
| --- | ---: | --- |
| [纯原生系统调用](../../evidence/file-services/raw/guest.log) | 41 | 预期负例。无效 fd 的锁操作返回成功，`fstatvfs` 的块数和单位为零，`pipe` 没有产生可用描述符。[模拟器日志](../../evidence/file-services/raw/stubs.log)明确标记四个占位入口 |
| [C 直接测试 PAL](../../evidence/file-services/pal/guest.log) | 0 | 三个句柄按 1024 次操作与逐字节参考模型比对，包含 360 次冲突。验证访问模式、无效参数、溢出、已关闭句柄 |
| [C 直接查询存档](../../evidence/file-services/mount/guest.log) | 0 | 96 个 32 KiB 块，写入一块后可用块从 96 变为 95，卸载后查询失败 |
| [LockProbe](../../evidence/file-services/LockProbe/guest.log) | 0 | 多读者、写冲突、拆分区间、长度为零、重命名、文件关闭后映射存活、两个线程同时竞争 |
| [DriveProbe](../../evidence/file-services/DriveProbe/guest.log) | 0 | 纯 BCL 程序枚举可用挂载，核对不支持的容量和文件系统查询，拒绝未挂载存档 |
| [QuotaProbe](../../evidence/file-services/QuotaProbe/guest.log) | 0 | SDK 挂载一个测试存档，`DriveInfo` 和原生查询一致。可用字节从 3145728 变为 3112960，卸载后抛出 `DriveNotFoundException` |

## 使用边界

- `FileStream.Lock(position, length)` 和 `Unlock` 为同一进程内的协作式锁，只对经本运行时打开且主动请求锁的普通文件句柄生效。读句柄可共享，具有写权限的流独占重叠区间。冲突立即抛出 `IOException`，原生错误为 `EAGAIN`。不阻止未加锁的普通读写、直接原生 I/O 或外部进程。现有的整文件 `FileShare` 处理保持独立。
- 同一文件的判断依据为内核当前返回的设备号和 inode。锁归打开句柄所有，支持部分解锁、区间合并和长度为零时覆盖后续增长的区域。关闭文件会释放其锁，即使仍存在活动映射。手工包装的外部 fd 和匿名内存对象不提供区域锁。详见 [C# 样例](Program.cs)。
- `DriveInfo.GetDrives()` 只列出可访问的 `/app0`、`/temp`、`/data`、`/download0` 和已挂载的 `/savedata0` 至 `/savedata15`，不代为挂载。固定模拟器没有有效的 `statvfs`，文件系统格式和普通挂载的容量明确返回 `ENOTSUP`。`DriveType` 对已有挂载返回 `Unknown`。
- 对存档根路径，`TotalSize` 为应用配额，`AvailableFreeSpace` 和 `TotalFreeSpace` 均来自存档服务的可用块计数。每次查询重新读数，不推算宿主磁盘空间。见[存档样例](Quota.cs)和[已核对的模拟器 ABI](../../eng/bindings/shadps4/SaveData.h)。只使用文件锁的程序不会引入 `libSceSaveData`，可对比 [LockProbe](../../evidence/file-services/LockProbe/audit.log) 与 [DriveProbe](../../evidence/file-services/DriveProbe/audit.log) 的依赖。
- 本轮没有启用匿名管道。模拟器的 `pipe` 不能产生有效的管道端点。
