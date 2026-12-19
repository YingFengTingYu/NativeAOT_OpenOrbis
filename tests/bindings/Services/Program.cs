using System;
using OpenOrbis.ShadPS4;
using Ethernet = OpenOrbis.Net.OrbisNetEtherAddr;

internal static unsafe class Program
{
    private static void Require(bool condition, string operation)
    {
        if (!condition) throw new InvalidOperationException(operation);
    }

    private static void Calendar()
    {
        Rtc.OrbisRtcDateTime date = new()
        {
            year = 2024, month = 2, day = 29, hour = 23, minute = 59, second = 59, microsecond = 789123
        };
        Rtc.OrbisRtcTick start = default, end = default;
        Require(Rtc.sceRtcCheckValid(&date) == 0, "valid date");
        Require(Rtc.sceRtcIsLeapYear(2024) == 1 && Rtc.sceRtcIsLeapYear(2100) == 0, "leap year");
        Require(Rtc.sceRtcGetDaysInMonth(2024, 2) == 29, "leap day");
        Require(Rtc.sceRtcGetTickResolution() == 1000000, "resolution");
        Require(Rtc.sceRtcGetTick(&date, &start) == 0, "to tick");
        Require(Rtc.sceRtcTickAddSeconds(&end, &start, 1) == 0 && end.tick - start.tick == 1000000, "add second");
        // v.0.21.0 returns 1 for <= and 0 for >.
        Require(Rtc.sceRtcCompareTick(&end, &start) == 0 && Rtc.sceRtcCompareTick(&start, &end) == 1, "compare");
        Rtc.OrbisRtcDateTime result = default;
        Require(Rtc.sceRtcSetTick(&result, &end) == 0, "from tick");
        Require(result.year == 2024 && result.month == 3 && result.day == 1 && result.hour == 0 &&
                result.minute == 0 && result.second == 0 && result.microsecond == 789123, "date rollover");
        Console.WriteLine("SERVICE rtc leap=2024 march=1 micros=789123");
    }

    private static bool Matches(sbyte* buffer, ReadOnlySpan<byte> expected) =>
        new ReadOnlySpan<byte>(buffer, expected.Length).SequenceEqual(expected);

    private static void Network()
    {
        Require(Net.sceNetInit() == 0, "net init");
        uint ipv4 = 0;
        sbyte* text = stackalloc sbyte[32];
        fixed (byte* loopback = "127.0.0.1\0"u8)
            Require(Net.sceNetInetPtonEx(2, (sbyte*)loopback, &ipv4, 0) == 1, "inet pton");
        Require(Net.sceNetInetNtop(2, &ipv4, text, 32) == text && Matches(text, "127.0.0.1\0"u8), "inet ntop");
        Ethernet address = default;
        fixed (byte* mac = "00:01:02:03:04:05\0"u8)
            Require(Net.sceNetEtherStrton((sbyte*)mac, &address) == 0, "ethernet input");
        Require(Net.sceNetEtherNtostr(&address, text, 32) == 0 && Matches(text, "00:01:02:03:04:05\0"u8),
                "ethernet output");
        Require(Net.sceNetEpollCreate(null, 1) < 0, "invalid epoll flags");
        int* error = Net.sceNetErrnoLoc();
        Require(error != null && *error != 0, "net errno");
        int poll;
        fixed (byte* name = "bindings\0"u8) poll = Net.sceNetEpollCreate((sbyte*)name, 0);
        Require(poll >= 0, "epoll create");
        try
        {
            Net.OrbisNetEpollEvent item = default;
            Require(Net.sceNetEpollWait(poll, &item, 1, 1000) == 0, "empty epoll");
        }
        finally { Require(Net.sceNetEpollDestroy(poll) == 0, "epoll destroy"); }
        Console.WriteLine("SERVICE net ipv4=loopback ethernet=roundtrip epoll=timeout");
    }

    private static void HttpUtilities()
    {
        sbyte* escaped = stackalloc sbyte[16];
        sbyte* decoded = stackalloc sbyte[16];
        ulong required = 0;
        fixed (byte* text = "A B\0"u8)
            Require(Http.sceHttpUriEscape(escaped, &required, 16, (sbyte*)text) == 0, "escape");
        Require(required == 6 && Matches(escaped, "A%20B\0"u8), "escaped URI");
        Require(Http.sceHttpUriUnescape(decoded, &required, 16, escaped) == 0, "unescape");
        Require(required == 4 && Matches(decoded, "A B\0"u8), "decoded URI");
        ReadOnlySpan<byte> status = "HTTP/1.1 204 No Content\r\n"u8;
        fixed (byte* line = status)
        {
            int major, minor, code;
            sbyte* phrase = null;
            ulong length = 0;
            Require(Http.sceHttpParseStatusLine((sbyte*)line, (ulong)status.Length, &major, &minor, &code,
                                                &phrase, &length) > 0, "status line");
            Require(major == 1 && minor == 1 && code == 204 && phrase == (sbyte*)line + 12 &&
                    length == 11 && Matches(phrase, " No Content"u8), "reason phrase");
        }
        Console.WriteLine("SERVICE http escape=roundtrip code=204 reason=verified");
    }

