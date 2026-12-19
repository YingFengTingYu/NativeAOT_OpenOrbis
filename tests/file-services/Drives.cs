// Deliberately references only the BCL. The PAL selects its own import library.
static void ExpectUnsupported(Func<object> query)
{
    try { _ = query(); }
    catch (IOException e) when (e.HResult == 45) { return; } // Orbis ENOTSUP
    catch (NotSupportedException) { return; }
    throw new Exception("Unsupported filesystem metadata unexpectedly succeeded");
}

try
{
    var drives = DriveInfo.GetDrives();
    foreach (string path in new[] { "/app0", "/temp", "/data", "/download0" })
    {
        var drive = Array.Find(drives, d => d.Name == path);
        if (drive is null || !drive.IsReady || !drive.RootDirectory.Exists)
            throw new Exception($"Missing root {path}");
        if (drive.DriveType != DriveType.Unknown) throw new Exception($"Unexpected drive type for {path}");
        ExpectUnsupported(() => drive.DriveFormat);
        ExpectUnsupported(() => drive.TotalSize);
        ExpectUnsupported(() => drive.AvailableFreeSpace);
        ExpectUnsupported(() => drive.TotalFreeSpace);
        Console.WriteLine($"DRIVE C# {path} ready, format and space unavailable");
    }
    var missing = new DriveInfo("/savedata0");
    if (missing.IsReady || missing.DriveType != DriveType.NoRootDirectory)
        throw new Exception("Unmounted root reported as ready");
    try { _ = missing.TotalSize; throw new Exception("Missing drive accepted"); }
    catch (DriveNotFoundException) { }
    Console.WriteLine("DRIVE C# PASS exit=0");
    return 0;
}
catch (Exception e)
{
    Console.Error.WriteLine($"DRIVE C# FAILED {e}");
    return 1;
}
