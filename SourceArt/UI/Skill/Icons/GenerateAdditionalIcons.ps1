Add-Type -AssemblyName System.Drawing

# 기존 아이콘과 같은 128px 투명 배경·회색 도형 스타일로 제작한다.
Add-Type -ReferencedAssemblies System.Drawing -TypeDefinition @'
using System;
using System.Drawing;
using System.Drawing.Drawing2D;
using System.Drawing.Imaging;
using System.IO;

public static class AdditionalSkillIcons
{
    static readonly Color Fill = Color.FromArgb(230, 230, 230);
    static readonly Color Outline = Color.FromArgb(150, 150, 150);

    static GraphicsPath Polygon(params float[] xy)
    {
        PointF[] points = new PointF[xy.Length / 2];
        for (int i = 0; i < points.Length; ++i) points[i] = new PointF(xy[2*i], xy[2*i+1]);
        GraphicsPath path = new GraphicsPath();
        path.AddPolygon(points);
        return path;
    }

    static void Shape(Graphics graphics, GraphicsPath path, float stroke)
    {
        using (SolidBrush brush = new SolidBrush(Fill)) graphics.FillPath(brush, path);
        using (Pen pen = new Pen(Outline, stroke))
        {
            pen.LineJoin = LineJoin.Miter;
            graphics.DrawPath(pen, path);
        }
    }

    static GraphicsPath Shield(float inset)
    {
        float left = 23 + inset, right = 105 - inset;
        float top = 13 + inset, bottom = 118 - inset;
        GraphicsPath path = new GraphicsPath();
        path.AddLine(left, top, right, top);
        path.AddBezier(right, top, right - 1, 65, 88, 96 - inset, 64, bottom);
        path.AddBezier(64, bottom, 40, 96 - inset, left + 1, 65, left, top);
        path.CloseFigure();
        return path;
    }

    public static void Save(string folder, bool power)
    {
        using (Bitmap large = new Bitmap(512, 512, PixelFormat.Format32bppArgb))
        {
            using (Graphics graphics = Graphics.FromImage(large))
            {
                graphics.Clear(Color.Transparent);
                graphics.SmoothingMode = SmoothingMode.AntiAlias;
                graphics.PixelOffsetMode = PixelOffsetMode.HighQuality;
                graphics.ScaleTransform(4, 4);
                if (power)
                {
                    using (GraphicsPath body = Polygon(28,28, 44,28, 44,17, 66,17, 66,28, 82,28, 82,109, 28,109))
                        Shape(graphics, body, 6);
                    using (GraphicsPath bolt = Polygon(56,40, 40,70, 52,70, 46,95, 69,60, 56,60, 64,40))
                    using (SolidBrush brush = new SolidBrush(Outline)) graphics.FillPath(brush, bolt);
                    using (GraphicsPath plus = Polygon(91,29, 101,29, 101,43, 115,43, 115,53, 101,53, 101,67, 91,67, 91,53, 77,53, 77,43, 91,43))
                        Shape(graphics, plus, 4);
                }
                else
                {
                    using (GraphicsPath shield = Shield(0)) Shape(graphics, shield, 6);
                    using (GraphicsPath inside = Shield(11))
                    {
                        graphics.CompositingMode = CompositingMode.SourceCopy;
                        using (SolidBrush clear = new SolidBrush(Color.Transparent)) graphics.FillPath(clear, inside);
                        graphics.CompositingMode = CompositingMode.SourceOver;
                        GraphicsState state = graphics.Save();
                        graphics.SetClip(inside);
                        using (SolidBrush brush = new SolidBrush(Fill)) graphics.FillRectangle(brush, 28, 65, 72, 60);
                        graphics.Restore(state);
                        using (Pen pen = new Pen(Outline, 3)) graphics.DrawPath(pen, inside);
                    }
                    using (GraphicsPath arrow = Polygon(64,31, 81,49, 71,49, 71,75, 57,75, 57,49, 47,49))
                        Shape(graphics, arrow, 3);
                    using (Pen pen = new Pen(Outline, 3)) graphics.DrawLine(pen, 45, 86, 83, 86);
                }
            }
            using (Bitmap small = new Bitmap(128, 128, PixelFormat.Format32bppArgb))
            {
                using (Graphics graphics = Graphics.FromImage(small))
                {
                    graphics.Clear(Color.Transparent);
                    graphics.InterpolationMode = InterpolationMode.HighQualityBicubic;
                    graphics.PixelOffsetMode = PixelOffsetMode.HighQuality;
                    graphics.DrawImage(large, 0, 0, 128, 128);
                }
                small.Save(Path.Combine(folder, power ? "T_Skill_PowerCapacityUp1.png" : "T_Skill_ShieldFirstRecoveryUp1.png"), ImageFormat.Png);
            }
        }
    }
}
'@

[AdditionalSkillIcons]::Save($PSScriptRoot, $true)
[AdditionalSkillIcons]::Save($PSScriptRoot, $false)
