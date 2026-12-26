param(
    [string]$Executable = "",
    [string[]]$Arguments = @(),
    [string]$ProcessName = "DesktopClockNative",
    [int]$StartupWaitSeconds = 4,
    [int]$IdleSeconds = 10,
    [switch]$SettingsProbe,
    [int]$SettingsWaitSeconds = 3,
    [int]$AfterCloseSeconds = 5,
    [double]$MaxAfterCloseDeltaMB = 0
)

$ErrorActionPreference = "Stop"
$started = $null

function Measure-Snapshot {
    param([System.Diagnostics.Process]$Process, [int]$Seconds)

    $Process.Refresh()
    $exePath = $Process.Path
    $exeBytes = if ($exePath -and (Test-Path -LiteralPath $exePath)) {
        (Get-Item -LiteralPath $exePath).Length
    } else {
        $null
    }

    $cpuStart = $Process.TotalProcessorTime
    $stopwatch = [System.Diagnostics.Stopwatch]::StartNew()
    Start-Sleep -Seconds $Seconds
    $stopwatch.Stop()
    $Process.Refresh()
    $cpuEnd = $Process.TotalProcessorTime

    $elapsedMs = $stopwatch.Elapsed.TotalMilliseconds
    $processors = [Environment]::ProcessorCount
    $cpuPercentOfTotal = (($cpuEnd - $cpuStart).TotalMilliseconds / ($elapsedMs * $processors)) * 100

    $privateWorkingSet = $null
    try {
        $counter = Get-Counter -Counter "\Process($($Process.ProcessName))\Working Set - Private" -SampleInterval 1 -MaxSamples 1 -ErrorAction Stop
        $privateWorkingSet = ($counter.CounterSamples | Measure-Object -Property CookedValue -Average).Average
    }
    catch {
        $privateWorkingSet = $null
    }

    return [ordered]@{
        process = $Process.ProcessName
        pid = $Process.Id
        exeBytes = $exeBytes
        privateWorkingSetMB = if ($null -ne $privateWorkingSet) { [math]::Round($privateWorkingSet / 1MB, 2) } else { $null }
        workingSetMB = [math]::Round($Process.WorkingSet64 / 1MB, 2)
        privateBytesMB = [math]::Round($Process.PrivateMemorySize64 / 1MB, 2)
        cpuPercentOfTotal = [math]::Round($cpuPercentOfTotal, 5)
        processors = $processors
        seconds = $Seconds
        handles = $Process.HandleCount
        threads = $Process.Threads.Count
    }
}

function Write-Snapshot {
    param([string]$BeginMarker, [string]$EndMarker, [System.Collections.IDictionary]$Snapshot)
    Write-Output $BeginMarker
    $Snapshot | ConvertTo-Json -Depth 2 | Write-Output
    Write-Output $EndMarker
}

$nativeTypeAdded = $false
if ($SettingsProbe) {
    try {
        Add-Type -TypeDefinition @"
using System;
using System.Runtime.InteropServices;
using System.Text;
public static class DesktopClockNativeWindowProbe {
    public delegate bool EnumWindowsProc(IntPtr hWnd, IntPtr lParam);
    [DllImport("user32.dll", CharSet = CharSet.Unicode)]
    public static extern IntPtr FindWindowW(string className, string windowTitle);
    [DllImport("user32.dll", CharSet = CharSet.Unicode)]
    public static extern int GetWindowTextW(IntPtr hWnd, StringBuilder text, int count);
    [DllImport("user32.dll", CharSet = CharSet.Unicode)]
    public static extern int GetClassNameW(IntPtr hWnd, StringBuilder text, int count);
    [DllImport("user32.dll")]
    public static extern bool EnumWindows(EnumWindowsProc callback, IntPtr lParam);
    [DllImport("user32.dll")]
    public static extern uint GetWindowThreadProcessId(IntPtr hWnd, out uint pid);
    [DllImport("user32.dll")]
    public static extern bool PostMessageW(IntPtr hWnd, uint msg, IntPtr wParam, IntPtr lParam);
    public static string TitleOf(IntPtr hWnd) {
        if (hWnd == IntPtr.Zero) { return ""; }
        StringBuilder buffer = new StringBuilder(256);
        GetWindowTextW(hWnd, buffer, buffer.Capacity);
        return buffer.ToString();
    }
    public static string ListProcessWindows(uint targetPid) {
        StringBuilder result = new StringBuilder();
        EnumWindows(delegate(IntPtr hWnd, IntPtr lParam) {
            uint pid;
            GetWindowThreadProcessId(hWnd, out pid);
            if (pid == targetPid) {
                StringBuilder cls = new StringBuilder(256);
                GetClassNameW(hWnd, cls, cls.Capacity);
                result.Append("[" + cls.ToString() + " | " + TitleOf(hWnd) + "] ");
            }
            return true;
        }, IntPtr.Zero);
        return result.ToString();
    }
    public static IntPtr FindTopWindow(string className, string title) {
        IntPtr found = IntPtr.Zero;
        EnumWindows(delegate(IntPtr hWnd, IntPtr lParam) {
            StringBuilder cls = new StringBuilder(256);
            GetClassNameW(hWnd, cls, cls.Capacity);
            if (cls.ToString() == className) {
                if (String.IsNullOrEmpty(title) || TitleOf(hWnd) == title) {
                    found = hWnd;
                    return false;
                }
            }
            return true;
        }, IntPtr.Zero);
        return found;
    }
}
"@
        $nativeTypeAdded = $true
    }
    catch {
        $nativeTypeAdded = $false
    }
}

