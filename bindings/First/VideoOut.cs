// OpenOrbis v0.5.4, orbis/VideoOut.h and orbis/_types/video.h
using System.Runtime.InteropServices;

namespace OpenOrbis;

public enum OrbisFlipType : int
{
    ORBIS_VIDEO_OUT_FLIP_VSYNC = 1,
    ORBIS_VIDEO_OUT_FLIP_HSYNC = 2,
}

public enum OrbisFlipRate : int
{
    ORBIS_VIDEO_OUT_FLIP_60HZ = 0,
    ORBIS_VIDEO_OUT_FLIP_30HZ = 1,
    ORBIS_VIDEO_OUT_FLIP_20HZ = 2,
}

public enum OrbisVideoOutTilingMode : uint
{
    ORBIS_VIDEO_OUT_TILING_MODE_TILE = 0x0,
    ORBIS_VIDEO_OUT_TILING_MODE_LINEAR = 0x1,
}

public enum OrbisVideoOutAspectRatio : uint
{
    ORBIS_VIDEO_OUT_ASPECT_RATIO_16_9 = 0x0,
}

[StructLayout(LayoutKind.Sequential)]
public unsafe struct OrbisVideoOutBufferAttribute
{
    public int format, tmode, aspect;
    public uint width, height, pixelPitch;
    public fixed ulong reserved[2];
}

[StructLayout(LayoutKind.Sequential)]
public unsafe struct OrbisVideoOutFlipStatus
{
    public ulong num, ptime, stime;
    public long flipArg;
    public fixed ulong reserved[2];
    public int numGpuFlipPending, numFlipPending, currentBuffer;
    public uint reserved1;
}

[StructLayout(LayoutKind.Sequential)]
public unsafe struct OrbisVideoOutResolutionStatus
{
    public uint width, height, paneWidth, paneHeight;
    public ulong refreshRate;
    public float screenSize;
    public ushort flags, reserved0;
    public fixed uint reserved1[3];
}

public static unsafe partial class VideoOut
{
    public const int ORBIS_VIDEO_USER_MAIN = 0xFF;
    public const int ORBIS_VIDEO_OUT_BUS_MAIN = 0;
    public const int ORBIS_VIDEO_OUT_BUS_SOCIAL = 5;
    public const int ORBIS_VIDEO_OUT_BUS_LIVE = 6;
    public const uint ORBIS_VIDEO_OUT_PIXEL_FORMAT_A8B8G8R8_SRGB = 0x80002200;

