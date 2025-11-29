#include "sdcard.h"
#include "DevsbotEnergyLocal.h"
#include "DebugMacro.h"

// ADD these if they are not in a common header file:
#ifndef GW_TYPE_NTS
  #define GW_TYPE_NTS     1
  #define GW_TYPE_NTS401  2
  #define GW_TYPE_NTS701  3
#endif

// The GATEWAY_TYPE macro is now passed from platformio.ini
// If it's missing for some reason, default to NTS701
#ifndef GATEWAY_TYPE
  #define GATEWAY_TYPE GW_TYPE_NTS701
#endif


#define SD_MUTEX_TIMEOUT_MS 3000

SPIClass spi2(HSPI);
sdcard card;
extern Devsbot dBot; 

// ============================================================================
// CRITICAL FIX: Enhanced saveEnergyLog with better debugging
// ============================================================================
bool sdcard::saveEnergyLog(const String& logData) {
    if (!cardMounted) {
        DEBUG("!! SD card not mounted, cannot save energy log.");
        return false;
    }
    
    if (isProcessing) {
        DEBUG("!! SD is busy processing, energy log will retry.");
        return false;
    }
    
    DEBUG("[saveEnergyLog] Attempting to acquire mutex...");
    unsigned long startTime = millis();
    
    if (xSemaphoreTake(spiMutex, pdMS_TO_TICKS(SD_MUTEX_TIMEOUT_MS)) == pdTRUE) {
        unsigned long waitTime = millis() - startTime;
        DEBUG("[saveEnergyLog] Mutex acquired in " + String(waitTime) + "ms");
        
        // Double-check isProcessing inside mutex
        if (isProcessing) {
            DEBUG("!! SD processing started during mutex wait, aborting energy save.");
            xSemaphoreGive(spiMutex);
            return false;
        }
        
        bool saveResult = energyLogs.saveLog(logData);
        xSemaphoreGive(spiMutex);
        DEBUG("[saveEnergyLog] Mutex released.");
        
        return saveResult;
    } else {
        unsigned long waitTime = millis() - startTime;
        DEBUG("!! [saveEnergyLog] FAILED to get SPI mutex (timeout after " + String(waitTime) + "ms).");
        DEBUG("!! isProcessing = " + String(isProcessing));
        return false;
    }
}

// ============================================================================
// CRITICAL FIX: Enhanced saveStatusLog with better debugging
// ============================================================================
bool sdcard::saveStatusLog(const String& logData) {
    if (!cardMounted) {
        DEBUG("!! SD card not mounted, cannot save status log.");
        return false;
    }
    
    if (isProcessing) {
        DEBUG("!! SD is busy processing, status log will retry.");
        return false;
    }
    
    DEBUG("[saveStatusLog] Attempting to acquire mutex...");
    unsigned long startTime = millis();
    
    if (xSemaphoreTake(spiMutex, pdMS_TO_TICKS(SD_MUTEX_TIMEOUT_MS)) == pdTRUE) {
        unsigned long waitTime = millis() - startTime;
        DEBUG("[saveStatusLog] Mutex acquired in " + String(waitTime) + "ms");
        
        // Double-check isProcessing inside mutex
        if (isProcessing) {
            DEBUG("!! SD processing started during mutex wait, aborting status save.");
            xSemaphoreGive(spiMutex);
            return false;
        }
        
        bool saveResult = statusLogs.saveLog(logData);
        xSemaphoreGive(spiMutex);
        DEBUG("[saveStatusLog] Mutex released.");
        
        return saveResult;
    } else {
        unsigned long waitTime = millis() - startTime;
        DEBUG("!! [saveStatusLog] FAILED to get SPI mutex (timeout after " + String(waitTime) + "ms).");
        DEBUG("!! isProcessing = " + String(isProcessing));
        return false;
    }
}

