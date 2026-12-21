// bmm350sensor.cpp:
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
//  The BMM350, read with Bosch Sensortec's BMM350 Sensor API
//  (https://github.com/boschsensortec/BMM350_SensorAPI), BSD-3-Clause, as in
//  Bosch's normal mode example: reset, OTP dump and magnetic reset
//  (bmm350_init), the data rate and averaging, all axes, normal mode, and the
//  compensated readings in µT and °C. The BMM350 has I2C (and I3C), no SPI.
// ----------------------------------------------------------------------------

#include <cmath>

#include <string.h>

#include "bmm350.h"

#include "magsensor.h"

// The simulated sensor's calibration (OTP), as the integers the chip stores
#define SIM_T_OFF    3    // / 5 °C
#define SIM_T_SENS   (-4) // / 512
#define SIM_OFF_X    5    // µT
#define SIM_OFF_Y    (-3)
#define SIM_OFF_Z    2
#define SIM_SENS_X   3 // / 256
#define SIM_SENS_Y   (-2)
#define SIM_SENS_Z   4
#define SIM_TCO_X    2 // / 32
#define SIM_TCO_Y    (-1)
#define SIM_TCO_Z    1
#define SIM_TCS_X    5 // / 16384
#define SIM_TCS_Y    (-3)
#define SIM_TCS_Z    2
#define SIM_DUT_T0   512 // / 512 + 23 °C
#define SIM_CROSS_XY 2   // / 800
#define SIM_CROSS_YX (-1)
#define SIM_CROSS_ZX 3
#define SIM_CROSS_ZY (-2)

// The simulated sensor's power mode bit in PMU_CMD_STATUS_0
#define SIM_STATUS_NORMAL 0x08

class CBmm350 : public CMag {
public:
  CBmm350(void)
    : CMag(CHIP_BMM350)
  {
    memset(&m_dev, 0, sizeof(m_dev));
    memset(m_simOtp, 0, sizeof(m_simOtp));
  }
  ~CBmm350(void)
  {
    if (m_bOpen && m_bInitialized) {
      bmm350_set_powermode(BMM350_SUSPEND_MODE, &m_dev);
    }
  }
  bool init(const mag_settings_t &settings, std::string &errmsg);
  bool readData(mag_data_t &data);
  int samplePeriod(void) const { return 40; } // 25 Hz

protected:
  void simReset(void);
  void simWrite(uint8_t reg, uint8_t value);
  void simRead(uint8_t reg, uint8_t *pdata, uint32_t len);

private:
  void simData(void);
  struct bmm350_dev m_dev;
  uint16_t m_simOtp[BMM350_OTP_DATA_LENGTH]; // Simulated sensor: OTP words
};

CMag *
newBmm350(void)
{
  return new CBmm350();
}

///////////////////////////////////////////////////////////////////////////////
// init
//

bool
CBmm350::init(const mag_settings_t &settings, std::string &errmsg)
{
  m_bInitialized = false;
  m_settings     = settings;
  memset(&m_dev, 0, sizeof(m_dev));
  m_dev.read     = busRead;
  m_dev.write    = busWrite;
  m_dev.delay_us = busDelay;
  m_dev.intf_ptr = this;

  auto failed = [&](const char *what, int8_t rslt) {
    if (BMM350_E_COM_FAIL == rslt) {
      errmsg = MAG_NO_ANSWER;
    }
    else {
      errmsg = std::string("failed in ") + what + " (BMM350 API error " + std::to_string(rslt) + ")";
    }
    return false;
  };

  // Soft reset, chip id, calibration from the OTP and magnetic reset
  int8_t rslt = bmm350_init(&m_dev);
  if ((BMM350_OK == rslt) || (BMM350_E_DEV_NOT_FOUND == rslt)) {
    if (MAG_CHIP_ID_BMM350 != m_dev.chip_id) {
      char buf[80];
      snprintf(buf, sizeof(buf), "is not a BMM350 (chip id 0x%02X)", m_dev.chip_id);
      errmsg = buf;
      return false;
    }
  }
  if (BMM350_OK != rslt) {
    return failed("bmm350_init", rslt);
  }

  // As in Bosch's normal mode example, at 25 Hz
  enum bmm350_performance_parameters avg;
  switch (settings.accuracy) {
    case ACCURACY_LOW_POWER:
      avg = BMM350_NO_AVERAGING;
      break;
    case ACCURACY_ENHANCED:
      avg = BMM350_AVERAGING_4;
      break;
    case ACCURACY_HIGH:
      avg = BMM350_AVERAGING_8;
      break;
    default:
      avg = BMM350_AVERAGING_2;
      break;
  }
  rslt = bmm350_set_odr_performance(BMM350_DATA_RATE_25HZ, avg, &m_dev);
  if (BMM350_OK != rslt) {
    return failed("bmm350_set_odr_performance", rslt);
  }
  rslt = bmm350_enable_axes(BMM350_X_EN, BMM350_Y_EN, BMM350_Z_EN, &m_dev);
  if (BMM350_OK != rslt) {
    return failed("bmm350_enable_axes", rslt);
  }
  rslt = bmm350_set_powermode(BMM350_NORMAL_MODE, &m_dev);
  if (BMM350_OK != rslt) {
    return failed("bmm350_set_powermode", rslt);
  }

  m_bInitialized = true;
  return true;
}

