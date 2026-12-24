# Checks that a notices file has a section for the Go version and for every Go
# module that a built SeleneWatchServer.exe names. Used by the go_notices test
# with the file in the repository, and by check_package.ps1 with the package.
param(
    [Parameter(Mandatory)][string]$Go,
    [Parameter(Mandatory)][string]$Server,
    [Parameter(Mandatory)][string]$Notices
)
$ErrorActionPreference = 'Stop'
$build = & $Go version -m $Server
if ($LASTEXITCODE -ne 0) { throw "$Server names no Go modules" }
$needed = @(if ("$($build[0])" -match ': (go\S+)') { "The Go Programming Language $($Matches[1])" } else { throw "No Go version in $Server" })
$needed += foreach ($line in $build) { if ($line -match '^\s+dep\s+(\S+)\s+(\S+)') { "$($Matches[1]) $($Matches[2])" } }
if ($needed.Count -lt 2) { throw "$Server names no Go modules" }
$lines = [System.IO.File]::ReadAllLines($Notices)
$missing = $needed | Where-Object { $_ -notin $lines }
if ($missing) {
    throw "$(Split-Path $Notices -Leaf) has no notice for: $($missing -join ', '). Run packaging\make_go_notices.ps1."
}
"Go notices checked: $($needed.Count) sections"
