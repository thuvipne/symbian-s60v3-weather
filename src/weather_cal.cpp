#include "weather_cal.h"
#include <calentry.h>
#include <caliterator.h>
#include <caltime.h>
#include <stdio.h>
#include <string.h>

_LIT8(KThoiTietOldUid, "THOITIET_E72_WEATHER_NOTE");
_LIT(KThoiTietTag, "[ThoiTiet]");
_LIT(KForecaTag, "//FORECA//");

static void Utf8ToBuf16(TDes16& aOut, const char* aUtf8) {
    aOut.Zero();
    if (!aUtf8) return;
    uint16_t tmp[256];
    int cap = aOut.MaxLength();
    if (cap > 256) cap = 256;
    int n = Utf8ToUcs2(aUtf8, tmp, cap);
    for (int i = 0; i < n; ++i) aOut.Append(tmp[i]);
}

CWeatherCalendar* CWeatherCalendar::NewL() {
    CWeatherCalendar* self = new (ELeave) CWeatherCalendar();
    CleanupStack::PushL(self);
    self->iNotes = new (ELeave) CalDayNote[WeatherData::kMaxDaily];
    CleanupStack::Pop(self);
    return self;
}

CWeatherCalendar::CWeatherCalendar()
    : iSession(NULL), iEntryView(NULL), iAllUids(NULL),
      iBusy(EFalse), iStoreNew(EFalse), iNotes(NULL), iNoteCount(0) {}

CWeatherCalendar::~CWeatherCalendar() {
    FinishAndClose();
    delete[] iNotes;
    iNotes = NULL;
}

void CWeatherCalendar::FinishAndClose() {
    delete iEntryView; iEntryView = NULL;
    delete iSession;   iSession = NULL;
    delete iAllUids;   iAllUids = NULL;
    iBusy = EFalse;
}

