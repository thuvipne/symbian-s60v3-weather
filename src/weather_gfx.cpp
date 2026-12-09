#include "weather_gfx.h"
#include <math.h>
#include <stdlib.h>

#ifdef __SYMBIAN32__
static inline float sqrtf(float x)  { return (float)sqrt((double)x); }
static inline float floorf(float x) { return (float)floor((double)x); }
static inline float ceilf(float x)  { return (float)ceil((double)x); }
static inline float fabsf(float x)  { return (float)fabs((double)x); }
static inline float sinf(float x)   { return (float)sin((double)x); }
static inline float cosf(float x)   { return (float)cos((double)x); }
#endif

static inline int Clamp255(int v) {
    return v < 0 ? 0 : (v > 255 ? 255 : v);
}

void BlendPixel(PixelCanvas& c, int x, int y, uint32_t rgb, int alpha) {
    if (x < 0 || y < 0 || x >= c.width || y >= c.height || alpha <= 0) return;
    uint32_t* p = c.pixels + y * c.stride + x;
    if (alpha >= 255) {
        *p = rgb;
        return;
    }
    uint32_t dst = *p;
    int dr = (int)((dst >> 16) & 0xFF);
    int dg = (int)((dst >> 8) & 0xFF);
    int db = (int)(dst & 0xFF);
    int sr = (int)((rgb >> 16) & 0xFF);
    int sg = (int)((rgb >> 8) & 0xFF);
    int sb = (int)(rgb & 0xFF);
    int inv = 255 - alpha;
    int r = (sr * alpha + dr * inv) >> 8;
    int g = (sg * alpha + dg * inv) >> 8;
    int b = (sb * alpha + db * inv) >> 8;
    *p = ((uint32_t)r << 16) | ((uint32_t)g << 8) | (uint32_t)b;
}

static uint32_t LerpRgb(uint32_t c0, uint32_t c1, int t256) {
    if (t256 <= 0) return c0;
    if (t256 >= 256) return c1;
    int r0 = (int)((c0 >> 16) & 0xFF), g0 = (int)((c0 >> 8) & 0xFF), b0 = (int)(c0 & 0xFF);
    int r1 = (int)((c1 >> 16) & 0xFF), g1 = (int)((c1 >> 8) & 0xFF), b1 = (int)(c1 & 0xFF);
    int r = r0 + (((r1 - r0) * t256) >> 8);
    int g = g0 + (((g1 - g0) * t256) >> 8);
    int b = b0 + (((b1 - b0) * t256) >> 8);
    return ((uint32_t)r << 16) | ((uint32_t)g << 8) | (uint32_t)b;
}

void DrawHorizontalLine(PixelCanvas& c, int x1, int x2, int y, uint32_t rgb, int alpha) {
    if (y < 0 || y >= c.height) return;
    if (x1 > x2) { int t = x1; x1 = x2; x2 = t; }
    if (x1 < 0) x1 = 0;
    if (x2 >= c.width) x2 = c.width - 1;
    for (int x = x1; x <= x2; ++x) BlendPixel(c, x, y, rgb, alpha);
}

void FillRoundedGlassRect(PixelCanvas& c, int x, int y, int w, int h, int rad, uint32_t rgb, int alpha) {
    if (w <= 0 || h <= 0) return;
    if (rad < 0) rad = 0;
    if (rad * 2 > w) rad = w / 2;
    if (rad * 2 > h) rad = h / 2;

    for (int py = y; py < y + h; ++py) {
        if (py < 0 || py >= c.height) continue;
        int dy = 0;
        if (py < y + rad) dy = (y + rad) - py;
        else if (py >= y + h - rad) dy = py - (y + h - rad - 1);
        int inset = 0;
        if (dy > 0) {
            float dx = sqrtf((float)(rad * rad - dy * dy));
            inset = rad - (int)(dx + 0.5f);
            if (inset < 0) inset = 0;
        }
        int x0 = x + inset;
        int x1 = x + w - 1 - inset;
        if (x0 < 0) x0 = 0;
        if (x1 >= c.width) x1 = c.width - 1;
        for (int px = x0; px <= x1; ++px) {
            BlendPixel(c, px, py, rgb, alpha);
        }
    }
}

