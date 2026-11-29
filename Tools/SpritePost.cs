// Sprite post-processing for baked isometric sprites (compiled on the fly by sprite_post.ps1).
// colour.png  : tone-mapped colour capture (FinalColorLDR)
// mask.png    : SceneColorHDR capture, alpha = inverse opacity
// -> out.png  : RGBA sprite, cropped, styled edges, colour grade, light posterize, plus an anchor file (pivot in pixels)
//
// Edge styles:
//   0 = none (floors: they tile seamlessly)
//   4 = style 1 for pieces that tile side by side (walls, fences): ink only on top and bottom edges
//   3 = house style for pieces that tile side by side (walls, fences, hedges): rim on top only, no side shading
//   1 = legacy: 1 px dark ink outline OUTSIDE the silhouette (adds thickness)
//   2 = house style: no added outline. The silhouette's own border pixels are recoloured instead -
//       top border gets a light rim, the other borders a darker shade of the pixel's own colour -
//       and strong brightness steps inside the sprite get a faint contour. Thin, coloured edges.
using System;
using System.Drawing;
using System.Drawing.Imaging;
using System.IO;
using System.Runtime.InteropServices;

public static class SpritePost
{
    static byte[] Read(string path, out int w, out int h)
    {
        using (var src = new Bitmap(path))
        using (var bmp = new Bitmap(src.Width, src.Height, PixelFormat.Format32bppArgb))
        {
            using (var g = Graphics.FromImage(bmp)) g.DrawImage(src, 0, 0, src.Width, src.Height);
            w = bmp.Width; h = bmp.Height;
            var d = bmp.LockBits(new Rectangle(0, 0, w, h), ImageLockMode.ReadOnly, PixelFormat.Format32bppArgb);
            var buf = new byte[w * h * 4];
            Marshal.Copy(d.Scan0, buf, 0, buf.Length);
            bmp.UnlockBits(d);
            return buf; // BGRA
        }
    }

    static float Lum(float r, float g, float b) { return 0.299f * r + 0.587f * g + 0.114f * b; }
    static float Clamp01(float v) { return v < 0 ? 0 : (v > 1 ? 1 : v); }

    // House colour grade: slightly richer colour, cool shadows, warm highlights.
    static void Grade(ref float r, ref float g, ref float b)
    {
        // Lift the darks so black objects still show their form (gamma 0.88 plus a small floor).
        r = 0.05f + 0.95f * (float)Math.Pow(r, 0.88); g = 0.05f + 0.95f * (float)Math.Pow(g, 0.88); b = 0.055f + 0.945f * (float)Math.Pow(b, 0.88);
        float L = Lum(r, g, b);
        const float sat = 1.12f;
        r = L + (r - L) * sat; g = L + (g - L) * sat; b = L + (b - L) * sat;
        float s = (1 - L) * (1 - L) * 0.07f;   // shadows lean blue-violet
        r -= 0.35f * s; g -= 0.15f * s; b += 0.55f * s;
        float hl = L * L * 0.05f;               // lights lean warm
        r += hl; g += 0.45f * hl; b -= 0.5f * hl;
        r = Clamp01(r); g = Clamp01(g); b = Clamp01(b);
    }

    // ---- smoothing / palette (house style "flat clusters") -----------------------------------
    // Set from sprite_post.ps1 before each Process call.
    public static bool InnerLines = false;  // faint contour on strong brightness steps inside the sprite (off: it read as noise)
    public static double Cover = 0.5;       // share of a pixel that must be covered to count as solid (thin foliage uses less)
    public static int SS = 1;               // supersampling factor of the raw capture
    public static int SmoothRadius = 2;      // Kuwahara window radius, 0 = off
    public static int Colors = 20;           // palette size per object, 0 = off (falls back to plain posterize)
    public static string PaletteKey = null;  // sprites with the same key share one palette (all directions / frames / variants)
    static System.Collections.Generic.Dictionary<string, float[]> Palettes = new System.Collections.Generic.Dictionary<string, float[]>();
    public static void ResetPalettes() { Palettes.Clear(); }

    // ---- global house palette: every sprite is snapped to the same colours (consistency across sources) ----
    public static float[] GlobalPalette = null;
    public static void LoadGlobalPalette(string path)
    {
        GlobalPalette = null;
        if (path == null || !File.Exists(path)) return;
        var lines = File.ReadAllLines(path);
        var list = new System.Collections.Generic.List<float>();
        foreach (var l in lines)
        {
            var t = l.Trim(); if (t.Length < 6 || t.StartsWith(";")) continue;
            int v = Convert.ToInt32(t.Substring(0, 6), 16);
            list.Add(((v >> 16) & 255) / 255f); list.Add(((v >> 8) & 255) / 255f); list.Add((v & 255) / 255f);
        }
        GlobalPalette = list.ToArray();
    }

