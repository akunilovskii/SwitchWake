using System;
using System.Drawing;
using System.Drawing.Drawing2D;
using System.Drawing.Imaging;
using System.IO;

public static class Artwork
{
    public static GraphicsPath Rounded(RectangleF r, float radius)
    {
        var path = new GraphicsPath();
        float d = radius * 2;
        path.AddArc(r.Left, r.Top, d, d, 180, 90);
        path.AddArc(r.Right-d, r.Top, d, d, 270, 90);
        path.AddArc(r.Right-d, r.Bottom-d, d, d, 0, 90);
        path.AddArc(r.Left, r.Bottom-d, d, d, 90, 90);
        path.CloseFigure();
        return path;
    }

    public static Bitmap Logo(int size)
    {
        var image = new Bitmap(size, size);
        using (var g = Graphics.FromImage(image))
        using (var tile = Rounded(new RectangleF(2, 2, 124, 124), 32))
        using (var fill = new LinearGradientBrush(new Point(16, 0), new Point(104, 128),
            Color.FromArgb(100, 255, 215), Color.FromArgb(17, 200, 146)))
        using (var pen = new Pen(Color.FromArgb(9, 32, 50), 11))
        {
            g.SmoothingMode = SmoothingMode.AntiAlias;
            g.ScaleTransform(size / 128f, size / 128f);
            g.FillPath(fill, tile);
            pen.StartCap = pen.EndCap = LineCap.Round;
            g.DrawArc(pen, 30, 36, 68, 68, -45, 270);
            g.DrawLine(pen, 64, 49, 64, 72);
            pen.Width = 7;
            g.DrawArc(pen, 42, 31, 44, 40, 236, 68);
            if (size > 20) g.DrawArc(pen, 28, 17, 72, 70, 236, 68);
        }
        return image;
    }

    public static void WriteIcon(string path)
    {
        int[] sizes = {16, 20, 24, 32, 40, 48, 64, 128, 256};
        using (var file = new BinaryWriter(File.Create(path)))
        using (var payload = new MemoryStream())
        {
            file.Write((short)0);
            file.Write((short)1);
            file.Write((short)sizes.Length);
            foreach (int size in sizes)
            using (var image = Logo(size))
            using (var png = new MemoryStream())
            {
                image.Save(png, ImageFormat.Png);
                file.Write((byte)(size % 256));
                file.Write((byte)(size % 256));
                file.Write((short)0);
                file.Write((short)1);
                file.Write((short)32);
                file.Write((int)png.Length);
                file.Write(6 + 16*sizes.Length + (int)payload.Length);
                png.WriteTo(payload);
            }
            file.Write(payload.ToArray());
        }
    }
}
