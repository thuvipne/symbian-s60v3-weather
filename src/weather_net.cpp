#include "weather_net.h"
#include <commdbconnpref.h>
#include <es_enum.h>
#include <string.h>
#include <stdlib.h>
#include <stdio.h>

// ---- CNetWatchdog ----
CNetWatchdog* CNetWatchdog::NewL(CWeatherNetClient& aOwner) {
    CNetWatchdog* self = new (ELeave) CNetWatchdog(aOwner);
    CleanupStack::PushL(self);
    self->ConstructL();
    CActiveScheduler::Add(self);
    CleanupStack::Pop(self);
    return self;
}

CNetWatchdog::CNetWatchdog(CWeatherNetClient& aOwner)
    : CTimer(EPriorityStandard), iOwner(aOwner) {}

void CNetWatchdog::Arm(TInt aSeconds) {
    Cancel();
    After(TTimeIntervalMicroSeconds32(aSeconds * 1000000));
}

void CNetWatchdog::RunL() {
    if (iStatus == KErrNone) {
        iOwner.OnWatchdogTimeout();
    }
}

// ---- CWeatherNetClient ----
CWeatherNetClient* CWeatherNetClient::NewL(MWeatherNetObserver& aObserver) {
    CWeatherNetClient* self = new (ELeave) CWeatherNetClient(aObserver);
    CleanupStack::PushL(self);
    self->ConstructL();
    CleanupStack::Pop(self);
    return self;
}

CWeatherNetClient::CWeatherNetClient(MWeatherNetObserver& aObserver)
    : CActive(EPriorityStandard),
      iObserver(aObserver),
      iSockServOpen(EFalse),
      iConnOpen(EFalse),
      iResolverOpen(EFalse),
      iSockOpen(EFalse),
      iIapId(0),
      iLang(0),
      iSilent(EFalse),
      iState(EStateIdle),
      iReqType(EReqNone),
      iScratch(NULL),
      iWatchdog(NULL) {
    iHost[0] = 0;
    CActiveScheduler::Add(this);
}

void CWeatherNetClient::ConstructL() {
    iScratch = new (ELeave) CWeatherNetScratch();
    iWatchdog = CNetWatchdog::NewL(*this);
}

CWeatherNetClient::~CWeatherNetClient() {
    Cancel();
    if (iWatchdog) {
        iWatchdog->Cancel();
        delete iWatchdog;
    }
    ClosePerRequestHandles();
    if (iConnOpen) { iConn.Close(); iConnOpen = EFalse; }
    if (iSockServOpen) { iSockServ.Close(); iSockServOpen = EFalse; }
    delete iScratch;
}

void CWeatherNetClient::ClosePerRequestHandles() {
    if (iSockOpen) { iSock.Close(); iSockOpen = EFalse; }
    if (iResolverOpen) { iResolver.Close(); iResolverOpen = EFalse; }
}

void CWeatherNetClient::ResetConnection() {
    CancelRequest();
    if (iConnOpen) { iConn.Close(); iConnOpen = EFalse; }
    iIapId = 0;
}

void CWeatherNetClient::CancelRequest() {
    if (iWatchdog) iWatchdog->Cancel();
    Cancel();
    ClosePerRequestHandles();
    iState = EStateIdle;
    iReqType = EReqNone;
}

void CWeatherNetClient::DoCancel() {
    if (iWatchdog) iWatchdog->Cancel();
    switch (iState) {
        case EStateConnSaved:
        case EStateConnPrompt:
            if (iConnOpen) { iConn.Close(); iConnOpen = EFalse; }
            break;
        case EStateResolving:
            if (iResolverOpen) iResolver.Cancel();
            break;
        case EStateConnecting:
            if (iSockOpen) iSock.CancelConnect();
            break;
        case EStateSending:
            if (iSockOpen) iSock.CancelWrite();
            break;
        case EStateReceiving:
            if (iSockOpen) iSock.CancelRecv();
            break;
        default:
            break;
    }
}

void CWeatherNetClient::OnWatchdogTimeout() {
    Cancel();
    ClosePerRequestHandles();
    if (iState == EStateConnSaved || iState == EStateConnPrompt) {
        if (iConnOpen) { iConn.Close(); iConnOpen = EFalse; }
    }
    Finish(KErrTimedOut, 0);
}

