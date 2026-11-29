// Shrinks a texture to a pixel-art texture: area-average down to W x H (linear light), then snaps each channel to
// Levels steps. Output is a plain PNG meant to be repainted by hand later.
using System;
using System.Drawing;
using System.Drawing.Imaging;

public static class PixelTex
{
    static float ToLin(int c) { float v = c / 255f; return v <= 0.04045f ? v / 12.92f : (float)Math.Pow((v + 0.055f) / 1.055f, 2.4f); }
    static int ToSrgb(float v) { v = Math.Max(0f, Math.Min(1f, v)); float s = v <= 0.0031308f ? v * 12.92f : 1.055f * (float)Math.Pow(v, 1f / 2.4f) - 0.055f; return (int)Math.Round(s * 255f); }

    public static void Make(string src, string dst, int w, int h, int levels)
    {
        using (var img = new Bitmap(src))
        {
            int sw = img.Width, sh = img.Height;
            var data = img.LockBits(new Rectangle(0, 0, sw, sh), ImageLockMode.ReadOnly, PixelFormat.Format32bppArgb);
            var px = new int[sw * sh];
            System.Runtime.InteropServices.Marshal.Copy(data.Scan0, px, 0, px.Length);
            img.UnlockBits(data);
            var outBmp = new Bitmap(w, h, PixelFormat.Format32bppArgb);
            for (int y = 0; y < h; y++)
                for (int x = 0; x < w; x++)
                {
                    int x0 = x * sw / w, x1 = Math.Max(x0 + 1, (x + 1) * sw / w), y0 = y * sh / h, y1 = Math.Max(y0 + 1, (y + 1) * sh / h);
                    double r = 0, g = 0, b = 0, a = 0; int n = 0;
                    for (int yy = y0; yy < y1; yy++)
                        for (int xx = x0; xx < x1; xx++)
                        {
                            int c = px[yy * sw + xx];
                            float al = ((c >> 24) & 255) / 255f;
                            r += ToLin((c >> 16) & 255) * al; g += ToLin((c >> 8) & 255) * al; b += ToLin(c & 255) * al; a += al; n++;
                        }
                    float A = (float)(a / n);
                    float k = a > 1e-4 ? (float)(1.0 / a) : 0f;
                    int R = ToSrgb((float)(r * k)), G = ToSrgb((float)(g * k)), B = ToSrgb((float)(b * k));
                    if (levels > 1)
                    {
                        float st = 255f / (levels - 1);
                        R = (int)(Math.Round(R / st) * st); G = (int)(Math.Round(G / st) * st); B = (int)(Math.Round(B / st) * st);
                    }
                    int AA = A >= 0.5f ? 255 : 0;   // hard alpha: leaves and grass cut out cleanly
                    outBmp.SetPixel(x, y, Color.FromArgb(AA, Math.Min(255, R), Math.Min(255, G), Math.Min(255, B)));
                }
            outBmp.Save(dst, ImageFormat.Png);
        }
    }
}
