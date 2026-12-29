#pragma once
// Host-side stand-in for the STM32duino VL53L1X driver: same method names as the ones the firmware calls.
#include <stdint.h>
#include "Wire.h"
struct SimTof;                               // implemented by the simulator
extern SimTof* g_simTof;
int8_t simTofCall(const TwoWire* bus, const char* what);   // 0 when the sensor answers on this bus; flags a violation if not
void simTofReady(uint8_t* r);
void simTofStatus(uint8_t* s);
void simTofDistance(uint16_t* d);
void simTofClear();
int8_t simTofRdByte(uint16_t index, uint8_t* data);
int8_t simTofWrByte(uint16_t index, uint8_t data);
class VL53L1X {
 public:
  VL53L1X(TwoWire* bus, int) : _bus(bus) {}
  int begin() { return 0; }
  int8_t VL53L1X_BootState(uint8_t* s) { *s = 1; return simTofCall(_bus, "BootState"); }
  int8_t VL53L1X_SensorInit() { simTofWrByte(0x2E, 0); simTofWrByte(0x2F, 0); return simTofCall(_bus, "SensorInit"); }   // default config: 1V8 pads
  int8_t VL53L1X_GetSensorId(uint16_t* id) { *id = 0xEACC; return simTofCall(_bus, "GetSensorId"); }
  int8_t VL53L1X_SetDistanceMode(uint16_t) { return simTofCall(_bus, "SetDistanceMode"); }
  int8_t VL53L1X_SetTimingBudgetInMs(uint16_t) { return simTofCall(_bus, "SetTimingBudget"); }
  int8_t VL53L1X_SetInterMeasurementInMs(uint16_t) { return simTofCall(_bus, "SetInterMeasurement"); }
  int8_t VL53L1X_StartRanging() { return simTofCall(_bus, "StartRanging"); }
  int8_t VL53L1X_CheckForDataReady(uint8_t* r) { int8_t e = simTofCall(_bus, "CheckForDataReady"); simTofReady(r); return e; }
  int8_t VL53L1X_GetRangeStatus(uint8_t* s) { int8_t e = simTofCall(_bus, "GetRangeStatus"); simTofStatus(s); return e; }
  int8_t VL53L1X_GetDistance(uint16_t* d) { int8_t e = simTofCall(_bus, "GetDistance"); simTofDistance(d); return e; }
  int8_t VL53L1X_ClearInterrupt() { simTofClear(); return simTofCall(_bus, "ClearInterrupt"); }

 protected:
  void* Device = nullptr;
  TwoWire* _bus;
  int8_t VL53L1X_RdByte(void*, uint16_t index, uint8_t* data) { int8_t e = simTofCall(_bus, "RdByte"); return e ? e : simTofRdByte(index, data); }
  int8_t VL53L1X_WrByte(void*, uint16_t index, uint8_t data) { int8_t e = simTofCall(_bus, "WrByte"); return e ? e : simTofWrByte(index, data); }
};
