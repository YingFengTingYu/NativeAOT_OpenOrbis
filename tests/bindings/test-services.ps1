#requires -Version 7.3
[CmdletBinding()]
param(
    [Parameter(Mandatory)][string]$Out,
    [string]$Sdk,
    [string]$Runner = "$PSScriptRoot/../../eng/run-shadps4.ps1",
    [switch]$ControlOnly
)
$expected = @(
    'SERVICE rtc leap=2024 march=1 micros=789123',
    'SERVICE net ipv4=loopback ethernet=roundtrip epoll=timeout',
    'SERVICE http escape=roundtrip code=204 reason=verified',
    'SERVICE gnm dispatch=3x5x7 indices=3 short-buffer=rejected',
    'SERVICE audio3d granularity=256 max-objects=512 bounded-write=32',
    'SERVICE dialogs error=cycle save=cycle msg=idle ime=idle',
    'SERVICE system safe-area=1 events=empty'
)
$libraries = @('SceRtc','SceNet','SceHttp','SceGnmDriver','SceAudio3d','SceCommonDialog',
               'SceErrorDialog','SceSaveDataDialog','SceMsgDialog','SceImeDialog','SceSystemService')
$calls = @(
    'sceRtcCheckValid','sceRtcIsLeapYear','sceRtcGetDaysInMonth','sceRtcGetTickResolution',
    'sceRtcGetTick','sceRtcTickAddSeconds','sceRtcCompareTick','sceRtcSetTick',
    'sceNetInit','sceNetInetPtonEx','sceNetInetNtop','sceNetEtherStrton','sceNetEtherNtostr',
    'sceNetEpollCreate','sceNetErrnoLoc','sceNetEpollWait','sceNetEpollDestroy',
    'sceHttpUriEscape','sceHttpUriUnescape','sceHttpParseStatusLine',
    'sceGnmDispatchInitDefaultHardwareState','sceGnmDispatchDirect','sceGnmDrawIndex',
    'sceGnmInsertPopMarker','sceAudio3dGetDefaultOpenParameters',
    'sceCommonDialogInitialize','sceCommonDialogIsUsed',
    'sceErrorDialogInitialize','sceErrorDialogGetStatus','sceErrorDialogUpdateStatus','sceErrorDialogTerminate',
    'sceSaveDataDialogInitialize','sceSaveDataDialogGetStatus','sceSaveDataDialogUpdateStatus','sceSaveDataDialogTerminate',
    'sceMsgDialogGetStatus','sceImeDialogGetStatus',
    'sceSystemServiceGetDisplaySafeAreaInfo','sceSystemServiceReceiveEvent'
)
& "$PSScriptRoot/run-probe.ps1" @PSBoundParameters -Name Services -TitleId BIND00002 `
    -Libraries $libraries -Expected $expected -Calls $calls `
    -Placeholders 'sceSystemServiceGetDisplaySafeAreaInfo' -ErrorOnly 'sceSystemServiceReceiveEvent'
