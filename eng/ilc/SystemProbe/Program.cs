using System;
using System.Diagnostics;
using System.IO;
using System.Linq;
using System.Threading;
using System.Threading.Tasks;

// Runs inside the pinned shadPS4 guest. No native imports or staged assets.
internal static class Program
{
    private static async Task<int> Main()
    {
        try
        {
            Console.WriteLine("SYSTEM.CS entered");
            Console.Error.WriteLine("SYSTEM.CS stderr");
            if (!Console.IsOutputRedirected || !Console.IsErrorRedirected ||
                Environment.ProcessorCount is < 1 or > 7 || !OperatingSystem.IsOSPlatform("OPENORBIS") ||
                OperatingSystem.IsLinux() || OperatingSystem.IsFreeBSD() ||
                System.Runtime.InteropServices.RuntimeInformation.RuntimeIdentifier != "openorbis-x64" ||
                Environment.SystemPageSize != 16384 || Environment.ProcessId <= 0 ||
                Environment.CurrentDirectory != "/app0" || AppContext.BaseDirectory != "/app0/")
                return 10;
            Console.WriteLine($"SYSTEM.CS redirected console, page size and cwd PASS CPUs={Environment.ProcessorCount}");

            const string image = "/app0/eboot.bin";
            if (!File.Exists("eboot.bin") || !Directory.Exists("/app0") ||
                !Directory.EnumerateFiles("/app0").Contains(image))
                return 11;
            byte[] magic = [0x4f, 0x15, 0x3d, 0x1d];
            using (FileStream stream = File.OpenRead(image))
            {
                byte[] head = new byte[magic.Length];
                stream.ReadExactly(head);
                if (!head.SequenceEqual(magic) || stream.Length <= 4096 || stream.Seek(0, SeekOrigin.Begin) != 0)
                    return 12;
                Array.Clear(head);
                if (RandomAccess.Read(stream.SafeFileHandle, head, 0) != 4 ||
                    !head.SequenceEqual(magic) || stream.Position != 0)
                    return 13;
            }
            try
            {
                File.ReadAllBytes("/app0/no-such-nativeaot-test-file");
                return 14;
            }
            catch (FileNotFoundException)
            {
                Console.WriteLine("SYSTEM.CS SELF header, enumeration, positioned read and missing file PASS");
            }

            int original = Environment.CurrentManagedThreadId;
            long start = Stopwatch.GetTimestamp();
            long before = Environment.TickCount64;
            DateTime utc = DateTime.UtcNow;
            int worker = await Task.Run(() =>
            {
                Thread.Sleep(5);
                return Thread.CurrentThread.IsThreadPoolThread ? Environment.CurrentManagedThreadId : -1;
            });
            await Task.Delay(15);
            if (worker < 1 || worker == original || Stopwatch.GetTimestamp() <= start ||
                Environment.TickCount64 <= before || utc <= DateTime.UnixEpoch || DateTime.UtcNow <= utc)
                return 15;
            Console.WriteLine("SYSTEM.CS thread pool, timer and UTC PASS");

            // The runner gives this process an isolated writable /temp mount.
            string dir = $"/temp/pal-{Environment.ProcessId}-{start}";
            Directory.CreateDirectory(dir);
            string source = Path.Combine(dir, "original.bin");
            string target = Path.Combine(dir, "moved.bin");
            string copy = Path.Combine(dir, "copy.bin");
            byte[] payload = new byte[65547];
            for (int i = 0; i < payload.Length; i++)
                payload[i] = (byte)(17 + i * 113);
            await File.WriteAllBytesAsync(source, payload);
            File.Move(source, target, overwrite: true);
            File.Copy(target, copy);
            byte[] read = await File.ReadAllBytesAsync(copy);
            if (File.Exists(source) || Directory.GetFiles(dir).Length != 2 ||
                new FileInfo(target).Length != payload.Length || !read.SequenceEqual(payload))
                return 16;
            Console.WriteLine("SYSTEM.CS async file write, rename, copy and readback PASS");

            // shadPS4 v.0.21.0's Windows unlink acknowledges the call without
            // always removing the file. Reject a false success from the PAL.
            try
            {
                File.Delete(copy);
                if (File.Exists(copy)) return 17;
                Console.WriteLine("SYSTEM.CS unlink removed file");
            }
            catch (IOException ex)
            {
                if (!File.Exists(copy) || ex.HResult != 5) return 18; // EIO
                Console.WriteLine($"SYSTEM.CS unlink unsupported, reported IOException HResult={ex.HResult:x}");
            }

            // The emulator's std::rand-backed SceRandom is explicitly insufficient
            // for the Unix Guid.NewGuid cryptographically secure entropy contract.
            try
            {
                _ = Guid.NewGuid();
                return 19;
            }
            catch (PlatformNotSupportedException)
            {
                Console.WriteLine("SYSTEM.CS secure random unsupported, reported PlatformNotSupportedException");
            }

            Console.WriteLine("SYSTEM.CS PASS exit=0");
            return 0;
        }
        catch (Exception ex)
        {
            Console.Error.WriteLine($"SYSTEM.CS FAIL {ex.GetType().Name} {ex.Message}");
            return 99;
        }
    }
}
