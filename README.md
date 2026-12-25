# smart-kart（智能卡丁车开源子系统合集）

> 一句话看懂：**这是智能卡丁车里“脚底下的电子踏板”和“脑子里的两机仿真导航”合集**——踏板那块小板子每 20 毫秒把油门和刹车踩了多少打包喊给 CAN 总线；电脑这边则把卡丁车的 3D 物理仿真和建图导航拆到两台机器上跑，告别一台电脑内存爆满卡成 PPT。

---

## 1. 核心玩法：它们怎么配合运转？

### 子系统一：`pedal-ecu/`（线控踏板 ECU）
就像一个**把脚踩动作翻译成数字暗号的哨兵**：
- 霍尔油门/刹车踏板输出模拟电压 → 接进 ESP32-C3 的两个 ADC 口（`GPIO0` / `GPIO1`）。
- 板子每秒测很多次电压并做 16 次平均，对照存在 Flash 里的校准值换算成 `0~100%` 开度。
- 再按 **50 Hz（每 20 ms 一次）** 通过 `SN65HVD230` 收发器向 CAN 总线（波特率 `500 kbps`，标准帧 **ID `0x04`**）广播油门、刹车、标志位和 CRC8 校验字节；每 **500 ms** 发一次心跳报平安。

```text
  霍尔油门 ──► GPIO0 (ADC1_CH0) ┐                  ┌─► TXD (GPIO6) ──┐
                                ├─► ESP32-C3 ECU ──┤                 ├──► SN65HVD230 ──► CAN 总线 (500kbps, ID 0x04)
  霍尔刹车 ──► GPIO1 (ADC1_CH1) ┘   (50Hz PDO/校准) └─► RXD (GPIO7) ──┘   (STBY: GPIO10 拉低使能)
```

### 子系统二：`ros2-multimachine/`（ROS 2 Jazzy 双机部署）
就像**把“演戏的舞台”和“动脑的导演”拆到两间屋子**：
- **仿真侧（本机 Windows / Docker Desktop，`sim_side.launch.py`）**：专心跑 Gazebo 物理仿真、控制器、虚拟激光雷达（`/scan`）、时钟桥和里程中继。
- **运行侧（J3455 原生 Ubuntu 24.04，`nav_side.launch.py`）**：专心跑 SLAM 建图定位、Nav2 路径规划和 RViz 显示（未来真车阶段只换传感器和下位机驱动，算法栈直接复用）。
- 两侧通过 **ROS 2 DDS + Fast DDS Discovery Server（端口 `11811`）** 跨机单播通信，绕开 Docker 多播隔离。

```text
   本机 Windows (仿真侧 容器)            ROS 2 DDS / Fast DDS           J3455 Ubuntu (运行侧 容器)
  ┌──────────────────────────┐        (Discovery Server :11811)       ┌──────────────────────────┐
  │ sim_side.launch.py       │  ◄──────────────────────────────────►  │ nav_side.launch.py       │
  │ Gazebo / 控制器 / 雷达仿真│     /scan  /odom  /tf  /cmd_vel        │ SLAM Toolbox / Nav2/RViz │
  └──────────────────────────┘                                        └──────────────────────────┘
```

---

## 2. 怎么用 / 怎么跑起来

### 2.1 编译与烧录 `pedal-ecu/`（ESP32-C3 + ESP-IDF v5.3）

```powershell
cd pedal-ecu
# 方式一（推荐）：一键编译脚本（首次自动带 -DIDF_TARGET=esp32c3 配置，避开中文 PATH 问题）
.\build_ecu.ps1

# 烧录并看串口日志（替换 COMx 为实际端口）
idf.py -p COMx flash monitor
```

> 预期结果：生成固件 `build/pedal_ecu.bin`（约 225 KB）。可用 `python tools/crc8_check.py` 校验 CRC8 算法一致性。

### 2.2 CAN 在线校准踏板（协议 5.2 节）

指令经网关 `0x05` 发往踏板 ECU `0x04`（响应也走 `0x04`），默认出厂区间为 **800 mV ~ 2800 mV**：
1. 不踩油门 → 发 `[0x20, 0x00]`（记录油门 0%）
2. 油门踩到底 → 发 `[0x20, 0x01]`（记录油门 100%）
3. 不踩刹车 → 发 `[0x20, 0x02]`（记录刹车 0%）
4. 刹车踩到底 → 发 `[0x20, 0x03]`（记录刹车 100%）
5. 保存到 Flash → 发 `[0x21, 0x00]`（写入 NVS 永久保存）

> 其他查询/复位指令：`[0x22, 0x00/0x01]` 查询油门/刹车校准范围；`[0x23, 0x00]` 恢复出厂。详细帧格式见 [pedal-ecu/README.md](pedal-ecu/README.md)。

