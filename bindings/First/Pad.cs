// OpenOrbis v0.5.4, orbis/Pad.h and orbis/_types/pad.h
using System.Runtime.InteropServices;

namespace OpenOrbis;

[System.Flags]
public enum OrbisPadButton : uint
{
    ORBIS_PAD_BUTTON_L3 = 0x0002,
    ORBIS_PAD_BUTTON_R3 = 0x0004,
    ORBIS_PAD_BUTTON_OPTIONS = 0x0008,
    ORBIS_PAD_BUTTON_UP = 0x0010,
    ORBIS_PAD_BUTTON_RIGHT = 0x0020,
    ORBIS_PAD_BUTTON_DOWN = 0x0040,
    ORBIS_PAD_BUTTON_LEFT = 0x0080,
    ORBIS_PAD_BUTTON_L2 = 0x0100,
    ORBIS_PAD_BUTTON_R2 = 0x0200,
    ORBIS_PAD_BUTTON_L1 = 0x0400,
    ORBIS_PAD_BUTTON_R1 = 0x0800,
    ORBIS_PAD_BUTTON_TRIANGLE = 0x1000,
    ORBIS_PAD_BUTTON_CIRCLE = 0x2000,
    ORBIS_PAD_BUTTON_CROSS = 0x4000,
    ORBIS_PAD_BUTTON_SQUARE = 0x8000,
    ORBIS_PAD_BUTTON_TOUCH_PAD = 0x100000,
}

// The OpenOrbis header uses these two lower-case struct names.
#pragma warning disable CS8981
[StructLayout(LayoutKind.Sequential)]
public struct stick
{
    public byte x, y;
}

[StructLayout(LayoutKind.Sequential)]
public struct analog
{
    public byte l2, r2;
}
#pragma warning restore CS8981

[StructLayout(LayoutKind.Sequential)]
public struct vec_float3
{
    public float x, y, z;
}

[StructLayout(LayoutKind.Sequential)]
public struct vec_float4
{
    public float x, y, z, w;
}

[StructLayout(LayoutKind.Sequential)]
public unsafe struct OrbisPadTouch
{
    public ushort x, y;
    public byte finger;
    public fixed byte pad[3];
}

[System.Runtime.CompilerServices.InlineArray(Pad.ORBIS_PAD_MAX_TOUCH_NUM)]
public struct OrbisPadTouchArray
{
    private OrbisPadTouch _first;
}

[StructLayout(LayoutKind.Sequential)]
public unsafe struct OrbisPadTouchData
{
    public byte fingers;
    public fixed byte pad1[3];
    public uint pad2;
    public OrbisPadTouchArray touch;
}

[StructLayout(LayoutKind.Sequential)]
public unsafe struct OrbisPadData
{
    public uint buttons;
    public stick leftStick, rightStick;
    public analog analogButtons;
    public ushort padding;
    public vec_float4 quat;
    public vec_float3 vel, acell;
    public OrbisPadTouchData touch;
    public byte connected;
    public ulong timestamp;
    public fixed byte ext[16];
    public byte count;
    public fixed byte unknown[15];
}

[StructLayout(LayoutKind.Sequential)]
public struct OrbisPadColor
{
    public byte r, g, b, a;
}

[StructLayout(LayoutKind.Sequential)]
public struct OrbisPadVibeParam
{
    public byte lgMotor, smMotor;
}

[StructLayout(LayoutKind.Sequential)]
public unsafe struct OrbisPadExtParam
{
    public ushort vendorId, productId, productId_2;
    public fixed byte unknown[10];
}

[StructLayout(LayoutKind.Sequential)]
public unsafe struct OrbisPadInformation
{
    public float touchpadDensity;
    public ushort touchResolutionX, touchResolutionY;
    public byte stickDeadzoneL, stickDeadzoneR, connectionType, count;
    public int connected, deviceClass;
    public fixed byte unknown[8];
}

public static unsafe partial class Pad
{
    public const int ORBIS_PAD_PORT_TYPE_STANDARD = 0;
    public const int ORBIS_PAD_PORT_TYPE_SPECIAL = 2;
    public const int ORBIS_PAD_DEVICE_CLASS_PAD = 0;
    public const int ORBIS_PAD_DEVICE_CLASS_GUITAR = 1;
    public const int ORBIS_PAD_DEVICE_CLASS_DRUMS = 2;
    public const int ORBIS_PAD_CONNECTION_TYPE_STANDARD = 0;
    public const int ORBIS_PAD_CONNECTION_TYPE_REMOTE = 2;
    public const int ORBIS_PAD_MAX_TOUCH_NUM = 2;
    public const int ORBIS_PAD_MAX_DATA_NUM = 0x40;

