<#
.SYNOPSIS
    Real Windows GUI end-to-end automated test for SeleneWatch using Windows UI Automation.
.DESCRIPTION
    Launches the real built SeleneWatch.exe visibly on Windows with isolated QSettings
    (SELENEWATCH_SETTINGS_NAME=SeleneWatchGuiE2ETest) and a fresh temporary output folder
    so the observer's real settings and output folder are never touched.

    Exercises:
      1. Synthetic Moon -> Preview zoom (100%, 200%, Fit) -> Preview blip (0 clips written)
         -> Save named Detection profile -> Monitoring bright flash + dark transit recorded on disk.
      2. Synthetic Sky -> Measure a selected area -> Monitoring moving meteor streak + lightning recorded on disk.
      3. Synthetic stream -> Fixed camera capture -> Process time-lapse to MP4 -> Rebuild video only.
      4. Real lunar recording (test_data\Moon_221449.avi, if present) -> Preview + blip -> Monitoring clip on disk
         -> Fast playback Time-lapse -> MP4 build.
      5. Watch together on 127.0.0.1 with the simulated stations of the Test Lab: join, a bright and a faint flash,
         the highlights and the history of My Station, and leaving the group. Then join again, monitor in the
         group, remove a station and use Close Group: both reports, and the group's section in the nightly report.
      6. Ask my agent with the simulated camera: the warning, the copied text, and SeleneWatchCli live as an agent uses it
         (preview, exposure, a picture, a trial with test flashes), then Stop agent. The clipboard's text is put back.

    Saves screenshots of each stage into out\gui-e2e\ for visual verification.
#>
[CmdletBinding()]
param(
    [string]$ExePath = "",
    [string]$ScreenshotDir = "",
    [switch]$SkipRealData,
    [switch]$KeepOutput
)

Set-StrictMode -Version Latest
$ErrorActionPreference = "Stop"

Add-Type -AssemblyName UIAutomationClient
Add-Type -AssemblyName UIAutomationTypes
Add-Type -AssemblyName System.Drawing
Add-Type -AssemblyName System.Windows.Forms

Add-Type @"
using System;
using System.Runtime.InteropServices;
public static class Win32Msg {
    [DllImport("user32.dll")] public static extern bool PostMessage(IntPtr hWnd, uint Msg, IntPtr wParam, IntPtr lParam);
    [DllImport("user32.dll")] public static extern bool ScreenToClient(IntPtr hWnd, ref POINT lpPoint);
    [DllImport("user32.dll")] public static extern bool PrintWindow(IntPtr hWnd, IntPtr hdcBlt, uint nFlags);
    [StructLayout(LayoutKind.Sequential)] public struct POINT { public int X; public int Y; }
    public const uint WM_KEYDOWN = 0x0100;
    public const uint WM_KEYUP = 0x0101;
    public const uint WM_LBUTTONDOWN = 0x0201;
    public const uint WM_LBUTTONUP = 0x0202;
    public const int VK_RETURN = 0x0D;
    public const uint PW_CLIENTONLY = 0x00000001;
    public const uint PW_RENDERFULLCONTENT = 0x00000002;
    public static void ClickScreenPoint(IntPtr hWnd, int sx, int sy) {
        POINT pt = new POINT { X = sx, Y = sy };
        ScreenToClient(hWnd, ref pt);
        IntPtr lParam = (IntPtr)((pt.Y << 16) | (pt.X & 0xFFFF));
        PostMessage(hWnd, WM_LBUTTONDOWN, (IntPtr)1, lParam);
        PostMessage(hWnd, WM_LBUTTONUP, IntPtr.Zero, lParam);
    }
    public static void DragScreenPoint(IntPtr hWnd, int x, int y, int dx, int dy) {
        POINT pt = new POINT { X = x, Y = y };
        ScreenToClient(hWnd, ref pt);
        IntPtr from = (IntPtr)((pt.Y << 16) | (pt.X & 0xFFFF));
        IntPtr to = (IntPtr)(((pt.Y + dy) << 16) | ((pt.X + dx) & 0xFFFF));
        PostMessage(hWnd, WM_LBUTTONDOWN, (IntPtr)1, from);
        PostMessage(hWnd, 0x0200, (IntPtr)1, to);
        PostMessage(hWnd, WM_LBUTTONUP, IntPtr.Zero, to);
    }
    public static void SendReturn(IntPtr hWnd) {
        PostMessage(hWnd, WM_KEYDOWN, (IntPtr)VK_RETURN, IntPtr.Zero);
        PostMessage(hWnd, WM_KEYUP, (IntPtr)VK_RETURN, IntPtr.Zero);
    }
}
"@

$RepoRoot = Split-Path $PSScriptRoot -Parent
if (-not $ExePath) { $ExePath = Join-Path $RepoRoot "out\build\release\SeleneWatch.exe" }
if (-not $ScreenshotDir) { $ScreenshotDir = Join-Path $RepoRoot "out\gui-e2e" }
if (-not (Test-Path $ExePath)) {
    throw "SeleneWatch executable not found at: $ExePath. Build Release first."
}

$SettingsAppName = "SeleneWatchGuiE2ETest"
$RegBase = "HKCU:\Software\SeleneWatch\$SettingsAppName"
$TempOut = Join-Path $env:TEMP ("SeleneWatchGuiE2E_" + [Guid]::NewGuid().ToString("N").Substring(0, 8))
New-Item -ItemType Directory -Force -Path $TempOut | Out-Null
New-Item -ItemType Directory -Force -Path $ScreenshotDir | Out-Null

function Set-QSetting([string]$SubKey, [string]$Name, [string]$Value) {
    $path = if ($SubKey) { Join-Path $RegBase $SubKey } else { $RegBase }
    if (-not (Test-Path $path)) { New-Item -Path $path -Force | Out-Null }
    New-ItemProperty -Path $path -Name $Name -Value $Value -PropertyType String -Force | Out-Null
}

function Find-UiaElement {
    param(
        [System.Windows.Automation.AutomationElement]$Root,
        [string]$IdSuffix = "",
        [string]$Name = "",
        [System.Windows.Automation.ControlType]$ControlType = $null,
        [int]$TimeoutMs = 10000
    )
    $deadline = [DateTime]::UtcNow.AddMilliseconds($TimeoutMs)
    while ([DateTime]::UtcNow -lt $deadline) {
        try {
            $cond = if ($ControlType) {
                New-Object System.Windows.Automation.PropertyCondition(
                    [System.Windows.Automation.AutomationElement]::ControlTypeProperty, $ControlType)
            } else {
                [System.Windows.Automation.Condition]::TrueCondition
            }
            $all = $Root.FindAll([System.Windows.Automation.TreeScope]::Descendants, $cond)
            foreach ($el in $all) {
                $id = $el.Current.AutomationId
                $nm = $el.Current.Name
                $idMatch = (-not $IdSuffix) -or ($id -eq $IdSuffix) -or ($id -like "*.$IdSuffix")
                $nameMatch = (-not $Name) -or ($nm -eq $Name) -or ($nm -like "*$Name*")
                if ($idMatch -and $nameMatch) {
                    return $el
                }
            }
        } catch {
            # Element tree may refresh mid-walk while Qt updates widgets.
        }
        Start-Sleep -Milliseconds 150
    }
    throw "Timed out waiting for UIA element (IdSuffix='$IdSuffix', Name='$Name')"
}

function Find-TopWindow {
    param(
        [int]$ProcessId,
        [string]$TitleContains = "",
        [System.Windows.Automation.AutomationElement]$OwnerWindow = $null,
        [int]$TimeoutMs = 15000
    )
    $deadline = [DateTime]::UtcNow.AddMilliseconds($TimeoutMs)
    $desktop = [System.Windows.Automation.AutomationElement]::RootElement
    $pidCond = New-Object System.Windows.Automation.PropertyCondition(
        [System.Windows.Automation.AutomationElement]::ProcessIdProperty, $ProcessId)
    $winCond = New-Object System.Windows.Automation.PropertyCondition(
        [System.Windows.Automation.AutomationElement]::ControlTypeProperty, [System.Windows.Automation.ControlType]::Window)
    while ([DateTime]::UtcNow -lt $deadline) {
        try {
            if ($OwnerWindow) {
                $owned = $OwnerWindow.FindAll([System.Windows.Automation.TreeScope]::Children, $winCond)
                foreach ($w in $owned) {
                    if ((-not $TitleContains) -or ($w.Current.Name -like "*$TitleContains*")) {
                        return $w
                    }
                }
            }
            $wins = $desktop.FindAll([System.Windows.Automation.TreeScope]::Children, $pidCond)
            foreach ($w in $wins) {
                if ((-not $TitleContains) -or ($w.Current.Name -like "*$TitleContains*")) {
                    return $w
                }
            }
        } catch {}
        Start-Sleep -Milliseconds 200
    }
    throw "Timed out waiting for window (PID=$ProcessId, TitleContains='$TitleContains')"
}

function Invoke-UiaClick([System.Windows.Automation.AutomationElement]$El, [string]$Label = "") {
    $pat = $null
    if ($El.TryGetCurrentPattern([System.Windows.Automation.InvokePattern]::Pattern, [ref]$pat)) {
        $pat.Invoke()
        return
    }
    if ($El.TryGetCurrentPattern([System.Windows.Automation.SelectionItemPattern]::Pattern, [ref]$pat)) {
        $pat.Select()
        return
    }
    if ($El.TryGetCurrentPattern([System.Windows.Automation.TogglePattern]::Pattern, [ref]$pat)) {
        $pat.Toggle()
        return
    }
    throw "Element '$Label' ($($El.Current.AutomationId)) supports neither Invoke, SelectionItem, nor Toggle"
}

function Set-UiaCheckBox([System.Windows.Automation.AutomationElement]$El, [bool]$Checked) {
    $pat = $null
    if (-not $El.TryGetCurrentPattern([System.Windows.Automation.TogglePattern]::Pattern, [ref]$pat)) {
        throw "CheckBox $($El.Current.AutomationId) does not support TogglePattern"
    }
    $want = if ($Checked) { [System.Windows.Automation.ToggleState]::On } else { [System.Windows.Automation.ToggleState]::Off }
    if ($pat.Current.ToggleState -ne $want) {
        $pat.Toggle()
    }
}

