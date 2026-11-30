param(
    [string]$Image = "$PSScriptRoot\..\build\images\astra-hardware.img",
    [string]$Firmware = $env:OVMF_CODE,
    [string]$Qemu = "qemu-system-x86_64",
    [string]$Memory = $(if ($env:ASTRA_MEMORY) { $env:ASTRA_MEMORY } else { "512M" })
)

$ErrorActionPreference = "Stop"

if (-not (Get-Command $Qemu -ErrorAction SilentlyContinue)) {
    throw "QEMU was not found. Install QEMU and ensure qemu-system-x86_64 is on PATH."
}
if (-not (Test-Path -LiteralPath $Image)) {
    throw "Astra image was not found: $Image"
}
if (-not $Firmware) {
    $candidates = @(
        "$env:ProgramFiles\qemu\share\edk2-x86_64-code.fd",
        "$env:ProgramFiles\qemu\share\edk2\x86_64\OVMF_CODE.fd"
    )
    $Firmware = $candidates | Where-Object { Test-Path -LiteralPath $_ } | Select-Object -First 1
}
if (-not $Firmware -or -not (Test-Path -LiteralPath $Firmware)) {
    throw "UEFI firmware was not found. Pass -Firmware C:\path\to\OVMF_CODE.fd."
}

& $Qemu `
    -machine q35 `
    -cpu max `
    -m $Memory `
    -drive "if=pflash,format=raw,readonly=on,file=$Firmware" `
    -drive "format=raw,file=$Image" `
    -serial stdio
exit $LASTEXITCODE
