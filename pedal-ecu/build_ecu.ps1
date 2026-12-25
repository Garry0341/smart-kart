# Build helper for esp-pedal-ecu (ESP32-C3, CAN ID 0x04)
# Usage:
#   PowerShell:  .\build_ecu.ps1
#   or:          powershell -ExecutionPolicy Bypass -File build_ecu.ps1
#
# Note: First-time configure MUST pass -DIDF_TARGET=esp32c3 explicitly,
# because idf.py's target-guess path fails to locate the RISC-V toolchain
# on this machine (CMake 3.30 + CJK PATH). Once the build cache exists,
# plain "idf.py build" works fine.

$ErrorActionPreference = 'Stop'
$ProjectDir = $PSScriptRoot

# Load ESP-IDF environment (sets PATH, IDF_PATH, IDF_TOOLS_PATH)
. C:\temp\idf-env.ps1

Set-Location $ProjectDir

# First-time configure
if (-not (Test-Path "$ProjectDir\build\CMakeCache.txt")) {
    Write-Host 'First-time configure for esp32c3 ...' -ForegroundColor Cyan
    cmake -G Ninja -DPYTHON_DEPS_CHECKED=1 "-DPYTHON=C:\Espressif\python_env\idf5.3_py3.12_env\Scripts\python.exe" -DESP_PLATFORM=1 -DIDF_TARGET=esp32c3 -DCCACHE_ENABLE=0 -S $ProjectDir -B "$ProjectDir\build"
    if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
}

Write-Host 'Building ...' -ForegroundColor Cyan
ninja -C "$ProjectDir\build"
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }

Write-Host "Done. Firmware: $ProjectDir\build\pedal_ecu.bin" -ForegroundColor Green