    private static void Commands()
    {
        // Exercise the encoders without submitting the buffer to the GPU.
        uint* words = stackalloc uint[256];
        uint* indices = stackalloc uint[] { 0, 1, 2 };
        Require(GnmDriver.sceGnmDispatchInitDefaultHardwareState(words, 256) == 256 && words[0] != 0, "dispatch init");
        Require(GnmDriver.sceGnmDispatchDirect(words, 8, 3, 5, 7, 0) < 0, "short command buffer");
        Require(GnmDriver.sceGnmDispatchDirect(words, 9, 3, 5, 7, 0) == 0, "dispatch");
        Require(words[1] == 3 && words[2] == 5 && words[3] == 7, "dispatch dimensions");
        Require(GnmDriver.sceGnmDrawIndex(words, 10, 3, (nuint)indices, 0, 0) == 0, "draw index");
        Require(words[1] == 3 && words[4] == 3 && words[2] == (uint)(nuint)indices &&
                words[3] == (ulong)indices >> 32, "draw address and length");
        Require(GnmDriver.sceGnmInsertPopMarker(words, 6) == 0, "pop marker");
        Console.WriteLine("SERVICE gnm dispatch=3x5x7 indices=3 short-buffer=rejected");
    }

    private static void Parameters()
    {
        Audio3d.OrbisAudio3dOpenParameters options = new() { num_beds = 99 };
        Require(Audio3d.sceAudio3dGetDefaultOpenParameters(&options) == 0, "audio defaults");
        Require(options.size_this == 32 && options.granularity == 256 && options.max_objects == 512 &&
                options.queue_depth == 2 && options.buffer_mode == 2 && options.num_beds == 99, "audio parameters");
        Console.WriteLine("SERVICE audio3d granularity=256 max-objects=512 bounded-write=32");
    }

    private static void Dialogs()
    {
        Require(CommonDialog.sceCommonDialogInitialize() == 0 && CommonDialog.sceCommonDialogIsUsed() == 0, "dialog init");
        Require(ErrorDialog.sceErrorDialogInitialize() == 0, "error init");
        Require(ErrorDialog.sceErrorDialogGetStatus() == 1 && ErrorDialog.sceErrorDialogUpdateStatus() == 1, "error status");
        Require(ErrorDialog.sceErrorDialogTerminate() == 0 && ErrorDialog.sceErrorDialogGetStatus() == 0, "error term");
        Require(SaveDataDialog.sceSaveDataDialogInitialize() == 0 && CommonDialog.sceCommonDialogIsUsed() == 1, "save init");
        Require(SaveDataDialog.sceSaveDataDialogGetStatus() == 1 &&
                SaveDataDialog.sceSaveDataDialogUpdateStatus() == 1, "save status");
        Require(SaveDataDialog.sceSaveDataDialogTerminate() == 0 && CommonDialog.sceCommonDialogIsUsed() == 0, "save term");
        Require(MsgDialog.sceMsgDialogGetStatus() == 0 && ImeDialog.sceImeDialogGetStatus() == 0, "idle dialogs");
        Console.WriteLine("SERVICE dialogs error=cycle save=cycle msg=idle ime=idle");
    }

    private static void SystemEvents()
    {
        SystemService.OrbisSystemServiceDisplaySafeAreaInfo info = default;
        SystemService.OrbisSystemServiceEvent message = default;
        Require(SystemService.sceSystemServiceGetDisplaySafeAreaInfo(&info) == 0 && info.ratio == 1f, "safe area");
        Require(SystemService.sceSystemServiceReceiveEvent(&message) == unchecked((int)0x80a10004), "empty events");
        Console.WriteLine("SERVICE system safe-area=1 events=empty");
    }

    private static int Main()
    {
        try
        {
            Calendar();
            Network();
            HttpUtilities();
            Commands();
            Parameters();
            Dialogs();
            SystemEvents();
            Console.WriteLine("SERVICES C# PASS exit=0");
            return 0;
        }
        catch (Exception error)
        {
            Console.WriteLine($"SERVICES C# FAIL {error.Message}");
            return 1;
        }
    }
}