void FillCircleAA(PixelCanvas& c, float cx, float cy, float r, uint32_t rgb, int alpha) {
    int x0 = (int)floorf(cx - r - 1.0f);
    int x1 = (int)ceilf(cx + r + 1.0f);
    int y0 = (int)floorf(cy - r - 1.0f);
    int y1 = (int)ceilf(cy + r + 1.0f);
    if (x0 < 0) x0 = 0;
    if (y0 < 0) y0 = 0;
    if (x1 >= c.width) x1 = c.width - 1;
    if (y1 >= c.height) y1 = c.height - 1;

    float rOut = r + 0.5f;
    float rIn = r > 0.5f ? (r - 0.5f) : 0.0f;
    float rOut2 = rOut * rOut;
    float rIn2 = rIn * rIn;

    for (int y = y0; y <= y1; ++y) {
        float dy = (float)y - cy;
        float dy2 = dy * dy;
        for (int x = x0; x <= x1; ++x) {
            float dx = (float)x - cx;
            float d2 = dx * dx + dy2;
            if (d2 >= rOut2) continue;
            if (d2 <= rIn2) {
                BlendPixel(c, x, y, rgb, alpha);
                continue;
            }
            float cov = rOut - sqrtf(d2);
            if (cov <= 0.0f) continue;
            if (cov > 1.0f) cov = 1.0f;
            BlendPixel(c, x, y, rgb, (int)(cov * (float)alpha));
        }
    }
}

void DrawCircleRingAA(PixelCanvas& c, float cx, float cy, float r, float thickness, uint32_t rgb, int alpha) {
    float halfT = thickness * 0.5f;
    float outerR = r + halfT + 0.8f;
    float innerR = r - halfT - 0.8f;
    if (innerR < 0.0f) innerR = 0.0f;
    float outerR2 = outerR * outerR;
    float innerR2 = innerR * innerR;

    int x0 = (int)floorf(cx - outerR - 1.0f);
    int x1 = (int)ceilf(cx + outerR + 1.0f);
    int y0 = (int)floorf(cy - outerR - 1.0f);
    int y1 = (int)ceilf(cy + outerR + 1.0f);
    if (x0 < 0) x0 = 0;
    if (y0 < 0) y0 = 0;
    if (x1 >= c.width) x1 = c.width - 1;
    if (y1 >= c.height) y1 = c.height - 1;

    for (int y = y0; y <= y1; ++y) {
        float dy = (float)y - cy;
        float dy2 = dy * dy;
        for (int x = x0; x <= x1; ++x) {
            float dx = (float)x - cx;
            float d2 = dx * dx + dy2;
            if (d2 > outerR2 || d2 < innerR2) continue;
            float dist = sqrtf(d2);
            float diff = fabsf(dist - r);
            float cov = halfT + 0.65f - diff;
            if (cov <= 0.0f) continue;
            if (cov > 1.0f) cov = 1.0f;
            BlendPixel(c, x, y, rgb, (int)(cov * (float)alpha));
        }
    }
}

void DrawLineAA(PixelCanvas& c, int x0, int y0, int x1, int y1, uint32_t rgb, int alpha) {
    int dx = abs(x1 - x0), sx = x0 < x1 ? 1 : -1;
    int dy = -abs(y1 - y0), sy = y0 < y1 ? 1 : -1;
    int err = dx + dy;
    for (;;) {
        BlendPixel(c, x0, y0, rgb, alpha);
        if (x0 == x1 && y0 == y1) break;
        int e2 = 2 * err;
        if (e2 >= dy) { err += dy; x0 += sx; }
        if (e2 <= dx) { err += dx; y0 += sy; }
    }
}

// ---- Weather category helpers ----
static bool IsRainWmo(int w) {
    return (w >= 51 && w <= 67) || (w >= 80 && w <= 82);
}
static bool IsStormWmo(int w) {
    return (w >= 95 && w <= 99);
}
static bool IsSnowWmo(int w) {
    return (w >= 71 && w <= 77) || w == 85 || w == 86;
}
static bool IsFogWmo(int w) {
    return w == 45 || w == 48;
}

