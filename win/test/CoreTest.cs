// Car Image Plus - end-to-end test of HeadUnit + CarTool (the core of the Windows program) against a fake head unit
// (fake-hu-setup.sh: sshd on 127.0.0.1:2222, "on -f", /net/hu-omap) with the fake F60 of plugin/test/plugin_host.sh.
// Usage: dotnet run -- <password> <PNG 512x256 transparent> <opaque PNG> <small PNG 512x256 transparent>
using System;
using System.IO;
using System.Linq;
using CarImagePlus.Core;

internal static class CoreTest
{
    private static int _ok, _ko;

    private static void Check(bool c, string what)
    {
        if (c) { _ok++; Console.WriteLine("  OK  " + what); } else { _ko++; Console.WriteLine("  KO  " + what); }
    }

    private static int Main(string[] args)
    {
        Log.Line += s => { };
        string pwd = args[0], own = args[1], opaque = args[2], small = args[3];
        const string ro = "/opt/hmi/ID5/data/ro/";
        using HeadUnit hu = HeadUnit.Connect("127.0.0.1", pwd, 2222);
        hu.TransferSelfTest();
        Check(hu.TransferReady && HeadUnit.Stage == "/var/opt/cip-stage", "transfer self-test, stage " + HeadUnit.Stage + " (" + hu.TransferDescription + ")");
        var tool = new CarTool(hu);
        tool.Deploy();
        CarState st = tool.Scan(true);
        Check(st.Series == "F60" && st.Targets.Count == 4, "scan: " + st.Series + ", " + st.Targets.Count + " pictures");
        Check(st.Targets.All(t => t.Current != null && t.Current.SequenceEqual(File.ReadAllBytes(ro + t.Rel))), "current pictures read byte for byte");
        Check(st.Changed == 0, "all factory");
        string copies = CarTool.SaveCopies(st);
        Check(Directory.GetFiles(copies, "*.png").Length == 4 && File.Exists(Path.Combine(copies, "SHA256SUMS.txt")), "copies on the PC: " + copies);

        Preparation bad = tool.Prepare(opaque, null, "auto", st);
        Check(!bad.Ok && bad.Items.All(i => i.Result.Contains("trasparente")), "opaque PNG refused: " + bad.Items[0].Result);

        Preparation p = tool.Prepare(own, null, "auto", st);
        Check(p.Ok && p.Items.Count == 4 && p.Items.All(i => i.Ok && i.Png != null && i.Mode == (i.Target.Name.Contains("small") ? "adattata" : "esatta")),
            "prepared 4: big ones kept, small ones made from the big one (" + p.SourceSize + ")");
        ToolReport a = tool.Apply();
        Check(a.Ok && a.Int("installed") == 4, "apply: " + a.Get("message"));
        CarState after = tool.Scan(true);
        Check(after.Changed == 4, "after the install: 4 changed");
        Check(after.Targets.All(t => t.Current != null && t.Current.SequenceEqual(p.Items[t.Index].Png!)), "pictures in the HMI = the prepared ones");

        Preparation fit = tool.Prepare(own, null, "fit", after);
        Check(fit.Ok && fit.Items.All(i => i.Mode == "adattata"), "mode fit: fitted");

        Preparation two = tool.Prepare(own, small, "auto", after);
        Check(two.Ok && two.SmallSize == "512x256" && two.Items.All(i => i.Ok && i.FromSmall == i.Target.Name.Contains("small")),
            "two PNG: the small pictures from the second, the others from the first");
        Check(two.Items.Where(i => i.FromSmall).All(i => i.Mode == "esatta"), "two PNG: the small PNG kept as it is (512x256 in the factory place)");

        ToolReport r = tool.Restore();
        Check(r.Ok && r.Int("restored") == 4, "restore: " + r.Get("message"));
        CarState back = tool.Scan(true);
        Check(back.Changed == 0, "factory again");
        Check(back.Targets.All(t => t.Current!.SequenceEqual(st.Targets[t.Index].Current!)), "the same bytes as before the change");

        tool.CleanWork();
        hu.CleanStage();
        Check(!Directory.Exists(HeadUnit.Stage) && !Directory.Exists(CarTool.WorkDir), "stage and work folder taken away");
        string log = File.ReadAllText(Log.FilePath);
        Check(!log.Contains(pwd), "password never in the log");
        Console.WriteLine(_ok + " OK, " + _ko + " KO");
        return _ko == 0 ? 0 : 1;
    }
}
