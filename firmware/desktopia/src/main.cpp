/*
 * Desktopia – motorised standing desk controller, motherboard
 * RP2040 (Arduino framework: arduino-pico / PlatformIO)
 *
 * The screen and the buttons sit on the HMI board, which has its own RP2040 (firmware/desktopia_HMI/).
 * Both boards talk over RS-485 through an RJ11 cord (firmware/shared/hmi_link/hmi_protocol.h).
 *
 * One file per function:
 *   hmi_link      RS-485 master: screen content out,  buttons       debounce, short / long press
 *                 button levels in
 *   tof_sensor    VL53L1CB height through ST driver   motor         DIR + PWM, soft start / stop, driver supply
 *   current_monitor  INA226: I_ALERT line cuts the motor    presets   EEPROM (flash) storage   watchdog   failsafe
 *   desk_controller  state machine
 * All tunables: include/config.h. Pin map: include/board_pins.h.
 */
#include <Arduino.h>
#include <Wire.h>
#include <hardware/gpio.h>

#include "board_pins.h"
#include "buttons.h"
#include "config.h"
#include "current_monitor.h"
#include "debug.h"
#include "desk_controller.h"
#include "hmi_link.h"
#include "motor.h"
#include "presets.h"
#include "tof_sensor.h"
#include "watchdog.h"

static HmiLink hmiLink(HMI_SERIAL, pins::RS485_DE);
static Buttons buttons;
static TofSensor tof;
static Motor motor;
static Presets presets;
static CurrentMonitor current;
static DeskController controller(hmiLink, buttons, tof, motor, presets, current);

// One I2C bus per sensor (board_pins.h): the ToF and the INA226 never share a bus.
static void startI2c(TwoWire& bus, uint8_t sda, uint8_t scl) {
  bus.setSDA(sda);
  bus.setSCL(scl);
  bus.begin();                                     // 3.3k pull-ups on the board; the internal ones too
  bus.setClock(I2C_CLOCK_HZ);
  bus.setTimeout(I2C_TIMEOUT_MS, true);            // a stuck I2C bus can never freeze the loop
}

void setup() {
  motor.begin();                                   // first: PWM low, DIR defined, driver supply off – nothing may move
  DBG_BEGIN();

  hmiLink.begin();                                 // transceiver listening before the UART drives its TX pin
  HMI_SERIAL.setTX(pins::RS485_TX);
  HMI_SERIAL.setRX(pins::RS485_RX);
  HMI_SERIAL.begin(hmi::kBaud);
  gpio_pull_up(pins::RS485_RX);                    // RO floats while this board drives the bus (DE = /RE high)

  startI2c(TOF_WIRE, pins::TOF_SDA, pins::TOF_SCL); // R1 / R5, level shifters to the 2.8 V sensor
  startI2c(INA_WIRE, pins::INA_SDA, pins::INA_SCL); // R33 / R34: a ToF holding its bus cannot blind the current monitor

  presets.begin();
  current.begin();                                 // INA226 alert limit + I_ALERT interrupt, before anything can move
  tof.begin();                                     // if it fails the controller keeps retrying while the motor is stopped
  controller.begin(millis(), watchdog::lastResetWasWatchdog());

  watchdog::begin();                               // last: nothing blocking remains after this point
  DBGLN(F("ready"));
}

void loop() {
  watchdog::kick();
  uint32_t now = millis();
  controller.update(now);
  hmiLink.update(controller.ui(), now);
}
