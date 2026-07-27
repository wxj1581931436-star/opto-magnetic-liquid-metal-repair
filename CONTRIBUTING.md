# Contributing

Thanks for improving this prototype.

## Before opening an issue

Include the following information so that a result can be reproduced:

1. ESP32-S3 development-board model and ESP-IDF version.
2. The GPIO wiring and motor-driver model.
3. The `menuconfig` values that differ from `sdkconfig.defaults`.
4. A serial log showing the observed behaviour.

## Before opening a pull request

1. Keep generated files (`build*/`, `sdkconfig`, serial logs) out of the pull request.
2. Run the host logic test described in [README.md](README.md).
3. Explain whether the change was verified on hardware, only compiled, or only tested on the host.
4. Do not claim a liquid-metal repair result unless the physical repair circuit was measured.

## Safety

Use an isolated, supervised low-voltage bench supply for the motor system. Do not add mains wiring instructions or personal information to this repository.
