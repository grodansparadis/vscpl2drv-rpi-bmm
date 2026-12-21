# FAQ

## The driver does not start: "No BMM150 or BMM350 found"

* Check that I²C is on: `ls /dev/i2c-*` must list devices (see [Install the driver](./install.md#turn-on-i2c)).
* Check the wiring, and that the board has power. `i2cdetect -y 1` (package i2c-tools) must show `10`-`13` (BMM150), or `14` or `15` (BMM350).
* A sensor on SPI is not found by itself: list it in `sensors` with its `/dev/spidevB.C` and `"chip" : "bmm150"`.
* Run the driver with `"debug" : true` and `"console-log-level" : "debug"`: the log tells which buses were looked at.
* List the sensor in `sensors`: a listed sensor is used even if it does not answer at start.

## "Failed to open /dev/i2c-1: Permission denied"

The user that runs the driver is not in the **i2c** group (**spi** for `/dev/spidev*`):

```bash
sudo usermod -aG i2c,spi vscp
```

Then restart the daemon (or log in again).

## "Failed to select address 0x14 on /dev/i2c-1: Device or resource busy"

A kernel driver has the sensor, see [Install the driver](./install.md#turn-on-i2c). Remove the overlay (or the device) and reboot.

## "has chip id 0x..: it is not a BMM150" (or BMM350)

Another chip answers at the address: 0x10-0x15 are used by other chips too, such as Bosch's BMA400 accelerometer at 0x14 and 0x15. List the sensors you have in `sensors`, with `autodetect` off. The driver tells the chips apart by address: at 0x10-0x13 it looks for a BMM150, at 0x14 and 0x15 for a BMM350.

## A BMM150 sensor at 0x14?

A sensor listed without `chip` and `address` is looked for at 0x14, a BMM350's address. Give a BMM150 `"chip" : "bmm150"` (then 0x13 is used) or its `address`.

## The heading is wrong

* Calibrate: magnets and iron near the sensor shift the readings. Find the `offset` as in [Calibration](./using.md#calibration).
* Keep the chip level: tilted, the vertical part of the Earth's field gets into the heading.
* Check which way the axes are printed on the board: the heading is the angle from north to the x axis, and goes clockwise if the y axis is 90° counterclockwise from x, seen from above.
* For a heading from true north, set `declination`: in some places it is more than 10°.
* Keep it away from motors, speakers, power cables and steel: they change the field where the sensor is, and that cannot be calibrated away.

## Why is there no heading?

It is not sent when the horizontal field (x and y, after the offset) is less than 1 µT: the sensor points up or down, or something shields it.

## The field is far from the Earth's

The Earth's field is about 25-65 µT, depending on where you are (larger near the poles). A much larger reading comes from a magnet or iron near the sensor, and changes when you move it; a steady one is the offset, see [Calibration](./using.md#calibration). Readings in tesla are small numbers: 50 µT is 0.00005 T. Use `"flux-unit" : "gauss"` for 0.5 G.

## Why is there no temperature from the BMM150?

The BMM150 has no temperature reading of its own (it measures one inside, to compensate, but does not tell it).

## The temperature is too high

The temperature is that of the chip, warmed by the board and anything near it: it is not the air temperature. Use `temperature-correction` to lower it.

## Which accuracy should I use?

`"regular"` (the default) suits most uses. `"high"` gives the least noise for a steady compass; `"low-power"` the least current on a battery. Averaging (`average`) lowers the noise too.

## Can I use two sensors on one bus?

Yes, at different addresses: four BMM150s at 0x10-0x13 and two BMM350s at 0x14 and 0x15. More need more buses, see [Install the driver](./install.md#turn-on-i2c), or SPI for BMM150s. Give them different `index` (8 apart: each uses five) or `zone`, or `guid-id`.

## Does it read other magnetometers, such as the QMC5883L?

No. Each chip needs its own code: the driver reads the chips that tell the BMM150's or BMM350's chip id. The magnetometer in Bosch's BMC150 is a BMM150 and is read as one; others, such as the QMC5883L, HMC5883L or LIS3MDL, are not.

## Does it work on other computers than the Raspberry Pi?

Yes, on any Linux computer with I²C (i2c-dev) or SPI (spidev), such as BeagleBone, Orange Pi or Rock Pi boards.

## Where do I find the VSCP level II driver API specification?

[Here](https://grodansparadis.github.io/vscp-doc-spec/#/./vscp_driver_interfaces).

## Which license is used?

The driver code is released under the MIT license. The documentation is licensed under Creative Commons BY 4.0.

[filename](./bottom-copyright.md ':include')
