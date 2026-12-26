[CmdletBinding()]
param(
    [string]$Sashbar,
    [int]$Rounds = 3,
    [int]$SettleSeconds = 30,
    [int]$IdleSeconds = 30,
    [int]$ActiveSeconds = 15,
    [string[]]$Only,
    [string]$Report,
    [string]$Page,
    [string]$DataFolder,
    [switch]$AllowPhysical
)

$ErrorActionPreference = 'Stop'
Set-StrictMode -Version 2
$invariant = [Globalization.CultureInfo]::InvariantCulture
if (-not $Page) { $Page = Join-Path $PSScriptRoot '..\docs\RESOURCE-USAGE.md' }
if (-not $DataFolder) { $DataFolder = Join-Path $PSScriptRoot '..\docs\resource-usage' }
$sashbarOriginals = 'HKCU:\Software\Sashbar\Original'
$recovery = Join-Path "$env:LOCALAPPDATA" 'Sashbar-measure\original-settings.json'
$advanced = 'HKCU:\Software\Microsoft\Windows\CurrentVersion\Explorer\Advanced'
$settingNames = 'TaskbarLocation', 'TaskbarGlomLevel', 'MMTaskbarGlomLevel', 'MMTaskbarMode', 'TaskbarAl', 'ShowSecondsInSystemClock', 'MMTaskbarEnabled'
$stockSettings = @{ TaskbarLocation = 3; TaskbarGlomLevel = 0; MMTaskbarGlomLevel = 0; MMTaskbarMode = 0; TaskbarAl = 1; ShowSecondsInSystemClock = 0; MMTaskbarEnabled = 1 }
$phases = 'idle', 'mouse', 'windows'

function New-Scenario($name, $base, $windows = @{}, $config = $null, [switch]$NeedsSecondDisplay) {
    [pscustomobject]@{ Name = $name; Base = $base; Windows = $windows; Config = $config; NeedsSecondDisplay = [bool]$NeedsSecondDisplay }
}

function Get-Scenarios($primary, $other) {
    $bottom = 'Windows alone, taskbar at the bottom'
    $side = 'Windows alone, taskbar on the left'
    $left = @{ TaskbarLocation = 0 }
    $otherLeft = @{ monitors = @(@{ id = $other; edge = 'left' }) }
    function New-SeeThrough($strength, $solid) {
        @{ monitors = @(foreach ($id in $primary, $other) { if ($id) { @{ id = $id; seeThrough = $strength; solidWhenMaximised = $solid } } }) }
    }
    New-Scenario $bottom $bottom
    New-Scenario $side $side $left
    New-Scenario 'Main display never combines (Windows setting)' $bottom @{ TaskbarGlomLevel = 2 }
    New-Scenario 'All other displays never combine (Windows setting)' $bottom @{ MMTaskbarGlomLevel = 2 } -NeedsSecondDisplay
    New-Scenario 'Windows shown only where open (Windows setting)' $bottom @{ MMTaskbarMode = 2 } -NeedsSecondDisplay
    New-Scenario 'Icons aligned left (Windows setting)' $bottom @{ TaskbarAl = 0 }
    New-Scenario 'Clock seconds (Windows setting)' $bottom @{ ShowSecondsInSystemClock = 1 }
    New-Scenario 'Sashbar running, everything off' $bottom @{} @{}
    New-Scenario 'Other display on the left' $bottom @{} $otherLeft -NeedsSecondDisplay
    New-Scenario 'Other display on the left and width 100' $bottom @{} @{ monitors = @(@{ id = $other; edge = 'left'; sideBarWidth = 100 }) } -NeedsSecondDisplay
    New-Scenario 'Side taskbar width 100' $side $left @{ monitors = @(@{ id = $primary; sideBarWidth = 100 }) }
    New-Scenario 'Other display never combines' $bottom @{} @{ monitors = @(@{ id = $other; combine = 'never' }) } -NeedsSecondDisplay
    New-Scenario 'See-through 50%' $bottom @{} (New-SeeThrough 50 $false)
    New-Scenario 'Fully see-through' $bottom @{} (New-SeeThrough 100 $false)
    New-Scenario 'See-through 50%, solid behind a maximised window' $bottom @{} (New-SeeThrough 50 $true)
    New-Scenario 'Fit to items' $bottom @{} @{ monitors = @(foreach ($id in $primary, $other) { if ($id) { @{ id = $id; fit = $true } } }) }
    New-Scenario 'Other display icons left, Search, Task View and Widgets hidden' $bottom @{} @{ monitors = @(@{ id = $other; alignment = 'left'; hideSearch = $true; hideTaskView = $true; hideWidgets = $true }) } -NeedsSecondDisplay
    New-Scenario 'Auto-hide at the bottom (Windows setting)' $bottom @{ AutoHide = 1 }
    New-Scenario 'Auto-hide on the left' $side $left @{ autoHide = $true }
    New-Scenario 'Compact clock' $side $left @{ extras = @{ compactClock = $true } }
    New-Scenario 'Weekday in the clock' $bottom @{} @{ extras = @{ weekday = $true } }
    New-Scenario 'Custom date format' $bottom @{} @{ extras = @{ dateFormat = 'ddd d MMM' } }
    New-Scenario 'Tighter tray icons' $bottom @{} @{ extras = @{ tighterTray = $true } }
    New-Scenario 'Hide the Start button' $bottom @{} @{ extras = @{ hideStart = $true } }
    New-Scenario 'Scroll to change volume' $bottom @{} @{ mouse = @{ scrollVolume = $true } }
    New-Scenario 'Middle-click to close' $bottom @{} @{ mouse = @{ middleClickClose = $true } }
    New-Scenario 'Click to cycle grouped windows' $bottom @{} @{ mouse = @{ cycleGroup = $true } }
    New-Scenario 'Scroll to switch windows' $bottom @{} @{ mouse = @{ scrollSwitch = $true } }
    New-Scenario 'Double-click to show desktop' $bottom @{} @{ mouse = @{ doubleClick = 'showDesktop' } }
}

