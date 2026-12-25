# smart-kart

智能卡丁车开源子系统合集，包含下位机 CAN 踏板 ECU 固件与上位机 ROS 2 Jazzy 多机部署配置。

## 目录结构

- `pedal-ecu/`：基于 ESP32-C3 的线控油门/刹车踏板 ECU 固件（ESP-IDF），负责 ADC 采集与 CAN 总线报文收发。
  - 详情见 [pedal-ecu/README.md](pedal-ecu/README.md)
- `ros2-multimachine/`：ROS 2 Jazzy 仿真与导航多机部署 launch 文件及说明文档。
  - 详情见 [ros2-multimachine/多机部署说明.md](ros2-multimachine/多机部署说明.md)

## 说明

本仓库仅收录轻量级源码与部署配置，不包含大型 ROS Docker 镜像归档包（`.tar`）。
