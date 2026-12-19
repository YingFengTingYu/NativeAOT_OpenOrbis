public static unsafe partial class Keyboard
{
    /// <summary>
    /// Reads up to 32 key codes on shadPS4 v.0.21.0. The emulator does not populate
    /// the timestamp, lock or modifier fields. Returns the native status code.
    /// </summary>
    public static int ReadState(int handle, out OrbisKeyboardData data)
    {
        OrbisKeyboardReadBuffer buffer = default;
        int result = sceKeyboardReadState(handle, &buffer);
        data = buffer.state;
        if (data.nkeys > 32) data.nkeys = 32;
        return result;
    }
}
