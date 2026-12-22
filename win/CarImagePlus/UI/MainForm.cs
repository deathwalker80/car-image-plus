using System;
using System.Collections.Generic;
using System.Diagnostics;
using System.Drawing;
using System.IO;
using System.Linq;
using System.Threading;
using System.Threading.Tasks;
using System.Windows.Forms;
using CarImagePlus.Core;

namespace CarImagePlus.UI
{
    /// <summary>
    /// One window: header, state bar, on the left the connection and the new picture, on the right the pictures of the
    /// car now and the new ones prepared by the head unit, the action buttons at the bottom in a fixed order, the
    /// complete log at the bottom. Every check and every change is made by carimage-tool on the head unit.
    /// </summary>
    public sealed class MainForm : Form
    {
        private readonly Settings _settings;
        private HeadUnit? _hu;
        private CarTool? _tool;
        private CarState? _car;
        private List<GalleryItem>? _gallery;            // read once per connection
        private Preparation? _prep;
        private string _pngPath = "";
        private string _smallPath = "";
        private bool _two;
        private bool _busy;

        private readonly List<Button> _actions = new List<Button>();
        private LogView _log = null!;
        private Chip _stNet = null!;
        private Chip _stSsh = null!;
        private Chip _stCar = null!;
        private Chip _stBusy = null!;
        private BusyBar _busyBar = null!;
        private TextBox _host = null!;
        private TextBox _password = null!;
        private Label _png = null!;
        private Label _pngSmall = null!;
        private Label _pngInfo = null!;
        private RadioButton _oneOnly = null!;
        private RadioButton _twoPng = null!;
        private RadioButton _modeAuto = null!;
        private RadioButton _modeFit = null!;
        private RadioButton _modeExact = null!;
        private TileGrid _now = null!;
        private TileGrid _new = null!;
        private Label _nowTitle = null!;
        private Label _newTitle = null!;
        private Button _btnConnect = null!;
        private Button _btnRead = null!;
        private Button _btnChoose = null!;
        private Button _btnGallery = null!;
        private Button _btnPrepare = null!;
        private Button _btnInstall = null!;
        private Button _btnRestore = null!;
        private Button _btnReboot = null!;

        public MainForm()
        {
            _settings = Settings.Load();
            L.English = _settings.Language == "en";
            Text = "Car Image Plus " + AppInfo.Version + " by DeathWalkeR";
            BackColor = Theme.Back;
            ForeColor = Theme.Text;
            Font = Theme.Body;
            MinimumSize = new Size(1100, 760);
            Size = new Size(1280, 900);
            StartPosition = FormStartPosition.CenterScreen;
            Theme.DarkTitleBar(this);
            try
            {
                if (Environment.ProcessPath != null)
                {
                    Icon = Icon.ExtractAssociatedIcon(Environment.ProcessPath);
                }
            }
            catch (Exception)
            {
                // default icon
            }
            Log.Line += OnLogLine;
            BuildUi();
            Log.Write("Car Image Plus " + AppInfo.Version + " avviato. Log completo: " + Log.FilePath);
            FormClosing += (s, e) =>
            {
                _settings.Save();
                if (_hu != null)
                {
                    try
                    {
                        if (_hu.Connected)
                        {
                            _tool?.CleanWork();
                            _hu.CleanStage();
                        }
                    }
                    catch (Exception)
                    {
                        // unit gone
                    }
                    _hu.Dispose();
                }
                Log.ClearSecrets();
            };
        }

        // ------------------------------------------------------------------ layout

