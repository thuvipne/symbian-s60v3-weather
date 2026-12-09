#ifndef WEATHER_APP_H
#define WEATHER_APP_H

#include <aknapp.h>
#include <akndoc.h>
#include <aknappui.h>
#include <coecntrl.h>
#include <fbs.h>
#include <bitdev.h>
#include <bitstd.h>
#include "weather_model.h"
#include "weather_net.h"
#include "weather_cal.h"

const TUint32 KThoiTietUid = 0x2000E028;

class CThoiTietAppUi;

class CAutoUpdateTimer : public CTimer {
public:
    static CAutoUpdateTimer* NewL(CThoiTietAppUi& aAppUi);
    void ScheduleMinutes(TInt aMinutes);
    void ScheduleInitialMs(TInt aMillis);
protected:
    CAutoUpdateTimer(CThoiTietAppUi& aAppUi);
    void RunL();
private:
    CThoiTietAppUi& iAppUi;
    TInt iRemainingMins;
    TBool iIsInitial;
};

class CThoiTietView : public CCoeControl {
public:
    static CThoiTietView* NewL(const TRect& aRect, CThoiTietAppUi& aAppUi);
    ~CThoiTietView();

    void SetTab(TInt aTab);
    TInt Tab() const { return iActiveTab; }
    void SetStatusBanner(const TDesC& aText, TBool aVisible);
    void MarkDirtyAndRedraw();

    TKeyResponse OfferKeyEventL(const TKeyEvent& aKeyEvent, TEventCode aType);

protected:
    void SizeChanged();
    void Draw(const TRect& aRect) const;

private:
    CThoiTietView(CThoiTietAppUi& aAppUi);
    void ConstructL(const TRect& aRect);

    void RecreateBackBufferL(const TSize& aSize);
    void RenderOffscreen() const;
    void RenderHeader(struct PixelCanvas& c, CFbsBitGc& gc) const;
    void RenderTodayTab(struct PixelCanvas& c, CFbsBitGc& gc) const;
    void RenderHourlyTab(struct PixelCanvas& c, CFbsBitGc& gc) const;
    void RenderDailyTab(struct PixelCanvas& c, CFbsBitGc& gc) const;
    void RenderBanner(struct PixelCanvas& c, CFbsBitGc& gc) const;

    void DrawUtf8(CFbsBitGc& gc, const CFont* aFont, const char* aUtf8,
                  TInt aX, TInt aY, TRgb aCol, TInt aMaxW = 0, TBool aRightAlign = EFalse,
                  TBool aCenter = EFalse) const;
    int Lang() const;
    TBool IsArabic() const;

private:
    CThoiTietAppUi& iAppUi;
    mutable CFbsBitmap* iBackBuf;
    mutable CFbsBitmapDevice* iBackDev;
    mutable CFbsBitGc* iBackGc;
    mutable uint32_t* iPixelBuf;
    mutable TInt iPixW;
    mutable TInt iPixH;
    mutable TBool iDirty;

    TInt iActiveTab;     // 0=Today, 1=Hourly, 2=10 Days
    TInt iHourScroll;    // Selected hourly index
    TInt iDayScroll;     // Selected daily index

    TBool iBannerVisible;
    TBuf<96> iBannerText;
};

class CThoiTietAppUi : public CAknAppUi, public MWeatherNetObserver {
public:
    CThoiTietAppUi();
    void ConstructL();
    ~CThoiTietAppUi();

    void HandleCommandL(TInt aCommand);
    void DynInitMenuPaneL(TInt aResourceId, CEikMenuPane* aMenuPane);
    void HandleResourceChangeL(TInt aType);
    void HandleForegroundEventL(TBool aForeground);
    TBool ProcessCommandParametersL(CApaCommandLine& aCommandLine);

    // MWeatherNetObserver
    void OnNetProgress(const TDesC& aStatusText);
    void OnNetComplete(TWeatherReqType aType, TInt aErr, TInt aHttpStatus,
                       const uint8_t* aBody, TInt aBodyLen);

    void RequestForecastUpdate(TBool aSilent);
    void OnAutoUpdateTick();
    void OnInitialTimerTick();
    void OpenOptionsMenuL();
    void HideToBackground();

    const WeatherData& Weather() const { return *iWeather; }
    const CWeatherStore& Store() const { return *iStore; }
    TBool IsBusy() const { return iNet && iNet->IsBusy(); }
    int Lang() const { return iStore ? iStore->iLang : 0; }
    TBool IsArabic() const { return Lang() == 1; }

private:
    void DoSearchCityL();
    void DoSavedCitiesL();
    void DoDeleteCityL();
    void DoCalendarNoteMenuL();
    void DoClearOldCacheL();
    void DoAutoUpdateMenuL();
    void DoSelectIapL();
    void DoLanguageMenuL();
    void DoAboutL();
    void ShowSearchResultsL(const GeoPlace* aPlaces, int aCount);
    void ShowInfoNoteL(const TDesC& aMsg);
    void SetBusySoftkeysL(TBool aBusy);
    void RescheduleAutoUpdate();

private:
    CThoiTietView* iView;
    CWeatherNetClient* iNet;
    CWeatherStore* iStore;
    WeatherData* iWeather;
    CAutoUpdateTimer* iAutoTimer;
    CWeatherCalendar* iCalendar;
    TBool iSilentUpdate;
    TBool iStartedAtBoot;
    char iLastSearchQuery[64];
};

class CThoiTietDocument : public CAknDocument {
public:
    static CThoiTietDocument* NewL(CEikApplication& aApp);
    CEikAppUi* CreateAppUiL();
private:
    CThoiTietDocument(CEikApplication& aApp);
};

class CThoiTietApp : public CAknApplication {
public:
    TUid AppDllUid() const;
protected:
    CApaDocument* CreateDocumentL();
};

#endif // WEATHER_APP_H
