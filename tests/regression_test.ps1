<#
.SYNOPSIS
    Every regression test of SeleneWatch with one command and one result (Feature-97).
.DESCRIPTION
    Run it from the developer PowerShell, after significant changes and before a release:

      tests\regression_test.ps1                    everything, about 18 minutes
      tests\regression_test.ps1 -Only seven,wrong  only these parts

    The parts, one after the other:
      build    the Release build
      tests    every ctest suite
      desktop  tests\gui_e2e_test.ps1 on the visible desktop: keep your hands off mouse and keyboard
      three    a short group watch with three stations (SeleneWatchScenario)
      seven    a normal night with seven stations
      wrong    a night on which much goes wrong
      real     two telescopes with recordings of the real Moon, when they are in test_data\group-watch
      python   SeleneWatch and the Python client in one group, when Python 3.10 or newer is installed

    A failed part does not stop the others, except the build. "Not valid" says
    that the PC was too busy for a group watch, and nothing about SeleneWatch.
    The logs are in out\regression\<time>\.

    Exit code: 0 all passed, 1 a part failed, 2 no part failed but one was not valid, 3 not started.
#>
[CmdletBinding()]
param([string[]]$Only = @())

$ErrorActionPreference = 'Stop'
$root = Split-Path $PSScriptRoot -Parent
$allParts = 'build', 'tests', 'desktop', 'three', 'seven', 'wrong', 'real', 'python'
$parts = @($Only | ForEach-Object { $_ -split ',' } | Where-Object { $_ })
if (-not $parts) { $parts = $allParts }
$unknown = @($parts | Where-Object { $allParts -notcontains $_ })
if ($unknown) { Write-Host "Unknown part: $($unknown -join ', '). There are: $($allParts -join ', ')"; exit 3 }

# An observing run needs the whole PC, and the build would replace its program.
$running = @(Get-Process SeleneWatch* -ErrorAction SilentlyContinue)
if ($running) {
    Write-Host "Not started: SeleneWatch is running ($(($running | ForEach-Object { "$($_.ProcessName) $($_.Id)" }) -join ', '))."
    exit 3
}

$release = Join-Path $root 'out\build\release'
$scenario = Join-Path $release 'SeleneWatchScenario.exe'
$nights = Join-Path $root 'out\watch-scenario'
$logs = Join-Path $root ("out\regression\" + (Get-Date -Format 'yyyyMMdd-HHmmss'))
New-Item -ItemType Directory -Force -Path $logs | Out-Null
$jobs = [Math]::Max(1, [int]([Environment]::ProcessorCount / 3))

# Its output goes to a log. Returns the exit code.
function Invoke-Logged([string]$Program, [string[]]$Arguments, [string]$Log) {
    $quoted = $Arguments | ForEach-Object { if ($_ -match '\s') { '"' + $_ + '"' } else { $_ } }
    $process = Start-Process $Program -ArgumentList $quoted -WorkingDirectory $root -NoNewWindow -PassThru `
        -RedirectStandardOutput $Log -RedirectStandardError "$Log.errors"
    $null = $process.Handle # Without this the exit code is empty.
    $process.WaitForExit()
    return $process.ExitCode
}

$modules = $env:PSModulePath
$results = @()
foreach ($part in $allParts | Where-Object { $parts -contains $_ }) {
    Write-Host ("{0:HH:mm:ss} {1}..." -f (Get-Date), $part)
    if ($part -eq 'desktop') { Write-Host "         Please do not use the mouse or the keyboard now." }
    $log = Join-Path $logs "$part.log"
    $clock = [Diagnostics.Stopwatch]::StartNew()
    $page = ''
    try {
        $code = switch ($part) {
            'build' { Invoke-Logged 'cmake' @('--build', '--preset', 'Release-x64') $log }
            'tests' { Invoke-Logged 'ctest' @('--test-dir', $release, '-j', $jobs, '--output-on-failure') $log }
            'desktop' {
                # PowerShell 7 hands down its own modules, which Windows PowerShell cannot load.
                Remove-Item Env:PSModulePath
                Invoke-Logged 'powershell.exe' @('-NoProfile', '-ExecutionPolicy', 'Bypass', '-File',
                    (Join-Path $PSScriptRoot 'gui_e2e_test.ps1'), '-ScreenshotDir', (Join-Path $logs 'screenshots')) $log
                $env:PSModulePath = $modules
            }
            'python' {
                if (Get-Command python -ErrorAction SilentlyContinue) {
                    Invoke-Logged 'python' @((Join-Path $root 'clients\python\tests\simulated_watch.py'), $release, (Join-Path $root 'out\python-watch')) $log
                } else { 4 }
            }
            default { Invoke-Logged $scenario @($part, $nights) $log }
        }
    } catch {
        $code = 1
        Add-Content -Path $log -Value $_.ToString()
    }
    $night = 'three', 'seven', 'wrong', 'real', 'python' -contains $part
    $result = if ($code -eq 0) { 'passed' } elseif ($night -and $code -eq 2) { 'not valid' }
        elseif ('real', 'python' -contains $part -and $code -eq 4) { 'not here' } else { 'FAILED' }
    $lines = @(if (Test-Path $log) { Get-Content $log -Encoding UTF8 })
    $detail = switch ($part) {
        'tests' { $lines | Where-Object { $_ -match 'tests passed' } | Select-Object -Last 1 }
        'desktop' { if ($lines -match 'Skipped real-recording') { 'without the real recording, which is not in test_data' } }
        default {
            if ($code -eq 4) { if ($part -eq 'real') { 'the recordings are not in test_data\group-watch' } else { 'Python is not installed' } }
            elseif ($night -and "$($lines | Where-Object { $_ -match 'checks failed' } | Select-Object -Last 1)" -match '(\d+ of \d+ checks failed)\. (.*)') {
                $Matches[1]
                $page = $Matches[2]
            }
        }
    }
    if ($page) { $detail = "$detail, $page" }
    $results += [pscustomobject]@{ Part = $part; Result = $result; Minutes = '{0:N1}' -f $clock.Elapsed.TotalMinutes; Details = "$detail" }
    if ('FAILED', 'not valid' -contains $result) {
        $lines + @(if (Test-Path "$log.errors") { Get-Content "$log.errors" -Encoding UTF8 }) |
            Where-Object { $_ -match 'FAILED|NOT VALID|ASSERTION|Timed out|error' } | Select-Object -First 15 |
            ForEach-Object { Write-Host "         $_" }
        if ($part -eq 'build') { Write-Host "         The other parts need the build."; break }
    }
}

$table = $results | Format-Table -AutoSize -Wrap | Out-String -Width 250
Write-Host "`n$($table.Trim())`n`nLogs: $logs"
Set-Content -Path (Join-Path $logs 'summary.txt') -Value $table -Encoding UTF8
if ($results.Result -contains 'FAILED') { Write-Host 'REGRESSION TEST FAILED'; exit 1 }
if ($results.Result -contains 'not valid') { Write-Host 'NOT VALID: close other work and run those parts again.'; exit 2 }
Write-Host $(if ($results.Count -eq $allParts.Count) { 'REGRESSION TEST PASSED' } else { 'These parts passed.' })
exit 0
