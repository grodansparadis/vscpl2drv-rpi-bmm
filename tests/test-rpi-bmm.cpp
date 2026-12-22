// test-rpi-bmm.cpp
//
// Loads the driver through the VSCP Level II driver API (VSCPOpen, VSCPRead,
// VSCPClose) with simulated BMM150 and BMM350 sensors and checks the
// measurement events: the five measurements and their values, types, units
// and sensor indexes, the heading, offset and declination, the classes and
// codings, the temperature correction, the measurement settings (enable,
// index, guid-id), accuracy and average, the interval, autodetection and the
// error event of a sensor that does not answer.
//
// Usage: test-rpi-bmm <path to the driver shared library>
//
// This file is part of the VSCP (https://www.vscp.org)
//
// The MIT License (MIT)
//
// Copyright © 2000-2026 Ake Hedman and contributors, the VSCP Project
// <info@vscp.org>
//

#include <dlfcn.h>
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <chrono>
#include <string>
#include <vector>

#include <vscp.h>
#include <vscp-class.h>
#include <vscp-type.h>

// The driver API
typedef long (*fnOpen)(const char *, const char *);
typedef int (*fnClose)(long);
typedef int (*fnRead)(long, vscpEvent *, unsigned long);
typedef unsigned long (*fnGetVersion)(void);

static fnOpen pOpen;
static fnClose pClose;
static fnRead pRead;
static fnGetVersion pGetVersion;

static int g_failed = 0;
static int g_passed = 0;

// The driver's GUID
static const uint8_t g_guid[16] = { 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFC,
                                    0x11, 0x22, 0x33, 0x44, 0x55, 0x66, 0x00, 0x02 };

struct event_t {
  uint16_t vscp_class;
  uint16_t vscp_type;
  std::vector<uint8_t> data;
  uint8_t guid[16];
};

static void
check(bool ok, const std::string &what)
{
  if (ok) {
    g_passed++;
    printf("PASS: %s\n", what.c_str());
  }
  else {
    g_failed++;
    printf("FAIL: %s\n", what.c_str());
  }
}

// The driver configuration: no autodetection on the real I2C buses, a
// short interval, no logging
static std::string
config(const std::string &extra)
{
  return std::string("{ \"interval\" : 1, \"autodetect\" : false, ") + extra +
         ", \"logging\" : { \"console-enable-log\" : false, \"file-enable-log\" : false } }";
}

// Read one event from the driver. Returns false on timeout.
static bool
receive(long h, event_t &e, unsigned long timeout = 3000)
{
  vscpEvent ev;
  memset(&ev, 0, sizeof(ev));
  if (0 != pRead(h, &ev, timeout)) {
    return false;
  }
  e.vscp_class = ev.vscp_class;
  e.vscp_type  = ev.vscp_type;
  e.data.assign(ev.pdata, ev.pdata + ev.sizeData);
  memcpy(e.guid, ev.GUID, 16);
  delete[] ev.pdata;
  return true;
}

// Big endian (MSB first) float and double
static double
getFloat(const uint8_t *p)
{
  uint32_t u = ((uint32_t) p[0] << 24) | ((uint32_t) p[1] << 16) | ((uint32_t) p[2] << 8) | p[3];
  float f;
  memcpy(&f, &u, 4);
  return f;
}

static double
getDouble(const uint8_t *p)
{
  uint64_t u = 0;
  for (int i = 0; i < 8; i++) {
    u = (u << 8) | p[i];
  }
  double d;
  memcpy(&d, &u, 8);
  return d;
}

// All events of one reading: they come together, the next reading a
// second later
static std::vector<event_t>
reading(long h)
{
  std::vector<event_t> v;
  event_t e;
  if (!receive(h, e)) {
    return v;
  }
  v.push_back(e);
  while (receive(h, e, 300)) {
    v.push_back(e);
  }
  return v;
}

