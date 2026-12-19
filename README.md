# NativeAOT_OpenOrbis

.NET 11 NativeAOT 的社区 PS4 自制程序移植。面向公开 OpenOrbis 工具链，不需要商业 SDK、固件或游戏。真机未验证。

[dotnet/runtime 基线](https://github.com/dotnet/runtime/commit/81b3306e17ccc2f3f29c7ffa492fa03a46fca299) 是 NativeAOT_libnx 首次移植的父提交。此仓库单独维护构建脚本和增量源码，不引入其他主机的运行时。

## 原生对照

Windows x64，在 PowerShell 7.3 以上执行。

```powershell
./eng/setup.ps1 -WithEmulator
./eng/build-probe.ps1
./eng/run-shadps4.ps1 ./artifacts/control/eboot.bin -Expect 'NATIVE PASS exit=0'
```

[OpenOrbis 与 LLVM 版本锁](eng/versions.json) 和 [shadPS4 版本锁](eng/shadps4.lock.json) 含下载链接与 SHA-256。运行器在单独目录写入完整日志和客体退出码。固定版本的 [shadPS4 exit 实现](https://github.com/shadps4-emu/shadPS4/blob/11557f2eb60b3b00712c8887c30852de7615d6df/src/core/libraries/kernel/process.cpp#L325-L328) 输出客体状态后触发断点，运行器还要求日志标志齐全、无其他严重错误且未超时。

依据 [AMD Family 16h 规格](https://www.amd.com/content/dam/amd/en/documents/archived-tech-docs/datasheets/53509_E-Series_Product_Data_Sheet.pdf#page=4) 和 [架构手册](https://www.amd.com/content/dam/amd/en/documents/archived-tech-docs/programmer-references/48751_16h_bkdg.pdf)，取 x86-64-v2 为保守基线。Jaguar 支持 AVX、F16C、BMI1，不依赖 AVX2、FMA、BMI2。探针读取的是模拟器向客体暴露的 CPUID 和 XCR0，本次宿主额外暴露后三项。