static void DrawSoftCloudPuff(PixelCanvas& c, float cx, float cy, float rx, float ry, uint32_t rgb, int maxAlpha) {
    int x0 = (int)floorf(cx - rx);
    int x1 = (int)ceilf(cx + rx);
    int y0 = (int)floorf(cy - ry);
    int y1 = (int)ceilf(cy + ry);
    if (x0 < 0) x0 = 0; if (y0 < 0) y0 = 0;
    if (x1 >= c.width) x1 = c.width - 1;
    if (y1 >= c.height) y1 = c.height - 1;
    float invRx = 1.0f / (rx > 1.0f ? rx : 1.0f);
    float invRy = 1.0f / (ry > 1.0f ? ry : 1.0f);
    for (int y = y0; y <= y1; ++y) {
        float ny = ((float)y - cy) * invRy;
        float ny2 = ny * ny;
        for (int x = x0; x <= x1; ++x) {
            float nx = ((float)x - cx) * invRx;
            float d2 = nx * nx + ny2;
            if (d2 >= 1.0f) continue;
            float k = 1.0f - d2;
            int a = (int)(k * k * (float)maxAlpha);
            BlendPixel(c, x, y, rgb, a);
        }
    }
}

static void DrawShadedCloud(PixelCanvas& c, float cx, float cy, float scale, bool dark, int alpha) {
    uint32_t topCol = dark ? MakeRgb(155, 168, 185) : MakeRgb(252, 254, 255);
    uint32_t midCol = dark ? MakeRgb(105, 120, 140) : MakeRgb(220, 232, 245);
    uint32_t botCol = dark ? MakeRgb(70, 84, 102)   : MakeRgb(176, 194, 214);

    // Base shadow puff
    FillCircleAA(c, cx - 7.0f * scale, cy + 3.0f * scale, 6.2f * scale, botCol, alpha);
    FillCircleAA(c, cx + 7.5f * scale, cy + 3.2f * scale, 5.8f * scale, botCol, alpha);
    FillCircleAA(c, cx, cy + 3.8f * scale, 6.8f * scale, botCol, alpha);

    // Mid body
    FillCircleAA(c, cx - 6.5f * scale, cy + 1.2f * scale, 6.0f * scale, midCol, alpha);
    FillCircleAA(c, cx + 6.8f * scale, cy + 1.5f * scale, 5.5f * scale, midCol, alpha);
    FillCircleAA(c, cx - 1.0f * scale, cy - 2.8f * scale, 7.2f * scale, midCol, alpha);

    // Sunlit top highlight
    FillCircleAA(c, cx - 1.5f * scale, cy - 3.6f * scale, 6.0f * scale, topCol, alpha);
    FillCircleAA(c, cx + 4.5f * scale, cy - 0.8f * scale, 4.4f * scale, topCol, alpha);
    FillCircleAA(c, cx - 6.2f * scale, cy + 0.2f * scale, 4.4f * scale, topCol, alpha);
}

