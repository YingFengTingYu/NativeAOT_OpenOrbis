// OpenOrbis v0.5.4, orbis/SystemService.h and orbis/_types/sys_service.h
using System.Runtime.InteropServices;

namespace OpenOrbis;

public enum OrbisSystemServiceParamId : int
{
    ORBIS_SYSTEM_SERVICE_PARAM_ID_LANG = 1,
    ORBIS_SYSTEM_SERVICE_PARAM_ID_DATE_FORMAT = 2,
    ORBIS_SYSTEM_SERVICE_PARAM_ID_TIME_FORMAT = 3,
    ORBIS_SYSTEM_SERVICE_PARAM_ID_TIME_ZONE = 4,
    ORBIS_SYSTEM_SERVICE_PARAM_ID_SUMMERTIME = 5,
    ORBIS_SYSTEM_SERVICE_PARAM_ID_SYSTEM_NAME = 6,
    ORBIS_SYSTEM_SERVICE_PARAM_ID_GAME_PARENTAL_LEVEL = 7,
    ORBIS_SYSTEM_SERVICE_PARAM_ID_ENTER_BUTTON_ASSIGN = 1000,
}

public enum OrbisSystemParamDateFormat : int
{
    ORBIS_SYSTEM_PARAM_DATE_FORMAT_YYYYMMDD = 0,
    ORBIS_SYSTEM_PARAM_DATE_FORMAT_DDMMYYYY = 1,
    ORBIS_SYSTEM_PARAM_DATE_FORMAT_MMDDYYYY = 2,
}

public enum OrbisSystemParamTimeFormat : int
{
    ORBIS_SYSTEM_PARAM_TIME_FORMAT_12HOUR = 0,
    ORBIS_SYSTEM_PARAM_TIME_FORMAT_24HOUR = 1,
}

public enum OrbisSystemParamGameParentalLevel : int
{
    ORBIS_SYSTEM_PARAM_GAME_PARENTAL_OFF = 0,
    ORBIS_SYSTEM_PARAM_GAME_PARENTAL_LEVEL01 = 1,
    ORBIS_SYSTEM_PARAM_GAME_PARENTAL_LEVEL02 = 2,
    ORBIS_SYSTEM_PARAM_GAME_PARENTAL_LEVEL03 = 3,
    ORBIS_SYSTEM_PARAM_GAME_PARENTAL_LEVEL04 = 4,
    ORBIS_SYSTEM_PARAM_GAME_PARENTAL_LEVEL05 = 5,
    ORBIS_SYSTEM_PARAM_GAME_PARENTAL_LEVEL06 = 6,
    ORBIS_SYSTEM_PARAM_GAME_PARENTAL_LEVEL07 = 7,
    ORBIS_SYSTEM_PARAM_GAME_PARENTAL_LEVEL08 = 8,
    ORBIS_SYSTEM_PARAM_GAME_PARENTAL_LEVEL09 = 9,
    ORBIS_SYSTEM_PARAM_GAME_PARENTAL_LEVEL10 = 10,
    ORBIS_SYSTEM_PARAM_GAME_PARENTAL_LEVEL11 = 11,
}

public enum OrbisSystemParamEnterButtonAssign : int
{
    ORBIS_SYSTEM_PARAM_ENTER_BUTTON_ASSIGN_CIRCLE = 0,
    ORBIS_SYSTEM_PARAM_ENTER_BUTTON_ASSIGN_CROSS = 1,
}

public enum OrbisSystemParamLanguage : int
{
    ORBIS_SYSTEM_PARAM_LANG_JAPANESE = 0,
    ORBIS_SYSTEM_PARAM_LANG_ENGLISH_US = 1,
    ORBIS_SYSTEM_PARAM_LANG_FRENCH = 2,
    ORBIS_SYSTEM_PARAM_LANG_SPANISH = 3,
    ORBIS_SYSTEM_PARAM_LANG_GERMAN = 4,
    ORBIS_SYSTEM_PARAM_LANG_ITALIAN = 5,
    ORBIS_SYSTEM_PARAM_LANG_DUTCH = 6,
    ORBIS_SYSTEM_PARAM_LANG_PORTUGUESE_PT = 7,
    ORBIS_SYSTEM_PARAM_LANG_RUSSIAN = 8,
    ORBIS_SYSTEM_PARAM_LANG_KOREAN = 9,
    ORBIS_SYSTEM_PARAM_LANG_CHINESE_T = 10,
    ORBIS_SYSTEM_PARAM_LANG_CHINESE_S = 11,
    ORBIS_SYSTEM_PARAM_LANG_FINNISH = 12,
    ORBIS_SYSTEM_PARAM_LANG_SWEDISH = 13,
    ORBIS_SYSTEM_PARAM_LANG_DANISH = 14,
    ORBIS_SYSTEM_PARAM_LANG_NORWEGIAN = 15,
    ORBIS_SYSTEM_PARAM_LANG_POLISH = 16,
    ORBIS_SYSTEM_PARAM_LANG_PORTUGUESE_BR = 17,
    ORBIS_SYSTEM_PARAM_LANG_ENGLISH_GB = 18,
    ORBIS_SYSTEM_PARAM_LANG_TURKISH = 19,
    ORBIS_SYSTEM_PARAM_LANG_SPANISH_LA = 20,
    ORBIS_SYSTEM_PARAM_LANG_ARABIC = 21,
    ORBIS_SYSTEM_PARAM_LANG_FRENCH_CA = 22,
    ORBIS_SYSTEM_PARAM_LANG_CZECH = 23,
    ORBIS_SYSTEM_PARAM_LANG_HUNGARIAN = 24,
    ORBIS_SYSTEM_PARAM_LANG_GREEK = 25,
    ORBIS_SYSTEM_PARAM_LANG_ROMANIAN = 26,
    ORBIS_SYSTEM_PARAM_LANG_THAI = 27,
    ORBIS_SYSTEM_PARAM_LANG_VIETNAMESE = 28,
    ORBIS_SYSTEM_PARAM_LANG_INDONESIAN = 29,
}

