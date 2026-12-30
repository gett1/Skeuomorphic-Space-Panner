# Native Windows x64 process only. Does not install or modify system files.
[CmdletBinding()]
param([string]$Bundle = (Join-Path $PSScriptRoot "Skeuomorphic Space Panner.vst3"))
Set-StrictMode -Version Latest
$ErrorActionPreference = 'Stop'
if (-not [Environment]::Is64BitProcess -or $env:OS -ne 'Windows_NT') {
    throw 'Run this test in native 64-bit Windows PowerShell.'
}
$bundlePath = (Resolve-Path -LiteralPath $Bundle).Path
$name = 'Skeuomorphic Space Panner.vst3'
$dll = Join-Path $bundlePath "Contents\x86_64-win\$name"
$moduleInfo = Join-Path $bundlePath 'Contents\Resources\moduleinfo.json'
if (!(Test-Path -LiteralPath $dll -PathType Leaf)) { throw "Missing $dll" }
if (!(Test-Path -LiteralPath $moduleInfo -PathType Leaf)) { throw 'Missing moduleinfo.json' }
$m = Get-Content -LiteralPath $moduleInfo -Encoding UTF8 -Raw | ConvertFrom-Json
$expected = @('ABCDEF019182FAEB4D616E7541716970','ABCDEF011234ABCD4D616E7541716970')
$actual = @($m.Classes | ForEach-Object { $_.CID })
if ($actual.Count -ne 2 -or (Compare-Object $expected $actual)) { throw 'Unexpected VST3 CIDs' }
Add-Type -TypeDefinition @'
using System;
using System.Runtime.InteropServices;
public static class Gett1NativeLoader {
    [DllImport("kernel32.dll", CharSet=CharSet.Unicode, SetLastError=true, ExactSpelling=true)]
    public static extern IntPtr LoadLibraryExW(string path, IntPtr file, uint flags);
    [DllImport("kernel32.dll", CharSet=CharSet.Unicode, SetLastError=true, ExactSpelling=true)]
    public static extern IntPtr LoadLibraryW(string path);
    [DllImport("kernel32.dll", SetLastError=true, ExactSpelling=true)]
    public static extern bool FreeLibrary(IntPtr module);
    [DllImport("kernel32.dll", CharSet=CharSet.Ansi, SetLastError=true, ExactSpelling=true)]
    public static extern IntPtr GetProcAddress(IntPtr module, string symbol);
    [DllImport("kernel32.dll", CharSet=CharSet.Unicode, SetLastError=true, ExactSpelling=true)]
    public static extern IntPtr FindResourceW(IntPtr module, IntPtr name, IntPtr type);
    [DllImport("kernel32.dll", SetLastError=true, ExactSpelling=true)]
    public static extern IntPtr LoadResource(IntPtr module, IntPtr resource);
    [DllImport("kernel32.dll", SetLastError=true, ExactSpelling=true)]
    public static extern IntPtr LockResource(IntPtr resource);
    [DllImport("kernel32.dll", SetLastError=true, ExactSpelling=true)]
    public static extern uint SizeofResource(IntPtr module, IntPtr resource);
}
'@
function Fail-Win32([string]$Operation,[int]$Code) {
    throw "$Operation failed: Win32 $Code ($([ComponentModel.Win32Exception]::new($Code).Message))"
}
Write-Host "SHA256: $((Get-FileHash -LiteralPath $dll -Algorithm SHA256).Hash)"
# Read the manifest without running code, using datafile and image resource flags.
$data = [Gett1NativeLoader]::LoadLibraryExW($dll,[IntPtr]::Zero,0x22)
$err = [Runtime.InteropServices.Marshal]::GetLastWin32Error()
if ($data -eq [IntPtr]::Zero) { Fail-Win32 'Map PE resources' $err }
try {
    $resource = [Gett1NativeLoader]::FindResourceW($data,[IntPtr]2,[IntPtr]24)
    $err = [Runtime.InteropServices.Marshal]::GetLastWin32Error()
    if ($resource -eq [IntPtr]::Zero) { Fail-Win32 'Find RT_MANIFEST ID 2' $err }
    $size = [Gett1NativeLoader]::SizeofResource($data,$resource)
    $loaded = [Gett1NativeLoader]::LoadResource($data,$resource)
    if ($loaded -eq [IntPtr]::Zero -or $size -eq 0 -or $size -gt 65536) { throw 'Invalid manifest resource' }
    $ptr = [Gett1NativeLoader]::LockResource($loaded)
    if ($ptr -eq [IntPtr]::Zero) { throw 'Cannot lock manifest' }
    $bytes = New-Object byte[] ([int]$size)
    [Runtime.InteropServices.Marshal]::Copy($ptr,$bytes,0,[int]$size)
    [xml]$xml = [Text.Encoding]::UTF8.GetString($bytes).Trim([char]0).TrimStart([char]0xfeff)
    $node = $xml.SelectSingleNode("//*[local-name()='assemblyIdentity' and @name='Microsoft.Windows.Common-Controls' and @version='6.0.0.0' and @publicKeyToken='6595b64144ccf1df']")
    if ($null -eq $node) { throw 'Missing Common Controls v6 dependency' }
    Write-Host 'PASS: embedded DLL manifest ID 2, Common Controls v6'
} finally { [void][Gett1NativeLoader]::FreeLibrary($data) }
$handle = [Gett1NativeLoader]::LoadLibraryW($dll)
$err = [Runtime.InteropServices.Marshal]::GetLastWin32Error()
if ($handle -eq [IntPtr]::Zero) { Fail-Win32 'LoadLibraryW' $err }
try {
    foreach ($symbol in @('GetPluginFactory','InitDll','ExitDll')) {
        $p = [Gett1NativeLoader]::GetProcAddress($handle,$symbol)
        $err = [Runtime.InteropServices.Marshal]::GetLastWin32Error()
        if ($p -eq [IntPtr]::Zero) { Fail-Win32 "GetProcAddress $symbol" $err }
    }
    Write-Host 'PASS: LoadLibraryW + GetPluginFactory / InitDll / ExitDll exports.'
    Write-Host 'NOTE: no factory or DSP instantiated; Ableton and validator tests still required.'
} finally { [void][Gett1NativeLoader]::FreeLibrary($handle) }
