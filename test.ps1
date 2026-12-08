# test.ps1 - check that the MPI version gives exactly the same board as the
# serial version, for many process counts, odd sizes, and both MPI modes.
# Compares population + checksum, and for one case the full PBM images.
param([int]$MaxProcs = 8)
$ErrorActionPreference = 'Stop'
Set-Location $PSScriptRoot

$msmpiBin = [Environment]::GetEnvironmentVariable('MSMPI_BIN', 'Machine')
if (-not $msmpiBin) { $msmpiBin = 'C:\Program Files\Microsoft MPI\Bin\' }
$mpiexec = Join-Path $msmpiBin 'mpiexec.exe'
$fail = 0

function Get-Result($line) { $f = $line.Split(','); return "$($f[10]),$($f[11])" }  # alive,checksum

$cases = @(
    @{ N = 64;  Steps = 100; Extra = @('--pattern', 'gliders') },
    @{ N = 101; Steps = 77;  Extra = @('--seed', '7') },
    @{ N = 256; Steps = 200; Extra = @('--density', '0.5') },
    @{ N = 513; Steps = 50;  Extra = @() }
)
foreach ($c in $cases) {
    $ref = Get-Result (& .\bin\life_serial.exe $c.N $c.Steps @($c.Extra))
    foreach ($p in 1..$MaxProcs) {
        foreach ($mode in @(@(), @('--nonblocking'))) {
            $got = Get-Result (& $mpiexec -n $p .\bin\life_mpi.exe $c.N $c.Steps @($c.Extra) @mode)
            $name = "N=$($c.N) steps=$($c.Steps) p=$p $(if ($mode) { 'nonblocking' } else { 'blocking' })"
            if ($got -eq $ref) { Write-Host "PASS  $name" }
            else { Write-Host "FAIL  $name  (serial $ref, mpi $got)" -ForegroundColor Red; $fail++ }
        }
    }
}

# Full image comparison for one case
New-Item -ItemType Directory -Force results | Out-Null
& .\bin\life_serial.exe 200 150 --pbm results\test_serial.pbm | Out-Null
& $mpiexec -n 3 .\bin\life_mpi.exe 200 150 --nonblocking --pbm results\test_mpi.pbm | Out-Null
if ((Get-FileHash results\test_serial.pbm).Hash -eq (Get-FileHash results\test_mpi.pbm).Hash) {
    Write-Host 'PASS  full board image identical (N=200, p=3)'
} else { Write-Host 'FAIL  board images differ' -ForegroundColor Red; $fail++ }
Remove-Item results\test_serial.pbm, results\test_mpi.pbm

if ($fail) { Write-Host "$fail test(s) FAILED" -ForegroundColor Red; exit 1 }
Write-Host 'All tests passed.' -ForegroundColor Green
