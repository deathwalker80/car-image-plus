using System.Collections.Generic;
using System.Drawing;
using System.Windows.Forms;
using CarImagePlus.Core;

namespace CarImagePlus.UI
{
    /// <summary>The factory pictures of the other cars that the head unit has: a click chooses one.</summary>
    public sealed class GalleryForm : Form
    {
        public GalleryItem? Chosen { get; private set; }

        public GalleryForm(string title, IReadOnlyList<GalleryItem> items)
        {
            Text = title;
            BackColor = Theme.Back;
            ForeColor = Theme.Text;
            Font = Theme.Body;
            StartPosition = FormStartPosition.CenterParent;
            ShowInTaskbar = false;
            MinimizeBox = false;
            MinimumSize = new Size(720, 480);
            Size = new Size(1080, 720);
            KeyPreview = true;
            Theme.DarkTitleBar(this);
            KeyDown += (s, e) =>
            {
                if (e.KeyCode == Keys.Escape)
                {
                    Close();
                }
            };

            var root = new TableLayoutPanel { Dock = DockStyle.Fill, ColumnCount = 1, RowCount = 3, BackColor = Theme.Back, Padding = new Padding(16, 14, 16, 12) };
            root.RowStyles.Add(new RowStyle(SizeType.AutoSize));
            root.RowStyles.Add(new RowStyle(SizeType.Percent, 100));
            root.RowStyles.Add(new RowStyle(SizeType.AutoSize));
            Label head = Theme.Label(L.T("Clicca l'auto da usare: viene solo scelta, non installata.", "Click the car to use: it is only chosen, not installed."), Theme.Bold, Theme.Dim);
            head.Margin = new Padding(0, 0, 0, 10);
            root.Controls.Add(head, 0, 0);

            var card = new Card { Dock = DockStyle.Fill, Margin = new Padding(0) };
            var grid = new TileGrid { Dock = DockStyle.Fill };
            grid.Picked += i =>
            {
                Chosen = items[i];
                DialogResult = DialogResult.OK;
                Close();
            };
            foreach (GalleryItem g in items)
            {
                grid.Add(g.Png, g.Name, L.T("di fabbrica", "factory"), Theme.Dim);
            }
            card.Controls.Add(grid);
            root.Controls.Add(card, 0, 1);

            var bar = new FlowLayoutPanel { AutoSize = true, Dock = DockStyle.Fill, FlowDirection = FlowDirection.RightToLeft, BackColor = Theme.Back, Margin = new Padding(0, 10, 0, 0) };
            Button cancel = Theme.Button(L.T("Annulla", "Cancel"));
            cancel.Click += (s, e) => Close();
            bar.Controls.Add(cancel);
            root.Controls.Add(bar, 0, 2);
            Controls.Add(root);
        }
    }
}
