[CmdletBinding()]
param()

$ErrorActionPreference = 'Stop'

if (-not $env:IDF_PATH) {
    throw 'Open an ESP-IDF 5.5.4 PowerShell or run the SDK export.ps1 first.'
}
$idf = Join-Path $env:IDF_PATH 'tools/idf.py'
if (-not (Test-Path -LiteralPath $idf -PathType Leaf)) {
    throw 'IDF_PATH does not point to an ESP-IDF installation.'
}

$python = (Get-Command python -CommandType Application | Select-Object -First 1).Source
$version = & $python $idf --version
if ($LASTEXITCODE -ne 0 -or ($version -join "`n") -notmatch '(?m)^ESP-IDF v5\.5\.4(?:-dirty)?\s*$') {
    throw "ESP-IDF 5.5.4 is required. Detected: $version"
}

Push-Location -LiteralPath $PSScriptRoot
try {
    $buildArguments = @('-B', 'build', '-D', 'IDF_TARGET=esp32s3')
    if (Test-Path -LiteralPath 'cmake/dependencies.cmake') {
        $buildArguments += @('-D', 'VELXIO_SCALAR=ON')
    }
    & $python $idf @buildArguments build
    if ($LASTEXITCODE -ne 0) { throw 'Firmware build failed.' }

    $image = Join-Path $PSScriptRoot 'build/firmware.bin'
    & $python $idf -B build merge-bin -f raw -o $image
    if ($LASTEXITCODE -ne 0) { throw 'Merged image generation failed.' }
    Write-Output $image
} finally {
    Pop-Location
}