        private void BuildUi()
        {
            SuspendLayout();
            Controls.Clear();
            _actions.Clear();

            var root = new TableLayoutPanel
            {
                Dock = DockStyle.Fill,
                ColumnCount = 1,
                RowCount = 6,
                BackColor = Theme.Back,
                Padding = new Padding(0),
            };
            root.RowStyles.Add(new RowStyle(SizeType.Absolute, 64));
            root.RowStyles.Add(new RowStyle(SizeType.Absolute, 3));
            root.RowStyles.Add(new RowStyle(SizeType.Absolute, 46));
            root.RowStyles.Add(new RowStyle(SizeType.Percent, 100));
            root.RowStyles.Add(new RowStyle(SizeType.Absolute, 58));
            root.RowStyles.Add(new RowStyle(SizeType.Absolute, 190));

            // header
            var header = new Panel { Dock = DockStyle.Fill, BackColor = Theme.Panel, Margin = new Padding(0) };
            var logo = new PictureBox { Size = new Size(46, 46), Location = new Point(14, 9), SizeMode = PictureBoxSizeMode.Zoom, Image = AppIconImage() };
            header.Controls.Add(logo);
            var title = Theme.Label("Car Image Plus", Theme.Heading);
            title.Location = new Point(68, 9);
            header.Controls.Add(title);
            var version = Theme.Label(AppInfo.Version + "  by DeathWalkeR", Theme.Small, Theme.Dim);
            version.Location = new Point(70, 37);
            header.Controls.Add(version);
            var sub = Theme.Label(L.T("Immagine dell'auto nella testata NBT EVO (MINI / BMW) via cavo ENET, senza chiavetta",
                "Picture of the car in the NBT EVO head unit (MINI / BMW) over the ENET cable, no USB stick"), Theme.Small, Theme.Dim);
            sub.Location = new Point(68 + Math.Max(title.PreferredWidth, version.PreferredWidth) + 34, 23);
            header.Controls.Add(sub);
            var lang = Theme.Button(L.English ? "Italiano" : "English");
            lang.MinimumSize = new Size(100, 34);
            lang.Click += (s, e) =>
            {
                if (_busy)
                {
                    return;
                }
                L.English = !L.English;
                _settings.Language = L.English ? "en" : "it";
                _settings.Save();
                var lines = new List<(string text, Color color)>(_log.Lines);
                string host = _host.Text, pwd = _password.Text;
                BuildUi();
                _host.Text = host;
                _password.Text = pwd;
                _log.SetLines(lines);
                ShowCar();
                ShowPreparation();
            };
            header.Controls.Add(lang);
            header.Resize += (s, e) => lang.Location = new Point(header.Width - lang.Width - 18, 15);
            root.Controls.Add(header, 0, 0);

            _busyBar = new BusyBar { Dock = DockStyle.Fill, Margin = new Padding(0) };
            root.Controls.Add(_busyBar, 0, 1);

            var state = new FlowLayoutPanel { Dock = DockStyle.Fill, BackColor = Theme.Back, Padding = new Padding(16, 10, 0, 0), WrapContents = false, Margin = new Padding(0) };
            _stNet = new Chip();
            _stSsh = new Chip();
            _stCar = new Chip();
            _stBusy = new Chip { Visible = false, ForeColor = Theme.Accent };
            state.Controls.AddRange(new Control[] { _stNet, _stSsh, _stCar, _stBusy });
            root.Controls.Add(state, 0, 2);

            // body: left column (connection, new picture), right column (pictures now, new pictures)
            var body = new TableLayoutPanel { Dock = DockStyle.Fill, ColumnCount = 2, RowCount = 2, BackColor = Theme.Back, Padding = new Padding(16, 4, 16, 0), Margin = new Padding(0) };
            body.ColumnStyles.Add(new ColumnStyle(SizeType.Absolute, 360));
            body.ColumnStyles.Add(new ColumnStyle(SizeType.Percent, 100));
            body.RowStyles.Add(new RowStyle(SizeType.Percent, 50));
            body.RowStyles.Add(new RowStyle(SizeType.Percent, 50));

            body.Controls.Add(CardConnection(), 0, 0);
            body.Controls.Add(CardNewPicture(), 0, 1);
            _now = new TileGrid { Dock = DockStyle.Fill, EmptyText = L.T("Collega la testata: qui compaiono le immagini dell'auto che ha adesso.", "Connect the head unit: the pictures of the car it has now appear here.") };
            _nowTitle = Theme.Label(L.T("Adesso nella testata", "In the head unit now"), Theme.Bold, Theme.Dim);
            body.Controls.Add(CardWith(_nowTitle, _now, new Padding(14, 0, 0, 12)), 1, 0);
            _new = new TileGrid { Dock = DockStyle.Fill, EmptyText = NewEmpty };
            _newTitle = Theme.Label(L.T("Nuove (preparate, non ancora installate)", "New (prepared, not installed yet)"), Theme.Bold, Theme.Dim);
            body.Controls.Add(CardWith(_newTitle, _new, new Padding(14, 0, 0, 0)), 1, 1);
            root.Controls.Add(body, 0, 3);

            // action buttons, always in this order
            var bar = new FlowLayoutPanel { Dock = DockStyle.Fill, WrapContents = false, Padding = new Padding(16, 12, 0, 0), BackColor = Theme.Back, Margin = new Padding(0) };
            _btnConnect = Action(bar, L.T("Collega", "Connect"), true, DoConnect);
            _btnRead = Action(bar, L.T("Rileggi l'auto", "Read the car again"), false, () => RunTask(L.T("Lettura delle immagini dell'auto", "Reading the pictures of the car"), ReadCar));
            _btnChoose = Action(bar, L.T("Scegli il PNG...", "Choose the PNG..."), false, DoChoose);
            _btnGallery = Action(bar, L.T("Scegli dalla testata...", "Choose from the head unit..."), false, DoGallery);
            _btnPrepare = Action(bar, L.T("Prepara", "Prepare"), false, DoPrepare);
            _btnInstall = Action(bar, L.T("Installa", "Install"), true, DoInstall);
            _btnRestore = Action(bar, L.T("Rimetti quelle di fabbrica", "Put the factory ones back"), false, DoRestore);
            _btnReboot = Action(bar, L.T("Riavvia la testata", "Restart the head unit"), false, DoReboot);
            root.Controls.Add(bar, 0, 4);

            // log
            var logOuter = new Panel { Dock = DockStyle.Fill, BackColor = Theme.Back, Padding = new Padding(16, 6, 16, 14), Margin = new Padding(0) };
            var logCard = new Card { Dock = DockStyle.Fill, Padding = new Padding(14, 8, 14, 12) };
            _log = new LogView { Dock = DockStyle.Fill };
            var logBar = new TableLayoutPanel { Dock = DockStyle.Top, Height = 46, ColumnCount = 2, BackColor = Theme.Panel };
            logBar.ColumnStyles.Add(new ColumnStyle(SizeType.Percent, 100));
            logBar.ColumnStyles.Add(new ColumnStyle(SizeType.AutoSize));
            var logTitle = Theme.Label(L.T("Log completo", "Complete log"), Theme.Bold, Theme.Dim);
            logTitle.Anchor = AnchorStyles.Left;
            logBar.Controls.Add(logTitle, 0, 0);
            var openLog = Theme.Button(L.T("Apri cartella dei log", "Open log folder"));
            openLog.Click += (s, e) => OpenFolder(AppPaths.Logs);
            var openCopies = Theme.Button(L.T("Apri copie sul PC", "Open PC copies"));
            openCopies.Click += (s, e) => OpenFolder(AppPaths.PcCopies);
            var clear = Theme.Button(L.T("Pulisci finestra", "Clear window"));
            clear.Click += (s, e) => _log.ClearLines();
            var logButtons = new FlowLayoutPanel { AutoSize = true, WrapContents = false, BackColor = Theme.Panel, Margin = new Padding(0, 2, 0, 0) };
            logButtons.Controls.Add(openLog);
            logButtons.Controls.Add(openCopies);
            logButtons.Controls.Add(clear);
            logBar.Controls.Add(logButtons, 1, 0);
            logCard.Controls.Add(new Frame(_log) { Dock = DockStyle.Fill });
            logCard.Controls.Add(logBar);
            logOuter.Controls.Add(logCard);
            root.Controls.Add(logOuter, 0, 5);

            Controls.Add(root);
            // the window never gets narrower than its row of buttons, whatever the language and the scale of Windows
            int row = bar.Padding.Horizontal + 16 + (Width - ClientSize.Width);
            foreach (Button b in _actions)
            {
                row += b.GetPreferredSize(Size.Empty).Width + b.Margin.Horizontal;
            }
            MinimumSize = new Size(Math.Max(1100, row), 760);
            ResumeLayout(true);
            RefreshState();
        }