// ============================================================================
// Constructor
// ============================================================================
sdcard::sdcard() : cardMountFail(true) { 
    cardMounted = false;
    isProcessing = false;

    spiMutex = xSemaphoreCreateMutex();
    if (spiMutex == NULL) {
        DEBUG("CRITICAL: Failed to create SPI mutex!");
    }

    energyLogs.initialize(
        &dBot,
        "Energy", 
        "/energylog1.txt", 
        "/energylog2.txt", 
        "sdEnergy",
        [&](String& payload) { return dBot.sentEnergyMeterData(payload); },
        &spiMutex
    );

    statusLogs.initialize(
        &dBot,
        "DI_Status", 
        "/DI_Statuslog1.txt", 
        "/DI_Statuslog2.txt", 
        "sdDIStatus",
        [&](String& payload) { return dBot.sendDIStatusData(payload); },
        &spiMutex
    );
}

// ============================================================================
// SD Initialization
// ============================================================================
bool sdcard::sdInit() {
    // 1. Check if SD Storage is enabled in configuration
    if (!dBot.storeDataToSd) {
        DEBUG("[SD] SD Storage is DISABLED in configuration. Skipping initialization.");
        cardMounted = false;
        return false;
    }

    DEBUG("[SD] Attempting to initialize SD card...");
    
    // 2. Acquire Mutex
    if (xSemaphoreTake(spiMutex, pdMS_TO_TICKS(5000)) != pdTRUE) {
        DEBUG("[ERROR] SD Init: Failed to acquire SPI mutex (timeout)");
        cardMounted = false;
        return false;
    }
    
    DEBUG("[SD] SPI mutex acquired. Selecting Pins...");

    // --- PIN SELECTION LOGIC ---
    int sck, miso, mosi, cs;

    #if GATEWAY_TYPE == GW_TYPE_NTS
        DEBUG("[SD] NTS Legacy selected: SD Card NOT supported.");
        cardMounted = false;
        xSemaphoreGive(spiMutex);
        return false; 

    #elif GATEWAY_TYPE == GW_TYPE_NTS401
        // HSPI Pins for NTS401 (ESP32 WROOM)
        // CS: 15, CLK: 14, MOSI: 13, MISO: 2
        cs = 15; sck = 14; mosi = 13; miso = 2;
        DEBUG("[SD] Mode: NTS401 (HSPI)");

    #elif GATEWAY_TYPE == GW_TYPE_NTS701
        // HSPI Pins for NTS701 (ESP32-S3)
        // CS: 48, CLK: 39, MOSI: 47, MISO: 38
        cs = 48; sck = 39; mosi = 47; miso = 38;
        DEBUG("[SD] Mode: NTS701 (S3 SPI)");

    #else
        DEBUG("[SD] ERROR: No valid GATEWAY_TYPE defined!");
        cardMounted = false;
        xSemaphoreGive(spiMutex);
        return false;
    #endif

    DEBUG("  - Pins: SCK=" + String(sck) + " MISO=" + String(miso) + " MOSI=" + String(mosi) + " CS=" + String(cs));
    
    // Initialize SPI Bus
    spi2.begin(sck, miso, mosi, cs);
    delay(100); // Give SPI bus time to stabilize
    
    const uint32_t clockSpeeds[] = {4000000, 10000000, 20000000, 80000000}; 
    bool mountSuccess = false;
    
    for (int attempt = 1; attempt <= 3; attempt++) {
        DEBUG("[SD] Mount Attempt " + String(attempt) + "/3...");

        for (int i = 0; i < 4; i++) {
            DEBUG("[SD] Trying clock speed: " + String(clockSpeeds[i] / 1000000) + " MHz");
            
            // Pass 'cs' pin here dynamically
            if (SD.begin(cs, spi2, clockSpeeds[i])) {
                mountSuccess = true;
                DEBUG("[SD] SD.begin() succeeded at " + String(clockSpeeds[i] / 1000000) + " MHz");
                break;
            }
            SD.end(); 
        }
        
        if(mountSuccess) break; 

        if (attempt < 3) {
           DEBUG("[SD] Mount Attempt " + String(attempt) + " failed. Retrying in 1s...");
           delay(1000); 
        }
    }
    
    if (!mountSuccess) {
        DEBUG("[ERROR] SD Card Mount Failed at all clock speeds after 3 attempts.");
        spi2.end(); 
        cardMounted = false;
        xSemaphoreGive(spiMutex);
        return false;
    }
    
    uint8_t cardType = SD.cardType();
    if (cardType == CARD_NONE) {
        DEBUG("[ERROR] No SD card attached");
        cardMounted = false;
        SD.end();
        spi2.end();
        xSemaphoreGive(spiMutex);
        return false;
    }
    
    String cardTypeStr = (cardType == CARD_MMC) ? "MMC" :
                         (cardType == CARD_SD) ? "SDSC" :
                         (cardType == CARD_SDHC) ? "SDHC" : "UNKNOWN";
    
    DEBUG("[SD] SD card initialized successfully. Type: " + cardTypeStr);
    
    uint64_t cardSize = SD.cardSize() / (1024 * 1024);
    DEBUG("[SD] Card Size: " + String((uint32_t)cardSize) + " MB");
    
    cardMounted = true;
    xSemaphoreGive(spiMutex);
    return true;
}

