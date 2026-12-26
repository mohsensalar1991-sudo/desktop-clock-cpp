param(
    [Parameter(Mandatory = $true)]
    [string]$Executable,
    [string]$Version = "1.0.0",
    [string]$OutputDirectory = "release"
)

# Builds the release zip (portable EXE, README, Persian user guide and release
# notes). It does not create a GitHub release or a tag; those stay with CI.

$ErrorActionPreference = "Stop"

$exePath = (Resolve-Path -LiteralPath $Executable).Path
$packageName = "DesktopClockNative-$Version-windows-x64"
$packageDirectory = Join-Path $OutputDirectory $packageName
$zipPath = Join-Path $OutputDirectory "$packageName.zip"

if (Test-Path -LiteralPath $packageDirectory) {
    Remove-Item -LiteralPath $packageDirectory -Recurse -Force
}
if (Test-Path -LiteralPath $zipPath) {
    Remove-Item -LiteralPath $zipPath -Force
}
New-Item -ItemType Directory -Force -Path $packageDirectory | Out-Null

Copy-Item -LiteralPath $exePath -Destination (Join-Path $packageDirectory "DesktopClockNative.exe")
$documents = @(
    @{ source = "README.md"; target = "README.md" },
    @{ source = "docs/User-Guide-FA.md"; target = "User-Guide-FA.md" },
    @{ source = "docs/RELEASE_NOTES_1.0.0.md"; target = "RELEASE_NOTES.md" }
)
foreach ($document in $documents) {
    if (-not (Test-Path -LiteralPath $document.source)) {
        throw "Missing release document: $($document.source)"
    }
    Copy-Item -LiteralPath $document.source -Destination (Join-Path $packageDirectory $document.target)
}

Compress-Archive -Path (Join-Path $packageDirectory "*") -DestinationPath $zipPath -CompressionLevel Optimal
$zipItem = Get-Item -LiteralPath $zipPath
Write-Host ("RELEASE_PACKAGE={0} bytes={1}" -f $zipItem.FullName, $zipItem.Length)
