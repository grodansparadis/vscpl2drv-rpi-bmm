# Events and wiring

## Wiring on a Raspberry Pi

### I²C

| Board | Raspberry Pi pin | Signal |
|-------|------------------|--------|
| VIN / VCC | 1 (3.3 V) | Power. Boards with a regulator also take 5 V, but 3.3 V keeps the bus at the Pi's level. |
| GND | 6 | Ground |
| SDA / SDI | 3 (GPIO 2) | I²C1 SDA (`/dev/i2c-1`) |
| SCL / SCK | 5 (GPIO 3) | I²C1 SCL |
| CSB, SDO (BMM150) | GND or 3.3 V | The address: 0x10 (both low), 0x11 (SDO high), 0x12 (CSB high) or 0x13 (both high). Many boards set them already. |
| ADSEL (BMM350) | GND or 3.3 V | The address: 0x14 (low) or 0x15 (high). |
| INT, DRDY | not connected | Not used. |

The Pi has pull-up resistors on pins 3 and 5. Several chips can share the bus at different addresses.

### SPI (BMM150 only)

| Board | Raspberry Pi pin | Signal |
|-------|------------------|--------|
| VIN / VCC | 1 (3.3 V) | Power |
| GND | 6 | Ground |
| SCK | 23 (GPIO 11) | SPI0 SCLK |
| SDI | 19 (GPIO 10) | SPI0 MOSI |
| SDO | 21 (GPIO 9) | SPI0 MISO |
| CSB | 24 (GPIO 8) or 26 (GPIO 7) | CE0 (`/dev/spidev0.0`) or CE1 (`/dev/spidev0.1`) |

The BMM350 has I²C (and I3C) only.

### Mounting the sensor

The sensor measures every magnetic field around it: the Earth's (about 25-65 µT, depending on where you are) and those of magnets, iron, steel, motors, speakers and currents nearby. Mount it away from them, and for a compass level: the heading is right only with the chip lying flat, face up.

## The measurements

The chips measure all the time. Every `interval` seconds the driver reads each sensor (the average of `average` samples) and sends five events (four from a BMM150, which has no temperature):

| Measurement | Type | Unit | Index | How it is made |
|-------------|------|------|-------|----------------|
| Flux density x | 22 | tesla (0) or gauss (1) | 0 | The chip's compensated reading along x, minus `offset`. |
| Flux density y | 22 | tesla (0) or gauss (1) | 1 | Along y. |
| Flux density z | 22 | tesla (0) or gauss (1) | 2 | Along z. |
| Heading | 30 | degree (1) or radian (0) | 3 | atan2(y, x) + `declination`, as 0° to 360°. |
| Temperature | 6 | °C (1), K (0) or °F (2) | 4 | The chip's temperature minus `temperature-correction` (BMM350 only). |