function Get-Median($values) {
    $sorted = @($values | Where-Object { $null -ne $_ -and "$_" -ne '' } | ForEach-Object { [double]::Parse("$_", $invariant) } | Sort-Object)
    if (-not $sorted.Count) { return $null }
    $middle = [int][math]::Floor($sorted.Count / 2)
    if ($sorted.Count % 2) { return $sorted[$middle] }
    ($sorted[$middle - 1] + $sorted[$middle]) / 2
}

function Format-Value($value, $format = '0.0') {
    if ($null -eq $value) { return 'n/a' }
    ([double]$value).ToString($format, $invariant)
}

function Write-Page([string]$csv) {
    $rows = @(Import-Csv $csv)
    $about = Get-Content ([IO.Path]::ChangeExtension($csv, '.json')) -Raw | ConvertFrom-Json
    $names = @($rows | ForEach-Object scenario | Select-Object -Unique)
    $medians = @{}
    foreach ($group in $rows | Group-Object scenario, phase) {
        $first = $group.Group[0]
        $entry = @{ base = $first.base; state = $first.state }
        foreach ($column in 'sashbarMB', 'sashbarCpu', 'sashbarGpu', 'explorerMB', 'explorerCpu', 'explorerGpu', 'dwmCpu', 'dwmGpu') {
            $entry[$column] = Get-Median ($group.Group | ForEach-Object $column)
        }
        $medians["$($first.scenario)|$($first.phase)"] = $entry
    }
    $hasGpu = [bool]($rows | Where-Object { $_.dwmGpu -ne '' -or $_.explorerGpu -ne '' })
    $spreads = foreach ($group in $rows | Where-Object { $_.scenario -eq $_.base -and $_.phase -eq 'idle' } | Group-Object scenario) {
        $values = @($group.Group | ForEach-Object { [double]::Parse($_.explorerMB, $invariant) } | Measure-Object -Minimum -Maximum)
        $values[0].Maximum - $values[0].Minimum
    }
    $noise = ($spreads | Measure-Object -Maximum).Maximum

    $lines = [Collections.Generic.List[string]]::new()
    $lines.Add('# Resource usage')
    $lines.Add('')
    $lines.Add("What Sashbar $($about.version) costs with each setting turned on by itself. These figures are measured again for every release.")
    $lines.Add('')
    $lines.Add("- Measured $($about.date) on $($about.machine)")
    $lines.Add("- Windows build $($about.windows)")
    $lines.Add("- Displays: $($about.displays)")
    $lines.Add("- Graphics: $($about.graphics), $($about.cores) logical processors")
    $lines.Add("- Median of $($about.rounds) rounds, each after restarting Explorer and waiting $($about.settleSeconds) seconds")
    $lines.Add("- [Raw figures](resource-usage/$([IO.Path]::GetFileName($csv)))")
    $lines.Add('')
    $lines.Add('## Reading the tables')
    $lines.Add('')
    $lines.Add('- **Sashbar** is its own process. **Explorer** is the Windows process that draws the taskbar, where part of Sashbar also runs.')
    $lines.Add('- Memory is private memory in MB. **Explorer change** compares with Windows alone, with the taskbar on the same edge.')
    $lines.Add("- Explorer's memory varies between runs. With nothing changed it varied by $(Format-Value $noise) MB here, so a difference of that size or smaller may be chance.")
    $lines.Add('- CPU is the share of one processor core. **DWM** is the Windows process that puts windows on screen.')
    if ($hasGpu) {
        $lines.Add('- GPU is how busy each process kept its busiest graphics engine. It covers everything that process draws, including the work of Windows itself, so compare each row with its baseline.')
        if ($about.virtual) {
            $lines.Add("- The graphics here were virtual ($($about.graphics)). The GPU figures describe this virtual machine only.")
        }
    } else {
        $lines.Add('- GPU use is left out because Windows reports no graphics counters on this machine.')
    }
    if ($about.virtual) {
        $lines.Add('- This was a virtual machine. A real PC has not been measured.')
    }
    $lines.Add('- Each row uses one example value, and some rows combine two settings, as their names say. For the mouse shortcuts only pointer movement along the main taskbar is measured, not the clicks and scrolls that run them.')
    $lines.Add('- Text in brackets says what the screen was doing during that measurement. Auto-hide rows are compared with a taskbar that is always shown.')
    $lines.Add('- Not measured: starting at sign-in.')
    foreach ($skip in @($about.skipped)) {
        if ($skip) { $lines.Add("- Not measured on this machine: $skip") }
    }

    $titles = @{ idle = 'Idle'; mouse = 'While the mouse moves along the taskbar'; windows = 'While windows open and close' }
    foreach ($phase in $phases) {
        $lines.Add('')
        $lines.Add("## $($titles[$phase])")
        $lines.Add('')
        $header = '| Setting | Sashbar MB | Sashbar CPU % | Explorer change MB | Explorer CPU % | DWM CPU % |'
        $rule = '| --- | --- | --- | --- | --- | --- |'
        if ($hasGpu) { $header += ' GPU % (Sashbar, Explorer, DWM) |'; $rule += ' --- |' }
        $lines.Add($header)
        $lines.Add($rule)
        foreach ($name in $names) {
            $entry = $medians["$name|$phase"]
            if (-not $entry) { continue }
            $base = $medians["$($entry.base)|$phase"]
            $change = 'n/a'
            if ($name -eq $entry.base) {
                $change = "baseline ($(Format-Value $entry.explorerMB))"
            } elseif ($base) {
                $change = Format-Value ($entry.explorerMB - $base.explorerMB) '+0.0;-0.0;0.0'
            }
            $sashbarMB = '-'
            $sashbarCpu = '-'
            if ($null -ne $entry.sashbarMB) {
                $sashbarMB = Format-Value $entry.sashbarMB
                $sashbarCpu = Format-Value $entry.sashbarCpu '0.00'
            }
            $label = $name
            if ($entry.state) { $label = "$name ($($entry.state))" }
            $line = "| $label | $sashbarMB | $sashbarCpu | $change | $(Format-Value $entry.explorerCpu '0.00') | $(Format-Value $entry.dwmCpu '0.00') |"
            if ($hasGpu) {
                $line += " $(Format-Value $entry.sashbarGpu), $(Format-Value $entry.explorerGpu), $(Format-Value $entry.dwmGpu) |"
            }
            $lines.Add($line)
        }
    }
    $lines.Add('')
    $lines.Add('## Repeating the measurement')
    $lines.Add('')
    $lines.Add('See [releasing](DEVELOPMENT.md#release).')
    [IO.File]::WriteAllText($Page, ($lines -join "`n") + "`n", [Text.UTF8Encoding]::new($false))
    Write-Host "Wrote $Page"
}