void CWeatherNetClient::StartGet(TWeatherReqType aType, const char* aHost, const char* aPath, TBool aSilent) {
    CancelRequest();
    iReqType = aType;
    iSilent = aSilent;
    strncpy(iHost, aHost ? aHost : "", sizeof(iHost) - 1);
    iHost[sizeof(iHost) - 1] = 0;
    iPath.Clear();
    iPath.AppendStr(aPath ? aPath : "/");
    iRawResp.Clear();
    iBody.Clear();

    if (!iSockServOpen) {
        TInt err = iSockServ.Connect();
        if (err != KErrNone) {
            Finish(err, 0);
            return;
        }
        iSockServOpen = ETrue;
    }

    if (iConnOpen) {
        BeginResolve();
    } else {
        BeginConnect(iIapId == 0);
    }
}

void CWeatherNetClient::BeginConnect(TBool aForcePrompt) {
    if (iConnOpen) { iConn.Close(); iConnOpen = EFalse; }
    TInt err = iConn.Open(iSockServ, KAfInet);
    if (err != KErrNone) err = iConn.Open(iSockServ);
    if (err != KErrNone) {
        Finish(err, 0);
        return;
    }
    iConnOpen = ETrue;

    TCommDbConnPref pref;
    pref.SetDirection(ECommDbConnectionDirectionOutgoing);
    if (!aForcePrompt && iIapId > 0) {
        pref.SetDialogPreference(ECommDbDialogPrefDoNotPrompt);
        pref.SetIapId(iIapId);
        iState = EStateConnSaved;
    } else {
        pref.SetDialogPreference(ECommDbDialogPrefPrompt);
        iState = EStateConnPrompt;
    }

    iObserver.OnNetProgress(iLang == 1 ? _L("\x062C\x0627\x0631\x064A \x0627\x0644\x0627\x062A\x0635\x0627\x0644...") : _L("Connecting..."));
    iConn.Start(pref, iStatus);
    SetActive();
    iWatchdog->Arm(45);
}

void CWeatherNetClient::BeginResolve() {
    ClosePerRequestHandles();
    TInt err = iResolver.Open(iSockServ, KAfInet, KProtocolInetTcp, iConn);
    if (err != KErrNone) {
        // Stale connection -> retry once with connection reopen
        if (iConnOpen) { iConn.Close(); iConnOpen = EFalse; }
        BeginConnect(ETrue);
        return;
    }
    iResolverOpen = ETrue;

    iScratch->iHost16.Zero();
    for (TInt i = 0; iHost[i] && i < 127; ++i) {
        iScratch->iHost16.Append((TUint16)(unsigned char)iHost[i]);
    }
    iState = EStateResolving;
    iObserver.OnNetProgress(iLang == 1 ? _L("\x0627\x0644\x0628\x062D\x062B \x0639\x0646 \x0627\x0644\x062E\x0627\x062F\x0645...") : _L("Resolving host..."));
    iResolver.GetByName(iScratch->iHost16, iScratch->iNameEntry, iStatus);
    SetActive();
    iWatchdog->Arm(20);
}

void CWeatherNetClient::BeginSocketConnect() {
    TInetAddr addr(iScratch->iNameEntry().iAddr);
    addr.SetPort(80);
    if (iResolverOpen) { iResolver.Close(); iResolverOpen = EFalse; }

    TInt err = iSock.Open(iSockServ, KAfInet, KSockStream, KProtocolInetTcp, iConn);
    if (err != KErrNone) {
        Finish(err, 0);
        return;
    }
    iSockOpen = ETrue;

    iState = EStateConnecting;
    iObserver.OnNetProgress(iLang == 1 ? _L("\x0627\x062A\x0635\x0627\x0644 Open-Meteo...") : _L("Connecting Open-Meteo..."));
    iSock.Connect(addr, iStatus);
    SetActive();
    iWatchdog->Arm(20);
}