        private Button Action(FlowLayoutPanel bar, string text, bool primary, Action click)
        {
            Button b = Theme.Button(text, primary);
            b.Click += (s, e) => click();
            bar.Controls.Add(b);
            _actions.Add(b);
            return b;
        }

        private static Control CardWith(Label title, Control content, Padding margin)
        {
            var card = new Card { Dock = DockStyle.Fill, Margin = margin };
            var t = new TableLayoutPanel { Dock = DockStyle.Fill, ColumnCount = 1, RowCount = 2, BackColor = Theme.Panel };
            t.RowStyles.Add(new RowStyle(SizeType.AutoSize));
            t.RowStyles.Add(new RowStyle(SizeType.Percent, 100));
            title.Margin = new Padding(0, 0, 0, 8);
            t.Controls.Add(title, 0, 0);
            content.Margin = new Padding(0);
            t.Controls.Add(content, 0, 1);
            card.Controls.Add(t);
            return card;
        }

        private Control CardConnection()
        {
            var f = new FlowLayoutPanel { Dock = DockStyle.Fill, FlowDirection = FlowDirection.TopDown, WrapContents = false, BackColor = Theme.Panel };
            f.Controls.Add(Theme.Label(L.T("Testata", "Head unit"), Theme.Bold, Theme.Dim));
            f.Controls.Add(Theme.Label(L.T("Indirizzo (vuoto: la cerco da solo)", "Address (empty: found by itself)"), Theme.Small, Theme.Dim));
            _host = Theme.TextBox();
            _host.Width = 290;
            _host.Text = _settings.Host;
            f.Controls.Add(new Frame(_host) { Margin = new Padding(0, 0, 0, 8) });
            f.Controls.Add(Theme.Label(L.T("Password SSH di root", "SSH root password"), Theme.Small, Theme.Dim));
            _password = Theme.TextBox();
            _password.Width = 290;
            _password.UseSystemPasswordChar = true;
            _password.Text = HeadUnit.DefaultPassword;
            f.Controls.Add(new Frame(_password) { Margin = new Padding(0, 0, 0, 8) });
            var note = Theme.Label(L.T("Cavo ENET collegato e SSH aperto sulla testata (come per NBT Companion). La password non va mai nel log.",
                "ENET cable plugged in and SSH open on the head unit (as for NBT Companion). The password never goes into the log."), Theme.Small, Theme.Dim);
            note.MaximumSize = new Size(300, 0);
            f.Controls.Add(note);
            return CardShell(f, new Padding(0, 0, 0, 12));
        }