if ($Report) {
    Write-Page (Resolve-Path $Report).Path
    return
}

$computer = Get-CimInstance Win32_ComputerSystem
$virtual = "$($computer.Manufacturer) $($computer.Model)" -match 'Virtual|VMware|QEMU|KVM|Xen|innotek'
if (-not $virtual -and -not $AllowPhysical) {
    throw 'This changes taskbar settings and restarts Explorer. Run it in a virtual machine, or pass -AllowPhysical.'
}
if (-not $Sashbar) {
    $installed = Get-ItemProperty 'HKCU:\Software\Microsoft\Windows\CurrentVersion\Uninstall\{6E0B0D5C-3C0E-4B0C-9C57-5A7E8B1D2F46}_is1' -ErrorAction SilentlyContinue
    if ($installed) { $Sashbar = Join-Path $installed.InstallLocation 'sashbar.exe' }
    else { $Sashbar = "$env:LOCALAPPDATA\Programs\Sashbar\sashbar.exe" }
}
if (-not (Test-Path $Sashbar)) { throw "Sashbar was not found at $Sashbar" }
$Sashbar = (Resolve-Path $Sashbar).Path

Add-Type -AssemblyName System.Windows.Forms
Add-Type -TypeDefinition @'
using System;
using System.Runtime.InteropServices;
public static class Native {
    [StructLayout(LayoutKind.Sequential)] public struct Rect { public int Left, Top, Right, Bottom; }
    [StructLayout(LayoutKind.Sequential)] public struct BarData { public uint Size; public IntPtr Window; public uint Message, Edge; public Rect Bounds; public IntPtr Param; }
    [DllImport("shell32.dll")] public static extern UIntPtr SHAppBarMessage(uint message, ref BarData data);
    [DllImport("user32.dll")] public static extern bool SetProcessDPIAware();
    [DllImport("user32.dll", CharSet = CharSet.Unicode)] public static extern IntPtr FindWindow(string name, string title);
    [DllImport("user32.dll")] public static extern uint GetWindowThreadProcessId(IntPtr window, out uint process);
    [DllImport("user32.dll")] public static extern bool GetWindowRect(IntPtr window, out Rect rect);
    [DllImport("user32.dll")] public static extern bool SetCursorPos(int x, int y);
    [DllImport("user32.dll")] public static extern void mouse_event(uint flags, int x, int y, uint data, UIntPtr extra);
    [DllImport("user32.dll")] public static extern bool PostMessage(IntPtr window, uint message, IntPtr w, IntPtr l);
    [DllImport("user32.dll", CharSet = CharSet.Unicode)] public static extern bool SendNotifyMessage(IntPtr window, uint message, IntPtr w, string l);
}
'@

