// magsensor.cpp:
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
//  What the magnetometers share: the I2C and SPI buses the Bosch APIs are
//  given, the simulated sensor's registers, and finding out which chip is at
//  an address.
// ----------------------------------------------------------------------------

#include <chrono>
#include <cmath>
#include <thread>
#include <vector>

#include <stdlib.h>
#include <string.h>

#include "magsensor.h"

// BMM150 registers the chip detection uses
#define BMM150_PROBE_REG_CHIP_ID       0x40
#define BMM150_PROBE_REG_POWER_CONTROL 0x4B

// BMM350: an I2C read gives two dummy bytes first
#define BMM350_PROBE_DUMMY_BYTES 2

///////////////////////////////////////////////////////////////////////////////
// CMagProbe
//
// Only reads the chip id
//

class CMagProbe : public CMag {
public:
  CMagProbe(void)
    : CMag(CHIP_AUTO)
  {
  }
  bool init(const mag_settings_t &, std::string &errmsg)
  {
    errmsg = "is not a known chip";
    return false;
  }
  bool readData(mag_data_t &) { return false; }
  int samplePeriod(void) const { return 100; }
  bool open(const std::string &device, uint8_t address, uint32_t spiSpeed, std::string &errmsg)
  {
    return openBus(device, address, spiSpeed, errmsg);
  }

protected:
  void simReset(void) {}
};

///////////////////////////////////////////////////////////////////////////////
// Constructor
//

CMag::CMag(magChip chip)
{
  m_chip              = chip;
  m_address           = 0;
  m_bus               = BUS_I2C;
  m_bOpen             = false;
  m_bInitialized      = false;
  m_settings.accuracy = ACCURACY_REGULAR;
  m_bSimPresent       = false;
  m_simField[0]       = 0;
  m_simField[1]       = 0;
  m_simField[2]       = 0;
  m_simTemperature    = 25;
  memset(m_simRegs, 0, sizeof(m_simRegs));
}

///////////////////////////////////////////////////////////////////////////////
// Destructor
//

CMag::~CMag(void)
{
  close();
}

///////////////////////////////////////////////////////////////////////////////
// chipFromName
//

bool
CMag::chipFromName(const std::string &name, magChip &chip)
{
  std::string lower;
  for (char c : name) {
    lower += static_cast<char>(tolower(static_cast<unsigned char>(c)));
  }
  if ("auto" == lower) {
    chip = CHIP_AUTO;
  }
  else if ("bmm150" == lower) {
    chip = CHIP_BMM150;
  }
  else if ("bmm350" == lower) {
    chip = CHIP_BMM350;
  }
  else {
    return false;
  }
  return true;
}

///////////////////////////////////////////////////////////////////////////////
// chipName
//

const char *
CMag::chipName(magChip chip)
{
  switch (chip) {
    case CHIP_BMM150:
      return "BMM150";
    case CHIP_BMM350:
      return "BMM350";
    default:
      return "unknown chip";
  }
}

///////////////////////////////////////////////////////////////////////////////
// defaultAddress
//

uint8_t
CMag::defaultAddress(magChip chip)
{
  return (CHIP_BMM150 == chip) ? MAG_ADDRESS_BMM150 : MAG_ADDRESS_BMM350_LOW;
}

///////////////////////////////////////////////////////////////////////////////
// create
//

