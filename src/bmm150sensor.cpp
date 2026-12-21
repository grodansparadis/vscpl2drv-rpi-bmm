// bmm150sensor.cpp:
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
//  The BMM150, read with Bosch Sensortec's BMM150 Sensor API
//  (https://github.com/boschsensortec/BMM150_SensorAPI), BSD-3-Clause, as in
//  Bosch's examples: a preset mode, then normal mode, and the compensated
//  readings in µT (the API is built with BMM150_USE_FLOATING_POINT). The
//  BMM150 has no temperature output.
// ----------------------------------------------------------------------------

#include <cmath>

#include <string.h>

#include "bmm150.h"

#include "magsensor.h"

// The simulated sensor's trim values (in the range of real chips) and Hall
// resistance
#define SIM_DIG_X1   0
#define SIM_DIG_Y1   0
#define SIM_DIG_Z4   0
#define SIM_DIG_X2   26
#define SIM_DIG_Y2   26
#define SIM_DIG_Z2   763
#define SIM_DIG_Z1   24747
#define SIM_DIG_XYZ1 7053
#define SIM_DIG_Z3   0
#define SIM_DIG_XY2  (-3)
#define SIM_DIG_XY1  29
#define SIM_RHALL    6800

// The registers after a reset: sleep mode at 10 Hz
#define SIM_OP_MODE_RESET 0x06

class CBmm150 : public CMag {
public:
  CBmm150(void)
    : CMag(CHIP_BMM150)
  {
    memset(&m_dev, 0, sizeof(m_dev));
  }
  ~CBmm150(void)
  {
    if (m_bOpen && m_bInitialized) {
      struct bmm150_settings s;
      memset(&s, 0, sizeof(s));
      s.pwr_mode = BMM150_POWERMODE_SUSPEND;
      bmm150_set_op_mode(&s, &m_dev);
    }
  }
  bool init(const mag_settings_t &settings, std::string &errmsg);
  bool readData(mag_data_t &data);
  int samplePeriod(void) const { return (ACCURACY_HIGH == m_settings.accuracy) ? 50 : 100; }

protected:
  void simReset(void);
  void simWrite(uint8_t reg, uint8_t value);
  void simRead(uint8_t reg, uint8_t *pdata, uint32_t len);

private:
  void simData(void);
  struct bmm150_dev m_dev;
};

CMag *
newBmm150(void)
{
  return new CBmm150();
}

///////////////////////////////////////////////////////////////////////////////
// init
//

bool
CBmm150::init(const mag_settings_t &settings, std::string &errmsg)
{
  m_bInitialized = false;
  m_settings     = settings;
  memset(&m_dev, 0, sizeof(m_dev));
  m_dev.intf     = isSpi() ? BMM150_SPI_INTF : BMM150_I2C_INTF;
  m_dev.read     = busRead;
  m_dev.write    = busWrite;
  m_dev.delay_us = busDelay;
  m_dev.intf_ptr = this;

  auto failed = [&](const char *what, int8_t rslt) {
    if (BMM150_E_COM_FAIL == rslt) {
      errmsg = MAG_NO_ANSWER;
    }
    else {
      errmsg = std::string("failed in ") + what + " (BMM150 API error " + std::to_string(rslt) + ")";
    }
    return false;
  };

  // Out of suspend, check the chip id and read the trim values. A wrong
  // chip id is not an error of bmm150_init(): it leaves chip_id at 0.
  int8_t rslt = bmm150_init(&m_dev);
  if (BMM150_OK != rslt) {
    return failed("bmm150_init", rslt);
  }
  if (MAG_CHIP_ID_BMM150 != m_dev.chip_id) {
    uint8_t id = 0;
    bmm150_get_regs(BMM150_REG_CHIP_ID, &id, 1, &m_dev);
    char buf[80];
    snprintf(buf, sizeof(buf), "is not a BMM150 (chip id 0x%02X)", id);
    errmsg = buf;
    return false;
  }

  // As in Bosch's examples: a preset mode, then normal mode
  struct bmm150_settings s;
  memset(&s, 0, sizeof(s));
  switch (settings.accuracy) {
    case ACCURACY_LOW_POWER:
      s.preset_mode = BMM150_PRESETMODE_LOWPOWER;
      break;
    case ACCURACY_ENHANCED:
      s.preset_mode = BMM150_PRESETMODE_ENHANCED;
      break;
    case ACCURACY_HIGH:
      s.preset_mode = BMM150_PRESETMODE_HIGHACCURACY;
      break;
    default:
      s.preset_mode = BMM150_PRESETMODE_REGULAR;
      break;
  }
  rslt = bmm150_set_presetmode(&s, &m_dev);
  if (BMM150_OK != rslt) {
    return failed("bmm150_set_presetmode", rslt);
  }
  s.pwr_mode = BMM150_POWERMODE_NORMAL;
  rslt       = bmm150_set_op_mode(&s, &m_dev);
  if (BMM150_OK != rslt) {
    return failed("bmm150_set_op_mode", rslt);
  }

  m_bInitialized = true;
  return true;
}

