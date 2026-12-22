using System;
using System.Collections.Generic;
using System.Globalization;
using System.IO;
using System.Linq;
using System.Text;

namespace CarImagePlus.Core
{
    /// <summary>Report of one run of carimage-tool: key=value lines.</summary>
    public sealed class ToolReport
    {
        public Dictionary<string, string> Values { get; } = new Dictionary<string, string>(StringComparer.Ordinal);
        public string Raw { get; private set; } = "";

        public static ToolReport Parse(string text)
        {
            var r = new ToolReport { Raw = text };
            foreach (string line in text.Replace("\r\n", "\n").Split('\n'))
            {
                int eq = line.IndexOf('=');
                if (eq > 0)
                {
                    r.Values[line.Substring(0, eq)] = line.Substring(eq + 1);
                }
            }
            return r;
        }

        public string Get(string key)
        {
            return Values.TryGetValue(key, out string? v) ? v : "";
        }

        public int Int(string key)
        {
            return int.TryParse(Get(key), NumberStyles.Integer, CultureInfo.InvariantCulture, out int v) ? v : 0;
        }

        public bool Ok
        {
            get { return Get("result") == "ok"; }
        }

        public bool Done
        {
            get { return Get("done") == "1"; }
        }
    }

    /// <summary>One picture of the car in the HMI, as carimage-tool scan reports it.</summary>
    public sealed class Target
    {
        public int Index { get; set; }
        /// <summary>Path under /opt/hmi/ID5/data/ro.</summary>
        public string Rel { get; set; } = "";
        public string Size { get; set; } = "";
        /// <summary>originale | modificata | sconosciuta</summary>
        public string State { get; set; } = "";
        /// <summary>Where carimage-tool takes the factory picture from, as it writes it ("nessuna" if none).</summary>
        public string Factory { get; set; } = "";
        public string Note { get; set; } = "";
        public byte[]? Current { get; set; }

        public string Name
        {
            get { return Rel.Substring(Rel.LastIndexOf('/') + 1); }
        }

        public bool Phev
        {
            get { return Rel.IndexOf("phev", StringComparison.OrdinalIgnoreCase) >= 0; }
        }

        /// <summary>Short name for the screen: brand (first folder), big / small, PHEV, size ("MINI grande PHEV  512x256").</summary>
        public string Label
        {
            get
            {
                string first = Rel.Split('/')[0];
                string brand = first == "mini" ? "MINI" : first == "bmw" ? "BMW" : first == "bmwm" ? "BMW M" : first.ToUpperInvariant();
                string kind = Name.IndexOf("small", StringComparison.OrdinalIgnoreCase) >= 0 ? L.T(" piccola", " small")
                    : Name.IndexOf("herographic", StringComparison.OrdinalIgnoreCase) >= 0 ? L.T(" grande", " big") : "";
                return brand + kind + (Phev ? " PHEV" : "") + "  " + Size;
            }
        }

        public string StateText
        {
            get
            {
                switch (State)
                {
                    case "originale":
                        return L.T("di fabbrica", "factory");
                    case "modificata":
                        return L.T("cambiata", "changed");
                    default:
                        return L.T("non so dire (nessuna copia di fabbrica)", "cannot tell (no factory copy)");
                }
            }
        }
    }

    public sealed class CarState
    {
        public string Series { get; set; } = "";
        public string SeriesFrom { get; set; } = "";
        public List<Target> Targets { get; } = new List<Target>();

        public int Changed
        {
            get { return Targets.Count(t => t.State != "originale"); }
        }
    }

    /// <summary>One prepared picture: what carimage-tool prepare made for a target.</summary>
    public sealed class Prepared
    {
        public Target Target { get; set; } = new Target();
        public string Result { get; set; } = "";
        /// <summary>esatta | adattata</summary>
        public string Mode { get; set; } = "";
        /// <summary>Made from the second PNG (the small pictures of the tile, when two PNG were chosen).</summary>
        public bool FromSmall { get; set; }
        public byte[]? Png { get; set; }

        public bool Ok
        {
            get { return Result == "ok"; }
        }
    }

    public sealed class Preparation
    {
        public string Source { get; set; } = "";
        public string SourceSize { get; set; } = "";
        public bool SourceTransparent { get; set; }
        /// <summary>Second PNG for the small pictures of the tile ("" when one PNG is used for all).</summary>
        public string SmallSource { get; set; } = "";
        public string SmallSize { get; set; } = "";
        public bool SmallTransparent { get; set; }
        public List<Prepared> Items { get; } = new List<Prepared>();
        public string Message { get; set; } = "";
        public bool Ok { get; set; }
    }