### 2.3 启动 ROS 2 双机仿真与导航

前提：两侧已导入 `kart-ros:jazzy` Docker 镜像（`docker load -i kart_ros_jazzy.tar`），并已启动 Fast DDS Discovery Server（端口 `11811`）。

```bash
# 运行侧（J3455，原生 Linux 推荐 --network host）
docker run -d --name kart_nav --network host \
  -e ROS_DOMAIN_ID=42 \
  -e ROS_DISCOVERY_SERVER=127.0.0.1:11811 \
  kart-ros:jazzy bash -c 'source /opt/ros/jazzy/setup.bash; source /root/kart_ws/install/setup.bash; ros2 launch kart_bringup nav_side.launch.py'

# 仿真侧（本机容器，把 <J3455_IP> 换成实际局域网 IP）
docker run -d --name kart_sim --network bridge \
  -e ROS_DOMAIN_ID=42 \
  -e ROS_DISCOVERY_SERVER=<J3455_IP>:11811 \
  kart-ros:jazzy bash -c 'source /opt/ros/jazzy/setup.bash; source /root/kart_ws/install/setup.bash; ros2 launch kart_bringup sim_side.launch.py'
```

> 预期结果：执行 `ros2 topic list` 能看到跨机话题（`/scan`、`/odom`、`/map`、`/cmd_vel`）；`ros2 topic echo /scan --once` 能收到本机发出的虚拟激光数据。详见 [ros2-multimachine/多机部署说明.md](ros2-multimachine/多机部署说明.md)。

---

## 3. 文件夹大白话地图

| 目录 | 一句话人话说明 | 关键文件 |
| :--- | :--- | :--- |
| `pedal-ecu/` | **下位机线控踏板固件**：ESP32-C3 采双霍尔电压、做安全故障保护和 CRC8，走 CAN ID `0x04` 广播 | `main/main.c`、`adc_reader.c`、`calibration.c`、`protocol.c`、`crc8.c`、`build_ecu.ps1`、`tools/crc8_check.py` |
| `ros2-multimachine/` | **上位机双机部署包**：把 Gazebo 仿真与 SLAM/Nav2 导航拆到两台机器跑的 launch 文件与教程 | `sim_side.launch.py`、`nav_side.launch.py`、`多机部署说明.md` |

---

## 4. 版本与未入库说明

- **当前 Git Tag**：`v1.0.0`
- **刻意没入库的东西**（详见 `.gitignore`）：
  1. **大型 ROS Docker 镜像归档包**：约 **1.44 GB** 的压缩 Docker 镜像 `.tar`（以及未压缩的 `kart_ros_jazzy.tar`）均刻意排除在仓库外，仓库只保留轻量化源码与部署配置。
  2. **构建产物与缓存**：`build/`、`sdkconfig`、`sdkconfig.old`、`managed_components/`、`dependencies.lock`、`__pycache__/`、`*.tar.gz`。

---

## 5. 给未来 AI 的接手卡片

- **核心入口文件**：
  - 踏板固件：`pedal-ecu/main/main.c`、`protocol.c`、`adc_reader.c`、`calibration.c`、`crc8.c`
  - 校验小工具：`pedal-ecu/tools/crc8_check.py`
  - 双机 launch：`ros2-multimachine/sim_side.launch.py`、`ros2-multimachine/nav_side.launch.py`
- **本机工具链**：`C:\Espressif`（ESP-IDF v5.3，目标 `esp32c3`）、Docker Desktop（仿真侧容器）
- **修改后怎么验证**：
  - 改踏板协议/CRC：`python pedal-ecu/tools/crc8_check.py` + `pedal-ecu/build_ecu.ps1` 确认编译通过。
  - 改多机 launch：两侧容器启动后检查 `ros2 topic list` 与 `ros2 topic echo /scan --once`。
- **绝对不能踩的坑**：
  1. **ESP32-C3 的 `GPIO2/GPIO8/GPIO9` 是启动（strapping）引脚，千万不要接踏板信号**；`GPIO20/21` 是 UART0 调试口也不要占用。
  2. **CRC8 参数以源码为准**：`poly 0x2F, init 0xFF, MSB-first, xorout 0x00`；协议文档旧示例 `(50, 30, 0x03) -> 0x7A` 是占位值，实际计算值为 `0x83`。
  3. **电压超校准范围 ±200 mV 会触发安全故障（0x07）**：开度强制输出 `0`，心跳 Byte0 切为 `0x03`（STOP），恢复后自动回到 `0x01`。
  4. **首次编译 `pedal-ecu` 务必用 `build_ecu.ps1`**：直接 `idf.py build` 不传 `-DIDF_TARGET=esp32c3` 会在含中文的 PATH 下报错。
