using System;
using System.Runtime.InteropServices;
using OpenOrbis;

internal static unsafe partial class Abi
{
    [StructLayout(LayoutKind.Sequential)]
    private struct WithLeadingByte<T> where T : unmanaged
    {
        public byte Padding;
        public T Value;
    }

    private static uint Align<T>() where T : unmanaged
    {
        WithLeadingByte<T> item = default;
        return (uint)((byte*)&item.Value - (byte*)&item);
    }

    private static void Emit(string key, uint value) => Console.WriteLine($"ABI {key} {value}");

    private static int Main()
    {
        byte* bytes = stackalloc byte[256];
        new Span<byte>(bytes, 256).Fill(0xa5);
        OrbisSystemServiceStatus* status = (OrbisSystemServiceStatus*)bytes;
        int result = SystemService.sceSystemServiceGetStatus(status);
        if (result != 0 || status->event_num < 0) return 1;
        if (status->is_system_ui_overlaid != 0 || status->is_in_background_execution != 0 ||
            status->is_cpu_mode7_cpu_normal != 1 || status->is_game_live_streaming_on_air != 0 ||
            status->is_out_of_vr_play_area != 0) return 2;
        for (int i = 9; i < 256; ++i)
            if (bytes[i] != 0xa5) return 3;
        Console.WriteLine("STATUS 9 bytes written, bytes 9..255 untouched");
        EmitChecks();
        Console.WriteLine("BINDINGS ABI C# PASS exit=0");
        return 0;
    }
}
