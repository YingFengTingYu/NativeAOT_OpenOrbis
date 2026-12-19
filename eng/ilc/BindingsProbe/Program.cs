using System;
using OpenOrbis;
using static OpenOrbis.AudioOut;
using static OpenOrbis.Pad;
using static OpenOrbis.SystemService;
using static OpenOrbis.UserService;
using static OpenOrbis.VideoOut;

internal static unsafe class Program
{
    private static int Check(int result, string operation)
    {
        if (result < 0) throw new InvalidOperationException($"{operation} failed (0x{result:x8})");
        return result;
    }

    private static void ReadController()
    {
        int init = sceUserServiceInitialize(null);
        if (init != ORBIS_USER_SERVICE_ERROR_ALREADY_INITIALIZED)
            Check(init, nameof(sceUserServiceInitialize));
        try
        {
            int user;
            Check(sceUserServiceGetInitialUser(&user), nameof(sceUserServiceGetInitialUser));
            OrbisUserServiceLoginUserIdList users = default;
            Check(sceUserServiceGetLoginUserIdList(&users), nameof(sceUserServiceGetLoginUserIdList));
            bool found = false;
            for (int i = 0; i < ORBIS_USER_SERVICE_MAX_LOGIN_USERS; i++)
                found |= users.userId[i] == user;
            if (!found || user < 0) throw new InvalidOperationException("Initial user is not signed in.");
            Console.WriteLine("BINDINGS UserService initial user is signed in");

            Check(scePadInit(), nameof(scePadInit));
            int handle = Check(scePadOpen(user, ORBIS_PAD_PORT_TYPE_STANDARD, 0, null), nameof(scePadOpen));
            try
            {
                OrbisPadData data = default;
                Check(scePadReadState(handle, &data), nameof(scePadReadState));
                if (data.connected != 1) throw new InvalidOperationException("No connected controller.");
                Console.WriteLine($"BINDINGS Pad connected={data.connected} buttons=0x{data.buttons:x8} left={data.leftStick.x},{data.leftStick.y}");
            }
            finally { Check(scePadClose(handle), nameof(scePadClose)); }
        }
        finally
        {
            if (init == 0) Check(sceUserServiceTerminate(), nameof(sceUserServiceTerminate));
        }
    }

    private static void ReadSystem()
    {
        int language;
        Check(sceSystemServiceParamGetInt((int)OrbisSystemServiceParamId.ORBIS_SYSTEM_SERVICE_PARAM_ID_LANG, &language),
            nameof(sceSystemServiceParamGetInt));
        Check(SystemService.GetStatus(out var status), nameof(sceSystemServiceGetStatus));
        if (language < 0 || status.event_num < 0 || status.is_system_ui_overlaid > 1 ||
            status.is_in_background_execution > 1) throw new InvalidOperationException("Invalid system report.");
        Console.WriteLine($"BINDINGS SystemService language={language} overlaid={status.is_system_ui_overlaid} background={status.is_in_background_execution}");
    }

    private static void ReadVideo()
    {
        int handle = Check(sceVideoOutOpen(ORBIS_VIDEO_USER_MAIN, ORBIS_VIDEO_OUT_BUS_MAIN, 0, null),
            nameof(sceVideoOutOpen));
        try
        {
            OrbisVideoOutResolutionStatus resolution = default;
            Check(sceVideoOutGetResolutionStatus(handle, &resolution), nameof(sceVideoOutGetResolutionStatus));
            if (resolution.width == 0 || resolution.height == 0)
                throw new InvalidOperationException("Empty video resolution.");
            OrbisVideoOutBufferAttribute attr = default;
            sceVideoOutSetBufferAttribute(&attr, ORBIS_VIDEO_OUT_PIXEL_FORMAT_A8B8G8R8_SRGB,
                (uint)OrbisVideoOutTilingMode.ORBIS_VIDEO_OUT_TILING_MODE_LINEAR,
                (uint)OrbisVideoOutAspectRatio.ORBIS_VIDEO_OUT_ASPECT_RATIO_16_9,
                resolution.width, resolution.height, resolution.width);
            if (attr.pixelPitch != resolution.width || attr.width != resolution.width || attr.height != resolution.height ||
                (uint)attr.format != ORBIS_VIDEO_OUT_PIXEL_FORMAT_A8B8G8R8_SRGB)
                throw new InvalidOperationException("Video buffer attributes did not round-trip.");
            Console.WriteLine($"BINDINGS VideoOut resolution={attr.width}x{attr.height} pitch={attr.pixelPitch}");
        }
        finally { Check(sceVideoOutClose(handle), nameof(sceVideoOutClose)); }
    }

    private static void SubmitSilence()
    {
        const int frames = 512;
        int init = sceAudioOutInit();
        if (init != ORBIS_AUDIO_OUT_ERROR_ALREADY_INIT) Check(init, nameof(sceAudioOutInit));
        int port = Check(sceAudioOutOpen(ORBIS_USER_SERVICE_USER_ID_SYSTEM,
            OrbisAudioOutPort.ORBIS_AUDIO_OUT_PORT_TYPE_MAIN, 0, frames, 48000,
            (uint)OrbisAudioOutParam.ORBIS_AUDIO_OUT_PARAM_FORMAT_S16_STEREO), nameof(sceAudioOutOpen));
        try
        {
            Span<short> silence = stackalloc short[frames * 2];
            silence.Clear();
            fixed (short* samples = silence)
            {
                int submitted = Check(sceAudioOutOutput(port, samples), nameof(sceAudioOutOutput));
                Check(sceAudioOutOutput(port, null), "AudioOut drain");
                ulong time;
                Check(sceAudioOutGetLastOutputTime(port, &time), nameof(sceAudioOutGetLastOutputTime));
                if (time == 0) throw new InvalidOperationException("Missing audio timestamp.");
                Console.WriteLine($"BINDINGS AudioOut silent frames={frames} result={submitted} time={time}");
            }
        }
        finally { Check(sceAudioOutClose(port), nameof(sceAudioOutClose)); }
    }

    private static int Main()
    {
        try
        {
            ReadSystem();
            ReadController();
            ReadVideo();
            SubmitSilence();
            Console.WriteLine("BINDINGS PASS exit=0");
            return 0;
        }
        catch (Exception error)
        {
            Console.WriteLine($"BINDINGS FAIL {error.Message}");
            return 1;
        }
    }
}