    /// <summary>A factory picture of another car that the head unit has already (carimage-tool gallery).</summary>
    public sealed class GalleryItem
    {
        /// <summary>Series, with what follows it in the name of the file: "F56", "F56 BEV".</summary>
        public string Name { get; set; } = "";
        public string Path { get; set; } = "";
        public byte[] Png { get; set; } = Array.Empty<byte>();
    }

    /// <summary>What was seen after the restart command.</summary>
    public enum RestartOutcome
    {
        /// <summary>Restarted, the SSH connection still up.</summary>
        SshKept,
        /// <summary>The connection fell and SSH answers again.</summary>
        SshBack,
        /// <summary>The connection fell and SSH does not answer (a temporary SSH closes at every start of the unit).</summary>
        SshClosed,
        /// <summary>The head unit still answers and nothing shows that it restarted.</summary>
        NoSign,
    }

    /// <summary>
    /// carimage-tool over SSH: the same program the plugin in MINI Connected / ConnectedDrive starts on the head unit.
    /// It is copied into the staging folder on hu-omap (/var partition, where programs run) and started there with
    ///  on -f /net/hu-omap/ ; its report is read back. Every check and every write is done by carimage-tool itself
    /// (core/carimg.h): this class only moves files and shows the results.
    /// </summary>
    public sealed class CarTool
    {
        /// <summary>Folder of carimage-tool on the head unit (factory copies, probation, log): shared with the plugin.</summary>
        public const string DataDir = "/var/opt/carimageplus";
        /// <summary>Prepared pictures of this program (the plugin uses DataDir/work).</summary>
        public const string WorkDir = DataDir + "/pc-work";
        public const string HmiRo = "/opt/hmi/ID5/data/ro";

        private readonly HeadUnit _hu;
        private string _exe = "";

        public CarTool(HeadUnit hu)
        {
            _hu = hu;
        }

        /// <summary>carimage-tool for ARM QNX, embedded in this exe at build time (tool/out/carimage-tool).</summary>
        public static byte[] Binary()
        {
            using Stream? s = typeof(CarTool).Assembly.GetManifestResourceStream("carimage-tool");
            if (s == null)
            {
                throw new StepException(L.T("carimage-tool manca dentro il programma: build non completa.", "carimage-tool is missing inside the program: incomplete build."));
            }
            using var m = new MemoryStream();
            s.CopyTo(m);
            return m.ToArray();
        }

        /// <summary>Copies carimage-tool into the staging folder (checked byte for byte) and makes it executable.</summary>
        public void Deploy()
        {
            if (!_hu.TransferReady)
            {
                _hu.TransferSelfTest();
            }
            _exe = HeadUnit.Stage + "/carimage-tool";
            byte[] bin = Binary();
            Log.Write("carimage-tool " + bin.Length + " byte, sha256 " + Hash.Sha256(bin));
            _hu.Upload(bin, _exe);
            CmdResult c = _hu.OmapShell("chmod 755 " + _exe + " && echo CHMOD-OK", 20);
            if (!c.Text.Contains("CHMOD-OK"))
            {
                throw new StepException(L.T("Non riesco a rendere eseguibile carimage-tool: ", "Cannot make carimage-tool executable: ") + c.All.Trim());
            }
        }

        /// <summary>Runs carimage-tool on hu-omap and reads its report. The arguments must not contain single quotes or spaces.</summary>
        private ToolReport Run(string args, int timeoutSec)
        {
            if (_exe.Length == 0)
            {
                Deploy();
            }
            string report = HeadUnit.Stage + "/report.txt";
            _hu.OmapShell("rm -f " + report, 20, null, true);
            CmdResult r = _hu.Run("on -f " + HeadUnit.Omap + " " + _exe + " " + args + (L.English ? " --lang en" : "") + " --out " + report + " 2>&1", timeoutSec);
            if (r.TimedOut)
            {
                throw new StepException(L.T("carimage-tool non ha risposto entro ", "carimage-tool did not answer within ") + timeoutSec + " s.");
            }
            byte[]? data = _hu.Download(report);
            if (data == null)
            {
                throw new StepException(L.T("carimage-tool non ha scritto il resoconto (uscita ", "carimage-tool wrote no report (exit ")
                    + (r.Exit?.ToString(CultureInfo.InvariantCulture) ?? "?") + "): " + r.All.Trim());
            }
            ToolReport rep = ToolReport.Parse(Encoding.UTF8.GetString(data));
            Log.Write("Resoconto di carimage-tool:\n" + rep.Raw.TrimEnd());
            if (!rep.Done)
            {
                throw new StepException(L.T("Resoconto di carimage-tool incompleto.", "Incomplete carimage-tool report."));
            }
            return rep;
        }