///////////////////////////////////////////////////////////////////////////////
// readData
//

bool
CBmm150::readData(mag_data_t &data)
{
  memset(&data, 0, sizeof(data));
  if (!m_bInitialized) {
    return false;
  }
  struct bmm150_mag_data d;
  if (BMM150_OK != bmm150_read_mag_data(&d, &m_dev)) {
    return false;
  }
  data.x            = d.x;
  data.y            = d.y;
  data.z            = d.z;
  data.bTemperature = false;
  return true;
}

///////////////////////////////////////////////////////////////////////////////
// simReset
//
// After power on the chip is in suspend: only the power control register
// answers.
//

void
CBmm150::simReset(void)
{
  memset(m_simRegs, 0, sizeof(m_simRegs));
  m_simRegs[BMM150_REG_OP_MODE]  = SIM_OP_MODE_RESET;
  m_simRegs[BMM150_DIG_X1]       = static_cast<uint8_t>(SIM_DIG_X1);
  m_simRegs[BMM150_DIG_Y1]       = static_cast<uint8_t>(SIM_DIG_Y1);
  m_simRegs[BMM150_DIG_Z4_LSB]   = static_cast<uint8_t>(SIM_DIG_Z4 & 0xFF);
  m_simRegs[BMM150_DIG_Z4_MSB]   = static_cast<uint8_t>((SIM_DIG_Z4 >> 8) & 0xFF);
  m_simRegs[BMM150_DIG_X2]       = static_cast<uint8_t>(SIM_DIG_X2);
  m_simRegs[BMM150_DIG_Y2]       = static_cast<uint8_t>(SIM_DIG_Y2);
  m_simRegs[BMM150_DIG_Z2_LSB]   = static_cast<uint8_t>(SIM_DIG_Z2 & 0xFF);
  m_simRegs[BMM150_DIG_Z2_MSB]   = static_cast<uint8_t>((SIM_DIG_Z2 >> 8) & 0xFF);
  m_simRegs[BMM150_DIG_Z1_LSB]   = static_cast<uint8_t>(SIM_DIG_Z1 & 0xFF);
  m_simRegs[BMM150_DIG_Z1_MSB]   = static_cast<uint8_t>((SIM_DIG_Z1 >> 8) & 0xFF);
  m_simRegs[BMM150_DIG_XYZ1_LSB] = static_cast<uint8_t>(SIM_DIG_XYZ1 & 0xFF);
  m_simRegs[BMM150_DIG_XYZ1_MSB] = static_cast<uint8_t>((SIM_DIG_XYZ1 >> 8) & 0x7F);
  m_simRegs[BMM150_DIG_Z3_LSB]   = static_cast<uint8_t>(SIM_DIG_Z3 & 0xFF);
  m_simRegs[BMM150_DIG_Z3_MSB]   = static_cast<uint8_t>((SIM_DIG_Z3 >> 8) & 0xFF);
  m_simRegs[BMM150_DIG_XY2]      = static_cast<uint8_t>(SIM_DIG_XY2);
  m_simRegs[BMM150_DIG_XY1]      = static_cast<uint8_t>(SIM_DIG_XY1);
}

///////////////////////////////////////////////////////////////////////////////
// simWrite
//

void
CBmm150::simWrite(uint8_t reg, uint8_t value)
{
  if (BMM150_REG_POWER_CONTROL == reg) {
    if (value & 0x82) {
      // Soft reset: the registers go back to their reset values, the power
      // control bit is kept
      uint8_t pc = m_simRegs[BMM150_REG_POWER_CONTROL];
      simReset();
      m_simRegs[BMM150_REG_POWER_CONTROL] = pc & 0x01;
      return;
    }
    m_simRegs[reg] = value & 0x01;
    if (0 == (value & 0x01)) {
      // Suspend: the settings are lost
      simReset();
    }
    return;
  }
  if (0 == (m_simRegs[BMM150_REG_POWER_CONTROL] & 0x01)) {
    return; // Suspend
  }
  if ((reg >= BMM150_REG_CHIP_ID) && (reg <= BMM150_REG_INTERRUPT_STATUS)) {
    return; // Read only
  }
  m_simRegs[reg] = value;
}

