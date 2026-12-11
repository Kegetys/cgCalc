# Builds every version and puts the packages in releases\draft (at the repository root):
#   readme.txt                         (code\readme.txt: what it is, installing, features, links)
#   cgCalc-<version>-windows-x64.zip   cgCalc.exe (Release x64) and readme.txt
#   cgcalc_<version>_amd64.deb, cgcalc-<version>-1.x86_64.rpm   (tools/linux/package.sh in WSL + Docker)
#   cgCalc-<version>-android.apk        (Gradle assembleRelease, signed with the debug key)
# The version comes from src\version.h. releases\draft is emptied first; rename it (e.g. to 1.0) when done.
#   powershell -ExecutionPolicy Bypass -File code\tools\build-release.ps1 [-SkipWindows] [-SkipLinux] [-SkipAndroid]
# A running cgCalc from code\bin\Release is closed first (the build can't overwrite it).
param([switch]$SkipWindows, [switch]$SkipLinux, [switch]$SkipAndroid)
$ErrorActionPreference = "Stop"
$code = (Resolve-Path (Join-Path $PSScriptRoot "..")).Path
$root = Split-Path $code
$out = Join-Path $root "releases\draft"
$vh = Get-Content (Join-Path $code "src\version.h") -Raw
$major = [regex]::Match($vh, 'CGCALC_VERSION_MAJOR\s+(\d+)').Groups[1].Value
$minor = [regex]::Match($vh, 'CGCALC_VERSION_MINOR\s+(\d+)').Groups[1].Value
if (-not $major -or -not $minor) { throw "no CGCALC_VERSION_MAJOR / MINOR in src\version.h" }
$ver = "$major.$minor"
Write-Host "cgCalc $ver -> $out"
if (Test-Path $out) { Remove-Item -Recurse -Force $out }
New-Item -ItemType Directory -Force $out | Out-Null
Copy-Item (Join-Path $code "readme.txt") $out
$failed = @()

function Step($name, [scriptblock]$body) {
  Write-Host "== $name"
  # (native tools write progress to stderr: in Windows PowerShell that must not stop the script)
  $ErrorActionPreference = "Continue"
  try { & $body } catch { Write-Host "$name FAILED: $($_.Exception.Message)" -ForegroundColor Red; $script:failed += $name }
}

if (-not $SkipWindows) { Step "Windows" {
  $exe = Join-Path $code "bin\Release\cgCalc.exe"
  Get-Process cgCalc -ErrorAction SilentlyContinue | ? { $_.Path -eq $exe } | % { [void]$_.CloseMainWindow(); if (-not $_.WaitForExit(3000)) { $_.Kill() } }
  $msbuild = "C:\Program Files\Microsoft Visual Studio\2022\Community\MSBuild\Current\Bin\MSBuild.exe"
  if (-not (Test-Path $msbuild)) {
    $vswhere = "${env:ProgramFiles(x86)}\Microsoft Visual Studio\Installer\vswhere.exe"
    $msbuild = & $vswhere -latest -requires Microsoft.Component.MSBuild -find "MSBuild\**\Bin\MSBuild.exe" | Select-Object -First 1
  }
  & $msbuild (Join-Path $code "cgCalc.sln") -p:Configuration=Release -p:Platform=x64 -m -v:minimal -nologo
  if ($LASTEXITCODE -ne 0) { throw "MSBuild failed ($LASTEXITCODE)" }
  $stage = Join-Path $env:TEMP "cgcalc-release-zip"
  if (Test-Path $stage) { Remove-Item -Recurse -Force $stage }
  New-Item -ItemType Directory $stage | Out-Null
  Copy-Item $exe, (Join-Path $code "readme.txt") $stage
  Compress-Archive -Path "$stage\*" -DestinationPath (Join-Path $out "cgCalc-$ver-windows-x64.zip")
  Remove-Item -Recurse -Force $stage
} }

if (-not $SkipLinux) { Step "Linux" {
  $wslCode = (wsl -e wslpath -a ($code -replace '\\', '/')).Trim()
  wsl -e sh -c "cd '$wslCode' && sh tools/linux/package.sh"
  if ($LASTEXITCODE -ne 0) { throw "package.sh failed ($LASTEXITCODE)" }
  $pkgs = Get-ChildItem (Join-Path $code "build\pkg") -File | ? { $_.Extension -in ".deb", ".rpm" }
  if (-not $pkgs) { throw "no .deb / .rpm in build\pkg" }
  $pkgs | Copy-Item -Destination $out
} }

if (-not $SkipAndroid) { Step "Android" {
  if (-not $env:JAVA_HOME) { $env:JAVA_HOME = "C:\Program Files\Android\Android Studio\jbr" }
  Push-Location (Join-Path $code "android")
  try {
    & .\gradlew.bat assembleRelease --console=plain -q
    if ($LASTEXITCODE -ne 0) { throw "Gradle failed ($LASTEXITCODE)" }
  } finally { Pop-Location }
  Copy-Item (Join-Path $code "android\app\build\outputs\apk\release\app-release.apk") (Join-Path $out "cgCalc-$ver-android.apk")
} }

Write-Host "== releases\draft"
Get-ChildItem $out | % { "{0,-40} {1,8:N0} KB" -f $_.Name, ($_.Length / 1KB) }
if ($failed) { Write-Host "failed: $($failed -join ', ')" -ForegroundColor Red; exit 1 }