    // k-means over the opaque pixels of finished sprites -> palette file (hex RRGGBB per line, sorted by brightness).
    public static string BuildGlobalPalette(string[] pngs, int k, string outPath)
    {
        var px = new System.Collections.Generic.List<float>();
        var rng = new Random(1);
        foreach (var p in pngs)
        {
            int w, h; var b = Read(p, out w, out h);
            string nm = Path.GetFileName(p);
            int want = (nm.StartsWith("floor_") || nm.Contains("grass") || nm.Contains("shrub") || nm.Contains("tree") || nm.Contains("hedge")) ? 8000 : 600;   // ground and plants cover most of the screen
            int step = Math.Max(1, (w * h) / want);
            for (int i = rng.Next(step); i < w * h; i += step)
                if (b[i * 4 + 3] > 200) { px.Add(b[i * 4 + 2] / 255f); px.Add(b[i * 4 + 1] / 255f); px.Add(b[i * 4] / 255f); }
        }
        int n = px.Count / 3;
        var pal = new float[k * 3];
        for (int c = 0; c < k; ++c) { int j = rng.Next(n); pal[c * 3] = px[j * 3]; pal[c * 3 + 1] = px[j * 3 + 1]; pal[c * 3 + 2] = px[j * 3 + 2]; }
        var acc = new double[k * 4];
        for (int it = 0; it < 20; ++it)
        {
            Array.Clear(acc, 0, acc.Length);
            for (int j = 0; j < n; ++j)
            {
                int c = Nearest(pal, k, px[j * 3], px[j * 3 + 1], px[j * 3 + 2]);
                acc[c * 4] += px[j * 3]; acc[c * 4 + 1] += px[j * 3 + 1]; acc[c * 4 + 2] += px[j * 3 + 2]; acc[c * 4 + 3] += 1;
            }
            for (int c = 0; c < k; ++c)
                if (acc[c * 4 + 3] > 0) { pal[c * 3] = (float)(acc[c * 4] / acc[c * 4 + 3]); pal[c * 3 + 1] = (float)(acc[c * 4 + 1] / acc[c * 4 + 3]); pal[c * 3 + 2] = (float)(acc[c * 4 + 2] / acc[c * 4 + 3]); }
                else { int j = rng.Next(n); pal[c * 3] = px[j * 3]; pal[c * 3 + 1] = px[j * 3 + 1]; pal[c * 3 + 2] = px[j * 3 + 2]; }
        }
        var idx = new int[k]; for (int c = 0; c < k; ++c) idx[c] = c;
        Array.Sort(idx, (a, b2) => Lum(pal[a * 3], pal[a * 3 + 1], pal[a * 3 + 2]).CompareTo(Lum(pal[b2 * 3], pal[b2 * 3 + 1], pal[b2 * 3 + 2])));
        var sb = new System.Text.StringBuilder("; house palette (k-means over all sprites)" + Environment.NewLine);
        foreach (int c in idx) sb.AppendFormat("{0:X2}{1:X2}{2:X2}" + Environment.NewLine, (int)(pal[c * 3] * 255), (int)(pal[c * 3 + 1] * 255), (int)(pal[c * 3 + 2] * 255));
        File.WriteAllText(outPath, sb.ToString());
        return n + " samples";
    }

    // Remove stray pixels and fill pinholes in the silhouette (3x3 majority, twice).
    static void CleanMask(byte[] a, int w, int h)
    {
        for (int pass = 0; pass < 1; ++pass)
        {
            var b = (byte[])a.Clone();
            for (int y = 1; y < h - 1; ++y) for (int x = 1; x < w - 1; ++x)
            {
                int n = 0;
                for (int dy = -1; dy <= 1; ++dy) for (int dx = -1; dx <= 1; ++dx) if ((dx | dy) != 0 && a[(y + dy) * w + x + dx] != 0) ++n;
                int i = y * w + x;
                if (a[i] != 0 && n <= 1) b[i] = 0; else if (a[i] == 0 && n >= 7) b[i] = 255;
            }
            Array.Copy(b, a, a.Length);
        }
    }