void CWeatherNetClient::BeginSend() {
    iSendBuf.Clear();
    iSendBuf.AppendStr("GET ");
    if (iPath.data) iSendBuf.Append(iPath.data, iPath.len);
    iSendBuf.AppendStr(" HTTP/1.0\r\nHost: ");
    iSendBuf.AppendStr(iHost);
    iSendBuf.AppendStr("\r\nUser-Agent: ThoiTietE72/4.0\r\nConnection: close\r\n\r\n");
    if (!iSendBuf.data || iSendBuf.len == 0) {
        Finish(KErrNoMemory, 0);
        return;
    }
    iState = EStateSending;
    iObserver.OnNetProgress(iLang == 1 ? _L("\x0625\x0631\x0633\x0627\x0644 \x0627\x0644\x0637\x0644\x0628...") : _L("Sending request..."));
    iSock.Write(TPtrC8(iSendBuf.data, (TInt)iSendBuf.len), iStatus);
    SetActive();
    iWatchdog->Arm(20);
}

void CWeatherNetClient::BeginRecv() {
    iState = EStateReceiving;
    iScratch->iRecvChunk.Zero();
    iSock.RecvOneOrMore(iScratch->iRecvChunk, 0, iStatus, iScratch->iXfrLen);
    SetActive();
    iWatchdog->Arm(25);
}

static TUint32 DetectActiveIapId(RConnection& aConn) {
    TUint32 activeIap = 0;
    // Primary method: GetConnectionInfo (100% reliable on S60v3 FP2 / Nokia E72!)
    TUint count = 0;
    if (aConn.EnumerateConnections(count) == KErrNone && count > 0) {
        for (TUint i = 1; i <= count; ++i) {
            TConnectionInfoBuf info;
            if (aConn.GetConnectionInfo(i, info) == KErrNone && info().iIapId > 0) {
                activeIap = info().iIapId;
                break;
            }
        }
    }
    if (activeIap == 0) {
        aConn.GetIntSetting(_L("IAP\\Id"), activeIap);
    }
    return activeIap;
}

void CWeatherNetClient::RunL() {
    iWatchdog->Cancel();
    TInt err = iStatus.Int();

    switch (iState) {
        case EStateConnSaved:
            if (err == KErrNone || err == KErrAlreadyExists) {
                TUint32 activeIap = DetectActiveIapId(iConn);
                if (activeIap > 0) iIapId = activeIap;
                BeginResolve();
            } else if (err == KErrCancel || iSilent) {
                if (iConnOpen) { iConn.Close(); iConnOpen = EFalse; }
                Finish(err, 0);
            } else {
                // Saved IAP failed on manual refresh -> prompt user to pick another IAP
                BeginConnect(ETrue);
            }
            break;

        case EStateConnPrompt:
            if (err == KErrNone || err == KErrAlreadyExists) {
                TUint32 activeIap = DetectActiveIapId(iConn);
                if (activeIap > 0) iIapId = activeIap;
                BeginResolve();
            } else {
                if (iConnOpen) { iConn.Close(); iConnOpen = EFalse; }
                Finish(err, 0);
            }
            break;

        case EStateResolving:
            if (err != KErrNone) {
                ClosePerRequestHandles();
                Finish(err, 0);
            } else {
                BeginSocketConnect();
            }
            break;

        case EStateConnecting:
            if (err != KErrNone) {
                ClosePerRequestHandles();
                Finish(err, 0);
            } else {
                BeginSend();
            }
            break;

        case EStateSending:
            if (err != KErrNone) {
                ClosePerRequestHandles();
                Finish(err, 0);
            } else {
                iRawResp.Clear();
                iRawResp.Reserve(16384);
                iObserver.OnNetProgress(iLang == 1 ? _L("\x062A\x062D\x0645\x064A\x0644 \x0627\x0644\x0628\x064A\x0627\x0646\x0627\x062A...") : _L("Downloading weather..."));
                BeginRecv();
            }
            break;

        case EStateReceiving:
            if (iScratch->iRecvChunk.Length() > 0) {
                if (!iRawResp.Append(iScratch->iRecvChunk.Ptr(), (size_t)iScratch->iRecvChunk.Length())) {
                    ClosePerRequestHandles();
                    Finish(KErrNoMemory, 0);
                    return;
                }
            }
            if (err == KErrNone && iRawResp.len < 256 * 1024) {
                BeginRecv();
            } else if (err == KErrEof || iRawResp.len > 64) {
                ClosePerRequestHandles();
                int httpStatus = 0;
                if (!ParseHttpResponseV4(iRawResp.data, iRawResp.len, httpStatus, iBody)) {
                    Finish(KErrCorrupt, 0);
                } else if (httpStatus != 200) {
                    Finish(KErrGeneral, httpStatus);
                } else {
                    Finish(KErrNone, httpStatus);
                }
            } else {
                ClosePerRequestHandles();
                Finish(err, 0);
            }
            break;

        default:
            break;
    }
}

