# Changes in vscpl2drv-rpi-bmm

Every change that goes into a release is listed here, newest release first.
Add each change under **Unreleased** when it is made. When a release is
tagged, rename **Unreleased** to the version and date, and start a new
**Unreleased** section above it.

## Unreleased

- Docs: link to the documentation at the top of the README
- vscp library b77097bc: VSCP event dates read from JSON and XML were one month late, and the legacy JSON key `vscpObId` is read
## v2026.12.3-alpha - 2026-12-22

First alpha: tested with simulated sensors only, not yet on a Raspberry Pi with a real sensor.

- First version of the driver, made from vscpl2drv-rpi-bma: reads Bosch BMM150 and BMM350 magnetometers on Linux I²C buses (and the BMM150 on SPI devices; Raspberry Pi 32-bit and 64-bit and other Linux computers) through the kernel's i2c-dev and spidev interfaces, and sends the magnetic flux density along x, y and z, the compass heading and the chip temperature (BMM350) as VSCP measurement events (CLASS1.MEASUREMENT float, string or normalized, CLASS1.MEASUREMENT32/64, CLASS1.MEASUREZONE, CLASS2.MEASUREMENT_FLOAT or CLASS2.MEASUREMENT_STR).
- Each chip is read with Bosch Sensortec's Sensor API for it, fetched by CMake (BSD-3-Clause, the licenses installed with the driver): BMM150 bmm150_v2.0.0 (with floating point compensation) and BMM350 v1.10.0. Bosch's accuracy presets; an average of up to 50 samples in each reading; flux density in tesla or gauss; heading in degree or radian; temperature in °C, K or °F.
- Hard iron offset for each axis and magnetic declination, for the driver and for each sensor.
- The BMM150's chip id is checked by the driver (Bosch's bmm150_init() does not fail on a wrong one).
- Normalized integer values (CLASS1.MEASUREMENT normalized coding and CLASS1.MEASUREZONE) are coded by the driver, so negative and small values (a field in tesla) are right.
- Autodetection: addresses 0x10-0x15 on every `/dev/i2c-*` bus are looked at (a BMM150 in suspend is woken to read its chip id), and the chip id tells the chip; sensors found get indexes eight apart. Sensors can also be listed with their own settings and chip.
- A sensor that stops answering is reported with CLASS1.ERROR hardware error, and set up again when it answers.
- JSON configuration, spdlog logging, simulated sensors (with the chips' registers) for tests without hardware.
- CMake build with the VSCP code, spdlog, nlohmann/json and Bosch's Sensor APIs fetched by CMake, Debian packages for amd64, arm64 and armhf, and a test with simulated sensors that the CI runs on all three (arm64 and armhf under QEMU).
- docsify manual with a PDF, and a man page.
