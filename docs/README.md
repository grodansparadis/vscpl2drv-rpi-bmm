# vscpl2drv-rpi-bmm

<img src="images/logo_100.png" alt="VSCP logo" width="100">

**vscpl2drv-rpi-bmm** is a VSCP Level II driver that reads Bosch BMM150 and BMM350 magnetometers on the I²C bus (or, the BMM150, SPI) and sends the magnetic flux density, the compass heading and the chip temperature as VSCP measurement events.

* Raspberry Pi with 32-bit (armhf) or 64-bit (arm64) Raspberry Pi OS, and any other Linux computer with I²C or SPI.
* Uses the kernel's i2c-dev and spidev interfaces: no wiringPi, pigpio or other library, and no root rights.
* Finds the sensors by itself, at addresses 0x10-0x15 on every I²C bus, and tells the chips apart by their chip id. SPI sensors are listed in the configuration.
* Five measurements from each reading, each with its own sensor index, and its own GUID if you want: flux density x, y and z, heading, and the chip temperature (BMM350).
* Hard iron offset and magnetic declination for the heading.
* Bosch's accuracy presets, and an average of up to 50 samples in each reading.
* Reports at the interval you set.
* Any measurement class: CLASS1.MEASUREMENT (float, string or normalized integer), CLASS1.MEASUREMENT32/64, CLASS1.MEASUREZONE, CLASS2.MEASUREMENT_FLOAT or CLASS2.MEASUREMENT_STR.
* A sensor that stops answering is reported with CLASS1.ERROR.

The driver is loaded by the [VSCP daemon](https://github.com/grodansparadis/vscp), [VSCP Works](https://github.com/grodansparadis/vscp-works-qt) or any other program that uses the [VSCP Level II driver API](https://grodansparadis.github.io/vscp-doc-spec/#/./vscp_driver_interfaces).

* Driver version: ${/var/driver-name} ${/var/document-version}
* Document created: ${/var/creation-time}
* Source code: [GitHub](https://github.com/grodansparadis/vscpl2drv-rpi-bmm)
* Manual as PDF: [vscpl2drv-rpi-bmm.pdf](https://github.com/grodansparadis/vscpl2drv-rpi-bmm/releases/download/docs-latest/vscpl2drv-rpi-bmm.pdf)

## The magnetometers

| Chip | Chip id | Range | Resolution | I²C address | SPI | Temperature |
|------|---------|-------|------------|-------------|-----|-------------|
| BMM150 | 0x32 (register 0x40) | ±1300 µT (x, y), ±2500 µT (z) | about 0.3 µT | 0x10-0x13 | yes | no |
| BMM350 | 0x33 (register 0x00) | ±2000 µT | about 0.01 µT | 0x14 or 0x15 | no (I3C) | yes |

Both measure the magnetic field along three axes, and are read with [Bosch Sensortec's Sensor API](https://github.com/boschsensortec) for each, Bosch's own driver. The BMM350 is Bosch's newer chip, with less noise and its calibration in OTP memory; the BMM150 is no longer on Bosch Sensortec's product pages, but boards with it are still sold. Boards with the chips are made by Bosch (shuttle boards), DFRobot, Seeed and others.

[filename](./bottom-copyright.md ':include')