///////////////////////////////////////////////////////////////////////////////
// readData
//

bool
CBmm350::readData(mag_data_t &data)
{
  memset(&data, 0, sizeof(data));
  if (!m_bInitialized) {
    return false;
  }
  struct bmm350_mag_temp_data d;
  if (BMM350_OK != bmm350_get_compensated_mag_xyz_temp_data(&d, &m_dev)) {
    return false;
  }
  data.x            = d.x;
  data.y            = d.y;
  data.z            = d.z;
  data.bTemperature = true;
  data.temperature  = d.temperature;
  return true;
}

///////////////////////////////////////////////////////////////////////////////
// simReset
//

void
CBmm350::simReset(void)
{
  memset(m_simRegs, 0, sizeof(m_simRegs));
  m_simRegs[BMM350_REG_CHIP_ID]         = MAG_CHIP_ID_BMM350;
  m_simRegs[BMM350_REG_PMU_CMD_AXIS_EN] = BMM350_EN_XYZ_MSK;

  // The calibration words, packed as update_mag_off_sens() of the API reads
  // them
  auto b = [](int v) { return static_cast<uint16_t>(v & 0xFF); };
  memset(m_simOtp, 0, sizeof(m_simOtp));
  uint16_t offX                  = static_cast<uint16_t>(SIM_OFF_X & 0x0FFF);
  uint16_t offY                  = static_cast<uint16_t>(SIM_OFF_Y & 0x0FFF);
  uint16_t offZ                  = static_cast<uint16_t>(SIM_OFF_Z & 0x0FFF);
  m_simOtp[BMM350_TEMP_OFF_SENS] = static_cast<uint16_t>((b(SIM_T_SENS) << 8) | b(SIM_T_OFF));
  m_simOtp[BMM350_MAG_OFFSET_X]  = static_cast<uint16_t>(offX | ((offY & 0x0F00) << 4));
  m_simOtp[BMM350_MAG_OFFSET_Y]  = static_cast<uint16_t>((offY & 0x00FF) | (offZ & 0x0F00));
  m_simOtp[BMM350_MAG_OFFSET_Z]  = static_cast<uint16_t>((offZ & 0x00FF) | (b(SIM_SENS_X) << 8));
  m_simOtp[BMM350_MAG_SENS_Y]    = static_cast<uint16_t>(b(SIM_SENS_Y) | (b(SIM_SENS_Z) << 8));
  m_simOtp[BMM350_MAG_TCO_X]     = static_cast<uint16_t>(b(SIM_TCO_X) | (b(SIM_TCS_X) << 8));
  m_simOtp[BMM350_MAG_TCO_Y]     = static_cast<uint16_t>(b(SIM_TCO_Y) | (b(SIM_TCS_Y) << 8));
  m_simOtp[BMM350_MAG_TCO_Z]     = static_cast<uint16_t>(b(SIM_TCO_Z) | (b(SIM_TCS_Z) << 8));
  m_simOtp[BMM350_CROSS_X_Y]     = static_cast<uint16_t>(b(SIM_CROSS_XY) | (b(SIM_CROSS_YX) << 8));
  m_simOtp[BMM350_CROSS_Z_X]     = static_cast<uint16_t>(b(SIM_CROSS_ZX) | (b(SIM_CROSS_ZY) << 8));
  m_simOtp[BMM350_MAG_DUT_T_0]   = static_cast<uint16_t>(SIM_DUT_T0);
}

///////////////////////////////////////////////////////////////////////////////
// simWrite
//

void
CBmm350::simWrite(uint8_t reg, uint8_t value)
{
  switch (reg) {

    case BMM350_REG_CMD:
      if (BMM350_CMD_SOFTRESET == value) {
        simReset();
      }
      return;

    case BMM350_REG_OTP_CMD_REG:
      // A word read puts the word in the data registers; every command is
      // done at once
      if (BMM350_OTP_CMD_DIR_READ == (value & BMM350_OTP_CMD_MSK)) {
        uint16_t w                             = m_simOtp[value & BMM350_OTP_WORD_ADDR_MSK];
        m_simRegs[BMM350_REG_OTP_DATA_MSB_REG] = static_cast<uint8_t>(w >> 8);
        m_simRegs[BMM350_REG_OTP_DATA_LSB_REG] = static_cast<uint8_t>(w & 0xFF);
      }
      m_simRegs[BMM350_REG_OTP_STATUS_REG] = BMM350_OTP_STATUS_CMD_DONE;
      m_simRegs[reg]                       = value;
      return;

    case BMM350_REG_PMU_CMD: {
      // The status has the last command and whether the chip is in normal
      // mode (normal mode stays on with a new data rate)
      bool bNormal   = (BMM350_PMU_CMD_NM == value) || ((BMM350_PMU_CMD_UPD_OAE == value) &&
                                                      (m_simRegs[BMM350_REG_PMU_CMD_STATUS_0] & SIM_STATUS_NORMAL));
      m_simRegs[reg] = value;
      m_simRegs[BMM350_REG_PMU_CMD_STATUS_0] =
        static_cast<uint8_t>(((value & 0x07) << BMM350_PMU_CMD_VALUE_POS) | (bNormal ? SIM_STATUS_NORMAL : 0));
      return;
    }

    case BMM350_REG_CHIP_ID:
    case BMM350_REG_PMU_CMD_STATUS_0:
    case BMM350_REG_OTP_DATA_MSB_REG:
    case BMM350_REG_OTP_DATA_LSB_REG:
    case BMM350_REG_OTP_STATUS_REG:
      return; // Read only

    default:
      if ((reg >= BMM350_REG_INT_STATUS) && (reg <= BMM350_REG_SENSORTIME_MSB)) {
        return; // Read only
      }
      m_simRegs[reg] = value;
      return;
  }
}