TInt CWeatherNetClient::RunError(TInt aError) {
    ClosePerRequestHandles();
    Finish(aError, 0);
    return KErrNone;
}

void CWeatherNetClient::Finish(TInt aErr, TInt aHttpStatus) {
    TWeatherReqType finishedType = iReqType;
    iState = EStateIdle;
    iReqType = EReqNone;
    iObserver.OnNetComplete(finishedType, aErr, aHttpStatus,
                            iBody.data, (TInt)iBody.len);
}

// ---- CWeatherStore ----
static const TText* const KStoreDir   = (const TText*)L"C:\\data\\2000E028\\";
static const TText* const KCfgPath    = (const TText*)L"C:\\data\\2000E028\\om_v4_cfg.txt";
static const TText* const KCachePath  = (const TText*)L"C:\\data\\2000E028\\om_v4_cache.json";

CWeatherStore::CWeatherStore()
    : iCityCount(0), iActiveIdx(0), iAutoUpdateMins(60), iCalendarNoteOn(ETrue), iIapId(0), iLang(0), iLastUpdateUtcUs(0) {
    memset(iCities, 0, sizeof(iCities));
    strcpy(iLastUpdateStr, "--:--");
    // Auto-detect phone language on first launch (Arabic phones -> Arabic; others -> English)
    iLang = (User::Language() == ELangArabic) ? 1 : 0;
    if (iLang == 1) {
        AddOrSelectCity("الرياض", "السعودية", 24.7136, 46.6753);
        AddOrSelectCity("القاهرة", "مصر", 30.0444, 31.2357);
        AddOrSelectCity("دبي", "الإمارات", 25.2048, 55.2708);
        AddOrSelectCity("مكة المكرمة", "السعودية", 21.3891, 39.8579);
    } else {
        AddOrSelectCity("London", "United Kingdom", 51.5074, -0.1278);
        AddOrSelectCity("New York", "United States", 40.7128, -74.0060);
        AddOrSelectCity("Tokyo", "Japan", 35.6762, 139.6503);
        AddOrSelectCity("Paris", "France", 48.8566, 2.3522);
    }
    iActiveIdx = 0;
}

const SavedCity& CWeatherStore::ActiveCity() const {
    if (iCityCount <= 0) return iCities[0];
    int idx = iActiveIdx;
    if (idx < 0 || idx >= iCityCount) idx = 0;
    return iCities[idx];
}

int CWeatherStore::AddOrSelectCity(const char* aName, const char* aCountry, double aLat, double aLon) {
    if (!aName || !aName[0]) return iActiveIdx;
    for (int i = 0; i < iCityCount; ++i) {
        double dlat = iCities[i].lat - aLat; if (dlat < 0) dlat = -dlat;
        double dlon = iCities[i].lon - aLon; if (dlon < 0) dlon = -dlon;
        if (dlat < 0.02 && dlon < 0.02) {
            strncpy(iCities[i].name, aName, sizeof(iCities[i].name) - 1);
            if (aCountry && aCountry[0]) {
                strncpy(iCities[i].country, aCountry, sizeof(iCities[i].country) - 1);
            }
            iActiveIdx = i;
            return i;
        }
    }
    int slot = iCityCount;
    if (slot >= kMaxCities) {
        // Evict last slot
        slot = kMaxCities - 1;
    } else {
        ++iCityCount;
    }
    memset(&iCities[slot], 0, sizeof(SavedCity));
    strncpy(iCities[slot].name, aName, sizeof(iCities[slot].name) - 1);
    if (aCountry) strncpy(iCities[slot].country, aCountry, sizeof(iCities[slot].country) - 1);
    iCities[slot].lat = aLat;
    iCities[slot].lon = aLon;
    iActiveIdx = slot;
    return slot;
}

