param(
    [Parameter(Mandatory = $true)]
    [string]$Executable,
    [double]$DurationMinutes = 480,
    [int]$SampleSeconds = 60,
    [int]$SettingsEverySeconds = 300,
    [int]$StartupWaitSeconds = 5,
    [int]$WarmupCycles = 3,
    [double]$MaxMemoryGrowthMB = 3.0,
    [int]$MaxHandleGrowth = 30,
    [int]$MaxThreadGrowth = 4,
    [string]$OutputDirectory = "long-run-output"
)

# Long-run stability test for DesktopClockNative.exe: runs a portable copy in a
# temporary folder, samples memory/handles/threads/CPU on an interval, opens and
# closes the Settings window repeatedly through the real single-instance
# hand-over, and fails when resources keep growing between the warm-up Settings
# cycle (the third cycle by default, after startup caches have settled) and the
# end of the run.

$ErrorActionPreference = "Stop"
$invariant = [System.Globalization.CultureInfo]::InvariantCulture

if (-not ("DesktopClockNativeLongRunProbe" -as [type])) {
    Add-Type -TypeDefinition @"
using System;
using System.Runtime.InteropServices;
using System.Text;
public static class DesktopClockNativeLongRunProbe {
    public delegate bool EnumWindowsProc(IntPtr hWnd, IntPtr lParam);
    [DllImport("user32.dll", CharSet = CharSet.Unicode)]
    public static extern int GetClassNameW(IntPtr hWnd, StringBuilder text, int count);
    [DllImport("user32.dll")]
    public static extern bool EnumWindows(EnumWindowsProc callback, IntPtr lParam);
    [DllImport("user32.dll")]
    public static extern uint GetWindowThreadProcessId(IntPtr hWnd, out uint pid);
    [DllImport("user32.dll")]
    public static extern bool IsWindowVisible(IntPtr hWnd);
    [DllImport("user32.dll")]
    public static extern bool PostMessageW(IntPtr hWnd, uint msg, IntPtr wParam, IntPtr lParam);
    public static IntPtr FindTopWindow(string className, uint targetPid) {
        IntPtr found = IntPtr.Zero;
        EnumWindows(delegate(IntPtr hWnd, IntPtr lParam) {
            if (!IsWindowVisible(hWnd)) { return true; }
            uint pid;
            GetWindowThreadProcessId(hWnd, out pid);
            if (targetPid != 0 && pid != targetPid) { return true; }
            StringBuilder cls = new StringBuilder(256);
            GetClassNameW(hWnd, cls, cls.Capacity);
            if (cls.ToString() == className) {
                found = hWnd;
                return false;
            }
            return true;
        }, IntPtr.Zero);
        return found;
    }
}
"@
}

function Get-Snapshot {
    param([System.Diagnostics.Process]$Process, [int]$Seconds)

    $Process.Refresh()
    $cpuStart = $Process.TotalProcessorTime
    $stopwatch = [System.Diagnostics.Stopwatch]::StartNew()
    if ($Seconds -gt 0) {
        Start-Sleep -Seconds $Seconds
    }
    $stopwatch.Stop()
    $Process.Refresh()
    $cpuEnd = $Process.TotalProcessorTime
    $elapsedMs = [Math]::Max(1.0, $stopwatch.Elapsed.TotalMilliseconds)
    $processors = [Environment]::ProcessorCount
    $cpuPercent = (($cpuEnd - $cpuStart).TotalMilliseconds / ($elapsedMs * $processors)) * 100

    $privateWorkingSet = $null
    try {
        $counter = Get-Counter -Counter "\Process($($Process.ProcessName))\Working Set - Private" -SampleInterval 1 -MaxSamples 1 -ErrorAction Stop
        $privateWorkingSet = ($counter.CounterSamples | Measure-Object -Property CookedValue -Average).Average
    }
    catch {
        $privateWorkingSet = $null
    }

    return [pscustomobject]@{
        privateWorkingSetMB = if ($null -ne $privateWorkingSet) { [math]::Round($privateWorkingSet / 1MB, 2) } else { $null }
        workingSetMB = [math]::Round($Process.WorkingSet64 / 1MB, 2)
        privateBytesMB = [math]::Round($Process.PrivateMemorySize64 / 1MB, 2)
        handles = $Process.HandleCount
        threads = $Process.Threads.Count
        cpuPercent = [math]::Round($cpuPercent, 5)
    }
}

