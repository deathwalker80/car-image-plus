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
    /// One picture of the car: the car cut out of its picture (pixels with alpha over 16) and standing on a floor line
    /// with its shadow, over a dark gradient like the iDrive pages, so every tile shows its car the same way whatever
    /// its place in the picture (the small tile of the F60 has its car high in the picture); name and state under it.
    /// </summary>
    public sealed class PicTile : Control
    {
        private Image? _image;
        private string _title = "";
        private string _sub = "";
        private Color _subColor = Theme.Dim;
        private bool _hover;

        /// <summary>The tile can be clicked (the pictures of the head unit to choose from): hand cursor, blue border under the mouse.</summary>
        public bool Selectable { get; set; }

        protected override void OnMouseEnter(EventArgs e)
        {
            base.OnMouseEnter(e);
            _hover = Selectable;
            Cursor = Selectable ? Cursors.Hand : Cursors.Default;
            Invalidate();
        }

        protected override void OnMouseLeave(EventArgs e)
        {
            base.OnMouseLeave(e);
            _hover = false;
            Invalidate();
        }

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
                    using var full = new Bitmap(src);
                    Rectangle car = CarBox(full);
                    _image = car.Width > 0 ? full.Clone(car, full.PixelFormat) : new Bitmap(full);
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

        /// <summary>Box of the pixels with alpha over 16 (the car); empty if none.</summary>
        private static Rectangle CarBox(Bitmap b)
        {
            int x0 = b.Width, y0 = b.Height, x1 = -1, y1 = -1;
            var data = b.LockBits(new Rectangle(0, 0, b.Width, b.Height), System.Drawing.Imaging.ImageLockMode.ReadOnly,
                System.Drawing.Imaging.PixelFormat.Format32bppArgb);
            try
            {
                var row = new byte[data.Stride];
                for (int y = 0; y < b.Height; y++)
                {
                    System.Runtime.InteropServices.Marshal.Copy(data.Scan0 + y * data.Stride, row, 0, data.Stride);
                    for (int x = 0; x < b.Width; x++)
                    {
                        if (row[x * 4 + 3] > 16)
                        {
                            if (x < x0) x0 = x;
                            if (x > x1) x1 = x;
                            if (y < y0) y0 = y;
                            if (y > y1) y1 = y;
                        }
                    }
                }
            }
            finally
            {
                b.UnlockBits(data);
            }
            return x1 < 0 ? Rectangle.Empty : Rectangle.FromLTRB(x0, y0, x1 + 1, y1 + 1);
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
            using (var pen = new Pen(_hover ? Theme.Accent : Theme.Border, _hover ? 2f : 1f))
            {
                g.FillPath(bg, p);
                g.DrawPath(pen, p);
            }
            if (_image != null)
            {
                // the car standing on a floor line at 86% of the height, with a soft shadow
                int floor = area.Y + area.Height * 86 / 100;
                float s = Math.Min((area.Width - 24) / (float)_image.Width, (floor - area.Y - 10) / (float)_image.Height);
                int w = Math.Max(1, (int)(_image.Width * s));
                int h = Math.Max(1, (int)(_image.Height * s));
                int x = area.X + (area.Width - w) / 2;
                using (var shadow = new GraphicsPath())
                {
                    var r = new Rectangle(x + w * 6 / 100, floor - 6, w * 88 / 100, 12);
                    shadow.AddEllipse(r);
                    using var pb = new PathGradientBrush(shadow) { CenterColor = Color.FromArgb(150, 0, 0, 0), SurroundColors = new[] { Color.FromArgb(0, 0, 0, 0) } };
                    g.FillPath(pb, shadow);
                }
                using (var line = new LinearGradientBrush(new Rectangle(area.X, floor, area.Width, 2), Color.FromArgb(0, 190, 220, 235),
                    Color.FromArgb(0, 190, 220, 235), LinearGradientMode.Horizontal))
                {
                    var blend = new ColorBlend
                    {
                        Positions = new[] { 0f, 0.5f, 1f },
                        Colors = new[] { Color.FromArgb(0, 190, 220, 235), Color.FromArgb(90, 190, 220, 235), Color.FromArgb(0, 190, 220, 235) },
                    };
                    line.InterpolationColors = blend;
                    g.FillRectangle(line, area.X, floor, area.Width, 2);
                }
                g.DrawImage(_image, new Rectangle(x, floor - h, w, h));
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

        /// <summary>A tile was clicked (its place in the grid). With a handler the tiles are Selectable.</summary>
        public event Action<int>? Picked;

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
            int index = _tiles.Count;
            t.Selectable = Picked != null;
            t.Click += (s, e) => Picked?.Invoke(index);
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