void CWeatherStore::RemoveCity(int aIdx) {
    if (iCityCount <= 1 || aIdx < 0 || aIdx >= iCityCount) return;
    for (int i = aIdx; i + 1 < iCityCount; ++i) {
        iCities[i] = iCities[i + 1];
    }
    --iCityCount;
    if (iActiveIdx >= iCityCount) iActiveIdx = iCityCount - 1;
}

void CWeatherStore::LoadSettings() {
    RFs fs;
    if (fs.Connect() != KErrNone) return;
    RFile f;
    if (f.Open(fs, TPtrC(KCfgPath), EFileRead | EFileShareReadersOnly) != KErrNone) {
        fs.Close();
        return;
    }
    TInt sz = 0;
    if (f.Size(sz) != KErrNone || sz <= 0 || sz > 16384) {
        f.Close(); fs.Close(); return;
    }
    ByteBuf buf;
    if (!buf.Reserve((size_t)sz + 1)) {
        f.Close(); fs.Close(); return;
    }
    TPtr8 ptr(buf.data, 0, sz);
    if (f.Read(ptr, sz) == KErrNone) {
        buf.len = (size_t)ptr.Length();
        buf.data[buf.len] = 0;

        int parsedCities = 0;
        const char* p = (const char*)buf.data;
        const char* end = p + buf.len;
        while (p < end) {
            const char* nl = p;
            while (nl < end && *nl != '\n' && *nl != '\r') ++nl;
            size_t ll = (size_t)(nl - p);
            if (ll > 0 && ll < 240) {
                char line[256];
                memcpy(line, p, ll);
                line[ll] = 0;
                if (strncmp(line, "ACTIVE=", 7) == 0) {
                    iActiveIdx = atoi(line + 7);
                } else if (strncmp(line, "AUTO=", 5) == 0) {
                    iAutoUpdateMins = atoi(line + 5);
                } else if (strncmp(line, "CAL=", 4) == 0) {
                    iCalendarNoteOn = (atoi(line + 4) != 0);
                } else if (strncmp(line, "IAP=", 4) == 0) {
                    iIapId = (TUint32)strtoul(line + 4, NULL, 10);
                } else if (strncmp(line, "LANG=", 5) == 0) {
                    iLang = (atoi(line + 5) == 1) ? 1 : 0;
                } else if (strncmp(line, "UPD=", 4) == 0) {
                    strncpy(iLastUpdateStr, line + 4, sizeof(iLastUpdateStr) - 1);
                } else if (strncmp(line, "UPDTS=", 6) == 0) {
                    TInt64 ts = 0;
                    const char* s = line + 6;
                    while (*s >= '0' && *s <= '9') {
                        ts = ts * 10 + (*s - '0');
                        ++s;
                    }
                    iLastUpdateUtcUs = ts;
                } else if (strncmp(line, "CITY=", 5) == 0 && parsedCities < kMaxCities) {
                    // Format: CITY=name|country|lat|lon
                    char* s = line + 5;
                    char* p1 = strchr(s, '|');
                    if (p1) {
                        *p1++ = 0;
                        char* p2 = strchr(p1, '|');
                        if (p2) {
                            *p2++ = 0;
                            char* p3 = strchr(p2, '|');
                            if (p3) {
                                *p3++ = 0;
                                SavedCity& c = iCities[parsedCities++];
                                memset(&c, 0, sizeof(c));
                                strncpy(c.name, s, sizeof(c.name) - 1);
                                strncpy(c.country, p1, sizeof(c.country) - 1);
                                c.lat = atof(p2);
                                c.lon = atof(p3);
                            }
                        }
                    }
                }
            }
            p = nl + 1;
        }
        if (parsedCities > 0) {
            iCityCount = parsedCities;
            if (iActiveIdx < 0 || iActiveIdx >= iCityCount) iActiveIdx = 0;
        }
    }
    f.Close();
    fs.Close();
}

