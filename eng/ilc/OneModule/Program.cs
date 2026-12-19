using OpenOrbis;

if (SystemService.GetStatus(out var status) != 0)
    return 1;

Console.WriteLine($"SYSTEM SERVICE overlaid={status.is_system_ui_overlaid} background={status.is_in_background_execution}");
Console.WriteLine("ONE MODULE PASS exit=0");
return 0;
