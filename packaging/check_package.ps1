# Checks a SeleneWatch .zip package; run by CPack after it makes the packages
# (packaging/check_package.cmake), so the command line and Visual Studio get
# the same checks. Works in Windows PowerShell 5.1 and PowerShell 7.
#   - the expected program, Qt, runtime and license files are there, and the
#     Qt modules SeleneWatch does not use are not;
#   - SeleneWatchServer.exe is there, with a notice for every Go module in it.
#     -WithoutServer allows a package without it (built without Go);
#   - every DLL a shipped binary imports is in the package or part of Windows;
#   - the packaged SeleneWatch.exe starts with only its own folder and Windows
#     on the path. Qt's offscreen platform plugin is added to a scratch copy
#     only, so no window opens; the program starts on its synthetic source, so
#     no camera is opened.
param(
    [Parameter(Mandatory)][string]$Zip,
    [Parameter(Mandatory)][string]$Dumpbin,
    [Parameter(Mandatory)][string]$QtPrefix,
    [string]$Go,
    [switch]$WithoutServer
)
$ErrorActionPreference = 'Stop'
$packageDirectory = [System.IO.Path]::GetFullPath((Split-Path $Zip -Parent))
$check = [System.IO.Path]::GetFullPath((Join-Path $packageDirectory 'check'))
if ((Split-Path $check -Parent) -ne $packageDirectory -or (Split-Path $check -Leaf) -ne 'check') {
    throw "The package check directory must be the check subdirectory of $packageDirectory"
}
if (Test-Path -LiteralPath $check) { Remove-Item -LiteralPath $check -Recurse -Force }
# .NET directly: Expand-Archive breaks in Windows PowerShell 5.1 started from
# PowerShell 7, which hands it the newer shell's module path.
Add-Type -AssemblyName System.IO.Compression.FileSystem
[System.IO.Compression.ZipFile]::ExtractToDirectory($Zip, $check)
try {
    $app = (Get-ChildItem $check -Directory | Select-Object -First 1).FullName

    $expected = 'SeleneWatch.exe', 'SeleneWatchCli.exe', 'Qt6Core.dll', 'Qt6Gui.dll', 'Qt6Widgets.dll', 'Qt6Network.dll',
        'platforms\qwindows.dll', 'platforms\qoffscreen.dll', 'tls\qschannelbackend.dll',
        'msvcp140.dll', 'vcruntime140.dll', 'opencv_world4140.dll', 'cfitsio.dll', 'ffmpeg.exe',
        'avcodec-63.dll', 'avdevice-63.dll', 'avfilter-12.dll', 'avformat-63.dll', 'avutil-61.dll',
        'swresample-7.dll', 'swscale-10.dll', 'LICENSE.txt', 'README.md', 'MANUAL.md',
        'FLASH_DETECTION.md', 'CAMERA_SETTINGS_GUIDE.md', 'COLLABORATIVE_WATCHING.md', 'THIRD_PARTY_LICENSES.md',
        'icons\selenewatch-256.png', 'docs\images\readme-main-window.png',
        'docs\images\manual-camera-settings.png', 'docs\images\manual-display-histogram.png',
        'docs\images\manual-measure-area.png',
        'docs\images\manual-test-flash.png', 'docs\images\manual-sky-mask.png',
        'docs\images\manual-clip-overview.png', 'docs\images\manual-guiding.png',
        'docs\images\manual-output-folder.png', 'docs\images\manual-timelapse.png', 'docs\images\manual-resharpen.png',
        'docs\images\manual-site-instrument.png', 'docs\images\manual-darkening-transit.png',
        'docs\images\manual-transit-overview.png', 'docs\images\manual-sky-streak.jpg', 'docs\images\manual-sky-flash.jpg',
        'docs\images\manual-lunar-atlas.png', 'docs\images\manual-batch-scan.png', 'docs\images\manual-batch-detection.png',
        'docs\images\manual-collab-live.png', 'docs\images\manual-collab-server.png',
        'docs\images\manual-collab-client.png', 'docs\images\manual-collab-testlab.png',
        'docs\images\manual-collab-report.png',
        'docs\images\flash-three-checks.png', 'docs\images\flash-standard-check.png',
        'docs\images\flash-faint-check.png', 'docs\images\manual-flash-panel.png',
        'docs\images\manual-flash-report.png', 'docs\images\manual-flash-page-top.png',
        'licenses\Qt-LICENSE.txt', 'licenses\Qt-third-party-notices.txt', 'licenses\QR-Code-generator-LICENSE.txt',
        'licenses\OpenCV-LICENSE.txt', 'licenses\OpenCV-third-party\libtiff-LICENSE.md',
        'licenses\OpenCV-third-party\libjpeg-turbo-LICENSE.md', 'licenses\OpenCV-third-party\libpng-LICENSE',
        'licenses\OpenCV-third-party\ippicv-EULA.rtf', 'licenses\OpenCV-third-party\zlib-LICENSE',
        'licenses\CFITSIO-LICENSE.txt', 'licenses\FFmpeg-LICENSE.txt',
        'data\lunar_atlas\lunar_albedo.jpg', 'data\lunar_atlas\lunar_dem.png', 'data\lunar_atlas\ATTRIBUTION.txt'
    foreach ($file in $expected) {
        if (-not (Test-Path (Join-Path $app $file))) { throw "The package lacks $file" }
    }
    foreach ($file in 'Qt6Svg.dll', 'tls\qopensslbackend.dll', 'tls\qcertonlybackend.dll') {
        if (Test-Path (Join-Path $app $file)) { throw "The package holds $file, which SeleneWatch does not use" }
    }
    if ((Test-Path (Join-Path $app 'ASICamera2.dll')) -ne (Test-Path (Join-Path $app 'licenses\ZWO-ASI-SDK.txt'))) {
        throw "ASICamera2.dll and its notice must ship together"
    }
    if ((Test-Path (Join-Path $app 'SeleneWatchServer.exe')) -ne (Test-Path (Join-Path $app 'licenses\Go-and-sqlite-LICENSE.txt'))) {
        throw "SeleneWatchServer.exe and its Go/SQLite license notice must ship together"
    }
    if (Test-Path (Join-Path $app 'SeleneWatchServer.exe')) {
        & (Join-Path $PSScriptRoot 'check_go_notices.ps1') -Go $Go -Server (Join-Path $app 'SeleneWatchServer.exe') `
            -Notices (Join-Path $app 'licenses\Go-and-sqlite-LICENSE.txt')
    } elseif (-not $WithoutServer) {
        throw "The package lacks SeleneWatchServer.exe, so Watch together cannot host. Set SELENEWATCH_GO_ROOT to a Go toolchain, or SELENEWATCH_PACKAGE_WITHOUT_SERVER to ON to package without it."
    }

    $system = Join-Path $env:SystemRoot 'System32'
    $missing = foreach ($binary in Get-ChildItem $app -Recurse -Include *.exe, *.dll) {
        foreach ($line in (& $Dumpbin /nologo /dependents $binary.FullName)) {
            if ($line -match '^\s+(\S+\.dll)\s*$') {
                $dll = $Matches[1]
                if ($dll -match '^(api|ext)-ms-') { continue }
                if (-not (Test-Path (Join-Path $app $dll)) -and -not (Test-Path (Join-Path $system $dll))) {
                    "$($binary.Name) needs $dll"
                }
            }
        }
    }
    if ($missing) { throw "Missing DLLs:`n$($missing -join "`n")" }

    if (-not (Test-Path (Join-Path $app 'platforms\qoffscreen.dll'))) {
        Copy-Item (Join-Path $QtPrefix 'plugins\platforms\qoffscreen.dll') (Join-Path $app 'platforms')
    }
    # Settings of its own, so the observer's (a camera to connect at startup,
    # say) do not apply; removed afterwards.
    $settingsName = 'SeleneWatch package check'
    $saved = @{ PATH = $env:PATH; QT_QPA_PLATFORM = $env:QT_QPA_PLATFORM; QT_PLUGIN_PATH = $env:QT_PLUGIN_PATH
        SELENEWATCH_SETTINGS_NAME = $env:SELENEWATCH_SETTINGS_NAME }
    try {
        $env:PATH = "$system;$env:SystemRoot"
        $env:QT_QPA_PLATFORM = 'offscreen'
        $env:QT_PLUGIN_PATH = $null
        $env:SELENEWATCH_SETTINGS_NAME = $settingsName
        $started = Start-Process (Join-Path $app 'SeleneWatch.exe') -PassThru -WorkingDirectory $app -WindowStyle Hidden
        Start-Sleep -Seconds 5
        if ($started.HasExited) { throw "The packaged SeleneWatch.exe exited at start (exit code $($started.ExitCode))" }
        Stop-Process -Id $started.Id
        $started.WaitForExit()
        $lunarCheck = Start-Process (Join-Path $app 'SeleneWatch.exe') -ArgumentList '--check-lunar-maps' -PassThru -Wait -WorkingDirectory $app -WindowStyle Hidden
        if ($lunarCheck.ExitCode -ne 0) { throw "Packaged --check-lunar-maps failed (exit code $($lunarCheck.ExitCode))" }
        $cliVersion = Start-Process (Join-Path $app 'SeleneWatchCli.exe') -ArgumentList '--version' -PassThru -Wait -WorkingDirectory $app -WindowStyle Hidden
        if ($cliVersion.ExitCode -ne 0) { throw "Packaged SeleneWatchCli.exe --version failed (exit code $($cliVersion.ExitCode))" }
        $cliHelp = Start-Process (Join-Path $app 'SeleneWatchCli.exe') -ArgumentList '--help' -PassThru -Wait -WorkingDirectory $app -WindowStyle Hidden
        if ($cliHelp.ExitCode -ne 0) { throw "Packaged SeleneWatchCli.exe --help failed (exit code $($cliHelp.ExitCode))" }
    } finally {
        $env:PATH = $saved.PATH
        $env:QT_QPA_PLATFORM = $saved.QT_QPA_PLATFORM
        $env:QT_PLUGIN_PATH = $saved.QT_PLUGIN_PATH
        $env:SELENEWATCH_SETTINGS_NAME = $saved.SELENEWATCH_SETTINGS_NAME
    }
    Remove-Item "HKCU:\Software\SeleneWatch\$settingsName" -Recurse -ErrorAction SilentlyContinue
    "Package checked: files, DLL dependencies, startup, and offline lunar maps: $(Split-Path $Zip -Leaf)"
} finally {
    Remove-Item -LiteralPath $check -Recurse -Force -ErrorAction SilentlyContinue
}