// ---- Exact Astronomical Lunar Phase Disc ----
void DrawMoonPhaseDisc(PixelCanvas& c, float cx, float cy, float r, double moonPhase, int alpha) {
    if (r < 2.0f) return;
    double p = moonPhase - floor(moonPhase);
    if (p < 0.0) p += 1.0;

    // Illumination & soft outer lunar glow (stronger near Full Moon)
    const double kPi = 3.14159265358979323846;
    double illum = 0.5 * (1.0 - cos(2.0 * kPi * p));
    float glowR = r * 1.9f;
    int glowMax = (int)((20.0 + 55.0 * illum) * (double)alpha / 255.0);
    if (glowMax > 8) {
        DrawSoftCloudPuff(c, cx, cy, glowR, glowR, MakeRgb(190, 215, 255), glowMax);
    }

    // Terminator parameter: k = cos(2*pi*p)
    // p = 0.00 (New):      k = +1 -> lit region empty
    // p = 0.25 (1st Qtr):  k =  0 -> right half lit
    // p = 0.50 (Full):     k = -1 -> full disc lit
    // p = 0.75 (Last Qtr): k =  0 -> left half lit
    float k = (float)cos(2.0 * kPi * p);
    bool waxing = (p < 0.5);

    int x0 = (int)floorf(cx - r - 1.0f);
    int x1 = (int)ceilf(cx + r + 1.0f);
    int y0 = (int)floorf(cy - r - 1.0f);
    int y1 = (int)ceilf(cy + r + 1.0f);
    if (x0 < 0) x0 = 0; if (y0 < 0) y0 = 0;
    if (x1 >= c.width) x1 = c.width - 1;
    if (y1 >= c.height) y1 = c.height - 1;

    for (int y = y0; y <= y1; ++y) {
        float dy = (float)y - cy;
        float r2my2 = r * r - dy * dy;
        float xEdge = r2my2 > 0.0f ? sqrtf(r2my2) : 0.0f;

        for (int x = x0; x <= x1; ++x) {
            float dx = (float)x - cx;
            float dist = sqrtf(dx * dx + dy * dy);
            float discCov = r + 0.55f - dist;
            if (discCov <= 0.0f) continue;
            if (discCov > 1.0f) discCov = 1.0f;

            // Compute signed distance into lit portion
            float litAmt = 0.0f;
            if (xEdge > 0.1f) {
                float xTerm = k * xEdge; // terminator x-offset
                float signedLit = waxing ? (dx - xTerm) : (-dx - xTerm);
                // Smooth terminator edge (width ~1.8 px)
                litAmt = (signedLit + 1.1f) / 2.2f;
                if (litAmt < 0.0f) litAmt = 0.0f;
                if (litAmt > 1.0f) litAmt = 1.0f;
            }

            // Subtle spherical limb darkening + realistic lunar maria (craters)
            float nx = dx / r;
            float ny = dy / r;
            float nz = sqrtf(1.0f - (nx * nx + ny * ny) > 0.0f ? 1.0f - (nx * nx + ny * ny) : 0.0f);
            float limb = 0.78f + 0.22f * nz;

            // Deterministic lunar seas (Mare Imbrium, Serenitatis, Tranquillitatis)
            float crater = 1.0f;
            float d1 = (nx + 0.25f) * (nx + 0.25f) + (ny + 0.20f) * (ny + 0.20f);
            float d2 = (nx - 0.22f) * (nx - 0.22f) + (ny + 0.10f) * (ny + 0.10f);
            float d3 = (nx - 0.10f) * (nx - 0.10f) + (ny - 0.30f) * (ny - 0.30f);
            if (d1 < 0.14f) crater -= 0.11f * (1.0f - d1 / 0.14f);
            if (d2 < 0.10f) crater -= 0.09f * (1.0f - d2 / 0.10f);
            if (d3 < 0.09f) crater -= 0.08f * (1.0f - d3 / 0.09f);

            // Lit silver-gold moon vs dark blue-grey earthshine
            float lumLit = limb * crater;
            int lr = Clamp255((int)(252.0f * lumLit));
            int lg = Clamp255((int)(246.0f * lumLit));
            int lb = Clamp255((int)(218.0f * lumLit));

            // Earthshine (dark side of moon + faint rim so New Moon is still visible)
            float rim = (dist > r - 1.3f) ? 1.0f : 0.0f;
            int dr = 28 + (int)(rim * 34.0f);
            int dg = 38 + (int)(rim * 42.0f);
            int db = 62 + (int)(rim * 55.0f);

            int fr = (int)((float)dr + ((float)(lr - dr) * litAmt));
            int fg = (int)((float)dg + ((float)(lg - dg) * litAmt));
            int fb = (int)((float)db + ((float)(lb - db) * litAmt));

            int outA = (int)(discCov * (float)alpha);
            BlendPixel(c, x, y, MakeRgb(fr, fg, fb), outA);
        }
    }
}

