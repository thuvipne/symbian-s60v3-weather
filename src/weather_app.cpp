#include "weather_app.h"
#include "weather_gfx.h"
#include "WeatherApp.hrh"
#include "WeatherApp.rsg"

#include <eikstart.h>
#include <avkon.hrh>
#include <avkon.rsg>
#include <aknutils.h>
#include <aknquerydialog.h>
#include <aknlistquerydialog.h>
#include <aknmessagequerydialog.h>
#include <aknnotewrappers.h>
#include <badesca.h>
#include <eikspane.h>
#include <eikbtgpc.h>
#include <eikmenub.h>
#include <eikmenup.h>
#include <eikenv.h>
#include <apgtask.h>
#include <apacmdln.h>
#include <commdb.h>
#include <biditext.h>
#include <stdio.h>
#include <string.h>
#include <math.h>

#define USTR(en, ar) (IsArabic() ? (ar) : (en))
#define LSTR(en, ar) (IsArabic() ? _L(ar) : _L(en))

// ---- Helper: UTF-8 C-string to Symbian TDes16 ----
static void SetUtf8Des(TDes16& aOut, const char* aUtf8) {
    aOut.Zero();
    if (!aUtf8) return;
    uint16_t tmp[128];
    int cap = aOut.MaxLength();
    if (cap > 128) cap = 128;
    int n = Utf8ToUcs2(aUtf8, tmp, cap);
    for (int i = 0; i < n; ++i) aOut.Append(tmp[i]);
}

// ---- CAutoUpdateTimer ----
// Uses 15-minute chunks (900s < 2147s max TTimeIntervalMicroSeconds32!) so 1h/3h/6h never overflow!
CAutoUpdateTimer* CAutoUpdateTimer::NewL(CThoiTietAppUi& aAppUi) {
    CAutoUpdateTimer* self = new (ELeave) CAutoUpdateTimer(aAppUi);
    CleanupStack::PushL(self);
    self->ConstructL();
    CActiveScheduler::Add(self);
    CleanupStack::Pop(self);
    return self;
}

CAutoUpdateTimer::CAutoUpdateTimer(CThoiTietAppUi& aAppUi)
    : CTimer(EPriorityLow), iAppUi(aAppUi), iRemainingMins(0), iIsInitial(EFalse) {}

void CAutoUpdateTimer::ScheduleMinutes(TInt aMinutes) {
    Cancel();
    iIsInitial = EFalse;
    iRemainingMins = aMinutes;
    if (iRemainingMins <= 0) return;
    TInt step = iRemainingMins > 15 ? 15 : iRemainingMins;
    iRemainingMins -= step;
    After(TTimeIntervalMicroSeconds32(step * 60 * 1000000));
}

void CAutoUpdateTimer::ScheduleInitialMs(TInt aMillis) {
    Cancel();
    iIsInitial = ETrue;
    iRemainingMins = 0;
    After(TTimeIntervalMicroSeconds32(aMillis * 1000));
}

void CAutoUpdateTimer::RunL() {
    if (iStatus != KErrNone) return;
    if (iIsInitial) {
        iIsInitial = EFalse;
        iAppUi.OnInitialTimerTick();
        return;
    }
    if (iRemainingMins > 0) {
        TInt step = iRemainingMins > 15 ? 15 : iRemainingMins;
        iRemainingMins -= step;
        After(TTimeIntervalMicroSeconds32(step * 60 * 1000000));
    } else {
        iAppUi.OnAutoUpdateTick();
    }
}

// ---- CThoiTietView ----
CThoiTietView* CThoiTietView::NewL(const TRect& aRect, CThoiTietAppUi& aAppUi) {
    CThoiTietView* self = new (ELeave) CThoiTietView(aAppUi);
    CleanupStack::PushL(self);
    self->ConstructL(aRect);
    CleanupStack::Pop(self);
    return self;
}

CThoiTietView::CThoiTietView(CThoiTietAppUi& aAppUi)
    : iAppUi(aAppUi),
      iBackBuf(NULL), iBackDev(NULL), iBackGc(NULL),
      iPixelBuf(NULL), iPixW(0), iPixH(0),
      iDirty(ETrue),
      iActiveTab(0), iHourScroll(0), iDayScroll(0),
      iBannerVisible(EFalse) {}

void CThoiTietView::ConstructL(const TRect& aRect) {
    CreateWindowL();
    SetExtentToWholeScreen();
    TRect full = Rect();
    if (full.Width() <= 0 || full.Height() <= 0) {
        SetRect(aRect);
        full = aRect;
    }
    RecreateBackBufferL(full.Size());
    ActivateL();
}

CThoiTietView::~CThoiTietView() {
    delete[] iPixelBuf;
    delete iBackGc;
    delete iBackDev;
    delete iBackBuf;
}

void CThoiTietView::RecreateBackBufferL(const TSize& aSize) {
    if (aSize.iWidth <= 0 || aSize.iHeight <= 0) return;
    delete[] iPixelBuf; iPixelBuf = NULL;
    delete iBackGc;  iBackGc = NULL;
    delete iBackDev; iBackDev = NULL;
    delete iBackBuf; iBackBuf = NULL;

    iPixW = aSize.iWidth;
    iPixH = aSize.iHeight;
    iPixelBuf = new (ELeave) uint32_t[iPixW * iPixH];
    iBackBuf = new (ELeave) CFbsBitmap();
    User::LeaveIfError(iBackBuf->Create(aSize, EColor16MU));
    iBackDev = CFbsBitmapDevice::NewL(iBackBuf);
    User::LeaveIfError(iBackDev->CreateContext(iBackGc));
    iDirty = ETrue;
}

void CThoiTietView::SizeChanged() {
    TRAP_IGNORE(RecreateBackBufferL(Rect().Size()));
    iDirty = ETrue;
}

void CThoiTietView::SetTab(TInt aTab) {
    if (aTab < 0) aTab = 2;
    if (aTab > 2) aTab = 0;
    iActiveTab = aTab;
    MarkDirtyAndRedraw();
}

void CThoiTietView::SetStatusBanner(const TDesC& aText, TBool aVisible) {
    iBannerVisible = aVisible;
    if (aVisible) {
        TInt n = aText.Length();
        if (n > iBannerText.MaxLength()) n = iBannerText.MaxLength();
        iBannerText.Copy(aText.Left(n));
    } else {
        iBannerText.Zero();
    }
    MarkDirtyAndRedraw();
}

void CThoiTietView::MarkDirtyAndRedraw() {
    iDirty = ETrue;
    DrawNow();
}

TKeyResponse CThoiTietView::OfferKeyEventL(const TKeyEvent& aKeyEvent, TEventCode aType) {
    if (aType != EEventKey) return EKeyWasNotConsumed;

    const WeatherData& wd = iAppUi.Weather();
    switch (aKeyEvent.iCode) {
        case EKeyDevice0: // Left Softkey -> Options menu (fullscreen mode)
            if (iAppUi.IsBusy()) {
                iAppUi.HandleCommandL(ECmdCancelBusy);
            } else {
                iAppUi.OpenOptionsMenuL();
            }
            return EKeyWasConsumed;
        case EKeyDevice1: // Right Softkey -> Cancel if busy, otherwise Hide silently to background!
            if (iAppUi.IsBusy()) {
                iAppUi.HandleCommandL(ECmdCancelBusy);
            } else {
                iAppUi.HideToBackground();
            }
            return EKeyWasConsumed;
        case EKeyLeftArrow:
            SetTab(iActiveTab - 1);
            return EKeyWasConsumed;
        case EKeyRightArrow:
            SetTab(iActiveTab + 1);
            return EKeyWasConsumed;
        case EKeyUpArrow:
            if (iActiveTab == 1 && iHourScroll > 0) {
                --iHourScroll;
                MarkDirtyAndRedraw();
                return EKeyWasConsumed;
            } else if (iActiveTab == 2 && iDayScroll > 0) {
                --iDayScroll;
                MarkDirtyAndRedraw();
                return EKeyWasConsumed;
            }
            return EKeyWasNotConsumed;
        case EKeyDownArrow:
            if (iActiveTab == 1 && iHourScroll + 1 < wd.hourlyCount) {
                ++iHourScroll;
                MarkDirtyAndRedraw();
                return EKeyWasConsumed;
            } else if (iActiveTab == 2 && iDayScroll + 1 < wd.dailyCount) {
                ++iDayScroll;
                MarkDirtyAndRedraw();
                return EKeyWasConsumed;
            }
            return EKeyWasNotConsumed;
        case EKeyOK:
        case EKeyEnter:
        case '*':
            if (!iAppUi.IsBusy()) {
                iAppUi.RequestForecastUpdate(EFalse);
            }
            return EKeyWasConsumed;
        case '1': SetTab(0); return EKeyWasConsumed;
        case '2': SetTab(1); return EKeyWasConsumed;
        case '3': SetTab(2); return EKeyWasConsumed;
        default:
            break;
    }
    return EKeyWasNotConsumed;
}

int CThoiTietView::Lang() const { return iAppUi.Lang(); }
TBool CThoiTietView::IsArabic() const { return iAppUi.IsArabic(); }

static TBool ContainsArabicChars(const TDesC16& aTxt) {
    for (TInt i = 0; i < aTxt.Length(); ++i) {
        TUint16 ch = aTxt[i];
        if ((ch >= 0x0600 && ch <= 0x06FF) || (ch >= 0x0750 && ch <= 0x077F) ||
            (ch >= 0xFB50 && ch <= 0xFDFF) || (ch >= 0xFE70 && ch <= 0xFEFF)) {
            return ETrue;
        }
    }
    return EFalse;
}

