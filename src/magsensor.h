// bmp5.h:
//
// This file is part of the VSCP (https://www.vscp.org)
//
// The MIT License (MIT)
//
// Copyright © 2000-2026 Ake Hedman and contributors, the VSCP Project
// <info@vscp.org>
//
// Permission is hereby granted, free of charge, to any person obtaining a copy
// of this software and associated documentation files (the "Software"), to deal
// in the Software without restriction, including without limitation the rights
// to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
// copies of the Software, and to permit persons to whom the Software is
// furnished to do so, subject to the following conditions:
//
// The above copyright notice and this permission notice shall be included in
// all copies or substantial portions of the Software.
//
// THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
// IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
// FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
// AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
// LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
// OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
// SOFTWARE.
//
// ----------------------------------------------------------------------------
//  A Bosch BMM150 or BMM350 magnetometer on an I2C bus (or, the BMM150, an
//  SPI device), or a simulated one for tests. Each chip is read with Bosch
//  Sensortec's own Sensor API for it (bmm150sensor.cpp, bmm350sensor.cpp);
//  this class has what they share: the bus, the simulated sensor's registers
//  and the chip detection.
// ----------------------------------------------------------------------------

#if !defined(VSCP_MAGSENSOR_H__INCLUDED_)
#define VSCP_MAGSENSOR_H__INCLUDED_

#include <stdint.h>
#include <string>

#include "i2c.h"
#include "spi.h"

// A device that starts with this is a simulated sensor
#define MAG_SIMULATE "simulate:"

// A device that starts with this is on SPI
#define MAG_SPIDEV "/dev/spidev"

// The error of a chip that does not answer (the others are configuration
// errors)
#define MAG_NO_ANSWER "does not answer"

// The I2C addresses: BMM150 0x10-0x13 (CSB and SDO pins), BMM350 0x14 or
// 0x15 (ADSEL pin)
#define MAG_ADDRESS_BMM150_FIRST 0x10
#define MAG_ADDRESS_BMM150_LAST  0x13
#define MAG_ADDRESS_BMM150       0x13 // CSB and SDO high, as on most boards
#define MAG_ADDRESS_BMM350_LOW   0x14
#define MAG_ADDRESS_BMM350_HIGH  0x15

// The chip ids
#define MAG_CHIP_ID_BMM150 0x32 // Register 0x40
#define MAG_CHIP_ID_BMM350 0x33 // Register 0x00

// The chips
enum magChip { CHIP_AUTO = 0, CHIP_BMM150, CHIP_BMM350 };

// How the chip measures: more accuracy takes more power
enum magAccuracy {
  ACCURACY_LOW_POWER = 0, // BMM150 low power preset, BMM350 no averaging
  ACCURACY_REGULAR,       // BMM150 regular preset, BMM350 average of 2
  ACCURACY_ENHANCED,      // BMM150 enhanced regular preset, BMM350 average of 4
  ACCURACY_HIGH           // BMM150 high accuracy preset, BMM350 average of 8
};

///////////////////////////////////////////////////////////////////////////////
// mag_settings_t
//
// How the chip measures
//

struct mag_settings_t {
  magAccuracy accuracy;
};

///////////////////////////////////////////////////////////////////////////////
// mag_data_t
//
// A sample
//

struct mag_data_t {
  double x;           // µT
  double y;           // µT
  double z;           // µT
  bool bTemperature;  // The temperature is valid (BMM350 only)
  double temperature; // °C
};

///////////////////////////////////////////////////////////////////////////////
// CMag
//

class CMag {
public:
  virtual ~CMag(void);

  /*!
    @brief Make the sensor object for a chip and open its bus
    @param device The I2C bus (/dev/i2c-N), the SPI device (/dev/spidevB.C,
      BMM150 only) or a simulated sensor
    @param address The I2C address, not used with SPI
    @param chip The chip, or CHIP_AUTO to read the chip id (then a chip must
      answer)
    @param spiSpeed SPI clock in Hz
    @param errmsg Set to a description of the problem if it fails
      (MAG_NO_ANSWER if no chip answers)
    @return The sensor, or NULL
  */
  static CMag *create(const std::string &device, uint8_t address, magChip chip, uint32_t spiSpeed, std::string &errmsg);

  /*!
    @brief The chip of a name (auto, bmm150, bmm350)
    @return true if the name is one of them
  */
  static bool chipFromName(const std::string &name, magChip &chip);

