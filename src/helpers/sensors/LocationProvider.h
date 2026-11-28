#pragma once

#include "Mesh.h"
#include <stddef.h>
#include <stdio.h>


class LocationProvider {
protected:
    bool _time_sync_needed = true;
    // [mishmesh]
    bool _time_sync_enabled = true;
    // [/mishmesh]

public:
    virtual void syncTime() { _time_sync_needed = true; }
    virtual bool waitingTimeSync() { return _time_sync_needed; }
    // [mishmesh] gate automatic clock writes without powering GPS on/off.
    virtual void setTimeSyncEnabled(bool en) { _time_sync_enabled = en; }
    // [/mishmesh]
    virtual long getLatitude() = 0;
    virtual long getLongitude() = 0;
    virtual long getAltitude() = 0;
    virtual long satellitesCount() = 0;
    virtual bool isValid() = 0;
    virtual bool hasRecentFix(uint32_t) { return isValid(); }
    virtual bool getRecentSatellites(long& count, uint32_t maxAgeMs) {
        if (!hasRecentFix(maxAgeMs)) return false;
        count = satellitesCount();
        return count >= 0;
    }
    virtual bool getRecentAltitude(long&, uint32_t) { return false; }  // millimetres
    virtual bool getRecentMotion(long&, long&, uint32_t) { return false; }  // milliknots, millidegrees (-1 if unknown)
    virtual long getTimestamp() = 0;
    virtual void sendSentence(const char * sentence);
    virtual bool waitFor(const char* prefix, uint32_t timeout_ms) { return false; }
    virtual void drain() { }
    virtual void reset() = 0;
    virtual void begin() = 0;
    virtual void stop() = 0;
    virtual void loop() = 0;
    virtual bool isEnabled() = 0;

    // Format compact diagnostics in the caller-provided buffer. Providers that
    // have more information (for example UART counters) can override this.
    virtual void formatDiagnostics(char* out, size_t out_size) {
        if (out_size == 0) return;
        snprintf(out, out_size, "en:%u sat:%ld fix:%u",
            isEnabled() ? 1U : 0U,
            satellitesCount(),
            isValid() ? 1U : 0U);
    }
};