// ---- Dynamic Atmospheric Sky Background ----
void RenderWeatherBackground(PixelCanvas& c, int isDay, int wmoCode, int cloudCover,
                             double moonPhase, bool dimForList) {
    bool rain = IsRainWmo(wmoCode);
    bool storm = IsStormWmo(wmoCode);
    bool fog = IsFogWmo(wmoCode);
    bool overcast = (wmoCode == 3) || (cloudCover >= 80);
    bool partlyCloudy = (wmoCode == 1 || wmoCode == 2) || (cloudCover >= 30 && cloudCover < 80);

    uint32_t cTop, cMid, cBot;
    if (isDay) {
        if (storm) {
            cTop = MakeRgb(18, 28, 46);
            cMid = MakeRgb(36, 50, 72);
            cBot = MakeRgb(24, 34, 48);
        } else if (rain) {
            cTop = MakeRgb(28, 48, 72);
            cMid = MakeRgb(54, 78, 102);
            cBot = MakeRgb(36, 52, 68);
        } else if (overcast || fog) {
            cTop = MakeRgb(56, 78, 100);
            cMid = MakeRgb(94, 118, 138);
            cBot = MakeRgb(58, 74, 90);
        } else if (partlyCloudy) {
            cTop = MakeRgb(20, 92, 178);
            cMid = MakeRgb(62, 148, 224);
            cBot = MakeRgb(36, 94, 148);
        } else {
            // Clear sunny day
            cTop = MakeRgb(16, 86, 182);
            cMid = MakeRgb(56, 152, 232);
            cBot = MakeRgb(34, 104, 168);
        }
    } else {
        if (storm) {
            cTop = MakeRgb(7, 10, 22);
            cMid = MakeRgb(18, 24, 44);
            cBot = MakeRgb(10, 14, 24);
        } else if (rain) {
            cTop = MakeRgb(8, 14, 30);
            cMid = MakeRgb(22, 34, 58);
            cBot = MakeRgb(12, 18, 30);
        } else if (overcast || fog) {
            cTop = MakeRgb(12, 22, 42);
            cMid = MakeRgb(26, 42, 68);
            cBot = MakeRgb(14, 22, 36);
        } else {
            // Clear / partly cloudy night (matches user's reference screenshot!)
            cTop = MakeRgb(7, 18, 48);
            cMid = MakeRgb(18, 44, 92);
            cBot = MakeRgb(10, 22, 44);
        }
    }

    // 1. Vertical 3-stop gradient
    int splitY = (c.height * 60) / 100;
    for (int y = 0; y < c.height; ++y) {
        uint32_t rowCol;
        if (y < splitY) {
            rowCol = LerpRgb(cTop, cMid, (y * 256) / (splitY > 0 ? splitY : 1));
        } else {
            int rem = c.height - splitY;
            rowCol = LerpRgb(cMid, cBot, ((y - splitY) * 256) / (rem > 0 ? rem : 1));
        }
        uint32_t* row = c.pixels + y * c.stride;
        for (int x = 0; x < c.width; ++x) row[x] = rowCol;
    }

    // 2. Celestial ambient glow (sun glow in day, stars + moon glow at night)
    if (isDay) {
        if (!storm && !rain && !overcast && !fog) {
            DrawSoftCloudPuff(c, 58.0f, 52.0f, 82.0f, 62.0f, MakeRgb(255, 244, 190), 58);
            DrawSoftCloudPuff(c, 58.0f, 52.0f, 40.0f, 34.0f, MakeRgb(255, 250, 220), 65);
        }
    } else {
        // Twinkling deterministic starfield when not heavily raining/overcast
        int starDensity = (storm || rain) ? 0 : (overcast ? 14 : 44);
        uint32_t seed = 0x5A17C311u;
        for (int i = 0; i < starDensity; ++i) {
            seed = seed * 1664525u + 1013904223u;
            int sx = (int)((seed >> 16) % (unsigned)c.width);
            seed = seed * 1664525u + 1013904223u;
            int sy = 22 + (int)((seed >> 16) % (unsigned)(c.height * 55 / 100));
            int br = 90 + (int)((seed >> 8) & 0x7F);
            if (overcast) br >>= 1;
            BlendPixel(c, sx, sy, MakeRgb(230, 240, 255), br);
            if ((i & 7) == 0) {
                BlendPixel(c, sx - 1, sy, MakeRgb(180, 210, 255), br >> 2);
                BlendPixel(c, sx + 1, sy, MakeRgb(180, 210, 255), br >> 2);
                BlendPixel(c, sx, sy - 1, MakeRgb(180, 210, 255), br >> 2);
                BlendPixel(c, sx, sy + 1, MakeRgb(180, 210, 255), br >> 2);
            }
        }
        // Subtle atmospheric moonlight haze behind ring (like reference screenshot!)
        if (!storm && !rain) {
            const double kPi = 3.14159265358979323846;
            double illum = 0.5 * (1.0 - cos(2.0 * kPi * moonPhase));
            int glowA = 16 + (int)(32.0 * illum);
            DrawSoftCloudPuff(c, 64.0f, 92.0f, 70.0f, 52.0f, MakeRgb(160, 195, 240), glowA);
        }
    }

    // 3. Soft drifting atmospheric cloud bands
    if (partlyCloudy || overcast || fog || rain || storm) {
        uint32_t cldRgb = isDay ? (rain || storm ? MakeRgb(120, 138, 158) : MakeRgb(235, 244, 255))
                                : MakeRgb(80, 108, 148);
        int ca = (overcast || fog) ? 55 : 38;
        DrawSoftCloudPuff(c, 85.0f, 64.0f, 90.0f, 22.0f, cldRgb, ca);
        DrawSoftCloudPuff(c, 245.0f, 52.0f, 95.0f, 24.0f, cldRgb, ca);
        DrawSoftCloudPuff(c, 180.0f, 98.0f, 110.0f, 20.0f, cldRgb, ca - 10);
    }

    // 4. Distant dark mountain/valley horizon silhouette (directly inspired by reference image!)
    uint32_t mtnBack  = isDay ? MakeRgb(24, 52, 82)  : MakeRgb(8, 16, 30);
    uint32_t mtnFront = isDay ? MakeRgb(16, 34, 54)  : MakeRgb(5, 10, 20);
    int baseH1 = (c.height * 67) / 100;
    int baseH2 = (c.height * 77) / 100;
    for (int x = 0; x < c.width; ++x) {
        float fx = (float)x / (float)c.width;
        int ridge1 = baseH1 + (int)(12.0f * sinf(fx * 5.2f + 0.6f) + 6.0f * cosf(fx * 11.5f));
        int ridge2 = baseH2 + (int)(9.0f * sinf(fx * 7.8f + 2.3f) + 4.0f * sinf(fx * 15.0f));
        for (int y = ridge1; y < c.height; ++y) {
            if (y >= 0) BlendPixel(c, x, y, mtnBack, 150);
        }
        for (int y = ridge2; y < c.height; ++y) {
            if (y >= 0) BlendPixel(c, x, y, mtnFront, 195);
        }
    }

    // 5. Weather precipitation overlays (diagonal rain streaks / lightning flash / snow flakes)
    if (rain || storm) {
        uint32_t dropCol = isDay ? MakeRgb(190, 225, 255) : MakeRgb(135, 185, 235);
        int streakCount = storm ? 36 : 26;
        uint32_t s = 0x1234567u;
        for (int i = 0; i < streakCount; ++i) {
            s = s * 1664525u + 1013904223u;
            int rx = (int)((s >> 16) % (unsigned)c.width);
            s = s * 1664525u + 1013904223u;
            int ry = 22 + (int)((s >> 16) % (unsigned)(c.height - 30));
            int len = 10 + (int)(s & 7);
            DrawLineAA(c, rx, ry, rx - len / 3, ry + len, dropCol, 68);
        }
        if (storm) {
            // Subtle distant lightning glow in upper right sky
            DrawSoftCloudPuff(c, 265.0f, 48.0f, 44.0f, 28.0f, MakeRgb(255, 245, 170), 42);
        }
    } else if (IsSnowWmo(wmoCode)) {
        uint32_t s = 0x9E3779B9u;
        for (int i = 0; i < 32; ++i) {
            s = s * 1664525u + 1013904223u;
            int rx = (int)((s >> 16) % (unsigned)c.width);
            s = s * 1664525u + 1013904223u;
            int ry = 24 + (int)((s >> 16) % (unsigned)(c.height - 28));
            FillCircleAA(c, (float)rx, (float)ry, 1.3f, MakeRgb(245, 250, 255), 140);
        }
    }

    if (dimForList) {
        for (int y = 0; y < c.height; ++y) {
            for (int x = 0; x < c.width; ++x) {
                BlendPixel(c, x, y, 0x00050A14, 95);
            }
        }
    }
}

