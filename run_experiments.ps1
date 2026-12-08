<#
run_experiments.ps1 - run the scaling experiments and append to a CSV.

Single laptop:
    .\run_experiments.ps1
Several laptops (run on ONE of them; smpd -d must be running on all, and
life_mpi.exe must exist at the SAME path on every machine, e.g. C:\gol\bin):
    .\run_experiments.ps1 -Hosts 192.168.1.10,192.168.1.11 -Procs 1,2,4,8,16 -Exe C:\gol\bin\life_mpi.exe

Experiments (label column in the CSV):
  strong  fixed board N x N, P varies              -> speedup, efficiency
  weak    board grows so cells per process is fixed -> weak efficiency
Every MPI configuration is run in both blocking and non-blocking mode,
-Repeats times each (the plot script takes the median).
#>
param(
    [string[]]$Hosts = @(),                 # empty = this machine only
    [int[]]$Procs = @(1, 2, 4, 8),          # process counts to try
    [int[]]$StrongSizes = @(1024, 4096),    # N for strong scaling
    [int]$WeakBase = 1024,                  # N at P=1 for weak scaling
    [int]$Steps = 200,
    [int]$Repeats = 3,
    [string]$Exe = "$PSScriptRoot\bin\life_mpi.exe",
    [string]$Out = "$PSScriptRoot\results\results.csv",
    [switch]$SkipWeak,
    [string]$NetMask = ''                   # e.g. 192.168.18.0/255.255.255.0
)
$ErrorActionPreference = 'Stop'
$msmpiBin = [Environment]::GetEnvironmentVariable('MSMPI_BIN', 'Machine')
if (-not $msmpiBin) { $msmpiBin = 'C:\Program Files\Microsoft MPI\Bin\' }
$mpiexec = Join-Path $msmpiBin 'mpiexec.exe'
$serial = "$PSScriptRoot\bin\life_serial.exe"

New-Item -ItemType Directory -Force (Split-Path $Out) | Out-Null
if (-not (Test-Path $Out)) {
    'version,label,N,steps,procs,hosts,total_s,compute_s,comm_s,comm_avg_s,alive,checksum' | Set-Content $Out
}

# Spread P processes over the hosts as evenly as possible, in order, so
# consecutive ranks (= neighbouring strips) sit on the same machine and only
# one strip border per machine boundary crosses the network.
function Get-MpiArgs([int]$P) {
    if ($Hosts.Count -eq 0) { return @('-n', $P) }
    $use = [Math]::Min($P, $Hosts.Count)
    # Remote machines don't have this project folder; start in the exe's folder,
    # which exists at the same path on every machine.
    $a = @('-wdir', (Split-Path $Exe))
    # Machines with extra adapters (VirtualBox, WSL) can advertise an address the
    # others can't reach, and the job hangs. -NetMask pins MPI to the shared LAN.
    if ($NetMask) { $a += @('-env', 'MPICH_NETMASK', $NetMask) }
    $a += @('-hosts', $use)
    for ($i = 0; $i -lt $use; $i++) {
        $a += $Hosts[$i]
        $a += [Math]::Floor($P / $use) + [int]($i -lt ($P % $use))
    }
    return $a
}

function Invoke-Run([string[]]$cmd) {
    $line = & $cmd[0] @($cmd[1..($cmd.Count - 1)]) | Select-Object -Last 1
    if ($LASTEXITCODE -or -not $line) { Write-Warning "failed: $($cmd -join ' ')"; return }
    Add-Content $Out $line
    Write-Host $line
}

$runs = @()
foreach ($N in $StrongSizes) {
    $runs += , @('strong', $N, 0)                       # 0 = serial baseline
    foreach ($P in $Procs) { $runs += , @('strong', $N, $P) }
}
if (-not $SkipWeak) {
    foreach ($P in $Procs) {
        # N^2 / P constant  ->  N = base * sqrt(P), rounded to a multiple of 8
        $N = [int]([Math]::Round($WeakBase * [Math]::Sqrt($P) / 8) * 8)
        if ($P -eq 1) { $runs += , @('weak', $N, 0) }
        $runs += , @('weak', $N, $P)
    }
}

$total = $runs.Count; $k = 0
foreach ($r in $runs) {
    $label, $N, $P = $r; $k++
    Write-Host "[$k/$total] $label N=$N P=$(if ($P) { $P } else { 'serial' })" -ForegroundColor Cyan
    for ($rep = 0; $rep -lt $Repeats; $rep++) {
        if ($P -eq 0) {
            Invoke-Run @($serial, $N, $Steps, '--label', $label)
        } else {
            $m = Get-MpiArgs $P
            Invoke-Run (@($mpiexec) + $m + @($Exe, $N, $Steps, '--label', $label))
            Invoke-Run (@($mpiexec) + $m + @($Exe, $N, $Steps, '--label', $label, '--nonblocking'))
        }
    }
}
Write-Host "Done. Results in $Out  ->  python plot.py $Out" -ForegroundColor Green