function Get-NearestHwnd([System.Windows.Automation.AutomationElement]$El) {
    $walker = [System.Windows.Automation.TreeWalker]::ControlViewWalker
    $cur = $El
    while ($cur) {
        $h = $cur.Current.NativeWindowHandle
        if ($h -ne 0) { return [IntPtr]$h }
        $cur = $walker.GetParent($cur)
    }
    return [IntPtr]::Zero
}

function Select-UiaComboItem {
    param(
        [System.Windows.Automation.AutomationElement]$Combo,
        [string]$ItemText,
        [int]$ProcessId
    )
    $ec = $null
    if ($Combo.TryGetCurrentPattern([System.Windows.Automation.ExpandCollapsePattern]::Pattern, [ref]$ec)) {
        $ec.Expand()
        Start-Sleep -Milliseconds 300
    }
    # Qt combo popups may be children of the combo or top-level popup windows for the same PID.
    $item = $null
    try {
        $item = Find-UiaElement -Root $Combo -Name $ItemText -ControlType ([System.Windows.Automation.ControlType]::ListItem) -TimeoutMs 1500
    } catch {
        $desktop = [System.Windows.Automation.AutomationElement]::RootElement
        $pidCond = New-Object System.Windows.Automation.PropertyCondition(
            [System.Windows.Automation.AutomationElement]::ProcessIdProperty, $ProcessId)
        $wins = $desktop.FindAll([System.Windows.Automation.TreeScope]::Children, $pidCond)
        foreach ($w in $wins) {
            try {
                $item = Find-UiaElement -Root $w -Name $ItemText -ControlType ([System.Windows.Automation.ControlType]::ListItem) -TimeoutMs 600
                if ($item) { break }
            } catch {}
        }
    }
    if (-not $item) {
        throw "Could not find combo box item containing '$ItemText'"
    }
    $hwnd = Get-NearestHwnd $item
    $rect = $item.Current.BoundingRectangle
    if ($hwnd -ne [IntPtr]::Zero -and $rect.Width -gt 0 -and $rect.Height -gt 0) {
        $cx = [int][Math]::Round($rect.X + $rect.Width / 2.0)
        $cy = [int][Math]::Round($rect.Y + $rect.Height / 2.0)
        [Win32Msg]::ClickScreenPoint($hwnd, $cx, $cy)
        Start-Sleep -Milliseconds 250
    } else {
        Invoke-UiaClick $item $ItemText
        Start-Sleep -Milliseconds 150
        if ($hwnd -ne [IntPtr]::Zero) { [Win32Msg]::SendReturn($hwnd) }
        Start-Sleep -Milliseconds 250
    }
}

function Wait-Until {
    param(
        [scriptblock]$Predicate,
        [string]$Description,
        [int]$TimeoutMs = 20000
    )
    $deadline = [DateTime]::UtcNow.AddMilliseconds($TimeoutMs)
    while ([DateTime]::UtcNow -lt $deadline) {
        try {
            if (& $Predicate) { return }
        } catch {}
        Start-Sleep -Milliseconds 200
    }
    throw "Timed out waiting for: $Description"
}

function Save-WindowScreenshot([System.Windows.Automation.AutomationElement]$Window, [string]$OutFile) {
    try {
        $rect = $Window.Current.BoundingRectangle
        $w = [int][Math]::Round($rect.Width)
        $h = [int][Math]::Round($rect.Height)
        if ($w -le 0 -or $h -le 0) { return }
        $bmp = New-Object System.Drawing.Bitmap($w, $h)
        $g = [System.Drawing.Graphics]::FromImage($bmp)
        $hwnd = [IntPtr]$Window.Current.NativeWindowHandle
        $ok = $false
        if ($hwnd -ne [IntPtr]::Zero) {
            $hdc = $g.GetHdc()
            try {
                # Qt reports the client rectangle. Including the window frame crops the last line of Measure.
                $ok = [Win32Msg]::PrintWindow($hwnd, $hdc, ([Win32Msg]::PW_RENDERFULLCONTENT -bor [Win32Msg]::PW_CLIENTONLY))
            } finally {
                $g.ReleaseHdc($hdc)
            }
        }
        if (-not $ok) {
            $g.CopyFromScreen([int][Math]::Round($rect.X), [int][Math]::Round($rect.Y), 0, 0, $bmp.Size)
        }
        $bmp.Save($OutFile, [System.Drawing.Imaging.ImageFormat]::Png)
        $g.Dispose()
        $bmp.Dispose()
        Write-Host "  [Screenshot] $OutFile"
    } catch {
        Write-Warning "Could not capture screenshot $OutFile : $_"
    }
}

function Assert-True([bool]$Cond, [string]$Message) {
    if (-not $Cond) { throw "ASSERTION FAILED: $Message" }
}