void CWeatherCalendar::SyncWeatherNote(const WeatherData& aWeather, const char* aUpdTime, int aEffIsDay, int aLang) {
    if (!aWeather.valid || !iNotes) return;
    FinishAndClose();

    iNoteCount = 0;
    int days = aWeather.dailyCount;
    if (days > WeatherData::kMaxDaily) days = WeatherData::kMaxDaily;

    // Fallback if dailyCount == 0: create 1 note for today
    if (days <= 0) {
        TTime now;
        now.HomeTime();
        TDateTime dt = now.DateTime();
        CalDayNote& n = iNotes[0];
        n.year = dt.Year();
        n.month0 = (TInt)dt.Month();
        n.day0 = dt.Day();
        char sum[320], desc[384];
        if (aLang == 1) {
            sprintf(sum,
                "الحرارة %.0f\xc2\xb0 (%.0f-%.0f\xc2\xb0) %s، مطر %d%% (%.1fmm)، الشعور %.0f\xc2\xb0، رطوبة %d%%، رياح %.0fkm/h %d\xc2\xb0(%s)، غيوم %d%%، UV %.1f - %s",
                aWeather.temp, aWeather.todayMin, aWeather.todayMax,
                WmoDescriptionVi(aWeather.wmoCode, aEffIsDay, 1),
                aWeather.rainProb, aWeather.precip, aWeather.feelsLike, aWeather.humidity,
                aWeather.windKmh, aWeather.windDirDeg, WindDirVi(aWeather.windDirDeg, 1),
                aWeather.cloudCover, aEffIsDay ? aWeather.uvIndex : aWeather.uvMax,
                aWeather.stationName);
            sprintf(desc, "[ThoiTiet] شروق %s - غروب %s | تحديث: %s | %s",
                    aWeather.sunrise, aWeather.sunset, aUpdTime ? aUpdTime : "", aWeather.stationName);
        } else {
            sprintf(sum,
                "Temp %.0f\xc2\xb0 (%.0f-%.0f\xc2\xb0) %s, Rain %d%% (%.1fmm), Feels %.0f\xc2\xb0, Hum %d%%, Wind %.0fkm/h %d\xc2\xb0(%s), Cloud %d%%, UV %.1f - %s",
                aWeather.temp, aWeather.todayMin, aWeather.todayMax,
                WmoDescriptionVi(aWeather.wmoCode, aEffIsDay, 0),
                aWeather.rainProb, aWeather.precip, aWeather.feelsLike, aWeather.humidity,
                aWeather.windKmh, aWeather.windDirDeg, WindDirVi(aWeather.windDirDeg, 0),
                aWeather.cloudCover, aEffIsDay ? aWeather.uvIndex : aWeather.uvMax,
                aWeather.stationName);
            sprintf(desc, "[ThoiTiet] Sunrise %s - Sunset %s | Upd: %s | Station: %s",
                    aWeather.sunrise, aWeather.sunset, aUpdTime ? aUpdTime : "", aWeather.stationName);
        }
        Utf8ToBuf16(n.summary, sum);
        Utf8ToBuf16(n.desc, desc);
        iNoteCount = 1;
    } else {
        for (int i = 0; i < days; ++i) {
            const DailyPoint& dp = aWeather.daily[i];
            if (dp.year < 2000 || dp.month < 1 || dp.month > 12 || dp.day < 1 || dp.day > 31) continue;

            CalDayNote& n = iNotes[iNoteCount];
            n.year = dp.year;
            n.month0 = dp.month - 1; // Symbian TMonth is 0-based
            n.day0 = dp.day - 1;     // Symbian TDateTime day is 0-based

            char sum[320];
            char desc[384];
            if (i == 0) {
                if (aLang == 1) {
                    sprintf(sum,
                        "الحرارة %.0f\xc2\xb0 (%.0f-%.0f\xc2\xb0) %s، مطر %d%% (%.1fmm)، الشعور %.0f\xc2\xb0، رطوبة %d%%، رياح %.0fkm/h %d\xc2\xb0(%s)، غيوم %d%%، UV %.1f، شروق %s-غروب %s - %s",
                        aWeather.temp, aWeather.todayMin, aWeather.todayMax,
                        WmoDescriptionVi(aWeather.wmoCode, aEffIsDay, 1),
                        aWeather.rainProb, aWeather.precip, aWeather.feelsLike, aWeather.humidity,
                        aWeather.windKmh, aWeather.windDirDeg, WindDirVi(aWeather.windDirDeg, 1),
                        aWeather.cloudCover, aEffIsDay ? aWeather.uvIndex : aWeather.uvMax,
                        aWeather.sunrise, aWeather.sunset, aWeather.stationName);
                    sprintf(desc,
                        "[ThoiTiet] اليوم %02d/%02d | الشعور %.1f\xc2\xb0" "C | رطوبة %d%% | غيوم %d%% | رياح %.1fkm/h %d\xc2\xb0(%s) | UV %.1f | شروق %s - غروب %s | تحديث: %s | %s",
                        dp.day, dp.month, aWeather.feelsLike, aWeather.humidity, aWeather.cloudCover,
                        aWeather.windKmh, aWeather.windDirDeg, WindDirVi(aWeather.windDirDeg, 1),
                        aEffIsDay ? aWeather.uvIndex : aWeather.uvMax,
                        aWeather.sunrise, aWeather.sunset, aUpdTime ? aUpdTime : "", aWeather.stationName);
                } else {
                    sprintf(sum,
                        "Temp %.0f\xc2\xb0 (%.0f-%.0f\xc2\xb0) %s, Rain %d%% (%.1fmm), Feels %.0f\xc2\xb0, Hum %d%%, Wind %.0fkm/h %d\xc2\xb0(%s), Cloud %d%%, UV %.1f, SR %s-SS %s - %s",
                        aWeather.temp, aWeather.todayMin, aWeather.todayMax,
                        WmoDescriptionVi(aWeather.wmoCode, aEffIsDay, 0),
                        aWeather.rainProb, aWeather.precip, aWeather.feelsLike, aWeather.humidity,
                        aWeather.windKmh, aWeather.windDirDeg, WindDirVi(aWeather.windDirDeg, 0),
                        aWeather.cloudCover, aEffIsDay ? aWeather.uvIndex : aWeather.uvMax,
                        aWeather.sunrise, aWeather.sunset, aWeather.stationName);
                    sprintf(desc,
                        "[ThoiTiet] Today %02d/%02d | Feels %.1f\xc2\xb0" "C | Hum %d%% | Cloud %d%% | Wind %.1fkm/h %d\xc2\xb0(%s) | UV %.1f | SR %s - SS %s | Upd: %s | %s",
                        dp.day, dp.month, aWeather.feelsLike, aWeather.humidity, aWeather.cloudCover,
                        aWeather.windKmh, aWeather.windDirDeg, WindDirVi(aWeather.windDirDeg, 0),
                        aEffIsDay ? aWeather.uvIndex : aWeather.uvMax,
                        aWeather.sunrise, aWeather.sunset, aUpdTime ? aUpdTime : "", aWeather.stationName);
                }
            } else {
                if (aLang == 1) {
                    sprintf(sum,
                        "الحرارة %.0f-%.0f\xc2\xb0 %s، مطر %d%% (%.1fmm)، رياح %.0fkm/h %d\xc2\xb0(%s)، UV %.1f، شروق %s-غروب %s - %s",
                        dp.tempMin, dp.tempMax, WmoDescriptionVi(dp.wmo, 1, 1),
                        dp.rainProbMax, dp.precipSum, dp.windKmhMax, dp.windDirDom, WindDirVi(dp.windDirDom, 1),
                        dp.uvMax, dp.sunrise, dp.sunset, aWeather.stationName);
                    sprintf(desc,
                        "[ThoiTiet] %s %02d/%02d | صغرى %.1f\xc2\xb0 - عظمى %.1f\xc2\xb0 | مطر %d%% (%.1fmm) | رياح %.1fkm/h %d\xc2\xb0(%s) | UV %.1f | شروق %s - غروب %s | تحديث: %s | %s",
                        WeekdayVi(dp.weekday, 1), dp.day, dp.month, dp.tempMin, dp.tempMax,
                        dp.rainProbMax, dp.precipSum, dp.windKmhMax, dp.windDirDom, WindDirVi(dp.windDirDom, 1),
                        dp.uvMax, dp.sunrise, dp.sunset, aUpdTime ? aUpdTime : "", aWeather.stationName);
                } else {
                    sprintf(sum,
                        "Temp %.0f-%.0f\xc2\xb0 %s, Rain %d%% (%.1fmm), Wind %.0fkm/h %d\xc2\xb0(%s), UV %.1f, SR %s-SS %s - %s",
                        dp.tempMin, dp.tempMax, WmoDescriptionVi(dp.wmo, 1, 0),
                        dp.rainProbMax, dp.precipSum, dp.windKmhMax, dp.windDirDom, WindDirVi(dp.windDirDom, 0),
                        dp.uvMax, dp.sunrise, dp.sunset, aWeather.stationName);
                    sprintf(desc,
                        "[ThoiTiet] %s %02d/%02d | Low %.1f\xc2\xb0 - High %.1f\xc2\xb0 | Rain %d%% (%.1fmm) | Wind %.1fkm/h %d\xc2\xb0(%s) | UV max %.1f | SR %s - SS %s | Upd: %s | %s",
                        WeekdayVi(dp.weekday, 0), dp.day, dp.month, dp.tempMin, dp.tempMax,
                        dp.rainProbMax, dp.precipSum, dp.windKmhMax, dp.windDirDom, WindDirVi(dp.windDirDom, 0),
                        dp.uvMax, dp.sunrise, dp.sunset, aUpdTime ? aUpdTime : "", aWeather.stationName);
                }
            }
            Utf8ToBuf16(n.summary, sum);
            Utf8ToBuf16(n.desc, desc);
            ++iNoteCount;
        }
    }

    TRAPD(err, StartOpL(ETrue));
    if (err != KErrNone) FinishAndClose();
}

