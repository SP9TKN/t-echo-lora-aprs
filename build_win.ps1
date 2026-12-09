# Build the T-Echo LoRa-APRS firmware on Windows.
#
# Needs: GCC 9.3.1 for ARM (xPack arm-none-eabi-gcc 9.3.1, the version used by the nRF5 SDK;
# newer GCC versions fail on warnings in the SDK), mingw32-make and Python (from MSYS2).
#
# Output in _build\:
#   t-echo-lora-aprs-<version>.uf2          update (SoftDevice S140 7.2.0 already on the T-Echo)
#   t-echo-lora-aprs-with-sd-<version>.uf2  first installation (includes the SoftDevice)
#
# Usage:  powershell -ExecutionPolicy Bypass -File build_win.ps1 [-Clean] [-GccBin <path>] [-ExtraCFlags <flags>]
#         (or set the environment variable GNU_INSTALL_ROOT to the bin\ folder of the compiler)
#         -ExtraCFlags: more compiler flags for a private build (use it with -Clean, and build
#         with -Clean again afterwards: make does not see changed flags)
param(
	[switch]$Clean,
	[string]$ExtraCFlags = '',
	[string]$GccBin = $(if ($env:GNU_INSTALL_ROOT) { $env:GNU_INSTALL_ROOT } else { "$env:USERPROFILE\xpack-arm-gcc\xpack-arm-none-eabi-gcc-9.3.1\bin\" }),
	[string]$Msys = 'C:\msys64'
)

$repo = $PSScriptRoot
$gcc  = ($GccBin -replace '\\', '/').TrimEnd('/') + '/'
$env:PATH = "$Msys\mingw64\bin;$Msys\usr\bin;C:\Program Files\Git\usr\bin;" + $env:PATH
Set-Location $repo

if (-not (Test-Path ($gcc + 'arm-none-eabi-gcc.exe'))) { Write-Host "arm-none-eabi-gcc not found in $gcc" -ForegroundColor Red; exit 1 }
if ($Clean) { Remove-Item -Recurse -Force _build -ErrorAction SilentlyContinue }

# Version shown on the start screen and in Info: last tag + fork name + build date
$base = (git describe --tags --abbrev=0).Trim() -replace '-sp9tkn.*$', ''   # a fork release tag -> its upstream version
$ver  = "$base-sp9tkn-" + (Get-Date -Format 'yyMMdd-HHmm')
# the version is compiled into these two files only - force their recompilation
Remove-Item -Force _build/nrf52840_xxaa/main.c.o, _build/nrf52840_xxaa/menusystem.c.o -ErrorAction SilentlyContinue

mingw32-make -j16 "GNU_INSTALL_ROOT=$gcc" "VERSION=$ver" "EXTRA_CFLAGS=$ExtraCFlags"
if ($LASTEXITCODE -ne 0) { Write-Host "Build failed" -ForegroundColor Red; exit 1 }
$app = '_build/nrf52840_xxaa.hex'
$sd  = 'nrf5-sdk/components/softdevice/s140/hex/s140_nrf52_7.2.0_softdevice.hex'

# Instead of Nordic's mergehex: SoftDevice without its EOF record + application
# (uf2conv stops at the first EOF record; the areas do not overlap: SD < 0x27000 <= application).
$merged = @(Get-Content $sd | Where-Object { $_ -notmatch '^:00000001FF' }) + @(Get-Content $app)
Set-Content -Encoding ascii '_build/merged.hex' $merged

$uf2     = "_build/t-echo-lora-aprs-$ver.uf2"
$uf2sd   = "_build/t-echo-lora-aprs-with-sd-$ver.uf2"
python -I -W ignore tools/uf2conv.py $app -f 0xADA52840 -c -o $uf2
if ($LASTEXITCODE -ne 0) { Write-Host "uf2conv failed" -ForegroundColor Red; exit 1 }
python -I -W ignore tools/uf2conv.py _build/merged.hex -f 0xADA52840 -c -o $uf2sd
if ($LASTEXITCODE -ne 0) { Write-Host "uf2conv (with SoftDevice) failed" -ForegroundColor Red; exit 1 }

Write-Host ""
Write-Host "Version: $ver" -ForegroundColor Green
Get-ChildItem $uf2, $uf2sd | ForEach-Object { Write-Host ("  {0}  ({1} B)" -f $_.FullName, $_.Length) }
