#include "DIO_Module.h"
#include "DebugMacro.h" // <-- ADD THIS LINE HERE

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

// Static flow control pins need to be defined here if they are static members
// Alternatively, if they are global macros, we use them directly.
// Assuming they are defined globally or we use the static consts.

DIO_Module::DIO_Module() : _initialized(false) {
    _config.enabled = false;
}

DIO_Module::~DIO_Module() {
    // Cleanup if necessary
}

void DIO_Module::preTransmission() {
    #if GATEWAY_TYPE == GW_TYPE_NTS
        digitalWrite(RE_PIN, HIGH);
        digitalWrite(DE_PIN, HIGH);
    #endif
}

void DIO_Module::postTransmission() {
    #if GATEWAY_TYPE == GW_TYPE_NTS
        digitalWrite(RE_PIN, LOW);
        digitalWrite(DE_PIN, LOW);
    #endif
}

void DIO_Module::begin(Config config) {
    _config = config;

    if (!_config.enabled) {
        DEBUG("[DIO_Module] Module disabled in configuration.");
        return;
    }

    DEBUG("[DIO_Module] Initializing RS485...");
    DEBUG(" - Slave ID: " + String(_config.slaveId));
    DEBUG(" - Baud Rate: " + String(_config.baudRate));

    // --- PIN SELECTION LOGIC ---
    int rxPin = _config.rxPin; // Default from config if passed
    int txPin = _config.txPin; // Default from config if passed

    #if GATEWAY_TYPE == GW_TYPE_NTS
        DEBUG("[DIO_Module] Mode: NTS (Legacy - RE/DE Flow Control)");
        // Legacy pins usually defined globally or fixed
        // Assuming standard Serial2 pins (16/17) or defined in config
        // Flow Control Pins
        pinMode(RE_PIN, OUTPUT);
        pinMode(DE_PIN, OUTPUT);
        digitalWrite(RE_PIN, LOW);
        digitalWrite(DE_PIN, LOW);
        
        // Callback assignment only for NTS
        _node.preTransmission(preTransmission);
        _node.postTransmission(postTransmission);

    #elif GATEWAY_TYPE == GW_TYPE_NTS401
        DEBUG("[DIO_Module] Mode: NTS401 (Custom Pins 32/33)");
        rxPin = 32;
        txPin = 33;

    #elif GATEWAY_TYPE == GW_TYPE_NTS701
        DEBUG("[DIO_Module] Mode: NTS701 (S3 Pins 2/1)");
        rxPin = 2;
        txPin = 1;

    #else
        DEBUG("[DIO_Module] ERROR: No valid GATEWAY_TYPE defined!");
        return;
    #endif

    DEBUG(" - RX Pin: " + String(rxPin));
    DEBUG(" - TX Pin: " + String(txPin));

    // Initialize Serial for Modbus
    // Note: Ensure Serial2 is not already begun elsewhere with conflicting settings
    // If sharing Serial2 with energy meter, you might need a different management strategy
    // or re-init here if switching devices.
    Serial2.begin(_config.baudRate, _config.config, rxPin, txPin);
    
    // Initialize ModbusMaster
    _node.begin(_config.slaveId, Serial2);
    
    // Callbacks are already attached above for NTS type only

    _initialized = true;
    DEBUG("[DIO_Module] Initialization complete.");
}

bool DIO_Module::isEnabled() const {
    return _config.enabled;
}

int DIO_Module::readDigitalInput(uint16_t address) {
    if (!_initialized || !_config.enabled) return -1;

    DEBUG("[DIO_Module] Reading Input at Address: " + String(address));

    // Modbus Function 0x02: Read Discrete Inputs
    // We read 1 bit at the specified address
    uint8_t result = _node.readDiscreteInputs(address, 1);

    if (result == _node.ku8MBSuccess) {
        // The result is packed in the response buffer
        // Since we requested 1 bit, it will be the LSB of the first byte/word
        uint16_t data = _node.getResponseBuffer(0);
        int state = (data & 0x01); // Get the first bit
        DEBUG(" -> Success. State: " + String(state));
        return state;
    } else {
        DEBUG(" -> Failed! Error Code: " + String(result, HEX));
        return -1;
    }
}

bool DIO_Module::writeSingleOutput(uint16_t address, bool state) {
    if (!_initialized || !_config.enabled) return false;

    DEBUG("[DIO_Module] Writing Single Output...");
    DEBUG(" - Address: " + String(address));
    DEBUG(" - Value: " + String(state ? "ON" : "OFF"));

    // Modbus Function 0x05: Write Single Coil
    uint8_t result = _node.writeSingleCoil(address, state);

    if (result == _node.ku8MBSuccess) {
        DEBUG(" -> Write Success.");
        return true;
    } else {
        DEBUG(" -> Write Failed! Error Code: " + String(result, HEX));
        return false;
    }
}

bool DIO_Module::writeMultipleOutputs(uint16_t startAddress, uint8_t count, const bool* states) {
    if (!_initialized || !_config.enabled) return false;

    DEBUG("[DIO_Module] Writing Multiple Outputs...");
    DEBUG(" - Start Address: " + String(startAddress));
    DEBUG(" - Count: " + String(count));

    // Modbus Function 0x0F: Write Multiple Coils
    // We need to pack the bool array into bytes/words for ModbusMaster
    
    // ModbusMaster uses setTransmitBuffer for writeMultipleCoils
    _node.clearTransmitBuffer();
    
    for (uint8_t i = 0; i < count; i++) {
        // Set each bit. The library handles packing into words if you use setTransmitBuffer
        _node.setTransmitBuffer(i, states[i] ? 1 : 0);
    }

    uint8_t result = _node.writeMultipleCoils(startAddress, count);

    if (result == _node.ku8MBSuccess) {
        DEBUG(" -> Multiple Write Success.");
        return true;
    } else {
        DEBUG(" -> Multiple Write Failed! Error Code: " + String(result, HEX));
        return false;
    }
}