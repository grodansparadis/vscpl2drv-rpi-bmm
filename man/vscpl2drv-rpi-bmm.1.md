% VSCPL2DRV-RPI-BMM(1) VSCP Level II driver
% Åke Hedman, Grodans Paradis AB
% December 2026

# NAME

vscpl2drv-rpi-bmm - VSCP Level II driver for BMM150 and BMM350 magnetometers on I2C or SPI

# SYNOPSIS

**libvscpl2drv-rpi-bmm.so**

A VSCP Level II driver. It is loaded by the VSCP daemon (**vscpd**(8)), VSCP Works or any other program that uses the VSCP Level II driver API, and is configured with the JSON configuration file described below. The path of the configuration file is given to the driver when it is opened (**path-config** in the daemon's driver configuration).

# DESCRIPTION

The driver reads Bosch BMM150 and BMM350 magnetometers connected to an I2C bus (*/dev/i2c-N*) or, the BMM150, an SPI bus (*/dev/spidevB.C*) of a Raspberry Pi (32-bit or 64-bit) or any other Linux computer, with Bosch Sensortec's Sensor APIs (included in the driver; BSD-3-Clause). The chips measure all the time (BMM150 at 10 or 20 Hz, BMM350 at 25 Hz). Every **interval** seconds the driver reads each sensor (the average of **average** samples) and sends five VSCP measurement events (four from a BMM150, which has no temperature):

| Measurement | Type | Unit | Index |
| --- | --- | --- | --- |
| flux-density-x | 22 magnetic flux density | tesla (0), or gauss (1) | 0 |
| flux-density-y | 22 magnetic flux density | tesla (0), or gauss (1) | 1 |
| flux-density-z | 22 magnetic flux density | tesla (0), or gauss (1) | 2 |
| heading | 30 angle | degree (1), or radian (0) | 3 |
| temperature | 6 temperature | °C (1), or K/°F | 4 |

The flux density is the chip's compensated reading minus **offset**. The heading is atan2(y, x) + **declination**, from 0 to 360°: the angle from north to the chip's x axis, clockwise seen from above, with the chip level. It is not sent when the horizontal field is under 1 µT. The temperature is that of the chip, minus **temperature-correction**.

With **autodetect** on, the driver reads the chip id at addresses 0x10-0x13 (chip id 0x32, BMM150) and 0x14 and 0x15 (chip id 0x33, BMM350) on all I2C buses (or the ones in **autodetect-devices**) when it starts and uses every chip it finds. To read the chip id of a BMM150 in suspend, it sets bit 0 of register 0x4B at 0x10-0x13 when that register reads 0, and clears it again if the chip is not a BMM150. SPI sensors are not looked for: list them in **sensors**. Sensors listed in **sensors** are always used, even if they do not answer at the start.

A sensor that stops answering is reported once with CLASS1.ERROR hardware error (class 1, type 13) with the sensor's index, zone and subzone in data bytes 0-2. It is set up again before each later reading until it answers.

The device **simulate:**_x_,_y_,_z_[,_°C_][,_chip_] gives a chip in memory measuring that field (in µT; x and y -1300 to 1300, z -2000 to 2000) and temperature (default 25 °C). _chip_ is **bmm150** or **bmm350** (the default); a BMM150 is at address 0x13, a BMM350 at 0x14. **simulate:none** is a missing sensor.

# CONFIGURATION

```json
{
    "debug": false,
    "write": false,
    "rx-filter": "0,0,0,-,0,0,0,-",
    "max-queue-size": 32000,
    "interval": 60,
    "vscp-class": 10,
    "coding": "float",
    "flux-unit": "tesla",
    "angle-unit": "degree",
    "temperature-unit": "C",
    "index": 0,
    "zone": 0,
    "subzone": 0,
    "offset": [ 0.0, 0.0, 0.0 ],
    "declination": 0.0,
    "temperature-correction": 0.0,
    "accuracy": "regular",
    "average": 1,
    "spi-speed": 1000000,
    "autodetect": true,
    "autodetect-devices": [],
    "report-errors": true,
    "measurements": {
        "flux-density-x": {
            "enable": true,
            "index": 0,
            "guid-id": -1
        },
        "flux-density-y": {
            "enable": true,
            "index": 1,
            "guid-id": -1
        },
        "flux-density-z": {
            "enable": true,
            "index": 2,
            "guid-id": -1
        },
        "heading": {
            "enable": true,
            "index": 3,
            "guid-id": -1
        },
        "temperature": {
            "enable": true,
            "index": 4,
            "guid-id": -1
        }
    },
    "sensors": [],
    "logging": {
        "console-enable-log": false,
        "console-log-level": "info",
        "console-pattern": "[vscpl2drv-rpi-bmm %c] [%^%l%$] %v",
        "file-enable-log": true,
        "file-log-level": "info",
        "file-pattern": "[vscpl2drv-rpi-bmm %c] [%^%l%$] %v",
        "file-path": "/var/log/vscp/vscpl2drv-rpi-bmm.log",
        "file-max-size": 5242880,
        "file-max-files": 7
    }
}
```

**interval**
:   Seconds between the readings (at least 1). Default 60.

**vscp-class**
:   Class of the measurement events: 10 CLASS1.MEASUREMENT (default), 60 CLASS1.MEASUREMENT64, 65 CLASS1.MEASUREZONE, 70 CLASS1.MEASUREMENT32, 1040 CLASS2.MEASUREMENT_STR or 1060 CLASS2.MEASUREMENT_FLOAT.

**coding**
:   Data coding of CLASS1.MEASUREMENT: **float** (default), **string** or **normalized**.

**flux-unit**
:   Unit of the flux density: **tesla** (default) or **gauss**.

**angle-unit**
:   Unit of the heading: **degree** (default) or **radian**.

**temperature-unit**
:   Unit of the temperature: **C** (default), **K** or **F**.

**index**, **zone**, **subzone**
:   Zone and subzone of the events, and a sensor index added to the index of each measurement. Default 0. Each sensor that is found gets the first free index from **index** in steps of 8 (0, 8, 16, ...).

**offset**
:   Subtracted from the field along x, y and z (µT): the hard iron offset. Default [ 0, 0, 0 ].

**declination**
:   Added to the heading (degrees, east positive), for a heading from true north. Default 0.

**temperature-correction**
:   Subtracted from the temperature (°C). Default 0.

**accuracy**
:   **low-power**, **regular** (default), **enhanced** or **high**: Bosch's presets of the BMM150, and an average of 1, 2, 4 or 8 measurements in the BMM350.

**average**
:   Samples averaged in each reading, 1 (default) to 50.

**measurements**
:   For each of **flux-density-x**, **flux-density-y**, **flux-density-z**, **heading** and **temperature**: **enable** (default true; *false* alone is short for { "enable" : false }), **index** (defaults in the table above) and **guid-id** (-1, the default: the driver's GUID; 0-65535: the two last bytes of the GUID).

**spi-speed**
:   SPI clock in Hz. Default 1000000.

**autodetect**, **autodetect-devices**
:   Look for sensors when the driver starts (default true), on these I2C buses (empty: all */dev/i2c-\**).

**report-errors**
:   Send CLASS1.ERROR when a sensor stops answering. Default true.

**sensors**
:   Sensors that are always used. Each has **device**, and optionally **chip** (**auto**, the default: from the chip id; **bmm150** or **bmm350**), **address** (default 0x14, or 0x13 when **chip** is **bmm150**), **name**, **enable**, **index**, **zone**, **subzone**, **offset**, **declination**, **temperature-correction** and **measurements**.

**debug**, **rx-filter**, **max-queue-size**, **write**, **logging**
:   As for all VSCP Level II drivers. The driver does not act on events from the host.

# EXAMPLES

A BMM150 on I2C bus 1 at 0x10, a calibrated compass with the heading from true north, in gauss, as CLASS2.MEASUREMENT_FLOAT:

    "vscp-class" : 1060, "autodetect" : false, "flux-unit" : "gauss", "accuracy" : "high", "average" : 10,
    "sensors" : [ { "device" : "/dev/i2c-1", "chip" : "bmm150", "address" : "0x10",
                    "offset" : [ 12.5, -3.1, 4.0 ], "declination" : 4.5 } ]

# FILES

*/var/lib/vscp/drivers/level2/libvscpl2drv-rpi-bmm.so*
:   The driver.

*/usr/local/share/vscpl2drv-rpi-bmm/bmm.json*
:   Sample configuration.

# SEE ALSO

**vscpd**(8), **vscpl2drv-rpi-bma**(1), **vscpl2drv-rpi-bmp5**(1), **vscpl2drv-rpi-bme680**(1)

The source code and the full documentation: <https://github.com/grodansparadis/vscpl2drv-rpi-bmm> and <https://grodansparadis.github.io/vscpl2drv-rpi-bmm>

# COPYRIGHT

Copyright 2000-2026 Åke Hedman, Grodans Paradis AB. See the LICENSE file of the driver.
