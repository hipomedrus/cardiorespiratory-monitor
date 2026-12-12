# Cardiorespiratory Monitor

Rev B prototype hardware for ECG and photoplethysmography (PPG) acquisition. The board brings an ADS1292R analog front end and a MAX30102 breakout together on an nRF52840 DK shield.

![3D render of the Rev B PCB](docs/images/pcb.png)

## Hardware

The ADS1292R connects to the nRF52840 over SPI. The MAX30102 breakout uses I²C. Rev B includes probe points for board bring-up, an adapter sheet for the ADS1292R, and connections for a TP4056 charger module and a TPS63030 regulator module.

Open [`hardware/CardiorespiratoryMonitor_PCB_RevB.kicad_pro`](hardware/CardiorespiratoryMonitor_PCB_RevB.kicad_pro) in KiCad 10. The project uses local libraries included under `hardware/`.

- [Main schematic](docs/images/schematic.png)
- [ADS1292R adapter sheet](docs/images/ads1292r-adapter.png)

## Firmware

The bring-up firmware sends a non-connectable `CRM_DIAG` Bluetooth LE advertisement. Four GPIO outputs mark application startup, Bluetooth initialization, advertisement startup, and errors. Sensor acquisition and streaming are pending.

With nRF Connect SDK v3.4.1 active, build for the nRF52840 DK from the repository root:

```bash
west build --no-sysbuild -b nrf52840dk/nrf52840 -d build firmware
```

## Validation

Rev B has zero DRC violations, unconnected pads, or schematic-to-PCB differences in KiCad 10.0.8. ERC reports seven warnings for net labels and wire endpoints, with zero errors. The repository documents a prototype. Clinical performance has not been validated.