        public CarState Scan(bool readPictures)
        {
            ToolReport rep = Run("scan", 120);
            if (!rep.Ok)
            {
                throw new StepException(L.Accenti(rep.Get("message")));
            }
            var st = new CarState
            {
                Series = rep.Get("series"),
                SeriesFrom = rep.Get("series_from"),
            };
            int n = rep.Int("targets");
            for (int i = 0; i < n; i++)
            {
                var t = new Target
                {
                    Index = i,
                    Rel = rep.Get("t" + i + ".rel"),
                    Size = rep.Get("t" + i + ".size"),
                    State = rep.Get("t" + i + ".state"),
                    Factory = rep.Get("t" + i + ".factory"),
                    Note = rep.Get("t" + i + ".note"),
                };
                if (readPictures && t.Rel.Length > 0)
                {
                    t.Current = _hu.Download(HmiRo + "/" + t.Rel);
                }
                st.Targets.Add(t);
            }
            return st;
        }

        /// <summary>Keeps on the PC a copy of the pictures in use now (before a change), in AppPaths.PcCopies/series/date.</summary>
        public static string SaveCopies(CarState st)
        {
            string dir = Path.Combine(AppPaths.PcCopies, st.Series.Length > 0 ? st.Series : "auto", DateTime.Now.ToString("yyyyMMdd-HHmmss", CultureInfo.InvariantCulture));
            Directory.CreateDirectory(dir);
            var list = new StringBuilder();
            foreach (Target t in st.Targets)
            {
                if (t.Current == null)
                {
                    continue;
                }
                File.WriteAllBytes(Path.Combine(dir, t.Name), t.Current);
                list.Append(Hash.Sha256(t.Current)).Append("  ").Append(t.Rel).Append("  (").Append(t.State).Append(")\n");
            }
            File.WriteAllText(Path.Combine(dir, "SHA256SUMS.txt"), list.ToString(), new UTF8Encoding(false));
            Log.Write("Copia sul PC delle immagini in uso: " + dir);
            return dir;
        }

        /// <summary>
        /// Sends the PNG of the PC to the head unit and lets carimage-tool prepare the new pictures (nothing installed).
        /// With smallPath the small pictures of the tile are made from that second PNG (carimage-tool prepare --small),
        /// all the others from pngPath; without it every picture comes from pngPath.
        /// </summary>
        public Preparation Prepare(string pngPath, string? smallPath, string mode, CarState st)
        {
            byte[] src = File.ReadAllBytes(pngPath);
            byte[]? small = smallPath != null ? File.ReadAllBytes(smallPath) : null;
            if (src.Length > 32 * 1024 * 1024 || (small != null && small.Length > 32 * 1024 * 1024))
            {
                throw new StepException(L.T("Il PNG supera i 32 MB.", "The PNG is over 32 MB."));
            }
            string remote = HeadUnit.Stage + "/sorgente.png";
            _hu.Upload(src, remote);
            string cmd = "prepare " + remote + " " + WorkDir + " --mode " + mode;
            if (small != null)
            {
                string remote2 = HeadUnit.Stage + "/sorgente-piccola.png";
                _hu.Upload(small, remote2);
                cmd += " --small " + remote2;
            }
            ToolReport rep = Run(cmd, 300);
            var p = new Preparation
            {
                Source = pngPath,
                SourceSize = rep.Get("src.size"),
                SourceTransparent = rep.Get("src.transparent") == "1",
                SmallSource = smallPath ?? "",
                SmallSize = rep.Get("src2.size"),
                SmallTransparent = rep.Get("src2.transparent") == "1",
                Message = rep.Get("message"),
                Ok = rep.Ok,
            };
            foreach (Target t in st.Targets)
            {
                var it = new Prepared
                {
                    Target = t,
                    Result = rep.Get("t" + t.Index + ".result"),
                    Mode = rep.Get("t" + t.Index + ".mode"),
                    FromSmall = rep.Get("t" + t.Index + ".source") == "piccola",
                };
                if (it.Ok)
                {
                    it.Png = _hu.Download(WorkDir + "/t" + t.Index + ".png");
                }
                p.Items.Add(it);
            }
            return p;
        }

        /// <summary>Installs what Prepare made (carimage-tool apply). /fs/sda0 is made writable first, as the kits do.</summary>
        public ToolReport Apply()
        {
            _hu.RemountRw();
            return Run("apply " + WorkDir, 300);
        }

        public ToolReport Restore()
        {
            _hu.RemountRw();
            return Run("restore", 300);
        }

