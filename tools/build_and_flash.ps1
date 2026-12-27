param(
    [string]$Port = "COM4",
    [switch]$BuildOnly
)

$ErrorActionPreference = "Stop"
$MakeDir = "C:\ST\STM32CubeIDE_1.13.1\STM32CubeIDE\plugins\com.st.stm32cube.ide.mcu.externaltools.make.win32_2.1.0.202305091550\tools\bin"
$FwDir   = "d:\stm32\sensor_monitor\firmware"
$BinPath = "$FwDir\build\sensor_monitor.bin"

Write-Host "=== [1/2] Building STM32F103ZET6 Firmware ===" -ForegroundColor Cyan
Push-Location $FwDir
try {
    & "$MakeDir\make.exe" all
    if ($LASTEXITCODE -ne 0) { throw "Make failed with exit code $LASTEXITCODE" }
} finally {
    Pop-Location
}

if (-not $BuildOnly) {
    Write-Host "=== [2/2] Flashing to $Port via CLI ===" -ForegroundColor Cyan
    python "d:\stm32\sensor_monitor\tools\stm32_flasher.py" --port $Port --bin $BinPath
    if ($LASTEXITCODE -ne 0) { throw "Flashing failed with exit code $LASTEXITCODE" }
}