void CThoiTietView::DrawUtf8(CFbsBitGc& gc, const CFont* aFont, const char* aUtf8,
                             TInt aX, TInt aY, TRgb aCol, TInt aMaxW,
                             TBool aRightAlign, TBool aCenter) const {
    if (!aFont || !aUtf8 || !aUtf8[0]) return;
    TBuf16<128> txt;
    SetUtf8Des(txt, aUtf8);

    // Proper Arabic contextual shaping + Unicode Bidi RTL reordering via Symbian TBidiText!
    if (ContainsArabicChars(txt)) {
        TBidiText* bidi = NULL;
        TRAPD(be, bidi = TBidiText::NewL(txt, 1));
        if (be == KErrNone && bidi) {
            TInt wrapW = (aMaxW > 0) ? aMaxW : 320;
            bidi->WrapText(wrapW, *aFont);
            if (bidi->NumberOfLinesInDisplayText() > 0) {
                TInt tw = 0;
                bidi->LineOfDisplayText(0, tw);
                TInt x = aX;
                if (aCenter) x = aX - tw / 2;
                else if (aRightAlign) x = aX - tw;
                gc.UseFont(aFont);
                gc.SetBrushStyle(CGraphicsContext::ENullBrush);
                gc.SetPenColor(TRgb(0, 0, 0));
                bidi->DrawText(gc, TPoint(x + 1, aY + 1), 0, CGraphicsContext::ELeft);
                gc.SetPenColor(aCol);
                bidi->DrawText(gc, TPoint(x, aY), 0, CGraphicsContext::ELeft);
                gc.DiscardFont();
                delete bidi;
                return;
            }
            delete bidi;
        }
    }

    // Truncate cleanly with "..." if wider than aMaxW
    if (aMaxW > 0 && aFont->TextWidthInPixels(txt) > aMaxW) {
        while (txt.Length() > 2 && aFont->TextWidthInPixels(txt) > aMaxW - 8) {
            txt.SetLength(txt.Length() - 1);
        }
        txt.Append(_L(".."));
    }

    TInt tw = aFont->TextWidthInPixels(txt);
    TInt x = aX;
    if (aCenter) x = aX - tw / 2;
    else if (aRightAlign) x = aX - tw;

    gc.UseFont(aFont);
    gc.SetBrushStyle(CGraphicsContext::ENullBrush);
    // Crisp 1px subtle drop shadow for high readability over bright skies
    gc.SetPenColor(TRgb(0, 0, 0));
    gc.DrawText(txt, TPoint(x + 1, aY + 1));
    gc.SetPenColor(aCol);
    gc.DrawText(txt, TPoint(x, aY));
    gc.DiscardFont();
}

void CThoiTietView::Draw(const TRect& /*aRect*/) const {
    if (!iBackBuf || !iBackGc) return;
    if (iDirty) {
        RenderOffscreen();
        iDirty = EFalse;
    }
    CWindowGc& gc = SystemGc();
    gc.BitBlt(TPoint(0, 0), iBackBuf);
}

// Compute effective day/night: uses live E72 clock vs sunrise/sunset for same-timezone cities
// (fixes Open-Meteo's 15-minute bucket lag around sunrise/sunset), falling back to API is_day for remote timezones.
static int ComputeEffectiveIsDay(const WeatherData& wd) {
    if (!wd.valid) return 0;
    if (wd.sunrise[2] == ':' && wd.sunset[2] == ':') {
        int riseMin = ((wd.sunrise[0] - '0') * 10 + (wd.sunrise[1] - '0')) * 60
                    + ((wd.sunrise[3] - '0') * 10 + (wd.sunrise[4] - '0'));
        int setMin  = ((wd.sunset[0]  - '0') * 10 + (wd.sunset[1]  - '0')) * 60
                    + ((wd.sunset[3]  - '0') * 10 + (wd.sunset[4]  - '0'));
        if (setMin > riseMin) {
            TTime nowHome;
            nowHome.HomeTime();
            TDateTime dt = nowHome.DateTime();
            int nowMin = dt.Hour() * 60 + dt.Minute();
            int obsMin = wd.hour * 60 + wd.minute;
            int diff = nowMin - obsMin;
            if (diff < 0) diff = -diff;
            if (diff > 720) diff = 1440 - diff; // wrap midnight
            // Same timezone (within 90 min of obs timestamp) -> use exact live clock vs sunrise/sunset!
            if (diff <= 90) {
                return (nowMin >= riseMin && nowMin < setMin) ? 1 : 0;
            }
        }
    }
    return wd.isDay;
}

void CThoiTietView::RenderOffscreen() const {
    if (!iBackBuf || !iBackGc || !iPixelBuf) return;

    const WeatherData& wd = iAppUi.Weather();

    int isDay = wd.valid ? ComputeEffectiveIsDay(wd) : 0;
    int wmo = wd.valid ? wd.wmoCode : 2;
    int cloud = wd.valid ? wd.cloudCover : 40;
    double mPhase = wd.valid ? wd.moonPhase : 0.35;

    // 1. Pixel-level rendering pass into private RAM buffer (ZERO LockHeap -> ZERO FbServ lock!)
    PixelCanvas c;
    c.pixels = iPixelBuf;
    c.width = iPixW;
    c.height = iPixH;
    c.stride = iPixW;

    RenderWeatherBackground(c, isDay, wmo, cloud, mPhase, iActiveTab != 0);

    // Top bar glass
    FillRoundedGlassRect(c, 0, 0, c.width, 22, 0, MakeRgb(6, 12, 26), 165);
    DrawHorizontalLine(c, 0, c.width - 1, 21, MakeRgb(140, 190, 240), 75);
    DrawPinMini(c, 9, 11);

    // Tab pills on top bar
    int tabW[3] = { 62, 54, 54 };
    int tabX[3] = { c.width - 174, c.width - 110, c.width - 54 };
    for (int t = 0; t < 3; ++t) {
        if (t == iActiveTab) {
            FillRoundedGlassRect(c, tabX[t], 2, tabW[t] - 2, 17, 4, MakeRgb(28, 136, 229), 225);
        } else {
            FillRoundedGlassRect(c, tabX[t], 2, tabW[t] - 2, 17, 4, MakeRgb(255, 255, 255), 26);
        }
    }

    if (iActiveTab == 0) {
        // ---- TAB 0 GRAPHICS: Fullscreen 320x240 Large Hero Ring + Centered Metrics Grid ----
        int cx = 75;
        int cy = 102;
        int ringR = 66;
        if (c.width < 280) { cx = c.width / 2; cy = 96; ringR = 56; }

        // Large Hero Ring with dark translucent interior + crisp 2.2px white circle
        FillCircleAA(c, (float)cx, (float)cy, (float)(ringR - 1), MakeRgb(8, 16, 34), 76);
        DrawCircleRingAA(c, (float)cx, (float)cy, (float)ringR, 2.2f, MakeRgb(250, 252, 255), 240);

        // Live Weather Icon (Sun / Cloud / Rain / Storm / Real Moon Phase!) inside ring
        DrawWeatherIcon(c, cx, cy - 12, 34, wmo, isDay, mPhase);

        // Left & Right Mini Thermometers well inside the r=66 ring
        DrawThermometerMini(c, cx - 50, cy - 11, false);
        DrawThermometerMini(c, cx + 27, cy - 11, true);

        // Sunrise & Sunset icons neatly below the large ring (y = 172..206)
        DrawSunriseMini(c, 19, 182, false);
        DrawSunriseMini(c, 92, 182, true);

        // Lunar phase glass pill at bottom left (y = 211..235, extra wide so % never truncates!)
        FillRoundedGlassRect(c, 3, 211, 145, 24, 6, MakeRgb(6, 12, 26), 156);
        DrawMoonPhaseDisc(c, 13.5f, 223.0f, 7.0f, mPhase, 255);

        // Right translucent metrics card (x = 151..317, y = 25..237 -> 212px = 10 rows x 21px!)
        if (c.width >= 280) {
            int cardX = 151;
            int cardY = 25;
            int cardW = c.width - cardX - 3;
            int cardH = c.height - cardY - 3;
            FillRoundedGlassRect(c, cardX, cardY, cardW, cardH, 7, MakeRgb(5, 11, 24), 156);
            int rowH = (cardH - 2) / 10; // 21px per row on 320x240!
            for (int r = 1; r < 10; ++r) {
                DrawHorizontalLine(c, cardX + 6, cardX + cardW - 6, cardY + 1 + r * rowH, MakeRgb(200, 225, 255), 32);
            }
        }
    } else if (iActiveTab == 1) {
        // ---- TAB 1 GRAPHICS: 24h Temp Curve Chart + 5-row Scrollable List (320x240) ----
        int chartX = 4, chartY = 25, chartW = c.width - 8, chartH = 95;
        FillRoundedGlassRect(c, chartX, chartY, chartW, chartH, 6, MakeRgb(6, 14, 30), 158);

        int listX = 4, listY = 124, listW = c.width - 8, listH = c.height - listY - 4;
        FillRoundedGlassRect(c, listX, listY, listW, listH, 6, MakeRgb(6, 14, 30), 162);

        if (wd.valid && wd.hourlyCount > 0) {
            int cols = 6;
            int startIdx = iHourScroll;
            if (startIdx + cols > wd.hourlyCount) startIdx = wd.hourlyCount - cols;
            if (startIdx < 0) startIdx = 0;
            int show = wd.hourlyCount - startIdx;
            if (show > cols) show = cols;

            double minT = 999.0, maxT = -999.0;
            for (int i = 0; i < show; ++i) {
                double t = wd.hourly[startIdx + i].temp;
                if (t < minT) minT = t;
                if (t > maxT) maxT = t;
            }
            if (maxT - minT < 2.0) { maxT += 1.0; minT -= 1.0; }

            int colW = (chartW - 8) / cols;
            int px[6], py[6];
            for (int i = 0; i < show; ++i) {
                const HourlyPoint& hp = wd.hourly[startIdx + i];
                int cx = chartX + 4 + i * colW + colW / 2;
                if (startIdx + i == iHourScroll) {
                    FillRoundedGlassRect(c, chartX + 4 + i * colW + 1, chartY + 3, colW - 2, chartH - 6, 4, MakeRgb(40, 145, 235), 65);
                }
                DrawWeatherIcon(c, cx, chartY + 32, 18, hp.wmo, hp.isDay, mPhase);
                DrawRainDropMini(c, cx - 12, chartY + 53, hp.rainProb >= 40 ? MakeRgb(90, 200, 255) : MakeRgb(255, 210, 70));

                float norm = (float)((hp.temp - minT) / (maxT - minT));
                px[i] = cx;
                py[i] = chartY + 87 - (int)(norm * 18.0f);
            }
            for (int i = 0; i + 1 < show; ++i) {
                DrawLineAA(c, px[i], py[i], px[i + 1], py[i + 1], MakeRgb(210, 235, 255), 220);
                DrawLineAA(c, px[i], py[i] + 1, px[i + 1], py[i + 1] + 1, MakeRgb(210, 235, 255), 140);
            }
            for (int i = 0; i < show; ++i) {
                FillCircleAA(c, (float)px[i], (float)py[i], 2.8f, MakeRgb(76, 217, 100), 255);
                FillCircleAA(c, (float)px[i], (float)py[i], 1.3f, MakeRgb(255, 255, 255), 255);
            }

            int visRows = 5;
            int rowStart = iHourScroll - 1;
            if (rowStart < 0) rowStart = 0;
            if (rowStart + visRows > wd.hourlyCount) rowStart = wd.hourlyCount - visRows;
            if (rowStart < 0) rowStart = 0;
            int rowH = (listH - 4) / visRows;
            for (int r = 0; r < visRows && rowStart + r < wd.hourlyCount; ++r) {
                int ry = listY + 2 + r * rowH;
                if (rowStart + r == iHourScroll) {
                    FillRoundedGlassRect(c, listX + 3, ry, listW - 6, rowH - 1, 4, MakeRgb(32, 130, 225), 108);
                } else if (r > 0) {
                    DrawHorizontalLine(c, listX + 6, listX + listW - 6, ry, MakeRgb(180, 210, 240), 30);
                }
            }
        }
    } else if (iActiveTab == 2) {
        // ---- TAB 2 GRAPHICS: 10-Day Forecast Table (7 rows) + Selected Day Detail (320x240) ----
        int tblX = 4, tblY = 25, tblW = c.width - 8, tblH = 172;
        FillRoundedGlassRect(c, tblX, tblY, tblW, tblH, 6, MakeRgb(6, 14, 30), 158);
        int detX = 4, detY = 201, detW = c.width - 8, detH = c.height - detY - 4;
        FillRoundedGlassRect(c, detX, detY, detW, detH, 6, MakeRgb(10, 24, 48), 185);

        if (wd.valid && wd.dailyCount > 0) {
            double gMin = 999.0, gMax = -999.0;
            for (int i = 0; i < wd.dailyCount; ++i) {
                if (wd.daily[i].tempMin < gMin) gMin = wd.daily[i].tempMin;
                if (wd.daily[i].tempMax > gMax) gMax = wd.daily[i].tempMax;
            }
            if (gMax - gMin < 3.0) { gMax += 2.0; gMin -= 1.0; }

            int vis = 7;
            int start = iDayScroll - 3;
            if (start < 0) start = 0;
            if (start + vis > wd.dailyCount) start = wd.dailyCount - vis;
            if (start < 0) start = 0;
            int rowH = (tblH - 4) / vis;
            for (int r = 0; r < vis && start + r < wd.dailyCount; ++r) {
                int idx = start + r;
                int ry = tblY + 2 + r * rowH;
                if (idx == iDayScroll) {
                    FillRoundedGlassRect(c, tblX + 3, ry, tblW - 6, rowH - 1, 4, MakeRgb(32, 130, 225), 112);
                } else if (r > 0) {
                    DrawHorizontalLine(c, tblX + 6, tblX + tblW - 6, ry, MakeRgb(180, 210, 240), 28);
                }
                const DailyPoint& dp = wd.daily[idx];
                DrawWeatherIcon(c, tblX + 82, ry + rowH / 2, 18, dp.wmo, 1, 0.5);
                int barX = 132, barW = 48, barY = ry + rowH / 2 - 2;
                FillRoundedGlassRect(c, barX, barY, barW, 4, 2, MakeRgb(255, 255, 255), 35);
                int x0 = barX + (int)(((dp.tempMin - gMin) / (gMax - gMin)) * barW);
                int x1 = barX + (int)(((dp.tempMax - gMin) / (gMax - gMin)) * barW);
                if (x1 < x0 + 5) x1 = x0 + 5;
                if (x1 > barX + barW) x1 = barX + barW;
                for (int px = x0; px <= x1; ++px) {
                    int t = ((px - barX) * 255) / (barW > 0 ? barW : 1);
                    uint32_t col = MakeRgb(80 + (t * 175) / 255, 195 - (t * 60) / 255, 255 - (t * 185) / 255);
                    for (int py = barY; py < barY + 4; ++py) BlendPixel(c, px, py, col, 240);
                }
                DrawRainDropMini(c, 222, ry + rowH / 2, MakeRgb(95, 200, 255));
            }
        }
    }

    if (iBannerVisible) {
        FillRoundedGlassRect(c, 16, c.height - 25, c.width - 32, 21, 6, MakeRgb(10, 32, 68), 232);
    }

    // Transfer private RAM pixels to CFbsBitmap via SetScanLine (safe, fast, never holds LockHeap!)
    for (TInt y = 0; y < iPixH; ++y) {
        TPtr8 rowPtr((TUint8*)(iPixelBuf + y * iPixW), iPixW * 4, iPixW * 4);
        iBackBuf->SetScanLine(rowPtr, y);
    }

    // 2. Crisp Native Symbian Unicode Text Pass (via CFbsBitGc)
    RenderHeader(c, *iBackGc);
    if (iActiveTab == 0) RenderTodayTab(c, *iBackGc);
    else if (iActiveTab == 1) RenderHourlyTab(c, *iBackGc);
    else RenderDailyTab(c, *iBackGc);
    if (iBannerVisible) RenderBanner(c, *iBackGc);
}