$proc = $null
try {
    # Prepare isolated QSettings so we never affect the user's real preferences or output folder.
    if (Test-Path $RegBase) { Remove-Item -Path $RegBase -Recurse -Force }
    Set-QSetting "output" "folder" ($TempOut -replace '\\', '/')
    Set-QSetting "output" "legacyNoticeShown" "true"
    Set-QSetting "tips" "showAtStartup" "false"
    Set-QSetting "testing" "tools" "true"
    # Feature-31: the synthetic Moon is all sunlit, so the flashes' brightness
    # ceiling is off here and the test flash on its disc is tested.
    Set-QSetting "detection" "ignoreAboveShare" "0"
    Set-QSetting "capture" "history" "0.5"
    Set-QSetting "capture" "post" "0.4"
    Set-QSetting "sky\capture" "history" "0.5"
    Set-QSetting "sky\capture" "post" "0.4"
    Set-QSetting "timelapse" "preset" "0"
    Set-QSetting "timelapse" "interval" "0.5"
    Set-QSetting "timelapse" "window" "0.3"
    Set-QSetting "timelapse" "keepPercent" "100"
    Set-QSetting "timelapse" "maxFrames" "50"
    Set-QSetting "timelapse\fixedCamera" "interval" "0.5"
    Set-QSetting "timelapse\fixedCamera" "window" "0.3"
    Set-QSetting "timelapse" "stopKind" "0"
    # The simulated camera: a crescent on any day, and the same telescope on any PC.
    Set-QSetting "simulatedCamera" "age" "5"
    Set-QSetting "simulatedCamera" "aperture" "80"
    Set-QSetting "simulatedCamera" "focalLength" "600"

    function Click-ElementAtFraction([System.Windows.Automation.AutomationElement]$El, [double]$XFrac, [double]$YFrac) {
        $hwnd = Get-NearestHwnd $El
        $r = $El.Current.BoundingRectangle
        $sx = [int][Math]::Round($r.X + $r.Width * $XFrac)
        $sy = [int][Math]::Round($r.Y + $r.Height * $YFrac)
        [Win32Msg]::ClickScreenPoint($hwnd, $sx, $sy)
    }

    function Select-DockTab([System.Windows.Automation.AutomationElement]$Win, [string]$TabName) {
        $tab = Find-UiaElement -Root $Win -Name $TabName -ControlType ([System.Windows.Automation.ControlType]::TabItem)
        $tabHwnd = Get-NearestHwnd $tab
        $tabRect = $tab.Current.BoundingRectangle
        if ($tabHwnd -ne [IntPtr]::Zero -and $tabRect.Width -gt 0 -and $tabRect.Height -gt 0) {
            [Win32Msg]::ClickScreenPoint($tabHwnd, [int][Math]::Round($tabRect.X + $tabRect.Width / 2.0), [int][Math]::Round($tabRect.Y + $tabRect.Height / 2.0))
        } else {
            Invoke-UiaClick $tab "$TabName tab"
        }
        Start-Sleep -Milliseconds 300
    }

    Write-Host "=== Launching SeleneWatch GUI E2E test ==="
    Write-Host "  Exe:     $ExePath"
    Write-Host "  TempOut: $TempOut"

    $psi = New-Object System.Diagnostics.ProcessStartInfo
    $psi.FileName = $ExePath
    $psi.WorkingDirectory = Split-Path $ExePath -Parent
    $psi.UseShellExecute = $false
    $psi.EnvironmentVariables["SELENEWATCH_SETTINGS_NAME"] = $SettingsAppName
    $proc = [System.Diagnostics.Process]::Start($psi)

    $mainWin = Find-TopWindow -ProcessId $proc.Id -TitleContains "SeleneWatch" -TimeoutMs 15000
    Write-Host "  Main window ready: $($mainWin.Current.Name)"
    Start-Sleep -Milliseconds 500

    $sourceCombo = Find-UiaElement -Root $mainWin -IdSuffix "sourceComboBox"
    $injectBtn = Find-UiaElement -Root $mainWin -IdSuffix "injectBlipButton"
    $blipKindCombo = Find-UiaElement -Root $mainWin -IdSuffix "blipKindComboBox"
    $previewEl = Find-UiaElement -Root $mainWin -IdSuffix "previewWidget"

    function Start-StreamUi([string]$Label) {
        $btn = Find-UiaElement -Root $mainWin -IdSuffix "startButton" -TimeoutMs 5000
        Wait-Until { $btn.Current.IsEnabled } "$Label - Start button enabled"
        Invoke-UiaClick $btn $Label
        $stop = Find-UiaElement -Root $mainWin -IdSuffix "stopButton" -TimeoutMs 5000
        Wait-Until { $stop.Current.IsEnabled } "$Label - running (Stop visible/enabled)"
        return $stop
    }
    function Stop-StreamUi([string]$Label) {
        $stop = Find-UiaElement -Root $mainWin -IdSuffix "stopButton" -TimeoutMs 5000
        Invoke-UiaClick $stop $Label
        $start = Find-UiaElement -Root $mainWin -IdSuffix "startButton" -TimeoutMs 5000
        Wait-Until { $start.Current.IsEnabled } "$Label - stopped (Start visible/enabled)"
    }
    function Start-MonitoringUi([string]$Label) {
        $mon = Find-UiaElement -Root $mainWin -IdSuffix "monitoringButton" -TimeoutMs 5000
        Wait-Until { $mon.Current.IsEnabled } "$Label - Monitor button enabled"
        Invoke-UiaClick $mon $Label
        Wait-Until { $mon.Current.Name -like "*Stop monitoring*" } "$Label - active"
    }
    function Wait-DetectorAdapted([string]$Label) {
        $sigLbl = Find-UiaElement -Root $mainWin -IdSuffix "sigmaReading" -TimeoutMs 5000
        Wait-Until {
            ($sigLbl.Current.Name -notlike "*Adapting detector*") -and ($sigLbl.Current.Name -notlike "*Learning the reference*") -and ($sigLbl.Current.Name -notlike "*Waiting for measurements*")
        } "$Label - detector adapted to scene" -TimeoutMs 15000
    }

    # --- Scenario 1: Moon Preview, Zoom (100%/200%/Fit), Detection Profile, Bright + Darkening Clips ---
    Write-Host "`n[1/4] Synthetic Moon: Preview Zoom + Detection Profile + Bright & Darkening Clips..."
    Select-UiaComboItem -Combo $sourceCombo -ItemText "Synthetic" -ProcessId $proc.Id
    $null = Start-StreamUi "Start synthetic Moon preview"
    Wait-DetectorAdapted "Moon flashes preview"
    $loadReadout = Find-UiaElement -Root $mainWin -IdSuffix "processingReadout"
    Wait-Until { $loadReadout.Current.Name -like "Processing *%*" } "Processing load measured" -TimeoutMs 10000

    # Test Preview Zoom buttons: 100%, 200%, Fit.
    $zoom100 = Find-UiaElement -Root $mainWin -IdSuffix "previewZoom100"
    $zoom200 = Find-UiaElement -Root $mainWin -IdSuffix "previewZoom200"
    $zoomFit = Find-UiaElement -Root $mainWin -IdSuffix "previewZoomFit"
    $zoomLbl = Find-UiaElement -Root $mainWin -IdSuffix "previewZoomLabel"
    Invoke-UiaClick $zoom100 "Zoom 100%"
    Wait-Until { $zoomLbl.Current.Name -eq "100%" } "Zoom readout 100%"
    Invoke-UiaClick $zoom200 "Zoom 200%"
    Wait-Until { $zoomLbl.Current.Name -eq "200%" } "Zoom readout 200%"
    Save-WindowScreenshot $mainWin (Join-Path $ScreenshotDir "01_moon_zoom200.png")
    Invoke-UiaClick $zoomFit "Zoom Fit"
    Wait-Until { $zoomLbl.Current.Name -like "Fit*" } "Zoom readout Fit"

    # Click lunar disk center and inject bright blip in Preview (must NOT write any clips).
    Click-ElementAtFraction $previewEl 0.5 0.5
    Wait-Until { $injectBtn.Current.IsEnabled } "Inject blip enabled after clicking preview"
    Invoke-UiaClick $injectBtn "Inject Moon preview blip"
    Start-Sleep -Milliseconds 600
    $moonEventsDir = Join-Path $TempOut "events\moon"
    $moonBeforeMon = if (Test-Path $moonEventsDir) { @(Get-ChildItem -Path $moonEventsDir -Directory).Count } else { 0 }
    Assert-True ($moonBeforeMon -eq 0) "Preview must not write clips, found $moonBeforeMon"

    # Feature-51 Phase 3 & 4: verify floating Tools -> Guiding (live Feature Lock + bullseye header)
    # and Tools -> Display open and close cleanly on the real Windows desktop.
    $toolGuidingBtn = Find-UiaElement -Root $mainWin -IdSuffix "toolGuidingButton" -TimeoutMs 5000
    Invoke-UiaClick $toolGuidingBtn "Open floating Guiding tool"
    $guidingWin = Find-TopWindow -ProcessId $proc.Id -TitleContains "Guiding" -OwnerWindow $mainWin -TimeoutMs 8000
    $autoLockBtn = Find-UiaElement -Root $guidingWin -IdSuffix "autoSelectLockButton" -TimeoutMs 5000
    Wait-Until { $autoLockBtn.Current.IsEnabled } "Auto select enabled in floating Guiding window" -TimeoutMs 5000
    Invoke-UiaClick $autoLockBtn "Lock on the synthetic Moon"
    $lockStateLbl = Find-UiaElement -Root $guidingWin -IdSuffix "lockStateLabel" -TimeoutMs 5000
    $scoreMetricLbl = Find-UiaElement -Root $guidingWin -IdSuffix "guideMetricScore" -TimeoutMs 5000
    Wait-Until { ($lockStateLbl.Current.Name -like "*Locked*") -and ($scoreMetricLbl.Current.Name -ne "—") } "Floating Guiding locked with live score" -TimeoutMs 10000
    Write-Host "  Floating Guiding verified: $($lockStateLbl.Current.Name), score=$($scoreMetricLbl.Current.Name)"
    $unlockBtn = Find-UiaElement -Root $guidingWin -IdSuffix "unlockButton" -TimeoutMs 5000
    Invoke-UiaClick $unlockBtn "Unlock synthetic Moon feature"
    Invoke-UiaClick $toolGuidingBtn "Close floating Guiding tool"
    Start-Sleep -Milliseconds 250

    $toolDisplayBtn = Find-UiaElement -Root $mainWin -IdSuffix "toolDisplayButton" -TimeoutMs 5000
    Invoke-UiaClick $toolDisplayBtn "Open floating Display tool"
    $displayWin = Find-TopWindow -ProcessId $proc.Id -TitleContains "Display" -OwnerWindow $mainWin -TimeoutMs 8000
    Assert-True ($null -ne (Find-UiaElement -Root $displayWin -IdSuffix "displayMode" -TimeoutMs 5000)) "Floating Display tool missing displayMode combo"
    Invoke-UiaClick $toolDisplayBtn "Close floating Display tool"
    Start-Sleep -Milliseconds 250

    # Feature-76. Enable the extra fits in Preview before saving this profile.
    $enhanced = Find-UiaElement -Root $mainWin -IdSuffix "enhancedFlashes"
    Set-UiaCheckBox $enhanced $true
    $score = Find-UiaElement -Root $mainWin -IdSuffix "minFlashScore"
    Assert-True $score.Current.IsEnabled "Missing enhanced flash score"
    Save-WindowScreenshot $mainWin (Join-Path $ScreenshotDir "01b_enhanced_flashes.png")

    # Save a named Moon detection profile via the Save... dialog (async PostMessage click so modal exec doesn't block UIA Invoke).
    $saveProfBtn = Find-UiaElement -Root $mainWin -IdSuffix "detectionSaveProfile"
    Click-ElementAtFraction $saveProfBtn 0.5 0.5
    $profDlg = Find-TopWindow -ProcessId $proc.Id -TitleContains "Save detection profile" -OwnerWindow $mainWin -TimeoutMs 8000
    $profEdit = Find-UiaElement -Root $profDlg -IdSuffix "detectionProfileNameEdit" -ControlType ([System.Windows.Automation.ControlType]::Edit)
    $valPat = $null
    Assert-True ($profEdit.TryGetCurrentPattern([System.Windows.Automation.ValuePattern]::Pattern, [ref]$valPat)) "Profile name field cannot be typed into through UI Automation"
    $valPat.SetValue("Moon E2E Profile")
    $saveDlgBtn = Find-UiaElement -Root $profDlg -Name "Save" -ControlType ([System.Windows.Automation.ControlType]::Button)
    Invoke-UiaClick $saveDlgBtn "Confirm Save detection profile"
    # A combo box's UI Automation Name is its accessible name, which is empty;
    # the item shown is its Value.
    $profCombo = Find-UiaElement -Root $mainWin -IdSuffix "detectionProfileCombo"
    $comboValue = $null
    Assert-True ($profCombo.TryGetCurrentPattern([System.Windows.Automation.ValuePattern]::Pattern, [ref]$comboValue)) "Profile combo has no UI Automation Value"
    Wait-Until { $comboValue.Current.Value -eq "Moon E2E Profile" } "Saved profile selected in the Profile combo" -TimeoutMs 5000
    Assert-True (Test-Path "$RegBase\detection\profiles\moon\Moon_E2E_Profile") "Saved profile missing from settings"
    Write-Host "  Saved profile active in combo: $($comboValue.Current.Value)"

    # Start Monitoring and inject a bright flash -> verify clip on disk.
    Start-MonitoringUi "Start Moon monitoring"
    $moonEventsDir = Join-Path (Get-ChildItem -LiteralPath $moonEventsDir -Filter "session-*" -Directory | Select-Object -Last 1).FullName "clips"
    Start-Sleep -Milliseconds 700
    Wait-Until { $injectBtn.Current.IsEnabled } "Inject blip ready for Moon bright flash"
    Invoke-UiaClick $injectBtn "Inject Moon bright flash"
    Wait-Until {
        (Test-Path $moonEventsDir) -and (@(Get-ChildItem -Path $moonEventsDir -Directory).Count -ge 1)
    } "Moon bright flash clip written on disk" -TimeoutMs 15000

    Stop-StreamUi "Stop Moon flashes stream"
    $moonWatch = Split-Path -Parent $moonEventsDir
    Wait-Until { Test-Path -LiteralPath (Join-Path $moonWatch 'report.html') } "Moon flashes report finalized"
    $reportLater = Find-UiaElement -Root $mainWin -IdSuffix "deferNightlyReport"
    $journal = Get-Content -LiteralPath (Join-Path $moonWatch 'candidates.txt') -Raw
    Assert-True ($journal -match 'flash_method=' -and $journal -match 'min_flash_score=20\b') "Missing flash method or score setting"
    Invoke-UiaClick $reportLater "Dismiss finished Moon flashes report"

    # Feature-31: shadows on the sunlit side are their own watch. Switch to it,
    # monitor again and inject a Dark transit -> a darkening clip in a new session.
    $targetCombo = Find-UiaElement -Root $mainWin -IdSuffix "targetChoice"
    Select-UiaComboItem -Combo $targetCombo -ItemText "Shadows / crossings (Moon, Sun, planets)" -ProcessId $proc.Id
    Start-Sleep -Milliseconds 300
    $motion = Find-UiaElement -Root $mainWin -IdSuffix "enhancedShadows"
    Set-UiaCheckBox $motion $true
    $stabilize = Find-UiaElement -Root $mainWin -IdSuffix "stabilizeDetection"
    $stabilizePattern = $stabilize.GetCurrentPattern([System.Windows.Automation.TogglePattern]::Pattern)
    Assert-True ($stabilizePattern.Current.ToggleState -eq [System.Windows.Automation.ToggleState]::On) "Enhanced shadows need stabilization"
    $null = Start-StreamUi "Start Moon shadows preview"
    Wait-DetectorAdapted "Moon shadows preview"
    Save-WindowScreenshot $mainWin (Join-Path $ScreenshotDir "01c_enhanced_shadows.png")
    Start-MonitoringUi "Start Moon shadows monitoring"
    Start-Sleep -Milliseconds 300
    $shadowEventsDir = Join-Path (Get-ChildItem -LiteralPath (Join-Path $TempOut "events\moon") -Filter "session-*" -Directory |
        Sort-Object Name | Select-Object -Last 1).FullName "clips"
    Assert-True ($shadowEventsDir -ne $moonEventsDir) "The shadows watch must start its own session"
    Click-ElementAtFraction $previewEl 0.42 0.5
    Select-UiaComboItem -Combo $blipKindCombo -ItemText "Dark transit" -ProcessId $proc.Id
    Wait-Until { $injectBtn.Current.IsEnabled } "Inject blip ready for Dark transit"
    Invoke-UiaClick $injectBtn "Inject Moon dark transit"
    Wait-Until {
        (Test-Path $shadowEventsDir) -and (@(Get-ChildItem -Path $shadowEventsDir -Directory).Count -ge 1)
    } "Moon dark transit clip written on disk" -TimeoutMs 20000
    Start-Sleep -Milliseconds 600

    Stop-StreamUi "Stop Moon shadows stream"
    $shadowWatch = Split-Path -Parent $shadowEventsDir
    Wait-Until { Test-Path -LiteralPath (Join-Path $shadowWatch 'report.html') } "Moon shadows report finalized"
    $reportLater = Find-UiaElement -Root $mainWin -IdSuffix "deferNightlyReport"
    $shadowJournal = Get-Content -LiteralPath (Join-Path $shadowWatch 'candidates.txt') -Raw
    Assert-True ($shadowJournal -match 'enhanced_shadows=yes' -and $shadowJournal -match 'shadow_method=standard') "Missing standard shadow with motion enabled"
    Invoke-UiaClick $reportLater "Dismiss finished Moon shadows report"
    $moonDirs = @(Get-ChildItem -Path $moonEventsDir -Directory) + @(Get-ChildItem -Path $shadowEventsDir -Directory)
    Assert-True ($moonDirs.Count -ge 2) "Expected >= 2 Moon event clips, found $($moonDirs.Count)"
    $sawMoonDark = $false
    foreach ($d in $moonDirs) {
        Wait-Until { Test-Path (Join-Path $d.FullName "04_event_preview.gif") } "Moon preview GIF written" -TimeoutMs 10000
        $evTxt = Get-Content (Join-Path $d.FullName "event.txt") -Raw
        Assert-True ($evTxt -match "contains_test_signal: yes") "Moon clip missing contains_test_signal: yes"
        if ($evTxt -match "kind=darkening") { $sawMoonDark = $true }
    }
    Assert-True $sawMoonDark "Expected Moon darkening clip in events\moon"
    Write-Host "  Moon clips verified on disk: $($moonDirs.Count) (flash, then shadow in its own watch)"

    # --- Scenario 2: Synthetic Sky Watch (Meteor streak + Lightning on disk) ---
    Write-Host "`n[2/4] Synthetic Sky Watch: Meteor streak + Lightning recorded on disk..."
    $targetCombo = Find-UiaElement -Root $mainWin -IdSuffix "targetChoice"
    Select-UiaComboItem -Combo $targetCombo -ItemText "Fast sky events (meteors, lightning)" -ProcessId $proc.Id
    Start-Sleep -Milliseconds 300

    $null = Start-StreamUi "Start synthetic Sky preview"
    $meteorOnly = Find-UiaElement -Root $mainWin -IdSuffix "onlyKeepMeteors"
    Set-UiaCheckBox $meteorOnly $true
    $starDriftCheck = Find-UiaElement -Root $mainWin -IdSuffix "compensateStarDrift"
    Set-UiaCheckBox $starDriftCheck $true
    $starDriftStatus = Find-UiaElement -Root $mainWin -IdSuffix "stabilizeStatus"
    Wait-Until { $starDriftStatus.Current.Name -like "Star drift:*tracking*px/s" } "Star drift tracking in Sky Preview"
    Wait-DetectorAdapted "Sky preview with star drift compensation"
    Save-WindowScreenshot $mainWin (Join-Path $ScreenshotDir "02_synthetic_sky.png")

    # Feature-73. Measure a box in the synthetic sky, then monitor as usual.
    $measureButton = Find-UiaElement -Root $mainWin -IdSuffix "previewMeasure"
    Invoke-UiaClick $measureButton "Open Measure"
    $measureWin = Find-TopWindow -ProcessId $proc.Id -TitleContains "Measure" -OwnerWindow $mainWin -TimeoutMs 8000
    $drawArea = Find-UiaElement -Root $measureWin -IdSuffix "measureDraw"
    Wait-Until { $drawArea.Current.IsEnabled } "Draw area enabled in Sky Preview" -TimeoutMs 8000
    Invoke-UiaClick $drawArea "Draw area"
    $r = $previewEl.Current.BoundingRectangle
    [Win32Msg]::DragScreenPoint((Get-NearestHwnd $previewEl), [int]($r.X + 0.4 * $r.Width), [int]($r.Y + 0.4 * $r.Height), 80, 60)
    $stats = Find-UiaElement -Root $measureWin -IdSuffix "measureStats"
    Wait-Until { $stats.Current.Name -match "samples" -and $stats.Current.Name -match "8.30% guide" } "Measured area with sky guide" -TimeoutMs 8000
    Save-WindowScreenshot $measureWin (Join-Path $ScreenshotDir "02b_measure_sky.png")
    $measureWin.GetCurrentPattern([System.Windows.Automation.WindowPattern]::Pattern).Close()

    Start-MonitoringUi "Start Sky monitoring"
    Start-Sleep -Milliseconds 800
    Assert-True (-not $meteorOnly.Current.IsEnabled) "Meteor retention must stay fixed during monitoring"

    $skyWatchDir = (Get-ChildItem (Join-Path $TempOut "events\sky") -Filter "session-*" -Directory | Select-Object -Last 1).FullName
    $skyEventsDir = Join-Path $skyWatchDir "clips"
    Click-ElementAtFraction $previewEl 0.25 0.25
    Select-UiaComboItem -Combo $blipKindCombo -ItemText "Moving streak" -ProcessId $proc.Id
    Wait-Until { $injectBtn.Current.IsEnabled } "Inject blip ready for Sky meteor streak"
    Invoke-UiaClick $injectBtn "Inject Sky meteor streak"
    Wait-Until {
        (Test-Path $skyEventsDir) -and (@(Get-ChildItem -Path $skyEventsDir -Directory).Count -ge 1)
    } "Sky meteor clip written on disk" -TimeoutMs 15000

    Select-UiaComboItem -Combo $blipKindCombo -ItemText "Lightning" -ProcessId $proc.Id
    Wait-Until { $injectBtn.Current.IsEnabled } "Inject blip ready for Sky lightning"
    $skyCountBeforeLightning = @(Get-ChildItem -Path $skyEventsDir -Directory).Count
    Invoke-UiaClick $injectBtn "Inject Sky lightning"
    Wait-Until {
        @(Get-ChildItem -Path $skyEventsDir -Directory).Count -gt $skyCountBeforeLightning
    } "Sky lightning clip written on disk" -TimeoutMs 15000
    Start-Sleep -Milliseconds 600

    Stop-StreamUi "Stop Sky stream"

    $skyDirs = @(Get-ChildItem -Path $skyEventsDir -Directory)
    Assert-True ($skyDirs.Count -ge 2) "Expected >= 2 Sky event clips, found $($skyDirs.Count)"
    $sawSkyMeteor = $false
    $sawSkyLightning = $false
    foreach ($d in $skyDirs) {
        Wait-Until { Test-Path (Join-Path $d.FullName "04_event_preview.gif") } "Sky preview GIF written" -TimeoutMs 10000
        $evTxt = Get-Content (Join-Path $d.FullName "event.txt") -Raw
        Assert-True ($evTxt -match "mode: sky") "Sky clip missing mode: sky"
        Assert-True ($evTxt -match "meteor_only: yes") "Sky clip missing the meteor filter setting"
        Assert-True (Test-Path (Join-Path $d.FullName "event.ser")) "Meteor filtering removed a marked test clip"
        if ($evTxt -match "moving_streak|group: moving") {
            Assert-True ($evTxt -match "star_drift_px_s=") "Sky meteor clip missing star drift speed"
            $sawSkyMeteor = $true
        }
        if ($evTxt -match "kind=brightening|group: wide") { $sawSkyLightning = $true }
    }
    Assert-True $sawSkyMeteor "Expected Sky meteor clip in events\sky"
    Assert-True $sawSkyLightning "Expected Sky lightning clip in events\sky"
    Write-Host "  Sky clips verified on disk: $($skyDirs.Count) (meteor + lightning)"

    # Switch back to Moon for Time-lapse scenarios.
    Select-UiaComboItem -Combo $targetCombo -ItemText "Flashes (Moon, earthlit side)" -ProcessId $proc.Id
    Select-UiaComboItem -Combo $blipKindCombo -ItemText "Bright flash" -ProcessId $proc.Id
    Start-Sleep -Milliseconds 300

    # --- Scenario 3: Synthetic Time-lapse + Processing + Non-destructive Rebuild ---
    Write-Host "`n[3/4] Fixed camera Time-lapse + Processing + Rebuild..."
    $null = Start-StreamUi "Start synthetic time-lapse preview"

    $wsTimelapseBtn = Find-UiaElement -Root $mainWin -IdSuffix "workspaceTimelapseButton" -TimeoutMs 5000
    Invoke-UiaClick $wsTimelapseBtn "Switch to Time-lapse mode"
    Start-Sleep -Milliseconds 300
    $tlPreset = Find-UiaElement -Root $mainWin -IdSuffix "timelapsePreset"
    Select-UiaComboItem -Combo $tlPreset -ItemText "Fixed camera" -ProcessId $proc.Id

    $tlStartBtn = Find-UiaElement -Root $mainWin -IdSuffix "timelapseStartButton"
    Wait-Until { $tlStartBtn.Current.IsEnabled } "Start time-lapse button enabled"
    Invoke-UiaClick $tlStartBtn "Start time-lapse"
    Wait-Until { $tlStartBtn.Current.Name -like "*Stop*" } "Time-lapse started (button changed to Stop)" -TimeoutMs 8000

    $tlStats = Find-UiaElement -Root $mainWin -IdSuffix "timelapseStats"
    $tlTiming = Find-UiaElement -Root $mainWin -IdSuffix "timelapseTiming"
    try {
        Wait-Until { $tlStats.Current.Name -match "Stacks:\s*[2-9]" } "At least 2 synthetic stacks completed" -TimeoutMs 25000
    } catch {
        Write-Host "  [Debug] tlStartBtn='$($tlStartBtn.Current.Name)' tlTiming='$($tlTiming.Current.Name)' tlStats='$($tlStats.Current.Name)'"
        throw
    }
    Write-Host "  Live telemetry: $($tlStats.Current.Name)"
    $tlLatestBtn = Find-UiaElement -Root $mainWin -IdSuffix "tlViewLatestButton" -TimeoutMs 5000
    Invoke-UiaClick $tlLatestBtn "Switch Time-lapse viewport to Latest stack"
    Start-Sleep -Milliseconds 300
    Save-WindowScreenshot $mainWin (Join-Path $ScreenshotDir "03_timelapse_running.png")
    $tlHintLbl = Find-UiaElement -Root $mainWin -IdSuffix "previewHintLabel" -TimeoutMs 5000
    $tlLoopBtn = Find-UiaElement -Root $mainWin -IdSuffix "tlViewLoopButton" -TimeoutMs 5000
    Invoke-UiaClick $tlLoopBtn "Switch Time-lapse viewport to Sequence loop"
    Wait-Until { $tlHintLbl.Current.Name -like "*Sequence loop:*" } "Time-lapse viewport shows Sequence loop" -TimeoutMs 5000
    $tlCard1 = Find-UiaElement -Root $mainWin -IdSuffix "timelapseStackCard_1" -TimeoutMs 5000
    Invoke-UiaClick $tlCard1 "Inspect stack #1 from Latest stacks strip"
    Wait-Until { $tlHintLbl.Current.Name -like "*Inspecting stack #1*" } "Time-lapse viewport inspecting stack #1" -TimeoutMs 5000
    $tlLiveBtn = Find-UiaElement -Root $mainWin -IdSuffix "tlViewLiveButton" -TimeoutMs 5000
    Invoke-UiaClick $tlLiveBtn "Return Time-lapse viewport to Live camera"

    Invoke-UiaClick $tlStartBtn "Stop time-lapse"
    Wait-Until {
        ($tlTiming.Current.Name -like "Finished (*") -and ($tlStartBtn.Current.Name -like "*Start*") -and $tlStartBtn.Current.IsEnabled
    } "Time-lapse finished and returned to Start state" -TimeoutMs 25000
    Write-Host "  Completed: $($tlTiming.Current.Name)"

    # Verify session outputs on disk.
    $tlRoot = Join-Path $TempOut "timelapses"
    $sessions = @(Get-ChildItem -Path $tlRoot -Directory | Sort-Object Name)
    Assert-True ($sessions.Count -eq 1) "Expected 1 synthetic session directory, found $($sessions.Count)"
    $sessionDir = $sessions[0].FullName
    Assert-True (!(Test-Path (Join-Path $sessionDir "timelapse.mp4"))) "Capture built an MP4 before processing"
    Assert-True (!(Test-Path (Join-Path $sessionDir "sharpened"))) "Capture wrote a sharpened copy"
    Assert-True (Test-Path (Join-Path $sessionDir "timelapse.txt")) "Missing timelapse.txt"
    Assert-True (Select-String -Path (Join-Path $sessionDir "timelapse.txt") -Pattern '^preset: fixed_camera$' -Quiet) `
        "Expected the Fixed camera preset in timelapse.txt"
    Assert-True (Test-Path (Join-Path $sessionDir "sharpening_profile.json")) "Missing sharpening_profile.json"
    $profileJson = Get-Content (Join-Path $sessionDir "sharpening_profile.json") -Raw
    Assert-True ($profileJson -match '"commonOverlap"') "sharpening_profile.json missing persisted commonOverlap"
    $stackFits = @(Get-ChildItem (Join-Path $sessionDir "stacks") -Filter "*.fits")
    Assert-True ($stackFits.Count -ge 2) "Expected >=2 unsharpened stacks, found $($stackFits.Count)"
    $originalStackHash = (Get-FileHash $stackFits[0].FullName).Hash

    # Open processing directly from the capture panel and export the saved stacks.
    $processBtn = Find-UiaElement -Root $mainWin -IdSuffix "timelapseProcessButton"
    Wait-Until { $processBtn.Current.IsEnabled } "Process time-lapse button enabled"
    Invoke-UiaClick $processBtn "Process time-lapse"

    $dlg = Find-TopWindow -ProcessId $proc.Id -TitleContains "Process time-lapse" -OwnerWindow $mainWin -TimeoutMs 10000
    Start-Sleep -Milliseconds 400
    Save-WindowScreenshot $dlg (Join-Path $ScreenshotDir "04_process_timelapse.png")

    $applyBtn = Find-UiaElement -Root $dlg -IdSuffix "resharpenApply"
    $statusLbl = Find-UiaElement -Root $dlg -IdSuffix "resharpenStatus"
    $quality = Find-UiaElement -Root $dlg -IdSuffix "resharpenMp4Quality"
    Select-UiaComboItem -Combo $quality -ItemText "High" -ProcessId $proc.Id
    Invoke-UiaClick $applyBtn "Process time-lapse"
    $donePrompt = Find-TopWindow -ProcessId $proc.Id -TitleContains "Time-lapse ready" -OwnerWindow $dlg -TimeoutMs 25000
    $notNowBtn = Find-UiaElement -Root $donePrompt -Name "Not now" -ControlType ([System.Windows.Automation.ControlType]::Button)
    Invoke-UiaClick $notNowBtn "Not now (sharpened)"
    Wait-Until { $statusLbl.Current.Name -like "Done:*" } "Process time-lapse finished" -TimeoutMs 5000
    Write-Host "  Process time-lapse: $($statusLbl.Current.Name)"
    $reDirs = @(Get-ChildItem -Path $sessionDir -Directory -Filter "sharpened_*")
    Assert-True ($reDirs.Count -eq 1) "Expected 1 sharpened_* output folder"
    Assert-True (Test-Path (Join-Path $reDirs[0].FullName "timelapse.mp4")) "Missing processed timelapse.mp4"

    $firstVideo = Join-Path $reDirs[0].FullName "timelapse.mp4"
    $firstVideoHash = (Get-FileHash $firstVideo).Hash
    Assert-True (Select-String -Path (Join-Path $reDirs[0].FullName "sharpening_profile.json") -Pattern '"mp4Quality": "high"' -Quiet) "MP4 preset was not saved"

    # Open the processed run and rebuild from its saved FITS stacks.
    $browseRun = Find-UiaElement -Root $dlg -IdSuffix "resharpenBrowse"
    Invoke-UiaClick $browseRun "Open session"
    $folderDialog = Find-TopWindow -ProcessId $proc.Id -TitleContains "Open time-lapse session folder" -OwnerWindow $dlg -TimeoutMs 10000
    $folderItem = Find-UiaElement -Root $folderDialog -Name $reDirs[0].Name
    Invoke-UiaClick $folderItem "Select the processed run"
    $selectFolder = Find-UiaElement -Root $folderDialog -Name "Select Folder" -ControlType ([System.Windows.Automation.ControlType]::Button)
    Invoke-UiaClick $selectFolder "Open the processed run"
    $runLabel = Find-UiaElement -Root $dlg -IdSuffix "resharpenSessionLabel"
    Wait-Until { $runLabel.Current.Name -eq $reDirs[0].FullName } "Processed folder opened" -TimeoutMs 5000
    $rebuildChk = Find-UiaElement -Root $dlg -IdSuffix "resharpenRebuildOnly"
    $togglePattern = $rebuildChk.GetCurrentPattern([System.Windows.Automation.TogglePattern]::Pattern)
    Assert-True ($togglePattern.Current.ToggleState -eq [System.Windows.Automation.ToggleState]::On) "Rebuild video only must be selected for processed stacks"
    Start-Sleep -Milliseconds 300
    Invoke-UiaClick $applyBtn "Apply Rebuild video only"
    $donePrompt2 = Find-TopWindow -ProcessId $proc.Id -TitleContains "Time-lapse ready" -OwnerWindow $dlg -TimeoutMs 25000
    $notNowBtn2 = Find-UiaElement -Root $donePrompt2 -Name "Not now" -ControlType ([System.Windows.Automation.ControlType]::Button)
    Invoke-UiaClick $notNowBtn2 "Not now (video only)"
    Wait-Until {
        ($statusLbl.Current.Name -like "Done:*") -and ($statusLbl.Current.Name -match "video_")
    } "Rebuild video only finished into video_* folder" -TimeoutMs 5000
    Write-Host "  Rebuild video only: $($statusLbl.Current.Name)"
    $vidDirs = @(Get-ChildItem -Path $reDirs[0].FullName -Directory -Filter "video_*")
    Assert-True ($vidDirs.Count -eq 1) "Expected 1 non-destructive video_* folder"
    Assert-True (Test-Path (Join-Path $vidDirs[0].FullName "timelapse.mp4")) "Missing rebuilt timelapse.mp4"
    Assert-True (((Get-FileHash $firstVideo).Hash) -eq $firstVideoHash) "Processing run MP4 was overwritten"
    Assert-True (((Get-FileHash $stackFits[0].FullName).Hash) -eq $originalStackHash) "Captured FITS stack was overwritten"

    $closeDlgBtn = Find-UiaElement -Root $dlg -IdSuffix "resharpenClose" -ControlType ([System.Windows.Automation.ControlType]::Button)
    Invoke-UiaClick $closeDlgBtn "Close Process time-lapse"
    Start-Sleep -Milliseconds 300

    Stop-StreamUi "Stop synthetic stream"

    # --- Scenario 4: Real Lunar Recording (Blip Detection + Time-lapse when local test_data/ is present) ---
    $realMoon = Join-Path $RepoRoot "test_data\Moon_221449.avi"
    if ((-not $SkipRealData) -and (Test-Path $realMoon)) {
        Write-Host "`n[4/4] Real Lunar Recording: Blip Injection + Time-lapse ($realMoon)..."
        Select-UiaComboItem -Combo $sourceCombo -ItemText "Recording" -ProcessId $proc.Id

        $openFileBtn = Find-UiaElement -Root $mainWin -IdSuffix "openFileButton"
        Wait-Until { $openFileBtn.Current.IsEnabled } "Open file button enabled"
        Invoke-UiaClick $openFileBtn "Open recording"

        $fileDlg = Find-TopWindow -ProcessId $proc.Id -TitleContains "Open recording" -OwnerWindow $mainWin -TimeoutMs 10000
        Start-Sleep -Milliseconds 300
        # Standard Windows Open dialog File name edit box has AutomationId 1148.
        $fileEdit = Find-UiaElement -Root $fileDlg -IdSuffix "1148" -ControlType ([System.Windows.Automation.ControlType]::Edit) -TimeoutMs 5000
        $valPat = $null
        if ($fileEdit.TryGetCurrentPattern([System.Windows.Automation.ValuePattern]::Pattern, [ref]$valPat)) {
            $valPat.SetValue($realMoon)
        } else {
            throw "File dialog edit box does not support ValuePattern"
        }
        Start-Sleep -Milliseconds 250
        # Press Enter on the native File Open dialog edit box (and fallback to clicking Open button).
        $editHwnd = Get-NearestHwnd $fileEdit
        if ($editHwnd -ne [IntPtr]::Zero) {
            [Win32Msg]::SendReturn($editHwnd)
        } else {
            $openConfirm = Find-UiaElement -Root $fileDlg -IdSuffix "1" -ControlType ([System.Windows.Automation.ControlType]::Button) -TimeoutMs 5000
            $ocHwnd = Get-NearestHwnd $openConfirm
            $ocRect = $openConfirm.Current.BoundingRectangle
            [Win32Msg]::ClickScreenPoint($ocHwnd, [int][Math]::Round($ocRect.X + $ocRect.Width / 2.0), [int][Math]::Round($ocRect.Y + $ocRect.Height / 2.0))
        }

        # Wait until index read finishes (fileLabel stops saying "reading its index").
        $fileLabel = Find-UiaElement -Root $mainWin -IdSuffix "fileLabel"
        Wait-Until {
            ($fileLabel.Current.Name -like "*Moon_221449.avi*") -and ($fileLabel.Current.Name -notlike "*reading its index*")
        } "Recording index loaded" -TimeoutMs 15000
        Write-Host "  Loaded recording: $($fileLabel.Current.Name)"

        # First switch back to the Flashes workspace to monitor the real lunar AVI with an injected bright flash.
        $wsFlashes = Find-UiaElement -Root $mainWin -IdSuffix "workspaceFlashesButton" -TimeoutMs 5000
        Invoke-UiaClick $wsFlashes "Switch to Flashes workspace"
        Start-Sleep -Milliseconds 250
        $speedCombo = Find-UiaElement -Root $mainWin -IdSuffix "speedComboBox"
        Select-UiaComboItem -Combo $speedCombo -ItemText "Real time" -ProcessId $proc.Id
        # The recording has only 8.8 seconds. Played to and fro it does not end before the clip is
        # written, which waits 46 frames, here over 5 seconds, for the faint search (Feature-126).
        $loopBox = Find-UiaElement -Root $mainWin -IdSuffix "loopCheckBox"
        Set-UiaCheckBox $loopBox $true
        Select-UiaComboItem -Combo (Find-UiaElement -Root $mainWin -IdSuffix "loopModeComboBox") -ItemText "Continuous (ping-pong)" -ProcessId $proc.Id
        $null = Start-StreamUi "Start real lunar AVI preview"
        Wait-DetectorAdapted "Real lunar AVI preview"
        Start-MonitoringUi "Start real lunar AVI monitoring"
        Start-Sleep -Milliseconds 400
        # Again: right after the start of Preview the reading can still be that of the last one.
        Wait-DetectorAdapted "Real lunar AVI monitoring"
        Click-ElementAtFraction $previewEl 0.5 0.5
        Wait-Until { $injectBtn.Current.IsEnabled } "Inject blip ready on real lunar AVI"
        $realWatch = Get-ChildItem -LiteralPath (Join-Path $TempOut "events\moon") -Directory -Filter "session-*" | Sort-Object Name | Select-Object -Last 1
        $realClips = Join-Path $realWatch.FullName "clips"
        Invoke-UiaClick $injectBtn "Inject blip on real lunar AVI"
        Wait-Until {
            Get-ChildItem -Path "$realClips\*\event.txt" -File -ErrorAction SilentlyContinue |
                Select-String -Pattern '^contains_test_signal: yes$' -Quiet
        } "Real lunar AVI blip clip written on disk" -TimeoutMs 15000
        Write-Host "  Real lunar AVI blip clip recorded on disk."
        Stop-StreamUi "Stop real lunar AVI monitoring"
        Set-UiaCheckBox $loopBox $false

        # Feature-52: Preview comes first everywhere, even for recordings. Start Preview in
        # Real time, launch Time-lapse from the toolbar, then switch Speed to Fast.
        $wsTimelapse = Find-UiaElement -Root $mainWin -IdSuffix "workspaceTimelapseButton" -TimeoutMs 5000
        Invoke-UiaClick $wsTimelapse "Switch to Time-lapse mode"
        Start-Sleep -Milliseconds 250
        $tlPreset = Find-UiaElement -Root $mainWin -IdSuffix "timelapsePreset"
        Select-UiaComboItem -Combo $tlPreset -ItemText "Moon" -ProcessId $proc.Id
        # Feature-96: tiles inside each burst. This run is far too fast for them on a slow PC;
        # either way the log must say what every burst used.
        Set-UiaCheckBox (Find-UiaElement -Root $mainWin -IdSuffix "timelapseAlignTiles") $true
        $null = Start-StreamUi "Start real lunar AVI preview for time-lapse"
        $toolbarTlBtn = Find-UiaElement -Root $mainWin -IdSuffix "toolbarTimelapseButton" -TimeoutMs 5000
        Wait-Until { $toolbarTlBtn.Current.IsEnabled } "Toolbar Start time-lapse enabled in Preview" -TimeoutMs 5000
        Invoke-UiaClick $toolbarTlBtn "Start real lunar time-lapse from toolbar"
        Select-UiaComboItem -Combo $speedCombo -ItemText "Fast" -ProcessId $proc.Id
        Wait-Until {
            @(Get-ChildItem -Path $tlRoot -Directory).Count -ge 2
        } "Second (real lunar) session directory created" -TimeoutMs 15000
        Wait-Until {
            ($tlTiming.Current.Name -like "Finished (*") -or ($tlStats.Current.Name -match "Stacks:\s*[2-9]")
        } "Real lunar time-lapse produced stacks" -TimeoutMs 45000
        Write-Host "  Real lunar telemetry: $($tlStats.Current.Name)"
        Save-WindowScreenshot $mainWin (Join-Path $ScreenshotDir "05_real_moon_timelapse.png")

        if ($tlStartBtn.Current.IsEnabled -and ($tlStartBtn.Current.Name -like "*Stop*")) {
            Invoke-UiaClick $tlStartBtn "Stop real lunar time-lapse"
        }
        Wait-Until {
            ($tlTiming.Current.Name -like "Finished (*") -and ($tlStartBtn.Current.Name -like "*Start*")
        } "Real lunar time-lapse finalized" -TimeoutMs 30000
        Write-Host "  Real lunar completed: $($tlTiming.Current.Name)"

        $sessions2 = @(Get-ChildItem -Path $tlRoot -Directory | Sort-Object Name)
        Assert-True ($sessions2.Count -eq 2) "Expected 2 session directories after real lunar run, found $($sessions2.Count)"
        $realSession = $sessions2[1].FullName
        Assert-True (!(Test-Path (Join-Path $realSession "timelapse.mp4"))) "Lunar capture built a video before processing"
        $realFits = @(Get-ChildItem (Join-Path $realSession "stacks") -Filter "*.fits")
        Assert-True ($realFits.Count -ge 1) "Expected >=1 real lunar FITS stack"

        $stopBtn = $null
        try { $stopBtn = Find-UiaElement -Root $mainWin -IdSuffix "stopButton" -TimeoutMs 500 } catch {}
        if ($stopBtn -and $stopBtn.Current.IsEnabled) {
            Invoke-UiaClick $stopBtn "Stop real lunar stream"
        }

        # Feature-96: process the real stacks with tile alignment, with one point fewer and an undo.
        Wait-Until { $processBtn.Current.IsEnabled } "Process time-lapse button enabled for the Moon run"
        Invoke-UiaClick $processBtn "Process the real lunar time-lapse"
        $moonDlg = Find-TopWindow -ProcessId $proc.Id -TitleContains "Process time-lapse" -OwnerWindow $mainWin -TimeoutMs 10000
        $realign = Find-UiaElement -Root $moonDlg -IdSuffix "resharpenRealignMode"
        Select-UiaComboItem -Combo $realign -ItemText "Multi-point (tile alignment)" -ProcessId $proc.Id
        $editPoints = Find-UiaElement -Root $moonDlg -IdSuffix "resharpenEditPoints"
        $undoPoints = Find-UiaElement -Root $moonDlg -IdSuffix "resharpenUndoPoints"
        Wait-Until { $editPoints.Current.IsEnabled } "Edit points enabled for tile alignment"
        Invoke-UiaClick $editPoints "Edit points"
        Click-ElementAtFraction (Find-UiaElement -Root $moonDlg -IdSuffix "resharpenBefore") 0.5 0.5
        Wait-Until { $undoPoints.Current.IsEnabled } "A click on Before changed the points"
        Save-WindowScreenshot $moonDlg (Join-Path $ScreenshotDir "06_tile_alignment_points.png")
        Invoke-UiaClick $undoPoints "Undo the point"
        # Feature-120: the picture without the points. The run below uses them all the same.
        $showPoints = Find-UiaElement -Root $moonDlg -IdSuffix "resharpenShowPoints"
        $shown = $showPoints.GetCurrentPattern([System.Windows.Automation.TogglePattern]::Pattern)
        Assert-True ($shown.Current.ToggleState -eq [System.Windows.Automation.ToggleState]::On) "The alignment points are not shown from the start"
        $shown.Toggle()
        Wait-Until { $shown.Current.ToggleState -eq [System.Windows.Automation.ToggleState]::Off } "The alignment points are hidden"
        Start-Sleep -Milliseconds 500
        Save-WindowScreenshot $moonDlg (Join-Path $ScreenshotDir "06_tile_alignment_without_points.png")
        Invoke-UiaClick (Find-UiaElement -Root $moonDlg -IdSuffix "resharpenApply") "Process with tile alignment"
        $moonDone = Find-TopWindow -ProcessId $proc.Id -TitleContains "Time-lapse ready" -OwnerWindow $moonDlg -TimeoutMs 60000
        Invoke-UiaClick (Find-UiaElement -Root $moonDone -Name "Not now" -ControlType ([System.Windows.Automation.ControlType]::Button)) "Not now (tiles)"
        $tileRun = @(Get-ChildItem -Path $realSession -Directory -Filter "realigned_*")
        Assert-True ($tileRun.Count -eq 1) "Expected 1 realigned_* folder"
        $moonReport = Get-Content (Join-Path $tileRun[0].FullName "report.html") -Raw
        Assert-True ($moonReport -match "First and last picture" -and $moonReport -match "data:image/jpeg") "The report of the Moon time-lapse shows its first and last picture"
        Assert-True ((Find-UiaElement -Root $moonDlg -IdSuffix "resharpenOpenReport").Current.IsEnabled) "Open report is enabled after processing"
        $record = Get-Content (Join-Path $tileRun[0].FullName "processing.json") -Raw | ConvertFrom-Json
        Assert-True ($record.alignment.mode -eq "tiles") "processing.json does not name tile alignment"
        Assert-True ($record.stacks.Count -eq $realFits.Count) "processing.json does not list every stack"
        $aligned = @($record.stacks | Where-Object { $_.pointsUsed -ge 3 })
        Assert-True ($aligned.Count -ge $realFits.Count - 1) "Tiles aligned only $($aligned.Count) of $($realFits.Count) real stacks"
        Write-Host "  Tile alignment: $($aligned.Count) stacks aligned to $($record.referenceFile)"
        $burstLog = Get-ChildItem -Path $tlRoot -Directory | Sort-Object Name | Select-Object -Last 1 |
            ForEach-Object { Get-Content -LiteralPath (Join-Path $_.FullName "timelapse.txt") }
        Assert-True ($burstLog -contains "burst_alignment: tiles") "Tiles in each burst are recorded"
        $burstLines = @($burstLog | Where-Object { $_ -like "stack: *" })
        $told = @($burstLines | Where-Object { $_ -match 'burst_alignment="tiles" burst_points=|burst_alignment="single shift" tiles_not_used="' })
        Assert-True ($burstLines.Count -gt 0 -and $told.Count -eq $burstLines.Count) "Every stack says how its burst was aligned"
        Write-Host "  Bursts with tiles: $(@($burstLines | Where-Object { $_ -match 'burst_alignment="tiles"' }).Count) of $($burstLines.Count)"
        Invoke-UiaClick (Find-UiaElement -Root $moonDlg -IdSuffix "resharpenClose" -ControlType ([System.Windows.Automation.ControlType]::Button)) "Close the Moon processing"
        Start-Sleep -Milliseconds 300
    } else {
        Write-Host "`n[2/2] Skipped real-recording scenario (test_data\Moon_221449.avi not present or -SkipRealData)."
    }

    # --- Feature-98: Watch together, with the simulated stations of the Test Lab on this PC only ---
    Write-Host "`n[+] Watch together: join the demo group, bright + faint flash, My Station highlights and history..."
    Invoke-UiaClick (Find-UiaElement -Root $mainWin -IdSuffix "workspaceFlashesButton" -TimeoutMs 5000) "Flashes mode"
    Invoke-UiaClick (Find-UiaElement -Root $mainWin -IdSuffix "watchTogetherButton" -TimeoutMs 5000) "Open Watch together"
    $experimental = Find-TopWindow -ProcessId $proc.Id -TitleContains "Watch together is experimental" -OwnerWindow $mainWin
    Save-WindowScreenshot $experimental (Join-Path $ScreenshotDir "06a_watch_together_warning.png")
    Invoke-UiaClick (Find-UiaElement -Root $experimental -Name "Continue" -TimeoutMs 5000) "Continue past the warning"
    $collabWin = Find-TopWindow -ProcessId $proc.Id -TitleContains "Watch Lunar Flashes Together" -OwnerWindow $mainWin
    function Get-Collab([string]$Id, [int]$TimeoutMs = 5000) { return Find-UiaElement -Root $collabWin -IdSuffix $Id -TimeoutMs $TimeoutMs }
    # The rows of a list or table that begin with a text, in the order shown.
    function Get-CollabRows([string]$Id, [string]$Pattern) {
        $table = Get-Collab $Id
        $all = $table.FindAll([System.Windows.Automation.TreeScope]::Descendants, [System.Windows.Automation.Condition]::TrueCondition)
        return @($all | ForEach-Object { try { $_.Current.Name } catch {} } | Where-Object { $_ -match $Pattern })
    }
    Select-DockTab $collabWin "Test Lab"
    Invoke-UiaClick (Get-Collab "collabLaunchDemoBtn") "Launch the simulated stations"
    Select-DockTab $collabWin "Server (Host)"
    Wait-Until { @(Get-CollabRows "collabHostRosterTable" "^\S Online$").Count -ge 6 } "Six simulated stations online" -TimeoutMs 30000
    function Get-CollabCells([string]$Id) {
        $cellCond = New-Object System.Windows.Automation.PropertyCondition(
            [System.Windows.Automation.AutomationElement]::ControlTypeProperty, [System.Windows.Automation.ControlType]::DataItem)
        return @((Get-Collab $Id).FindAll([System.Windows.Automation.TreeScope]::Descendants, $cellCond))
    }
    function Join-HostedGroup {
        Select-DockTab $collabWin "Server (Host)"
        Invoke-UiaClick (Get-Collab "collabGenerateInviteBtn") "Generate an invite"
        $useInvite = Get-Collab "collabUseInviteBtn"
        Start-Sleep -Milliseconds 800
        Invoke-UiaClick $useInvite "Use the invite in the Client tab"
        Invoke-UiaClick (Get-Collab "collabClientJoinBtn") "Join the group"
        Select-DockTab $collabWin "Server (Host)"
        # Qt does not show the buttons inside a table cell to UI Automation. Approve is the left one in the last cell.
        Wait-Until { (Get-CollabCells "collabPendingJoinsTable").Count -eq 6 } "This station asks to join" -TimeoutMs 15000
        Click-ElementAtFraction (Get-CollabCells "collabPendingJoinsTable")[5] 0.25 0.5
        Select-DockTab $collabWin "My Station"
    }
    Join-HostedGroup
    $stationStatus = Get-Collab "collabStationStatus"
    Wait-Until { $stationStatus.Current.Name -like "Cannot check partners' flashes: Moon Flashes monitoring is not running*" } "My Station says why it cannot check" -TimeoutMs 15000

    Select-DockTab $collabWin "Test Lab"
    Invoke-UiaClick (Get-Collab "collabTriggerBrightBtn") "Bright flash"
    Select-DockTab $collabWin "My Station"
    Wait-Until { @(Get-CollabRows "collabHighlights" "^EV-\d+ .* confirmed by \d sites").Count -ge 1 } "Highlight of the bright flash" -TimeoutMs 20000
    Select-DockTab $collabWin "Test Lab"
    Invoke-UiaClick (Get-Collab "collabTriggerFaintBtn") "Faint flash"
    Select-DockTab $collabWin "My Station"
    Wait-Until { @(Get-CollabRows "collabHighlights" "^EV-\d+ ").Count -ge 2 } "Highlight of the faint flash" -TimeoutMs 25000
    Get-CollabRows "collabHighlights" "^EV-\d+ " | ForEach-Object { Write-Host "  Highlight: $_" }
    $historyFilter = Get-Collab "collabHistoryFilter"
    Select-UiaComboItem -Combo $historyFilter -ItemText "Highlights" -ProcessId $proc.Id
    Wait-Until { @(Get-CollabRows "collabHistory" "^EV-\d+ ").Count -ge 2 } "The history shows the highlights" -TimeoutMs 5000
    Select-UiaComboItem -Combo $historyFilter -ItemText "Checks" -ProcessId $proc.Id
    Wait-Until { @(Get-CollabRows "collabHistory" "^Not checked: Moon Flashes monitoring is not running").Count -ge 2 } "The history says why nothing was checked" -TimeoutMs 5000
    Select-UiaComboItem -Combo $historyFilter -ItemText "All" -ProcessId $proc.Id
    Save-WindowScreenshot $collabWin (Join-Path $ScreenshotDir "06_watch_together_my_station.png")

    Select-DockTab $collabWin "Client"
    Invoke-UiaClick (Get-Collab "collabClientDisconnectBtn") "Leave the group"
    Wait-Until { (Get-Collab "collabClientJoinBtn").Current.IsEnabled } "The watch has ended" -TimeoutMs 30000
    Assert-True (@(Get-ChildItem -Path (Join-Path $TempOut "collab\client") -Filter "client_report.html" -Recurse).Count -eq 1) "Expected one report of the group watch"

    # Again in the group, now with Monitoring. Test flashes stay on this PC.
    Write-Host "  Join again, monitor in the group, remove a station, Close Group..."
    Select-UiaComboItem -Combo $sourceCombo -ItemText "Synthetic" -ProcessId $proc.Id
    $null = Start-StreamUi "Start synthetic Moon preview for the group watch"
    Wait-DetectorAdapted "Preview for the group watch"
    Join-HostedGroup
    Start-MonitoringUi "Monitoring in the group"
    Wait-Until { (Get-Collab "collabStationStatus").Current.Name -match "^Cannot check partners' flashes: .*lunar coordinates" } "My Station asks for the lunar coordinates" -TimeoutMs 15000
    $groupNight = (Get-ChildItem -LiteralPath (Join-Path $TempOut "events\moon") -Directory -Filter "session-*" | Sort-Object Name | Select-Object -Last 1).FullName
    Click-ElementAtFraction $previewEl 0.5 0.5
    Wait-Until { $injectBtn.Current.IsEnabled } "Inject blip ready in the group"
    Start-Sleep -Milliseconds 700
    Invoke-UiaClick $injectBtn "Inject a test flash in the group"
    Wait-Until { @(Get-ChildItem -Path "$groupNight\clips\*\event.txt" -File -ErrorAction SilentlyContinue).Count -ge 1 } "Clip of the test flash" -TimeoutMs 15000

    # Revoke is the only button in the last of the seven cells of a row.
    Select-DockTab $collabWin "Server (Host)"
    $roster = Get-CollabCells "collabHostRosterTable"
    $removed = $roster[0].Current.Name
    Click-ElementAtFraction $roster[6] 0.5 0.5
    Wait-Until {
        $names = @(Get-CollabCells "collabHostRosterTable" | ForEach-Object { $_.Current.Name })
        $names.Count -gt 0 -and $names -notcontains $removed
    } "The host has removed $removed" -TimeoutMs 10000
    Write-Host "  Removed by the host: $removed"

    Invoke-UiaClick (Get-Collab "collabHostCloseGroupBtn") "Close Group"
    Wait-Until { (Get-Collab "collabHostReportBtn").Current.IsEnabled } "The group report can be opened" -TimeoutMs 60000
    Assert-True (@(Get-ChildItem -Path (Join-Path $TempOut "collab") -Filter "group_report.html" -Recurse).Count -eq 1) "Expected one group report"
    Save-WindowScreenshot $collabWin (Join-Path $ScreenshotDir "07_watch_together_closed_group.png")
    Select-DockTab $collabWin "Client"
    Wait-Until { (Get-Collab "collabClientReportBtn").Current.IsEnabled } "This station's report can be opened" -TimeoutMs 30000
    $watches = @(Get-ChildItem -Path (Join-Path $TempOut "collab\client") -Filter "client_report.html" -Recurse | Sort-Object LastWriteTime)
    Assert-True ($watches.Count -eq 2) "Expected a report for each of the two group watches, found $($watches.Count)"
    $watchLog = Get-Content -LiteralPath (Join-Path $watches[-1].DirectoryName "client_session.jsonl") -Raw
    Assert-True ($watchLog -notmatch "local_report_made|local_notice_accepted") "A test flash was told to the group"
    Stop-StreamUi "Stop Monitoring after the group watch"
    Wait-Until { (Get-Content -LiteralPath "$groupNight\report.html" -Raw -ErrorAction SilentlyContinue) -match "<section id='collab'>" } "The nightly report has the group's section" -TimeoutMs 30000
    Select-DockTab $collabWin "Server (Host)"
    Invoke-UiaClick (Get-Collab "collabHostStopBtn") "Stop the server"
    Wait-Until { (Get-Collab "collabHostStartBtn").Current.IsEnabled } "The server has stopped" -TimeoutMs 30000
    $collabPat = $null
    if ($collabWin.TryGetCurrentPattern([System.Windows.Automation.WindowPattern]::Pattern, [ref]$collabPat)) { $collabPat.Close() }

    # --- Feature-118 and 119: the observer's agent, with the simulated camera ---
    Write-Host "`n[+] Ask my agent: warning, copied text, live commands from SeleneWatchCli, a trial, Stop agent..."
    Select-UiaComboItem -Combo $sourceCombo -ItemText "Simulated camera" -ProcessId $proc.Id
    Invoke-UiaClick (Find-UiaElement -Root $mainWin -IdSuffix "askMyAgentButton" -TimeoutMs 5000) "Ask my agent"
    $agentWarning = Find-TopWindow -ProcessId $proc.Id -TitleContains "Ask my agent is experimental" -OwnerWindow $mainWin
    Save-WindowScreenshot $agentWarning (Join-Path $ScreenshotDir "07a_agent_warning.png")
    Invoke-UiaClick (Find-UiaElement -Root $agentWarning -Name "Continue" -TimeoutMs 5000) "Continue past the agent warning"
    $agentWin = Find-TopWindow -ProcessId $proc.Id -TitleContains "Ask my agent (experimental)" -OwnerWindow $mainWin
    $clipboardBefore = Get-Clipboard -Raw
    try {
        Invoke-UiaClick (Find-UiaElement -Root $agentWin -IdSuffix "agentSetupCopy" -TimeoutMs 5000) "Copy prompt and let the agent in"
        Start-Sleep -Milliseconds 500
        $agentText = Get-Clipboard -Raw
    } finally {
        if ($clipboardBefore) { Set-Clipboard -Value $clipboardBefore } else { Set-Clipboard -Value " " }
    }
    Assert-True ($agentText -match '"([^"]+SeleneWatchCli\.exe)" live --code ([0-9a-z]+) help') "The copied text has no command with a code"
    $agentCli = $Matches[1]
    $agentCode = $Matches[2]
    # What an agent does: one command, one JSON answer. A long one is waited for.
    function Ask-Window([string[]]$Words, [switch]$Refused) {
        $answer = (& $agentCli live --code $agentCode @Words | Out-String) | ConvertFrom-Json
        if ($answer.PSObject.Properties["stillRunning"]) { $answer = (& $agentCli live --code $agentCode wait | Out-String) | ConvertFrom-Json }
        $problem = if ($answer.PSObject.Properties["problem"]) { $answer.problem } else { "" }
        Assert-True ($answer.ok -ne [bool]$Refused) "live $($Words -join ' '): $problem"
        return $answer
    }
    $null = Ask-Window @("preview")
    $null = Ask-Window @("camera", "--exposure-ms", "30", "--gain", "75")
    $null = Ask-Window @("camera", "--exposure-ms", "999999") -Refused
    $agentLook = Ask-Window @("look")
    Assert-True (Test-Path $agentLook.picture) "The agent's picture was not saved"
    $eventsBeforeTrial = @(Get-ChildItem -Path $moonEventsDir -Directory).Count
    # The crescent is burnt out with this exposure, so no flash can be tried there.
    $onCrescent = Ask-Window @("trial", "--seconds", "20", "--test-flashes", "3", "--test-area", "1100,400,150,200") -Refused
    Assert-True ($onCrescent.problem -like "*burnt out*") "Test flashes on the crescent: $($onCrescent.problem)"
    $trial = Ask-Window @("trial", "--seconds", "20", "--test-flashes", "3", "--test-area", "250,300,400,300")
    Write-Host "  Trial: $($trial.testFlashes.found) of $($trial.testFlashes.drawn) test flashes found, $($trial.triggersNotFromTestFlashes) other triggers, $($trial.framesLost) frames lost"
    # They have 15, 7 and 33 times the noise. The first and the last are plain at K 6.
    Assert-True ($trial.testFlashes.drawn -eq 3 -and $trial.testFlashes.found -ge 2) "The trial did not find its test flashes"
    Assert-True (Test-Path $trial.report) "The trial has no report"
    Assert-True (@(Get-ChildItem -Path $moonEventsDir -Directory).Count -eq $eventsBeforeTrial) "A trial must not be saved among the watches"
    Save-WindowScreenshot $mainWin (Join-Path $ScreenshotDir "07_agent_main_window.png")
    Save-WindowScreenshot $agentWin (Join-Path $ScreenshotDir "07b_agent_changes.png")
    Invoke-UiaClick (Find-UiaElement -Root $agentWin -IdSuffix "agentStop" -TimeoutMs 5000) "Stop agent"
    $agentState = Find-UiaElement -Root $agentWin -IdSuffix "agentState" -TimeoutMs 5000
    Wait-Until { $agentState.Current.Name -notlike "Agent*connect*" } "The way in is closed"
    $null = Ask-Window @("status") -Refused
    Stop-StreamUi "Stop the simulated camera"

    # Close MainWindow cleanly.
    $winPat = $null
    if ($mainWin.TryGetCurrentPattern([System.Windows.Automation.WindowPattern]::Pattern, [ref]$winPat)) {
        $winPat.Close()
    }
    if (-not $proc.WaitForExit(8000)) {
        throw "SeleneWatch.exe did not exit cleanly within 8 seconds after Close"
    }
    Assert-True ($proc.ExitCode -eq 0) "SeleneWatch.exe exited with non-zero code $($proc.ExitCode)"

    Write-Host "`n=== GUI E2E TEST PASSED ===" -ForegroundColor Green
    Write-Host "Screenshots saved to: $ScreenshotDir"
}
finally {
    if ($proc -and -not $proc.HasExited) {
        try { $proc.Kill() } catch {}
    }
    if (Test-Path $RegBase) {
        Remove-Item -Path $RegBase -Recurse -Force -ErrorAction SilentlyContinue
    }
    if ((-not $KeepOutput) -and (Test-Path $TempOut)) {
        Remove-Item -Path $TempOut -Recurse -Force -ErrorAction SilentlyContinue
    }
}
