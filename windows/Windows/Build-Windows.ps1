[CmdletBinding()]
param(
    [string]$JucePath = 'D:\JUCE',
    [string]$BuildDir = 'build-free-1.2.0-native',
    [string]$Generator = 'Visual Studio 18 2026',
    [string]$MakeNsis,
    [string]$Validator,
    [switch]$PluginOnly
)
Set-StrictMode -Version Latest
$ErrorActionPreference = 'Stop'
if ($env:OS -ne 'Windows_NT' -or -not [Environment]::Is64BitProcess) { throw 'Use native x64 Windows PowerShell.' }
$root = Split-Path -Parent $PSScriptRoot
$juceRoot = (Resolve-Path -LiteralPath $JucePath).Path
if (!(Test-Path -LiteralPath (Join-Path $juceRoot 'CMakeLists.txt'))) { throw 'Missing JUCE source tree.' }
if (-not [IO.Path]::IsPathRooted($BuildDir)) { $BuildDir = Join-Path $root $BuildDir }
$name = 'Skeuomorphic Space Panner.vst3'
function Invoke-Checked([string]$File, [string[]]$Arguments) {
    & $File @Arguments
    if ($LASTEXITCODE -ne 0) { throw "$File exited with code $LASTEXITCODE" }
}
$cmake = (Get-Command cmake.exe -CommandType Application).Source
Invoke-Checked $cmake @('-S',$root,'-B',$BuildDir,'-G',$Generator,'-A','x64',"-DGETT1_JUCE_PATH=$juceRoot")
Invoke-Checked $cmake @('--build',$BuildDir,'--config','Release','--parallel','2','--target','GettoneSpacePanner_VST3')
$bundle = Join-Path $BuildDir "GettoneSpacePanner_artefacts\Release\VST3\$name"
# A separate 64-bit process exercises the actual Windows loader before packaging.
$probe = Join-Path $PSScriptRoot 'loader\Test-VST3Loader.ps1'
$pwsh = (Get-Command pwsh.exe -CommandType Application).Source
Invoke-Checked $pwsh @('-NoProfile','-ExecutionPolicy','Bypass','-File',$probe,'-Bundle',$bundle)
if ($Validator) { Invoke-Checked (Resolve-Path -LiteralPath $Validator).Path @($bundle) }
Write-Host "VST3 native loader gate passed: $bundle"
if ($PluginOnly) { return }
if (!$MakeNsis) {
    $cmd = Get-Command makensis.exe -CommandType Application -ErrorAction SilentlyContinue
    if ($cmd) { $MakeNsis = $cmd.Source }
    else { $MakeNsis = "${env:ProgramFiles(x86)}\NSIS\makensis.exe" }
}
$MakeNsis = (Resolve-Path -LiteralPath $MakeNsis).Path
$dist = Join-Path $root 'dist-free-1.2.0-native'
New-Item -ItemType Directory -Force -Path $dist | Out-Null
$out = Join-Path $dist 'Space_Panner_FREE_1.2.0_Windows_x64_Setup.exe'
Push-Location (Join-Path $PSScriptRoot 'NSIS')
try { Invoke-Checked $MakeNsis @('/WX',"/DBUNDLE=$bundle","/DOUTPUT=$out",'Space_Panner_Free.nsi') }
finally { Pop-Location }
if (!(Test-Path -LiteralPath $out -PathType Leaf)) { throw 'Installer missing.' }
Get-FileHash -LiteralPath $out -Algorithm SHA256 | Format-List
Write-Host "Private native installer: $out"
Write-Host 'No publisher actions were performed. Ableton installation/recall validation still required.'
