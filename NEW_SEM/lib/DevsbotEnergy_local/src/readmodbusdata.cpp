#include<readmodbusdata.h>
#include<sdcard.h>
// #include "DebugHelper.h"
#include "DebugConfig.h"
#include "DebugMacro.h"
// #include "DevsbotEnergyLocal.h"
#include "HardwareRTC.h" // <-- ADDED: Include the new RTC manager


// --- START OF MODIFICATION (BLOCK 1) ---
// Set to 1 to enable hardcoded data, 0 to use real Modbus.
#define HARDCODE_ENERGY_DATA 1
// --- END OF MODIFICATION (BLOCK 1) ---


ModbusMaster node;
byte keyValThree=0;
const char* values[]={"R","Y","B"};
extern meterParams mtrparam[12];
extern sdcard card;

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

void readMeterData::serialInit()
{
  DEBUG("\n========================================");
  DEBUG("      Modbus Serial Initialization      ");
  DEBUG("========================================");

  DEBUG("[Config] Settings:");
  DEBUG(" - Baud Rate: " + String(baudRate));
  DEBUG(" - Parity/Stop: 0x" + String(parityStopbit, HEX));

  int rxPin = -1;
  int txPin = -1;


  // --- 1. LEGACY NTS GATEWAY (ESP32 WROOM) ---
  #ifdef GATEWAY_TYPE_NTS
    DEBUG("\n[Mode] NTS (Legacy - RE/DE Flow Control)");
    
    // Define Flow Control Pins
    #define MAX485_RE_NEG  18 
    #define MAX485_DE      19
    
    pinMode(MAX485_RE_NEG, OUTPUT);
    pinMode(MAX485_DE, OUTPUT);
    digitalWrite(MAX485_RE_NEG, LOW);
    digitalWrite(MAX485_DE, LOW);
    
    // Attach callbacks for flow control
    node.preTransmission(preTransmission);
    node.postTransmission(postTransmission);
    
    // Default Pins (RX=16, TX=17 usually)
    Serial2.begin(baudRate, parityStopbit);
  #endif

  // --- 2. NTS401 GATEWAY (ESP32 WROOM) ---
  #ifdef GATEWAY_TYPE_NTS401
    DEBUG("\n[Mode] NTS401 (ESP32 WROOM - Custom Pins)");
    
    // RS485 Pins from your NTS401 snippet
    #define RS485_RX_PIN 32
    #define RS485_TX_PIN 33
    
    DEBUG(" - RX Pin: " + String(RS485_RX_PIN));
    DEBUG(" - TX Pin: " + String(RS485_TX_PIN));
    
    // Initialize Serial2 with custom pins (No RE/DE callbacks needed based on your snippet)
    Serial2.begin(baudRate, parityStopbit, RS485_RX_PIN, RS485_TX_PIN);
  #endif

  // --- 3. NTS701 GATEWAY (ESP32-S3) ---
  #ifdef GATEWAY_TYPE_NTS701
    DEBUG("\n[Mode] NTS701 (ESP32-S3)");
    
    // RS485 Pins from your NTS701 snippet
    #define RS485_RX_PIN 2
    #define RS485_TX_PIN 1
    
    DEBUG(" - RX Pin: " + String(RS485_RX_PIN));
    DEBUG(" - TX Pin: " + String(RS485_TX_PIN));
    
    // Initialize Serial2 for S3
    Serial2.begin(baudRate, parityStopbit, RS485_RX_PIN, RS485_TX_PIN);
  #endif

  DEBUG(" - RX Pin: " + String(rxPin));
  DEBUG(" - TX Pin: " + String(txPin));

  DEBUG("Waiting for Serial2 to stabilize...");
  delay(200);

  if (Serial2) {
      DEBUG(" -> Serial2 initialized successfully.");
  } else {
      DEBUG(" -> [ERROR] Serial2 failed to initialize!");
  }
  DEBUG("========================================\n");
}


void postTransmission()   //Set up call back function9
{
  digitalWrite(MAX485_RE_NEG, LOW);
  digitalWrite(MAX485_DE, LOW);
}

void preTransmission()  //Set up call back function
{
  digitalWrite(MAX485_RE_NEG, HIGH);
  digitalWrite(MAX485_DE, HIGH);
}