// ============================================================================
// FIXED: Process functions with enhanced debugging
// ============================================================================
void sdcard::processEnergyLogQueue() {
    if (isProcessing) { 
        DEBUG("[SD] Already processing, skipping Energy queue.");
        return;
    }
    
    if (!cardMounted) {
        DEBUG("!! SD card not mounted, cannot process energy log queue.");
        return;
    }
    
    isProcessing = true;
    DEBUG("[SD] Processing Energy log queue ONLY...");
    DEBUG("[SD] isProcessing flag SET");
    
    energyLogs.processAndSendData();
    
    isProcessing = false;
    DEBUG("[SD] isProcessing flag CLEARED");
    DEBUG("[SD] Finished processing Energy log queue.");
}

void sdcard::processStatusLogQueue() {
    if (isProcessing) { 
        DEBUG("[SD] Already processing, skipping Status queue.");
        return;
    }

    if (!cardMounted) {
        DEBUG("!! SD card not mounted, cannot process status log queue.");
        return;
    }
    
    isProcessing = true;
    DEBUG("[SD] Processing DI_Status log queue ONLY...");
    DEBUG("[SD] isProcessing flag SET");
    
    statusLogs.processAndSendData();
    
    isProcessing = false;
    DEBUG("[SD] isProcessing flag CLEARED");
    DEBUG("[SD] Finished processing DI_Status log queue.");
    Serial.println("==============================================================================");
}

void sdcard::processLogQueues() {
    if (isProcessing) {
        DEBUG("[SD] Already processing, skipping full queue processing.");
        return;
    }

    if (!cardMounted) {
        DEBUG("!! SD card not mounted, cannot process log queues.");
        return;
    }
    
    isProcessing = true;
    DEBUG("[SD] isProcessing flag SET");
    
    DEBUG("[SD] Processing Energy log queue...");
    energyLogs.processAndSendData();
    
    DEBUG("[SD] Processing DI_Status log queue...");
    statusLogs.processAndSendData();

    isProcessing = false;
    DEBUG("[SD] isProcessing flag CLEARED");
    DEBUG("[SD] Finished processing all log queues.");
}

void sdcard::clearDigitalInputLogs() {
    DEBUG("[clearDigitalInputLogs] Attempting to acquire mutex...");
    
    if (xSemaphoreTake(spiMutex, pdMS_TO_TICKS(SD_MUTEX_TIMEOUT_MS)) == pdTRUE) {
        DEBUG("[clearDigitalInputLogs] Mutex acquired.");
        
        if (!cardMounted) {
            DEBUG("!! SD card not mounted, cannot clear logs.");
        } else {
            Serial.println("Clearing Digital Input log files for a new job...");
            statusLogs.clearLogs();
        }
        
        xSemaphoreGive(spiMutex);
        DEBUG("[clearDigitalInputLogs] Mutex released.");
    } else {
        DEBUG("!! FAILED to get SPI mutex in clearDigitalInputLogs (timeout).");
    }
}