[System.Flags]
public enum LaunchApp_Flag : uint
{
    LaunchApp_None = 0,
    LaunchApp_SkipLaunch = 1,
    LaunchApp_SkipResume = 1,
    LaunchApp_SkipSystemUpdate = 2,
    LaunchApp_RebootPatchInstall = 4,
    LaunchApp_VRMode = 8,
    LaunchApp_NonVRMode = 16,
}

[StructLayout(LayoutKind.Sequential)]
public struct LncAppParam
{
    public uint size, user_id, app_opt;
    public ulong crash_report;
    public LaunchApp_Flag LaunchAppCheck_flag;
}

/// <summary>
/// The documented prefix in shadPS4 11557f2, system/systemservice.h lines 86–94.
/// The final reserved[] has no declared length. This size only covers the prefix.
/// Use SystemService.GetStatus for a zeroed scratch buffer.
/// </summary>
[StructLayout(LayoutKind.Sequential)]
public struct OrbisSystemServiceStatus
{
    public int event_num;
    public byte is_system_ui_overlaid;
    public byte is_in_background_execution;
    public byte is_cpu_mode7_cpu_normal;
    public byte is_game_live_streaming_on_air;
    public byte is_out_of_vr_play_area;
}

public static unsafe partial class SystemService
{
    [DllImport("SceSystemService", ExactSpelling = true, CallingConvention = CallingConvention.Cdecl)]
    public static extern int sceSystemServiceHideSplashScreen();

    [DllImport("SceSystemService", ExactSpelling = true, CallingConvention = CallingConvention.Cdecl)]
    public static extern int sceSystemServiceParamGetInt(int paramId, int* value);

    [DllImport("SceSystemService", ExactSpelling = true, CallingConvention = CallingConvention.Cdecl)]
    public static extern int sceSystemServiceParamGetString(int paramId, byte* buf, nuint bufSize);

    [DllImport("SceSystemService", ExactSpelling = true, CallingConvention = CallingConvention.Cdecl)]
    public static extern int sceSystemServiceGetAppIdOfBigApp();

    [DllImport("SceSystemService", ExactSpelling = true, CallingConvention = CallingConvention.Cdecl)]
    public static extern int sceSystemServiceGetAppIdOfMiniApp();

    [DllImport("SceSystemService", ExactSpelling = true, CallingConvention = CallingConvention.Cdecl)]
    public static extern int sceSystemServiceKillApp(uint appid, int opt, int method, int reason);

    [DllImport("SceSystemService", ExactSpelling = true, CallingConvention = CallingConvention.Cdecl)]
    public static extern int sceSystemServiceLoadExec(byte* path, byte** args);

    /// <summary>Raw shadPS4 ABI. Only the first nine bytes are known to be written by this build.</summary>
    /// <remarks>OpenOrbis v0.5.4 lacks a prototype. See shadPS4 11557f2, systemservice.cpp lines 1778–1794.</remarks>
    [DllImport("SceSystemService", ExactSpelling = true, CallingConvention = CallingConvention.Cdecl)]
    public static extern int sceSystemServiceGetStatus(OrbisSystemServiceStatus* status);

    /// <summary>Returns the verified status prefix. The reserved tail has no public size.</summary>
    public static int GetStatus(out OrbisSystemServiceStatus status)
    {
        // The extra capacity is defensive scratch space, not a claim about the hardware ABI.
        System.Span<byte> storage = stackalloc byte[256];
        storage.Clear();
        fixed (byte* p = storage)
        {
            int result = sceSystemServiceGetStatus((OrbisSystemServiceStatus*)p);
            status = result == 0 ? *(OrbisSystemServiceStatus*)p : default;
            return result;
        }
    }
}