    // Kuwahara filter over solid pixels: each pixel takes the mean of the flattest of its four quadrants.
    // Flattens texture noise into clusters while keeping edges sharp.
    static void Kuwahara(float[] f, byte[] a, int w, int h, int r)
    {
        var o = (float[])f.Clone();
        for (int y = 0; y < h; ++y) for (int x = 0; x < w; ++x)
        {
            int i = y * w + x; if (a[i] == 0) continue;
            float best = float.MaxValue, br = 0, bg = 0, bb = 0;
            for (int q = 0; q < 4; ++q)
            {
                int xa = (q & 1) == 0 ? x - r : x, ya = (q & 2) == 0 ? y - r : y;
                float sr = 0, sg = 0, sb = 0, sl = 0, sl2 = 0; int n = 0;
                for (int yy = ya; yy <= ya + r; ++yy) for (int xx = xa; xx <= xa + r; ++xx)
                {
                    if (xx < 0 || yy < 0 || xx >= w || yy >= h) continue;
                    int j = yy * w + xx; if (a[j] == 0) continue;
                    float R = f[j * 3], G = f[j * 3 + 1], B = f[j * 3 + 2], L = Lum(R, G, B);
                    sr += R; sg += G; sb += B; sl += L; sl2 += L * L; ++n;
                }
                if (n == 0) continue;
                float m = sl / n, v = sl2 / n - m * m;
                if (v < best) { best = v; br = sr / n; bg = sg / n; bb = sb / n; }
            }
            o[i * 3] = br; o[i * 3 + 1] = bg; o[i * 3 + 2] = bb;
        }
        Array.Copy(o, f, f.Length);
    }

    // k-means palette (cached by PaletteKey) and snap every solid pixel to it.
    static void Palettize(float[] f, byte[] a, int w, int h, int k, string key)
    {
        float[] pal;
        if (key == null || !Palettes.TryGetValue(key, out pal))
        {
            var idx = new System.Collections.Generic.List<int>();
            for (int i = 0; i < w * h; ++i) if (a[i] != 0) idx.Add(i);
            if (idx.Count == 0) return;
            int step = Math.Max(1, idx.Count / 24000);
            var sm = new System.Collections.Generic.List<int>();
            for (int i = 0; i < idx.Count; i += step) sm.Add(idx[i]);
            k = Math.Min(k, sm.Count);
            pal = new float[k * 3];
            // init: spread over luminance order
            sm.Sort((p, q) => Lum(f[p * 3], f[p * 3 + 1], f[p * 3 + 2]).CompareTo(Lum(f[q * 3], f[q * 3 + 1], f[q * 3 + 2])));
            for (int c = 0; c < k; ++c) { int j = sm[(int)((c + 0.5) * sm.Count / k)]; pal[c * 3] = f[j * 3]; pal[c * 3 + 1] = f[j * 3 + 1]; pal[c * 3 + 2] = f[j * 3 + 2]; }
            var acc = new double[k * 4];
            for (int it = 0; it < 10; ++it)
            {
                Array.Clear(acc, 0, acc.Length);
                foreach (int j in sm)
                {
                    int c = Nearest(pal, k, f[j * 3], f[j * 3 + 1], f[j * 3 + 2]);
                    acc[c * 4] += f[j * 3]; acc[c * 4 + 1] += f[j * 3 + 1]; acc[c * 4 + 2] += f[j * 3 + 2]; acc[c * 4 + 3] += 1;
                }
                for (int c = 0; c < k; ++c) if (acc[c * 4 + 3] > 0) { pal[c * 3] = (float)(acc[c * 4] / acc[c * 4 + 3]); pal[c * 3 + 1] = (float)(acc[c * 4 + 1] / acc[c * 4 + 3]); pal[c * 3 + 2] = (float)(acc[c * 4 + 2] / acc[c * 4 + 3]); }
            }
            if (key != null) Palettes[key] = pal;
        }
        int kk = pal.Length / 3;
        for (int i = 0; i < w * h; ++i)
        {
            if (a[i] == 0) continue;
            int c = Nearest(pal, kk, f[i * 3], f[i * 3 + 1], f[i * 3 + 2]);
            f[i * 3] = pal[c * 3]; f[i * 3 + 1] = pal[c * 3 + 1]; f[i * 3 + 2] = pal[c * 3 + 2];
        }
    }