void CThoiTietView::RenderHeader(PixelCanvas& c, CFbsBitGc& gc) const {
    const CFont* hdrFont = CEikonEnv::Static()->AnnotationFont();
    if (!hdrFont) hdrFont = CEikonEnv::Static()->DenseFont();
    int baseY = (21 + hdrFont->AscentInPixels() - hdrFont->DescentInPixels()) / 2;

    const SavedCity& city = iAppUi.Store().ActiveCity();
    DrawUtf8(gc, hdrFont, city.name, 18, baseY, TRgb(255, 255, 255), c.width - 196, EFalse, EFalse);

    int tabW[3] = { 62, 54, 54 };
    int tabX[3] = { c.width - 174, c.width - 110, c.width - 54 };
    const char* labels[3] = {
        USTR("Today",   "اليوم"),
        USTR("Hourly",  "ساعي"),
        USTR("10 Days", "10 أيام")
    };
    for (int t = 0; t < 3; ++t) {
        TRgb col = (t == iActiveTab) ? TRgb(255, 255, 255) : TRgb(190, 212, 236);
        DrawUtf8(gc, hdrFont, labels[t], tabX[t] + (tabW[t] - 2) / 2, baseY, col, 0, EFalse, ETrue);
    }
}

static inline int CenterBaseline(int rowTop, int rowH, const CFont* f) {
    if (!f) return rowTop + rowH - 4;
    return rowTop + (rowH + f->AscentInPixels() - f->DescentInPixels()) / 2;
}

