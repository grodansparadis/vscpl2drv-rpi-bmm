# Configure the driver

The driver is configured with a JSON file, or a JSON string given to the driver in place of the path to the file. Sample files are in the *resources/* folder of the repository, and */usr/local/share/vscpl2drv-rpi-bmm/bmm.json* is installed with the driver.

## Adding the driver to the VSCP daemon

Add the driver to the level II driver section of the VSCP daemon configuration file (default */etc/vscp/vscpd.json*):

```json
"drivers" : {
  "level2" : [
    {
      "enable" : true,
      "name" : "compass",
      "path-driver" : "/var/lib/vscp/drivers/level2/libvscpl2drv-rpi-bmm.so",
      "path-config" : "/etc/vscp/bmm.json",
      "guid" : "FF:FF:FF:FF:FF:FF:FF:FC:88:99:AA:BB:CC:DD:00:00"
    }
  ]
}
```

| Option | Description |
|--------|-------------|
| `enable` | The driver is loaded if `true`. |
| `name` | A name of your choice for the driver instance. |
| `path-driver` | Path to the driver. |
| `path-config` | Path to the driver configuration file (described below). |
| `guid` | GUID of the driver instance. The measurement events carry it (see `guid-id` below for giving each measurement its own). |

## The configuration file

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

### Readings