// Open the driver, take the events of its first reading, close it
static std::vector<event_t>
firstReading(const std::string &cfg)
{
  std::vector<event_t> v;
  long h = pOpen(config(cfg).c_str(), (const char *) g_guid);
  if (0 == h) {
    return v;
  }
  v = reading(h);
  pClose(h);
  return v;
}

// The event of a type and CLASS1.MEASUREMENT sensor index (or Level II index)
static const event_t *
find(const std::vector<event_t> &v, uint16_t type, int index)
{
  for (const event_t &e : v) {
    if (e.vscp_type != type) {
      continue;
    }
    int idx = -1;
    if (VSCP_CLASS1_MEASUREMENT == e.vscp_class) {
      idx = e.data[0] & 7;
    }
    else if ((VSCP_CLASS2_MEASUREMENT_FLOAT == e.vscp_class) || (VSCP_CLASS2_MEASUREMENT_STR == e.vscp_class) ||
             (VSCP_CLASS1_MEASUREZONE == e.vscp_class)) {
      idx = e.data[0];
    }
    if ((index < 0) || (idx == index)) {
      return &e;
    }
  }
  return NULL;
}

// A normalized integer (data coding byte, exponent byte, signed integer MSB
// first) of len bytes
static double
getNormalized(const uint8_t *p, size_t len)
{
  if (len < 3) {
    return NAN;
  }
  int64_t n = static_cast<int8_t>(p[2]);
  for (size_t i = 3; i < len; i++) {
    n = n * 256 + p[i];
  }
  double v = static_cast<double>(n);
  double f = pow(10.0, p[1] & 0x1F);
  return (p[1] & 0x80) ? v / f : v * f;
}

// The heading of the driver (degrees, 0-360)
static double
headingOf(double x, double y, double declination = 0)
{
  double h = atan2(y, x) * 180 / M_PI + declination;
  h        = fmod(h, 360);
  return (h < 0) ? h + 360 : h;
}

// The difference of two angles in degrees, across 0°/360°
static double
angleDiff(double a, double b)
{
  double d = fmod(fabs(a - b), 360);
  return (d > 180) ? 360 - d : d;
}

// A CLASS1.MEASUREMENT float angle event in degrees within tol
static bool
isAngle(const event_t *pe, double v, double tol)
{
  return (NULL != pe) && (VSCP_CLASS1_MEASUREMENT == pe->vscp_class) && (5 == pe->data.size()) &&
         (1 == ((pe->data[0] >> 3) & 3)) && (angleDiff(getFloat(&pe->data[1]), v) <= tol);
}

// A sensor with a field in µT (x, y, z), a temperature and a chip
static std::string
sensor(const std::string &sim, const std::string &extra = "")
{
  return "\"sensors\" : [ { \"device\" : \"simulate:" + sim + "\"" + (extra.empty() ? "" : ", " + extra) + " } ]";
}

// A CLASS1.MEASUREMENT float event: unit and value within tol
static bool
isNear(const event_t *pe, int unit, double v, double tol)
{
  return (NULL != pe) && (VSCP_CLASS1_MEASUREMENT == pe->vscp_class) && (5 == pe->data.size()) &&
         (0xA0 == (pe->data[0] & 0xE0)) && (unit == ((pe->data[0] >> 3) & 3)) &&
         (fabs(getFloat(&pe->data[1]) - v) <= tol);
}

// The field x, y, z (µT, sent in T) at indexes 0-2, and the heading at 3 (°)
static bool
isReading(const std::vector<event_t> &v, double x, double y, double z, double tolUT)
{
  return isNear(find(v, VSCP_TYPE_MEASUREMENT_MAGNETIC_FLUX_DENSITY, 0), 0, x * 1e-6, tolUT * 1e-6) &&
         isNear(find(v, VSCP_TYPE_MEASUREMENT_MAGNETIC_FLUX_DENSITY, 1), 0, y * 1e-6, tolUT * 1e-6) &&
         isNear(find(v, VSCP_TYPE_MEASUREMENT_MAGNETIC_FLUX_DENSITY, 2), 0, z * 1e-6, tolUT * 1e-6) &&
         isAngle(find(v, VSCP_TYPE_MEASUREMENT_ANGLE, 3), headingOf(x, y), 1.5);
}

