// Public-source compatibility review against shadPS4 11557f2eb60b3b00712c8887c30852de7615d6df.
// The emulator is used only to reject questionable declarations. Do not generate
// any replacement signature from it. See README.md for source locations.
static class Conflicts
{
    public static string Rejection(string symbol, string prototype)
    {
        if (prototype.Contains("OrbisPthreadMutexattr") || prototype.Contains("OrbisPthreadCondattr") ||
            prototype.Contains("OrbisPthreadBarrierattr") || prototype.Contains("OrbisPthreadRwlockattr"))
            return "pthread attribute storage is too small or under-aligned for the emulator handle";
        if (symbol.StartsWith("sceRtcTickAdd", StringComparison.Ordinal))
            return "RTC tick output declared as a calendar pointer";
        return symbol switch
        {
            "sceRtcCheckValid" or "sceRtcGetTick" or "sceRtcSetTick" or "sceRtcGetCurrentClockLocalTime" =>
                "RTC calendar layout conflict (14 vs 16 bytes)",
            "sceKernelStat" or "sceKernelFstat" => "stat mode width and timestamp offsets differ",
            "sceKernelAllocateMainDirectMemory" or "sceKernelAvailableDirectMemorySize" or
            "sceKernelAvailableFlexibleMemorySize" => "scalar instead of output pointer",
            "sceKernelWritev" => "missing vector count",
            "sceKernelGetdirentries" or "sceKernelGetdents" => "directory I/O widths differ",
            "sceKernelMkdir" => "mode width differs",
            "sceKernelCheckedReleaseDirectMemory" or "scePthreadGetaffinity" or "scePthreadAttrSetschedparam" or
            "scePthreadAttrSetinheritsched" or "sceNetPoolDestroy" or "sceSaveDataGetMountInfo" =>
                "void instead of status return",
            "sceGnmDrawIndex" or "sceGnmSetEmbeddedPsShader" => "different GNM parameter count",
            "sceGnmDrawIndirect" => "SGPR offset width differs",
            "sceHttpReadData" or "sceNetEtherNtostr" or "sceZlibInitialize" or "sceUsbdControlTransfer" =>
                "length parameter width differs",
            "sceJpegEncQueryMemorySize" or "scePngDecQueryMemorySize" =>
                "query declaration has extra parameters",
            "sceKeyboardReadState" => "keyboard timestamp width and alignment differ",
            "sceSaveDataInitialize3" => "integer instead of pointer argument",
            "sceSaveDataMount" or "sceSaveDataMount2" => "mount result storage conflict (60 vs 64 bytes)",
            "sceUsbdFreeDeviceList" or "sceUsbdFillIsoTransfer" or "sceUsbdGetStringDescriptorAscii" =>
                "different USB parameter count",
            "sceUsbdGetDeviceList" => "USB return width differs",
            _ => ""
        };
    }
}