function Add-SnapshotRow {
    param(
        [System.Collections.ArrayList]$Rows,
        [System.Diagnostics.Process]$Process,
        [string]$Phase,
        [double]$ElapsedSeconds,
        [int]$Cycle,
        [int]$SampleSeconds
    )

    $snapshot = Get-Snapshot -Process $Process -Seconds $SampleSeconds
    $row = [pscustomobject]@{
        timestamp = (Get-Date).ToString("o")
        elapsedSeconds = [math]::Round($ElapsedSeconds, 1)
        phase = $Phase
        cycle = $Cycle
        workingSetMB = $snapshot.workingSetMB
        privateWorkingSetMB = $snapshot.privateWorkingSetMB
        privateBytesMB = $snapshot.privateBytesMB
        handles = $snapshot.handles
        threads = $snapshot.threads
        cpuPercentOfTotal = $snapshot.cpuPercent
        settingsOpenMs = $null
        closeMs = $null
        afterCloseDeltaPrivateMB = $null
        afterCloseDeltaWorkingSetMB = $null
    }
    [void]$Rows.Add($row)
    Write-Host ("[{0}] t={1}s cycle={2} ws={3}MB pws={4}MB private={5}MB handles={6} threads={7} cpu={8}%" -f `
        $Phase, $row.elapsedSeconds, $Cycle, $row.workingSetMB, $row.privateWorkingSetMB, `
        $row.privateBytesMB, $row.handles, $row.threads, $row.cpuPercentOfTotal)
    return $row
}

function Invoke-SettingsCycle {
    param(
        [System.Diagnostics.Process]$Process,
        [string]$ExecutablePath,
        [string]$WorkingDirectory,
        [string]$SettingsClass,
        [int]$TimeoutSeconds
    )

    $second = Start-Process -FilePath $ExecutablePath -ArgumentList "--portable" -WorkingDirectory $WorkingDirectory -PassThru
    $watch = [System.Diagnostics.Stopwatch]::StartNew()
    $window = [IntPtr]::Zero
    while ($watch.Elapsed.TotalSeconds -lt $TimeoutSeconds) {
        $window = [DesktopClockNativeLongRunProbe]::FindTopWindow($SettingsClass, [uint32]$Process.Id)
        if ($window -ne [IntPtr]::Zero) { break }
        if ($Process.HasExited) { break }
        Start-Sleep -Milliseconds 25
    }
    $watch.Stop()
    if (-not $second.WaitForExit(2000)) {
        try { $second.Kill() } catch { }
    }
    if ($window -eq [IntPtr]::Zero) {
        throw "The Settings window did not open within $TimeoutSeconds seconds (cycle trigger failed)."
    }
    $openMs = [math]::Round($watch.Elapsed.TotalMilliseconds, 0)
    Start-Sleep -Seconds 1
    [DesktopClockNativeLongRunProbe]::PostMessageW($window, 0x0010, [IntPtr]::Zero, [IntPtr]::Zero) | Out-Null
    $closeWatch = [System.Diagnostics.Stopwatch]::StartNew()
    while ($closeWatch.Elapsed.TotalSeconds -lt 10) {
        $remaining = [DesktopClockNativeLongRunProbe]::FindTopWindow($SettingsClass, [uint32]$Process.Id)
        if ($remaining -eq [IntPtr]::Zero) { break }
        Start-Sleep -Milliseconds 20
    }
    $closeWatch.Stop()
    if ([DesktopClockNativeLongRunProbe]::FindTopWindow($SettingsClass, [uint32]$Process.Id) -ne [IntPtr]::Zero) {
        throw "The Settings window did not close after WM_CLOSE."
    }
    Start-Sleep -Milliseconds 800
    return [pscustomobject]@{
        openMs = $openMs
        closeMs = [math]::Round($closeWatch.Elapsed.TotalMilliseconds, 0)
    }
}