void readMeterData:: conversion(void* ptr,uint8_t dataType,uint8_t program)
{
  float pfVal=0.0;
  if(program == 1)
  {
    DEBUG("multiply by 1000 program 1 ");

    if(dataType==1)
      *(uint16_t*)ptr*=1000;
    else if (dataType == 2) 
      *(float*)ptr *= 1000;
    else if (dataType == 3)
      *(uint32_t*)ptr *= 1000;
    else if (dataType == 4)
      *(uint64_t*)ptr *= 1000;
  }
  else if(program == 2)
  {
    

    if (dataType == 2)
    {
      DEBUG("tempfloat :"); DEBUG(*(float*)ptr);
      powerfactorcalculation(ptr);

    } 

  }
  else if (program == 3)
  {
    DEBUG("div by 10 program 3 ");
    if(dataType==1)
      *(uint16_t*)ptr/=10;
    else if (dataType == 2) 
      *(float*)ptr/= 10;
    else if (dataType == 3)
      *(uint32_t*)ptr/= 10;
    else if (dataType == 4)
      *(uint64_t*)ptr/= 10;

  }
  
}


void readMeterData::powerfactorcalculation(void *vdrptr) //power factor calculation for each phase as per IEEE
{
  DEBUG("pf cal function for schenider meter");

  float tempfloat=0.0;
  DEBUG("tempfloat :"); DEBUG(tempfloat);

  if (*(float*)vdrptr > 1)
  {
    tempfloat = 2 - *(float*)vdrptr;
  }
  else if (*(float*)vdrptr < -1)
  {
    tempfloat = -2 - *(float*)vdrptr;
    //PF is leading
  }

  DEBUG("temp float val: ");DEBUG(tempfloat);

  *(float*)vdrptr = tempfloat;
}


