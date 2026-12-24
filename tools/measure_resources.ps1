[CmdletBinding()]
param(
    [string]$Sashbar = "$env:LOCALAPPDATA\Programs\Sashbar\sashbar.exe",
    [int]$Rounds = 3,
    [int]$SettleSeconds = 30,
    [int]$IdleSeconds = 30,
    [int]$ActiveSeconds = 15,
    [string[]]$Only,
    [string]$Report,
    [string]$Page = (Join-Path $PSScriptRoot '..\docs\RESOURCE-USAGE.md'),
    [string]$DataFolder = (Join-Path $PSScriptRoot '..\docs\resource-usage'),
    [switch]$AllowPhysical
)

$ErrorActionPreference = 'Stop'
Set-StrictMode -Version 2
$invariant = [Globalization.CultureInfo]::InvariantCulture
$advanced = 'HKCU:\Software\Microsoft\Windows\CurrentVersion\Explorer\Advanced'
$settingNames = 'TaskbarLocation', 'TaskbarGlomLevel', 'MMTaskbarGlomLevel', 'MMTaskbarMode', 'TaskbarAl', 'ShowSecondsInSystemClock'
$stockSettings = @{ TaskbarLocation = 3; TaskbarGlomLevel = 0; MMTaskbarGlomLevel = 0; MMTaskbarMode = 0; TaskbarAl = 1; ShowSecondsInSystemClock = 0 }
$phases = 'idle', 'mouse', 'windows'

function New-Scenario($name, $base, $windows = @{}, $config = $null, [switch]$NeedsSecondDisplay) {
    [pscustomobject]@{ Name = $name; Base = $base; Windows = $windows; Config = $config; NeedsSecondDisplay = [bool]$NeedsSecondDisplay }
}

