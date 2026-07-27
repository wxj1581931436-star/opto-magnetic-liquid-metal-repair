# Hardware and Wiring

This page records the wiring used by the summer-camp prototype. Check the silk-screen labels on the actual boards before powering anything. Different motor-driver modules can use different input polarity and supply requirements.

## System blocks

```text
Light source
    -> 4 x 4 LDR array
    -> CD74HC4067 analogue multiplexer
    -> ESP32-S3 ADC
    -> coordinate conversion
    -> X/Y pulse-direction motor drivers
    -> XY stage with a magnet
    -> magnetic liquid-metal droplet
```

## ESP32-S3 to CD74HC4067

The LDR PCB provides the divider output to the multiplexer. The ESP32-S3 reads the common `SIG` output with ADC1 channel 0.

| ESP32-S3 | CD74HC4067 | Purpose |
| --- | --- | --- |
| 3V3 | VCC | Multiplexer and divider supply |
| GND | GND and EN | Shared ground; EN low enables the multiplexer |
| GPIO1 | SIG | Analogue voltage from the selected LDR divider |
| GPIO4 | S0 | Address bit 0 |
| GPIO5 | S1 | Address bit 1 |
| GPIO6 | S2 | Address bit 2 |
| GPIO7 | S3 | Address bit 3 |

Each LDR and its 10 kOhm resistor form a divider. The selected divider voltage is converted by the ADC into a raw value from 0 to 4095. A higher or lower value under light depends on which side of the divider is connected to 3V3; calibrate the threshold using the diagnostic log rather than assuming the direction.

The installed PCB was physically rotated relative to its electrical channel ordering. Firmware performs a 180-degree coordinate rotation after reading the peak channel. Do not remove that correction unless the sensor board is remounted and revalidated.

## ESP32-S3 to motor drivers

The prototype used two pulse/direction stepper-driver modules. Its tested logic arrangement is listed below.

| Axis | ESP32-S3 signal | Driver terminal |
| --- | --- | --- |
| X STEP | GPIO15 | PUL- |
| X DIR | GPIO16 | DIR- |
| Y STEP | GPIO18 | PUL- |
| Y DIR | GPIO21 | DIR- |
| Logic positive | 3V3 | Both PUL+ and DIR+ |

`ENA+` and `ENA-` were not used in the demonstrated setup. The firmware's shared enable GPIO17 is a provision for drivers that expose a compatible enable input; do not connect it blindly to an unfamiliar driver.

## Power

- Use a supervised 12 V DC bench supply only for the two motor drivers and their stepper motors.
- Power the ESP32-S3 through USB during firmware development.
- Connect the controller ground to the driver signal reference only when required by the actual driver input topology. The demonstrated PUL+/DIR+ 3.3 V wiring is an opto-input style connection; consult the driver label or manual before changing it.
- Never connect 12 V to an ESP32-S3 GPIO or 3V3 pin.

## Mechanical geometry

The LDR PCB is 100 mm x 100 mm. LDR centres were designed at 12.5, 37.5, 62.5 and 87.5 mm in each direction, giving 25 mm centre-to-centre spacing. The code uses the same geometry and a nominal 100 mm x 100 mm stage travel.

Two sensor channels, C2 and C3, were unavailable during prototype testing. They were reserved as a possible liquid-metal reservoir/home region rather than used for light detection.
