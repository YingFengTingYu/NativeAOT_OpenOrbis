// OpenOrbis v0.5.4, orbis/AudioOut.h and orbis/_types/audio_out.h
using System.Runtime.InteropServices;

namespace OpenOrbis;

public enum OrbisAudioOutPort : uint
{
    ORBIS_AUDIO_OUT_PORT_TYPE_MAIN = 0,
}

public enum OrbisAudioOutParam : uint
{
    ORBIS_AUDIO_OUT_PARAM_FORMAT_S16_MONO = 0,
    ORBIS_AUDIO_OUT_PARAM_FORMAT_S16_STEREO = 1,
    ORBIS_AUDIO_OUT_PARAM_FORMAT_FLOAT_MONO = 3,
    ORBIS_AUDIO_OUT_PARAM_FORMAT_FLOAT_STEREO = 4,
}

// The spelling "PostState" is part of the OpenOrbis v0.5.4 public header.
[StructLayout(LayoutKind.Sequential)]
public unsafe struct OrbisAudioOutPostState
{
    public ushort output;
    public byte channel;
    public fixed byte unk3[1];
    public short volume;
    public ushort unk5;
    public ulong flag;
    public fixed ulong unk7[2];
}

[StructLayout(LayoutKind.Sequential)]
public unsafe struct OrbisAudioOutSystemState
{
    public float loudness;
    public fixed byte unk2[4];
    public fixed ulong unk3[3];
}

[StructLayout(LayoutKind.Sequential)]
public struct OrbisAudioOutMasteringStatesHeader
{
    public uint id;
}

[StructLayout(LayoutKind.Sequential)]
public unsafe struct OrbisAudioOutOutputParam
{
    public int handle;
    public void* pointer;
}

public static unsafe partial class AudioOut
{
    public const int ORBIS_AUDIO_OUT_ERROR_NOT_OPENED = unchecked((int)0x80260001);
    public const int ORBIS_AUDIO_OUT_ERROR_BUSY = unchecked((int)0x80260002);
    public const int ORBIS_AUDIO_OUT_ERROR_INVALID_PORT = unchecked((int)0x80260003);
    public const int ORBIS_AUDIO_OUT_ERROR_INVALID_POINTER = unchecked((int)0x80260004);
    public const int ORBIS_AUDIO_OUT_ERROR_PORT_FULL = unchecked((int)0x80260005);
    public const int ORBIS_AUDIO_OUT_ERROR_INVALID_SIZE = unchecked((int)0x80260006);
    public const int ORBIS_AUDIO_OUT_ERROR_INVALID_FORMAT = unchecked((int)0x80260007);
    public const int ORBIS_AUDIO_OUT_ERROR_INVALID_SAMPLE_FREQ = unchecked((int)0x80260008);
    public const int ORBIS_AUDIO_OUT_ERROR_INVALID_VOLUME = unchecked((int)0x80260009);
    public const int ORBIS_AUDIO_OUT_ERROR_INVALID_PORT_TYPE = unchecked((int)0x8026000A);
    public const int ORBIS_AUDIO_OUT_ERROR_INVALID_CONF_TYPE = unchecked((int)0x8026000C);
    public const int ORBIS_AUDIO_OUT_ERROR_OUT_OF_MEMORY = unchecked((int)0x8026000D);
    public const int ORBIS_AUDIO_OUT_ERROR_ALREADY_INIT = unchecked((int)0x8026000E);
    public const int ORBIS_AUDIO_OUT_ERROR_NOT_INIT = unchecked((int)0x8026000F);
    public const int ORBIS_AUDIO_OUT_ERROR_MEMORY = unchecked((int)0x80260010);
    public const int ORBIS_AUDIO_OUT_ERROR_SYSTEM_RESOURCE = unchecked((int)0x80260011);
    public const int ORBIS_AUDIO_OUT_ERROR_TRANS_EVENT = unchecked((int)0x80260012);
    public const int ORBIS_AUDIO_OUT_ERROR_INVALID_FLAG = unchecked((int)0x80260013);
    public const int ORBIS_AUDIO_OUT_ERROR_INVALID_MIXLEVEL = unchecked((int)0x80260014);
    public const int ORBIS_AUDIO_OUT_ERROR_INVALID_ARG = unchecked((int)0x80260015);
    public const int ORBIS_AUDIO_OUT_ERROR_INVALID_PARAM = unchecked((int)0x80260016);
    public const int ORBIS_AUDIO_OUT_ERROR_MASTERING_FATAL = unchecked((int)0x80260200);
    public const int ORBIS_AUDIO_OUT_ERROR_MASTERING_INVALID_API_PARAM = unchecked((int)0x80260201);
    public const int ORBIS_AUDIO_OUT_ERROR_MASTERING_INVALID_CONFIG = unchecked((int)0x80260202);
    public const int ORBIS_AUDIO_OUT_ERROR_MASTERING_NOT_INITIALIZED = unchecked((int)0x80260203);
    public const int ORBIS_AUDIO_OUT_ERROR_MASTERING_INVALID_STATES_ID = unchecked((int)0x80260204);

    [DllImport("SceAudioOut", ExactSpelling = true, CallingConvention = CallingConvention.Cdecl)]
    public static extern int sceAudioOutClose(int handle);

    [DllImport("SceAudioOut", ExactSpelling = true, CallingConvention = CallingConvention.Cdecl)]
    public static extern int sceAudioOutGetLastOutputTime(int handle, ulong* time);

    [DllImport("SceAudioOut", ExactSpelling = true, CallingConvention = CallingConvention.Cdecl)]
    public static extern int sceAudioOutGetPortState(int handle, void* state);

    [DllImport("SceAudioOut", ExactSpelling = true, CallingConvention = CallingConvention.Cdecl)]
    public static extern int sceAudioOutGetSystemState(void* state);

    [DllImport("SceAudioOut", ExactSpelling = true, CallingConvention = CallingConvention.Cdecl)]
    public static extern int sceAudioOutInit();

    [DllImport("SceAudioOut", ExactSpelling = true, CallingConvention = CallingConvention.Cdecl)]
    public static extern int sceAudioOutMasteringGetState(void* state);

    [DllImport("SceAudioOut", ExactSpelling = true, CallingConvention = CallingConvention.Cdecl)]
    public static extern int sceAudioOutMasteringInit(uint param);

    [DllImport("SceAudioOut", ExactSpelling = true, CallingConvention = CallingConvention.Cdecl)]
    public static extern int sceAudioOutOpen(int userId, OrbisAudioOutPort port, int index, uint length, uint sampleRate, uint paramType);

    [DllImport("SceAudioOut", ExactSpelling = true, CallingConvention = CallingConvention.Cdecl)]
    public static extern int sceAudioOutOutput(int handle, void* buffer);

    [DllImport("SceAudioOut", ExactSpelling = true, CallingConvention = CallingConvention.Cdecl)]
    public static extern int sceAudioOutOutputs(void* parameters, uint count);

    [DllImport("SceAudioOut", ExactSpelling = true, CallingConvention = CallingConvention.Cdecl)]
    public static extern int sceAudioOutSetVolume(int handle, int channels, int* volumes);
}
