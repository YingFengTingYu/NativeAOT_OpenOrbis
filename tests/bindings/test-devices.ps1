#requires -Version 7.3
[CmdletBinding()]
param(
    [Parameter(Mandatory)][string]$Out,
    [string]$Sdk,
    [string]$Runner = "$PSScriptRoot/../../eng/run-shadps4.ps1",
    [switch]$ControlOnly
)
$expected = @(
    'DEVICE keyboard disabled=1 invalid-handle=rejected',
    'DEVICE mouse disconnected=1 invalid-count=rejected',
    'DEVICE save blocks=96 invalid-request=rejected unmounted=rejected'
)

$calls = @('sceKeyboardInit','sceKeyboardOpen','sceKeyboardReadState','sceKeyboardClose','sceMouseInit',
           'sceMouseOpen','sceMouseRead','sceMouseClose','sceSaveDataInitialize3','sceSaveDataMount2',
           'sceSaveDataGetMountInfo','sceSaveDataUmount','sceSaveDataUmountWithBackup','sceSaveDataTerminate',
           'sceUserServiceInitialize','sceUserServiceGetInitialUser','sceUserServiceTerminate')
# Include DUMMY annotations from the locked source even when filtered at the default log level.
$placeholders = @('sceKeyboardInit','sceKeyboardOpen','sceKeyboardReadState','sceKeyboardClose',
                  'sceMouseOpen','sceMouseRead','sceMouseClose','sceUserServiceInitialize','sceUserServiceTerminate')
& "$PSScriptRoot/run-probe.ps1" @PSBoundParameters -Name Devices -TitleId BIND00001 `
    -Libraries SceUserService,SceKeyboard,SceMouse,SceSaveData -Expected $expected -Calls $calls `
    -Placeholders $placeholders -ErrorOnly 'sceSaveDataUmountWithBackup'