        private Control CardNewPicture()
        {
            var f = new FlowLayoutPanel { Dock = DockStyle.Fill, FlowDirection = FlowDirection.TopDown, WrapContents = false, BackColor = Theme.Panel };
            f.Controls.Add(Theme.Label(L.T("Immagine nuova", "New picture"), Theme.Bold, Theme.Dim));
            // one PNG for every picture (the small ones made from it, as the plug-in in the car does) or two: the big one
            // and the small one of the tile (their own radio group, apart from the way to put them in)
            var count = new FlowLayoutPanel { AutoSize = true, WrapContents = false, BackColor = Theme.Panel, Margin = new Padding(0, 0, 0, 2) };
            _oneOnly = Theme.Radio(L.T("Un PNG per tutte", "One PNG for all"), !_two);
            _twoPng = Theme.Radio(L.T("Due PNG", "Two PNG"), _two);
            _twoPng.CheckedChanged += (s, e) => SetTwo(_twoPng.Checked);       // _twoPng changes whichever is clicked
            count.Controls.Add(_oneOnly);
            count.Controls.Add(_twoPng);
            f.Controls.Add(count);
            _png = Theme.Label("");
            _png.MaximumSize = new Size(300, 0);
            f.Controls.Add(_png);
            _pngSmall = Theme.Label("");
            _pngSmall.MaximumSize = new Size(300, 0);
            f.Controls.Add(_pngSmall);
            ShowNames();
            _pngInfo = Theme.Label("", Theme.Small, Theme.Dim);
            _pngInfo.MaximumSize = new Size(300, 0);
            f.Controls.Add(_pngInfo);
            f.Controls.Add(Theme.Label(L.T("Come metterla", "How to put it in"), Theme.Small, Theme.Dim));
            _modeAuto = Theme.Radio(L.T("Automatica (consigliata)", "Automatic (recommended)"), true);
            _modeFit = Theme.Radio(L.T("Sempre adattata al posto dell'auto", "Always fitted to the car's place"), false);
            _modeExact = Theme.Radio(L.T("Esatta, tenuta com'è", "Exact, kept as it is"), false);
            f.Controls.Add(_modeAuto);
            f.Controls.Add(_modeFit);
            f.Controls.Add(_modeExact);
            return CardShell(f, new Padding(0));
        }

        /// <summary>The names of the chosen PNG: one for all, or the big one and the small one.</summary>
        private void ShowNames()
        {
            string none = L.T("nessun PNG scelto", "no PNG chosen");
            string big = _pngPath.Length > 0 ? Path.GetFileName(_pngPath) : none;
            if (!_two)
            {
                _png.Text = big;
                _pngSmall.Text = L.T("Piccola: fatta dallo stesso PNG", "Small: made from the same PNG");
                _pngSmall.ForeColor = Theme.Dim;
                return;
            }
            _png.Text = L.T("Grande: ", "Big: ") + big;
            _pngSmall.Text = L.T("Piccola: ", "Small: ") + (_smallPath.Length > 0 ? Path.GetFileName(_smallPath) : L.T("da scegliere (Scegli il PNG...)", "to choose (Choose the PNG...)"));
            _pngSmall.ForeColor = _smallPath.Length > 0 ? Theme.Text : Theme.Warn;
        }

        private void SetTwo(bool two)
        {
            if (two == _two)
            {
                return;
            }
            if (_busy)                                  // the head unit is working on the old choice: it stays
            {
                _twoPng.Checked = _two;
                _oneOnly.Checked = !_two;
                return;
            }
            _two = two;
            _prep = null;
            _pngInfo.Text = "";
            ShowNames();
            ShowPreparation();
            Log.Write(two ? "Due PNG: grande e piccola" : "Un PNG per tutte (la piccola fatta dallo stesso PNG)");
        }

        private static Control CardShell(Control inner, Padding margin)
        {
            var card = new Card { Dock = DockStyle.Fill, Margin = margin };
            inner.Dock = DockStyle.Fill;
            card.Controls.Add(inner);
            return card;
        }

        private static Image? AppIconImage()
        {
            using Stream? s = typeof(MainForm).Assembly.GetManifestResourceStream("CarImagePlus.png");
            if (s == null)
            {
                return null;
            }
            using var src = Image.FromStream(s);
            return new Bitmap(src);
        }

        private static string NewEmpty
        {
            get { return L.T("Scegli un PNG: la testata prepara qui le immagini nuove, senza installarle.", "Choose a PNG: the head unit prepares the new pictures here, without installing them."); }
        }

        private string Mode
        {
            get { return _modeExact.Checked ? "exact" : _modeFit.Checked ? "fit" : "auto"; }
        }

        // ------------------------------------------------------------------ actions