[void][Native]::SetProcessDPIAware()

function Wait-Pumping([double]$seconds, [scriptblock]$each = $null, [int]$everyMs = 100) {
    $clock = [Diagnostics.Stopwatch]::StartNew()
    $step = 0
    while ($clock.Elapsed.TotalSeconds -lt $seconds) {
        if ($each) { & $each $step }
        [Windows.Forms.Application]::DoEvents()
        Start-Sleep -Milliseconds $everyMs
        $step++
    }
}

function Stop-Sashbar {
    $window = [Native]::FindWindow('Sashbar.App', $null)
    if ($window -ne [IntPtr]::Zero) { [void][Native]::PostMessage($window, 0x111, [IntPtr]101, [IntPtr]::Zero) }
    for ($i = 0; $i -lt 50 -and (Get-Process sashbar -ErrorAction SilentlyContinue); $i++) { Start-Sleep -Milliseconds 200 }
    Get-Process sashbar -ErrorAction SilentlyContinue | Stop-Process -Force
}

function Get-ShellProcessId {
    $id = [uint32]0
    $bar = [Native]::FindWindow('Shell_TrayWnd', $null)
    if ($bar -ne [IntPtr]::Zero) { [void][Native]::GetWindowThreadProcessId($bar, [ref]$id) }
    $id
}

function Restart-Explorer {
    $old = Get-ShellProcessId
    if ($old) { Stop-Process -Id $old -Force }
    for ($i = 0; $i -lt 120; $i++) {
        Start-Sleep -Milliseconds 500
        $new = Get-ShellProcessId
        if ($new -and $new -ne $old) { return }
        if ($i -eq 20 -and -not (Get-Process explorer -ErrorAction SilentlyContinue)) { Start-Process explorer.exe }
    }
    throw 'Explorer did not come back'
}

function Set-WindowsSettings($values) {
    foreach ($name in $settingNames) {
        if ($null -eq $values[$name]) {
            Remove-ItemProperty $advanced -Name $name -ErrorAction SilentlyContinue
        } else {
            Set-ItemProperty $advanced -Name $name -Value $values[$name] -Type DWord
        }
    }
    [void][Native]::SendNotifyMessage([IntPtr]0xffff, 0x1a, [IntPtr]::Zero, 'TraySettings')
}

function Get-AutoHide {
    $data = [Native+BarData]::new()
    $data.Size = [Runtime.InteropServices.Marshal]::SizeOf($data)
    ([Native]::SHAppBarMessage(4, [ref]$data).ToUInt64() -band 1) -eq 1
}

function Set-AutoHide([bool]$on) {
    $data = [Native+BarData]::new()
    $data.Size = [Runtime.InteropServices.Marshal]::SizeOf($data)
    $state = [Native]::SHAppBarMessage(4, [ref]$data).ToUInt64()
    if ($on) { $state = $state -bor 1 } else { $state = $state -band (-bnot [uint64]1) }
    $data.Param = [IntPtr][long]$state
    [void][Native]::SHAppBarMessage(10, [ref]$data)
}

function Move-MouseAway {
    $bounds = [Windows.Forms.Screen]::PrimaryScreen.Bounds
    [void][Native]::SetCursorPos($bounds.Left + [int]($bounds.Width / 2), $bounds.Top + [int]($bounds.Height / 2))
}

function Get-Counters($processId) {
    if (-not $processId) { return $null }
    $process = Get-CimInstance Win32_PerfRawData_PerfProc_Process -Filter "IDProcess=$processId"
    if (-not $process) { return $null }
    $engines = @{}
    if ($script:hasGpuCounters) {
        foreach ($engine in Get-CimInstance Win32_PerfRawData_GPUPerformanceCounters_GPUEngine -Filter "Name LIKE 'pid[_]$processId[_]%'") {
            $engines[$engine.Name] = $engine
        }
    }
    @{ cpu = [double]$process.PercentProcessorTime; time = [double]$process.Timestamp_Sys100NS; memory = [double]$process.PrivateBytes; gpu = $engines }
}

