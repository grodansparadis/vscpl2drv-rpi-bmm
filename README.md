# vscpl2drv-rpi-bmm

![License](https://img.shields.io/badge/license-MIT-blue.svg)
[![Linux](https://github.com/grodansparadis/vscpl2drv-rpi-bmm/actions/workflows/build-linux.yml/badge.svg?branch=main)](https://github.com/grodansparadis/vscpl2drv-rpi-bmm/actions/workflows/build-linux.yml?query=branch%3Amain+is%3Asuccess)
[![Raspberry Pi arm64](https://github.com/grodansparadis/vscpl2drv-rpi-bmm/actions/workflows/build-raspberry-pi-arm64.yml/badge.svg?branch=main)](https://github.com/grodansparadis/vscpl2drv-rpi-bmm/actions/workflows/build-raspberry-pi-arm64.yml?query=branch%3Amain+is%3Asuccess)
[![Raspberry Pi armhf](https://github.com/grodansparadis/vscpl2drv-rpi-bmm/actions/workflows/build-raspberry-pi-armhf.yml/badge.svg?branch=main)](https://github.com/grodansparadis/vscpl2drv-rpi-bmm/actions/workflows/build-raspberry-pi-armhf.yml?query=branch%3Amain+is%3Asuccess)
[![Project Status: Active](https://www.repostatus.org/badges/latest/active.svg)](https://www.repostatus.org/#active)

<img src="./logo.png" width="100">

**Documentation:** <https://grodansparadis.github.io/vscpl2drv-rpi-bmm/>

  * **Available for**: Linux (Raspberry Pi 32-bit and 64-bit, and other Linux computers with I²C or SPI)
  * **Driver**: libvscpl2drv-rpi-bmm.so

## Introduction

A VSCP Level II driver that reads Bosch BMM150 and BMM350 magnetometers on the I²C bus (or, the BMM150, SPI) and sends their readings as VSCP measurement events.

* **Five measurements**: the magnetic flux density along x, y and z (tesla or gauss), the compass heading (degree or radian) and the chip temperature (BMM350). Each has its own sensor index (0-4 by default) and, if you want, its own GUID.
* **Compass**: a hard iron offset for each axis and the magnetic declination, so the heading can be from true north.
* **Two chips**: the chip id tells which one is on the bus. Each is read with Bosch Sensortec's own Sensor API for it ([BMM150](https://github.com/boschsensortec/BMM150_SensorAPI) and [BMM350](https://github.com/boschsensortec/BMM350_SensorAPI)), with the chip's own calibration.
* **I²C or SPI**: addresses 0x10-0x15 on every `/dev/i2c-*` bus are looked at; sensors on `/dev/spidevB.C` (BMM150), or with their own settings, are listed in the configuration.
* **Settings**: Bosch's accuracy presets, and an average of up to 50 samples for each reading.
* **Any measurement class**: CLASS1.MEASUREMENT (float, string or normalized), CLASS1.MEASUREMENT32/64, CLASS1.MEASUREZONE, CLASS2.MEASUREMENT_FLOAT or CLASS2.MEASUREMENT_STR; temperature in °C, K or °F.
* **Errors**: a sensor that stops answering is reported with CLASS1.ERROR, and set up again when it answers.
* **No libraries**: the kernel's i2c-dev and spidev interfaces are used directly (no wiringPi or pigpio), and no root rights are needed, only the `i2c` or `spi` group.
* `"device" : "simulate:20,-5,-42"` gives a sensor in memory with the chip's registers, to try the driver without hardware.

The driver reports readings at an interval: it does not use the chips' interrupts or thresholds.

The driver has been tested with simulated sensors only, not yet with a real BMM150 or BMM350.

## Documentation

The manual is at <https://grodansparadis.github.io/vscpl2drv-rpi-bmm> and [as a PDF](https://github.com/grodansparadis/vscpl2drv-rpi-bmm/releases/download/docs-latest/vscpl2drv-rpi-bmm.pdf). The sources are in the [docs](./docs) folder.

## Install

Install with apt from the VSCP apt repository, <https://apt.vscp.org> (see [Install the driver](https://grodansparadis.github.io/vscpl2drv-rpi-bmm/#/./install)), or download the Debian package for your computer (arm64 for 64-bit Raspberry Pi OS, armhf for 32-bit, amd64 for a PC) from the [releases](https://github.com/grodansparadis/vscpl2drv-rpi-bmm/releases) and install it with `sudo apt install ./vscpl2drv-rpi-bmm_x.y.z_arm64.deb`. Turn on I²C (or SPI) with `raspi-config`.

## Build

```bash
sudo apt install build-essential cmake libssl-dev libexpat1-dev pandoc
./build-unix.sh
```

Everything else (the VSCP code, spdlog, nlohmann/json and Bosch's Sensor APIs) is fetched by CMake. `ctest --test-dir build` runs the tests. See [docs/build.md](./docs/build.md), which also shows how to cross-compile for the Raspberry Pi.

## Other sources of information

 * The VSCP site - https://www.vscp.org
 * The VSCP document site - https://docs.vscp.org/
 * VSCP discussions - https://github.com/grodansparadis/vscp/discussions

## License

The driver code is released under the [MIT license](./LICENSE). The documentation is licensed under Creative Commons BY 4.0.

The driver includes Bosch Sensortec's BMM150 and BMM350 Sensor APIs, which are licensed under BSD-3-Clause; their licenses are installed with the driver (*share/doc/vscpl2drv-rpi-bmm/LICENSE.BMM150_SensorAPI* and *LICENSE.BMM350_SensorAPI*).
