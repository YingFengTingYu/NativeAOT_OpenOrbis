# OpenOrbis binding checks

The audit reads .NET metadata and links one PS4 x64 ELF address table per module. It does not call the APIs or validate signatures, struct layouts, emulator behavior or hardware.

SDK module map and library SHA-256 checks verified.

Verified 572 of 572 imports across 34 linked modules. The manifests contain 572 generated rows and 13932 skipped rows. Modules with only skipped rows appear in report.json.

175 imports use separately reviewed shadPS4 ABI declarations. See the profile and headerRejection columns in coverage.csv.

| Module | Generated | Skipped | DLL imports | Exports found | ELF link | Verified imports | Executed |
|---|---:|---:|---:|---:|---|---:|---:|
| SceAudio3d | 15 | 16 | 15 | 15 | verified | 15 | 0 |
| SceAudioIn | 5 | 12 | 5 | 5 | verified | 5 | 0 |
| SceAudioOut | 11 | 54 | 11 | 11 | verified | 11 | 0 |
| SceAudiodec | 6 | 1 | 6 | 6 | verified | 6 | 0 |
| SceCommonDialog | 2 | 0 | 2 | 2 | verified | 2 | 0 |
| SceErrorDialog | 8 | 0 | 8 | 8 | verified | 8 | 0 |
| SceGnmDriver | 47 | 72 | 47 | 47 | verified | 47 | 0 |
| SceHttp | 59 | 46 | 59 | 59 | verified | 59 | 0 |
| SceImeDialog | 10 | 4 | 10 | 10 | verified | 10 | 0 |
| SceJpegDec | 5 | 0 | 5 | 5 | verified | 5 | 0 |
| SceJpegEnc | 2 | 2 | 2 | 2 | verified | 2 | 0 |
| SceKeyboard | 5 | 11 | 5 | 5 | verified | 5 | 0 |
| SceMouse | 4 | 1 | 4 | 4 | verified | 4 | 0 |
| SceMsgDialog | 10 | 0 | 10 | 10 | verified | 10 | 0 |
| SceNet | 52 | 122 | 52 | 52 | verified | 52 | 0 |
| SceNetCtl | 1 | 2 | 1 | 1 | verified | 1 | 0 |
| SceNpCommon | 3 | 185 | 3 | 3 | verified | 3 | 0 |
| SceNpManager | 2 | 166 | 2 | 2 | verified | 2 | 0 |
| SceNpTrophy | 8 | 19 | 8 | 8 | verified | 8 | 0 |
| ScePad | 15 | 70 | 15 | 15 | verified | 15 | 0 |
| ScePngDec | 4 | 1 | 4 | 4 | verified | 4 | 0 |
| ScePngEnc | 4 | 0 | 4 | 4 | verified | 4 | 0 |
| SceRtc | 34 | 5 | 34 | 34 | verified | 34 | 0 |
| SceSaveData | 13 | 22 | 13 | 13 | verified | 13 | 0 |
| SceSaveDataDialog | 7 | 3 | 7 | 7 | verified | 7 | 0 |
| SceScreenShot | 2 | 10 | 2 | 2 | verified | 2 | 0 |
| SceSsl | 1 | 203 | 1 | 1 | verified | 1 | 0 |
| SceSysmodule | 3 | 9 | 3 | 3 | verified | 3 | 0 |
| SceSystemService | 10 | 67 | 10 | 10 | verified | 10 | 0 |
| SceUsbd | 38 | 24 | 38 | 38 | verified | 38 | 0 |
| SceUserService | 10 | 330 | 10 | 10 | verified | 10 | 0 |
| SceVideoOut | 11 | 117 | 11 | 11 | verified | 11 | 0 |
| SceZlib | 4 | 1 | 4 | 4 | verified | 4 | 0 |
| kernel | 161 | 177 | 161 | 161 | verified | 161 | 0 |