///////////////////////////////////////////////////////////////////////////////
// simRead
//

void
CBmm150::simRead(uint8_t reg, uint8_t *pdata, uint32_t len)
{
  bool bOn = 0 != (m_simRegs[BMM150_REG_POWER_CONTROL] & 0x01);
  if (bOn) {
    simData();
  }
  for (uint32_t i = 0; i < len; i++) {
    uint8_t r = static_cast<uint8_t>(reg + i);
    if (BMM150_REG_POWER_CONTROL == r) {
      pdata[i] = m_simRegs[r];
    }
    else if (!bOn) {
      pdata[i] = 0; // Suspend: only the power control register answers
    }
    else if (BMM150_REG_CHIP_ID == r) {
      pdata[i] = MAG_CHIP_ID_BMM150;
    }
    else {
      pdata[i] = m_simRegs[r];
    }
  }
}

///////////////////////////////////////////////////////////////////////////////
// simData
//
// In normal mode, the raw values that Bosch's compensation (with the
// simulated trim values) turns into the field the sensor was given.
//

void
CBmm150::simData(void)
{
  if (0 != (m_simRegs[BMM150_REG_OP_MODE] & BMM150_OP_MODE_MSK)) {
    return; // Not in normal mode
  }

  // compensate_x() and compensate_y() of the API, solved for the raw value
  double r0  = static_cast<double>(SIM_DIG_XYZ1) * 16384.0 / SIM_RHALL - 16384.0;
  double c2  = SIM_DIG_XY2 * (r0 * r0 / 268435456.0) + r0 * SIM_DIG_XY1 / 16384.0;
  auto rawXY = [&](double field, int dig1, int dig2) {
    double raw = (field * 16.0 - dig1 * 8.0) * 8192.0 / ((c2 + 256.0) * (dig2 + 160.0));
    long r     = lround(raw);
    return (r > 4095) ? 4095 : ((r < -4095) ? -4095 : r);
  };
  long x = rawXY(m_simField[0], SIM_DIG_X1, SIM_DIG_X2);
  long y = rawXY(m_simField[1], SIM_DIG_Y1, SIM_DIG_Y2);

  // compensate_z(), solved for the raw value
  double z2 = static_cast<double>(SIM_DIG_Z3) * (SIM_RHALL - SIM_DIG_XYZ1);
  double z4 = SIM_DIG_Z2 + static_cast<double>(SIM_DIG_Z1) * SIM_RHALL / 32768.0;
  long z    = lround((m_simField[2] * 16.0 * 4.0 * z4 + z2) / 131072.0 + SIM_DIG_Z4);
  z         = (z > 16383) ? 16383 : ((z < -16383) ? -16383 : z);

  uint32_t ux = static_cast<uint32_t>(x), uy = static_cast<uint32_t>(y), uz = static_cast<uint32_t>(z);
  m_simRegs[BMM150_REG_DATA_X_LSB]     = static_cast<uint8_t>((ux & 0x1F) << 3);
  m_simRegs[BMM150_REG_DATA_X_LSB + 1] = static_cast<uint8_t>((ux >> 5) & 0xFF);
  m_simRegs[BMM150_REG_DATA_X_LSB + 2] = static_cast<uint8_t>((uy & 0x1F) << 3);
  m_simRegs[BMM150_REG_DATA_X_LSB + 3] = static_cast<uint8_t>((uy >> 5) & 0xFF);
  m_simRegs[BMM150_REG_DATA_X_LSB + 4] = static_cast<uint8_t>((uz & 0x7F) << 1);
  m_simRegs[BMM150_REG_DATA_X_LSB + 5] = static_cast<uint8_t>((uz >> 7) & 0xFF);
  // Hall resistance, with the data ready bit
  m_simRegs[BMM150_REG_DATA_READY_STATUS]     = static_cast<uint8_t>(((SIM_RHALL & 0x3F) << 2) | 0x01);
  m_simRegs[BMM150_REG_DATA_READY_STATUS + 1] = static_cast<uint8_t>((SIM_RHALL >> 6) & 0xFF);
}
