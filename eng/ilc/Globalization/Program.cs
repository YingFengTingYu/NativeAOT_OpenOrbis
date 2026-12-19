using System.Globalization;
using System.Text;

try
{
    Console.WriteLine("ICU.CS entered");
    static void Check()
    {
        var tr = CultureInfo.GetCultureInfo("tr-TR");
        var de = CultureInfo.GetCultureInfo("de-DE");
        var zh = CultureInfo.GetCultureInfo("zh-CN");
        var sv = CultureInfo.GetCultureInfo("sv-SE");
        if ("i".ToUpper(tr) != "\u0130" || "I".ToLower(tr) != "\u0131") throw new Exception("case mapping");
        if (1234.5m.ToString("N2", de) != "1.234,50") throw new Exception("number format");
        if (zh.DateTimeFormat.GetDayName(DayOfWeek.Monday) != "星期一") throw new Exception("Chinese day");
        if (sv.CompareInfo.Compare("å", "z") <= 0 || de.CompareInfo.Compare("ä", "z") >= 0)
            throw new Exception("collation");
        if ("e\u0301".Normalize(NormalizationForm.FormC) != "é") throw new Exception("NFC");
        if (new IdnMapping().GetAscii("bücher.example") != "xn--bcher-kva.example") throw new Exception("IDN");
    }
    Check();
    if (!TimeZoneInfo.TryConvertIanaIdToWindowsId("Asia/Shanghai", out var zone) || zone != "China Standard Time")
        throw new Exception("time zone ID conversion");
    bool caught = false, finalized = false;
    try { _ = int.Parse("invalid", CultureInfo.GetCultureInfo("fr-FR")); }
    catch (FormatException) { caught = true; }
    finally { finalized = true; }
    if (!caught || !finalized) throw new Exception("unwinding with ICU");
    Console.WriteLine("ICU.CS time zone ID, managed catch and finally PASS");
    var cultures = CultureInfo.GetCultures(CultureTypes.SpecificCultures);
    Console.WriteLine($"ICU.CS specific cultures={cultures.Length} zh-CN Monday={CultureInfo.GetCultureInfo("zh-CN").DateTimeFormat.GetDayName(DayOfWeek.Monday)}");
    if (cultures.Length < 300) return 21;
    await Task.WhenAll(Enumerable.Range(0, 4).Select(i => Task.Run(() =>
    {
        CultureInfo.CurrentCulture = CultureInfo.GetCultureInfo(i % 2 == 0 ? "de-DE" : "en-US");
        for (int j = 0; j < 100; j++)
        {
            Check();
            if (1234.5m.ToString("N2") != (i % 2 == 0 ? "1.234,50" : "1,234.50"))
                throw new Exception("culture isolation");
        }
    })));
    Console.WriteLine("ICU.CS locale data, normalization, collation, casing and parallel cultures PASS");
    Console.WriteLine("ICU.CS PASS exit=0");
    return 0;
}
catch (Exception ex)
{
    Console.Error.WriteLine($"ICU.CS FAIL {ex}");
    return 99;
}