void CThoiTietView::RenderTodayTab(PixelCanvas& c, CFbsBitGc& gc) const {
    const CFont* tiny  = CEikonEnv::Static()->AnnotationFont();
    const CFont* med   = CEikonEnv::Static()->DenseFont();
    const CFont* big   = AknLayoutUtils::FontFromId(EAknLogicalFontPrimaryFont);
    if (!tiny) tiny = med;
    if (!med) med = tiny;
    if (!big) big = CEikonEnv::Static()->TitleFont();

    const WeatherData& wd = iAppUi.Weather();
    int cx = (c.width >= 280) ? 75 : (c.width / 2);
    int cy = (c.width >= 280) ? 102 : 96;
    char buf[96];

    if (!wd.valid) {
        DrawUtf8(gc, med, USTR("Waiting for data...", "في انتظار البيانات..."), cx, cy + 22, TRgb(230, 240, 255), 0, EFalse, ETrue);
        DrawUtf8(gc, tiny, USTR("Press OK to update", "اضغط OK للتحديث"), cx, cy + 40, TRgb(170, 210, 250), 0, EFalse, ETrue);
        return;
    }

    // Inside large r=66 circular ring: Weekday + Date ONLY (centered cleanly, never touches rim!)
    sprintf(buf, "%s, %02d/%02d", WeekdayVi(wd.weekday, Lang()), wd.day, wd.month);
    DrawUtf8(gc, tiny, buf, cx, cy - 39, TRgb(225, 238, 255), 0, EFalse, ETrue);

    // Min & Max flanking the central weather icon well inside the r=66 ring
    sprintf(buf, "%.0f\xc2\xb0", wd.todayMin);
    DrawUtf8(gc, tiny, buf, cx - 44, cy - 7, TRgb(140, 215, 255), 0, EFalse, EFalse);
    sprintf(buf, "%.0f\xc2\xb0", wd.todayMax);
    DrawUtf8(gc, tiny, buf, cx + 33, cy - 7, TRgb(255, 165, 130), 0, EFalse, EFalse);

    int effDay = ComputeEffectiveIsDay(wd);
    // Localized weather condition text
    DrawUtf8(gc, med, WmoDescriptionVi(wd.wmoCode, effDay, Lang()), cx, cy + 23, TRgb(215, 238, 255), 112, EFalse, ETrue);

    // Large Current Temperature inside ring bottom
    sprintf(buf, "%.1f\xc2\xb0" "C", wd.temp);
    DrawUtf8(gc, big, buf, cx, cy + 49, TRgb(255, 255, 255), 0, EFalse, ETrue);

    // Sunrise & Sunset cleanly below the large ring
    DrawUtf8(gc, med, wd.sunrise, 30, 187, TRgb(255, 224, 102), 0, EFalse, EFalse);
    DrawUtf8(gc, tiny, USTR("Sunrise", "الشروق"), 10, 202, TRgb(180, 208, 235), 0, EFalse, EFalse);

    DrawUtf8(gc, med, wd.sunset, 103, 187, TRgb(255, 164, 88), 0, EFalse, EFalse);
    DrawUtf8(gc, tiny, USTR("Sunset", "الغروب"), 82, 202, TRgb(180, 208, 235), 0, EFalse, EFalse);

    // Lunar phase + illumination % (no truncation - always displays full '%'!)
    sprintf(buf, "%s %d%%", MoonPhaseVi(wd.moonPhaseId, Lang()), wd.moonIllumPct);
    DrawUtf8(gc, tiny, buf, 24, CenterBaseline(211, 24, tiny), TRgb(238, 234, 204), 0, EFalse, EFalse);

    // Right Translucent Metrics Card (10 rows x 21px, every line vertically centered between divider lines!)
    if (c.width >= 280) {
        int cardX = 151;
        int cardY = 25;
        int cardH = c.height - cardY - 3;
        int rowH = (cardH - 2) / 10;
        int lx = cardX + 6;
        int rx = c.width - 8;
        TRgb lblCol(175, 206, 236);
        TRgb valCol(255, 255, 255);

        #define ROW_Y(r) CenterBaseline(cardY + 1 + (r) * rowH, rowH, tiny)

        // Row 0: Feels like
        DrawUtf8(gc, tiny, USTR("Feels like:", "الشعور:"), lx, ROW_Y(0), lblCol);
        sprintf(buf, "%.1f\xc2\xb0" "C", wd.feelsLike);
        DrawUtf8(gc, tiny, buf, rx, ROW_Y(0), valCol, 0, ETrue);

        // Row 1: High / Low
        DrawUtf8(gc, tiny, USTR("High / Low:", "عظمى/صغرى:"), lx, ROW_Y(1), lblCol);
        sprintf(buf, "%.1f\xc2\xb0/%.1f\xc2\xb0", wd.todayMax, wd.todayMin);
        DrawUtf8(gc, tiny, buf, rx, ROW_Y(1), TRgb(255, 220, 170), 0, ETrue);

        // Row 2: Rain probability (%)
        DrawUtf8(gc, tiny, USTR("Rain chance:", "احتمال مطر:"), lx, ROW_Y(2), lblCol);
        sprintf(buf, "%d%%", wd.rainProb);
        DrawUtf8(gc, tiny, buf, rx, ROW_Y(2), TRgb(115, 212, 255), 0, ETrue);

        // Row 3: Precipitation (mm)
        DrawUtf8(gc, tiny, USTR("Rain:", "الأمطار:"), lx, ROW_Y(3), lblCol);
        sprintf(buf, "%.1f mm", wd.precip);
        DrawUtf8(gc, tiny, buf, rx, ROW_Y(3), valCol, 0, ETrue);

        // Row 4: Humidity (%)
        DrawUtf8(gc, tiny, USTR("Humidity:", "الرطوبة:"), lx, ROW_Y(4), lblCol);
        sprintf(buf, "%d%%", wd.humidity);
        DrawUtf8(gc, tiny, buf, rx, ROW_Y(4), valCol, 0, ETrue);

        // Row 5: UV Index (color-coded!)
        DrawUtf8(gc, tiny, USTR("UV Index:", "مؤشر UV:"), lx, ROW_Y(5), lblCol);
        double showUv = effDay ? wd.uvIndex : wd.uvMax;
        if (effDay) sprintf(buf, "%.1f (%s)", showUv, UvLevelVi(showUv, Lang()));
        else        sprintf(buf, "0 / Max %.1f", wd.uvMax);
        TRgb uvCol(120, 235, 140);
        if (showUv >= 8.0) uvCol = TRgb(255, 105, 95);
        else if (showUv >= 6.0) uvCol = TRgb(255, 175, 75);
        else if (showUv >= 3.0) uvCol = TRgb(255, 230, 95);
        DrawUtf8(gc, tiny, buf, rx, ROW_Y(5), uvCol, 0, ETrue);

        // Row 6: Wind speed (km/h)
        DrawUtf8(gc, tiny, USTR("Wind speed:", "سرعة الرياح:"), lx, ROW_Y(6), lblCol);
        sprintf(buf, "%.1f km/h", wd.windKmh);
        DrawUtf8(gc, tiny, buf, rx, ROW_Y(6), valCol, 0, ETrue);

        // Row 7: Wind direction (deg)
        DrawUtf8(gc, tiny, USTR("Wind dir:", "اتجاه الرياح:"), lx, ROW_Y(7), lblCol);
        sprintf(buf, "%d\xc2\xb0 (%s)", wd.windDirDeg, WindDirVi(wd.windDirDeg, Lang()));
        DrawUtf8(gc, tiny, buf, rx, ROW_Y(7), valCol, 0, ETrue);

        // Row 8: Cloud cover (%)
        DrawUtf8(gc, tiny, USTR("Cloud cover:", "الغيوم:"), lx, ROW_Y(8), lblCol);
        sprintf(buf, "%d%%", wd.cloudCover);
        DrawUtf8(gc, tiny, buf, rx, ROW_Y(8), valCol, 0, ETrue);

        // Row 9: Station + Update HH:MM
        DrawUtf8(gc, tiny, USTR("Station:", "المحطة:"), lx, ROW_Y(9), lblCol);
        char updHm[8];
        strncpy(updHm, iAppUi.Store().iLastUpdateStr, 5);
        updHm[5] = 0;
        sprintf(buf, "%s (%s)", wd.stationName, updHm);
        DrawUtf8(gc, tiny, buf, rx, ROW_Y(9), TRgb(190, 228, 255), 118, ETrue);

        #undef ROW_Y
    }
}

void CThoiTietView::RenderHourlyTab(PixelCanvas& c, CFbsBitGc& gc) const {
    const CFont* tiny = CEikonEnv::Static()->AnnotationFont();
    if (!tiny) tiny = CEikonEnv::Static()->DenseFont();
    const WeatherData& wd = iAppUi.Weather();
    if (!wd.valid || wd.hourlyCount <= 0) {
        DrawUtf8(gc, tiny, USTR("No hourly forecast data yet", "لا توجد بيانات ساعية بعد"), c.width / 2, 120, TRgb(220, 235, 255), 0, EFalse, ETrue);
        return;
    }

    int chartX = 4, chartY = 25, chartW = c.width - 8;
    int cols = 6;
    int startIdx = iHourScroll;
    if (startIdx + cols > wd.hourlyCount) startIdx = wd.hourlyCount - cols;
    if (startIdx < 0) startIdx = 0;
    int show = wd.hourlyCount - startIdx;
    if (show > cols) show = cols;
    int colW = (chartW - 8) / cols;

    char buf[64];
    for (int i = 0; i < show; ++i) {
        const HourlyPoint& hp = wd.hourly[startIdx + i];
        int cx = chartX + 4 + i * colW + colW / 2;
        sprintf(buf, "%02d:00", hp.hour);
        DrawUtf8(gc, tiny, buf, cx, chartY + 14, TRgb(230, 240, 255), 0, EFalse, ETrue);
        sprintf(buf, "%d%%", hp.rainProb);
        DrawUtf8(gc, tiny, buf, cx + 5, chartY + 57, TRgb(155, 220, 255), 0, EFalse, ETrue);
        sprintf(buf, "%.0f\xc2\xb0", hp.temp);
        DrawUtf8(gc, tiny, buf, cx, chartY + 72, TRgb(135, 245, 165), 0, EFalse, ETrue);
    }

    // Bottom scrollable detailed hourly rows (5 rows, vertically centered!)
    int listX = 4, listY = 124, listH = c.height - listY - 4;
    int visRows = 5;
    int rowStart = iHourScroll - 1;
    if (rowStart < 0) rowStart = 0;
    if (rowStart + visRows > wd.hourlyCount) rowStart = wd.hourlyCount - visRows;
    if (rowStart < 0) rowStart = 0;
    int rowH = (listH - 4) / visRows;

    for (int r = 0; r < visRows && rowStart + r < wd.hourlyCount; ++r) {
        const HourlyPoint& hp = wd.hourly[rowStart + r];
        int ty = CenterBaseline(listY + 2 + r * rowH, rowH, tiny);
        sprintf(buf, "%02d:00 %02d/%02d", hp.hour, hp.day, hp.month);
        DrawUtf8(gc, tiny, buf, listX + 7, ty, TRgb(225, 238, 255));

        sprintf(buf, "%.1f\xc2\xb0", hp.temp);
        DrawUtf8(gc, tiny, buf, listX + 94, ty, TRgb(255, 255, 255));

        sprintf(buf, USTR("Rain %d%%", "مطر %d%%"), hp.rainProb);
        DrawUtf8(gc, tiny, buf, listX + 138, ty, TRgb(120, 212, 255));

        sprintf(buf, "%.0fkm/h", hp.windKmh);
        DrawUtf8(gc, tiny, buf, listX + 206, ty, TRgb(215, 228, 245));

        sprintf(buf, "%d%% UV%.0f", hp.humidity, hp.uv);
        DrawUtf8(gc, tiny, buf, c.width - 10, ty, TRgb(245, 230, 165), 0, ETrue);
    }
}

void CThoiTietView::RenderDailyTab(PixelCanvas& c, CFbsBitGc& gc) const {
    const CFont* tiny = CEikonEnv::Static()->AnnotationFont();
    if (!tiny) tiny = CEikonEnv::Static()->DenseFont();
    const WeatherData& wd = iAppUi.Weather();
    if (!wd.valid || wd.dailyCount <= 0) {
        DrawUtf8(gc, tiny, USTR("No 10-day forecast data yet", "لا توجد بيانات 10 أيام بعد"), c.width / 2, 120, TRgb(220, 235, 255), 0, EFalse, ETrue);
        return;
    }

    int tblX = 4, tblY = 25, tblH = 172;
    int vis = 7;
    int start = iDayScroll - 3;
    if (start < 0) start = 0;
    if (start + vis > wd.dailyCount) start = wd.dailyCount - vis;
    if (start < 0) start = 0;
    int rowH = (tblH - 4) / vis;

    char buf[96];
    for (int r = 0; r < vis && start + r < wd.dailyCount; ++r) {
        int idx = start + r;
        const DailyPoint& dp = wd.daily[idx];
        int ty = CenterBaseline(tblY + 2 + r * rowH, rowH, tiny);

        if (idx == 0) strcpy(buf, USTR("Today", "اليوم"));
        else sprintf(buf, "%s %02d/%02d", WeekdayVi(dp.weekday, Lang()), dp.day, dp.month);
        DrawUtf8(gc, tiny, buf, tblX + 7, ty, TRgb(255, 255, 255));

        sprintf(buf, "%.0f\xc2\xb0", dp.tempMin);
        DrawUtf8(gc, tiny, buf, 127, ty, TRgb(140, 215, 255), 0, ETrue);

        sprintf(buf, "%.0f\xc2\xb0", dp.tempMax);
        DrawUtf8(gc, tiny, buf, 185, ty, TRgb(255, 195, 140));

        sprintf(buf, "%d%%", dp.rainProbMax);
        DrawUtf8(gc, tiny, buf, 230, ty, TRgb(125, 215, 255));

        sprintf(buf, "%.0fkm/h", dp.windKmhMax);
        DrawUtf8(gc, tiny, buf, c.width - 10, ty, TRgb(215, 228, 244), 0, ETrue);
    }

    // Bottom detail strip for selected day (y = 201..236)
    int sel = iDayScroll;
    if (sel < 0) sel = 0;
    if (sel >= wd.dailyCount) sel = wd.dailyCount - 1;
    const DailyPoint& sd = wd.daily[sel];
    int detY = 201;

    sprintf(buf, USTR("%s  |  Rain: %.1fmm  |  UV: %.1f", "%s  |  مطر: %.1fmm  |  UV: %.1f"),
            WmoDescriptionVi(sd.wmo, 1, Lang()), sd.precipSum, sd.uvMax);
    DrawUtf8(gc, tiny, buf, 10, CenterBaseline(detY + 1, 17, tiny), TRgb(255, 240, 195), c.width - 20);

    sprintf(buf, USTR("Sunrise %s  |  Sunset %s  |  Wind %d\xc2\xb0(%s)", "الشروق %s  |  الغروب %s  |  الرياح %d\xc2\xb0(%s)"),
            sd.sunrise, sd.sunset, sd.windDirDom, WindDirVi(sd.windDirDom, Lang()));
    DrawUtf8(gc, tiny, buf, 10, CenterBaseline(detY + 18, 17, tiny), TRgb(190, 220, 248), c.width - 20);
}