///////////////////////////////////////////////////////////////////////////////
// simRead
//
// An I2C read gives two dummy bytes, then the registers
//

void
CBmm350::simRead(uint8_t reg, uint8_t *pdata, uint32_t len)
{
  simData();
  for (uint32_t i = 0; i < len; i++) {
    pdata[i] = (i < BMM350_DUMMY_BYTES) ? 0 : m_simRegs[(reg + i - BMM350_DUMMY_BYTES) & 0xFF];
  }
}

///////////////////////////////////////////////////////////////////////////////
// simData
//
// In normal mode, the raw values that Bosch's compensation (with the
// simulated calibration) turns into the field and temperature the sensor was
// given.
//

void
CBmm350::simData(void)
{
  if (0 == (m_simRegs[BMM350_REG_PMU_CMD_STATUS_0] & SIM_STATUS_NORMAL)) {
    return;
  }

  // The raw value to µT and °C factors of update_default_coefiecents()
  const double power = 1000000.0 / 1048576.0;
  const double lut   = 0.714607238769531;
  const double adc   = 1 / 1.5;
  const double kxy   = power / (14.55 * 19.46 * adc * lut);
  const double kz    = power / (9.0 * 31.0 * adc * lut);
  const double kt    = 1 / (0.00204 * adc * lut * 1048576);

  // The temperature: (1 + t_sens) * (raw * kt - 25.49) + t_offs
  double tSens = SIM_T_SENS / 512.0;
  double tOffs = SIM_T_OFF / 5.0;
  double rawT  = ((m_simTemperature - tOffs) / (1 + tSens) + 25.49) / kt;

  // Before the cross axis compensation
  double cxy = SIM_CROSS_XY / 800.0, cyx = SIM_CROSS_YX / 800.0;
  double czx = SIM_CROSS_ZX / 800.0, czy = SIM_CROSS_ZY / 800.0;
  double X = m_simField[0], Y = m_simField[1], Z = m_simField[2];
  double v[3];
  v[0] = X + cxy * Y;
  v[1] = Y + cyx * X;
  v[2] = Z - (v[0] * (cyx * czy - czx) - v[1] * (czy - cxy * czx)) / (1 - cyx * cxy);

  // Before the offset, sensitivity and temperature compensation
  const double sens[3] = { SIM_SENS_X / 256.0, SIM_SENS_Y / 256.0, SIM_SENS_Z / 256.0 };
  const double offs[3] = { SIM_OFF_X, SIM_OFF_Y, SIM_OFF_Z };
  const double tco[3]  = { SIM_TCO_X / 32.0, SIM_TCO_Y / 32.0, SIM_TCO_Z / 32.0 };
  const double tcs[3]  = { SIM_TCS_X / 16384.0, SIM_TCS_Y / 16384.0, SIM_TCS_Z / 16384.0 };
  const double k[3]    = { kxy, kxy, kz };
  double dT            = m_simTemperature - (SIM_DUT_T0 / 512.0 + 23.0);
  long raw[4];
  for (int i = 0; i < 3; i++) {
    double u = v[i] * (1 + tcs[i] * dT) - tco[i] * dT - offs[i];
    raw[i]   = lround(u / (1 + sens[i]) / k[i]);
  }
  raw[3] = lround(rawT);

  for (int i = 0; i < 4; i++) {
    uint32_t u                                   = static_cast<uint32_t>(raw[i]) & 0xFFFFFF;
    m_simRegs[BMM350_REG_MAG_X_XLSB + 3 * i]     = static_cast<uint8_t>(u & 0xFF);
    m_simRegs[BMM350_REG_MAG_X_XLSB + 3 * i + 1] = static_cast<uint8_t>((u >> 8) & 0xFF);
    m_simRegs[BMM350_REG_MAG_X_XLSB + 3 * i + 2] = static_cast<uint8_t>((u >> 16) & 0xFF);
  }
  m_simRegs[BMM350_REG_INT_STATUS] = BMM350_DRDY_DATA_REG_MSK;
}