| Option | Default | Description |
|--------|---------|-------------|
| `interval` | 60 | Seconds between the readings. Decimals are allowed; the least is 1. |
| `vscp-class` | 10 | Class of the measurement events, see [Events](./using.md#measurement-events). |
| `coding` | `"float"` | Data coding of CLASS1.MEASUREMENT: `"float"`, `"string"` or `"normalized"`. |
| `flux-unit` | `"tesla"` | Unit of the magnetic flux density: `"tesla"` (unit 0) or `"gauss"` (unit 1). The Earth's field is about 50 µT: 0.00005 T, or 0.5 G. |
| `angle-unit` | `"degree"` | Unit of the heading: `"degree"` (unit 1) or `"radian"` (unit 0). |
| `temperature-unit` | `"C"` | Unit of the temperature: `"C"` (°C, unit 1), `"K"` (kelvin, unit 0) or `"F"` (°F, unit 2). |
| `report-errors` | true | Send [CLASS1.ERROR](./using.md#error-events) when a sensor stops answering. |

### Compass

These can also be set for each sensor in `sensors`.

| Option | Default | Description |
|--------|---------|-------------|
| `offset` | `[ 0, 0, 0 ]` | Subtracted from the field along x, y and z, in µT: the hard iron offset, the field of magnets and iron mounted with the sensor. See [Calibration](./using.md#calibration). |
| `declination` | 0 | Added to the heading, in degrees: the angle from true north to magnetic north where the sensor is (east positive). With it, the heading is from true north. Look it up for your place, for example at NOAA's magnetic field calculator. |
| `temperature-correction` | 0 | Subtracted from the chip temperature, in °C (BMM350 only). |

### Measurements

Each of the five measurements can be turned off, given its own sensor index, and given its own GUID:

```json
"measurements" : {
  "heading" : { "enable" : true, "index" : 3, "guid-id" : 3 },
  "temperature" : false
}
```

| Measurement | Default index | |
|-------------|---------------|-|
| `flux-density-x` | 0 | Magnetic flux density along the chip's x axis, minus `offset` |
| `flux-density-y` | 1 | Along y |
| `flux-density-z` | 2 | Along z |
| `heading` | 3 | Angle from magnetic north (true north with `declination`) to the x axis, clockwise seen from above: 0° to 360° |
| `temperature` | 4 | Chip temperature, minus `temperature-correction` (BMM350 only) |

| Option | Default | Description |
|--------|---------|-------------|
| `enable` | true | Send the measurement. `"heading" : false` is short for `"heading" : { "enable" : false }`. |
| `index` | see above | Sensor index of the measurement. The sensor's `index` is added to it. |
| `guid-id` | -1 | -1: the event has the driver's GUID. 0-65535: the two last bytes of the GUID are set to this number (MSB first), so the measurement has a GUID of its own. With the driver's GUID ending in 00:00 and `guid-id` 1-5, each measurement gets GUID …:00:01 to …:00:05. |

Only the measurements given are changed; the others keep their settings. See [Events](./using.md#the-measurements) for how they are worked out.

### How the sensor measures

| Option | Default | Description |
|--------|---------|-------------|
| `accuracy` | `"regular"` | `"low-power"`, `"regular"`, `"enhanced"` or `"high"`: Bosch's preset modes of the BMM150, and an average of 1, 2, 4 or 8 measurements in the BMM350. More accuracy gives less noise and takes more power. |
| `average` | 1 | Samples averaged in each reading, 1-50. The BMM150 measures at 10 Hz (20 Hz with `"high"`), the BMM350 at 25 Hz: 10 samples take 1 s or 0.4 s. |
| `spi-speed` | 1000000 | SPI clock in Hz (BMM150 only). |

The chips measure all the time. Each reading is the newest sample, or the average of `average` samples.

| `accuracy` | BMM150 (repetitions x/y, z; rate) | BMM350 (average; rate) |
|------------|-----------------------------------|------------------------|
| `"low-power"` | 3, 3; 10 Hz | none; 25 Hz |
| `"regular"` | 9, 15; 10 Hz | 2; 25 Hz |
| `"enhanced"` | 15, 27; 10 Hz | 4; 25 Hz |
| `"high"` | 47, 83; 20 Hz | 8; 25 Hz |

### Finding the sensors

| Option | Default | Description |
|--------|---------|-------------|
| `autodetect` | true | Look for sensors when the driver starts. |
| `autodetect-devices` | `[]` | The I²C buses to look at. Empty: all `/dev/i2c-*`. |
| `index` | 0 | Added to the measurements' indexes. Each sensor found gets the first free one of `index`, `index` + 8, `index` + 16, ... |
| `zone`, `subzone` | 0 | Zone and subzone of the events. |

Autodetection reads the chip id at addresses 0x10-0x13 (BMM150, chip id 0x32 in register 0x40) and 0x14 and 0x15 (BMM350, chip id 0x33 in register 0x00) on each bus and uses the chips it finds. A BMM150 tells its chip id only when it is out of suspend, as it is not after power on: when register 0x4B of the chip at 0x10-0x13 reads 0, autodetection writes 1 to it (the power control bit of a BMM150), and writes 0 back if the chip is not a BMM150. If another chip at those addresses must not get that write, turn `autodetect` off and list the sensors in `sensors`. SPI sensors are not looked for, since an SPI device does not tell what is on it: list them in `sensors`. The sensors are found in bus number order, then address order. The log tells which bus and address got which index and chip.

CLASS1.MEASUREMENT has sensor indexes 0-7 only, and one sensor uses five. With more than one sensor use class 65, 1040 or 1060 (index 0-255, and zone and subzone), give the sensors different `zone` or `subzone` with those classes, or give the measurements their own GUIDs with `guid-id`.

### Sensors

Sensors listed in `sensors` are always used, also when autodetection is off:

```json
"sensors" : [
  { "device" : "/dev/i2c-1", "name" : "roof", "zone" : 1, "offset" : [ 12.5, -3.1, 4.0 ], "declination" : 4.5 },
  { "device" : "/dev/i2c-1", "chip" : "bmm150", "address" : "0x10", "name" : "gate", "index" : 8, "zone" : 2 },
  { "device" : "/dev/spidev0.0", "chip" : "bmm150", "name" : "boat", "index" : 16 }
]
```

| Option | Default | Description |
|--------|---------|-------------|
| `device` | (required) | The I²C bus, `/dev/i2c-N`, or the SPI device, `/dev/spidevB.C` (BMM150 only). |
| `chip` | `"auto"` | `"bmm150"` or `"bmm350"`, or `"auto"` to tell from the chip id (at 0x10-0x13 a BMM150, at 0x14 or 0x15 a BMM350; on SPI a BMM150). Then a chip that is not the one given is refused. |
| `address` | 0x14 (BMM150: 0x13) | The I²C address, as a number (20) or a string (`"0x14"`). BMM150: 0x10-0x13, set by its CSB and SDO pins. BMM350: 0x14 with ADSEL low, 0x15 with ADSEL high. Not used with SPI. |
| `name` | the device | Name in the log. |
| `index` | `index` | Added to the measurements' indexes. |
| `zone`, `subzone` | `zone`, `subzone` | Zone and subzone of the events. |
| `offset`, `declination`, `temperature-correction` | the driver's | As above, for this sensor. |
| `measurements` | the driver's | As above: only the measurements and options given replace the driver's. |
| `enable` | true | Set to false to leave the sensor out. |

A BMM150 is looked for at 0x14 unless `chip` is `"bmm150"` or `address` is given: give one of them. A listed sensor that does not answer is still used: the driver reports it with CLASS1.ERROR and starts sending its readings when it answers (with `"chip" : "auto"`, the chip id is read then). Autodetection skips the bus and address pairs listed in `sensors`. The driver does not start if no sensor is listed and none is found.

### Simulated sensors

For tests without hardware, a device can be `simulate:<x>,<y>,<z>[,<°C>][,<chip>]`, for example `simulate:18.5,-4.2,-44,22.5,bmm150`: a chip measuring that field in µT (x and y -1300 to 1300, z -2000 to 2000) and temperature (25 °C if not given). The chip is a BMM350 if not given; it is at 0x13 if it is a BMM150 and at 0x14 if it is a BMM350. It has the registers Bosch's code uses: the BMM150's trim values and suspend, the BMM350's OTP calibration and power commands. `simulate:none` is a missing sensor.

### General

| Option | Default | Description |
|--------|---------|-------------|
| `debug` | false | Log every reading. |
| `write` | false | Not used: the driver has no settings that can be changed remotely. |
| `rx-filter` | all | Filter for the events from the host. The driver does not act on them. |
| `max-queue-size` | 32000 | Maximum number of events in the queues. |

### Logging

| Option | Description |
|--------|-------------|
| `console-enable-log` | Log to the console. |
| `console-log-level` | off, critical, error, warn, info, debug or trace. |
| `console-pattern` | [spdlog pattern](https://github.com/gabime/spdlog/wiki/3.-Custom-formatting). |
| `file-enable-log` | Log to a file. |
| `file-log-level` | off, critical, error, warn, info, debug or trace. |
| `file-pattern` | spdlog pattern. |
| `file-path` | The log file. The user that runs the driver must be allowed to write it. |
| `file-max-size` | Size in bytes at which the file is rotated. |
| `file-max-files` | Number of rotated files kept. |

[filename](./bottom-copyright.md ':include')