CMag *
CMag::create(const std::string &device, uint8_t address, magChip chip, uint32_t spiSpeed, std::string &errmsg)
{
  bool bSpi = (0 == device.rfind(MAG_SPIDEV, 0));
  if (bSpi && (CHIP_BMM350 == chip)) {
    errmsg = "is an SPI device, and the BMM350 has no SPI (I2C only)";
    return NULL;
  }

  // A chip to be found from its chip id must be at one of the chips'
  // addresses (on I2C)
  bool bAddress = ((address >= MAG_ADDRESS_BMM150_FIRST) && (address <= MAG_ADDRESS_BMM150_LAST)) ||
                  (MAG_ADDRESS_BMM350_LOW == address) || (MAG_ADDRESS_BMM350_HIGH == address);
  if ((CHIP_AUTO == chip) && !bSpi && !bAddress) {
    char buf[120];
    snprintf(buf, sizeof(buf), "has address 0x%02X: a BMM150 is at 0x10-0x13 and a BMM350 at 0x14 or 0x15", address);
    errmsg = buf;
    return NULL;
  }

  // Simulated sensor: "simulate:<x µT>,<y µT>,<z µT>[,<°C>][,<chip>]" (it
  // answers at the chip's default address: 0x13 for a BMM150, 0x14 for a
  // BMM350) or "simulate:none" (no sensor: it does not answer)
  if (0 == device.rfind(MAG_SIMULATE, 0)) {
    std::string what = device.substr(strlen(MAG_SIMULATE));
    magChip simChip  = (CHIP_AUTO == chip) ? CHIP_BMM350 : chip;
    bool bPresent    = false;
    double v[4]      = { 0, 0, 0, 25 };
    if ("none" != what) {
      std::vector<std::string> parts;
      size_t start = 0;
      while (true) {
        size_t pos = what.find(',', start);
        parts.push_back(what.substr(start, (std::string::npos == pos) ? std::string::npos : pos - start));
        if (std::string::npos == pos) {
          break;
        }
        start = pos + 1;
      }
      magChip named;
      if (!parts.empty() && chipFromName(parts.back(), named) && (CHIP_AUTO != named)) {
        if ((CHIP_AUTO != chip) && (named != chip)) {
          errmsg = "is a simulated " + std::string(chipName(named)) + ", not a " + chipName(chip);
          return NULL;
        }
        simChip = named;
        parts.pop_back();
      }
      bool ok = (parts.size() >= 3) && (parts.size() <= 4);
      for (size_t i = 0; ok && (i < parts.size()); i++) {
        char *pend = NULL;
        v[i]       = strtod(parts[i].c_str(), &pend);
        ok         = !parts[i].empty() && (NULL != pend) && (0 == *pend);
      }
      ok = ok && (fabs(v[0]) <= 1300) && (fabs(v[1]) <= 1300) && (fabs(v[2]) <= 2000) && (v[3] >= -40) && (v[3] <= 85);
      if (!ok) {
        errmsg = "'" + device +
                 "' is not a simulated sensor (simulate:<x µT>,<y µT>,<z µT>[,<°C>][,bmm150|bmm350], "
                 "x and y -1300-1300 µT, z -2000-2000 µT and -40-85 °C, or simulate:none)";
        return NULL;
      }
      bPresent = (defaultAddress(simChip) == address);
    }
    if ((CHIP_AUTO == chip) && !bPresent) {
      errmsg = MAG_NO_ANSWER;
      return NULL;
    }

    CMag *p = (CHIP_BMM150 == simChip) ? newBmm150() : newBmm350();
    if (!p->openBus(device, address, spiSpeed, errmsg)) {
      delete p;
      return NULL;
    }
    p->m_bSimPresent    = bPresent;
    p->m_simField[0]    = v[0];
    p->m_simField[1]    = v[1];
    p->m_simField[2]    = v[2];
    p->m_simTemperature = v[3];
    p->simReset();

    // The chip is found as a real one is
    magChip found = CHIP_AUTO;
    if ((CHIP_AUTO == chip) && !identify(p, address, found, errmsg)) {
      delete p;
      return NULL;
    }
    return p;
  }

  // The chip id tells which chip it is. On SPI it can only be a BMM150.
  if ((CHIP_AUTO == chip) && bSpi) {
    chip = CHIP_BMM150;
  }
  if (CHIP_AUTO == chip) {
    CMagProbe probe;
    if (!probe.open(device, address, spiSpeed, errmsg) || !identify(&probe, address, chip, errmsg)) {
      return NULL;
    }
  }

  CMag *p = (CHIP_BMM150 == chip) ? newBmm150() : newBmm350();
  if (!p->openBus(device, address, spiSpeed, errmsg)) {
    delete p;
    return NULL;
  }
  return p;
}

///////////////////////////////////////////////////////////////////////////////
// bmm150Id
//

bool
CMag::bmm150Id(CMag *pbus, uint8_t &id)
{
  id         = 0;
  uint8_t pc = 0;
  if (0 != busRead(BMM150_PROBE_REG_POWER_CONTROL, &pc, 1, pbus)) {
    return false;
  }
  if (0 == (pc & 0x01)) {
    if (0 != (pc & 0x7E)) {
      return true; // Not a BMM150: bits 1-6 are always 0 there
    }
    uint8_t on = 0x01;
    if (0 != busWrite(BMM150_PROBE_REG_POWER_CONTROL, &on, 1, pbus)) {
      return false;
    }
    busDelay(3000, pbus);
  }
  if (0 != busRead(BMM150_PROBE_REG_CHIP_ID, &id, 1, pbus)) {
    return false;
  }
  if ((MAG_CHIP_ID_BMM150 != id) && (0 == (pc & 0x01))) {
    busWrite(BMM150_PROBE_REG_POWER_CONTROL, &pc, 1, pbus);
  }
  return true;
}

///////////////////////////////////////////////////////////////////////////////
// bmm350Id
//

bool
CMag::bmm350Id(CMag *pbus, uint8_t &id)
{
  id                                        = 0;
  uint8_t buf[BMM350_PROBE_DUMMY_BYTES + 1] = { 0 };
  if (0 != busRead(0x00, buf, sizeof(buf), pbus)) {
    return false;
  }
  id = buf[BMM350_PROBE_DUMMY_BYTES];
  return true;
}

///////////////////////////////////////////////////////////////////////////////
// identify
//

