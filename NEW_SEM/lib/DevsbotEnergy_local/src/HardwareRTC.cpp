#include "HardwareRTC.h"
#include "DebugMacro.h"
#include <Wire.h> // Ensure Wire is included for I2C customization

/* ==========================================
      GATEWAY TYPE SELECTION (HARDCODED)
   ========================================== */
#define GW_TYPE_NTS     1  // ESP32 Wroom 32 (Legacy - No RTC)
#define GW_TYPE_NTS401  2  // ESP32 Wroom 32 (Default I2C: 21/22)
#define GW_TYPE_NTS701  3  // ESP32-S3 (Custom I2C: 5/4)

//  vvvvvv  CHANGE THIS VALUE TO SWITCH GATEWAY  vvvvvv
#define GATEWAY_TYPE    GW_TYPE_NTS701
//  ^^^^^^  CHANGE THIS VALUE TO SWITCH GATEWAY  ^^^^^^

// Define the global instance that will be accessible from other files.
HardwareRTC rtcManager;

HardwareRTC::HardwareRTC() : isInitialized(false) {}

bool HardwareRTC::init() {
    if (isInitialized) {
        return true;
    }

    DEBUG("Initializing Hardware RTC (DS3231)...");

    // --- PIN SELECTION & I2C INIT LOGIC ---
    #if GATEWAY_TYPE == GW_TYPE_NTS
        DEBUG("[RTC] NTS Legacy selected: RTC NOT supported.");
        isInitialized = false;
        return false;

    #elif GATEWAY_TYPE == GW_TYPE_NTS401
        // NTS401: Default I2C (SDA=21, SCL=22)
        Wire.begin();
        DEBUG("[RTC] I2C Initialized (Default Pins 21/22)");

    #elif GATEWAY_TYPE == GW_TYPE_NTS701
        // NTS701: Custom I2C (SDA=5, SCL=4)
        Wire.begin(5, 4);
        DEBUG("[RTC] I2C Initialized (Pins 5/4)");

    #else
        DEBUG("[RTC] ERROR: No valid GATEWAY_TYPE defined!");
        return false;
    #endif
    // --------------------------------------

    if (!rtc.begin()) {
        DEBUG("FATAL: Couldn't find RTC module! Timestamps will be incorrect.");
        isInitialized = false;
        return false;
    }
    
    if (rtc.lostPower()) {
        DEBUG("RTC lost power, setting time to compile time as a fallback.");
        rtc.adjust(DateTime(F(__DATE__), F(__TIME__)));
    }

    isInitialized = true;
    DEBUG("Hardware RTC initialization complete.");
    
    // Try an immediate sync just in case we are already connected
    performNTPSync();
    
    return true;
}

// --- NEW METHOD IMPLEMENTATION ---
void HardwareRTC::performNTPSync() {
    if (!isInitialized) return;

    if (WiFi.status() == WL_CONNECTED) {
        DEBUG("[RTC] WiFi connected. Checking network time...");
        struct tm timeinfo;
        if (syncWithNTP(timeinfo)) {
            // Construct DateTime from NTP result
            DateTime ntpTime(timeinfo.tm_year + 1900, timeinfo.tm_mon + 1, timeinfo.tm_mday,
                             timeinfo.tm_hour, timeinfo.tm_min, timeinfo.tm_sec);

            DateTime rtcTime = rtc.now();
            long delta = ntpTime.unixtime() - rtcTime.unixtime();
            
            // Use absolute value for delta
            if (abs(delta) > 5) {
                DEBUG("[RTC] Time out of sync by " + String(delta) + "s. Updating DS3231...");
                rtc.adjust(ntpTime);
            } else {
                DEBUG("[RTC] Time is already in sync.");
            }
        }
    } else {
         // Optional: only log this if you want verbose debug
         // DEBUG("[RTC] Cannot sync NTP: No WiFi connection.");
    }
}

/**
 * @brief Private helper to sync time from the NTP server.
 */
bool HardwareRTC::syncWithNTP(struct tm &timeinfo) {
    DEBUG("Attempting to sync time with NTP server...");
    configTime(gmtOffset_sec, daylightOffset_sec, ntpServer);

    if (!getLocalTime(&timeinfo, 10000)) { // 10-second timeout
        DEBUG("--> NTP Sync FAILED. Could not obtain time from server.");
        return false;
    }
    
    DEBUG("--> NTP Sync SUCCESS. Current local time: " + String(asctime(&timeinfo)));
    return true;
}

// --- THIS IS THE FIX ---
// Implementation of the new public getter function was missing.
bool HardwareRTC::isReady() const {
    return isInitialized;
}

String HardwareRTC::getTimestamp() {
    // If not initialized, we might want to return a default or try to read anyway if hardware is present
    // if (!isInitialized) {
    //     return "1970-01-01 00:00:00"; 
    // }

    DateTime localTime = rtc.now();
    
    // Convert to UTC if that is what your server expects
    uint32_t unixTime = localTime.unixtime();
    unixTime -= gmtOffset_sec; 
    DateTime utcTime(unixTime);

    char timestampBuffer[21]; // Increased size for safety

    // Format: YYYY-MM-DD HH:MM:SS
    sprintf(timestampBuffer, "%04d-%02d-%02d %02d:%02d:%02d", 
            utcTime.year(), 
            utcTime.month(), 
            utcTime.day(), 
            utcTime.hour(), 
            utcTime.minute(), 
            utcTime.second());
            
    return String(timestampBuffer);
}

DateTime HardwareRTC::now() {
    if (!isInitialized) {
        // Return a zero-time object if not initialized.
        return DateTime((uint32_t)0); 
    }
    return rtc.now();
}