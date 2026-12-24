# OpenLCR on real hardware

[Back to the project README](../README.md)

These photographs document the original FNIRSI LCR-P1 running OpenLCR.
Most have been cropped, aligned and background-cleaned for clarity; the
Hello World milestone photograph is the original capture. The LCD readings
are from the physical device. The images document development builds and may
not reflect the latest firmware release.

## Boot and firmware identity

| Boot screen | About screen |
| :---: | :---: |
| <img src="images/boot.webp" alt="OpenLCR v1.0.0 boot screen" width="400"> | <img src="images/about.webp" alt="OpenLCR v1.0.0 About screen with build and author details" width="400"> |

## Component and sensor testing

| P-channel MOSFET | DHT22 module in the tester socket |
| :---: | :---: |
| <img src="images/mosfet.webp" alt="P-channel MOSFET identification" width="400"> | <img src="images/dht22-sensor.webp" alt="Connected DHT22 module" width="400"> |

## Firmware interface

| Measurements menu | DHT22 readout |
| :---: | :---: |
| <img src="images/measurements-menu.webp" alt="Manual measurement modes menu" width="320"> | <img src="images/dht22-reading.webp" alt="DHT22 temperature and humidity" width="320"> |

| Potentiometer mode | Diagnostics |
| :---: | :---: |
| <img src="images/potentiometer.webp" alt="Potentiometer mode with no component connected, displaying OPEN" width="320"> | <img src="images/diagnostics.webp" alt="Internal battery and calibration diagnostics page" width="320"> |

The potentiometer photograph shows the open-socket state, not a measured
potentiometer value.

## Where it started

<p align="center">
  <img src="images/hello-world.jpg" alt="First custom Hello World firmware running on the FNIRSI LCR-P1" width="380">
</p>

The early December 2026 Hello World milestone: custom firmware displayed text
on the device's LCD, before the expanded measurement interface was developed.
