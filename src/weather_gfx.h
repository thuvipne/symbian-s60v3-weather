#ifndef WEATHER_GFX_H
#define WEATHER_GFX_H

#include <stdint.h>

// 32-bit pixel buffer (0x00RRGGBB, matching Symbian EColor16MU).
struct PixelCanvas {
    uint32_t* pixels;
    int width;
    int height;
    int stride; // in uint32_t pixels
};

inline uint32_t MakeRgb(int r, int g, int b) {
    if (r < 0) r = 0; else if (r > 255) r = 255;
    if (g < 0) g = 0; else if (g > 255) g = 255;
    if (b < 0) b = 0; else if (b > 255) b = 255;
    return ((uint32_t)r << 16) | ((uint32_t)g << 8) | (uint32_t)b;
}

void BlendPixel(PixelCanvas& c, int x, int y, uint32_t rgb, int alpha);
void FillRoundedGlassRect(PixelCanvas& c, int x, int y, int w, int h, int rad, uint32_t rgb, int alpha);
void DrawHorizontalLine(PixelCanvas& c, int x1, int x2, int y, uint32_t rgb, int alpha);
void DrawLineAA(PixelCanvas& c, int x0, int y0, int x1, int y1, uint32_t rgb, int alpha);
void FillCircleAA(PixelCanvas& c, float cx, float cy, float r, uint32_t rgb, int alpha);
void DrawCircleRingAA(PixelCanvas& c, float cx, float cy, float r, float thickness, uint32_t rgb, int alpha);

// Dynamic atmospheric sky + stars + clouds + rain + distant mountain silhouette.
void RenderWeatherBackground(PixelCanvas& c, int isDay, int wmoCode, int cloudCover,
                             double moonPhase, bool dimForList);

// Real astronomical lunar phase disc with terminator, glow, craters, and earthshine.
void DrawMoonPhaseDisc(PixelCanvas& c, float cx, float cy, float r, double moonPhase, int alpha);

// Crisp anti-aliased weather icon matching live weather, day/night, and real lunar phase.
void DrawWeatherIcon(PixelCanvas& c, int cx, int cy, int size, int wmoCode, int isDay, double moonPhase);

// Mini UI icons matching the reference screenshot.
void DrawThermometerMini(PixelCanvas& c, int cx, int cy, bool isMax);
void DrawSunriseMini(PixelCanvas& c, int cx, int cy, bool isSunset);
void DrawPinMini(PixelCanvas& c, int cx, int cy);
void DrawRainDropMini(PixelCanvas& c, int cx, int cy, uint32_t rgb);

#endif // WEATHER_GFX_H