        private void DoConnect()
        {
            string host = _host.Text.Trim();
            string pwd = _password.Text;
            if (pwd.Length == 0)
            {
                Warn(L.T("Scrivi la password SSH della testata.", "Type the SSH password of the head unit."));
                return;
            }
            Log.AddSecret(pwd);
            RunTask(L.T("Collegamento alla testata", "Connecting to the head unit"), () =>
            {
                if (_hu != null)
                {
                    _hu.Dispose();
                    _hu = null;
                    _tool = null;
                }
                string? found = DiagNet.FindSsh(host, null, 1500);
                if (found == null)
                {
                    throw new StepException(L.T("Nessuna testata risponde sulla porta 22 (provati: ", "No head unit answers on port 22 (tried: ")
                        + string.Join(", ", new[] { host }.Where(h => h.Length > 0).Concat(DiagNet.DefaultHosts))
                        + L.T("). Controlla il cavo ENET e che SSH sia aperto. Uno SSH temporaneo (es. Bavarian SSH) si chiude a ogni riavvio della testata e va riaperto.",
                            "). Check the ENET cable and that SSH is open. A temporary SSH (e.g. Bavarian SSH) closes every time the head unit restarts and must be opened again."));
                }
                _hu = HeadUnit.Connect(found, pwd);
                _settings.Host = found;
                _hu.TransferSelfTest();
                _tool = new CarTool(_hu);
                _tool.Deploy();
                _gallery = null;
                ReadCar();
                BeginInvoke(new Action(() => _host.Text = found));
            }, false);
        }

        private void ReadCar()
        {
            CarTool tool = _tool ?? throw new StepException(L.T("Prima collega la testata.", "Connect the head unit first."));
            _car = tool.Scan(true);
            Log.Write("Auto " + _car.Series + " (" + _car.SeriesFrom + "): " + _car.Targets.Count + " immagini, " + _car.Changed + " cambiate");
            BeginInvoke(new Action(ShowCar));
        }

        /// <summary>One PNG: one dialog. Two PNG: the big one, then the small one.</summary>
        private void DoChoose()
        {
            string? big = AskPng(_two ? L.T("PNG della vettura grande (meglio con lo sfondo trasparente)", "PNG of the big car (best with a transparent background)")
                : L.T("PNG dell'auto (meglio con lo sfondo trasparente)", "PNG of the car (best with a transparent background)"));
            if (big == null)
            {
                return;
            }
            _pngPath = big;
            Log.Write((_two ? "PNG scelto per la vettura grande: " : "PNG scelto: ") + _pngPath + " (" + new FileInfo(_pngPath).Length + " byte, sha256 " + Hash.Sha256File(_pngPath) + ")");
            if (_two)
            {
                string? small = AskPng(L.T("PNG della vettura piccola (meglio con lo sfondo trasparente)", "PNG of the small car (best with a transparent background)"));
                _smallPath = small ?? "";
                if (small != null)
                {
                    Log.Write("PNG scelto per la vettura piccola: " + _smallPath + " (" + new FileInfo(_smallPath).Length + " byte, sha256 " + Hash.Sha256File(_smallPath) + ")");
                }
            }
            _prep = null;
            ShowNames();
            _pngInfo.Text = "";
            ShowPreparation();
            if (_hu != null && _hu.Connected && _car != null && (!_two || _smallPath.Length > 0))
            {
                DoPrepare();
            }
        }

        /// <summary>The picture of another car that the head unit already has: read from there, kept on the PC, then used as any PNG.</summary>
        private void DoGallery()
        {
            RunTask(L.T("Lettura delle immagini delle altre auto nella testata", "Reading the pictures of the other cars in the head unit"), () =>
            {
                CarTool tool = _tool ?? throw new StepException(L.T("Prima collega la testata.", "Connect the head unit first."));
                _gallery ??= tool.Gallery();
                if (_gallery.Count == 0)
                {
                    throw new StepException(L.T("Nella testata non ci sono immagini di altre auto.", "The head unit has no pictures of other cars."));
                }
            }, true, ChooseFromGallery);
        }

        private void ChooseFromGallery()
        {
            List<GalleryItem>? items = _gallery;
            if (items == null)
            {
                return;
            }
            string? big = AskGallery(items, _two ? L.T("Immagini nella testata - vettura grande", "Pictures in the head unit - big car") : L.T("Immagini nella testata", "Pictures in the head unit"));
            if (big == null)
            {
                return;
            }
            string? small = _two ? AskGallery(items, L.T("Immagini nella testata - vettura piccola", "Pictures in the head unit - small car")) : null;
            _pngPath = big;
            _smallPath = small ?? "";
            _prep = null;
            ShowNames();
            _pngInfo.Text = "";
            ShowPreparation();
            if (_hu != null && _hu.Connected && _car != null && (!_two || _smallPath.Length > 0))
            {
                DoPrepare();
            }
        }

        private string? AskGallery(List<GalleryItem> items, string title)
        {
            using var f = new GalleryForm(title, items);
            if (f.ShowDialog(this) != DialogResult.OK || f.Chosen == null)
            {
                return null;
            }
            string path = Path.Combine(AppPaths.FromUnit, f.Chosen.Name + ".png");
            File.WriteAllBytes(path, f.Chosen.Png);
            Log.Write("Immagine scelta dalla testata: " + f.Chosen.Name + " (" + f.Chosen.Path + ", " + f.Chosen.Png.Length + " byte, sha256 " + Hash.Sha256(f.Chosen.Png) + ")");
            return path;
        }

        private string? AskPng(string title)
        {
            using var d = new OpenFileDialog
            {
                Title = title,
                Filter = "PNG (*.png)|*.png",
                InitialDirectory = Directory.Exists(_settings.LastFolder) ? _settings.LastFolder : Environment.GetFolderPath(Environment.SpecialFolder.MyPictures),
            };
            if (d.ShowDialog(this) != DialogResult.OK)
            {
                return null;
            }
            _settings.LastFolder = Path.GetDirectoryName(d.FileName) ?? "";
            _settings.Save();
            return d.FileName;
        }