        /// <summary>
        /// Restarts the iDrive: carimage-tool reboot runs the unit's own OnOffDSICommander appreset (as MTools, iDriveDeck
        /// and nbt-evo-toolkit), with the library folders MTools gives it. Refused by carimage-tool while the
        /// pictures are being changed or a software update runs. Null when the unit went down before its report could
        /// be read (the restart started).
        /// </summary>
        public ToolReport? Reboot()
        {
            if (_exe.Length == 0)
            {
                Deploy();
            }
            string report = HeadUnit.Stage + "/report.txt";
            _hu.OmapShell("rm -f " + report, 20, null, true);
            _hu.OmapShell("PATH=/bin:/usr/bin:/sbin:/usr/sbin:/opt/sys/bin:/opt/car/bin:/opt/core/bin "
                + "LD_LIBRARY_PATH=/lib:/usr/lib:/boot/lib:/opt/sys/lib:/fs/sda0/lib:/lib/graphics/omap5430:/opt/car/lib:/opt/core/lib "
                + "GRAPHICS_ROOT=/lib/graphics/omap5430 "
                + _exe + " reboot" + (L.English ? " --lang en" : "") + " --out " + report + " 2>&1", 90);
            byte[]? data = null;
            try
            {
                if (_hu.Connected)
                {
                    data = _hu.Download(report);
                }
            }
            catch (Exception ex)
            {
                Log.Write("Resoconto di carimage-tool reboot non letto (" + ex.Message + "): la testata si sta spegnendo");
            }
            if (data == null)
            {
                return null;
            }
            ToolReport rep = ToolReport.Parse(Encoding.UTF8.GetString(data));
            Log.Write("Resoconto di carimage-tool:\n" + rep.Raw.TrimEnd());
            return rep;
        }

        /// <summary>
        /// Waits for the restart asked by Reboot. The restart empties /tmp of the head unit: the file carimage-tool put
        /// there first (marker) tells it when SSH stays up; otherwise the connection falls and SSH is waited for.
        /// </summary>
        public RestartOutcome WaitRestart(string marker, int port, int restartSec, int sshSec)
        {
            DateTime end = DateTime.Now.AddSeconds(restartSec);
            int silent = 0;
            while (DateTime.Now < end)
            {
                string answer = "";
                try
                {
                    if (_hu.Connected)
                    {
                        answer = marker.Length > 0 ? _hu.OmapShell("test -f " + marker + " && echo CIP-THERE || echo CIP-GONE", 10, null, true).Text
                            : _hu.OmapShell("echo CIP-THERE", 10, null, true).Text;
                    }
                }
                catch (Exception ex)
                {
                    Log.Write("Durante il riavvio: " + ex.Message);
                }
                if (answer.Contains("CIP-GONE"))
                {
                    return RestartOutcome.SshKept;
                }
                if (answer.Contains("CIP-THERE"))
                {
                    silent = 0;
                }
                else if (!_hu.Connected || !DiagNet.PortOpen(_hu.Host, port, 1500) || ++silent >= 3)
                {
                    Log.Write(L.T("Collegamento caduto: la testata si sta riavviando, aspetto SSH (al massimo ", "Connection lost: the head unit is restarting, waiting for SSH (at most ") + sshSec + " s).");
                    DateTime sshEnd = DateTime.Now.AddSeconds(sshSec);
                    while (DateTime.Now < sshEnd)
                    {
                        if (DiagNet.PortOpen(_hu.Host, port, 1500))
                        {
                            return RestartOutcome.SshBack;
                        }
                        System.Threading.Thread.Sleep(2000);
                    }
                    return RestartOutcome.SshClosed;
                }
                System.Threading.Thread.Sleep(2000);
            }
            return RestartOutcome.NoSign;
        }

        /// <summary>The factory pictures of the other cars in the head unit, whole (only read: nothing is changed there).</summary>
        public List<GalleryItem> Gallery()
        {
            ToolReport rep = Run("gallery " + DataDir + "/gallery", 300);
            if (!rep.Ok)
            {
                throw new StepException(L.Accenti(rep.Get("message")));
            }
            var list = new List<GalleryItem>();
            int n = rep.Int("gallery");
            for (int i = 0; i < n; i++)
            {
                var g = new GalleryItem { Name = rep.Get("g" + i + ".name"), Path = rep.Get("g" + i + ".path") };
                if (!System.Text.RegularExpressions.Regex.IsMatch(g.Path, @"^/[A-Za-z0-9_./-]+$") || !System.Text.RegularExpressions.Regex.IsMatch(g.Name, @"^[A-Z0-9 ]+$"))
                {
                    Log.Write("Immagine saltata, nome non previsto: " + g.Path);
                    continue;
                }
                byte[]? png = _hu.Download(g.Path);
                if (png != null)
                {
                    g.Png = png;
                    list.Add(g);
                }
            }
            return list;
        }

        /// <summary>Takes away the prepared pictures of this program (the staging folder is emptied by HeadUnit.CleanStage).</summary>
        public void CleanWork()
        {
            _hu.OmapShell("rm -rf " + WorkDir, 30, null, true);
        }
    }
}