function Get-Usage($before, $after) {
    if (-not $before -or -not $after) { return @{ MB = ''; Cpu = ''; Gpu = '' } }
    $elapsed = $after.time - $before.time
    $gpu = ''
    if ($script:hasGpuCounters) {
        $busiest = 0.0
        foreach ($name in $after.gpu.Keys) {
            $earlier = 0.0
            if ($before.gpu.ContainsKey($name)) { $earlier = [double]$before.gpu[$name].UtilizationPercentage }
            $share = 100 * ([double]$after.gpu[$name].UtilizationPercentage - $earlier) / $elapsed
            $busiest = [math]::Max($busiest, $share)
        }
        $gpu = $busiest.ToString('0.###', $invariant)
    }
    @{
        MB = ($after.memory / 1MB).ToString('0.##', $invariant)
        Cpu = (100 * ($after.cpu - $before.cpu) / $elapsed).ToString('0.###', $invariant)
        Gpu = $gpu
    }
}

function Measure-Phase($seconds, $each, $everyMs) {
    $app = Get-Process sashbar -ErrorAction SilentlyContinue | Select-Object -First 1
    $ids = @{ sashbar = $(if ($app) { $app.Id }); explorer = Get-ShellProcessId; dwm = (Get-Process dwm | Where-Object SessionId -eq (Get-Process -Id $PID).SessionId).Id }
    $before = @{}
    foreach ($name in @($ids.Keys)) { $before[$name] = Get-Counters $ids[$name] }
    Wait-Pumping $seconds $each $everyMs
    $usage = @{}
    foreach ($name in @($ids.Keys)) { $usage[$name] = Get-Usage $before[$name] (Get-Counters $ids[$name]) }
    if ((Get-ShellProcessId) -ne $ids.explorer) { throw 'Explorer restarted during a measurement' }
    if ($app -and -not (Get-Process -Id $app.Id -ErrorAction SilentlyContinue)) { throw 'Sashbar closed during a measurement' }
    $usage
}

function New-TestWindow($title) {
    $form = [Windows.Forms.Form]::new()
    $form.Text = $title
    $form.StartPosition = 'Manual'
    $form.Location = [Drawing.Point]::new(400, 200)
    $form.Show()
    $form
}

function Get-MainBar {
    $rect = [Native+Rect]::new()
    [void][Native]::GetWindowRect([Native]::FindWindow('Shell_TrayWnd', $null), [ref]$rect)
    $screen = [Windows.Forms.Screen]::PrimaryScreen.Bounds
    $width = $rect.Right - $rect.Left
    $height = $rect.Bottom - $rect.Top
    $seenWidth = [math]::Max(0, [math]::Min($rect.Right, $screen.Right) - [math]::Max($rect.Left, $screen.Left))
    $seenHeight = [math]::Max(0, [math]::Min($rect.Bottom, $screen.Bottom) - [math]::Max($rect.Top, $screen.Top))
    $x = ($rect.Left + $rect.Right) / 2
    $y = ($rect.Top + $rect.Bottom) / 2
    $pushX = 0
    $pushY = 0
    if ($height -gt $width) { $pushX = $(if ($x -lt $screen.Left + $screen.Width / 2) { -8 } else { 8 }) }
    else { $pushY = $(if ($y -lt $screen.Top + $screen.Height / 2) { -8 } else { 8 }) }
    [pscustomobject]@{
        Shown = $seenWidth * $seenHeight * 2 -ge $width * $height
        Vertical = $height -gt $width
        X = [int][math]::Min([math]::Max($x, $screen.Left), $screen.Right - 1)
        Y = [int][math]::Min([math]::Max($y, $screen.Top), $screen.Bottom - 1)
        PushX = $pushX
        PushY = $pushY
    }
}

$moveMouse = {
    param($step)
    $bar = Get-MainBar
    $script:steps++
    $position = [Windows.Forms.Cursor]::Position
    if ($position -ne $script:position) { $script:movedSteps++ }
    $script:position = $position
    if (-not $bar.Shown) {
        [void][Native]::SetCursorPos($bar.X, $bar.Y)
        [Native]::mouse_event(1, $bar.PushX, $bar.PushY, 0, [UIntPtr]::Zero)
        return
    }
    $script:shownSteps++
    if ($step % 40 -eq 0) { [void][Native]::SetCursorPos($bar.X, $bar.Y) }
    if ($step % 40 -lt 20) { $distance = 8 } else { $distance = -8 }
    if ($bar.Vertical) { [Native]::mouse_event(1, 0, $distance, 0, [UIntPtr]::Zero) }
    else { [Native]::mouse_event(1, $distance, 0, 0, [UIntPtr]::Zero) }
}

