$ErrorActionPreference = "Stop"
Start-Process -FilePath "python" -ArgumentList "d:\stm32\sensor_monitor\gui\sensor_gui.py"
Write-Host "GUI launched!" -ForegroundColor Green
