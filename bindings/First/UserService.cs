// OpenOrbis v0.5.4, orbis/UserService.h and orbis/_types/user.h
using System.Runtime.InteropServices;

namespace OpenOrbis;

public enum OrbisUserServiceUserColor : uint
{
    ORBIS_USER_SERVICE_USER_COLOR_BLUE = 0,
    ORBIS_USER_SERVICE_USER_COLOR_RED = 1,
    ORBIS_USER_SERVICE_USER_COLOR_GREEN = 2,
    ORBIS_USER_SERVICE_USER_COLOR_PINK = 3,
}

public enum OrbisUserServiceEventType : uint
{
    SCE_USER_SERVICE_EVENT_TYPE_LOGIN = 0,
    SCE_USER_SERVICE_EVENT_TYPE_LOGOUT = 1,
}

[StructLayout(LayoutKind.Sequential)]
public struct OrbisUserServiceInitializeParams
{
    public uint priority;
}

[StructLayout(LayoutKind.Sequential)]
public unsafe struct OrbisUserServiceLoginUserIdList
{
    public fixed int userId[UserService.ORBIS_USER_SERVICE_MAX_LOGIN_USERS];
}

[StructLayout(LayoutKind.Sequential)]
public unsafe struct OrbisUserServiceRegisteredUserIdList
{
    public fixed int userId[UserService.ORBIS_USER_SERVICE_MAX_REGISTER_USERS];
}

[StructLayout(LayoutKind.Sequential)]
public struct OrbisUserServiceEvent
{
    public OrbisUserServiceEventType @event;
    public int userId;
}

public static unsafe partial class UserService
{
    public const int ORBIS_USER_SERVICE_MAX_LOGIN_USERS = 4;
    public const int ORBIS_USER_SERVICE_MAX_REGISTER_USERS = 16;
    public const int ORBIS_USER_SERVICE_MAX_USER_NAME_LENGTH = 16;
    public const int ORBIS_USER_SERVICE_USER_ID_SYSTEM = 0xFF;
    public const int ORBIS_USER_SERVICE_USER_ID_INVALID = -1;
    public const int ORBIS_KERNEL_PRIO_FIFO_LOWEST = 0x2FF;
    public const int ORBIS_KERNEL_PRIO_FIFO_NORMAL = 0x2BC;
    public const int ORBIS_KERNEL_PRIO_FIFO_HIGHEST = 0x100;

    public const int ORBIS_USER_SERVICE_ERROR_INTERNAL = unchecked((int)0x80960001);
    public const int ORBIS_USER_SERVICE_ERROR_NOT_INITIALIZED = unchecked((int)0x80960002);
    public const int ORBIS_USER_SERVICE_ERROR_ALREADY_INITIALIZED = unchecked((int)0x80960003);
    public const int ORBIS_USER_SERVICE_ERROR_NO_MEMORY = unchecked((int)0x80960004);
    public const int ORBIS_USER_SERVICE_ERROR_INVALID_ARGUMENT = unchecked((int)0x80960005);
    public const int ORBIS_USER_SERVICE_ERROR_OPERATION_NOT_SUPPORTED = unchecked((int)0x80960006);
    public const int ORBIS_USER_SERVICE_ERROR_NO_EVENT = unchecked((int)0x80960007);
    public const int ORBIS_USER_SERVICE_ERROR_NOT_LOGGED_IN = unchecked((int)0x80960009);
    public const int ORBIS_USER_SERVICE_ERROR_BUFFER_TOO_SHORT = unchecked((int)0x8096000A);

    [DllImport("SceUserService", ExactSpelling = true, CallingConvention = CallingConvention.Cdecl)]
    public static extern int sceUserServiceGetInitialUser(int* userId);

    [DllImport("SceUserService", ExactSpelling = true, CallingConvention = CallingConvention.Cdecl)]
    public static extern int sceUserServiceGetUserName(int userId, byte* name, nuint size);

    [DllImport("SceUserService", ExactSpelling = true, CallingConvention = CallingConvention.Cdecl)]
    public static extern int sceUserServiceInitialize(void* param);

    [DllImport("SceUserService", ExactSpelling = true, CallingConvention = CallingConvention.Cdecl)]
    public static extern int sceUserServiceGetLoginUserIdList(OrbisUserServiceLoginUserIdList* list);

    [DllImport("SceUserService", ExactSpelling = true, CallingConvention = CallingConvention.Cdecl)]
    public static extern int sceUserServiceGetForegroundUser(int* userId);

    [DllImport("SceUserService", ExactSpelling = true, CallingConvention = CallingConvention.Cdecl)]
    public static extern int sceUserServiceGetNpAccountId(int userId, ulong* accountId);

    [DllImport("SceUserService", ExactSpelling = true, CallingConvention = CallingConvention.Cdecl)]
    public static extern int sceUserServiceGetUserColor(int userId, OrbisUserServiceUserColor* color);

    [DllImport("SceUserService", ExactSpelling = true, CallingConvention = CallingConvention.Cdecl)]
    public static extern int sceUserServiceGetRegisteredUserIdList(OrbisUserServiceRegisteredUserIdList* list);

    [DllImport("SceUserService", ExactSpelling = true, CallingConvention = CallingConvention.Cdecl)]
    public static extern int sceUserServiceGetEvent(OrbisUserServiceEvent* @event);

    [DllImport("SceUserService", ExactSpelling = true, CallingConvention = CallingConvention.Cdecl)]
    public static extern int sceUserServiceTerminate();
}
