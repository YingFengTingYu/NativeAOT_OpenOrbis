namespace System
{
    public static partial class Environment
    {
        public static long WorkingSet => throw new PlatformNotSupportedException("Working set queries are unavailable on OpenOrbis.");
    }
}
