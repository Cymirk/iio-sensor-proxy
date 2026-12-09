# iio-sensor-proxy: IIO Hinge Support

Experimental hinge-angle support for iio-sensor-proxy 3.9.

This project adds generic IIO buffer hinge support and exposes hinge,
screen, and keyboard angles through the SensorProxy D-Bus interface.

**Test hardware:** ASUS ROG Zephyrus Duo GX651AR  
**OS:** Fedora 45  
**Kernel:** 7.3.8-300.fc45  
**Status:** Working hardware proof of concept. Not yet upstream.

## Features

- New IIO buffer hinge driver.
- Hinge, screen, and keyboard angle channels.
- D-Bus properties: HasHinge, HingeAngle, ScreenAngle, KeyboardAngle.
- D-Bus methods: ClaimHinge and ReleaseHinge.
- Generic IIO udev discovery rule.
- Automated hinge integration test.
- Hinge-specific discovery fix.

## Hardware data path

Intel HID Sensor Hub
→ Linux hinge kernel driver
→ IIO hinge device
→ IIO buffered angle channels
→ iio-sensor-proxy hinge driver
→ SensorProxy D-Bus interface
→ Desktop applications

## Validation

- Build completed successfully.
- 23 integration tests passed; 0 failed.
- Real hardware hinge discovery confirmed.
- D-Bus HasHinge returned true.
- Live hinge and screen angle updates confirmed.

See [Hardware Validation](docs/HARDWARE-VALIDATION.md)
for the investigation and test results.

## Complete patch

[View the complete hinge-support patch](patches/iio-sensor-proxy-hinge-complete.patch).

## Upstream status

This is an experimental implementation, not an official Fedora
package or an upstream release.

The original project README is preserved in
[docs/UPSTREAM-README.md](docs/UPSTREAM-README.md).
