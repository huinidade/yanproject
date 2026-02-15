# Copilot Instructions for i.MX6ULL Motor Control Application

## 🏗️ Project Architecture
- **Real-Time Context**: This application runs on **EVL (Xenomai 4)**. It implements a 10kHz control loop for motor command generation.
- **Hardware Access**: High-performance SPI is achieved by directly mapping i.MX6ULL ECSPI3 registers via `/dev/mem`.

## 🛠️ Developer Workflows
- **Compilation**: Run `make` to compile using the Buildroot toolchain.
- **Deployment**: `make install` deploys the binary to the NFS path `/home/alientek/linux/nfs/rootfs/home/`.
- **Driver Management**: Bypassing kernel SPI is required. Command: `echo 2010000.spi > /sys/bus/platform/drivers/spi_imx/unbind`.

## 📎 Coding Patterns
- **EVL Integration**:
  - `evl_attach_self("name")` to enter RT mode.
  - `evl_read_clock` + `evl_sleep_until` for periodic timing.
  - Periodic statistics (Min/Max/Avg jitter) are preferred over per-cycle logging.
- **Register Access**:
  - Always use `volatile` pointers for hardware registers.
  - Use `dmb()` memory barriers to ensure order of operations with the ECSPI controller.
  - Ensure SPI RX FIFO is drained after every transaction to prevent hardware buffer congestion.

## 🔑 Reference Implementation
- `evl_motor_control.c`: Exemplifies the full RT lifecycle: system setup, hardware unbinding, clock initialization, and the 10kHz SPI loop.

## ⚠️ Important Precautions
- **Clock Management**: Ensure the ECSPI clock is forced ON via CCM registers to prevent Bus Errors when the kernel driver is unbound.
- **Endianness**: STM32 communication expects big-endian data; use `__builtin_bswap32()`.
