# Start entrypoint + two storage shards (run from repo root after build).
$ErrorActionPreference = "Stop"
$root = Split-Path -Parent $PSScriptRoot
$bin = Join-Path $root "build\Debug"
if (-not (Test-Path $bin)) { $bin = Join-Path $root "build" }

New-Item -ItemType Directory -Force -Path (Join-Path $root "data\shard0") | Out-Null
New-Item -ItemType Directory -Force -Path (Join-Path $root "data\shard1") | Out-Null
New-Item -ItemType Directory -Force -Path (Join-Path $root "logs") | Out-Null

Start-Process -FilePath (Join-Path $bin "sp_storage_node.exe") -ArgumentList @(
    "--port", "9101", "--id", "storage-0", "--data", "data/shard0", "--log", "logs/storage0.log"
) -WorkingDirectory $root

Start-Process -FilePath (Join-Path $bin "sp_storage_node.exe") -ArgumentList @(
    "--port", "9102", "--id", "storage-1", "--data", "data/shard1", "--log", "logs/storage1.log"
) -WorkingDirectory $root

Start-Sleep -Seconds 1
Start-Process -FilePath (Join-Path $bin "sp_entrypoint.exe") -WorkingDirectory $root
Write-Host "Cluster started. Run: sp_client.exe"