    static int Nearest(float[] pal, int k, float r, float g, float b)
    {
        int best = 0; float bd = float.MaxValue;
        for (int c = 0; c < k; ++c)
        {   // weighted RGB distance (green counts most, like the eye)
            float dr = pal[c * 3] - r, dg = pal[c * 3 + 1] - g, db = pal[c * 3 + 2] - b;
            float d = 2 * dr * dr + 4 * dg * dg + 3 * db * db;
            if (d < bd) { bd = d; best = c; }
        }
        return best;
    }

    // pivotX/pivotY: where the object's ground anchor lands in the uncropped capture.
    public static string Process(string colourPath, string maskPath, string outPath, int pivotX, int pivotY, int levels, int style)
    {
        int w, h, mw, mh;
        var col = Read(colourPath, out w, out h);
        var msk = Read(maskPath, out mw, out mh);
        var a = new byte[w * h];
        if (SS > 1)
        {
            // Supersampled capture: average each SSxSS block. Colour is averaged in linear light, weighted by coverage;
            // a pixel is solid when more than half of the block is covered, which gives regular, straight edge steps.
            int nw = w / SS, nh = h / SS;
            var c2 = new byte[nw * nh * 4]; var a2 = new byte[nw * nh];
            for (int y = 0; y < nh; ++y) for (int x = 0; x < nw; ++x)
            {
                double cov = 0, r = 0, g = 0, b = 0;
                for (int dy = 0; dy < SS; ++dy) for (int dx = 0; dx < SS; ++dx)
                {
                    int i = ((y * SS + dy) * w + x * SS + dx) * 4;
                    double al = (255 - msk[i + 3]) / 255.0;
                    cov += al;
                    b += al * Math.Pow(col[i] / 255.0, 2.2); g += al * Math.Pow(col[i + 1] / 255.0, 2.2); r += al * Math.Pow(col[i + 2] / 255.0, 2.2);
                }
                int oi = (y * nw + x) * 4;
                if (cov > 1e-6) { c2[oi] = (byte)Math.Round(255 * Math.Pow(b / cov, 1 / 2.2)); c2[oi + 1] = (byte)Math.Round(255 * Math.Pow(g / cov, 1 / 2.2)); c2[oi + 2] = (byte)Math.Round(255 * Math.Pow(r / cov, 1 / 2.2)); }
                a2[y * nw + x] = (byte)(cov / (SS * SS) > Cover ? 255 : 0);
            }
            col = c2; a = a2; w = nw; h = nh;
        }
        else
        {
            for (int i = 0; i < w * h; ++i)
            {
                int alpha = 255 - msk[i * 4 + 3];
                a[i] = (byte)(alpha > 140 ? 255 : 0); // hard pixel-art edges
            }
        }
        if (style >= 2) CleanMask(a, w, h);
        int x0 = w, y0 = h, x1 = -1, y1 = -1;
        for (int y = 0; y < h; ++y) for (int x = 0; x < w; ++x)
            if (a[y * w + x] != 0) { if (x < x0) x0 = x; if (y < y0) y0 = y; if (x > x1) x1 = x; if (y > y1) y1 = y; }
        if (x1 < 0) return "EMPTY";
        int grow = (style == 1 || style == 4) ? 1 : 0;
        x0 = Math.Max(0, x0 - grow); y0 = Math.Max(0, y0 - grow); x1 = Math.Min(w - 1, x1 + grow); y1 = Math.Min(h - 1, y1 + grow);
        int ow = x1 - x0 + 1, oh = y1 - y0 + 1;

        // Float colour (RGB 0..1), graded for the house style.
        var f = new float[w * h * 3];
        for (int i = 0; i < w * h; ++i)
        {
            float r = col[i * 4 + 2] / 255f, g = col[i * 4 + 1] / 255f, b = col[i * 4] / 255f;
            if (style != 1 && style != 4) Grade(ref r, ref g, ref b);
            f[i * 3] = r; f[i * 3 + 1] = g; f[i * 3 + 2] = b;
        }
        bool flat = (style != 1 && style != 4 && Colors > 0) || GlobalPalette != null;
        if (SmoothRadius > 0) Kuwahara(f, a, w, h, SmoothRadius);
        if (GlobalPalette != null)
        {
            int kk = GlobalPalette.Length / 3;
            for (int i = 0; i < w * h; ++i)
            {
                if (a[i] == 0) continue;
                int c = Nearest(GlobalPalette, kk, f[i * 3], f[i * 3 + 1], f[i * 3 + 2]);
                f[i * 3] = GlobalPalette[c * 3]; f[i * 3 + 1] = GlobalPalette[c * 3 + 1]; f[i * 3 + 2] = GlobalPalette[c * 3 + 2];
            }
        }
        else if (flat) Palettize(f, a, w, h, Colors, PaletteKey);
        Func<int, int, bool> solid = (x, y) => x >= 0 && y >= 0 && x < w && y < h && a[y * w + x] != 0;

        var o = new byte[ow * oh * 4];
        float step = flat ? 1f / 255f : 1f / Math.Max(2, levels);
        for (int y = 0; y < oh; ++y)
        {
            for (int x = 0; x < ow; ++x)
            {
                int sx = x + x0, sy = y + y0, si = sy * w + sx, di = (y * ow + x) * 4;
                if (a[si] != 0)
                {
                    float r = f[si * 3], g = f[si * 3 + 1], b = f[si * 3 + 2];
                    if (style >= 2)
                    {
                        bool top = !solid(sx, sy - 1);
                        bool side = style == 2 && (!solid(sx - 1, sy) || !solid(sx + 1, sy) || !solid(sx, sy + 1));
                        if (style == 3 && (!solid(sx - 1, sy) || !solid(sx + 1, sy))) top = false; // tiling pieces: no rim at the joins
                        if (top && !side)
                        {   // light rim on top edges
                            r += (1 - r) * 0.22f; g += (1 - g) * 0.2f; b += (1 - b) * 0.16f;
                        }
                        else if (top || side)
                        {   // darker shade of its own colour (hue kept, slightly cooler)
                            r *= 0.56f; g *= 0.58f; b *= 0.64f;
                        }
                        else if (InnerLines && (style == 2 || (solid(sx - 1, sy) && solid(sx + 1, sy) && solid(sx, sy - 1) && solid(sx, sy + 1))))
                        {   // faint contour where the pixel sits on the dark side of a strong step
                            float L = Lum(r, g, b), maxStep = 0;
                            for (int k = 0; k < 4; ++k)
                            {
                                int nx = sx + (k == 0 ? -1 : k == 1 ? 1 : 0), ny = sy + (k == 2 ? -1 : k == 3 ? 1 : 0);
                                int ni = ny * w + nx;
                                float d = Lum(f[ni * 3], f[ni * 3 + 1], f[ni * 3 + 2]) - L;
                                if (d > maxStep) maxStep = d;
                            }
                            if (maxStep > 0.2f) { float k2 = 0.84f; r *= k2; g *= k2; b *= k2 * 1.04f; }
                        }
                    }
                    o[di + 2] = (byte)Math.Round(Clamp01((float)Math.Round(r / step) * step) * 255);
                    o[di + 1] = (byte)Math.Round(Clamp01((float)Math.Round(g / step) * step) * 255);
                    o[di + 0] = (byte)Math.Round(Clamp01((float)Math.Round(b / step) * step) * 255);
                    o[di + 3] = 255;
                }
                else if (style == 1 || style == 4)
                {
                    int n = 0; float r = 0, g = 0, b = 0;
                    for (int k = 0; k < 4; ++k)
                    {
                        if (style == 4 && k < 2) continue;   // tiling pieces: ink only above/below, never at the side joins
                        int nx = sx + (k == 0 ? -1 : k == 1 ? 1 : 0), ny = sy + (k == 2 ? -1 : k == 3 ? 1 : 0);
                        if (!solid(nx, ny)) continue;
                        int ni = ny * w + nx; ++n; r += f[ni * 3]; g += f[ni * 3 + 1]; b += f[ni * 3 + 2];
                    }
                    if (n > 0)
                    {
                        o[di + 2] = (byte)(r / n * 0.2f * 255); o[di + 1] = (byte)(g / n * 0.2f * 255); o[di] = (byte)(b / n * 0.22f * 255); o[di + 3] = 255;
                    }
                }
            }
        }
        using (var bmp = new Bitmap(ow, oh, PixelFormat.Format32bppArgb))
        {
            var d = bmp.LockBits(new Rectangle(0, 0, ow, oh), ImageLockMode.WriteOnly, PixelFormat.Format32bppArgb);
            Marshal.Copy(o, 0, d.Scan0, o.Length);
            bmp.UnlockBits(d);
            bmp.Save(outPath, ImageFormat.Png);
        }
        string anchor = string.Format("{0} {1} {2} {3}", pivotX - x0, pivotY - y0, ow, oh);
        File.WriteAllText(Path.ChangeExtension(outPath, ".txt"), anchor);
        return anchor;
    }
}
