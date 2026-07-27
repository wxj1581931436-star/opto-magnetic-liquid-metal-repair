# Opto-Magnetic Liquid Metal Repair Controller

[English summary](#english-summary) | [硬件接线](docs/hardware-and-wiring.md) | [校准与测试](docs/calibration-and-test.md)

一个面向夏令营原型演示的 ESP32-S3 控制工程：用光信号定位 4 x 4 光敏电阻阵列中的目标位置，再控制 XY 滑台上的磁铁移动，为磁响应液态金属滴提供指定方向的磁驱动。

> 这是一个研究原型，不是已经产品化的自修复电子皮肤。仓库如实保留已经验证的控制部分，并标出仍需实物实验验证的液态金属修复部分。

## 工作流程

```text
光照目标
  -> 4 x 4 LDR 阵列
  -> CD74HC4067 逐通道选通
  -> ESP32-S3 ADC 读取 0-4095 原始值
  -> 找到最亮位置并进行 180 度坐标修正
  -> 网格坐标换算为 XY 滑台脉冲数
  -> 两轴同步运动磁铁
  -> 引导 LM-Fe 液态金属滴靠近目标断点
```

## 已完成到什么程度

| 项目 | 状态 | 说明 |
| --- | --- | --- |
| 16 路 LDR 扫描 | 已在原型验证 | CD74HC4067 通过 S0-S3 轮流选择通道，ESP32-S3 ADC 读取分压值。 |
| 光点定位 | 已在原型验证 | 当前默认使用最亮点（peak）算法；也保留了加权质心算法。 |
| PCB 方向校正 | 已在原型验证 | 传感器板安装方向与电气通道相反，固件已进行 180 度旋转。 |
| XY 同步运动 | 已在原型验证 | 两轴使用脉冲/方向驱动，参数可在 `menuconfig` 校准。 |
| 自动机械回零 | 未完成 | 当前未安装限位开关，开机时不能自动得知真实位置。 |
| 液态金属电路修复 | 待系统实测 | 需要在最终柔性线路、液滴配方与磁场距离下量化验证。 |

## 硬件组成

- ESP32-S3 开发板
- 4 x 4 光敏电阻（LDR）阵列与 16 个 10 kOhm 分压电阻
- CD74HC4067 16 路模拟多路复用器
- 两台步进电机、两块脉冲/方向步进驱动器和 12 V 直流电源
- XY 丝杆滑台、磁铁、LM-Fe 磁响应液态金属滴

具体引脚和电源说明在 [硬件接线](docs/hardware-and-wiring.md)。

## 目录

```text
main/
  core/        纯 C 的光定位、坐标换算与路径规划
  hardware/    ESP-IDF 下的 MUX/ADC 与步进脉冲驱动
  main.c       扫描、定位和运动主循环
host_tests/    不接硬件即可运行的逻辑测试
docs/          接线、校准、安全边界和项目记录
assets/        可选的实物照片、演示视频链接和结构图
```

## 快速开始

### 1. 先在电脑上验证算法

要求：Windows、MinGW GCC。

```powershell
Set-Location .
& D:\MinGW\bin\gcc.exe -std=c11 -Wall -Wextra -Werror -I main/core host_tests/test_logic.c main/core/light_locator.c main/core/xy_logic.c -o build-host\logic_tests.exe
.\build-host\logic_tests.exe
```

看到 `All logic tests passed.` 即表示坐标定位、180 度校正、步数换算和分段路径规划通过了电脑端测试。

### 2. 编译与烧录 ESP32-S3

要求：ESP-IDF v5.5.4、ESP32-S3 开发板。将 `COM5` 改为自己的串口。

```powershell
Set-Location .
idf.py set-target esp32s3
idf.py -B build-s3 build
idf.py -B build-s3 -p COM5 flash monitor
```

第一次上电请只测试 LDR 诊断模式，确认光照位置与串口坐标一致后，再允许电机输出。详细顺序见 [校准与测试](docs/calibration-and-test.md)。

## 重要安全边界

- ESP32 GPIO 只能使用 3.3 V 逻辑电平，绝不能直接接入 12 V。
- 运动前让滑台周围保持空旷，先设置低电流限制。
- 当前没有限位开关，软件位置只是估计值。每次上电前都应把磁铁放到同一手动基准位置。
- 不要因为电脑端测试通过，就认为液态金属修复已经完成。实际电路导通、自修复稳定性和重复次数都需单独测量。

## 下一步

1. 加装 X/Y 最小端限位开关，实现安全回零。
2. 为 LM-Fe 液滴建立储液槽和分段运输策略。
3. 接入断路 LED 测试线路，记录修复前后的通断、电阻和重复次数。
4. 上传已脱敏的实物照片、接线图和演示视频到 `assets/` 或 Release。

## License

本项目采用 [MIT License](LICENSE)。欢迎用于学习、复现和改进；涉及液态金属、电源和运动结构时请遵守实验室安全规范。

## English Summary

This ESP-IDF project drives an optically addressed, magnetically actuated liquid-metal repair prototype. A 4 x 4 LDR array is scanned through a CD74HC4067. The ESP32-S3 detects the brightest cell, applies the verified 180-degree board-orientation correction, converts the grid coordinate to stage pulses, and moves an XY magnetic stage.

The repository documents a prototype: LDR scanning, coordinate processing, and two-axis motion were demonstrated. Limit-switch homing and repeatable electrical repair by the liquid metal require further physical validation.
