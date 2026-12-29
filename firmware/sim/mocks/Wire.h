#pragma once
#include <stdint.h>
#include <stddef.h>
class TwoWire {
 public:
  explicit TwoWire(uint8_t hw) : _hw(hw) {}
  uint8_t hwIndex() const { return _hw; }   // 0 = I2C0, 1 = I2C1
  void begin() {}
  void setClock(uint32_t) {}
  bool setSDA(uint8_t) { return true; }
  bool setSCL(uint8_t) { return true; }
  void setTimeout(uint32_t = 25, bool = false) {}
  void beginTransmission(uint8_t addr);
  size_t write(uint8_t b);
  uint8_t endTransmission(uint8_t sendStop = 1);
  uint8_t requestFrom(uint8_t addr, uint8_t qty);
  int read();
  int available();
 private:
  uint8_t _hw, _addr = 0, _tx[8], _txLen = 0, _rx[8], _rxLen = 0, _rxPos = 0;
  friend struct WireBackdoor;
};
extern TwoWire Wire, Wire1;
