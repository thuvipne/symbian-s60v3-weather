#ifndef WEATHER_CAL_H
#define WEATHER_CAL_H

#include <e32base.h>
#include <calsession.h>
#include <calentryview.h>
#include <calprogresscallback.h>
#include "weather_model.h"

struct CalDayNote {
    TInt year;
    TInt month0; // 0-based TMonth (0=Jan..11=Dec)
    TInt day0;   // 0-based day (0=1st..30=31st)
    TBuf16<224> summary;
    TBuf16<256> desc;
};

// Async Symbian Calendar helper: deletes ALL old weather notes (ThoiTiet 10-day + legacy //FORECA//)
// and writes fresh 10-day continuous weather notes to the E72 Calendar & Home Screen.
class CWeatherCalendar : public CBase, public MCalProgressCallBack {
public:
    static CWeatherCalendar* NewL();
    ~CWeatherCalendar();

    // Sync all 10 days of weather forecast to E72 Calendar (deletes all old notes first).
    void SyncWeatherNote(const WeatherData& aWeather, const char* aUpdTime, int aEffIsDay, int aLang = 0);

    // Delete all weather notes from Calendar without creating new ones.
    void ClearWeatherNotes();

protected:
    void Progress(TInt aPercentageCompleted);
    void Completed(TInt aError);
    TBool NotifyProgress() { return EFalse; }

private:
    CWeatherCalendar();
    void StartOpL(TBool aStoreNew);
    void FinishAndClose();
    void ExecuteModifyL();

private:
    CCalSession* iSession;
    CCalEntryView* iEntryView;
    CDesC8ArrayFlat* iAllUids;

    TBool iBusy;
    TBool iStoreNew;
    CalDayNote* iNotes; // Heap-allocated array of 10 CalDayNote
    TInt iNoteCount;
};

#endif // WEATHER_CAL_H