$script:extra = $null
$script:steps = 0
$script:shownSteps = 0
$script:movedSteps = 0
$script:position = $null
$script:revealed = 0
$script:during = $null
$watchHidden = {
    param($step)
    if ((Get-MainBar).Shown) { $script:revealed++ }
    if ($script:during) { & $script:during $step }
}
$cycleWindow = {
    param($step)
    if ($script:extra) { $script:extra.Dispose(); $script:extra = $null }
    else {
        $script:extra = New-TestWindow "Sashbar measurement extra $step"
        if ($step % 4 -eq 2) { $script:extra.WindowState = 'Maximized' }
    }
}

function Get-Displays {
    $diagnosis = (& $Sashbar diagnose | Out-String)
    $pattern = '(?m)^(?<name>\S.*?)\r?\n\s+id:\s+(?<id>.+?)\r?\n\s+screen:\s+(?<width>\d+)x(?<height>\d+).*?, (?<scale>\d+)% scale\r?(\n\s+taskbar: (?<edge>\w+), (?<barWidth>\d+)x(?<barHeight>\d+) px)?'
    foreach ($match in [regex]::Matches($diagnosis, $pattern)) {
        [pscustomobject]@{
            Id = $match.Groups['id'].Value.Trim()
            Primary = $match.Groups['name'].Value.Trim() -match '\(primary\)$'
            Screen = "$($match.Groups['width'].Value)x$($match.Groups['height'].Value) at $($match.Groups['scale'].Value)%"
            Scale = [int]$match.Groups['scale'].Value / 100
            Edge = $match.Groups['edge'].Value
            BarWidth = [int]("0" + $match.Groups['barWidth'].Value)
            BarHeight = [int]("0" + $match.Groups['barHeight'].Value)
        }
    }
}

function Test-Hiding($scenario) {
    $scenario.Windows['AutoHide'] -eq 1 -or ($null -ne $scenario.Config -and $scenario.Config.ContainsKey('autoHide'))
}

function Assert-Applied($scenario, $status) {
    if ($null -ne $scenario.Config) {
        if (-not (Get-Process sashbar -ErrorAction SilentlyContinue)) { throw 'Sashbar did not stay running' }
        $changesTaskbar = $scenario.Config.ContainsKey('monitors') -or $scenario.Config.ContainsKey('extras') -or $scenario.Config.ContainsKey('autoHide')
        $expected = $(if ($changesTaskbar) { '^On\.' } else { '^Ready\.' })
        if ($status -notmatch $expected -or $status -match 'TranslucentTB|High contrast') { throw "Sashbar reported: $status" }
    }
    $hiding = Test-Hiding $scenario
    if ((Get-AutoHide) -ne $hiding) { throw 'auto-hide is not as this setting needs it' }
    $displays = @(Get-Displays)
    if ($scenario.Windows['TaskbarLocation'] -eq 0 -and ($displays | Where-Object Primary).Edge -ne 'left') {
        throw 'Windows did not move the main taskbar'
    }
    if ($null -eq $scenario.Config -or -not $scenario.Config.ContainsKey('monitors')) { return }
    foreach ($entry in $scenario.Config['monitors']) {
        $display = $displays | Where-Object Id -eq $entry.id
        if ($entry.ContainsKey('edge') -and $display.Edge -ne $entry['edge']) { throw 'the taskbar did not move' }
        if ($entry.ContainsKey('sideBarWidth')) {
            $wanted = $entry['sideBarWidth']
            if ([math]::Abs($display.BarWidth - $wanted * $display.Scale) -gt 2 -and [math]::Abs($display.BarWidth - $wanted) -gt 2) {
                throw "the taskbar is $($display.BarWidth) pixels wide"
            }
        }
    }
}

$monitors = @(Get-Displays)
$primary = $monitors | Where-Object Primary | Select-Object -First 1
$second = $monitors | Where-Object { -not $_.Primary } | Select-Object -First 1
if (-not $primary) { throw "Could not read the displays from 'sashbar diagnose'" }
if ((& $Sashbar diagnose | Out-String) -match 'not supported|untested') { Write-Warning 'This Windows build is not a tested one, so some settings will not take effect.' }
$otherId = ''
if ($second) { $otherId = $second.Id } else { Write-Warning 'One display only: settings for other displays are skipped.' }
$script:hasGpuCounters = [bool](Get-CimInstance Win32_PerfRawData_GPUPerformanceCounters_GPUEngine -ErrorAction SilentlyContinue | Select-Object -First 1)
$skipped = [Collections.Generic.List[string]]::new()

