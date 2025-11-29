#ifndef DIO_MODULE_H
#define DIO_MODULE_H

#include <Arduino.h>
#include <ModbusMaster.h>
// #include "DebugMacro.h"  <-- REMOVE THIS LINE

class DIO_Module {
public:
    DIO_Module();
    ~DIO_Module();

    // Configuration structure to hold settings parsed from Widget API
    struct Config {
        bool enabled;
        uint8_t slaveId;
        uint32_t baudRate;
        uint8_t config; // Serial config (e.g., SERIAL_8N1)
        int rxPin;
        int txPin;
        
        // We can store the address ranges or specific addresses here if needed
        // For simplicity, we'll assume we pass addresses to read/write functions
    };

    // Initialize the module with configuration
    void begin(Config config);
    
    // Check if module is enabled
    bool isEnabled() const;

    // Read Digital Input (Function Code 0x02)
    // Returns: -1 on error, 0 or 1 on success
    int readDigitalInput(uint16_t address);

    // Write Single Output (Function Code 0x05)
    // Returns: true on success, false on error
    bool writeSingleOutput(uint16_t address, bool state);

    // Write Multiple Outputs (Function Code 0x0F)
    // Returns: true on success, false on error
    bool writeMultipleOutputs(uint16_t startAddress, uint8_t count, const bool* states);

private:
    ModbusMaster _node;
    Config _config;
    bool _initialized;

    // Helper for Modbus callbacks (if needed for flow control)
    static void preTransmission();
    static void postTransmission();
    
    // RS485 Flow Control Pins (Adjust as per your hardware definition)
    // These should match what you use in readmodbusdata.cpp if shared
    static const int RE_PIN = 18; 
    static const int DE_PIN = 19;
};

#endif // DIO_MODULE_H