The chip is read with Bosch Sensortec's Sensor API for it, Bosch's own driver: [BMM150](https://github.com/boschsensortec/BMM150_SensorAPI) and [BMM350](https://github.com/boschsensortec/BMM350_SensorAPI). They compensate the readings with the chip's own calibration: the BMM150's trim registers, and the BMM350's OTP memory (offset, sensitivity, temperature and cross-axis corrections).

### The heading

With the chip level, face up, the horizontal field points to magnetic north. The heading is the angle from magnetic north to the chip's x axis, clockwise seen from above: 0° with x pointing north, 90° with x pointing east, and so on. It is worked out as atan2(y, x), which gives this for a chip whose y axis is 90° counterclockwise from its x axis seen from above (as the axes printed on most boards); if yours is the other way, the heading goes the other way round. `declination` is added to it, to make it a heading from true north.

The heading is right only with the chip level: tilted, the vertical part of the Earth's field (larger than the horizontal part in most places) gets into x and y. It is not sent when the horizontal field is less than 1 µT. For a heading that does not depend on the tilt, the tilt must be measured too, with an accelerometer ([vscpl2drv-rpi-bma](https://github.com/grodansparadis/vscpl2drv-rpi-bma)), and the two combined.

### Calibration

Magnets and iron mounted with the sensor add a field that turns with it: the hard iron offset. It shifts the readings and spoils the heading. To find it, turn the sensor slowly through all directions (for a compass at least a full turn, level) with `"debug" : true`, and note the largest and smallest reading of each axis in the log. The offset of each axis is the middle of the two: (max + min) / 2. Set it in `offset`, in µT. Soft iron (iron that only bends the Earth's field) is not corrected.

### Measurement events

The class and its data depend on `vscp-class`:

| `vscp-class` | Class | Data |
|--------------|-------|------|
| 10 (default) | [CLASS1.MEASUREMENT](https://grodansparadis.github.io/vscp-doc-spec/#/./class1.measurement) | Byte 0: coding, unit and sensor index (0-7). Bytes 1-: the value as a float, a string or a normalized integer (`coding`). |
| 60 | [CLASS1.MEASUREMENT64](https://grodansparadis.github.io/vscp-doc-spec/#/./class1.measurement64) | The value as a double. |
| 65 | [CLASS1.MEASUREZONE](https://grodansparadis.github.io/vscp-doc-spec/#/./class1.measurezone) | Byte 0: index, byte 1: zone, byte 2: subzone, bytes 3-: the value as a normalized integer. |
| 70 | [CLASS1.MEASUREMENT32](https://grodansparadis.github.io/vscp-doc-spec/#/./class1.measurement32) | The value as a float. |
| 1040 | [CLASS2.MEASUREMENT_STR](https://grodansparadis.github.io/vscp-doc-spec/#/./class2.measurement_str) | Byte 0: index, byte 1: zone, byte 2: subzone, byte 3: unit, bytes 4-: the value as a string. |
| 1060 | [CLASS2.MEASUREMENT_FLOAT](https://grodansparadis.github.io/vscp-doc-spec/#/./class2.measurement_float) | Byte 0: index, byte 1: zone, byte 2: subzone, byte 3: unit, bytes 4-11: the value as a double. |

All multi-byte values are sent MSB first. CLASS1.MEASUREMENT has room for sensor index 0-7 only (the three lowest bits are used). CLASS1.MEASUREMENT32 and 64 have no index or unit: tell the measurements apart by type and `guid-id` (the three flux densities have the same type), and the values are then in the `flux-unit` and `angle-unit` given.

A value as a normalized integer (`"coding" : "normalized"`, and class 65) has up to seven significant digits; with class 65 it gets fewer if it does not fit in three bytes. The driver codes it itself, negative values and values as small as a field in tesla included.

### Examples

20 µT along x (index 0) as CLASS1.MEASUREMENT with float coding (the default), in tesla:

```
class 10, type 22, data A0,37,A7,C5,AC
```

0xA0 is float coding (101), unit tesla (00) and sensor index 0 (000). 0x37A7C5AC is 0.00002.

A heading of 345.96° (index 3, unit degree):

```
class 10, type 30, data AB,43,AC,FA,E1
```

-42 µT along z as CLASS2.MEASUREMENT_FLOAT with zone 1 and subzone 2:

```
class 1060, type 22, data 02,01,02,00,BF,06,05,25,02,EE,C7,C9
```

## Error events

When a sensor stops answering, the driver sends [CLASS1.ERROR](https://grodansparadis.github.io/vscp-doc-spec/#/./class1.error), type 13 (hardware error), once:

| Byte | Content |
|------|---------|
| 0 | Sensor index (the sensor's `index`) |
| 1 | Zone |
| 2 | Subzone |

No reading is sent for the sensor while the error lasts. Before each later reading the driver resets the chip and sets it up again, and when it answers the readings start again. Turn the error events off with `"report-errors" : false`; the log still has the errors.

## Events to the driver

The driver acts on no events from the host.

[filename](./bottom-copyright.md ':include')