void CWeatherStore::SaveSettings() const {
    RFs fs;
    if (fs.Connect() != KErrNone) return;
    fs.MkDirAll(TPtrC(KStoreDir));

    ByteBuf out;
    char tmp[128];
    sprintf(tmp, "ACTIVE=%d\r\nAUTO=%d\r\nCAL=%d\r\nIAP=%u\r\nLANG=%d\r\nUPD=%s\r\n",
            iActiveIdx, iAutoUpdateMins, iCalendarNoteOn ? 1 : 0, (unsigned)iIapId, iLang, iLastUpdateStr);
    out.AppendStr(tmp);

    // Write 64-bit timestamp safely without %lld pitfalls
    out.AppendStr("UPDTS=");
    if (iLastUpdateUtcUs <= 0) {
        out.AppendChar('0');
    } else {
        char digits[32];
        int nd = 0;
        TInt64 v = iLastUpdateUtcUs;
        while (v > 0 && nd < 30) {
            digits[nd++] = (char)('0' + (int)(v % 10));
            v /= 10;
        }
        for (int i = nd - 1; i >= 0; --i) out.AppendChar(digits[i]);
    }
    out.AppendStr("\r\n");

    for (int i = 0; i < iCityCount; ++i) {
        out.AppendStr("CITY=");
        out.AppendStr(iCities[i].name);
        out.AppendChar('|');
        out.AppendStr(iCities[i].country);
        sprintf(tmp, "|%.4f|%.4f\r\n", iCities[i].lat, iCities[i].lon);
        out.AppendStr(tmp);
    }

    RFile f;
    if (f.Replace(fs, TPtrC(KCfgPath), EFileWrite | EFileStream) == KErrNone) {
        if (out.data && out.len > 0) {
            f.Write(TPtrC8(out.data, (TInt)out.len));
        }
        f.Close();
    }
    fs.Close();
}

TBool CWeatherStore::LoadCachedJson(ByteBuf& aOutJson) const {
    aOutJson.Clear();
    RFs fs;
    if (fs.Connect() != KErrNone) return EFalse;
    RFile f;
    TBool ok = EFalse;
    if (f.Open(fs, TPtrC(KCachePath), EFileRead | EFileShareReadersOnly) == KErrNone) {
        TInt sz = 0;
        if (f.Size(sz) == KErrNone && sz > 32 && sz < 256 * 1024 && aOutJson.Reserve((size_t)sz + 1)) {
            TPtr8 ptr(aOutJson.data, 0, sz);
            if (f.Read(ptr, sz) == KErrNone) {
                aOutJson.len = (size_t)ptr.Length();
                aOutJson.data[aOutJson.len] = 0;
                ok = ETrue;
            }
        }
        f.Close();
    }
    fs.Close();
    return ok;
}

void CWeatherStore::SaveCachedJson(const uint8_t* aData, TInt aLen) const {
    if (!aData || aLen <= 0) return;
    RFs fs;
    if (fs.Connect() != KErrNone) return;
    fs.MkDirAll(TPtrC(KStoreDir));
    RFile f;
    if (f.Replace(fs, TPtrC(KCachePath), EFileWrite | EFileStream) == KErrNone) {
        f.Write(TPtrC8(aData, aLen));
        f.Close();
    }
    fs.Close();
}

TBool CWeatherStore::LoadOfflineCityDb(ByteBuf& aOutDb) const {
    aOutDb.Clear();
    RFs fs;
    if (fs.Connect() != KErrNone) return EFalse;
    const TUint16 drives[4] = { 'C', 'E', 'F', 'Z' };
    TBuf16<64> path;
    RFile f;
    TInt err = KErrNotFound;
    for (int i = 0; i < 4 && err != KErrNone; ++i) {
        path.Zero();
        path.Append(drives[i]);
        path.Append(_L(":\\data\\2000E028\\city.d01"));
        err = f.Open(fs, path, EFileRead | EFileShareReadersOnly);
    }
    TBool ok = EFalse;
    if (err == KErrNone) {
        TInt sz = 0;
        if (f.Size(sz) == KErrNone && sz > 0 && sz < 1024 * 1024 && aOutDb.Reserve((size_t)sz + 1)) {
            TPtr8 ptr(aOutDb.data, 0, sz);
            if (f.Read(ptr, sz) == KErrNone) {
                aOutDb.len = (size_t)ptr.Length();
                aOutDb.data[aOutDb.len] = 0;
                ok = ETrue;
            }
        }
        f.Close();
    }
    fs.Close();
    return ok;
}