        private void DoPrepare()
        {
            if (_pngPath.Length == 0)
            {
                Warn(L.T("Prima scegli il PNG.", "Choose the PNG first."));
                return;
            }
            if (_two && _smallPath.Length == 0)
            {
                Warn(L.T("Hai scelto due PNG: scegli anche quello della vettura piccola (Scegli il PNG...).", "Two PNG chosen: choose the one of the small car too (Choose the PNG...)."));
                return;
            }
            if (_hu == null || !_hu.Connected)
            {
                Warn(L.T("Prima collega la testata (Collega).", "Connect the head unit first (Connect)."));
                return;
            }
            string path = _pngPath;
            string? smallPath = _two ? _smallPath : null;
            string mode = Mode;
            _prep = null;
            ShowPreparation();
            _new.EmptyText = L.T("La testata sta preparando le immagini nuove...", "The head unit is preparing the new pictures...");
            RunTask(L.T("Preparazione delle immagini nuove (sulla testata)", "Preparing the new pictures (on the head unit)"), () =>
            {
                CarTool tool = _tool ?? throw new StepException(L.T("Prima collega la testata.", "Connect the head unit first."));
                if (_car == null)
                {
                    ReadCar();
                }
                CarState car = _car ?? throw new StepException(L.T("Auto non letta.", "Car not read."));
                try
                {
                    _prep = tool.Prepare(path, smallPath, mode, car);
                }
                finally
                {
                    BeginInvoke(new Action(ShowPreparation));
                }
                if (!_prep.Ok)
                {
                    throw new StepException(L.T("Nessuna immagine preparata: ", "No picture prepared: ") + PrepFailure(_prep));
                }
            });
        }

        private void DoInstall()
        {
            if (_prep == null || !_prep.Ok || _car == null)
            {
                Warn(L.T("Prima prepara le immagini nuove (Scegli il PNG, poi Prepara).", "Prepare the new pictures first (Choose the PNG, then Prepare)."));
                return;
            }
            int n = _prep.Items.Count(i => i.Ok);
            string list = string.Join("\n", _prep.Items.Where(i => i.Ok).Select(i => "  " + i.Target.Rel));
            if (!Confirm(L.T("Installo " + n + " immagini nuove dell'auto " + _car.Series + ":\n", "Install " + n + " new pictures of the car " + _car.Series + ":\n") + list + "\n\n"
                + L.T("Prima salvo sul PC una copia di quelle in uso; le immagini di fabbrica restano anche sulla testata (Rimetti quelle di fabbrica). "
                    + "Si vedono dopo il riavvio della testata (pulsante Riavvia la testata).\n\nProcedo?",
                    "First a copy of the pictures in use is saved on the PC; the factory pictures stay on the head unit too (Put the factory ones back). "
                    + "They show after a restart of the head unit (button Restart the head unit).\n\nGo ahead?")))
            {
                return;
            }
            RunTask(L.T("Installazione delle immagini nuove", "Installing the new pictures"), () =>
            {
                CarTool tool = _tool ?? throw new StepException(L.T("Prima collega la testata.", "Connect the head unit first."));
                CarState before = tool.Scan(true);
                CarTool.SaveCopies(before);
                ToolReport r = tool.Apply();
                ReadCar();
                if (!r.Ok)
                {
                    throw new StepException(L.Accenti(r.Get("message")));
                }
                Log.Write("OK: " + L.Accenti(r.Get("message")));
                BeginInvoke(new Action(() => Info(L.Accenti(r.Get("message")))));
            });
        }

        private void DoRestore()
        {
            if (_car == null)
            {
                Warn(L.T("Prima collega la testata.", "Connect the head unit first."));
                return;
            }
            if (_car.Changed == 0 && !Confirm(L.T("Le immagini risultano già quelle di fabbrica. Le riscrivo lo stesso?", "The pictures already look like the factory ones. Write them again anyway?")))
            {
                return;
            }
            if (_car.Changed > 0 && !Confirm(L.T("Rimetto le immagini di fabbrica dell'auto " + _car.Series + " (" + _car.Changed + " cambiate)? Prima salvo sul PC una copia di quelle in uso.",
                "Put back the factory pictures of the car " + _car.Series + " (" + _car.Changed + " changed)? A copy of the pictures in use is saved on the PC first.")))
            {
                return;
            }
            RunTask(L.T("Immagini di fabbrica", "Factory pictures"), () =>
            {
                CarTool tool = _tool ?? throw new StepException(L.T("Prima collega la testata.", "Connect the head unit first."));
                CarState before = tool.Scan(true);
                CarTool.SaveCopies(before);
                ToolReport r = tool.Restore();
                ReadCar();
                if (!r.Ok)
                {
                    throw new StepException(L.Accenti(r.Get("message")));
                }
                Log.Write("OK: " + L.Accenti(r.Get("message")));
                BeginInvoke(new Action(() => Info(L.Accenti(r.Get("message")))));
            });
        }

