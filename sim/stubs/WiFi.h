// Host simulator stub: WiFi state machine.
#pragma once
#include <Arduino.h>

enum wl_status_t {
    WL_IDLE_STATUS = 0,
    WL_NO_SSID_AVAIL = 1,
    WL_SCAN_COMPLETED = 2,
    WL_CONNECTED = 3,
    WL_CONNECT_FAILED = 4,
    WL_CONNECTION_LOST = 5,
    WL_DISCONNECTED = 6,
};

enum wifi_mode_t { WIFI_OFF = 0, WIFI_STA = 1, WIFI_AP = 2, WIFI_AP_STA = 3 };

#define WIFI_SCAN_RUNNING (-1)
#define WIFI_SCAN_FAILED (-2)

class IPAddress {
public:
    IPAddress() {}
    IPAddress(uint8_t a, uint8_t b, uint8_t c, uint8_t d) : a_(a), b_(b), c_(c), d_(d) {}
    String toString() const {
        char buf[20];
        snprintf(buf, sizeof(buf), "%u.%u.%u.%u", a_, b_, c_, d_);
        return String(buf);
    }

private:
    uint8_t a_ = 0, b_ = 0, c_ = 0, d_ = 0;
};

class WiFiClass {
public:
    void persistent(bool) {}
    void mode(wifi_mode_t m);
    void setAutoReconnect(bool) {}
    bool softAP(const char* ssid, const char* pass, int channel);
    IPAddress softAPIP() { return IPAddress(192, 168, 4, 1); }
    bool softAPdisconnect(bool) { return true; }
    wl_status_t status();
    bool disconnect(bool wifioff, bool eraseap);
    void disconnect() { disconnect(true, false); }
    bool begin(const char* ssid, const char* pass);
    void setSleep(bool) {}
    void scanDelete();
    int scanNetworks(bool async = false, bool show_hidden = false);
    int scanComplete();
    String SSID(int i);
    String SSID() const { return String(); }
    int32_t RSSI(int i);
    IPAddress localIP() { return IPAddress(192, 168, 1, 42); }
};

extern WiFiClass WiFi;
