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
        Check(L.Accenti("le immagini sono gia' quelle di fabbrica") == "le immagini sono già quelle di fabbrica"
              && L.Accenti("il PNG piccolo non e' stato usato") == "il PNG piccolo non è stato usato"
              && L.Accenti("tenuta com'e', c'e' piu' spazio, perche' no") == "tenuta com'è, c'è più spazio, perché no"
              && L.Accenti("E' l'auto dell'utente: un'altra") == "È l'auto dell'utente: un'altra"
              && L.Accenti("/mnt/x/sara'/a.png ok") == "/mnt/x/sara'/a.png ok",
              "Italian texts of carimage-tool with their accented letters: " + L.Accenti("tenuta com'e', c'e' piu' spazio, perche' no"));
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

        // restart: the fake unit has /opt/car/bin/OnOffDSICommander (plugin_host.sh); the PC carimage-tool only prints
        // what it would start, with its environment
        File.WriteAllText(CarTool.DataDir + "/busy", "1\n");
        ToolReport? busy = tool.Reboot();
        Check(busy != null && !busy.Ok && busy.Get("short") == "aspetta: cambio immagini in corso", "restart refused while apply/restore runs: " + busy?.Get("message"));
        File.Delete(CarTool.DataDir + "/busy");
        ToolReport? rb = tool.Reboot();
        string outRb = File.ReadAllText(CarTool.DataDir + "/reboot-out.txt");
        Check(rb != null && rb.Ok && outRb.Contains("fake /opt/car/bin/OnOffDSICommander appreset"), "restart: OnOffDSICommander appreset started: " + rb?.Get("message"));
        Check(outRb.Contains("env PATH=/bin:/usr/bin:/sbin:/usr/sbin:/opt/sys/bin:/opt/car/bin:/opt/core/bin\n")
            && outRb.Contains("env LD_LIBRARY_PATH=/lib:/usr/lib:/boot/lib:/opt/sys/lib:/fs/sda0/lib:/lib/graphics/omap5430:/opt/car/lib:/opt/core/lib\n"), "restart: PATH and LD_LIBRARY_PATH");
        string marker = rb?.Get("marker") ?? "";
        Check(marker.Length > 0 && File.Exists(marker) && tool.WaitRestart(marker, 2222, 5, 5) == RestartOutcome.NoSign, "restart: marker still there, unit still up: no sign of a restart");
        var wipe = System.Threading.Tasks.Task.Run(() => { System.Threading.Thread.Sleep(3000); File.Delete(marker); });
        Check(tool.WaitRestart(marker, 2222, 30, 5) == RestartOutcome.SshKept, "restart: /tmp emptied, SSH still up: restarted");
        wipe.Wait();

        // the pictures of the other cars, whole, as in the update repository; English texts of carimage-tool
        L.English = true;
        System.Collections.Generic.List<GalleryItem> gal = tool.Gallery();
        Check(gal.Count == 8 && gal[0].Name == "F45" && gal.All(g => g.Png.SequenceEqual(File.ReadAllBytes(g.Path))), "gallery: " + string.Join(" ", gal.Select(g => g.Name)) + " (the file with no known series left out)");
        ToolReport none = tool.Restore();
        Check(none.Get("message") == "the pictures are the factory ones already", "English texts: " + none.Get("message"));
        L.English = false;

        tool.CleanWork();
        hu.CleanStage();
        Check(!Directory.Exists(HeadUnit.Stage) && !Directory.Exists(CarTool.WorkDir), "stage and work folder taken away");
        string log = File.ReadAllText(Log.FilePath);
        Check(!log.Contains(pwd), "password never in the log");
        // the unit goes down and SSH does not come back / comes back (the test's own sshd stopped and started)
        int Sh(string c) { using var pr = System.Diagnostics.Process.Start("/bin/sh", new[] { "-c", c })!; pr.WaitForExit(); return pr.ExitCode; }
        const string stop = "P=$(cat /tmp/sshd_cip.pid); C=$(pgrep -P $P); kill $P; for c in $C; do pkill -9 -P $c; kill -9 $c; done; true";
        using (HeadUnit hu2 = HeadUnit.Connect("127.0.0.1", pwd, 2222))
        {
            Sh(stop);
            RestartOutcome o2 = new CarTool(hu2).WaitRestart("", 2222, 20, 6);
            Check(o2 == RestartOutcome.SshClosed, "restart: connection fallen, SSH closed: " + o2);
        }
        Sh("/usr/sbin/sshd -f /tmp/sshd_cip.conf; sleep 1");
        using (HeadUnit hu3 = HeadUnit.Connect("127.0.0.1", pwd, 2222))
        {
            Sh(stop);
            var up = System.Threading.Tasks.Task.Run(() => { System.Threading.Thread.Sleep(5000); Sh("/usr/sbin/sshd -f /tmp/sshd_cip.conf"); });
            RestartOutcome o3 = new CarTool(hu3).WaitRestart("", 2222, 20, 30);
            Check(o3 == RestartOutcome.SshBack, "restart: connection fallen, SSH back: " + o3);
            up.Wait();
        }
        Console.WriteLine(_ok + " OK, " + _ko + " KO");
        return _ko == 0 ? 0 : 1;
    }
}