// ---- Crisp Multi-Size Weather Icon Renderer ----
static void DrawSunDisc(PixelCanvas& c, float cx, float cy, float r) {
    // Outer soft golden halo
    DrawSoftCloudPuff(c, cx, cy, r * 1.95f, r * 1.95f, MakeRgb(255, 215, 70), 95);
    // 8 crisp rays
    const float kPi = 3.14159265f;
    for (int i = 0; i < 8; ++i) {
        float ang = (float)i * (kPi * 0.25f);
        float cs = cosf(ang), sn = sinf(ang);
        int x0 = (int)(cx + cs * (r * 1.18f));
        int y0 = (int)(cy + sn * (r * 1.18f));
        int x1 = (int)(cx + cs * (r * 1.62f));
        int y1 = (int)(cy + sn * (r * 1.62f));
        DrawLineAA(c, x0, y0, x1, y1, MakeRgb(255, 224, 90), 235);
    }
    // Sun body with warm center
    FillCircleAA(c, cx, cy, r, MakeRgb(255, 192, 36), 255);
    FillCircleAA(c, cx - r * 0.18f, cy - r * 0.18f, r * 0.72f, MakeRgb(255, 232, 110), 255);
}

void DrawWeatherIcon(PixelCanvas& c, int cx, int cy, int size, int wmoCode, int isDay, double moonPhase) {
    float s = (float)size / 32.0f;
    float fcx = (float)cx;
    float fcy = (float)cy;

    if (wmoCode == 0 || wmoCode == 1) {
        // Clear or Mainly clear
        if (isDay) {
            DrawSunDisc(c, fcx, fcy, 8.0f * s);
            if (wmoCode == 1) {
                DrawShadedCloud(c, fcx + 4.0f * s, fcy + 5.0f * s, 0.72f * s, false, 235);
            }
        } else {
            // Real astronomical moon phase disc!
            DrawMoonPhaseDisc(c, fcx, fcy, 10.5f * s, moonPhase, 255);
            if (wmoCode == 1) {
                DrawShadedCloud(c, fcx + 4.5f * s, fcy + 6.0f * s, 0.65f * s, true, 215);
            }
        }
        return;
    }

    if (wmoCode == 2) {
        // Partly cloudy: Sun or Real Moon behind cloud!
        if (isDay) {
            DrawSunDisc(c, fcx - 4.5f * s, fcy - 4.5f * s, 6.2f * s);
            DrawShadedCloud(c, fcx + 1.5f * s, fcy + 3.0f * s, 0.98f * s, false, 252);
        } else {
            DrawMoonPhaseDisc(c, fcx - 5.0f * s, fcy - 4.5f * s, 7.6f * s, moonPhase, 255);
            DrawShadedCloud(c, fcx + 2.0f * s, fcy + 3.5f * s, 0.92f * s, true, 242);
        }
        return;
    }

    if (wmoCode == 3) {
        // Overcast clouds
        DrawShadedCloud(c, fcx - 3.0f * s, fcy - 2.0f * s, 0.85f * s, !isDay, 210);
        DrawShadedCloud(c, fcx + 1.5f * s, fcy + 2.5f * s, 1.05f * s, false, 252);
        return;
    }

    if (IsFogWmo(wmoCode)) {
        DrawShadedCloud(c, fcx, fcy - 2.5f * s, 0.92f * s, !isDay, 225);
        uint32_t mist = MakeRgb(210, 225, 240);
        int y1 = (int)(fcy + 6.5f * s);
        int y2 = (int)(fcy + 9.5f * s);
        int hw = (int)(11.0f * s);
        DrawHorizontalLine(c, cx - hw, cx + hw, y1, mist, 210);
        DrawHorizontalLine(c, cx - hw + 2, cx + hw - 2, y2, mist, 170);
        return;
    }

    if (IsStormWmo(wmoCode)) {
        DrawShadedCloud(c, fcx, fcy - 3.5f * s, 1.05f * s, true, 255);
        // Bright yellow lightning bolt
        uint32_t bolt = MakeRgb(255, 232, 65);
        int bx = (int)(fcx + 0.5f * s);
        int by = (int)(fcy + 2.0f * s);
        DrawLineAA(c, bx, by, bx - (int)(3.0f * s), by + (int)(5.5f * s), bolt, 255);
        DrawLineAA(c, bx + 1, by, bx - (int)(2.0f * s), by + (int)(5.5f * s), bolt, 255);
        DrawLineAA(c, bx - (int)(3.0f * s), by + (int)(5.5f * s), bx + (int)(1.5f * s), by + (int)(5.5f * s), bolt, 255);
        DrawLineAA(c, bx + (int)(1.5f * s), by + (int)(5.5f * s), bx - (int)(2.5f * s), by + (int)(11.5f * s), bolt, 255);
        DrawLineAA(c, bx + (int)(2.5f * s), by + (int)(5.5f * s), bx - (int)(1.5f * s), by + (int)(11.5f * s), bolt, 255);
        // Raindrops flanking bolt
        uint32_t rcol = MakeRgb(100, 195, 255);
        DrawLineAA(c, cx - (int)(7.0f * s), by + (int)(3.0f * s), cx - (int)(8.5f * s), by + (int)(8.5f * s), rcol, 230);
        DrawLineAA(c, cx + (int)(7.0f * s), by + (int)(3.0f * s), cx + (int)(5.5f * s), by + (int)(8.5f * s), rcol, 230);
        return;
    }

    if (IsRainWmo(wmoCode)) {
        bool heavy = (wmoCode == 63 || wmoCode == 65 || wmoCode == 81 || wmoCode == 82);
        DrawShadedCloud(c, fcx, fcy - 3.5f * s, 1.02f * s, heavy || !isDay, 255);
        uint32_t rcol = MakeRgb(92, 196, 255);
        int drops = heavy ? 4 : 3;
        for (int i = 0; i < drops; ++i) {
            float ox = (-6.5f + (float)i * (13.0f / (float)(drops - 1))) * s;
            int x0 = (int)(fcx + ox);
            int y0 = (int)(fcy + 4.5f * s + (float)(i & 1) * 1.8f * s);
            int x1 = x0 - (int)(2.0f * s);
            int y1 = y0 + (int)(5.5f * s);
            DrawLineAA(c, x0, y0, x1, y1, rcol, 240);
            if (s >= 0.8f) DrawLineAA(c, x0 + 1, y0, x1 + 1, y1, rcol, 160);
        }
        return;
    }

    // Snow or fallback
    DrawShadedCloud(c, fcx, fcy - 3.0f * s, 1.0f * s, false, 250);
    for (int i = -1; i <= 1; ++i) {
        FillCircleAA(c, fcx + (float)i * 5.5f * s, fcy + 7.5f * s, 1.8f * s, MakeRgb(235, 248, 255), 245);
    }
}

