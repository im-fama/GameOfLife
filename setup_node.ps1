<#
setup_node.ps1 - run ONCE on EVERY laptop, in an ADMIN PowerShell, from the
project folder:   powershell -ExecutionPolicy Bypass -File .\setup_node.ps1

It: installs the MS-MPI runtime if missing, copies the programs to the
same fixed path on every machine (C:\gol\bin), sets the Wi-Fi network to
Private, and opens the firewall for ping + MPI. Undo with -Remove.
#>
param([string]$Dest = 'C:\gol', [switch]$Remove)
$ErrorActionPreference = 'Stop'

$principal = [Security.Principal.WindowsPrincipal][Security.Principal.WindowsIdentity]::GetCurrent()
if (-not $principal.IsInRole([Security.Principal.WindowsBuiltInRole]::Administrator)) {
    throw 'Run this in an Administrator PowerShell (right-click > Run as administrator).'
}

$mpiBin = 'C:\Program Files\Microsoft MPI\Bin'
$rules = @(
    @{ Name = 'GoL ping';    Args = @{ Protocol = 'ICMPv4'; IcmpType = 8 } },
    @{ Name = 'GoL smpd';    Args = @{ Program = "$mpiBin\smpd.exe" } },
    @{ Name = 'GoL mpiexec'; Args = @{ Program = "$mpiBin\mpiexec.exe" } },
    @{ Name = 'GoL life';    Args = @{ Program = "$Dest\bin\life_mpi.exe" } }
)

if ($Remove) {
    foreach ($r in $rules) { Remove-NetFirewallRule -DisplayName $r.Name -ErrorAction SilentlyContinue }
    Write-Host 'Firewall rules removed.'
    return
}

if (-not (Test-Path "$mpiBin\smpd.exe")) {
    Write-Host 'Installing Microsoft MPI runtime...'
    winget install --id Microsoft.msmpi -e --silent --accept-package-agreements --accept-source-agreements
}

New-Item -ItemType Directory -Force "$Dest\bin" | Out-Null
Copy-Item "$PSScriptRoot\bin\*.exe" "$Dest\bin\" -Force
Write-Host "Programs copied to $Dest\bin"

Get-NetConnectionProfile | Where-Object NetworkCategory -eq 'Public' |
    ForEach-Object { Set-NetConnectionProfile -InterfaceIndex $_.InterfaceIndex -NetworkCategory Private }

foreach ($r in $rules) {
    Remove-NetFirewallRule -DisplayName $r.Name -ErrorAction SilentlyContinue
    $a = $r.Args
    New-NetFirewallRule -DisplayName $r.Name -Direction Inbound -Action Allow -Profile Private @a | Out-Null
}
Write-Host 'Firewall opened for ping and MPI (Private networks only).'

$ip = (Get-NetIPAddress -AddressFamily IPv4 | Where-Object { $_.PrefixOrigin -in 'Dhcp', 'Manual' -and $_.IPAddress -notlike '169.*' } |
       Select-Object -First 1).IPAddress
Write-Host "`nThis laptop: $env:COMPUTERNAME  IP: $ip" -ForegroundColor Green
Write-Host "Next: open a normal terminal and run   & '$mpiBin\smpd.exe' -d   and leave it open."