$exePath = (Resolve-Path -LiteralPath $Executable).Path
$exeName = [System.IO.Path]::GetFileName($exePath)
$stamp = Get-Date -Format "yyyyMMdd-HHmmss"
New-Item -ItemType Directory -Force -Path $OutputDirectory | Out-Null
$csvPath = Join-Path $OutputDirectory ("long-run-{0}.csv" -f $stamp)
$summaryPath = Join-Path $OutputDirectory ("long-run-{0}.summary.txt" -f $stamp)
$runDir = Join-Path ([System.IO.Path]::GetTempPath()) ("DesktopClockNativeLongRun-" + [Guid]::NewGuid().ToString("N"))
New-Item -ItemType Directory -Force -Path $runDir | Out-Null
$copyExe = Join-Path $runDir $exeName
Copy-Item -LiteralPath $exePath -Destination $copyExe
Set-Content -LiteralPath (Join-Path $runDir "portable.txt") -Value "" -Encoding ASCII

$settingsClass = "DesktopClockNative.SettingsWindow"
$widgetClass = "DesktopClockNative.WidgetWindow"
$rows = New-Object System.Collections.ArrayList
$startedProcess = $null
$exitCode = 1
$failureReason = ""
$summaryLines = New-Object System.Collections.ArrayList

try {
    $startedProcess = Start-Process -FilePath $copyExe -ArgumentList "--portable" -WorkingDirectory $runDir -PassThru
    $process = Get-Process -Id $startedProcess.Id -ErrorAction Stop

    $widgetDeadline = (Get-Date).AddSeconds(20)
    $widget = [IntPtr]::Zero
    while ((Get-Date) -lt $widgetDeadline) {
        if ($process.HasExited) { throw "The application exited during startup (code $($process.ExitCode))." }
        $widget = [DesktopClockNativeLongRunProbe]::FindTopWindow($widgetClass, [uint32]$process.Id)
        if ($widget -ne [IntPtr]::Zero) { break }
        Start-Sleep -Milliseconds 100
    }
    if ($widget -eq [IntPtr]::Zero) { throw "The widget window did not appear within 20 seconds." }
    Start-Sleep -Seconds $StartupWaitSeconds

    $baselineRow = Add-SnapshotRow -Rows $rows -Process $process -Phase "idle" -ElapsedSeconds 0 -Cycle 0 -SampleSeconds $SampleSeconds
    $lastSnapshot = $baselineRow

    $stopwatch = [System.Diagnostics.Stopwatch]::StartNew()
    $durationSeconds = $DurationMinutes * 60.0
    $nextSettingsAt = [Math]::Min([double]$SettingsEverySeconds, 10.0)
    $nextSampleAt = [double]$SampleSeconds
    $cycle = 0
    $growthBaseline = $null
    $firstAfterClose = $null
    $lastAfterClose = $null
    $baselineCycle = 0
    $maxAfterCloseDeltaPrivate = 0.0
    $maxAfterCloseDeltaWorkingSet = 0.0
    $cyclesFailed = 0

    while ($stopwatch.Elapsed.TotalSeconds -lt $durationSeconds) {
        if ($process.HasExited) {
            throw "The application exited during the run (code $($process.ExitCode))."
        }
        $elapsed = $stopwatch.Elapsed.TotalSeconds
        if ($elapsed -ge $nextSettingsAt) {
            $pre = $lastSnapshot
            $cycle += 1
            $result = Invoke-SettingsCycle -Process $process -ExecutablePath $copyExe -WorkingDirectory $runDir -SettingsClass $settingsClass -TimeoutSeconds 20
            $row = Add-SnapshotRow -Rows $rows -Process $process -Phase "after-close" -ElapsedSeconds $stopwatch.Elapsed.TotalSeconds -Cycle $cycle -SampleSeconds ([Math]::Min($SampleSeconds, 5))
            $row.settingsOpenMs = $result.openMs
            $row.closeMs = $result.closeMs
            $row.afterCloseDeltaPrivateMB = [math]::Round($row.privateBytesMB - $pre.privateBytesMB, 2)
            $row.afterCloseDeltaWorkingSetMB = [math]::Round($row.workingSetMB - $pre.workingSetMB, 2)
            if ($row.afterCloseDeltaPrivateMB -gt $maxAfterCloseDeltaPrivate) { $maxAfterCloseDeltaPrivate = $row.afterCloseDeltaPrivateMB }
            if ($row.afterCloseDeltaWorkingSetMB -gt $maxAfterCloseDeltaWorkingSet) { $maxAfterCloseDeltaWorkingSet = $row.afterCloseDeltaWorkingSetMB }
            if ($null -eq $firstAfterClose) { $firstAfterClose = $row }
            $lastAfterClose = $row
            if ($cycle -eq [Math]::Max(1, $WarmupCycles)) {
                $growthBaseline = $row
                $baselineCycle = $cycle
            }
            $lastSnapshot = $row
            $nextSettingsAt = $stopwatch.Elapsed.TotalSeconds + $SettingsEverySeconds
            $nextSampleAt = $stopwatch.Elapsed.TotalSeconds + $SampleSeconds
            Write-Host ("  Settings cycle {0}: open={1}ms close={2}ms" -f $cycle, $result.openMs, $result.closeMs)
        }
        elseif ($elapsed -ge $nextSampleAt) {
            $row = Add-SnapshotRow -Rows $rows -Process $process -Phase "idle" -ElapsedSeconds $elapsed -Cycle $cycle -SampleSeconds $SampleSeconds
            $lastSnapshot = $row
            $nextSampleAt = $stopwatch.Elapsed.TotalSeconds + $SampleSeconds
        }
        Start-Sleep -Milliseconds 500
    }

    $finalRow = Add-SnapshotRow -Rows $rows -Process $process -Phase "final" -ElapsedSeconds $stopwatch.Elapsed.TotalSeconds -Cycle $cycle -SampleSeconds ([Math]::Min($SampleSeconds, 3))
    if ($null -eq $growthBaseline) {
        if ($null -ne $lastAfterClose) {
            $growthBaseline = $lastAfterClose
            $baselineCycle = $cycle
        }
        else {
            $growthBaseline = $baselineRow
            $baselineCycle = 0
        }
    }

    $privateGrowth = [math]::Round($finalRow.privateBytesMB - $growthBaseline.privateBytesMB, 2)
    $workingSetGrowth = [math]::Round($finalRow.workingSetMB - $growthBaseline.workingSetMB, 2)
    $privateWorkingSetGrowth = $null
    if ($null -ne $finalRow.privateWorkingSetMB -and $null -ne $growthBaseline.privateWorkingSetMB) {
        $privateWorkingSetGrowth = [math]::Round($finalRow.privateWorkingSetMB - $growthBaseline.privateWorkingSetMB, 2)
    }
    $handleGrowth = [int]$finalRow.handles - [int]$growthBaseline.handles
    $threadGrowth = [int]$finalRow.threads - [int]$growthBaseline.threads

    $failures = New-Object System.Collections.ArrayList
    if ($privateGrowth -gt $MaxMemoryGrowthMB) { [void]$failures.Add("private bytes grew ${privateGrowth}MB (limit ${MaxMemoryGrowthMB}MB)") }
    if ($workingSetGrowth -gt $MaxMemoryGrowthMB) { [void]$failures.Add("working set grew ${workingSetGrowth}MB (limit ${MaxMemoryGrowthMB}MB)") }
    if ($null -ne $privateWorkingSetGrowth -and $privateWorkingSetGrowth -gt $MaxMemoryGrowthMB) {
        [void]$failures.Add("private working set grew ${privateWorkingSetGrowth}MB (limit ${MaxMemoryGrowthMB}MB)")
    }
    if ($handleGrowth -gt $MaxHandleGrowth) { [void]$failures.Add("handles grew $handleGrowth (limit $MaxHandleGrowth)") }
    if ($threadGrowth -gt $MaxThreadGrowth) { [void]$failures.Add("threads grew $threadGrowth (limit $MaxThreadGrowth)") }

    [void]$summaryLines.Add(("durationMinutes={0}" -f $DurationMinutes))
    [void]$summaryLines.Add(("warmupCycles={0}" -f $WarmupCycles))
    [void]$summaryLines.Add(("baselineCycle={0}" -f $baselineCycle))
    [void]$summaryLines.Add(("samples={0}" -f $rows.Count))
    [void]$summaryLines.Add(("settingsCycles={0}" -f $cycle))
    [void]$summaryLines.Add(("baselinePrivateMB={0}" -f $growthBaseline.privateBytesMB))
    [void]$summaryLines.Add(("finalPrivateMB={0}" -f $finalRow.privateBytesMB))
    [void]$summaryLines.Add(("privateGrowthMB={0}" -f $privateGrowth))
    [void]$summaryLines.Add(("workingSetGrowthMB={0}" -f $workingSetGrowth))
    [void]$summaryLines.Add(("privateWorkingSetGrowthMB={0}" -f $privateWorkingSetGrowth))
    [void]$summaryLines.Add(("handleGrowth={0}" -f $handleGrowth))
    [void]$summaryLines.Add(("threadGrowth={0}" -f $threadGrowth))
    [void]$summaryLines.Add(("maxAfterCloseDeltaPrivateMB={0}" -f $maxAfterCloseDeltaPrivate))
    [void]$summaryLines.Add(("maxAfterCloseDeltaWorkingSetMB={0}" -f $maxAfterCloseDeltaWorkingSet))
    [void]$summaryLines.Add(("csv={0}" -f $csvPath))

    if ($failures.Count -gt 0) {
        $failureReason = "Growth threshold exceeded: " + ($failures -join "; ")
        $exitCode = 1
    }
    else {
        $exitCode = 0
    }
}
catch {
    $failureReason = $_.Exception.Message
    $exitCode = 1
}
finally {
    if ($null -ne $startedProcess) {
        try {
            if (-not $startedProcess.HasExited) {
                Stop-Process -Id $startedProcess.Id -Force -ErrorAction SilentlyContinue
                Start-Sleep -Milliseconds 300
            }
        }
        catch { }
    }
    try { Remove-Item -LiteralPath $runDir -Recurse -Force -ErrorAction SilentlyContinue } catch { }
}

try {
    if ($rows.Count -gt 0) {
        $rows | Export-Csv -Path $csvPath -NoTypeInformation -Encoding UTF8
    }
    [void]$summaryLines.Add(("result={0}" -f $(if ($exitCode -eq 0) { "PASS" } else { "FAIL" })))
    if (-not [string]::IsNullOrEmpty($failureReason)) {
        [void]$summaryLines.Add(("failure={0}" -f $failureReason))
    }
    $summaryLines | Set-Content -Path $summaryPath -Encoding UTF8
    $summaryLines | ForEach-Object { Write-Host $_ }
}
catch {
    Write-Host ("Could not write the long-run summary: " + $_.Exception.Message)
    if ($exitCode -eq 0) { $exitCode = 1 }
}

exit $exitCode