// ---- Mini UI Icons ----
void DrawThermometerMini(PixelCanvas& c, int cx, int cy, bool isMax) {
    uint32_t col = isMax ? MakeRgb(255, 105, 85) : MakeRgb(95, 195, 255);
    uint32_t rim = MakeRgb(220, 230, 240);
    // Stem
    for (int y = cy - 5; y <= cy + 1; ++y) {
        BlendPixel(c, cx - 1, y, rim, 190);
        BlendPixel(c, cx + 1, y, rim, 190);
        BlendPixel(c, cx, y, (y >= (isMax ? cy - 3 : cy - 1)) ? col : MakeRgb(60, 75, 95), 240);
    }
    BlendPixel(c, cx, cy - 6, rim, 200);
    // Bulb
    FillCircleAA(c, (float)cx, (float)(cy + 3), 2.3f, col, 255);
}

void DrawSunriseMini(PixelCanvas& c, int cx, int cy, bool isSunset) {
    uint32_t sunCol = isSunset ? MakeRgb(255, 145, 50) : MakeRgb(255, 215, 70);
    uint32_t horCol = MakeRgb(200, 215, 230);
    // Half sun above horizon
    for (int dy = -4; dy <= 0; ++dy) {
        for (int dx = -4; dx <= 4; ++dx) {
            if (dx * dx + dy * dy <= 16) {
                BlendPixel(c, cx + dx, cy + dy, sunCol, 240);
            }
        }
    }
    // Horizon line
    DrawHorizontalLine(c, cx - 7, cx + 7, cy + 1, horCol, 235);
    // Up or Down mini arrow above sun
    int ay = cy - 7;
    if (!isSunset) {
        DrawLineAA(c, cx, ay - 2, cx, ay + 1, sunCol, 240);
        BlendPixel(c, cx - 1, ay - 1, sunCol, 240);
        BlendPixel(c, cx + 1, ay - 1, sunCol, 240);
    } else {
        DrawLineAA(c, cx, ay - 2, cx, ay + 1, sunCol, 240);
        BlendPixel(c, cx - 1, ay, sunCol, 240);
        BlendPixel(c, cx + 1, ay, sunCol, 240);
    }
}

void DrawPinMini(PixelCanvas& c, int cx, int cy) {
    uint32_t col = MakeRgb(245, 250, 255);
    FillCircleAA(c, (float)cx, (float)(cy - 2), 3.0f, col, 245);
    FillCircleAA(c, (float)cx, (float)(cy - 2), 1.1f, MakeRgb(20, 42, 78), 255);
    DrawLineAA(c, cx - 2, cy, cx, cy + 4, col, 245);
    DrawLineAA(c, cx + 2, cy, cx, cy + 4, col, 245);
    BlendPixel(c, cx, cy + 2, col, 245);
    BlendPixel(c, cx, cy + 3, col, 245);
}

void DrawRainDropMini(PixelCanvas& c, int cx, int cy, uint32_t rgb) {
    BlendPixel(c, cx, cy - 3, rgb, 230);
    BlendPixel(c, cx - 1, cy - 1, rgb, 240);
    BlendPixel(c, cx, cy - 1, rgb, 255);
    BlendPixel(c, cx + 1, cy - 1, rgb, 240);
    FillCircleAA(c, (float)cx, (float)(cy + 1), 1.8f, rgb, 250);
}