$scenarios = @(Get-Scenarios $primary.Id $otherId)
if (-not $second) {
    foreach ($scenario in $scenarios | Where-Object NeedsSecondDisplay) { $skipped.Add("$($scenario.Name) (needs a second display)") }
    $scenarios = @($scenarios | Where-Object { -not $_.NeedsSecondDisplay })
}
if ($Only) {
    $wanted = @($scenarios | Where-Object { $name = $_.Name; $Only | Where-Object { $name -like $_ } })
    $bases = @($wanted | ForEach-Object Base)
    $scenarios = @($scenarios | Where-Object { $wanted -contains $_ -or $bases -contains $_.Name })
    if (-not $scenarios.Count) { throw 'No setting matches -Only' }
}

$version = (Get-Item $Sashbar).VersionInfo.ProductVersion
$os = Get-ItemProperty 'HKLM:\SOFTWARE\Microsoft\Windows NT\CurrentVersion'
[void](New-Item -ItemType Directory -Force $DataFolder)
$partial = $Only -or $Rounds -lt 3
$suffix = $(if ($partial) { '-partial' })
$csv = Join-Path (Resolve-Path $DataFolder).Path "$version$suffix.csv"
$about = [ordered]@{
    version = $version
    date = (Get-Date).ToString('yyyy-MM-dd', $invariant)
    machine = $(if ($virtual) { "a virtual machine ($($computer.Model))" } else { "a physical PC ($($computer.Model))" })
    virtual = [bool]$virtual
    windows = "$($os.CurrentBuild).$($os.UBR)"
    displays = ($monitors | ForEach-Object Screen) -join '; '
    graphics = (Get-CimInstance Win32_VideoController | ForEach-Object Name) -join '; '
    cores = $computer.NumberOfLogicalProcessors
    rounds = $Rounds
    settleSeconds = $SettleSeconds
    idleSeconds = $IdleSeconds
    activeSeconds = $ActiveSeconds
    skipped = @()
}

$originals = @{}
if (Test-Path $recovery) {
    Write-Warning "An earlier run did not finish. Its saved settings in $recovery will be restored."
    $saved = Get-Content $recovery -Raw | ConvertFrom-Json
} else {
    $saved = Get-ItemProperty $advanced
}
foreach ($name in $settingNames) {
    if ($saved.PSObject.Properties[$name]) { $originals[$name] = $saved.$name }
}
[void](New-Item -ItemType Directory -Force (Split-Path $recovery))
foreach ($name in 'AutoHide', 'AutoHideRecord') {
    if ($saved.PSObject.Properties[$name]) { $originals[$name] = [bool]$saved.$name }
}
if (-not $originals.ContainsKey('AutoHide')) {
    $originals.AutoHide = Get-AutoHide
    $originals.AutoHideRecord = $null -ne (Get-ItemProperty $sashbarOriginals -Name AutoHide -ErrorAction SilentlyContinue)
}
$originals | ConvertTo-Json | Set-Content $recovery -Encoding UTF8
$running = @(Get-CimInstance Win32_Process -Filter "Name='sashbar.exe'") | Select-Object -First 1
$temporary = Join-Path ([IO.Path]::GetTempPath()) "sashbar-measure-$PID"
[void](New-Item -ItemType Directory -Force $temporary)
$results = [Collections.Generic.List[object]]::new()
$windows = @()
$failed = @{}