try {
    if ($Executable) {
        if (-not (Test-Path -LiteralPath $Executable)) {
            throw "Executable not found: $Executable"
        }
        $started = Start-Process -FilePath $Executable -ArgumentList $Arguments -PassThru
        Start-Sleep -Seconds $StartupWaitSeconds
        if ($started.HasExited) {
            throw "Process exited early with code $($started.ExitCode)"
        }
        $proc = Get-Process -Id $started.Id -ErrorAction Stop
    }
    else {
        $proc = Get-Process -Name $ProcessName -ErrorAction Stop | Select-Object -First 1
    }

    $idleSnapshot = Measure-Snapshot -Process $proc -Seconds $IdleSeconds
    Write-Snapshot "MEASUREMENT_BEGIN" "MEASUREMENT_END" $idleSnapshot

    if ($SettingsProbe -and $nativeTypeAdded) {
        $settingsClass = "DesktopClockNative.SettingsWindow"
        $widgetClass = "DesktopClockNative.WidgetWindow"
        $trigger = if ($Executable) { $Executable } else { $proc.Path }
        $widgetWindow = [DesktopClockNativeWindowProbe]::FindTopWindow($widgetClass, "")
        Write-Output ("WIDGET_WINDOW_FOUND={0} title={1}" -f ($widgetWindow -ne [IntPtr]::Zero), [DesktopClockNativeWindowProbe]::TitleOf($widgetWindow))
        $stopwatch = [System.Diagnostics.Stopwatch]::StartNew()
        $second = Start-Process -FilePath $trigger -PassThru
        $window = [IntPtr]::Zero
        while ($stopwatch.Elapsed.TotalSeconds -lt 15) {
            $window = [DesktopClockNativeWindowProbe]::FindTopWindow($settingsClass, "")
            if ($window -ne [IntPtr]::Zero) { break }
            Start-Sleep -Milliseconds 10
        }
        $stopwatch.Stop()
        if ($window -eq [IntPtr]::Zero) {
            $secondExited = $second.WaitForExit(3000)
            $secondCode = if ($secondExited) { $second.ExitCode } else { $null }
            if (-not $secondExited) { try { $second.Kill() } catch {} }
            $proc.Refresh()
            $widgetAfter = [DesktopClockNativeWindowProbe]::FindTopWindow($widgetClass, "")
            Write-Output ("SETTINGS_WINDOW_FOUND=false secondExited={0} secondExitCode={1} processAlive={2} widgetAfter={3} widgetTitle={4}" -f $secondExited, $secondCode, (-not $proc.HasExited), ($widgetAfter -ne [IntPtr]::Zero), [DesktopClockNativeWindowProbe]::TitleOf($widgetAfter))
            Write-Output ("PROCESS_WINDOWS_AFTER={0}" -f [DesktopClockNativeWindowProbe]::ListProcessWindows([uint32]$proc.Id))
        }
        else {
            Write-Output ("SETTINGS_WINDOW_FOUND=true triggerToVisibleMs={0} title={1}" -f [math]::Round($stopwatch.Elapsed.TotalMilliseconds, 0), [DesktopClockNativeWindowProbe]::TitleOf($window))
            Start-Sleep -Seconds $SettingsWaitSeconds
            $settingsSnapshot = Measure-Snapshot -Process $proc -Seconds 2
            Write-Snapshot "SETTINGS_MEASUREMENT_BEGIN" "SETTINGS_MEASUREMENT_END" $settingsSnapshot
            [DesktopClockNativeWindowProbe]::PostMessageW($window, 0x0010, [IntPtr]::Zero, [IntPtr]::Zero) | Out-Null
            $closeWatch = [System.Diagnostics.Stopwatch]::StartNew()
            while ($closeWatch.Elapsed.TotalSeconds -lt 10) {
                $remaining = [DesktopClockNativeWindowProbe]::FindTopWindow($settingsClass, "")
                if ($remaining -eq [IntPtr]::Zero) { break }
                Start-Sleep -Milliseconds 20
            }
            $closeWatch.Stop()
            $stillOpen = [DesktopClockNativeWindowProbe]::FindTopWindow($settingsClass, "") -ne [IntPtr]::Zero
            Write-Output ("SETTINGS_WINDOW_CLOSED={0} closeMs={1}" -f (-not $stillOpen), [math]::Round($closeWatch.Elapsed.TotalMilliseconds, 0))
            Start-Sleep -Seconds $AfterCloseSeconds
            $afterCloseSnapshot = Measure-Snapshot -Process $proc -Seconds 2
            Write-Snapshot "AFTER_CLOSE_MEASUREMENT_BEGIN" "AFTER_CLOSE_MEASUREMENT_END" $afterCloseSnapshot
            if ($MaxAfterCloseDeltaMB -gt 0) {
                $idlePws = $idleSnapshot.privateWorkingSetMB
                $afterPws = $afterCloseSnapshot.privateWorkingSetMB
                if ($null -ne $idlePws -and $null -ne $afterPws) {
                    $delta = [math]::Round($afterPws - $idlePws, 2)
                    Write-Output ("AFTER_CLOSE_DELTA_PRIVATE_WS_MB={0}" -f $delta)
                    if ($delta -gt $MaxAfterCloseDeltaMB) {
                        throw ("After-close private working set is {0} MB above idle (limit {1} MB)" -f $delta, $MaxAfterCloseDeltaMB)
                    }
                }
                else {
                    Write-Output "AFTER_CLOSE_DELTA_PRIVATE_WS_MB=unknown"
                }
            }
        }
    }
}
finally {
    if ($started -and -not $started.HasExited) {
        Stop-Process -Id $started.Id -Force -ErrorAction SilentlyContinue
        Start-Sleep -Milliseconds 300
    }
}
