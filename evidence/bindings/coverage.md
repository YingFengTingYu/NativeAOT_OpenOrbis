# OpenOrbis binding checks

The audit reads .NET metadata and links one PS4 x64 ELF address table per module. It does not call the APIs or validate signatures, struct layouts, emulator behavior or hardware.

SDK module map and library SHA-256 checks verified.

Verified 397 of 397 imports across 28 linked modules. The manifests contain 397 generated rows and 14107 skipped rows. Modules with only skipped rows appear in report.json.

| Module | Generated | Skipped | DLL imports | Exports found | ELF link | Verified imports | Executed |
|---|---:|---:|---:|---:|---|---:|---:|
| SceAudioOut | 11 | 54 | 11 | 11 | verified | 11 | 0 |
| SceAudiodec | 6 | 1 | 6 | 6 | verified | 6 | 0 |
| SceErrorDialog | 3 | 5 | 3 | 3 | verified | 3 | 0 |
| SceGnmDriver | 11 | 108 | 11 | 11 | verified | 11 | 0 |
| SceHttp | 28 | 77 | 28 | 28 | verified | 28 | 0 |
| SceImeDialog | 2 | 12 | 2 | 2 | verified | 2 | 0 |
| SceJpegDec | 5 | 0 | 5 | 5 | verified | 5 | 0 |
| SceJpegEnc | 2 | 2 | 2 | 2 | verified | 2 | 0 |
| SceKeyboard | 4 | 12 | 4 | 4 | verified | 4 | 0 |
| SceMsgDialog | 9 | 1 | 9 | 9 | verified | 9 | 0 |
| SceNet | 33 | 141 | 33 | 33 | verified | 33 | 0 |
| SceNetCtl | 1 | 2 | 1 | 1 | verified | 1 | 0 |
| SceNpCommon | 3 | 185 | 3 | 3 | verified | 3 | 0 |
| SceNpManager | 2 | 166 | 2 | 2 | verified | 2 | 0 |
| SceNpTrophy | 8 | 19 | 8 | 8 | verified | 8 | 0 |
| ScePad | 15 | 70 | 15 | 15 | verified | 15 | 0 |
| ScePngDec | 4 | 1 | 4 | 4 | verified | 4 | 0 |
| ScePngEnc | 4 | 0 | 4 | 4 | verified | 4 | 0 |
| SceSaveData | 8 | 27 | 8 | 8 | verified | 8 | 0 |
| SceScreenShot | 2 | 10 | 2 | 2 | verified | 2 | 0 |
| SceSsl | 1 | 203 | 1 | 1 | verified | 1 | 0 |
| SceSysmodule | 3 | 9 | 3 | 3 | verified | 3 | 0 |
| SceSystemService | 8 | 69 | 8 | 8 | verified | 8 | 0 |
| SceUsbd | 38 | 24 | 38 | 38 | verified | 38 | 0 |
| SceUserService | 10 | 330 | 10 | 10 | verified | 10 | 0 |
| SceVideoOut | 11 | 117 | 11 | 11 | verified | 11 | 0 |
| SceZlib | 4 | 1 | 4 | 4 | verified | 4 | 0 |
| kernel | 161 | 177 | 161 | 161 | verified | 161 | 0 |