  /*!
    @brief The name of a chip (BMM150, BMM350)
  */
  static const char *chipName(magChip chip);

  /*!
    @brief The default I2C address of a chip (0x14 for CHIP_AUTO)
  */
  static uint8_t defaultAddress(magChip chip);

  /*!
    @brief Set the chip up to measure all the time
    @param settings How to measure
    @param errmsg Set to a description of the problem if it fails
    @return true on success
  */
  virtual bool init(const mag_settings_t &settings, std::string &errmsg) = 0;

  /*!
    @brief Read the latest sample
    @param data The sample
    @return true if the chip answered
  */
  virtual bool readData(mag_data_t &data) = 0;

  /*!
    @brief Time between the chip's samples (ms)
  */
  virtual int samplePeriod(void) const = 0;

  /*!
    @brief Close the sensor
  */
  void close(void);

  /*!
    @brief Check that init() has been done
  */
  bool isInitialized(void) const { return m_bInitialized; }

  /*!
    @brief Forget the init (the chip must be set up again)
  */
  void setUninitialized(void) { m_bInitialized = false; }

  /*!
    @brief The chip
  */
  magChip getChip(void) const { return m_chip; }

  /*!
    @brief The chip name
  */
  const char *chipName(void) const { return chipName(m_chip); }

  /*!
    @brief True if the sensor is on an SPI bus
  */
  bool isSpi(void) const { return BUS_SPI == m_bus; }

protected:
  CMag(magChip chip);

  /*!
    @brief Open the bus (or set up the simulated sensor)
  */
  bool openBus(const std::string &device, uint8_t address, uint32_t spiSpeed, std::string &errmsg);

  /*!
    @brief Find out which chip answers at an address from its chip id
    @param pbus The sensor whose bus is used
    @param address The I2C address: 0x10-0x13 is a BMM150, 0x14 or 0x15 a
      BMM350
    @param chip Set to the chip
    @param errmsg Set to a description of the problem if it fails
    @return true if it is one of the chips
  */
  static bool identify(CMag *pbus, uint8_t address, magChip &chip, std::string &errmsg);

  /*!
    @brief Read the chip id of a BMM150 (register 0x40). It answers only out
      of suspend: if the power control bit is off and the register holds
      nothing else, the bit is set, and put back if it is not a BMM150.
    @return false if nothing answers
  */
  static bool bmm150Id(CMag *pbus, uint8_t &id);

  /*!
    @brief Read the chip id of a BMM350 (register 0x00, after two dummy
      bytes)
    @return false if nothing answers
  */
  static bool bmm350Id(CMag *pbus, uint8_t &id);

  // The bus functions of the Bosch APIs (intf_ptr is the CMag). Both APIs
  // use this signature, with int8_t results.
  static int8_t busRead(uint8_t reg, uint8_t *pdata, uint32_t len, void *intf_ptr);
  static int8_t busWrite(uint8_t reg, const uint8_t *pdata, uint32_t len, void *intf_ptr);
  static void busDelay(uint32_t period, void *intf_ptr);

  /*!
    @brief Simulated sensor: the registers after power on or a soft reset
  */
  virtual void simReset(void) = 0;

  /*!
    @brief Simulated sensor: a register was written (the default stores it)
  */
  virtual void simWrite(uint8_t reg, uint8_t value) { m_simRegs[reg] = value; }

  /*!
    @brief Simulated sensor: the bytes a read from a register gives (the
      default: the registers from reg on)
  */
  virtual void simRead(uint8_t reg, uint8_t *pdata, uint32_t len);

  enum busType { BUS_I2C, BUS_SPI, BUS_SIM };

  magChip m_chip;            // The chip
  std::string m_device;      // Device name
  uint8_t m_address;         // I2C address
  busType m_bus;             // The kind of bus
  CI2c m_i2c;                // The I2C bus
  CSpi m_spi;                // The SPI bus
  bool m_bOpen;              // True when open
  bool m_bInitialized;       // True when set up for measurements
  mag_settings_t m_settings; // Settings of the last init

  // Simulated sensor
  bool m_bSimPresent;      // It answers
  double m_simField[3];    // Magnetic flux density (µT)
  double m_simTemperature; // °C
  uint8_t m_simRegs[256];  // The registers
  friend class CMagProbe;
};

// The chips (in their own files, each with its Bosch API)
CMag *
newBmm150(void);
CMag *
newBmm350(void);

#endif
