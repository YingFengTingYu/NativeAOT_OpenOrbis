using System.Runtime.InteropServices;

Console.WriteLine($"Hello from OpenOrbisApp! {RuntimeInformation.FrameworkDescription}");
Console.WriteLine($"{RuntimeInformation.RuntimeIdentifier}, {Environment.ProcessorCount} CPUs, {Environment.SystemPageSize} byte pages");