        private void DoReboot()
        {
            if (!Confirm(L.T("Riavvio la testata con il suo comando di riavvio (OnOffDSICommander appreset): lo schermo si spegne e la testata riparte da sola, "
                    + "rileggendo le immagini dell'auto. Si riavvia solo la testata.\n\n"
                    + "Fallo ad auto ferma. Durante un aggiornamento software o un cambio delle immagini il riavvio viene rifiutato.\n\nProcedo?",
                    "The head unit is restarted with its own restart command (OnOffDSICommander appreset): the screen turns off and the head unit starts again by itself, "
                    + "reading the pictures of the car again. Only the head unit restarts.\n\n"
                    + "Do it with the car stopped. During a software update or a change of the pictures the restart is refused.\n\nGo ahead?")))
            {
                return;
            }
            RunTask(L.T("Riavvio della testata", "Restarting the head unit"), () =>
            {
                CarTool tool = _tool ?? throw new StepException(L.T("Prima collega la testata.", "Connect the head unit first."));
                HeadUnit hu = _hu ?? throw new StepException(L.T("Prima collega la testata.", "Connect the head unit first."));
                ToolReport? r = tool.Reboot();
                if (r != null && !r.Ok)
                {
                    throw new StepException(L.Accenti(r.Get("message")));
                }
                Log.Write(L.T("Riavvio chiesto: aspetto che la testata riparta (al massimo 2 minuti).", "Restart asked: waiting for the head unit to start again (2 minutes at most)."));
                RestartOutcome o = tool.WaitRestart(r?.Get("marker") ?? "", 22, 120, 240);
                _tool = null;
                _car = null;
                _hu = null;
                hu.Dispose();
                BeginInvoke(new Action(ShowCar));
                string msg;
                switch (o)
                {
                    case RestartOutcome.SshKept:
                    case RestartOutcome.SshBack:
                        msg = L.T("Testata riavviata. Quando lo schermo è tornato, premi Collega per rileggerla.",
                            "Head unit restarted. When the screen is back, press Connect to read it again.");
                        break;
                    case RestartOutcome.SshClosed:
                        msg = L.T("Il collegamento è caduto e SSH non risponde più. Se SSH era aperto con uno strumento temporaneo (es. Bavarian SSH) è normale: "
                                + "si chiude al riavvio della testata. Riaprilo, poi premi Collega.",
                            "The connection fell and SSH does not answer any more. If SSH was opened with a temporary tool (e.g. Bavarian SSH) this is normal: "
                                + "it closes when the head unit restarts. Open it again, then press Connect.");
                        break;
                    default:
                        throw new StepException(L.T("Il comando di riavvio è stato accettato, ma dopo 2 minuti la testata risponde ancora e non vedo segni del riavvio. "
                                + "Guarda lo schermo: se non si è mai spento, il riavvio non è partito. Il resoconto è nel log.",
                            "The restart command was accepted, but after 2 minutes the head unit still answers and nothing shows that it restarted. "
                                + "Look at the screen: if it never turned off, the restart did not start. The report is in the log."));
                }
                Log.Write(msg);
                BeginInvoke(new Action(() => Info(msg)));
            });
        }

        // ------------------------------------------------------------------ showing

        private void ShowCar()
        {
            _now.Clear();
            if (_car == null)
            {
                RefreshState();
                return;
            }
            _nowTitle.Text = L.T("Adesso nella testata - auto ", "In the head unit now - car ") + _car.Series + "  (" + _car.Targets.Count + L.T(" immagini, ", " pictures, ") + _car.Changed + L.T(" cambiate)", " changed)");
            foreach (Target t in _car.Targets)
            {
                Color c = t.State == "originale" ? Theme.Good : t.State == "modificata" ? Theme.Warn : Theme.Dim;
                _now.Add(t.Current, t.Label, t.StateText + (t.Note.Length > 0 ? " - " + t.Note : ""), c);
            }
            RefreshState();
        }

        private void ShowPreparation()
        {
            _new.Clear();
            _new.EmptyText = NewEmpty;
            if (_prep == null)
            {
                return;
            }
            string bg = _prep.SourceTransparent ? L.T(", sfondo trasparente", ", transparent background") : L.T(", sfondo NON trasparente", ", background NOT transparent");
            if (_prep.SmallSource.Length == 0)
            {
                _pngInfo.Text = _prep.SourceSize + bg;
            }
            else
            {
                _pngInfo.Text = L.T("grande ", "big ") + _prep.SourceSize + (_prep.SourceTransparent ? "" : L.T(" NON trasparente", " NOT transparent"))
                    + L.T(", piccola ", ", small ") + _prep.SmallSize + (_prep.SmallTransparent ? "" : L.T(" NON trasparente", " NOT transparent"));
            }
            foreach (Prepared p in _prep.Items)
            {
                string how = (p.Mode == "esatta" ? L.T("tenuta com'è", "kept as it is") : L.T("adattata al posto dell'auto", "fitted to the car's place"))
                    + (p.FromSmall ? L.T(" (PNG piccola)", " (small PNG)") : "");
                _new.Add(p.Png, p.Target.Label, p.Ok ? how : L.Accenti(p.Result), p.Ok ? Theme.Good : Theme.Bad);
            }
        }