void CThoiTietView::RenderBanner(PixelCanvas& c, CFbsBitGc& gc) const {
    const CFont* tiny = CEikonEnv::Static()->DenseFont();
    if (!tiny || iBannerText.Length() == 0) return;
    if (ContainsArabicChars(iBannerText)) {
        TBidiText* bidi = NULL;
        TRAPD(be, bidi = TBidiText::NewL(iBannerText, 1));
        if (be == KErrNone && bidi) {
            bidi->WrapText(c.width - 40, *tiny);
            if (bidi->NumberOfLinesInDisplayText() > 0) {
                TInt tw = 0;
                bidi->LineOfDisplayText(0, tw);
                gc.UseFont(tiny);
                gc.SetBrushStyle(CGraphicsContext::ENullBrush);
                gc.SetPenColor(TRgb(255, 255, 255));
                bidi->DrawText(gc, TPoint((c.width - tw) / 2, c.height - 10), 0, CGraphicsContext::ELeft);
                gc.DiscardFont();
                delete bidi;
                return;
            }
            delete bidi;
        }
    }
    TInt tw = tiny->TextWidthInPixels(iBannerText);
    gc.UseFont(tiny);
    gc.SetBrushStyle(CGraphicsContext::ENullBrush);
    gc.SetPenColor(TRgb(255, 255, 255));
    gc.DrawText(iBannerText, TPoint((c.width - tw) / 2, c.height - 10));
    gc.DiscardFont();
}

// ---- CThoiTietAppUi ----
CThoiTietAppUi::CThoiTietAppUi()
    : iView(NULL), iNet(NULL), iStore(NULL), iWeather(NULL),
      iAutoTimer(NULL), iCalendar(NULL), iSilentUpdate(EFalse), iStartedAtBoot(EFalse) {
    iLastSearchQuery[0] = 0;
}

void CThoiTietAppUi::ConstructL() {
    BaseConstructL(CAknAppUi::EAknEnableSkin);

    // Always hide from Fast Swap Window (long-press Home task switcher)!
    HideApplicationFromFSW(ETrue);

    // Fullscreen 320x240: hide BOTH top status pane and bottom CBA softkey bar!
    CEikStatusPane* sp = StatusPane();
    if (sp) sp->MakeVisible(EFalse);
    CEikButtonGroupContainer* cba = Cba();
    if (cba) cba->MakeVisible(EFalse);

    iStore = new (ELeave) CWeatherStore();
    iStore->LoadSettings();
    iWeather = new (ELeave) WeatherData();
    iWeather->Reset();

    // Load cached weather immediately so UI opens with real weather right away!
    ByteBuf cached;
    if (iStore->LoadCachedJson(cached) && cached.data && cached.len > 32) {
        const SavedCity& c = iStore->ActiveCity();
        ParseOpenMeteoForecastV4((const char*)cached.data, cached.len,
                                 c.name, c.country, c.lat, c.lon, *iWeather);
    }

    iNet = CWeatherNetClient::NewL(*this);
    iNet->SetIapId(iStore->iIapId);
    iNet->SetLang(iStore->iLang);
    iAutoTimer = CAutoUpdateTimer::NewL(*this);
    iCalendar = CWeatherCalendar::NewL();

    TRect viewRect = ClientRect();
    if (viewRect.Width() <= 0 || viewRect.Height() <= 0) viewRect = ApplicationRect();
    iView = CThoiTietView::NewL(viewRect, *this);
    AddToStackL(iView);

    // Detect if launched automatically at phone boot (within first 90s of uptime)
    if (User::NTickCount() < 90000) {
        iStartedAtBoot = ETrue;
        HideToBackground();
        // Wait 25 seconds for SIM / Wi-Fi / 3G radio to initialize after boot
        iAutoTimer->ScheduleInitialMs(25000);
    } else {
        // Normal user launch -> check freshness right after first paint
        iAutoTimer->ScheduleInitialMs(250);
    }
}

TBool CThoiTietAppUi::ProcessCommandParametersL(CApaCommandLine& aCommandLine) {
    if (aCommandLine.Command() == EApaCommandBackground) {
        iStartedAtBoot = ETrue;
        HideToBackground();
        if (iAutoTimer) iAutoTimer->ScheduleInitialMs(25000);
    }
    return CAknAppUi::ProcessCommandParametersL(aCommandLine);
}

void CThoiTietAppUi::HandleForegroundEventL(TBool aForeground) {
    CAknAppUi::HandleForegroundEventL(aForeground);
    // Keep hidden from Home long-press task switcher at all times
    HideApplicationFromFSW(ETrue);
    if (aForeground) {
        iStartedAtBoot = EFalse;
        CEikButtonGroupContainer* cba = Cba();
        if (cba) cba->MakeVisible(EFalse);
        if (iView) iView->MarkDirtyAndRedraw();
    }
}

void CThoiTietAppUi::HideToBackground() {
    HideApplicationFromFSW(ETrue);
    TApaTask task(iEikonEnv->WsSession());
    task.SetWgId(iEikonEnv->RootWin().Identifier());
    task.SendToBackground();
}

void CThoiTietAppUi::OnInitialTimerTick() {
    TBool needFresh = !iWeather->valid;
    if (!needFresh && iStore->iAutoUpdateMins > 0 && iStore->iLastUpdateUtcUs > 0) {
        TTime now;
        now.UniversalTime();
        TInt64 diffUs = now.Int64() - iStore->iLastUpdateUtcUs;
        TInt64 limitUs = (TInt64)iStore->iAutoUpdateMins * 60 * 1000000;
        if (diffUs >= limitUs || diffUs < 0) needFresh = ETrue;
    }
    if (needFresh) {
        RequestForecastUpdate(iStartedAtBoot);
    } else {
        RescheduleAutoUpdate();
    }
}

CThoiTietAppUi::~CThoiTietAppUi() {
    delete iCalendar;
    if (iAutoTimer) {
        iAutoTimer->Cancel();
        delete iAutoTimer;
    }
    if (iNet) {
        iNet->CancelRequest();
        delete iNet;
    }
    if (iView) {
        RemoveFromStack(iView);
        delete iView;
    }
    if (iStore) {
        iStore->SaveSettings();
        delete iStore;
    }
    delete iWeather;
}

void CThoiTietAppUi::HandleResourceChangeL(TInt aType) {
    CAknAppUi::HandleResourceChangeL(aType);
    if (aType == KEikDynamicLayoutVariantSwitch && iView) {
        CEikButtonGroupContainer* cba = Cba();
        if (cba) cba->MakeVisible(EFalse);
        iView->SetExtentToWholeScreen();
        iView->MarkDirtyAndRedraw();
    }
}

void CThoiTietAppUi::OpenOptionsMenuL() {
    CEikMenuBar* mb = iEikonEnv->AppUiFactory()->MenuBar();
    if (mb) mb->TryDisplayMenuBarL();
}

void CThoiTietAppUi::SetBusySoftkeysL(TBool /*aBusy*/) {
    // Fullscreen 320x240: keep bottom CBA hidden; Left/Right softkeys handled cleanly in OfferKeyEventL!
    CEikButtonGroupContainer* cba = Cba();
    if (cba) cba->MakeVisible(EFalse);
}

void CThoiTietAppUi::RescheduleAutoUpdate() {
    if (!iAutoTimer || !iStore) return;
    if (iStore->iAutoUpdateMins > 0) {
        iAutoTimer->ScheduleMinutes(iStore->iAutoUpdateMins);
    } else {
        iAutoTimer->Cancel();
    }
}

void CThoiTietAppUi::OnAutoUpdateTick() {
    if (!IsBusy()) {
        RequestForecastUpdate(ETrue);
    }
    RescheduleAutoUpdate();
}

void CThoiTietAppUi::RequestForecastUpdate(TBool aSilent) {
    if (!iNet || !iStore) return;
    iSilentUpdate = aSilent;
    const SavedCity& c = iStore->ActiveCity();
    ByteBuf path;
    if (!BuildForecastPathV4(c.lat, c.lon, path) || !path.data) return;

    if (!aSilent) {
        TRAP_IGNORE(SetBusySoftkeysL(ETrue));
        if (iView) iView->SetStatusBanner(LSTR("Updating weather...", "\x062C\x0627\x0631\x064A \x062A\x062D\x062F\x064A\x062B \x0627\x0644\x0637\x0642\x0633..."), ETrue);
    }
    iNet->SetIapId(iStore->iIapId);
    iNet->StartGet(EReqForecast, "api.open-meteo.com", (const char*)path.data, aSilent);
}

