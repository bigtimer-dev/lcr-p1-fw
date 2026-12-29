# SPDX-License-Identifier: EUPL-1.2
# Flash an LCR-P1 app image from Windows: PowerShell 5.1 (part of Windows 10/11) and the CH340 driver, nothing else.
#
#   flash.bat                         the .bin next to this script, port found by itself
#   flash.bat -File x.bin -Port COM10
#   flash.bat -Check                  only check the image
#
# Protocol of FNIRSI's bootloader, as documented in lcr-p1-linux docs/NOTES.md: 115200 8N1, AC 55 02 03, reopen, the
# image in 512-byte blocks (last one padded with FF and ended by 78 56 34 12), reply AC 55 03 04.
param([string]$File, [string]$Port, [switch]$Check, [switch]$Yes)
$ErrorActionPreference = 'Stop'
$Block = 512

function Fail($text) { Write-Host ''; Write-Host $text -ForegroundColor Red; exit 1 }

function Open-Port($name) {
    $s = New-Object System.IO.Ports.SerialPort $name, 115200, 'None', 8, 'One'
    $s.DtrEnable = $false
    $s.RtsEnable = $false
    $s.WriteTimeout = 5000
    $s.Open()
    return $s
}

# --- image
if (-not $File) {
    $found = @(Get-ChildItem -Path $PSScriptRoot -Filter *.bin)
    if ($found.Count -ne 1) { Fail "Put exactly one .bin next to flash.bat (found $($found.Count)), or use -File." }
    $File = $found[0].FullName
}
if (-not (Test-Path -LiteralPath $File)) { Fail "File not found: $File" }
$img = [System.IO.File]::ReadAllBytes((Resolve-Path -LiteralPath $File).ProviderPath)
$n = $img.Length
if ($n -lt 512 -or $n -gt 59276) { Fail "Not an LCR-P1 app image: $n bytes (stock has 59276)." }
$sp = [BitConverter]::ToUInt32($img, 0)
$rst = [BitConverter]::ToUInt32($img, 4)
# 0x20000000 < SP < 0x20002000, reset vector (thumb) inside the image at 0x08001800
if ($sp -le 536870912 -or $sp -ge 536879104 -or ($rst % 2) -ne 1 -or $rst -lt 134223872 -or $rst -ge 134223872 + $n) {
    Fail 'Not an LCR-P1 app image (stack pointer or reset vector). Nothing was sent.'
}
$blocks = New-Object System.Collections.ArrayList
function Add-Block($off, $len) {
    $b = New-Object byte[] $Block
    for ($i = 0; $i -lt $Block; $i++) { $b[$i] = 0xFF }
    $b[508] = 0x78; $b[509] = 0x56; $b[510] = 0x34; $b[511] = 0x12
    if ($len -gt 0) { [Array]::Copy($img, $off, $b, 0, $len) }
    [void]$blocks.Add($b)
}
for ($off = 0; $off -lt $n; $off += $Block) { Add-Block $off ([Math]::Min($Block, $n - $off)) }
if ($n % $Block -eq 0 -or $n % $Block -ge 509) { Add-Block 0 0 }
for ($i = 0; $i -lt $blocks.Count - 1; $i++) {
    if ([BitConverter]::ToUInt32($blocks[$i], 508) -eq 305419896) { Fail "Block $i contains the end marker: the bootloader would stop early." }
}
Write-Host "Image: $(Split-Path -Leaf $File), $n bytes, $($blocks.Count) blocks, OK"
if ($Check) { exit 0 }

# --- port
if (-not $Port) {
    $dev = @(Get-CimInstance Win32_PnPEntity | Where-Object { $_.PNPDeviceID -like 'USB\VID_1A86&PID_7523*' -and $_.Name -match '\((COM\d+)\)' })
    if ($dev.Count -eq 0) {
        Fail ("No CH340 serial port found. The meter must be on (it powers the chip): hold ZENER, press TEST.`n" +
              'Also check: USB cable with data lines, CH340 driver, port not attached to WSL (usbipd detach).')
    }
    if ($dev.Count -gt 1) { Fail "Several CH340 ports: $(($dev | ForEach-Object Name) -join ', '). Unplug the others or use -Port COMx." }
    $Port = [regex]::Match($dev[0].Name, 'COM\d+').Value
}
Write-Host "Port:  $Port"
if (-not $Yes) {
    Write-Host ''
    Write-Host 'The meter must be in update mode: switch it off, hold ZENER, then press TEST.'
    if ((Read-Host 'Flash now? (y/n)') -ne 'y') { Write-Host 'Nothing was sent.'; exit 0 }
}

$s = $null
$sent = $false
try {
    # the bootloader is silent; a running lcrp1-fw prints a line every second. Never send an image into that
    $s = Open-Port $Port
    Start-Sleep -Milliseconds 1300
    if ($s.BytesToRead -gt 0) { Fail 'The meter runs its firmware, it is not in update mode. Nothing was sent.' }
    $s.Write([byte[]](0xAC, 0x55, 0x02, 0x03), 0, 4)
    while ($s.BytesToWrite -gt 0) { Start-Sleep -Milliseconds 1 }
    Start-Sleep -Milliseconds 5
    $s.Close()
    Start-Sleep -Milliseconds 10
    $s = Open-Port $Port
    $sent = $true
    for ($i = 0; $i -lt $blocks.Count; $i++) {
        $s.Write([byte[]]$blocks[$i], 0, $Block)
        Write-Progress -Activity 'Writing (do not switch off)' -PercentComplete (100 * ($i + 1) / $blocks.Count)
    }
    $reply = New-Object System.Collections.ArrayList
    $end = [DateTime]::Now.AddSeconds(20)
    while ([DateTime]::Now -lt $end -and $reply.Count -lt 3) {
        while ($s.BytesToRead -gt 0) { [void]$reply.Add($s.ReadByte()) }
        Start-Sleep -Milliseconds 20
    }
    $hex = ($reply | ForEach-Object { '{0:x2}' -f $_ }) -join ' '
    if ($reply.Count -ge 3 -and $reply[1] -eq 0x55 -and $reply[2] -eq 0x03) {
        Write-Host ''
        Write-Host "Update successful (reply $hex)" -ForegroundColor Green
        exit 0
    }
    if ($reply.Count) { Fail "Update failed (reply $hex). Enter update mode again and repeat." }
    Fail 'No reply. Was the meter in update mode? Hold ZENER, press TEST, and repeat.'
} catch {
    $hint = if ($sent) { 'Enter update mode again (hold ZENER, press TEST) and repeat.' } else { 'Nothing was written. Is another program using the port?' }
    Fail "$($_.Exception.Message) $hint"
} finally {
    if ($s -and $s.IsOpen) { $s.Close() }
}