void CWeatherCalendar::ClearWeatherNotes() {
    FinishAndClose();
    iNoteCount = 0;
    TRAPD(err, StartOpL(EFalse));
    if (err != KErrNone) FinishAndClose();
}

void CWeatherCalendar::StartOpL(TBool aStoreNew) {
    iStoreNew = aStoreNew;
    iBusy = ETrue;

    iSession = CCalSession::NewL();
    TRAPD(openErr, iSession->OpenL(KNullDesC));
    if (openErr == KErrNotFound) {
        iSession->CreateCalFileL(KNullDesC);
        iSession->OpenL(KNullDesC);
    } else {
        User::LeaveIfError(openErr);
    }

    // Collect ALL existing entry UIDs BEFORE opening CCalEntryView (Symbian CCalIter rule)
    iAllUids = new (ELeave) CDesC8ArrayFlat(32);
    CCalIter* iter = CCalIter::NewL(*iSession);
    CleanupStack::PushL(iter);
    for (TPtrC8 uid(iter->FirstL()); uid.Length() > 0; uid.Set(iter->NextL())) {
        if (iAllUids->Count() < 1024) {
            iAllUids->AppendL(uid);
        }
    }
    CleanupStack::PopAndDestroy(iter);

    iEntryView = CCalEntryView::NewL(*iSession, *this);
}