void CThoiTietAppUi::OnNetProgress(const TDesC& aStatusText) {
    if (!iSilentUpdate && iView) {
        iView->SetStatusBanner(aStatusText, ETrue);
    }
}

void CThoiTietAppUi::OnNetComplete(TWeatherReqType aType, TInt aErr, TInt aHttpStatus,
                                   const uint8_t* aBody, TInt aBodyLen) {
    TBool wasSilent = iSilentUpdate;
    iSilentUpdate = EFalse;
    TRAP_IGNORE(SetBusySoftkeysL(EFalse));
    if (iView) iView->SetStatusBanner(_L(""), EFalse);

    // Persist newly chosen IAP ID so future updates connect smoothly
    if (iNet && iStore && iNet->IapId() > 0 && iNet->IapId() != iStore->iIapId) {
        iStore->iIapId = iNet->IapId();
        iStore->SaveSettings();
    }

    if (aType == EReqForecast) {
        if (aErr == KErrNone && aBody && aBodyLen > 32) {
            const SavedCity& c = iStore->ActiveCity();
            if (ParseOpenMeteoForecastV4((const char*)aBody, (size_t)aBodyLen,
                                         c.name, c.country, c.lat, c.lon, *iWeather)) {
                // Save exact local phone update timestamp!
                TTime nowUtc, nowHome;
                nowUtc.UniversalTime();
                nowHome.HomeTime();
                TDateTime dt = nowHome.DateTime();
                iStore->iLastUpdateUtcUs = nowUtc.Int64();
                sprintf(iStore->iLastUpdateStr, "%02d:%02d %02d/%02d",
                        dt.Hour(), dt.Minute(), dt.Day() + 1, (int)dt.Month() + 1);
                iStore->SaveCachedJson(aBody, aBodyLen);
                iStore->SaveSettings();
                if (iCalendar && iStore->iCalendarNoteOn) {
                    iCalendar->SyncWeatherNote(*iWeather, iStore->iLastUpdateStr, ComputeEffectiveIsDay(*iWeather), Lang());
                }
                if (iView) iView->MarkDirtyAndRedraw();
                RescheduleAutoUpdate();
                return;
            }
            aErr = KErrCorrupt;
        }
        if (!wasSilent && aErr != KErrCancel) {
            TBuf<96> msg;
            if (aHttpStatus > 0) {
                msg.Format(LSTR("Server error (HTTP %d)", "\x062E\x0637\x0623 \x0627\x0644\x062E\x0627\x062F\x0645 (HTTP %d)"), aHttpStatus);
            } else {
                msg.Format(LSTR("Failed to load data (%d)", "\x0641\x0634\x0644 \x062A\x062D\x0645\x064A\x0644 \x0627\x0644\x0628\x064A\x0627\x0646\x0627\x062A (%d)"), aErr);
            }
            TRAP_IGNORE(ShowInfoNoteL(msg));
        }
        if (iView) iView->MarkDirtyAndRedraw();
        return;
    }

    if (aType == EReqGeoSearch) {
        GeoPlace places[12];
        int count = 0;
        if (aErr == KErrNone && aBody && aBodyLen > 10) {
            count = ParseOpenMeteoGeoV4((const char*)aBody, (size_t)aBodyLen, places, 10);
        }
        // Fallback to offline city.d01 if online geocoding returned 0 or failed
        if (count == 0 && iLastSearchQuery[0]) {
            ByteBuf db;
            if (iStore->LoadOfflineCityDb(db) && db.data && db.len > 0) {
                count = SearchOfflineCityD01(db.data, db.len, iLastSearchQuery, places, 10);
            }
        }
        if (count > 0) {
            TRAP_IGNORE(ShowSearchResultsL(places, count));
        } else if (aErr != KErrCancel) {
            TRAP_IGNORE(ShowInfoNoteL(LSTR("Location not found!", "\x0644\x0645 \x064A\x062A\x0645 \x0627\x0644\x0639\x062B\x0648\x0631 \x0639\x0644\x0649 \x0627\x0644\x0645\x062F\x064A\x0646\x0629!")));
        }
    }
}

static void SetMenuItemTextSafeL(CEikMenuPane* aPane, TInt aCmd, const TDesC& aTxt) {
    TInt pos = 0;
    if (aPane && aPane->MenuItemExists(aCmd, pos)) {
        aPane->SetItemTextL(aCmd, aTxt);
    }
}

void CThoiTietAppUi::DynInitMenuPaneL(TInt aResourceId, CEikMenuPane* aMenuPane) {
    CAknAppUi::DynInitMenuPaneL(aResourceId, aMenuPane);
    if (aResourceId == R_TT_MENU && aMenuPane) {
        if (IsArabic()) {
            SetMenuItemTextSafeL(aMenuPane, ECmdUpdateNow,     _L("\x062A\x062D\x062F\x064A\x062B \x0627\x0644\x0622\x0646"));
            SetMenuItemTextSafeL(aMenuPane, ECmdSearchCity,    _L("\x0628\x062D\x062B \x0639\x0646 \x0645\x062F\x064A\x0646\x0629"));
            SetMenuItemTextSafeL(aMenuPane, ECmdSavedCities,   _L("\x0627\x0644\x0645\x062F\x0646 \x0627\x0644\x0645\x062D\x0641\x0648\x0638\x0629"));
            SetMenuItemTextSafeL(aMenuPane, ECmdDeleteCity,    _L("\x062D\x0630\x0641 \x0645\x062F\x0646 \x0642\x062F\x064A\x0645\x0629"));
            SetMenuItemTextSafeL(aMenuPane, ECmdCalendarNote,  _L("\x0645\x0644\x0627\x062D\x0638\x0629 \x0627\x0644\x062A\x0642\x0648\x064A\x0645"));
            SetMenuItemTextSafeL(aMenuPane, ECmdAutoUpdate,    _L("\x062A\x062D\x062F\x064A\x062B \x062A\x0644\x0642\x0627\x0626\x064A"));
            SetMenuItemTextSafeL(aMenuPane, ECmdSelectIap,     _L("\x0646\x0642\x0637\x0629 \x0627\x0644\x0648\x0635\x0648\x0644"));
            SetMenuItemTextSafeL(aMenuPane, ECmdLanguage,      _L("\x0627\x0644\x0644\x063A\x0629 (English)"));
            SetMenuItemTextSafeL(aMenuPane, ECmdClearOldCache, _L("\x0645\x0633\x062D \x0627\x0644\x0628\x064A\x0627\x0646\x0627\x062A"));
            SetMenuItemTextSafeL(aMenuPane, ECmdAbout,         _L("\x062D\x0648\x0644 \x0627\x0644\x062A\x0637\x0628\x064A\x0642"));
            SetMenuItemTextSafeL(aMenuPane, ECmdRealExit,      _L("\x062E\x0631\x0648\x062C \x0646\x0647\x0627\x0626\x064A"));
        } else {
            SetMenuItemTextSafeL(aMenuPane, ECmdUpdateNow,     _L("Update now"));
            SetMenuItemTextSafeL(aMenuPane, ECmdSearchCity,    _L("Search city"));
            SetMenuItemTextSafeL(aMenuPane, ECmdSavedCities,   _L("Saved cities"));
            SetMenuItemTextSafeL(aMenuPane, ECmdDeleteCity,    _L("Delete cities"));
            SetMenuItemTextSafeL(aMenuPane, ECmdCalendarNote,  _L("Calendar note (Home)"));
            SetMenuItemTextSafeL(aMenuPane, ECmdAutoUpdate,    _L("Auto update"));
            SetMenuItemTextSafeL(aMenuPane, ECmdSelectIap,     _L("Access point (IAP)"));
            SetMenuItemTextSafeL(aMenuPane, ECmdLanguage,      _L("Language (\x0627\x0644\x0639\x0631\x0628\x064A\x0629)"));
            SetMenuItemTextSafeL(aMenuPane, ECmdClearOldCache, _L("Clear old data"));
            SetMenuItemTextSafeL(aMenuPane, ECmdAbout,         _L("About"));
            SetMenuItemTextSafeL(aMenuPane, ECmdRealExit,      _L("Exit app"));
        }
    }
}

void CThoiTietAppUi::HandleCommandL(TInt aCommand) {
    switch (aCommand) {
        case ECmdRealExit:
        case EEikCmdExit:
            Exit();
            break;
        case EAknSoftkeyExit:
        case EAknCmdExit:
            HideToBackground();
            break;
        case ECmdCancelBusy:
            if (iNet) iNet->CancelRequest();
            SetBusySoftkeysL(EFalse);
            if (iView) iView->SetStatusBanner(_L(""), EFalse);
            break;
        case ECmdUpdateNow:
            RequestForecastUpdate(EFalse);
            break;
        case ECmdSearchCity:
            DoSearchCityL();
            break;
        case ECmdSavedCities:
            DoSavedCitiesL();
            break;
        case ECmdDeleteCity:
            DoDeleteCityL();
            break;
        case ECmdCalendarNote:
            DoCalendarNoteMenuL();
            break;
        case ECmdClearOldCache:
            DoClearOldCacheL();
            break;
        case ECmdAutoUpdate:
            DoAutoUpdateMenuL();
            break;
        case ECmdSelectIap:
            DoSelectIapL();
            break;
        case ECmdLanguage:
            DoLanguageMenuL();
            break;
        case ECmdAbout:
            DoAboutL();
            break;
        default:
            break;
    }
}

void CThoiTietAppUi::DoSearchCityL() {
    TBuf<48> query;
    CAknTextQueryDialog* dlg = CAknTextQueryDialog::NewL(query);
    if (!dlg->ExecuteLD(IsArabic() ? R_TT_SEARCH_DIALOG_AR : R_TT_SEARCH_DIALOG)) return;
    query.Trim();
    if (query.Length() < 2) return;

    char qUtf8[96];
    Ucs2ToUtf8(query.Ptr(), query.Length(), qUtf8, sizeof(qUtf8));
    strncpy(iLastSearchQuery, qUtf8, sizeof(iLastSearchQuery) - 1);
    iLastSearchQuery[sizeof(iLastSearchQuery) - 1] = 0;

    ByteBuf path;
    if (!BuildGeoSearchPathV4(qUtf8, path, Lang()) || !path.data) return;

    iSilentUpdate = EFalse;
    SetBusySoftkeysL(ETrue);
    if (iView) iView->SetStatusBanner(LSTR("Searching city...", "\x062C\x0627\x0631\x064A \x0627\x0644\x0628\x062D\x062B..."), ETrue);
    iNet->SetIapId(iStore->iIapId);
    iNet->StartGet(EReqGeoSearch, "geocoding-api.open-meteo.com", (const char*)path.data);
}