void readMeterData::readModbusJson(uint8_t slaveNum)
{
  DEBUG("\n=========================================================================================");
  DEBUG("|                           MODBUS READ CYCLE START                                     |");
  DEBUG("|=======================================================================================|");
  DEBUG("| Slave | Addr  | Type | VPin       | Raw Data (Hex)     | Final Value      |");
  DEBUG("|-------|-------|------|------------|--------------------|------------------|");

  // --- FIX: Declare common variables *once* ---
  DynamicJsonDocument docJson1(4096); // Increased size for safety
  JsonArray metersArray = docJson1.to<JsonArray>();
  JsonObject meterData;
  JsonObject phaseQty;
  String jsonString = "";
  // --- END FIX ---

  // Local variables for table printing
  char rawHexStr[20];
  char finalValStr[20];
  String vPinName;

  #if HARDCODE_ENERGY_DATA == 1
      DEBUG("| [TEST MODE ACTIVE] Using hardcoded data. skipping real Modbus reads.           |");
      DEBUG("==================================================================================");
      // ... (Keep your hardcoded test logic here if needed, or remove if not using anymore) ...
      metersArray = docJson1.to<JsonArray>();
      meterData = metersArray.createNestedObject();
      meterData["slave_id"] = 1;
      if (rtcManager.isReady()) {
          DateTime now = rtcManager.now();
          char updatetime[20] = {0};
          sprintf(updatetime, "%04d-%02d-%02d %02d:%02d:%02d", now.year(), now.month(), now.day(),now.hour(), now.minute(), now.second());
          meterData["updatetime"] = updatetime;
      } else { meterData["updatetime"] = "2025-10-30 16:10:00"; }
      meterData["V3"] = String(240.5 + (random(0, 200) / 100.0), 2);
      meterData["V1"] = String(1.25 + (random(0, 50) / 100.0), 2);
      meterData["V2"] = String(0.95 + (random(0, 5) / 100.0), 2);
      meterData["V0"] = 12345.67 + (millis() / 10000.0);
       readDataFlag=0;

  #else // Real Modbus Logic
    readDataFlag=1;
    uint8_t result;
    uint8_t numRegToRead=0;
    bool modpollError=0;
    void *vp;
    float floatValue;
    byte slaveFailCount=0;
    byte count=0;
    bool timeOutFlag=0;
    bool onceSetFlag;
    uint8_t timeOutCnt=0;
    const uint8_t noOfTimeout=2;
    bool cnt=true;
    uint16_t plcData=0;
    uint32_t value_32=0;
    uint64_t value_64=0;

    for (byte slave = 0; slave < slaveNum; slave++)
    {
      onceSetFlag=1;
      count=0;
      timeOutCnt=0;
      // Serial.printf("slave : %d\n",dBot.slaveIdArray[slave]); // <-- Removed, covered by table
      node.begin(dBot.slaveIdArray[slave],Serial2);

      if(dBot.wifiStatus) dBot.deviceContinue();

      uint8_t i,j;
      for(i=0,j=0;i<mtrparam[slave].size;i++)
      {
        // DEBUG("reg Address: " );DEBUG(mtrparam[slave].regAddr[i]); // <-- Removed redundant debugs
        
        if(mtrparam[slave].dataType[i]==3) numRegToRead=2;
        else numRegToRead=mtrparam[slave].dataType[i];

        // --- READ MODBUS REGISTERS ---
        if(mtrparam[slave].regType[i]==1)      result = node.readCoils(mtrparam[slave].regAddr[i],numRegToRead);
        else if(mtrparam[slave].regType[i]==2) result = node.readDiscreteInputs(mtrparam[slave].regAddr[i],numRegToRead);
        else if(mtrparam[slave].regType[i]==3) result = node.readHoldingRegisters(mtrparam[slave].regAddr[i],numRegToRead);
        else if(mtrparam[slave].regType[i]==4) result = node.readInputRegisters(mtrparam[slave].regAddr[i],numRegToRead);
        
        delay(200); // Wait for response

        uint64_t checkStartTimer = millis();
        uint64_t checkEndTimer = checkStartTimer + modbusTimeOut;

        while (result!=node.ku8MBSuccess)
        {
            checkStartTimer=millis();
            // ... (Keep existing error handling switch-case here, it's good for deep debugging) ...
             switch (result) {
                case node.ku8MBIllegalFunction: DEBUG("[Modbus] Illegal function"); modpollError=1; break;
                case node.ku8MBIllegalDataAddress: DEBUG("[Modbus] Illegal data address"); modpollError=1; break;
                case node.ku8MBIllegalDataValue: DEBUG("[Modbus] Illegal data value"); modpollError=1; break;
                case node.ku8MBSlaveDeviceFailure: DEBUG("[Modbus] Slave device failure"); modpollError=1; break;
                case node.ku8MBInvalidSlaveID: DEBUG("[Modbus] Invalid Slave ID"); modpollError=1; break;
                case node.ku8MBInvalidFunction: DEBUG("[Modbus] Invalid function"); modpollError=1; break;
                case node.ku8MBResponseTimedOut: /* DEBUG("[Modbus] Response timed out"); */ break;
                case node.ku8MBInvalidCRC: DEBUG("[Modbus] Invalid CRC"); modpollError=1; break;
                default: DEBUG("[Modbus] Unknown error"); modpollError=1; break;
            }

            if(modpollError) break;

            // Retry logic
            if(mtrparam[slave].regType[i]==1)      result = node.readCoils(mtrparam[slave].regAddr[i],numRegToRead);
            else if(mtrparam[slave].regType[i]==2) result = node.readDiscreteInputs(mtrparam[slave].regAddr[i],numRegToRead);
            else if(mtrparam[slave].regType[i]==3) result = node.readHoldingRegisters(mtrparam[slave].regAddr[i],numRegToRead);
            else if(mtrparam[slave].regType[i]==4) result = node.readInputRegisters(mtrparam[slave].regAddr[i],numRegToRead);
            delay(200);

            if(checkEndTimer<=checkStartTimer) {
                timeOutFlag=1;
                timeOutCnt++;
                if(slaveNum == 1) break;
                else if(slaveFailCount==slaveNum) {
                    dBot.sentEnergyMeterData(noData);
                    docJson1.clear();
                    readDataFlag=0;
                    return;
                }
                break;
            }
        }

        // --- HANDLE ERRORS & TIMEOUTS ---
        if(modpollError || timeOutFlag) {
             // ... (Keep existing error continuation logic) ...
             // If error, print a failed row in the table
             Serial.printf("| %-5d | %-5d | %-4d | %-10s | [READ FAILED]        | --               |\n", 
                dBot.slaveIdArray[slave], mtrparam[slave].regAddr[i], mtrparam[slave].dataType[i], mtrparam[slave].vPins[j]);

             if (modpollError) {
                 modpollError=0;
                 // ... (logic to skip VPin index j correctly) ...
                  if(i != mtrparam[slave].size - 1) {
                    if(mtrparam[slave].noParam[j]==3) { count++; if(count < 3) continue; else { j++; count=0; if(!cnt) cnt=true; } }
                    else j++;
                    continue;
                  } else { break; }
             }
             if (timeOutFlag) {
                 timeOutFlag=0;
                 if(timeOutCnt < noOfTimeout) {
                    if(mtrparam[slave].noParam[j]==3) { count++; if(count < 3) { continue; } else { j++; count=0; if(!cnt) cnt=true; } }
                    else j++;
                    continue; 
                 } else {
                     slaveFailCount++; timeOutCnt=0; break; // Next slave
                 }
             }
        }
        timeOutCnt=0;

        // --- INITIALIZE NEW SLAVE OBJECT ---
        if (onceSetFlag) {
          onceSetFlag=0;
          meterData=metersArray.createNestedObject();
          if(dBot.storeDataToSd && rtcManager.isReady()) {
            DateTime now = rtcManager.now();
            char updatetime[20]={0};
            sprintf(updatetime, "%04d-%02d-%02d %02d:%02d:%02d", now.year(), now.month(), now.day(),now.hour(), now.minute(), now.second());
            meterData["updatetime"]=updatetime;
          }
          meterData["slave_id"]=dBot.slaveIdArray[slave];
        }

        // --- PROCESS DATA & PREPARE TABLE ROW ---
        vPinName = String(mtrparam[slave].vPins[j]);

        // 1. UINT16
        if(mtrparam[slave].dataType[i]==1) {
          plcData=node.getResponseBuffer(0);
          sprintf(rawHexStr, "0x%04X", plcData); // Capture Raw HEX
          vp=&plcData;
          if(mtrparam[slave].operation[i]!=0) conversion(vp,mtrparam[slave].dataType[i],mtrparam[slave].operation[i]);
          sprintf(finalValStr, "%u", *(uint16_t*)vp); // Capture Final Value
        }
        // 2. FLOAT
        else if(mtrparam[slave].dataType[i]==2) {
          if(mtrparam[slave].endian[i]==1) value_32=((uint32_t)node.getResponseBuffer(1) << 16) + node.getResponseBuffer(0);
          else if(mtrparam[slave].endian[i]==2) value_32= ((uint32_t)node.getResponseBuffer(0) << 16) + node.getResponseBuffer(1);
          
          sprintf(rawHexStr, "0x%08X", value_32); // Capture Raw HEX
          memcpy(&floatValue, &value_32, sizeof(floatValue));
          vp=&floatValue;
          if(mtrparam[slave].operation[i]!=0) conversion(vp,mtrparam[slave].dataType[i],mtrparam[slave].operation[i]);
          dtostrf(*(float*)vp, 1, 2, finalValStr); // Capture Final Float (2 decimal places)
        }
        // 3. UINT32
        else if(mtrparam[slave].dataType[i]==3) {
          if(mtrparam[slave].endian[i]==1) value_32=((uint32_t)node.getResponseBuffer(1) << 16) + node.getResponseBuffer(0);
          else if(mtrparam[slave].endian[i]==2) value_32= ((uint32_t)node.getResponseBuffer(0) << 16) + node.getResponseBuffer(1);
          
          sprintf(rawHexStr, "0x%08X", value_32); // Capture Raw HEX
          vp=&value_32;
          if(mtrparam[slave].operation[i]!=0) conversion(vp,mtrparam[slave].dataType[i],mtrparam[slave].operation[i]);
          sprintf(finalValStr, "%u", *(uint32_t*)vp); // Capture Final Value
        }
        // 4. UINT64
        else if(mtrparam[slave].dataType[i]==4) {
           value_64=0;
           // ... (Keep your existing 64-bit endianness logic here if needed, simplified for brevity below) ...
           // For now, just capturing the first 32 bits for HEX to save space, or use a custom print if needed.
           // Assuming standard iteration for now:
           for(byte idx=0; idx<numRegToRead; idx++) {
               value_64 |= ((uint64_t)node.getResponseBuffer(idx) << (idx*16)); 
           }
           sprintf(rawHexStr, "0x%08X...", (uint32_t)value_64); // Simplified HEX for 64-bit
           vp=&value_64;
           if(mtrparam[slave].operation[i]!=0) conversion(vp,mtrparam[slave].dataType[i],mtrparam[slave].operation[i]);
           // sprintf(finalValStr, "%llu", *(uint64_t*)vp); // Might need special handling depending on compiler
           strcpy(finalValStr, "UINT64_VAL"); 
        }

        // --- ADD TO JSON & PRINT TABLE ROW ---
        if(mtrparam[slave].noParam[j]==3) {
           if(cnt==true) { cnt=false; phaseQty=meterData[mtrparam[slave].vPins[j]].to<JsonObject>(); }
           
           String currentPhase = values[count];
           String fullVPin = vPinName + "(" + currentPhase + ")";
           
           // Print Table Row for this phase
           Serial.printf("| %-5d | %-5d | %-4d | %-10s | %-18s | %-16s |\n", 
                dBot.slaveIdArray[slave], mtrparam[slave].regAddr[i], mtrparam[slave].dataType[i], 
                fullVPin.c_str(), rawHexStr, finalValStr);

           // Add to JSON
           if(mtrparam[slave].dataType[i]==1)      phaseQty[currentPhase]=String(*(uint16_t*)vp);
           else if(mtrparam[slave].dataType[i]==2) phaseQty[currentPhase]=String(*(float*)vp,2);
           else if(mtrparam[slave].dataType[i]==3) phaseQty[currentPhase]=String(*(uint32_t*)vp);
           else                                    phaseQty[currentPhase]=(*(uint64_t*)vp);
           
           count++;
           if(count < 3) continue; 
           else { count=0; cnt=true; }
        } else {
           // Print Table Row for single value
           Serial.printf("| %-5d | %-5d | %-4d | %-10s | %-18s | %-16s |\n", 
                dBot.slaveIdArray[slave], mtrparam[slave].regAddr[i], mtrparam[slave].dataType[i], 
                vPinName.c_str(), rawHexStr, finalValStr);

           // Add to JSON
           if(mtrparam[slave].dataType[i]==1)      meterData[mtrparam[slave].vPins[j]]=String(*(uint16_t*)vp);
           else if(mtrparam[slave].dataType[i]==2) meterData[mtrparam[slave].vPins[j]]=String(*(float*)vp,2);
           else if(mtrparam[slave].dataType[i]==3) meterData[mtrparam[slave].vPins[j]]=String(*(uint32_t*)vp);
           else                                    meterData[mtrparam[slave].vPins[j]]=(*(uint64_t*)vp);
        }
        j++;
      } // End Register Loop
    } // End Slave Loop
  #endif

  serializeJson(docJson1, jsonString);

  DEBUG("|=======================================================================================|");
  DEBUG("|                                FINAL JSON OUTPUT                                      |");
  DEBUG("|=======================================================================================|");
  DEBUG(jsonString);
  DEBUG("|=======================================================================================|\n");

// [REPLACE IT WITH THIS NEW LOGIC]
  if(jsonString.length() > 0 && jsonString != "[]")
  {
      if(dBot.SendDataToServer)
      {
          // Check if SD storage is enabled AND card is working
          if(dBot.storeDataToSd && card.cardMounted) 
          {
              // --- NEW LOGIC (Point 1) ---
              // 1. Always store to SD card first.
              DEBUG("Saving energy data to SD card...");
              bool sdSaveSuccess = card.saveEnergyLog(jsonString);

              // 2. If save succeeded and WiFi is on, trigger immediate processing.
              if (sdSaveSuccess && dBot.wifiStatus) {
                  DEBUG("Energy saved. Triggering immediate SD processing...");
                  // This will trigger the LogManager to read from its read-file
                  // and attempt to send the data to the server.
                  card.processEnergyLogQueue(); // <-- ADD THIS
              } else if (!sdSaveSuccess) {
                  DEBUG("SD card save failed! Sending to server instead...");
                  dBot.sentEnergyMeterData(jsonString);
              } else {
                  DEBUG("Energy saved to SD (WiFi is offline). Will be sent later.");
              }
              // --- END NEW LOGIC ---
          }
          else if (dBot.wifiStatus) // Not storing to SD, but WiFi is on
          {
              // storeDataToSd is false, send directly to server
              DEBUG("SD storage disabled. Sending Energy data live...");
              dBot.sentEnergyMeterData(jsonString);
          }
          else
          {
              DEBUG("SD storage disabled and WiFi offline. Energy data lost.");
          }
      }
      else
      {
          DEBUG("!!sending data to server is blocked!!");
      }
  }

  jsonString.reserve(0);
  docJson1.clear();
  readDataFlag=0;
  
}


readMeterData energy;