function Get-Scenarios($primary, $other) {
    $bottom = 'Windows alone, taskbar at the bottom'
    $side = 'Windows alone, taskbar on the left'
    $left = @{ TaskbarLocation = 0 }
    $otherLeft = @{ monitors = @(@{ id = $other; edge = 'left' }) }
    New-Scenario $bottom $bottom
    New-Scenario $side $side $left
    New-Scenario 'Never combine (Windows setting)' $bottom @{ TaskbarGlomLevel = 2; MMTaskbarGlomLevel = 2 }
    New-Scenario 'Windows shown only where open (Windows setting)' $bottom @{ MMTaskbarMode = 2 } -NeedsSecondDisplay
    New-Scenario 'Icons aligned left (Windows setting)' $bottom @{ TaskbarAl = 0 }
    New-Scenario 'Clock seconds (Windows setting)' $bottom @{ ShowSecondsInSystemClock = 1 }
    New-Scenario 'Sashbar running, everything off' $bottom @{} @{}
    New-Scenario 'Other display on the left' $bottom @{} $otherLeft -NeedsSecondDisplay
    New-Scenario 'Other display on the left, width 100' $bottom @{} @{ monitors = @(@{ id = $other; edge = 'left'; sideBarWidth = 100 }) } -NeedsSecondDisplay
    New-Scenario 'Side taskbar width 100' $side $left @{ monitors = @(@{ id = $primary; sideBarWidth = 100 }) }
    New-Scenario 'Other display never combines' $bottom @{} @{ monitors = @(@{ id = $other; combine = 'never' }) } -NeedsSecondDisplay
    New-Scenario 'Separate layout for each set of displays' $bottom @{} @{ layoutPerSetup = $true }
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
        $entry = @{ base = $first.base }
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
    $lines.Add("- Explorer's memory varies between runs. With nothing changed it varied by $(Format-Value $noise) MB here, so smaller changes mean nothing.")
    $lines.Add('- CPU is the share of one processor core. **DWM** is the Windows process that puts windows on screen.')
    if ($hasGpu) {
        $lines.Add('- GPU is the share of the graphics processor. No current setting draws anything of its own; Windows draws the taskbar.')
    } else {
        $lines.Add('- GPU use is left out because Windows reports no graphics counters on this machine. No current setting draws anything of its own.')
    }
    if ($about.virtual) {
        $lines.Add('- This was a virtual machine, so figures on a real PC will differ, and graphics figures most of all.')
    }
    $lines.Add('- Starting Sashbar at sign-in adds no running cost of its own.')

    $titles = @{ idle = 'Idle'; mouse = 'While the mouse moves along the taskbar'; windows = 'While windows open and close' }
    foreach ($phase in $phases) {
        $lines.Add('')
        $lines.Add("## $($titles[$phase])")
        $lines.Add('')
        $header = '| Setting | Sashbar MB | Sashbar CPU % | Explorer change MB | Explorer CPU % | DWM CPU % |'
        $rule = '| --- | --- | --- | --- | --- | --- |'
        if ($hasGpu) { $header += ' Sashbar, Explorer, DWM GPU % |'; $rule += ' --- |' }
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
            $line = "| $name | $sashbarMB | $sashbarCpu | $change | $(Format-Value $entry.explorerCpu '0.00') | $(Format-Value $entry.dwmCpu '0.00') |"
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
if (-not (Test-Path $Sashbar)) { throw "Sashbar was not found at $Sashbar" }
$Sashbar = (Resolve-Path $Sashbar).Path

Add-Type -AssemblyName System.Windows.Forms
Add-Type -TypeDefinition @'
using System;
using System.Runtime.InteropServices;
public static class Native {
    [StructLayout(LayoutKind.Sequential)] public struct Rect { public int Left, Top, Right, Bottom; }
    [DllImport("user32.dll", CharSet = CharSet.Unicode)] public static extern IntPtr FindWindow(string name, string title);
    [DllImport("user32.dll")] public static extern uint GetWindowThreadProcessId(IntPtr window, out uint process);
    [DllImport("user32.dll")] public static extern bool GetWindowRect(IntPtr window, out Rect rect);
    [DllImport("user32.dll")] public static extern bool SetCursorPos(int x, int y);
    [DllImport("user32.dll")] public static extern void mouse_event(uint flags, int x, int y, uint data, UIntPtr extra);
    [DllImport("user32.dll")] public static extern bool PostMessage(IntPtr window, uint message, IntPtr w, IntPtr l);
    [DllImport("user32.dll", CharSet = CharSet.Unicode)] public static extern bool SendNotifyMessage(IntPtr window, uint message, IntPtr w, string l);
}
'@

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

function Get-Counters($processId) {
    if (-not $processId) { return $null }
    $process = Get-CimInstance Win32_PerfRawData_PerfProc_Process -Filter "IDProcess=$processId"
    if (-not $process) { return $null }
    $gpu = @()
    try {
        $gpu = @(Get-CimInstance Win32_PerfRawData_GPUPerformanceCounters_GPUEngine -Filter "Name LIKE 'pid[_]$processId[_]%'")
    } catch {}
    $engines = @{}
    foreach ($engine in $gpu) { $engines[$engine.Name] = $engine }
    @{ cpu = [double]$process.PercentProcessorTime; time = [double]$process.Timestamp_Sys100NS; memory = [double]$process.PrivateBytes; gpu = $engines }
}

function Get-Usage($before, $after) {
    if (-not $before -or -not $after) { return @{ MB = ''; Cpu = ''; Gpu = '' } }
    $elapsed = $after.time - $before.time
    $gpu = ''
    if ($after.gpu.Count) {
        $busy = 0.0
        foreach ($name in $after.gpu.Keys) {
            if (-not $before.gpu.ContainsKey($name)) { continue }
            $engine = $after.gpu[$name]
            $earlier = $before.gpu[$name]
            $busy += 100 * ([double]$engine.UtilizationPercentage - [double]$earlier.UtilizationPercentage) / ([double]$engine.Timestamp_Sys100NS - [double]$earlier.Timestamp_Sys100NS)
        }
        $gpu = $busy.ToString('0.###', $invariant)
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

$moveMouse = {
    param($step)
    $rect = [Native+Rect]::new()
    [void][Native]::GetWindowRect([Native]::FindWindow('Shell_TrayWnd', $null), [ref]$rect)
    if ($step % 40 -eq 0) {
        [void][Native]::SetCursorPos([int](($rect.Left + $rect.Right) / 2), [int](($rect.Top + $rect.Bottom) / 2))
    }
    if ($step % 40 -lt 20) { $distance = 8 } else { $distance = -8 }
    if ($rect.Bottom - $rect.Top -gt $rect.Right - $rect.Left) { [Native]::mouse_event(1, 0, $distance, 0, [UIntPtr]::Zero) }
    else { [Native]::mouse_event(1, $distance, 0, 0, [UIntPtr]::Zero) }
}

$script:extra = $null
$cycleWindow = {
    param($step)
    if ($script:extra) { $script:extra.Dispose(); $script:extra = $null }
    else { $script:extra = New-TestWindow "Sashbar measurement extra $step" }
}

$diagnosis = (& $Sashbar diagnose | Out-String)
$monitors = [regex]::Matches($diagnosis, '(?m)^(?<name>\S.*?)\r?\n\s+id:\s+(?<id>.+?)\r?\n\s+screen:\s+(?<screen>.+?)\r?$')
$primary = $monitors | Where-Object { $_.Groups['name'].Value -match '\(primary\)$' } | Select-Object -First 1
$second = $monitors | Where-Object { $_.Groups['name'].Value -notmatch '\(primary\)$' } | Select-Object -First 1
if (-not $primary) { throw "Could not read the displays from 'sashbar diagnose':`n$diagnosis" }
if ($diagnosis -match 'not supported|untested') { Write-Warning 'This Windows build is not a tested one, so some settings will not take effect.' }
$otherId = ''
if ($second) { $otherId = $second.Groups['id'].Value } else { Write-Warning 'One display only: settings for other displays are skipped.' }

$scenarios = @(Get-Scenarios $primary.Groups['id'].Value $otherId)
if (-not $second) { $scenarios = @($scenarios | Where-Object { -not $_.NeedsSecondDisplay }) }
if ($Only) {
    $wanted = @($scenarios | Where-Object { $name = $_.Name; $Only | Where-Object { $name -like $_ } })
    $bases = @($wanted | ForEach-Object Base)
    $scenarios = @($scenarios | Where-Object { $wanted -contains $_ -or $bases -contains $_.Name })
    if (-not $scenarios.Count) { throw 'No setting matches -Only' }
}

$version = (Get-Item $Sashbar).VersionInfo.ProductVersion
$os = Get-ItemProperty 'HKLM:\SOFTWARE\Microsoft\Windows NT\CurrentVersion'
[void](New-Item -ItemType Directory -Force $DataFolder)
$suffix = $(if ($Only) { '-partial' })
$csv = Join-Path (Resolve-Path $DataFolder).Path "$version$suffix.csv"
$about = [ordered]@{
    version = $version
    date = (Get-Date).ToString('yyyy-MM-dd', $invariant)
    machine = $(if ($virtual) { "a virtual machine ($($computer.Model))" } else { "a physical PC ($($computer.Model))" })
    virtual = [bool]$virtual
    windows = "$($os.CurrentBuild).$($os.UBR)"
    displays = ($monitors | ForEach-Object { $_.Groups['screen'].Value -replace ' at [-\d]+,[-\d]+', '' }) -join '; '
    graphics = (Get-CimInstance Win32_VideoController | ForEach-Object Name) -join '; '
    cores = $computer.NumberOfLogicalProcessors
    rounds = $Rounds
    settleSeconds = $SettleSeconds
    idleSeconds = $IdleSeconds
    activeSeconds = $ActiveSeconds
}

$originals = @{}
$current = Get-ItemProperty $advanced
foreach ($name in $settingNames) {
    if ($current.PSObject.Properties[$name]) { $originals[$name] = $current.$name }
}
$wasRunning = [bool](Get-Process sashbar -ErrorAction SilentlyContinue)
$temporary = Join-Path ([IO.Path]::GetTempPath()) "sashbar-measure-$PID"
[void](New-Item -ItemType Directory -Force $temporary)
$results = [Collections.Generic.List[object]]::new()
$windows = @()

try {
    $about | ConvertTo-Json | Set-Content ([IO.Path]::ChangeExtension($csv, '.json')) -Encoding UTF8
    for ($round = 1; $round -le $Rounds; $round++) {
        foreach ($scenario in $scenarios) {
            Write-Host "Round $round of ${Rounds}: $($scenario.Name)"
            Stop-Sashbar
            $settings = $stockSettings.Clone()
            foreach ($name in $scenario.Windows.Keys) { $settings[$name] = $scenario.Windows[$name] }
            Set-WindowsSettings $settings
            Restart-Explorer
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
            if ($null -ne $scenario.Config) {
                $status = @(Get-Content $log) | Select-Object -Last 1
                if (-not (Get-Process sashbar -ErrorAction SilentlyContinue)) { throw "Sashbar did not stay running for '$($scenario.Name)'" }
                if ($status -notmatch '^(On|Ready)\.') { throw "Sashbar did not apply '$($scenario.Name)': $status" }
            }
            $taskbars = ([regex]::Matches((& $Sashbar diagnose | Out-String), '(?m)^\s+taskbar: (.+?), thread') | ForEach-Object { $_.Groups[1].Value }) -join '; '
            foreach ($phase in $phases) {
                switch ($phase) {
                    'idle' { $usage = Measure-Phase $IdleSeconds $null 100 }
                    'mouse' { $usage = Measure-Phase $ActiveSeconds $moveMouse 20 }
                    'windows' { $usage = Measure-Phase $ActiveSeconds $cycleWindow 500 }
                }
                if ($script:extra) { $script:extra.Dispose(); $script:extra = $null }
                $results.Add([pscustomobject]@{
                    scenario = $scenario.Name; base = $scenario.Base; round = $round; phase = $phase
                    sashbarMB = $usage.sashbar.MB; sashbarCpu = $usage.sashbar.Cpu; sashbarGpu = $usage.sashbar.Gpu
                    explorerMB = $usage.explorer.MB; explorerCpu = $usage.explorer.Cpu; explorerGpu = $usage.explorer.Gpu
                    dwmMB = $usage.dwm.MB; dwmCpu = $usage.dwm.Cpu; dwmGpu = $usage.dwm.Gpu
                    status = $status; taskbars = $taskbars
                })
                $results | Export-Csv $csv -NoTypeInformation -Encoding UTF8
            }
            $windows | ForEach-Object { $_.Dispose() }
        }
    }
} finally {
    $windows | ForEach-Object { $_.Dispose() }
    Stop-Sashbar
    Set-WindowsSettings $originals
    Restart-Explorer
    if ($wasRunning) { Start-Process $Sashbar }
    Remove-Item $temporary -Recurse -Force -ErrorAction SilentlyContinue
}

if (-not $Only) { Write-Page $csv }