void CThoiTietAppUi::ShowSearchResultsL(const GeoPlace* aPlaces, int aCount) {
    CDesCArrayFlat* items = new (ELeave) CDesCArrayFlat(aCount);
    CleanupStack::PushL(items);
    TBuf<128> line;
    char tmp[128];
    for (int i = 0; i < aCount; ++i) {
        if (aPlaces[i].admin[0] && aPlaces[i].country[0]) {
            sprintf(tmp, "%s, %s, %s", aPlaces[i].name, aPlaces[i].admin, aPlaces[i].country);
        } else if (aPlaces[i].country[0]) {
            sprintf(tmp, "%s, %s", aPlaces[i].name, aPlaces[i].country);
        } else {
            strncpy(tmp, aPlaces[i].name, sizeof(tmp) - 1);
            tmp[sizeof(tmp) - 1] = 0;
        }
        SetUtf8Des(line, tmp);
        items->AppendL(line);
    }

    TInt idx = 0;
    CAknListQueryDialog* dlg = new (ELeave) CAknListQueryDialog(&idx);
    dlg->PrepareLC(R_TT_LIST_QUERY);
    dlg->SetItemTextArray(items);
    dlg->SetOwnershipType(ELbmDoesNotOwnItemArray);
    dlg->SetHeaderTextL(LSTR("Select location", "\x0627\x062E\x062A\x0631 \x0627\x0644\x0645\x062F\x064A\x0646\x0629"));
    if (dlg->RunLD() && idx >= 0 && idx < aCount) {
        iStore->AddOrSelectCity(aPlaces[idx].name, aPlaces[idx].country,
                                aPlaces[idx].lat, aPlaces[idx].lon);
        iStore->SaveSettings();
        RequestForecastUpdate(EFalse);
    }
    CleanupStack::PopAndDestroy(items);
}

void CThoiTietAppUi::DoSavedCitiesL() {
    CDesCArrayFlat* items = new (ELeave) CDesCArrayFlat(iStore->iCityCount + 1);
    CleanupStack::PushL(items);
    TBuf<128> line;
    char tmp[128];
    for (int i = 0; i < iStore->iCityCount; ++i) {
        if (i == iStore->iActiveIdx) sprintf(tmp, "* %s", iStore->iCities[i].name);
        else sprintf(tmp, "  %s", iStore->iCities[i].name);
        SetUtf8Des(line, tmp);
        items->AppendL(line);
    }

    TInt idx = iStore->iActiveIdx;
    CAknListQueryDialog* dlg = new (ELeave) CAknListQueryDialog(&idx);
    dlg->PrepareLC(R_TT_LIST_QUERY);
    dlg->SetItemTextArray(items);
    dlg->SetOwnershipType(ELbmDoesNotOwnItemArray);
    dlg->SetHeaderTextL(LSTR("Saved cities", "\x0627\x0644\x0645\x062F\x0646 \x0627\x0644\x0645\x062D\x0641\x0648\x0638\x0629"));
    if (dlg->RunLD() && idx >= 0 && idx < iStore->iCityCount) {
        iStore->iActiveIdx = idx;
        iStore->SaveSettings();
        RequestForecastUpdate(EFalse);
    }
    CleanupStack::PopAndDestroy(items);
}

// Custom list query that accepts Nokia E72 Backspace/Delete key in addition to OK for fast deletion!
class CDeleteListQueryDialog : public CAknListQueryDialog {
public:
    CDeleteListQueryDialog(TInt* aIndex) : CAknListQueryDialog(aIndex) {}
    TKeyResponse OfferKeyEventL(const TKeyEvent& aKeyEvent, TEventCode aType) {
        if (aType == EEventKey &&
            (aKeyEvent.iCode == EKeyBackspace || aKeyEvent.iCode == EKeyDelete)) {
            TryExitL(EAknSoftkeyOk);
            return EKeyWasConsumed;
        }
        return CAknListQueryDialog::OfferKeyEventL(aKeyEvent, aType);
    }
};

void CThoiTietAppUi::DoDeleteCityL() {
    if (iStore->iCityCount <= 1) {
        ShowInfoNoteL(LSTR("Keep at least 1 city!", "\x064A\x062C\x0628 \x0625\x0628\x0642\x0627\x0621 \x0645\x062F\x064A\x0646\x0629 \x0648\x0627\x062D\x062F\x0629!"));
        return;
    }

    TBool anyDeleted = EFalse;
    TBool activeDeleted = EFalse;
    TInt idx = 0;

    while (iStore->iCityCount > 1) {
        CDesCArrayFlat* items = new (ELeave) CDesCArrayFlat(iStore->iCityCount);
        CleanupStack::PushL(items);
        TBuf<128> line;
        char tmp[128];
        for (int i = 0; i < iStore->iCityCount; ++i) {
            if (i == iStore->iActiveIdx) sprintf(tmp, "* %s", iStore->iCities[i].name);
            else sprintf(tmp, "  %s", iStore->iCities[i].name);
            SetUtf8Des(line, tmp);
            items->AppendL(line);
        }

        if (idx >= iStore->iCityCount) idx = iStore->iCityCount - 1;
        if (idx < 0) idx = 0;

        TInt chosen = idx;
        CDeleteListQueryDialog* dlg = new (ELeave) CDeleteListQueryDialog(&chosen);
        dlg->PrepareLC(R_TT_LIST_QUERY);
        dlg->SetItemTextArray(items);
        dlg->SetOwnershipType(ELbmDoesNotOwnItemArray);
        dlg->SetHeaderTextL(LSTR("Delete city (OK / Del)", "\x062D\x0630\x0641 \x0645\x062F\x064A\x0646\x0629 (OK / \x062D\x0630\x0641)"));
        if (dlg->ListBox() && chosen > 0 && chosen < iStore->iCityCount) {
            dlg->ListBox()->SetCurrentItemIndex(chosen);
        }
        TInt res = dlg->RunLD();
        CleanupStack::PopAndDestroy(items);

        if (!res || chosen < 0 || chosen >= iStore->iCityCount) {
            break; // User pressed Cancel/Back -> done deleting
        }

        if (chosen == iStore->iActiveIdx) activeDeleted = ETrue;
        iStore->RemoveCity(chosen);
        iStore->SaveSettings();
        anyDeleted = ETrue;
        idx = chosen;
    }

    if (anyDeleted) {
        if (iStore->iCityCount <= 1) {
            ShowInfoNoteL(LSTR("Deleted (1 city left)", "\x062A\x0645 \x0627\x0644\x062D\x0630\x0641 (\x0628\x0642\x064A\x062A \x0645\x062F\x064A\x0646\x0629)"));
        }
        if (activeDeleted) {
            RequestForecastUpdate(EFalse);
        } else if (iView) {
            iView->MarkDirtyAndRedraw();
        }
    }
}

void CThoiTietAppUi::DoCalendarNoteMenuL() {
    CDesCArrayFlat* items = new (ELeave) CDesCArrayFlat(2);
    CleanupStack::PushL(items);
    if (iStore->iCalendarNoteOn) {
        items->AppendL(LSTR("* On (sync 10-day Calendar)", "* \x062A\x0634\x063A\x064A\x0644 (\x0645\x0632\x0627\x0645\x0646\x0629 10 \x0623\x064A\x0627\x0645)"));
        items->AppendL(LSTR("  Off & clear Calendar notes", "  \x0625\x064A\x0642\x0627\x0641 \x0648\x0645\x0633\x062D \x0627\x0644\x0645\x0644\x0627\x062D\x0638\x0627\x062A"));
    } else {
        items->AppendL(LSTR("  On (sync 10-day Calendar)", "  \x062A\x0634\x063A\x064A\x0644 (\x0645\x0632\x0627\x0645\x0646\x0629 10 \x0623\x064A\x0627\x0645)"));
        items->AppendL(LSTR("* Off & clear Calendar notes", "* \x0625\x064A\x0642\x0627\x0641 \x0648\x0645\x0633\x062D \x0627\x0644\x0645\x0644\x0627\x062D\x0638\x0627\x062A"));
    }

    TInt idx = iStore->iCalendarNoteOn ? 0 : 1;
    CAknListQueryDialog* dlg = new (ELeave) CAknListQueryDialog(&idx);
    dlg->PrepareLC(R_TT_LIST_QUERY);
    dlg->SetItemTextArray(items);
    dlg->SetOwnershipType(ELbmDoesNotOwnItemArray);
    dlg->SetHeaderTextL(LSTR("Calendar note (Home)", "\x0645\x0644\x0627\x062D\x0638\x0629 \x0627\x0644\x062A\x0642\x0648\x064A\x0645"));
    if (dlg->RunLD()) {
        if (idx == 0) {
            iStore->iCalendarNoteOn = ETrue;
            iStore->SaveSettings();
            if (iCalendar && iWeather && iWeather->valid) {
                iCalendar->SyncWeatherNote(*iWeather, iStore->iLastUpdateStr, ComputeEffectiveIsDay(*iWeather), Lang());
            }
            ShowInfoNoteL(LSTR("Calendar sync enabled", "\x062A\x0645 \x062A\x0641\x0639\x064A\x0644 \x0645\x0632\x0627\x0645\x0646\x0629 \x0627\x0644\x062A\x0642\x0648\x064A\x0645"));
        } else if (idx == 1) {
            iStore->iCalendarNoteOn = EFalse;
            iStore->SaveSettings();
            if (iCalendar) iCalendar->ClearWeatherNotes();
            ShowInfoNoteL(LSTR("Calendar notes cleared", "\x062A\x0645 \x0645\x0633\x062D \x0645\x0644\x0627\x062D\x0638\x0627\x062A \x0627\x0644\x062A\x0642\x0648\x064A\x0645"));
        }
    }
    CleanupStack::PopAndDestroy(items);
}

