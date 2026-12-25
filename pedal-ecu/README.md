# 踏板ECU (Pedal ECU) — 卡丁车智能线控系统

CAN ID `0x04` 节点，基于 **ESP32-C3 + ESP-IDF v5.3 (C)**。
周期广播油门/刹车开度 (50Hz)，支持 CAN 在线校准 (协议 5.2 节 0x20~0x23)。

---

## 1. 硬件连接

### 1.1 引脚分配

| ESP32-C3 引脚 | 功能            | 接往                         | 说明 |
|---------------|-----------------|------------------------------|------|
| **GPIO0**     | ADC1_CH0        | 油门踏板信号 (霍尔)          | 加 0.1µF 滤波电容到 GND |
| **GPIO1**     | ADC1_CH1        | 刹车踏板信号 (霍尔)          | 加 0.1µF 滤波电容到 GND |
| **GPIO6**     | TWAI_TX         | CAN收发器 SN65HVD230 TXD    | CAN 发送 |
| **GPIO7**     | TWAI_RX         | CAN收发器 SN65HVD230 RXD    | CAN 接收 |
| **GPIO10**    | GPIO 输出       | SN65HVD230 STBY             | 拉低使能 (固件已处理) |
| GPIO20/21    | UART0           | 板载 USB 转串口             | 调试日志，勿占用 |
| 3V3 / GND    | 电源             | 踏板 VCC / 收发器 VCC        | 踏板 3.3V 供电 |

> **注意 GPIO2/GPIO8/GPIO9 是启动 (strapping) 引脚，切勿接踏板信号。**

### 1.2 接线示意

```
霍尔油门踏板 ─┬─ GPIO0 (ADC1_CH0)
             └─ 0.1µF ─ GND

霍尔刹车踏板 ─┬─ GPIO1 (ADC1_CH1)
             └─ 0.1µF ─ GND

ESP32-C3  GPIO6 ── TXD  ┐
          GPIO7 ── RXD  │  SN65HVD230 ── CANH/CANL ── 总线(120Ω×2)
          GPIO10── STBY ┘
```

---

## 2. 编译与烧录

```powershell
# 方式一（推荐）：一键编译脚本（首次会自动配置 esp32c3）
cd C:\temp\esp-pedal-ecu
.\build_ecu.ps1

# 方式二：手动（首次配置必须带 -DIDF_TARGET，见"已知问题"）
. C:\temp\idf-env.ps1
cmake -G Ninja -DPYTHON_DEPS_CHECKED=1 -DPYTHON=C:\Espressif\python_env\idf5.3_py3.12_env\Scripts\python.exe -DESP_PLATFORM=1 -DIDF_TARGET=esp32c3 -DCCACHE_ENABLE=0 -S . -B build
ninja -C build

# 之后增量构建/烧录
idf.py -p COMx flash monitor
```

固件产物：`build/pedal_ecu.bin`（约 225KB，app 分区剩余 79%）。

### 已知问题（本机环境）

`idf.py build` 首次配置时**不传 -DIDF_TARGET**，会走 target 猜测路径，在
CMake 3.30 + 含中文的 PATH 下无法定位 RISC-V 工具链
（报 `riscv32-esp-elf-gcc is not a full path`）。解决办法：
首次用 `build_ecu.ps1`（或手动 cmake 带 `-DIDF_TARGET=esp32c3`）生成构建缓存，
之后 `idf.py build` 一切正常。

---

## 3. 周期发送内容 (固件自动完成)

| 帧 | CAN ID | DLC | 周期 | 内容 |
|----|--------|-----|------|------|
| 心跳 | 0x04 | 2 | 500ms | `[状态, 0x00]` |
| 踏板状态 (PDO) | 0x04 | 4 | 20ms (50Hz) | `[油门%, 刹车%, 标志位, CRC8]` |

PDO 标志位 (Byte2)：
- bit0: 刹车开关 (无物理开关，由 刹车开度>5% 推断)
- bit1: 油门有效 (开度>5%)
- bit2: 刹车有效 (开度>5%)

故障行为：ADC 电压超出校准范围 ±200mV 时 (故障码 0x07)：
- 开度强制输出 0（安全侧）
- 心跳 Byte0 切为 `0x03` (STOP)
- 电压恢复正常后自动恢复 `0x01` (OPERATIONAL)

---

## 4. CAN 在线校准 (协议 5.2 节)

指令从 NUC → 网关 (0x05) → 踏板ECU (0x04)，踏板 ECU 响应帧也用 ID 0x04 返回。

### 4.1 校准步骤 (推荐流程)

| 步骤 | 操作 | CAN 指令 (ID=0x05 发往网关) | 说明 |
|------|------|------------------------------|------|
| 1 | 不踩油门 | `[20, 00]` | 记录油门释放电压 (0%) |
| 2 | 油门踩到底 | `[20, 01]` | 记录油门踩到底电压 (100%) |
| 3 | 不踩刹车 | `[20, 02]` | 记录刹车释放电压 (0%) |
| 4 | 刹车踩到底 | `[20, 03]` | 记录刹车踩到底电压 (100%) |
| 5 | 保存到 Flash | `[21, 00]` | 写入 NVS 永久保存 |

响应状态：`[0x20, 0x00]=成功, 0x01=电压超范围, 0x02=min≥max`。

### 4.2 其他指令

| 指令 | 功能 | 响应 |
|------|------|------|
| `[22, 00]` 查询油门校准 | 返回 `[22, 00, min_L, min_H, max_L, max_H]` (uint16 mV 小端) |
| `[22, 01]` 查询刹车校准 | 同上 |
| `[23, 00]` 恢复出厂 | 返回 `[23, 状态]` (0x00 成功) |

出厂默认：油门/刹车均 **800mV ~ 2800mV** (实测最高约 2.8V；最低未测，按协议典型值 0.8V 预定义，校准后覆盖)。

---

## 5. CRC8 说明 ⚠️

- 实现参数：**poly 0x2F, init 0xFF, MSB-first, xorout 0x00**，覆盖 PDO Byte0~2。
- 协议文档示例 `(50,30,0x03) -> 0x7A` 标注"(示例)"，为占位值；按上述参数实际计算为 **0x83**。
- 只要接收端 (网关/NUC) 用同一实现即可互通。网关侧 Python 参考：

```python
def crc8(data):
    crc = 0xFF
    for b in data:
        crc ^= b
        for _ in range(8):
            crc = ((crc << 1) ^ 0x2F) & 0xFF if crc & 0x80 else (crc << 1) & 0xFF
    return crc
```

---

## 6. 代码结构

```
main/
├── main.c          # 任务调度: 50Hz PDO / 2Hz 心跳 / CAN 接收 / bus-off 恢复
├── adc_reader.c/h  # ADC1 双通道 (GPIO0/1), 11dB 衰减, 16次采样平均, eFuse 校准
├── calibration.c/h # 校准参数管理 (内存 + NVS 持久化), 出厂默认 800~2800mV
├── protocol.c/h    # 协议打包/解析: PDO, 心跳, 校准指令 0x20~0x23
└── crc8.c/h        # CRC8 (poly 0x2F, init 0xFF)
```

## 7. 已知约定

- 刹车开关 bit0 由开度推断，无物理微动开关；若后续加装开关，接 GPIO4 并改 `pdo_task` 中 flags 逻辑即可。
- 总线波特率 500kbps、标准帧 11-bit ID、小端字节序，与协议 1.1 节一致。
