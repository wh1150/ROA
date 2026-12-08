Add-Type -AssemblyName System.Drawing

# 기존 아이콘과 같은 128px 투명 배경·회색 도형 스타일로 제작한다.
# 본체 도형을 왼쪽 아래에 두고 오른쪽 위에 + 배지, 단계가 있는 스킬은 오른쪽에 단계 점을 찍는다.
Add-Type -ReferencedAssemblies System.Drawing -TypeDefinition @'
using System;
using System.Drawing;
using System.Drawing.Drawing2D;
using System.Drawing.Imaging;
using System.IO;

public static class StatUpSkillIcons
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

    static void Plus(Graphics graphics)
    {
        using (GraphicsPath plus = Polygon(91,13, 101,13, 101,27, 115,27, 115,37, 101,37, 101,51, 91,51, 91,37, 77,37, 77,27, 91,27))
            Shape(graphics, plus, 4);
    }

    static void LevelPips(Graphics graphics, int level)
    {
        for (int i = 0; i < level; ++i)
        {
            using (GraphicsPath pip = Polygon(106,62 + i*18, 113,69 + i*18, 106,76 + i*18, 99,69 + i*18))
                Shape(graphics, pip, 2.5f);
        }
    }

    static GraphicsPath Heart()
    {
        GraphicsPath path = new GraphicsPath();
        path.AddBezier(46, 112, 26, 96, 8, 78, 8, 56);
        path.AddBezier(8, 56, 8, 38, 20, 28, 32, 28);
        path.AddBezier(32, 28, 40, 28, 44, 32, 46, 38);
        path.AddBezier(46, 38, 48, 32, 52, 28, 60, 28);
        path.AddBezier(60, 28, 72, 28, 84, 38, 84, 56);
        path.AddBezier(84, 56, 84, 78, 66, 96, 46, 112);
        path.CloseFigure();
        return path;
    }

    static GraphicsPath Shield(float inset)
    {
        float left = 8 + inset, right = 78 - inset;
        float top = 30 + inset, bottom = 118 - inset;
        float mid = (left + right) * 0.5f;
        GraphicsPath path = new GraphicsPath();
        path.AddLine(left, top, right, top);
        path.AddBezier(right, top, right - 1, 70, mid + 22, 98 - inset, mid, bottom);
        path.AddBezier(mid, bottom, mid - 22, 98 - inset, left + 1, 70, left, top);
        path.CloseFigure();
        return path;
    }

    static void DrawHeart(Graphics graphics)
    {
        using (GraphicsPath heart = Heart()) Shape(graphics, heart, 6);
        // 가운데 심전도 선으로 체력임을 표시한다.
        using (Pen pen = new Pen(Outline, 5))
        {
            pen.LineJoin = LineJoin.Miter;
            graphics.DrawLines(pen, new PointF[] {
                new PointF(18,66), new PointF(34,66), new PointF(40,52), new PointF(50,82), new PointF(57,62), new PointF(74,62) });
        }
    }

    static void DrawShield(Graphics graphics)
    {
        using (GraphicsPath shield = Shield(0)) Shape(graphics, shield, 6);
        using (GraphicsPath inside = Shield(10))
        using (Pen pen = new Pen(Outline, 3)) graphics.DrawPath(pen, inside);
        using (Pen pen = new Pen(Outline, 5))
        {
            graphics.DrawLine(pen, 43, 48, 43, 100);
            graphics.DrawLine(pen, 22, 65, 64, 65);
        }
    }

    static void DrawSword(Graphics graphics)
    {
        GraphicsState state = graphics.Save();
        graphics.TranslateTransform(54, 66);
        graphics.RotateTransform(-45);
        graphics.ScaleTransform(1.15f, 1.15f);
        using (GraphicsPath blade = Polygon(0,-58, 8,-46, 8,18, -8,18, -8,-46))
            Shape(graphics, blade, 4);
        using (Pen pen = new Pen(Outline, 2.5f)) graphics.DrawLine(pen, 0, -46, 0, 14);
        using (GraphicsPath guard = Polygon(-22,18, 22,18, 22,27, -22,27))
            Shape(graphics, guard, 4);
        using (GraphicsPath grip = Polygon(-5,27, 5,27, 5,48, -5,48))
            Shape(graphics, grip, 4);
        using (GraphicsPath pommel = Polygon(0,47, 8,55, 0,63, -8,55))
            Shape(graphics, pommel, 4);
        graphics.Restore(state);
    }

    static void DrawBurst(Graphics graphics)
    {
        // 폭발 모양의 별과 가운데 작은 별로 버스트 공격을 표시한다.
        const int Spikes = 10;
        float[] outer = new float[Spikes * 4];
        float[] inner = new float[Spikes * 4];
        for (int i = 0; i < Spikes * 2; ++i)
        {
            double angle = -Math.PI / 2 + i * Math.PI / Spikes;
            float radius = (i % 2 == 0) ? (i % 4 == 0 ? 46 : 38) : 20;
            outer[2*i] = 48 + (float)(Math.Cos(angle) * radius);
            outer[2*i+1] = 72 + (float)(Math.Sin(angle) * radius);
            float innerRadius = (i % 2 == 0) ? 17 : 8;
            inner[2*i] = 48 + (float)(Math.Cos(angle) * innerRadius);
            inner[2*i+1] = 72 + (float)(Math.Sin(angle) * innerRadius);
        }
        using (GraphicsPath star = Polygon(outer)) Shape(graphics, star, 5);
        using (GraphicsPath core = Polygon(inner))
        using (SolidBrush brush = new SolidBrush(Outline)) graphics.FillPath(brush, core);
    }

    static void DrawPotion(Graphics graphics)
    {
        // 둥근 플라스크와 마개, 안쪽 액체 높이 선으로 포션을 표시한다.
        GraphicsPath flask = new GraphicsPath();
        flask.AddLine(38, 30, 38, 52);
        flask.AddBezier(38, 52, 18, 60, 10, 74, 10, 88);
        flask.AddBezier(10, 88, 10, 106, 26, 118, 46, 118);
        flask.AddBezier(46, 118, 66, 118, 82, 106, 82, 88);
        flask.AddBezier(82, 88, 82, 74, 74, 60, 54, 52);
        flask.AddLine(54, 52, 54, 30);
        flask.CloseFigure();
        using (flask) Shape(graphics, flask, 6);
        using (GraphicsPath cork = Polygon(32,18, 60,18, 60,30, 32,30))
            Shape(graphics, cork, 4);
        GraphicsPath liquid = new GraphicsPath();
        liquid.AddLine(18, 84, 74, 84);
        liquid.AddBezier(74, 84, 76, 100, 64, 110, 46, 110);
        liquid.AddBezier(46, 110, 28, 110, 16, 100, 18, 84);
        liquid.CloseFigure();
        using (liquid)
        using (SolidBrush brush = new SolidBrush(Outline)) graphics.FillPath(brush, liquid);
    }

    public static void Save(string folder, string fileName, string kind, int level)
    {
        using (Bitmap large = new Bitmap(512, 512, PixelFormat.Format32bppArgb))
        {
            using (Graphics graphics = Graphics.FromImage(large))
            {
                graphics.Clear(Color.Transparent);
                graphics.SmoothingMode = SmoothingMode.AntiAlias;
                graphics.PixelOffsetMode = PixelOffsetMode.HighQuality;
                graphics.ScaleTransform(4, 4);
                if (kind == "Heart") DrawHeart(graphics);
                else if (kind == "Shield") DrawShield(graphics);
                else if (kind == "Sword") DrawSword(graphics);
                else if (kind == "Burst") DrawBurst(graphics);
                else if (kind == "Potion") DrawPotion(graphics);
                else throw new ArgumentException(kind);
                Plus(graphics);
                LevelPips(graphics, level);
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
                small.Save(Path.Combine(folder, fileName), ImageFormat.Png);
            }
        }
    }
}
'@

[StatUpSkillIcons]::Save($PSScriptRoot, "T_Skill_MaxHPUp1.png", "Heart", 1)
[StatUpSkillIcons]::Save($PSScriptRoot, "T_Skill_MaxHPUp2.png", "Heart", 2)
[StatUpSkillIcons]::Save($PSScriptRoot, "T_Skill_ShieldCapacityUp2.png", "Shield", 1)
[StatUpSkillIcons]::Save($PSScriptRoot, "T_Skill_ShieldCapacityUp3.png", "Shield", 2)
[StatUpSkillIcons]::Save($PSScriptRoot, "T_Skill_AttackDamageUp1.png", "Sword", 0)
[StatUpSkillIcons]::Save($PSScriptRoot, "T_Skill_BurstDamageUp1.png", "Burst", 0)
[StatUpSkillIcons]::Save($PSScriptRoot, "T_Skill_PotionChargeUp1.png", "Potion", 1)
[StatUpSkillIcons]::Save($PSScriptRoot, "T_Skill_PotionChargeUp2.png", "Potion", 2)
