#pragma once
/*
 * Desktopia motherboard – pin map extracted from desktopia.kicad_sch (RJ11 / RS-485 HMI version)
 * ---------------------------------------------------------------------------
 * MCU: RP2040 (U4, QFN-56), 12 MHz crystal, 3.3 V I/O (U9). Numbers below are GPIO numbers (GPn).
 * (QFN pin / schematic net in the comments). No pin is 5 V tolerant: every input on this board is at 3.3 V.
 * Chosen for the PCB (U4 rotated 180°): each group sits on the side of the QFN that faces its block.
 */
#include <Arduino.h>

// The PC simulation (firmware/sim) runs both boards on one pin array: it moves this board's pins out of the way.
#ifndef BOARD_PIN_OFFSET
#define BOARD_PIN_OFFSET 0
#endif

namespace pins {

// --- Motor command: on-board H-bridge (through JP2-JP5) and connector J6 (1 = Mdir, 2 = Mpwm, 3 = GND),
//     10k pull-downs R24 / R26
constexpr uint8_t MOTOR_PWM = 17 + BOARD_PIN_OFFSET;    // GP17 – pin 28 – net Mpwm – PWM slice 0, channel B
constexpr uint8_t MOTOR_DIR = 16 + BOARD_PIN_OFFSET;    // GP16 – pin 27 – net Mdir

// --- Motor driver supply: HIGH = Q5 (P-MOSFET high-side switch) feeds J5 and the bridge. Pull-down R22.
constexpr uint8_t MOTOR_POWER = 20 + BOARD_PIN_OFFSET;  // GP20 – pin 31 – net MOTOR_PWR

// --- DRV8701E (U7), not driven by this firmware yet: nSLEEP stays low (its pull-down), the bridge sleeps
constexpr uint8_t BRIDGE_NSLEEP = 18 + BOARD_PIN_OFFSET;   // GP18 – pin 29 – net nSLEEP
constexpr uint8_t BRIDGE_NFAULT = 19 + BOARD_PIN_OFFSET;   // GP19 – pin 30 – net nFAULT (open drain)

// --- INA226 alert: open drain, active low, 4.7k pull-up R25 to +3V3, 100 pF filter C23
constexpr uint8_t I_ALERT = 27 + BOARD_PIN_OFFSET;      // GP27 – pin 39 – net I_ALERT

// --- HMI board link: RS-485 transceiver U5 (SP3485EN, 3.3 V), RJ11 jack J4. UART1
constexpr uint8_t RS485_RX = 9 + BOARD_PIN_OFFSET;      // GP9  – pin 12 – net RX, U5 RO (UART1 RX)
constexpr uint8_t RS485_DE = 8 + BOARD_PIN_OFFSET;      // GP8  – pin 11 – net DE, U5 DE and /RE tied: HIGH = drive the bus
constexpr uint8_t RS485_TX = 4 + BOARD_PIN_OFFSET;      // GP4  – pin 6  – net TX, U5 DI (UART1 TX)

// --- Two I2C buses, one per sensor: a sensor holding its bus low cannot block the other one
//   ToF: VL53L1CB U3 (0x29) on the 2.8 V side of the BSS138 level shifters Q1 / Q2, R1 / R5 pull-ups on the 3.3 V side
constexpr uint8_t TOF_SDA = 12 + BOARD_PIN_OFFSET;      // GP12 – pin 15 – net TOF_SDA (I2C0)
constexpr uint8_t TOF_SCL = 13 + BOARD_PIN_OFFSET;      // GP13 – pin 16 – net TOF_SCL (I2C0)
//   Current monitor: INA226 U6 (0x40), R33 / R34 pull-ups
constexpr uint8_t INA_SDA = 26 + BOARD_PIN_OFFSET;      // GP26 – pin 38 – net INA_SDA (I2C1)
constexpr uint8_t INA_SCL = 23 + BOARD_PIN_OFFSET;      // GP23 – pin 35 – net INA_SCL (I2C1)

// --- Not used by this firmware
//   GP11 (pin 14) = TOF_INT: VL53L1CB GPIO1 (data ready) through the level shifter Q3, R10 10k pull-up to +3V3
//   GP0-GP3, GP5-GP7, GP10, GP14, GP15, GP21, GP22, GP24, GP25, GP28, GP29: not connected
//   SWD: not brought out. BOOT1 pulls QSPI_SS low (USB bootloader), RST1 pulls RUN low.

// RP2040 function table: I2C SDA on GP4k (I2C0) or GP4k+2 (I2C1), SCL one above; UART TX on GP4k, RX on GP4k+1,
// UART0 for GP0-3, 12-19, 28-29 and UART1 for GP4-11, 20-27. Returns the controller, -1 if the pin cannot do it.
constexpr int gpio(uint8_t pin) { return pin - BOARD_PIN_OFFSET; }
constexpr int i2cOfSda(uint8_t pin) { return gpio(pin) % 4 == 0 ? 0 : gpio(pin) % 4 == 2 ? 1 : -1; }
constexpr int i2cOfScl(uint8_t pin) { return gpio(pin) % 4 == 1 ? 0 : gpio(pin) % 4 == 3 ? 1 : -1; }
constexpr int uartOf(uint8_t pin) { return (gpio(pin) / 4 + 1) / 2 % 2; }
constexpr int uartOfTx(uint8_t pin) { return gpio(pin) % 4 == 0 ? uartOf(pin) : -1; }
constexpr int uartOfRx(uint8_t pin) { return gpio(pin) % 4 == 1 ? uartOf(pin) : -1; }

}  // namespace pins

// Peripheral instance of each bus (arduino-pico: Wire = I2C0, Wire1 = I2C1, Serial1 = UART0, Serial2 = UART1).
// Moving a pin to another controller during routing means changing the instance here: checked at compile time.
#define TOF_WIRE   Wire
#define INA_WIRE   Wire1
#define HMI_SERIAL Serial2
static_assert(pins::i2cOfSda(pins::TOF_SDA) == 0 && pins::i2cOfScl(pins::TOF_SCL) == 0,
              "TOF_SDA / TOF_SCL are not I2C0 pins: change TOF_WIRE");
static_assert(pins::i2cOfSda(pins::INA_SDA) == 1 && pins::i2cOfScl(pins::INA_SCL) == 1,
              "INA_SDA / INA_SCL are not I2C1 pins: change INA_WIRE");
static_assert(pins::uartOfTx(pins::RS485_TX) == 1 && pins::uartOfRx(pins::RS485_RX) == 1,
              "RS485_TX / RS485_RX are not UART1 pins: change HMI_SERIAL");
