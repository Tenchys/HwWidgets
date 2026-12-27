[CmdletBinding()]
param(
    [switch]$Confirmed,
    [switch]$CheckOnly
)

$ErrorActionPreference = 'Stop'

# Pin the official release and verify its published SHA-256 before requesting elevation.
$releaseUrl = 'https://github.com/namazso/PawnIO.Setup/releases/download/2.2.0/PawnIO_setup.exe'
$releaseHash = '1F519A22E47187F70A1379A48CA604981C4FCF694F4E65B734AAA74A9FBA3032'
$uninstallKey = 'SOFTWARE\Microsoft\Windows\CurrentVersion\Uninstall\PawnIO'

$registry = [Microsoft.Win32.RegistryKey]::OpenBaseKey(
    [Microsoft.Win32.RegistryHive]::LocalMachine,
    [Microsoft.Win32.RegistryView]::Registry64)
try {
    $installed = $registry.OpenSubKey($uninstallKey)
    if ($null -ne $installed) {
        $version = $installed.GetValue('DisplayVersion')
        $installed.Dispose()
        Write-Output "PawnIO is already registered ($version)."
        exit 0
    }
} finally {
    $registry.Dispose()
}

if ($CheckOnly) {
    Write-Output 'PawnIO is not registered.'
    exit 2
}

# The application can pass -Confirmed after the user accepts the first-run dialog.
if (-not $Confirmed) {
    $answer = Read-Host 'Download and install the official PawnIO driver? [y/N]'
    if ($answer -ne 'y') {
        exit 1223
    }
}

$temporary = Join-Path ([System.IO.Path]::GetTempPath()) "HwWidgets-PawnIO-$([guid]::NewGuid())"
$installer = Join-Path $temporary 'PawnIO_setup.exe'

try {
    New-Item -ItemType Directory -Path $temporary | Out-Null
    Invoke-WebRequest -Uri $releaseUrl -OutFile $installer -UseBasicParsing

    if ((Get-FileHash -LiteralPath $installer -Algorithm SHA256).Hash -ne $releaseHash) {
        throw 'The PawnIO installer does not match the official release hash.'
    }

    $process = Start-Process -FilePath $installer -ArgumentList '-install', '-silent' `
        -Verb RunAs -WindowStyle Hidden -Wait -PassThru

    switch ($process.ExitCode) {
        0 { Write-Output 'PawnIO installation completed.' }
        3010 { Write-Output 'PawnIO installation completed. A Windows restart is required.' }
        default { Write-Output "PawnIO installer exited with code $($process.ExitCode)." }
    }

    exit $process.ExitCode
} catch {
    $exception = $_.Exception
    while ($null -ne $exception) {
        if ($exception -is [System.ComponentModel.Win32Exception] -and $exception.NativeErrorCode -eq 1223) {
            Write-Output 'PawnIO installation was cancelled.'
            exit 1223
        }
        $exception = $exception.InnerException
    }

    Write-Error -ErrorAction Continue $_
    exit 1
} finally {
    if (Test-Path -LiteralPath $installer) {
        Remove-Item -LiteralPath $installer -Force
    }
    if (Test-Path -LiteralPath $temporary) {
        Remove-Item -LiteralPath $temporary
    }
}