void CThoiTietAppUi::DoClearOldCacheL() {
    RFs fs;
    if (fs.Connect() == KErrNone) {
        static const TText* const kOldFiles[8] = {
            (const TText*)L"C:\\data\\2000E028\\om_v4_cache.json",
            (const TText*)L"C:\\data\\2000E028\\foreca.dat",
            (const TText*)L"C:\\data\\2000E028\\foreca2.dat",
            (const TText*)L"C:\\data\\2000E028\\images.zip",
            (const TText*)L"C:\\data\\2000E028\\query.dat",
            (const TText*)L"C:\\data\\2000E028\\om_cache.d01",
            (const TText*)L"C:\\data\\2000E028\\foreca_debug.txt",
            (const TText*)L"C:\\data\\2000E028\\update.txt"
        };
        for (int i = 0; i < 8; ++i) {
            fs.Delete(TPtrC(kOldFiles[i]));
        }
        fs.Close();
    }
    if (iCalendar) iCalendar->ClearWeatherNotes();
    iStore->iLastUpdateUtcUs = 0;
    strcpy(iStore->iLastUpdateStr, "--:--");
    iStore->SaveSettings();
    ShowInfoNoteL(LSTR("Old data & notes cleared", "\x062A\x0645 \x0645\x0633\x062D \x0627\x0644\x0628\x064A\x0627\x0646\x0627\x062A \x0627\x0644\x0642\x062F\x064A\x0645\x0629"));
    RequestForecastUpdate(EFalse);
}

void CThoiTietAppUi::DoAutoUpdateMenuL() {
    static const int kMins[7] = { 0, 30, 60, 180, 360, 720, 1440 };
    static const char* const kNamesEn[7] = {
        "Off",
        "Every 30 min",
        "Every 1 hour",
        "Every 3 hours",
        "Every 6 hours",
        "Every 12 hours",
        "Every 24 hours"
    };
    static const char* const kNamesAr[7] = {
        "إيقاف",
        "كل 30 دقيقة",
        "كل ساعة",
        "كل 3 ساعات",
        "كل 6 ساعات",
        "كل 12 ساعة",
        "كل 24 ساعة"
    };
    const char* const* kNames = IsArabic() ? kNamesAr : kNamesEn;

    CDesCArrayFlat* items = new (ELeave) CDesCArrayFlat(7);
    CleanupStack::PushL(items);
    TBuf<64> line;
    TInt curSel = 0;
    for (int i = 0; i < 7; ++i) {
        char tmp[64];
        if (iStore->iAutoUpdateMins == kMins[i]) {
            curSel = i;
            sprintf(tmp, "* %s", kNames[i]);
        } else {
            sprintf(tmp, "  %s", kNames[i]);
        }
        SetUtf8Des(line, tmp);
        items->AppendL(line);
    }

    TInt idx = curSel;
    CAknListQueryDialog* dlg = new (ELeave) CAknListQueryDialog(&idx);
    dlg->PrepareLC(R_TT_LIST_QUERY);
    dlg->SetItemTextArray(items);
    dlg->SetOwnershipType(ELbmDoesNotOwnItemArray);
    dlg->SetHeaderTextL(LSTR("Auto update", "\x062A\x062D\x062F\x064A\x062B \x062A\x0644\x0642\x0627\x0626\x064A"));
    if (dlg->RunLD() && idx >= 0 && idx < 7) {
        iStore->iAutoUpdateMins = kMins[idx];
        iStore->SaveSettings();
        RescheduleAutoUpdate();
        ShowInfoNoteL(LSTR("Auto update saved", "\x062A\x0645 \x062D\x0641\x0638 \x0627\x0644\x062A\x062D\x062F\x064A\x062B \x0627\x0644\x062A\x0644\x0642\x0627\x0626\x064A"));
    }
    CleanupStack::PopAndDestroy(items);
}

void CThoiTietAppUi::DoSelectIapL() {
    RArray<TUint32> iapIds;
    CleanupClosePushL(iapIds);
    CDesCArrayFlat* items = new (ELeave) CDesCArrayFlat(12);
    CleanupStack::PushL(items);

    // Entry 0: always prompt
    iapIds.AppendL(0);
    if (iStore->iIapId == 0) items->AppendL(LSTR("* Always ask", "* \x0627\x0644\x0633\x0624\x0627\x0644 \x062F\x0627\x0626\x0645\x0627"));
    else                     items->AppendL(LSTR("  Always ask", "  \x0627\x0644\x0633\x0624\x0627\x0644 \x062F\x0627\x0626\x0645\x0627"));

    TInt curSel = 0;
    TRAPD(dbErr, {
        CCommsDatabase* db = CCommsDatabase::NewL(EDatabaseTypeIAP);
        CleanupStack::PushL(db);
        CCommsDbTableView* view = db->OpenTableLC(TPtrC(IAP));
        for (TInt r = view->GotoFirstRecord(); r == KErrNone; r = view->GotoNextRecord()) {
            TUint32 id = 0;
            TBuf<64> name;
            TRAPD(e1, view->ReadUintL(TPtrC(COMMDB_ID), id));
            TRAPD(e2, view->ReadTextL(TPtrC(COMMDB_NAME), name));
            if (e1 == KErrNone && e2 == KErrNone && id > 0 && name.Length() > 0) {
                iapIds.AppendL(id);
                TBuf<72> row;
                if (id == iStore->iIapId) {
                    curSel = iapIds.Count() - 1;
                    row.Copy(_L("* "));
                } else {
                    row.Copy(_L("  "));
                }
                row.Append(name);
                items->AppendL(row);
            }
        }
        CleanupStack::PopAndDestroy(view);
        CleanupStack::PopAndDestroy(db);
    });
    (void)dbErr;

    TInt idx = curSel;
    CAknListQueryDialog* dlg = new (ELeave) CAknListQueryDialog(&idx);
    dlg->PrepareLC(R_TT_LIST_QUERY);
    dlg->SetItemTextArray(items);
    dlg->SetOwnershipType(ELbmDoesNotOwnItemArray);
    dlg->SetHeaderTextL(LSTR("Access point (IAP)", "\x0646\x0642\x0637\x0629 \x0627\x0644\x0648\x0635\x0648\x0644"));
    if (dlg->RunLD() && idx >= 0 && idx < iapIds.Count()) {
        TUint32 chosen = iapIds[idx];
        iStore->iIapId = chosen;
        iStore->SaveSettings();
        if (iNet) {
            iNet->ResetConnection();
            iNet->SetIapId(chosen);
        }
        if (chosen > 0) {
            ShowInfoNoteL(LSTR("Access point saved (no prompt)", "\x062A\x0645 \x062D\x0641\x0638 \x0646\x0642\x0637\x0629 \x0627\x0644\x0648\x0635\x0648\x0644"));
        } else {
            ShowInfoNoteL(LSTR("Will ask on next update", "\x0633\x064A\x062A\x0645 \x0627\x0644\x0633\x0624\x0627\x0644 \x0639\x0646\x062F \x0627\x0644\x062A\x062D\x062F\x064A\x062B"));
        }
    }
    CleanupStack::PopAndDestroy(items);
    CleanupStack::PopAndDestroy(&iapIds);
}

void CThoiTietAppUi::DoLanguageMenuL() {
    CDesCArrayFlat* items = new (ELeave) CDesCArrayFlat(2);
    CleanupStack::PushL(items);
    if (iStore->iLang == 1) {
        items->AppendL(_L("  English"));
        items->AppendL(_L("* \x0627\x0644\x0639\x0631\x0628\x064A\x0629 (Arabic)"));
    } else {
        items->AppendL(_L("* English"));
        items->AppendL(_L("  \x0627\x0644\x0639\x0631\x0628\x064A\x0629 (Arabic)"));
    }

    TInt idx = iStore->iLang;
    CAknListQueryDialog* dlg = new (ELeave) CAknListQueryDialog(&idx);
    dlg->PrepareLC(R_TT_LIST_QUERY);
    dlg->SetItemTextArray(items);
    dlg->SetOwnershipType(ELbmDoesNotOwnItemArray);
    dlg->SetHeaderTextL(_L("Language / \x0627\x0644\x0644\x063A\x0629"));
    if (dlg->RunLD() && (idx == 0 || idx == 1)) {
        if (idx != iStore->iLang) {
            iStore->iLang = idx;
            iStore->SaveSettings();
            if (iNet) iNet->SetLang(idx);
            if (iCalendar && iStore->iCalendarNoteOn && iWeather && iWeather->valid) {
                iCalendar->SyncWeatherNote(*iWeather, iStore->iLastUpdateStr, ComputeEffectiveIsDay(*iWeather), idx);
            }
            if (iView) iView->MarkDirtyAndRedraw();
            if (idx == 1) {
                ShowInfoNoteL(_L("\x0627\x0644\x0644\x063A\x0629: \x0627\x0644\x0639\x0631\x0628\x064A\x0629"));
            } else {
                ShowInfoNoteL(_L("Language: English"));
            }
        }
    }
    CleanupStack::PopAndDestroy(items);
}

void CThoiTietAppUi::DoAboutL() {
    CAknMessageQueryDialog* dlg = new (ELeave) CAknMessageQueryDialog();
    dlg->ExecuteLD(IsArabic() ? R_TT_ABOUT_DIALOG_AR : R_TT_ABOUT_DIALOG);
}

void CThoiTietAppUi::ShowInfoNoteL(const TDesC& aMsg) {
    CAknInformationNote* note = new (ELeave) CAknInformationNote(EFalse);
    note->ExecuteLD(aMsg);
}

// ---- Document & Application boilerplate ----
CThoiTietDocument* CThoiTietDocument::NewL(CEikApplication& aApp) {
    return new (ELeave) CThoiTietDocument(aApp);
}
CThoiTietDocument::CThoiTietDocument(CEikApplication& aApp) : CAknDocument(aApp) {}
CEikAppUi* CThoiTietDocument::CreateAppUiL() { return new (ELeave) CThoiTietAppUi(); }

TUid CThoiTietApp::AppDllUid() const { return TUid::Uid(KThoiTietUid); }
CApaDocument* CThoiTietApp::CreateDocumentL() { return CThoiTietDocument::NewL(*this); }

LOCAL_C CApaApplication* NewApplication() { return new CThoiTietApp; }

GLDEF_C TInt E32Main() {
    return EikStart::RunApplication(NewApplication);
}
