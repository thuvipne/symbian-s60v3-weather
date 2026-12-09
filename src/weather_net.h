#ifndef WEATHER_NET_H
#define WEATHER_NET_H

#include <e32base.h>
#include <es_sock.h>
#include <in_sock.h>
#include <f32file.h>
#include "weather_model.h"

enum TWeatherReqType {
    EReqNone = 0,
    EReqForecast = 1,
    EReqGeoSearch = 2
};

class MWeatherNetObserver {
public:
    virtual void OnNetProgress(const TDesC& aStatusText) = 0;
    virtual void OnNetComplete(TWeatherReqType aType, TInt aErr, TInt aHttpStatus,
                               const uint8_t* aBody, TInt aBodyLen) = 0;
};

// Heap-allocated socket scratch buffers to keep Symbian thread stack tiny.
struct CWeatherNetScratch : public CBase {
    TNameEntry iNameEntry;
    TBuf8<2048> iRecvChunk;
    TBuf16<128> iHost16;
    TSockXfrLength iXfrLen;
};

class CWeatherNetClient;

class CNetWatchdog : public CTimer {
public:
    static CNetWatchdog* NewL(CWeatherNetClient& aOwner);
    void Arm(TInt aSeconds);
protected:
    CNetWatchdog(CWeatherNetClient& aOwner);
    void RunL();
private:
    CWeatherNetClient& iOwner;
};

// Non-blocking asynchronous HTTP/1.0 raw TCP client (proven reliable on Nokia E72).
class CWeatherNetClient : public CActive {
public:
    static CWeatherNetClient* NewL(MWeatherNetObserver& aObserver);
    ~CWeatherNetClient();

    void SetIapId(TUint32 aIapId) { iIapId = aIapId; }
    TUint32 IapId() const { return iIapId; }
    void SetLang(int aLang) { iLang = aLang; }
    void ResetConnection();

    TBool IsBusy() const { return iState != EStateIdle; }
    void StartGet(TWeatherReqType aType, const char* aHost, const char* aPath, TBool aSilent = EFalse);
    void CancelRequest();
    void OnWatchdogTimeout();

protected:
    void RunL();
    void DoCancel();
    TInt RunError(TInt aError);

private:
    enum TNetState {
        EStateIdle = 0,
        EStateConnSaved,
        EStateConnPrompt,
        EStateResolving,
        EStateConnecting,
        EStateSending,
        EStateReceiving
    };

    CWeatherNetClient(MWeatherNetObserver& aObserver);
    void ConstructL();

    void BeginConnect(TBool aForcePrompt);
    void BeginResolve();
    void BeginSocketConnect();
    void BeginSend();
    void BeginRecv();
    void Finish(TInt aErr, TInt aHttpStatus);
    void ClosePerRequestHandles();

private:
    MWeatherNetObserver& iObserver;
    RSocketServ iSockServ;
    RConnection iConn;
    RHostResolver iResolver;
    RSocket iSock;
    TBool iSockServOpen;
    TBool iConnOpen;
    TBool iResolverOpen;
    TBool iSockOpen;

    TUint32 iIapId;
    int iLang;
    TBool iSilent;
    TNetState iState;
    TWeatherReqType iReqType;

    char iHost[128];
    ByteBuf iPath;
    ByteBuf iSendBuf;
    ByteBuf iRawResp;
    ByteBuf iBody;

    CWeatherNetScratch* iScratch;
    CNetWatchdog* iWatchdog;
};

// Persistent settings & cache store in C:\data\2000E028\ (works across reboots).
struct SavedCity {
    char name[64];
    char country[40];
    double lat;
    double lon;
};

class CWeatherStore {
public:
    static const int kMaxCities = 12;

    CWeatherStore();
    void LoadSettings();
    void SaveSettings() const;

    TBool LoadCachedJson(ByteBuf& aOutJson) const;
    void SaveCachedJson(const uint8_t* aData, TInt aLen) const;
    TBool LoadOfflineCityDb(ByteBuf& aOutDb) const;

    const SavedCity& ActiveCity() const;
    int AddOrSelectCity(const char* aName, const char* aCountry, double aLat, double aLon);
    void RemoveCity(int aIdx);

public:
    SavedCity iCities[kMaxCities];
    int iCityCount;
    int iActiveIdx;
    int iAutoUpdateMins;     // 0=off, 30, 60, 180, 360, 720, 1440
    TBool iCalendarNoteOn;   // Auto-sync weather note to E72 Calendar / Home screen
    TUint32 iIapId;
    int iLang;               // 0=English, 1=Arabic (used in APP_LANG_EN_AR)
    TInt64 iLastUpdateUtcUs; // TTime::Int64() of last successful update
    char iLastUpdateStr[24]; // "HH:MM dd/MM"
};

#endif // WEATHER_NET_H