    public const int ORBIS_VIDEO_OUT_ERROR_INVALID_VALUE = unchecked((int)0x80290001);
    public const int ORBIS_VIDEO_OUT_ERROR_INVALID_ADDRESS = unchecked((int)0x80290002);
    public const int ORBIS_VIDEO_OUT_ERROR_INVALID_PIXEL_FORMAT = unchecked((int)0x80290003);
    public const int ORBIS_VIDEO_OUT_ERROR_INVALID_PITCH = unchecked((int)0x80290004);
    public const int ORBIS_VIDEO_OUT_ERROR_INVALID_RESOLUTION = unchecked((int)0x80290005);
    public const int ORBIS_VIDEO_OUT_ERROR_INVALID_FLIP_MODE = unchecked((int)0x80290006);
    public const int ORBIS_VIDEO_OUT_ERROR_INVALID_TILING_MODE = unchecked((int)0x80290007);
    public const int ORBIS_VIDEO_OUT_ERROR_INVALID_ASPECT_RATIO = unchecked((int)0x80290008);
    public const int ORBIS_VIDEO_OUT_ERROR_RESOURCE_BUSY = unchecked((int)0x80290009);
    public const int ORBIS_VIDEO_OUT_ERROR_INVALID_INDEX = unchecked((int)0x8029000A);
    public const int ORBIS_VIDEO_OUT_ERROR_INVALID_HANDLE = unchecked((int)0x8029000B);
    public const int ORBIS_VIDEO_OUT_ERROR_INVALID_EVENT_QUEUE = unchecked((int)0x8029000C);
    public const int ORBIS_VIDEO_OUT_ERROR_INVALID_EVENT = unchecked((int)0x8029000D);
    public const int ORBIS_VIDEO_OUT_ERROR_NO_EMPTY_SLOT = unchecked((int)0x8029000F);
    public const int ORBIS_VIDEO_OUT_ERROR_SLOT_OCCUPIED = unchecked((int)0x80290010);
    public const int ORBIS_VIDEO_OUT_ERROR_FLIP_QUEUE_FULL = unchecked((int)0x80290012);
    public const int ORBIS_VIDEO_OUT_ERROR_INVALID_MEMORY = unchecked((int)0x80290013);
    public const int ORBIS_VIDEO_OUT_ERROR_MEMORY_NOT_PHYSICALLY_CONTIGUOUS = unchecked((int)0x80290014);
    public const int ORBIS_VIDEO_OUT_ERROR_MEMORY_INVALID_ALIGNMENT = unchecked((int)0x80290015);
    public const int ORBIS_VIDEO_OUT_ERROR_UNSUPPORTED_OUTPUT_MODE = unchecked((int)0x80290016);
    public const int ORBIS_VIDEO_OUT_ERROR_OVERFLOW = unchecked((int)0x80290017);
    public const int ORBIS_VIDEO_OUT_ERROR_NO_DEVICE = unchecked((int)0x80290018);
    public const int ORBIS_VIDEO_OUT_ERROR_UNAVAILABLE_OUTPUT_MODE = unchecked((int)0x80290019);
    public const int ORBIS_VIDEO_OUT_ERROR_INVALID_OPTION = unchecked((int)0x8029001A);
    public const int ORBIS_VIDEO_OUT_ERROR_UNKNOWN = unchecked((int)0x802900FE);
    public const int ORBIS_VIDEO_OUT_ERROR_FATAL = unchecked((int)0x802900FF);
    public const int ORBIS_VIDEO_OUT_ERROR_ENOMEM = unchecked((int)0x8029100C);

    [DllImport("SceVideoOut", ExactSpelling = true, CallingConvention = CallingConvention.Cdecl)]
    public static extern int sceVideoOutOpen(int userId, int busType, int index, void* param);

    [DllImport("SceVideoOut", ExactSpelling = true, CallingConvention = CallingConvention.Cdecl)]
    public static extern int sceVideoOutClose(int handle);

    [DllImport("SceVideoOut", ExactSpelling = true, CallingConvention = CallingConvention.Cdecl)]
    public static extern int sceVideoOutRegisterBuffers(int handle, int first, void** addresses, int count, OrbisVideoOutBufferAttribute* attribute);

    [DllImport("SceVideoOut", ExactSpelling = true, CallingConvention = CallingConvention.Cdecl)]
    public static extern int sceVideoOutUnregisterBuffers(int handle, int group);

    [DllImport("SceVideoOut", ExactSpelling = true, CallingConvention = CallingConvention.Cdecl)]
    public static extern int sceVideoOutSubmitFlip(int handle, int index, uint mode, long flipArg);

    [DllImport("SceVideoOut", ExactSpelling = true, CallingConvention = CallingConvention.Cdecl)]
    public static extern void sceVideoOutSetBufferAttribute(void* attribute, uint format, uint tiling, uint aspect, uint width, uint height, uint pitch);

    [DllImport("SceVideoOut", ExactSpelling = true, CallingConvention = CallingConvention.Cdecl)]
    public static extern int sceVideoOutSetFlipRate(int handle, int fliprate);

    [DllImport("SceVideoOut", ExactSpelling = true, CallingConvention = CallingConvention.Cdecl)]
    public static extern int sceVideoOutAddFlipEvent(ulong equeue, int handle, void* userData);

    [DllImport("SceVideoOut", ExactSpelling = true, CallingConvention = CallingConvention.Cdecl)]
    public static extern int sceVideoOutGetFlipStatus(int handle, OrbisVideoOutFlipStatus* status);

    [DllImport("SceVideoOut", ExactSpelling = true, CallingConvention = CallingConvention.Cdecl)]
    public static extern int sceVideoOutIsFlipPending(int handle);

    [DllImport("SceVideoOut", ExactSpelling = true, CallingConvention = CallingConvention.Cdecl)]
    public static extern int sceVideoOutGetResolutionStatus(int handle, OrbisVideoOutResolutionStatus* status);
}
