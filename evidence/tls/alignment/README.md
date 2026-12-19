# ELF TLS 对齐回归

OpenOrbis v0.5.4 的原链接脚本只匹配 `.tdata` 和 `.tbss`。打开 `-fdata-sections` 后，编译器还会产生带变量名后缀的节。在引入一个 160 字节的线程局部错误缓冲区时，原脚本产生的 `PT_TLS` 从 `0x14df58` 开始，对齐要求是 16，内存大小为 384。LLD 给第一个 TLS 变量分配了相对线程指针 -392 的偏移，而模拟器只保留了 384 字节，导致托管程序在分配对象时退出。

[链接脚本](../../../eng/orbis-linker.ps1)将初始化数据和零填充区分别合并，并把模板末端对齐到 32 字节。固定版转换器会把 OELF 的 TLS 对齐设为 32，shadPS4 据此计算模板分配大小。单个变量仍只允许最多 16 字节的对齐要求。另一个原生对照中，六个子线程之一拿到的 TLS 地址除以 32 余 16。该模拟器版本为次级线程使用普通分配器，无法保证 32 字节起始地址。

[原生对照](../../../tests/native/tls.cpp)同时检查非零初值、零填充区、实际地址对齐、六个子线程的独立性和父线程的初始写入。见[模拟器日志](guest.log)、[客体退出码](result.json)、[ELF 审计](audit.log)和[静态检查正反例](fixtures.log)。真机未验证。

```powershell
./eng/setup.ps1 -WithEmulator
./eng/build-probe.ps1 -Probe tls
./eng/run-shadps4.ps1 ./artifacts/tls/eboot.bin -Expect 'TLS PASS exit=0'
./tools/OrbisAudit/Test-OrbisAudit.ps1
dotnet run --project ./tools/OrbisAudit -c Release -- ./artifacts/tls/tls.elf ./artifacts/tls/tls.oelf ./artifacts/tls/eboot.bin --map ./artifacts/tls/tls.map
```