void CWeatherCalendar::Progress(TInt /*aPercentageCompleted*/) {}

void CWeatherCalendar::Completed(TInt aError) {
    if (aError == KErrNone && iEntryView) {
        TRAP_IGNORE(ExecuteModifyL());
    }
    FinishAndClose();
}

void CWeatherCalendar::ExecuteModifyL() {
    if (!iEntryView) return;

    // 1. Delete ALL previous weather notes across ALL days (old 10-day notes, 9 remaining days,
    //    legacy v4.6 note, and legacy Foreca //FORECA// notes) without touching personal events!
    CDesC8ArrayFlat* toDelete = new (ELeave) CDesC8ArrayFlat(16);
    CleanupStack::PushL(toDelete);

    if (iAllUids) {
        for (TInt i = 0; i < iAllUids->Count(); ++i) {
            TPtrC8 uid = (*iAllUids)[i];
            if (uid.Compare(KThoiTietOldUid) == 0 ||
                uid.FindF(_L8("THOITIET")) != KErrNotFound ||
                uid.FindF(_L8("FORECA")) != KErrNotFound) {
                toDelete->AppendL(uid);
                continue;
            }
            // Also check description/summary for legacy Foreca or ThoiTiet tags
            RPointerArray<CCalEntry> fetched;
            TRAPD(fe, iEntryView->FetchL(uid, fetched));
            if (fe == KErrNone) {
                TBool match = EFalse;
                for (TInt j = 0; j < fetched.Count(); ++j) {
                    CCalEntry* e = fetched[j];
                    if (!e) continue;
                    if (e->DescriptionL().FindF(KThoiTietTag) != KErrNotFound ||
                        e->DescriptionL().FindF(KForecaTag) != KErrNotFound ||
                        e->SummaryL().FindF(KForecaTag) != KErrNotFound) {
                        match = ETrue;
                        break;
                    }
                }
                fetched.ResetAndDestroy();
                if (match) toDelete->AppendL(uid);
            }
        }
    }

    if (toDelete->Count() > 0) {
        TRAP_IGNORE(iEntryView->DeleteL(*toDelete));
    }
    CleanupStack::PopAndDestroy(toDelete);

    // 2. Store fresh 10-day continuous weather notes (Day 0 .. Day 9)!
    if (iStoreNew && iNotes && iNoteCount > 0) {
        RPointerArray<CCalEntry> batch;
        CleanupClosePushL(batch);

        for (TInt i = 0; i < iNoteCount; ++i) {
            const CalDayNote& n = iNotes[i];
            if (n.summary.Length() == 0) continue;

            TBuf8<32> uidTxt;
            uidTxt.Format(_L8("THOITIET_E72_DAY_%d"), i);
            HBufC8* uidBuf = uidTxt.AllocLC();
            CCalEntry* entry = CCalEntry::NewL(CCalEntry::EEvent, uidBuf, CCalEntry::EMethodNone, 0);
            CleanupStack::Pop(uidBuf); // ownership transferred to CCalEntry
            CleanupStack::PushL(entry);

            TDateTime startDt(n.year, (TMonth)n.month0, n.day0, 0, 0, 0, 0);
            TDateTime endDt(n.year, (TMonth)n.month0, n.day0, 23, 59, 0, 0);
            TCalTime calStart, calEnd;
            calStart.SetTimeLocalFloatingL(TTime(startDt));
            calEnd.SetTimeLocalFloatingL(TTime(endDt));
            entry->SetStartAndEndTimeL(calStart, calEnd);
            entry->SetSummaryL(n.summary);
            entry->SetDescriptionL(n.desc);

            batch.AppendL(entry);
            CleanupStack::Pop(entry); // owned by batch below
        }

        if (batch.Count() > 0) {
            TInt numStored = 0;
            TRAP_IGNORE(iEntryView->StoreL(batch, numStored));
        }
        batch.ResetAndDestroy();
        CleanupStack::PopAndDestroy(&batch);
    }
}
