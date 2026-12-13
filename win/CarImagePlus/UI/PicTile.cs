using System;
using System.Collections.Generic;
using System.Drawing;
using System.Drawing.Drawing2D;
using System.IO;
using System.Windows.Forms;
using CarImagePlus.Core;

namespace CarImagePlus.UI
{
    /// <summary>
    /// One picture of the car: drawn over a dark gradient like the background of the iDrive tiles, so the transparent
    /// parts show as they will on the head unit; its name and its state under it.
    /// </summary>
    public sealed class PicTile : Control
    {
        private Image? _image;
        private string _title = "";
        private string _sub = "";
        private Color _subColor = Theme.Dim;

        public PicTile()
        {
            SetStyle(ControlStyles.UserPaint | ControlStyles.AllPaintingInWmPaint | ControlStyles.OptimizedDoubleBuffer
                | ControlStyles.ResizeRedraw, true);
            BackColor = Theme.Panel;
            Font = Theme.Body;
        }

        public void Set(byte[]? png, string title, string sub, Color subColor)
        {
            _image?.Dispose();
            _image = null;
            if (png != null && png.Length > 0)
            {
                try
                {
                    using var ms = new MemoryStream(png);
                    using var src = Image.FromStream(ms);
                    _image = new Bitmap(src);
                }
                catch (Exception)
                {
                    _image = null;
                }
            }
            _title = title;
            _sub = sub;
            _subColor = subColor;
            Invalidate();
        }

        protected override void OnPaint(PaintEventArgs e)
        {
            Graphics g = e.Graphics;
            g.Clear(Theme.Panel);
            g.SmoothingMode = SmoothingMode.AntiAlias;
            g.InterpolationMode = InterpolationMode.HighQualityBicubic;
            int textH = 44;
            var area = new Rectangle(0, 0, Width - 1, Math.Max(10, Height - textH - 6));
            using (GraphicsPath p = Shapes.Round(area, 8))
            using (var bg = new LinearGradientBrush(area, Color.FromArgb(18, 40, 58), Color.FromArgb(42, 72, 92), LinearGradientMode.Vertical))
            using (var pen = new Pen(Theme.Border))
            {
                g.FillPath(bg, p);
                g.DrawPath(pen, p);
            }
            if (_image != null)
            {
                float s = Math.Min((area.Width - 12) / (float)_image.Width, (area.Height - 12) / (float)_image.Height);
                int w = Math.Max(1, (int)(_image.Width * s));
                int h = Math.Max(1, (int)(_image.Height * s));
                g.DrawImage(_image, new Rectangle(area.X + (area.Width - w) / 2, area.Y + (area.Height - h) / 2, w, h));
            }
            else
            {
                TextRenderer.DrawText(g, L.T("nessuna immagine", "no picture"), Theme.Small, area, Theme.Dim,
                    TextFormatFlags.HorizontalCenter | TextFormatFlags.VerticalCenter);
            }
            var t1 = new Rectangle(2, area.Bottom + 4, Width - 4, 20);
            var t2 = new Rectangle(2, area.Bottom + 24, Width - 4, 20);
            TextRenderer.DrawText(g, _title, Theme.Bold, t1, Theme.Text, TextFormatFlags.Left | TextFormatFlags.EndEllipsis);
            TextRenderer.DrawText(g, _sub, Theme.Small, t2, _subColor, TextFormatFlags.Left | TextFormatFlags.EndEllipsis);
        }

        protected override void Dispose(bool disposing)
        {
            if (disposing)
            {
                _image?.Dispose();
            }
            base.Dispose(disposing);
        }
    }

    /// <summary>
    /// Tiles laid out in a grid that always fits the space it has: no scroll bar, the tiles get smaller instead
    /// (2:1 pictures, two columns while there is room). With no tile it shows a line of text in the middle.
    /// </summary>
    public sealed class TileGrid : Control
    {
        private readonly List<PicTile> _tiles = new List<PicTile>();
        private string _empty = "";

        public TileGrid()
        {
            SetStyle(ControlStyles.UserPaint | ControlStyles.AllPaintingInWmPaint | ControlStyles.OptimizedDoubleBuffer
                | ControlStyles.ResizeRedraw, true);
            BackColor = Theme.Panel;
        }

        public string EmptyText
        {
            get { return _empty; }
            set { _empty = value; Invalidate(); }
        }

        public void Clear()
        {
            foreach (PicTile t in _tiles)
            {
                Controls.Remove(t);
                t.Dispose();
            }
            _tiles.Clear();
            Invalidate();
        }

        public void Add(byte[]? png, string title, string sub, Color subColor)
        {
            var t = new PicTile();
            t.Set(png, title, sub, subColor);
            _tiles.Add(t);
            Controls.Add(t);
            Arrange();
        }

        protected override void OnResize(EventArgs e)
        {
            base.OnResize(e);
            Arrange();
        }

        private void Arrange()
        {
            int n = _tiles.Count;
            if (n == 0)
            {
                return;
            }
            const int gap = 14;
            const int textH = 50;
            int best = 0, bestCols = 1;
            for (int cols = 1; cols <= n; cols++)
            {
                int rows = (n + cols - 1) / cols;
                int w = (ClientSize.Width - gap * (cols - 1)) / cols;
                int hRoom = (ClientSize.Height - gap * (rows - 1)) / rows - textH;
                int pw = Math.Min(w, hRoom * 2);
                if (pw > best)
                {
                    best = pw;
                    bestCols = cols;
                }
            }
            int tw = Math.Max(60, best);
            int th = tw / 2 + textH;
            for (int i = 0; i < n; i++)
            {
                int r = i / bestCols, c = i % bestCols;
                _tiles[i].Bounds = new Rectangle(c * (tw + gap), r * (th + gap), tw, th);
            }
        }

        protected override void OnPaint(PaintEventArgs e)
        {
            e.Graphics.Clear(Theme.Panel);
            if (_tiles.Count == 0 && _empty.Length > 0)
            {
                TextRenderer.DrawText(e.Graphics, _empty, Theme.Body, ClientRectangle, Theme.Dim,
                    TextFormatFlags.HorizontalCenter | TextFormatFlags.VerticalCenter | TextFormatFlags.WordBreak);
            }
        }
    }
}