bool
CMag::identify(CMag *pbus, uint8_t address, magChip &chip, std::string &errmsg)
{
  bool b150 = (address >= MAG_ADDRESS_BMM150_FIRST) && (address <= MAG_ADDRESS_BMM150_LAST);
  bool b350 = (MAG_ADDRESS_BMM350_LOW == address) || (MAG_ADDRESS_BMM350_HIGH == address);
  if (!b150 && !b350) {
    char buf[120];
    snprintf(buf, sizeof(buf), "has address 0x%02X: a BMM150 is at 0x10-0x13 and a BMM350 at 0x14 or 0x15", address);
    errmsg = buf;
    return false;
  }
  uint8_t id = 0;
  if (!(b150 ? bmm150Id(pbus, id) : bmm350Id(pbus, id))) {
    errmsg = MAG_NO_ANSWER;
    return false;
  }
  if ((b150 ? MAG_CHIP_ID_BMM150 : MAG_CHIP_ID_BMM350) != id) {
    char buf[100];
    snprintf(buf, sizeof(buf), "has chip id 0x%02X: it is not a %s", id, b150 ? "BMM150" : "BMM350");
    errmsg = buf;
    return false;
  }
  chip = b150 ? CHIP_BMM150 : CHIP_BMM350;
  return true;
}

///////////////////////////////////////////////////////////////////////////////
// openBus
//

bool
CMag::openBus(const std::string &device, uint8_t address, uint32_t spiSpeed, std::string &errmsg)
{
  close();
  m_device       = device;
  m_address      = address;
  m_bInitialized = false;

  if (0 == device.rfind(MAG_SIMULATE, 0)) {
    m_bus   = BUS_SIM;
    m_bOpen = true;
    return true;
  }

  if (0 == device.rfind(MAG_SPIDEV, 0)) {
    m_bus = BUS_SPI;
    // SPI mode 0 (the BMM150 also takes mode 3)
    if (!m_spi.open(device, spiSpeed, 0, errmsg)) {
      return false;
    }
    m_bOpen = true;
    return true;
  }

  m_bus = BUS_I2C;
  if (!m_i2c.open(device, address, errmsg)) {
    return false;
  }
  m_bOpen = true;
  return true;
}

///////////////////////////////////////////////////////////////////////////////
// close
//

void
CMag::close(void)
{
  m_i2c.close();
  m_spi.close();
  m_bOpen        = false;
  m_bInitialized = false;
}

///////////////////////////////////////////////////////////////////////////////
// simRead
//

void
CMag::simRead(uint8_t reg, uint8_t *pdata, uint32_t len)
{
  for (uint32_t i = 0; i < len; i++) {
    pdata[i] = m_simRegs[(reg + i) & 0xFF];
  }
}

///////////////////////////////////////////////////////////////////////////////
// busRead
//

int8_t
CMag::busRead(uint8_t reg, uint8_t *pdata, uint32_t len, void *intf_ptr)
{
  CMag *p = static_cast<CMag *>(intf_ptr);
  if ((NULL == p) || !p->m_bOpen) {
    return -1;
  }

  switch (p->m_bus) {

    case BUS_SIM:
      if (!p->m_bSimPresent) {
        return -1;
      }
      p->simRead(reg, pdata, len);
      return 0;

    case BUS_SPI: {
      // The Bosch API has set the read bit of the register address
      std::vector<uint8_t> tx(len + 1, 0);
      std::vector<uint8_t> rx(len + 1, 0);
      tx[0] = reg;
      if (!p->m_spi.transfer(tx.data(), rx.data(), len + 1)) {
        return -1;
      }
      memcpy(pdata, rx.data() + 1, len);
      return 0;
    }

    default:
      return p->m_i2c.writeRead(&reg, 1, pdata, len) ? 0 : -1;
  }
}

///////////////////////////////////////////////////////////////////////////////
// busWrite
//

int8_t
CMag::busWrite(uint8_t reg, const uint8_t *pdata, uint32_t len, void *intf_ptr)
{
  CMag *p = static_cast<CMag *>(intf_ptr);
  if ((NULL == p) || !p->m_bOpen || (0 == len)) {
    return -1;
  }

  if (BUS_SIM == p->m_bus) {
    if (!p->m_bSimPresent) {
      return -1;
    }
    for (uint32_t i = 0; i < len; i++) {
      p->simWrite(static_cast<uint8_t>(reg + i), pdata[i]);
    }
    return 0;
  }

  // Consecutive registers from reg
  std::vector<uint8_t> buf(len + 1);
  buf[0] = reg;
  memcpy(buf.data() + 1, pdata, len);

  if (BUS_SPI == p->m_bus) {
    std::vector<uint8_t> rx(len + 1, 0);
    return p->m_spi.transfer(buf.data(), rx.data(), len + 1) ? 0 : -1;
  }
  return p->m_i2c.write(buf.data(), len + 1) ? 0 : -1;
}

///////////////////////////////////////////////////////////////////////////////
// busDelay
//

void
CMag::busDelay(uint32_t period, void *intf_ptr)
{
  CMag *p = static_cast<CMag *>(intf_ptr);
  if ((NULL != p) && (BUS_SIM == p->m_bus)) {
    return; // The simulated sensor is never busy
  }
  std::this_thread::sleep_for(std::chrono::microseconds(period));
}