int
main(int argc, char *argv[])
{
  // Unbuffered: if the test is stopped, what it printed is not lost
  setvbuf(stdout, NULL, _IONBF, 0);

  if (argc < 2) {
    fprintf(stderr, "Usage: %s <path to the driver>\n", argv[0]);
    return 2;
  }

  void *lib = dlopen(argv[1], RTLD_NOW);
  if (NULL == lib) {
    fprintf(stderr, "Failed to load %s: %s\n", argv[1], dlerror());
    return 2;
  }

  pOpen       = (fnOpen) dlsym(lib, "VSCPOpen");
  pClose      = (fnClose) dlsym(lib, "VSCPClose");
  pRead       = (fnRead) dlsym(lib, "VSCPRead");
  pGetVersion = (fnGetVersion) dlsym(lib, "VSCPGetVersion");
  if (!pOpen || !pClose || !pRead || !pGetVersion) {
    fprintf(stderr, "The driver does not have the Level II driver API\n");
    return 2;
  }
  printf("Driver version 0x%08lX\n", pGetVersion());

  std::vector<event_t> v;
  const event_t *pe;
  // A BMM350 (the simulated sensor's default chip), at 0x14
  const std::string sim = sensor("20,-5,-42,31");
  double heading        = headingOf(20, -5);

  // ---- The five measurements, CLASS1.MEASUREMENT float ----

  v = firstReading(sim);
  check(5 == v.size(), "Five measurement events in a reading");
  check(isNear(find(v, VSCP_TYPE_MEASUREMENT_MAGNETIC_FLUX_DENSITY, 0), 0, 20e-6, 0.02e-6),
        "Flux density x, index 0, T: 0.000020 (20 µT)");
  check(isNear(find(v, VSCP_TYPE_MEASUREMENT_MAGNETIC_FLUX_DENSITY, 1), 0, -5e-6, 0.02e-6),
        "Flux density y, index 1, T: -0.000005");
  check(isNear(find(v, VSCP_TYPE_MEASUREMENT_MAGNETIC_FLUX_DENSITY, 2), 0, -42e-6, 0.02e-6),
        "Flux density z, index 2, T: -0.000042");
  check(isNear(find(v, VSCP_TYPE_MEASUREMENT_ANGLE, 3), 1, heading, 0.1),
        "Heading, index 3, degree: " + std::to_string(heading));
  check(isNear(find(v, VSCP_TYPE_MEASUREMENT_TEMPERATURE, 4), 1, 31, 0.01), "Chip temperature, index 4, °C: 31");
  check((5 == v.size()) && (0 == memcmp(v[0].guid, g_guid, 16)), "The events have the driver's GUID");

  // ---- The chips ----

  v = firstReading(sensor("20,-5,-42,31,bmm150", "\"chip\" : \"bmm150\""));
  check((4 == v.size()) && isReading(v, 20, -5, -42, 0.2) && !find(v, VSCP_TYPE_MEASUREMENT_TEMPERATURE, -1),
        "BMM150 (\"chip\" : \"bmm150\", so at 0x13): the same reading within 0.2 µT, no temperature");

  v = firstReading(sensor("-300.5,1200,-1800,25,bmm150", "\"address\" : \"0x13\""));
  check((4 == v.size()) && isReading(v, -300.5, 1200, -1800, 0.2),
        "BMM150 found from its chip id at 0x13 (out of suspend first): -300.5, 1200, -1800 µT");

  v = firstReading(sensor("-1300,1300,2000,-40", "\"chip\" : \"bmm350\""));
  check((5 == v.size()) && isReading(v, -1300, 1300, 2000, 0.05) &&
          isNear(find(v, VSCP_TYPE_MEASUREMENT_TEMPERATURE, 4), 1, -40, 0.01),
        "BMM350 (\"chip\" : \"bmm350\"): -1300, 1300, 2000 µT, -40 °C");

  v = firstReading(sensor("0.25,-0.5,0.75,85"));
  check((4 == v.size()) && isNear(find(v, VSCP_TYPE_MEASUREMENT_MAGNETIC_FLUX_DENSITY, 0), 0, 0.25e-6, 0.01e-6) &&
          isNear(find(v, VSCP_TYPE_MEASUREMENT_MAGNETIC_FLUX_DENSITY, 1), 0, -0.5e-6, 0.01e-6) &&
          isNear(find(v, VSCP_TYPE_MEASUREMENT_MAGNETIC_FLUX_DENSITY, 2), 0, 0.75e-6, 0.01e-6) &&
          isNear(find(v, VSCP_TYPE_MEASUREMENT_TEMPERATURE, 4), 1, 85, 0.01),
        "BMM350: 0.25, -0.5, 0.75 µT (0.01 µT steps), 85 °C, and no heading (under 1 µT)");

  // ---- Heading ----

  struct {
    double x, y, h;
    const char *what;
  } headings[] = { { 30, 0, 0, "x to the north: 0°" },
                   { 0, 30, 90, "y to the north (x to the east): 90°" },
                   { -30, 0, 180, "x to the south: 180°" },
                   { 0, -30, 270, "x to the west: 270°" },
                   { 21.2, -21.2, 315, "x to the north-west: 315°" } };
  for (const auto &hd : headings) {
    v = firstReading(sensor(std::to_string(hd.x) + "," + std::to_string(hd.y) + ",-40"));
    check(isAngle(find(v, VSCP_TYPE_MEASUREMENT_ANGLE, 3), hd.h, 0.1), std::string("Heading, ") + hd.what);
  }

  v = firstReading(sensor("30,0,-40") + ", \"declination\" : 5.5");
  check(isNear(find(v, VSCP_TYPE_MEASUREMENT_ANGLE, 3), 1, 5.5, 0.1), "Declination 5.5°: heading 5.5°");

  v = firstReading(sensor("30,0,-40", "\"declination\" : -10"));
  check(isNear(find(v, VSCP_TYPE_MEASUREMENT_ANGLE, 3), 1, 350, 0.1), "Declination -10° on the sensor: heading 350°");

  v = firstReading(sensor("0.3,-0.4,-45"));
  check((4 == v.size()) && !find(v, VSCP_TYPE_MEASUREMENT_ANGLE, -1),
        "Horizontal field 0.5 µT (under 1 µT): no heading");

  v = firstReading(sim + ", \"angle-unit\" : \"radian\"");
  check(isNear(find(v, VSCP_TYPE_MEASUREMENT_ANGLE, 3), 0, heading * M_PI / 180, 0.002),
        "Angle unit radian: unit 0, " + std::to_string(heading * M_PI / 180) + " rad");

  v = firstReading(sensor("30,-5,-40") + ", \"offset\" : [ 10, -5, 2.5 ]");
  check(isReading(v, 20, 0, -42.5, 0.05), "Offset 10, -5, 2.5 µT: 20, 0, -42.5 µT, heading 0°");

  v = firstReading(sensor("30,-5,-40", "\"offset\" : [ 30, -35, 0 ]") + ", \"offset\" : [ 10, -5, 2.5 ]");
  check(isReading(v, 0, 30, -40, 0.05), "Offset of the sensor 30, -35, 0 µT: 0, 30, -40 µT, heading 90°");

  v = firstReading(sim + ", \"offset\" : [ 10, -5 ]");
  check(isReading(v, 20, -5, -42, 0.05), "Offset with two numbers is refused: no offset");

  // ---- Measurement settings ----

  const char *accuracies[] = { "low-power", "regular", "enhanced", "high" };
  for (const char *acc : accuracies) {
    v          = firstReading(sim + ", \"accuracy\" : \"" + acc + "\"");
    bool ok350 = (5 == v.size()) && isReading(v, 20, -5, -42, 0.05);
    v = firstReading(sensor("20,-5,-42,25,bmm150", "\"chip\" : \"bmm150\"") + ", \"accuracy\" : \"" + acc + "\"");
    check(ok350 && (4 == v.size()) && isReading(v, 20, -5, -42, 0.2),
          std::string("Accuracy ") + acc + ": the same reading, BMM350 and BMM150");
  }

  v = firstReading(sim + ", \"accuracy\" : \"best\"");
  check(5 == v.size(), "Accuracy \"best\" is refused: regular is used");

  v = firstReading(sim + ", \"average\" : 5");
  check((5 == v.size()) && isReading(v, 20, -5, -42, 0.05), "Average of 5 samples: the same reading");

  // ---- Settings ----

  v = firstReading(sim + ", \"flux-unit\" : \"gauss\"");
  check(isNear(find(v, VSCP_TYPE_MEASUREMENT_MAGNETIC_FLUX_DENSITY, 0), 1, 0.2, 0.0002) &&
          isNear(find(v, VSCP_TYPE_MEASUREMENT_MAGNETIC_FLUX_DENSITY, 2), 1, -0.42, 0.0002),
        "Flux unit gauss: unit 1, 0.2 G and -0.42 G");

  v = firstReading(sim + ", \"temperature-correction\" : 2.5");
  check(isNear(find(v, VSCP_TYPE_MEASUREMENT_TEMPERATURE, 4), 1, 28.5, 0.01), "Temperature correction 2.5: 28.5");

  v = firstReading(sim + ", \"temperature-unit\" : \"K\"");
  check(isNear(find(v, VSCP_TYPE_MEASUREMENT_TEMPERATURE, 4), 0, 304.15, 0.01), "Temperature unit K: 304.15 K, unit 0");

  v = firstReading(sim + ", \"temperature-unit\" : \"F\"");
  check(isNear(find(v, VSCP_TYPE_MEASUREMENT_TEMPERATURE, 4), 2, 87.8, 0.02), "Temperature unit F: 87.8 °F, unit 2");

  v  = firstReading(sim + ", \"measurements\" : { \"temperature\" : { \"index\" : 7, \"guid-id\" : 258 }, "
                          "\"heading\" : false, \"flux-density-z\" : { \"enable\" : false } }");
  pe = find(v, VSCP_TYPE_MEASUREMENT_TEMPERATURE, 7);
  check((3 == v.size()) && (NULL != pe) && (1 == pe->guid[14]) && (2 == pe->guid[15]) &&
          (0 == memcmp(pe->guid, g_guid, 14)) && !find(v, VSCP_TYPE_MEASUREMENT_ANGLE, -1) &&
          !find(v, VSCP_TYPE_MEASUREMENT_MAGNETIC_FLUX_DENSITY, 2),
        "Measurements: temperature index 7 with GUID id 0x0102; heading and z off");
  pe = find(v, VSCP_TYPE_MEASUREMENT_MAGNETIC_FLUX_DENSITY, 0);
  check((NULL != pe) && (0 == memcmp(pe->guid, g_guid, 16)), "... the others keep the driver's GUID");

  v  = firstReading(sensor("20,-5,-42,31", "\"index\" : 8, \"zone\" : 4, \"subzone\" : 5") + ", \"vscp-class\" : 1060");
  pe = find(v, VSCP_TYPE_MEASUREMENT_MAGNETIC_FLUX_DENSITY, 10);
  check((5 == v.size()) && (NULL != pe) && (12 == pe->data.size()) && (4 == pe->data[1]) && (5 == pe->data[2]) &&
          (0 == pe->data[3]) && (fabs(getDouble(&pe->data[4]) + 42e-6) < 0.02e-6),
        "Sensor index 8, zone 4, subzone 5: flux density z at index 10");

  // ---- Classes and codings ----

  v  = firstReading(sim + ", \"vscp-class\" : 1060, \"zone\" : 4, \"subzone\" : 5");
  pe = find(v, VSCP_TYPE_MEASUREMENT_ANGLE, 3);
  check((5 == v.size()) && (NULL != pe) && (VSCP_CLASS2_MEASUREMENT_FLOAT == pe->vscp_class) &&
          (12 == pe->data.size()) && (4 == pe->data[1]) && (5 == pe->data[2]) && (1 == pe->data[3]) &&
          (fabs(getDouble(&pe->data[4]) - heading) < 0.1),
        "CLASS2.MEASUREMENT_FLOAT: heading index 3, zone 4, subzone 5, degree");

  v  = firstReading(sim + ", \"vscp-class\" : 1040");
  pe = find(v, VSCP_TYPE_MEASUREMENT_MAGNETIC_FLUX_DENSITY, 1);
  check((NULL != pe) && (VSCP_CLASS2_MEASUREMENT_STR == pe->vscp_class) && (0 == pe->data[3]) &&
          (fabs(atof(std::string(pe->data.begin() + 4, pe->data.end()).c_str()) + 5e-6) < 0.02e-6),
        "CLASS2.MEASUREMENT_STR: flux density y \"" +
          (pe ? std::string(pe->data.begin() + 4, pe->data.end()) : std::string("-")) + "\"");

  v  = firstReading(sim + ", \"vscp-class\" : 65, \"zone\" : 4, \"subzone\" : 5");
  pe = find(v, VSCP_TYPE_MEASUREMENT_MAGNETIC_FLUX_DENSITY, 2);
  check((5 == v.size()) && (NULL != pe) && (VSCP_CLASS1_MEASUREZONE == pe->vscp_class) && (4 == pe->data[1]) &&
          (5 == pe->data[2]) && (pe->data.size() >= 6) && (pe->data.size() <= 8) && (0x80 == pe->data[3]) &&
          (fabs(getNormalized(&pe->data[3], pe->data.size() - 3) + 42e-6) < 0.02e-6),
        "CLASS1.MEASUREZONE: flux density z index 2, zone 4, subzone 5, T, " +
          (pe ? std::to_string(getNormalized(&pe->data[3], pe->data.size() - 3)) : std::string("-")));

  v = firstReading(sim + ", \"vscp-class\" : 70");
  check((5 == v.size()) && (VSCP_CLASS1_MEASUREMENT32 == v[0].vscp_class) && (4 == v[0].data.size()),
        "CLASS1.MEASUREMENT32: 4 bytes");

  v = firstReading(sim + ", \"vscp-class\" : 60");
  check((5 == v.size()) && (VSCP_CLASS1_MEASUREMENT64 == v[0].vscp_class) && (8 == v[0].data.size()),
        "CLASS1.MEASUREMENT64: 8 bytes");

  v  = firstReading(sim + ", \"coding\" : \"string\"");
  pe = find(v, VSCP_TYPE_MEASUREMENT_TEMPERATURE, 4);
  check((NULL != pe) && (0x40 == (pe->data[0] & 0xE0)) &&
          (fabs(atof(std::string(pe->data.begin() + 1, pe->data.end()).c_str()) - 31) < 0.01),
        "CLASS1.MEASUREMENT, string coding: \"31\"");

  v  = firstReading(sim + ", \"coding\" : \"normalized\"");
  pe = find(v, VSCP_TYPE_MEASUREMENT_MAGNETIC_FLUX_DENSITY, 1);
  check((5 == v.size()) && (NULL != pe) && (0x81 == pe->data[0]) &&
          (fabs(getNormalized(pe->data.data(), pe->data.size()) + 5e-6) < 0.02e-6),
        "CLASS1.MEASUREMENT, normalized integer coding: flux density y " +
          (pe ? std::to_string(getNormalized(pe->data.data(), pe->data.size()) * 1e6) + " µT" : std::string("-")));
  pe = find(v, VSCP_TYPE_MEASUREMENT_ANGLE, 3);
  check((NULL != pe) && (0x8B == pe->data[0]) &&
          (fabs(getNormalized(pe->data.data(), pe->data.size()) - heading) < 0.1),
        "... heading " + (pe ? std::to_string(getNormalized(pe->data.data(), pe->data.size())) : std::string("-")));

  // ---- Logging ----

  {
    // A log file that cannot be opened must not stop the driver
    std::string cfg = "{ \"interval\" : 1, \"autodetect\" : false, " + sim +
                      ", \"logging\" : { \"console-enable-log\" : false, \"file-enable-log\" : true, "
                      "\"file-path\" : \"/does-not-exist/vscpl2drv-test.log\" } }";
    long h = pOpen(cfg.c_str(), (const char *) g_guid);
    check(0 != h, "A log file that cannot be opened: VSCPOpen still works");
    if (h) {
      check(!reading(h).empty(), "A log file that cannot be opened: readings are sent");
      pClose(h);
    }
  }

  // ---- Interval ----

  {
    long h = pOpen(config(sim).c_str(), (const char *) g_guid);
    check(0 != h, "VSCPOpen with interval 1 s");
    if (h) {
      reading(h);
      auto t0 = std::chrono::steady_clock::now();
      int n   = 0;
      for (int i = 0; i < 3; i++) {
        if (5 == reading(h).size()) {
          n++;
        }
      }
      // reading() waits 0.3 s after the last event of each reading
      double s = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
      printf("      3 readings in %.2f s\n", s);
      check((3 == n) && (s > 2.5) && (s < 3.6), "Readings 1 s apart");
      pClose(h);
    }
  }

  // ---- Errors ----

  event_t e;
  {
    // A configured sensor is used even if it does not answer (it may get
    // power later): it is reported with CLASS1.ERROR
    long h =
      pOpen(config(sensor("none", "\"index\" : 6, \"zone\" : 1, \"subzone\" : 2")).c_str(), (const char *) g_guid);
    check(0 != h, "VSCPOpen with a configured sensor that does not answer");
    if (h) {
      bool ok = receive(h, e);
      check(ok && (VSCP_CLASS1_ERROR == e.vscp_class) && (VSCP_TYPE_ERROR_HARDWARE == e.vscp_type) &&
              (3 == e.data.size()) && (6 == e.data[0]) && (1 == e.data[1]) && (2 == e.data[2]),
            "Sensor not answering: CLASS1.ERROR hardware error, index 6, zone 1, subzone 2");
      check(!receive(h, e, 2500), "... reported once");
      pClose(h);
    }
  }

  {
    // A simulated BMM150 answers at 0x13 only, and the default address is
    // 0x14 unless "chip" is bmm150
    long h = pOpen(config(sensor("20,0,-40,25,bmm150", "\"index\" : 2")).c_str(), (const char *) g_guid);
    if (h) {
      bool ok = receive(h, e);
      check(ok && (VSCP_CLASS1_ERROR == e.vscp_class) && (2 == e.data[0]),
            "BMM150 without \"chip\" or \"address\": looked for at 0x14 (nothing answers: CLASS1.ERROR)");
      pClose(h);
    }
    else {
      check(false, "VSCPOpen with a BMM150 looked for at 0x14");
    }
  }

  {
    long h = pOpen(config(sensor("20,0,-40", "\"address\" : \"0x15\", \"index\" : 3")).c_str(), (const char *) g_guid);
    if (h) {
      bool ok = receive(h, e);
      check(ok && (VSCP_CLASS1_ERROR == e.vscp_class) && (3 == e.data[0]),
            "Address \"0x15\": the sensor is looked for there (nothing answers: CLASS1.ERROR)");
      pClose(h);
    }
    else {
      check(false, "VSCPOpen with address \"0x15\"");
    }
  }

  check(0 == pOpen(config(sensor("20,0,-40", "\"address\" : \"0x20\"")).c_str(), (const char *) g_guid),
        "\"chip\" : \"auto\" at address 0x20 (not a BMM address): VSCPOpen fails");

  check(0 == pOpen(config(sensor("20,0,-40,25,bmm350", "\"chip\" : \"bmm150\"")).c_str(), (const char *) g_guid),
        "\"chip\" : \"bmm150\" for a BMM350: VSCPOpen fails (the only sensor is refused)");

  check(0 == pOpen(config(sensor("20,0,-40", "\"chip\" : \"bmm250\"")).c_str(), (const char *) g_guid),
        "\"chip\" : \"bmm250\" (not one of them): VSCPOpen fails");

  check(0 == pOpen(config("\"sensors\" : [ { \"device\" : \"/dev/spidev0.0\", \"chip\" : \"bmm350\" } ]").c_str(),
                   (const char *) g_guid),
        "BMM350 on SPI (it has none): VSCPOpen fails");

  check(0 == pOpen(std::string("{ \"autodetect\" : true, \"autodetect-devices\" : [ \"simulate:none\" ], "
                               "\"logging\" : { \"console-enable-log\" : false, \"file-enable-log\" : false } }")
                     .c_str(),
                   (const char *) g_guid),
        "Nothing configured and nothing found: VSCPOpen fails");

  check(0 == pOpen(config("\"sensors\" : [ { \"device\" : \"/dev/does-not-exist\", \"chip\" : \"bmm350\" } ]").c_str(),
                   (const char *) g_guid),
        "Missing I2C bus: VSCPOpen fails");

  check(
    0 ==
      pOpen(config("\"sensors\" : [ { \"device\" : \"/dev/spidev-does-not-exist\", \"chip\" : \"bmm150\" } ]").c_str(),
            (const char *) g_guid),
    "Missing SPI device: VSCPOpen fails");

  check(0 == pOpen(config(sensor("20,1")).c_str(), (const char *) g_guid), "Bad simulated sensor: VSCPOpen fails");

  check(0 == pOpen(config(sensor("1400,0,0")).c_str(), (const char *) g_guid),
        "Simulated sensor beyond 1300 µT on x: VSCPOpen fails");

  // ---- Autodetection ----

  {
    std::string cfg = sensor("20,0,-40,20") + ", \"autodetect\" : true, \"vscp-class\" : 1060, "
                                              "\"autodetect-devices\" : [ \"simulate:none\", "
                                              "\"simulate:0,-25,-40,30,bmm150\", \"simulate:-25,0,-40,22\" ]";
    // config() turns autodetection off, so the configuration is built here
    std::string full = std::string("{ \"interval\" : 1, ") + cfg +
                       ", \"logging\" : { \"console-enable-log\" : false, \"file-enable-log\" : false } }";
    long h = pOpen(full.c_str(), (const char *) g_guid);
    check(0 != h, "VSCPOpen with autodetection");
    if (h) {
      v                  = reading(h);
      const event_t *t4  = find(v, VSCP_TYPE_MEASUREMENT_TEMPERATURE, 4);
      const event_t *h3  = find(v, VSCP_TYPE_MEASUREMENT_ANGLE, 3);
      const event_t *h11 = find(v, VSCP_TYPE_MEASUREMENT_ANGLE, 11);
      const event_t *h19 = find(v, VSCP_TYPE_MEASUREMENT_ANGLE, 19);
      const event_t *t20 = find(v, VSCP_TYPE_MEASUREMENT_TEMPERATURE, 20);
      check((14 == v.size()) && (NULL != t4) && (fabs(getDouble(&t4->data[4]) - 20) < 0.01) && (NULL != h3) &&
              (angleDiff(getDouble(&h3->data[4]), 0) < 0.1) && (NULL != h11) &&
              (fabs(getDouble(&h11->data[4]) - 270) < 1) && !find(v, VSCP_TYPE_MEASUREMENT_TEMPERATURE, 12) &&
              (NULL != h19) && (fabs(getDouble(&h19->data[4]) - 180) < 0.1) && (NULL != t20) &&
              (fabs(getDouble(&t20->data[4]) - 22) < 0.01),
            "Configured sensor keeps index 0; the BMM150 found gets index 8 (4 events) and the BMM350 index 16 "
            "(5 events)");
      pClose(h);
    }
  }

  printf("\n%d passed, %d failed\n", g_passed, g_failed);
  return g_failed ? 1 : 0;
}