        private static string PrepFailure(Preparation p)
        {
            string first = p.Items.Select(i => i.Result).FirstOrDefault(r => r.Length > 0 && r != "ok") ?? "";
            return L.Accenti(first.Length > 0 ? first : p.Message);
        }

        private void OnLogLine(string block)
        {
            if (IsDisposed)
            {
                return;
            }
            if (InvokeRequired)
            {
                BeginInvoke(new Action<string>(OnLogLine), block);
                return;
            }
            if (_log == null || _log.IsDisposed)
            {
                return;
            }
            bool bad = block.Contains("ERRORE") || block.Contains("ERROR") || block.Contains("result=error");
            bool good = block.Contains("  OK") || block.Contains(" OK:") || block.Contains("result=ok");
            Color color = bad ? Theme.Bad : good ? Theme.Good : Theme.Text;
            _log.BeginUpdate();
            foreach (string line in block.Replace("\r\n", "\n").TrimEnd('\n').Split('\n'))
            {
                _log.AddLine(line, color);
            }
            _log.EndUpdate();
        }

        private void RefreshState()
        {
            if (InvokeRequired)
            {
                BeginInvoke(new Action(RefreshState));
                return;
            }
            List<System.Net.IPAddress> ll = DiagNet.LinkLocalAddresses();
            _stNet.Text = L.T("Rete: ", "Network: ") + (ll.Count > 0 ? string.Join(", ", ll) : L.T("nessun 169.254.x.x", "no 169.254.x.x"));
            _stNet.ForeColor = ll.Count > 0 ? Theme.Good : Theme.Warn;
            bool linked = _hu != null && _hu.Connected;
            _stSsh.Text = "SSH: " + (linked ? L.T("collegato a ", "connected to ") + _hu!.Host : L.T("non collegato", "not connected"));
            _stSsh.ForeColor = linked ? Theme.Good : Theme.Dim;
            _stCar.Text = L.T("Auto: ", "Car: ") + (_car == null ? L.T("non letta", "not read")
                : _car.Series + "  " + _car.Targets.Count + L.T(" immagini, ", " pictures, ") + (_car.Changed == 0 ? L.T("tutte di fabbrica", "all factory") : _car.Changed + L.T(" cambiate", " changed")));
            _stCar.ForeColor = _car == null ? Theme.Dim : _car.Changed == 0 ? Theme.Good : Theme.Warn;
        }

        /// <summary>Runs work off the UI thread; buttons are disabled until it ends; errors are written in clear.</summary>
        private void RunTask(string title, Action work, bool needsUnit = true, Action? then = null)
        {
            if (_busy)
            {
                return;
            }
            if (needsUnit && (_hu == null || !_hu.Connected))
            {
                Warn(L.T("Prima collega la testata (Collega).", "Connect the head unit first (Connect)."));
                return;
            }
            _busy = true;
            foreach (Button b in _actions)
            {
                b.Enabled = false;
            }
            _busyBar.Running = true;
            _stBusy.Text = L.T("In corso: ", "Running: ") + title;
            _stBusy.Visible = true;
            UseWaitCursor = true;
            Log.Section(title);
            Task.Run(() =>
            {
                string? error = null;
                try
                {
                    work();
                    Log.Write("ESITO: " + title + " - " + L.T("completato", "done"));
                }
                catch (StepException ex)
                {
                    error = ex.Message;
                    Log.Write("ERRORE: " + ex.Message);
                }
                catch (Exception ex)
                {
                    error = ex.Message;
                    Log.Write("ERRORE imprevisto: " + ex);
                }
                BeginInvoke(new Action(() =>
                {
                    _busy = false;
                    foreach (Button b in _actions)
                    {
                        b.Enabled = true;
                    }
                    _busyBar.Running = false;
                    _stBusy.Visible = false;
                    UseWaitCursor = false;
                    RefreshState();
                    if (error != null)
                    {
                        MessageBox.Show(this, error, title, MessageBoxButtons.OK, MessageBoxIcon.Error);
                    }
                    else
                    {
                        then?.Invoke();
                    }
                }));
            });
        }

        private void Warn(string text)
        {
            MessageBox.Show(this, text, "Car Image Plus", MessageBoxButtons.OK, MessageBoxIcon.Warning);
        }

        private void Info(string text)
        {
            MessageBox.Show(this, text, "Car Image Plus", MessageBoxButtons.OK, MessageBoxIcon.Information);
        }

        private bool Confirm(string text)
        {
            return MessageBox.Show(this, text, "Car Image Plus", MessageBoxButtons.YesNo, MessageBoxIcon.Question, MessageBoxDefaultButton.Button2) == DialogResult.Yes;
        }

        private static void OpenFolder(string path)
        {
            Process.Start(new ProcessStartInfo("explorer.exe", "\"" + path + "\"") { UseShellExecute = true });
        }
    }
}
