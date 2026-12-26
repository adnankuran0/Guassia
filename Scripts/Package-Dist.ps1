param(
    [string]$Version = "1.0.0",
    [string]$Configuration = "Dist"
)

$ErrorActionPreference = "Stop"
$RepoRoot = Split-Path -Parent $PSScriptRoot
Push-Location $RepoRoot

try {
    $vswhere = "${env:ProgramFiles(x86)}\Microsoft Visual Studio\Installer\vswhere.exe"
    $msbuild = & $vswhere -latest -requires Microsoft.Component.MSBuild -find "MSBuild\**\Bin\MSBuild.exe" | Select-Object -First 1
    if (-not $msbuild) {
        throw "MSBuild.exe not found. Please install Visual Studio 2022 with C++ workload."
    }

    Write-Host "==> Generating VS2022 project files..." -ForegroundColor Cyan
    & "$RepoRoot\Vendor\Binaries\Premake\Windows\premake5.exe" --file=Build.lua vs2022
    if ($LASTEXITCODE -ne 0) { throw "Premake failed." }

    Write-Host "==> Building $Configuration|x64..." -ForegroundColor Cyan
    & $msbuild "$RepoRoot\Gaussia.sln" "/p:Configuration=$Configuration" "/p:Platform=x64" /m /v:minimal
    if ($LASTEXITCODE -ne 0) { throw "MSBuild failed." }

    $binDir = Join-Path $RepoRoot "Binaries\windows-x86_64\$Configuration\Gaussia"
    $exePath = Join-Path $binDir "Gaussia.exe"
    $shadersDir = Join-Path $binDir "Shaders"
    if (-not (Test-Path $exePath)) { throw "Gaussia.exe not found at $exePath" }

    $pkgName = "Gaussia-v$Version-win64"
    $distRoot = Join-Path $RepoRoot "Dist"
    $stageDir = Join-Path $distRoot $pkgName
    $zipPath = Join-Path $distRoot "$pkgName.zip"

    if (Test-Path $stageDir) { Remove-Item -Recurse -Force $stageDir }
    if (Test-Path $zipPath) { Remove-Item -Force $zipPath }

    New-Item -ItemType Directory -Force -Path (Join-Path $stageDir "Shaders") | Out-Null
    Copy-Item $exePath $stageDir -Force
    Copy-Item (Join-Path $shadersDir "*.spv") (Join-Path $stageDir "Shaders") -Force

    Write-Host "==> Creating portable archive $zipPath..." -ForegroundColor Cyan
    Compress-Archive -Path "$stageDir\*" -DestinationPath $zipPath -CompressionLevel Optimal -Force

    $zipSizeMB = [Math]::Round((Get-Item $zipPath).Length / 1MB, 2)
    Write-Host "==> Done! Packaged $pkgName ($zipSizeMB MB)" -ForegroundColor Green
    Write-Host "    Folder: $stageDir"
    Write-Host "    Zip:    $zipPath"
}
finally {
    Pop-Location
}
