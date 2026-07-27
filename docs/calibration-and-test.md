# Calibration and Test Procedure

## 1. Test pure logic on the PC

Open PowerShell:

```powershell
Set-Location .
& D:\MinGW\bin\gcc.exe -std=c11 -Wall -Wextra -Werror -I main/core host_tests/test_logic.c main/core/light_locator.c main/core/xy_logic.c -o build-host\logic_tests.exe
.\build-host\logic_tests.exe
```

Expected output:

```text
All logic tests passed.
```

These tests cover strongest-sensor detection, the 180-degree coordinate correction, threshold rejection, grid-to-step conversion, coordinate clamping, deadband filtering and segmented motion planning. They do not test motors or LDR hardware.

## 2. Build the ESP32-S3 firmware

Use an ESP-IDF v5.5.4 terminal. The port below is an example.

```powershell
Set-Location .
idf.py set-target esp32s3
idf.py -B build-s3 build
idf.py -B build-s3 -p COM5 flash monitor
```

Exit the serial monitor with `Ctrl + ]`.

`build-s3` and `sdkconfig` are deliberately ignored by Git because they are generated for one computer and one board. Start from `sdkconfig.defaults`, then use `idf.py menuconfig` to set calibration values.

## 3. Validate the LDR array before moving the stage

In `idf.py menuconfig`, enter `Liquid metal repair controller` and:

1. Enable `LDR diagnostic mode`.
2. Leave `Allow STEP pulses to reach motor drivers` disabled.
3. Set `Light detection ADC threshold` below a deliberately illuminated value and above normal background.

Flash and illuminate one sensor at a time. The serial output prints a peak channel, a corrected physical grid coordinate, and all 16 raw readings. Confirm that the printed position matches the physical board before enabling the motors.

## 4. Calibrate motion safely

1. Keep the stage clear and use a low current limit on the 12 V bench supply.
2. Confirm the driver model and its pulse-input polarity.
3. Enable `Run one coordinated X/Y motor self-test after startup` first. Observe each axis and correct an inverted direction in menuconfig rather than swapping wires while powered.
4. Measure a commanded travel. Update `X axis steps per mm` and `Y axis steps per mm` independently. The demonstrated system required 800 pulses/mm after mechanical calibration, but this value belongs to that particular slide and driver microstep setting.
5. Disable the self-test, enable `Allow STEP pulses to reach motor drivers`, then test one illuminated grid location at a time.

## 5. Known limitations

- The prototype has no installed limit switches. At power-on the firmware cannot know the real magnet position; place it at the agreed manual home position before powering the system.
- A stage hitting its mechanical end can damage the experiment. Keep travel values conservative until physical limits are added.
- The LDR threshold changes with ambient light and source distance. Recheck it before every demonstration.
- Light-location and stage-motion functions were tested. Repeatable liquid-metal transport and electrical self-repair still need a dedicated physical test protocol.