try {
    for ($round = 1; $round -le $Rounds; $round++) {
        foreach ($scenario in $scenarios) {
            if ($failed.ContainsKey($scenario.Name)) { continue }
            Write-Host "Round $round of ${Rounds}: $($scenario.Name)"
            try {
                Stop-Sashbar
                $settings = $stockSettings.Clone()
                foreach ($name in $scenario.Windows.Keys) { $settings[$name] = $scenario.Windows[$name] }
                Set-WindowsSettings $settings
                Restart-Explorer
                Set-AutoHide ($scenario.Windows['AutoHide'] -eq 1)
                Move-MouseAway
                $status = ''
                if ($null -ne $scenario.Config) {
                    $config = @{ version = 1; enabled = $true; monitors = @() }
                    foreach ($key in $scenario.Config.Keys) { $config[$key] = $scenario.Config[$key] }
                    $configFile = Join-Path $temporary 'config.json'
                    [IO.File]::WriteAllText($configFile, ($config | ConvertTo-Json -Depth 6))
                    $log = Join-Path $temporary 'status.txt'
                    Start-Process $Sashbar -ArgumentList 'attach', "`"$configFile`"" -RedirectStandardOutput $log -WindowStyle Hidden
                }
                $windows = @(1..6 | ForEach-Object { New-TestWindow "Sashbar measurement $_" })
                Wait-Pumping $SettleSeconds
                if ($null -ne $scenario.Config) { $status = "$(@(Get-Content $log) | Select-Object -Last 1)" }
                Assert-Applied $scenario $status
                $taskbars = (Get-Displays | ForEach-Object { "$($_.Edge) $($_.BarWidth)x$($_.BarHeight)" }) -join '; '
                $hiding = Test-Hiding $scenario
                $measured = foreach ($phase in $phases) {
                    $state = ''
                    if ($phase -eq 'mouse') {
                        Wait-Pumping 2 $moveMouse 20
                        $script:steps = 0
                        $script:shownSteps = 0
                        $script:movedSteps = 0
                        $usage = Measure-Phase $ActiveSeconds $moveMouse 20
                        if ($script:movedSteps -lt 0.8 * $script:steps) { throw 'the pointer did not move' }
                        if ($script:shownSteps -lt 0.9 * $script:steps) { throw 'the pointer did not keep the taskbar revealed' }
                        if ($hiding) { $state = 'revealed' }
                    } else {
                        if ($hiding) {
                            Wait-Pumping 3
                            if ((Get-MainBar).Shown) { throw 'the taskbar did not hide' }
                            $state = 'hidden'
                        }
                        if ($phase -eq 'idle') { $seconds = $IdleSeconds; $script:during = $null; $every = 100 }
                        else { $seconds = $ActiveSeconds; $script:during = $cycleWindow; $every = 500 }
                        if ($hiding) {
                            $script:revealed = 0
                            $usage = Measure-Phase $seconds $watchHidden $every
                            if ($script:revealed) { throw 'the taskbar did not stay hidden' }
                        } else {
                            $usage = Measure-Phase $seconds $script:during $every
                        }
                    }
                    if ($scenario.Name -like '*solid behind a maximised window') {
                        $state = $(if ($phase -eq 'windows') { 'some windows maximised' } else { 'no window maximised' })
                    }
                    if ($script:extra) { $script:extra.Dispose(); $script:extra = $null }
                    Move-MouseAway
                    [pscustomobject]@{
                        scenario = $scenario.Name; base = $scenario.Base; round = $round; phase = $phase; state = $state
                        sashbarMB = $usage.sashbar.MB; sashbarCpu = $usage.sashbar.Cpu; sashbarGpu = $usage.sashbar.Gpu
                        explorerMB = $usage.explorer.MB; explorerCpu = $usage.explorer.Cpu; explorerGpu = $usage.explorer.Gpu
                        dwmMB = $usage.dwm.MB; dwmCpu = $usage.dwm.Cpu; dwmGpu = $usage.dwm.Gpu
                        status = $status; taskbars = $taskbars
                    }
                }
                foreach ($row in $measured) { $results.Add($row) }
                $results | Export-Csv $csv -NoTypeInformation -Encoding UTF8
            } catch {
                Write-Warning "$($scenario.Name): $_"
                $failed[$scenario.Name] = "$_"
                $reason = 'the measurement failed'
                if ($_.FullyQualifiedErrorId -eq $_.Exception.Message) { $reason = $_.Exception.Message }
                $skipped.Add("$($scenario.Name) ($reason)")
            } finally {
                $windows | ForEach-Object { $_.Dispose() }
                if ($script:extra) { $script:extra.Dispose(); $script:extra = $null }
            }
        }
    }
    $results | Where-Object { -not $failed.ContainsKey($_.scenario) } | Export-Csv $csv -NoTypeInformation -Encoding UTF8
    $about.skipped = @($skipped)
    $about | ConvertTo-Json | Set-Content ([IO.Path]::ChangeExtension($csv, '.json')) -Encoding UTF8
} finally {
    $restored = $false
    try {
        Set-WindowsSettings $originals
        $restored = $true
    } catch { Write-Warning "Could not restore the taskbar settings: $_" }
    try { Stop-Sashbar } catch { Write-Warning $_ }
    try { Restart-Explorer } catch { $restored = $false; Write-Warning $_ }
    try {
        Set-AutoHide $originals.AutoHide
        Start-Sleep -Seconds 1
        if (-not (Get-ShellProcessId) -or (Get-AutoHide) -ne $originals.AutoHide) { throw 'auto-hide did not change back' }
        if (-not $originals.AutoHideRecord) { Remove-ItemProperty $sashbarOriginals -Name AutoHide -ErrorAction SilentlyContinue }
    } catch {
        $restored = $false
        Write-Warning "Could not restore auto-hide: $_"
    }
    if ($restored) { Remove-Item $recovery -ErrorAction SilentlyContinue }
    else { Write-Warning "Not everything was put back. The original settings are kept in $recovery for the next run." }
    if ($running) {
        $path = $(if ($running.ExecutablePath) { $running.ExecutablePath } else { $Sashbar })
        if ($running.CommandLine -match '\sattach\s+(.+)$') { Start-Process $path -ArgumentList 'attach', $Matches[1] }
        else { Start-Process $path }
    }
    Remove-Item $temporary -Recurse -Force -ErrorAction SilentlyContinue
}

$missingBase = @($scenarios | Where-Object { $_.Name -eq $_.Base -and $failed.ContainsKey($_.Name) })
if ($missingBase.Count) { throw 'A Windows-only baseline failed, so no page was written.' }
if (-not $partial) { Write-Page $csv }