    public const int ORBIS_PAD_ERROR_INVALID_ARG = unchecked((int)0x80920001);
    public const int ORBIS_PAD_ERROR_INVALID_PORT = unchecked((int)0x80920002);
    public const int ORBIS_PAD_ERROR_INVALID_HANDLE = unchecked((int)0x80920003);
    public const int ORBIS_PAD_ERROR_ALREADY_OPENED = unchecked((int)0x80920004);
    public const int ORBIS_PAD_ERROR_NOT_INITIALIZED = unchecked((int)0x80920005);
    public const int ORBIS_PAD_ERROR_INVALID_LIGHTBAR_SETTING = unchecked((int)0x80920006);
    public const int ORBIS_PAD_ERROR_DEVICE_NOT_CONNECTED = unchecked((int)0x80920007);
    public const int ORBIS_PAD_ERROR_DEVICE_NO_HANDLE = unchecked((int)0x80920008);
    public const int ORBIS_PAD_ERROR_FATAL = unchecked((int)0x809200FF);
    public const int ORBIS_PAD_ERROR_NOT_PERMITTED = unchecked((int)0x80920101);
    public const int ORBIS_PAD_ERROR_INVALID_BUFFER_LENGTH = unchecked((int)0x80920102);
    public const int ORBIS_PAD_ERROR_INVALID_REPORT_LENGTH = unchecked((int)0x80920103);
    public const int ORBIS_PAD_ERROR_INVALID_REPORT_ID = unchecked((int)0x80920104);
    public const int ORBIS_PAD_ERROR_SEND_AGAIN = unchecked((int)0x80920105);

    [DllImport("ScePad", ExactSpelling = true, CallingConvention = CallingConvention.Cdecl)]
    public static extern int scePadInit();

    [DllImport("ScePad", ExactSpelling = true, CallingConvention = CallingConvention.Cdecl)]
    public static extern int scePadOpen(int userID, int type, int index, void* param);

    [DllImport("ScePad", ExactSpelling = true, CallingConvention = CallingConvention.Cdecl)]
    public static extern int scePadOpenExt(int userID, int type, int index, OrbisPadExtParam* param);

    [DllImport("ScePad", ExactSpelling = true, CallingConvention = CallingConvention.Cdecl)]
    public static extern int scePadClose(int handle);

    [DllImport("ScePad", ExactSpelling = true, CallingConvention = CallingConvention.Cdecl)]
    public static extern int scePadRead(int handle, OrbisPadData* data, int count);

    [DllImport("ScePad", ExactSpelling = true, CallingConvention = CallingConvention.Cdecl)]
    public static extern int scePadReadState(int handle, OrbisPadData* data);

    [DllImport("ScePad", ExactSpelling = true, CallingConvention = CallingConvention.Cdecl)]
    public static extern int scePadResetLightBar(int handle);

    [DllImport("ScePad", ExactSpelling = true, CallingConvention = CallingConvention.Cdecl)]
    public static extern int scePadSetLightBar(int handle, OrbisPadColor* inputColor);

    [DllImport("ScePad", ExactSpelling = true, CallingConvention = CallingConvention.Cdecl)]
    public static extern int scePadGetControllerInformation(int handle, OrbisPadInformation* info);

    // The extended query is deliberately omitted. shadPS4 writes 44 bytes
    // through the 28-byte pointer type declared by OpenOrbis v0.5.4.
    [DllImport("ScePad", ExactSpelling = true, CallingConvention = CallingConvention.Cdecl)]
    public static extern int scePadGetHandle(int userID, uint controller_type, uint controller_index);

    [DllImport("ScePad", ExactSpelling = true, CallingConvention = CallingConvention.Cdecl)]
    public static extern int scePadResetOrientation(int handle);

    [DllImport("ScePad", ExactSpelling = true, CallingConvention = CallingConvention.Cdecl)]
    public static extern int scePadSetVibration(int handle, OrbisPadVibeParam* param);

    [DllImport("ScePad", ExactSpelling = true, CallingConvention = CallingConvention.Cdecl)]
    public static extern int scePadOutputReport(int handle, int type, byte* report, int length);

    [DllImport("ScePad", ExactSpelling = true, CallingConvention = CallingConvention.Cdecl)]
    public static extern int scePadReadExt(int handle, OrbisPadData* data, int count);

    [DllImport("ScePad", ExactSpelling = true, CallingConvention = CallingConvention.Cdecl)]
    public static extern int scePadReadStateExt(int handle, OrbisPadData* data);
}
