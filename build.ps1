# build.ps1 - compile life_serial.exe and life_mpi.exe into .\bin
# Needs: gcc/clang (MinGW) on PATH, and the Microsoft MPI SDK installed.
# No -march=native on purpose: the same .exe must run on every laptop.
$ErrorActionPreference = 'Stop'
Set-Location $PSScriptRoot

function Get-MachineEnv($name) {
    $v = [Environment]::GetEnvironmentVariable($name, 'Process')
    if (-not $v) { $v = [Environment]::GetEnvironmentVariable($name, 'Machine') }
    return $v
}

$inc = Get-MachineEnv 'MSMPI_INC'
$lib = Get-MachineEnv 'MSMPI_LIB64'
if (-not $inc) { $inc = 'C:\Program Files (x86)\Microsoft SDKs\MPI\Include\' }
if (-not $lib) { $lib = 'C:\Program Files (x86)\Microsoft SDKs\MPI\Lib\x64\' }
# Trailing '\' would escape the closing quote when passed to gcc (PowerShell 5.1).
$inc = $inc.TrimEnd('\')
$lib = $lib.TrimEnd('\')
if (-not (Test-Path (Join-Path $inc 'mpi.h'))) {
    throw "mpi.h not found in '$inc'. Install the MS-MPI SDK: winget install Microsoft.msmpisdk"
}

New-Item -ItemType Directory -Force bin | Out-Null
$flags = @('-O3', '-std=c11', '-Wall', '-Wextra')

gcc @flags src/life_serial.c -o bin/life_serial.exe
if ($LASTEXITCODE) { throw 'serial build failed' }

$msmpiLib = Join-Path $lib 'msmpi.lib'
gcc @flags "-I$inc" src/life_mpi.c $msmpiLib -o bin/life_mpi.exe
if ($LASTEXITCODE) { throw 'MPI build failed' }

Write-Host 'Built bin\life_serial.exe and bin\life_mpi.exe'
