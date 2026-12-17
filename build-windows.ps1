$ErrorActionPreference = 'Stop'
Set-Location $PSScriptRoot
if (-not (Get-Command geode -ErrorAction SilentlyContinue)) { throw 'Install the Geode CLI first: https://github.com/geode-sdk/cli/releases' }
if (-not $env:GEODE_SDK) { throw 'Install the Geode SDK first and reopen PowerShell so GEODE_SDK is available.' }
Write-Host 'Ensure your installed SDK is v5.11.2 (not Geode 6).'
geode build
if ($LASTEXITCODE -ne 0) { throw 'Build failed. Copy the first compiler error for troubleshooting.' }
Get-ChildItem -Recurse -Filter '*.geode' | Select-Object FullName
