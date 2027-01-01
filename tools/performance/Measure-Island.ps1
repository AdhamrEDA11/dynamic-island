# Run only on a disposable Windows desktop. Each executable gets the
# same settings and input sequence. A baseline folder is optional.
param(
    [Parameter(Mandatory)][string[]]$Executable,
    [ValidateRange(0, 3600)][int]$IdleSeconds = 0,
    [int[]]$ScalePercent = @(125, 150, 175, 200, 100)
)
$ErrorActionPreference = 'Stop'
$profileDir = Join-Path $env:APPDATA 'DynamicIsland'
if ((Test-Path $profileDir) -or (Get-Process DynamicIsland -ErrorAction SilentlyContinue)) {
    throw 'Use a clean Windows profile with no running island'
}
Add-Type @'
using System;
using System.Runtime.InteropServices;
using System.Threading;
public static class Probe {
    [StructLayout(LayoutKind.Sequential)]
    public struct Bounds { public int Left, Top, Right, Bottom; }
    [StructLayout(LayoutKind.Sequential)]
    public struct Counters {
        public uint cb, faults;
        public ulong peak, resident, peakPaged, paged, peakNonPaged, nonPaged,
                     pageFile, peakPageFile, commit, privateResident, sharedCommit;
    }
    [DllImport("kernel32.dll")] static extern bool K32GetProcessMemoryInfo(IntPtr h, ref Counters m, uint size);
    [DllImport("user32.dll", CharSet=CharSet.Unicode)] public static extern IntPtr FindWindow(string name, string title);
    [DllImport("user32.dll")] public static extern bool IsWindowVisible(IntPtr h);
    [DllImport("user32.dll")] public static extern bool GetWindowRect(IntPtr h, out Bounds b);
    [DllImport("user32.dll")] public static extern bool SetCursorPos(int x, int y);
    [DllImport("user32.dll")] public static extern IntPtr SendMessage(IntPtr h, int msg, int w, int l);
    [DllImport("user32.dll", EntryPoint="SendMessageW")]
    static extern IntPtr SendDpi(IntPtr window, int message, int dpi, ref Bounds rect);
    [DllImport("user32.dll")] public static extern uint GetWindowThreadProcessId(IntPtr h, out uint pid);
    public static void SimulateDpi(IntPtr window, int dpi) {
        Bounds rect;
        if (!GetWindowRect(window, out rect)) throw new Exception("Window missing");
        // Exercise the island's real WM_DPICHANGED handler without changing
        // desktop preferences. The app computes placement from its own anchor.
        SendDpi(window, 0x02E0, dpi | (dpi << 16), ref rect);
    }
    [DllImport("user32.dll")] public static extern IntPtr SetThreadDpiAwarenessContext(IntPtr value);
    public static Counters Sample(IntPtr h) {
        var m = new Counters { cb=(uint)Marshal.SizeOf<Counters>() };
        if (!K32GetProcessMemoryInfo(h,ref m,m.cb) || m.privateResident==0 || m.privateResident>m.resident)
            throw new Exception("PROCESS_MEMORY_COUNTERS_EX2 requires recent Windows x64");
        return m;
    }
    static volatile bool done;
    static Thread sampler;
    static long peak;
    public static void Observe(ulong bytes) {
        long old;
        do {
            old = Interlocked.Read(ref peak);
            if ((long)bytes <= old) return;
        } while (Interlocked.CompareExchange(ref peak, (long)bytes, old) != old);
    }
    public static void Begin(IntPtr h) {
        done = false;
        peak = 0;
        sampler = new Thread(() => {
            while (!done) {
                try { Observe(Sample(h).privateResident); }
                // EX2 can return zero very early in startup. Keep sampling
                // through that interval. Measure-State checks for failures.
                catch { }
                Thread.Sleep(20);
            }
        }) { IsBackground = true };
        sampler.Start();
    }
    public static double PeakKiB { get { return peak / 1024.0; } }
    public static void StopSampling() {
        done = true;
        sampler.Join();
    }
}
'@
function Get-Bounds {
    $b = [Probe+Bounds]::new()
    if (![Probe]::GetWindowRect($window,[ref]$b)) { throw 'Window missing' }
    $b
}
function Move-Pointer([int]$x, [int]$y) {
    if (![Probe]::SetCursorPos($x,$y)) { throw 'Desktop input unavailable' }
}
function Move-ToDashboardAction($panel, [int]$x) {
    # In this clean profile the toolbar is the last row (no media dock).
    # Use the bottom margin, so adding an optional row above it cannot
    # turn a Palette or Adhan demos click into a prayer tile click.
    $scale = ($panel.Right - $panel.Left) / 448
    Move-Pointer ($panel.Left + $x * $scale) ($panel.Bottom - 53 * $scale)
}
function Press-Key([int]$key) {
    [void][Probe]::SendMessage($window,0x100,$key,0)
    [void][Probe]::SendMessage($window,0x101,$key,0)
}
function Measure-State([string]$label,[int]$samples=5) {
    $b = Get-Bounds
    $start = $app.TotalProcessorTime
    $timer = [Diagnostics.Stopwatch]::StartNew()
    $readings = for ($i=0; $i -lt $samples; ++$i) {
        Start-Sleep -Milliseconds 100
        [Probe]::Sample($app.Handle)
    }
    $app.Refresh()
    $ms = ($app.TotalProcessorTime - $start).TotalMilliseconds
    $m = $readings | Sort-Object privateResident | Select-Object -Last 1
    [Probe]::Observe($m.privateResident)
    $privateKiB = $m.privateResident / 1KB
    Write-Host ("PERF {0} {1} {2}x{3} privateWS={4}KiB WS={5}KiB privateCommit={6}KiB CPU={7:F1}ms/{8}ms" -f $build,$label,($b.Right-$b.Left),($b.Bottom-$b.Top),$privateKiB,($m.resident/1KB),($m.commit/1KB),$ms,$timer.ElapsedMilliseconds)
    if ($app.HasExited) { throw 'Unexpected exit' }
}
function Measure-ScaledUI([int]$percent) {
    if ($percent -lt 100 -or $percent -gt 400) { throw "Invalid scale: $percent%" }
    $dpi = [int][Math]::Round($percent * 96 / 100)
    $label = "dpi${percent}"
    $app.Refresh()
    $cpu = $app.TotalProcessorTime
    [Probe]::Begin($app.Handle)
    try {
        [Probe]::SimulateDpi($window, $dpi)
        $pill = Get-Bounds
        if ([Math]::Abs(($pill.Right-$pill.Left) - 268*$dpi/96) -gt 1) {
            throw "Pill did not respond to $dpi DPI"
        }
        Measure-State "$label-pill" 2
        Move-Pointer (($pill.Left+$pill.Right)/2) (($pill.Top+$pill.Bottom)/2)
        Start-Sleep -Milliseconds 700
        $panel = Get-Bounds
        if ($panel.Bottom-$panel.Top -le $pill.Bottom-$pill.Top) { throw "$label hover failed" }
        Measure-State "$label-panel" 2
        # Palette always opens Appearance, independent of the previous tab.
        Move-ToDashboardAction $panel 305
        Start-Sleep -Milliseconds 100
        [void][Probe]::SendMessage($window,0x201,1,0)
        [void][Probe]::SendMessage($window,0x202,0,0)
        Move-Pointer 5 5
        Measure-State "$label-look" 2
        Press-Key 9
        Measure-State "$label-prayer" 2
        for ($i=0; $i -lt 20; ++$i) { Press-Key 40 }
        Press-Key 13
        $map = Get-Bounds
        # The map is 384 x 330 DIP plus the same 22 DIP padding on all sides.
        # A scrolled Prayer page can be shorter than the map at high DPI.
        if ([Math]::Abs(($map.Bottom-$map.Top) - ($map.Right-$map.Left)*374/428) -gt 2) {
            throw "$label map did not open"
        }
        Measure-State "$label-map" 2
        Press-Key 27
        foreach ($tab in 'adhan','sound','demos','app') { Press-Key 9; Measure-State "$label-$tab" 2 }
        Press-Key 27
        Start-Sleep -Milliseconds 1600
        $closed = Get-Bounds
        if ($closed.Bottom-$closed.Top -ne $pill.Bottom-$pill.Top) { throw "$label collapse failed" }
        Measure-State "$label-closed" 2
    } finally {
        [Probe]::StopSampling()
    }
    $peak = [Probe]::PeakKiB
    Write-Host "PERF $build $label simulated peak $peak KiB CPU $(($app.TotalProcessorTime-$cpu).TotalMilliseconds) ms"
    if ($peak -gt 5120) { Write-Warning "$percent% exceeded the 5 MiB private working set target" }
}
[void][Probe]::SetThreadDpiAwarenessContext(-4)
New-Item -ItemType Directory -Path $profileDir | Out-Null
foreach ($path in $Executable) {
    $build = Split-Path (Split-Path $path) -Leaf
    $config = Join-Path $profileDir 'config.json'
    @{
        schemaVersion=6
        startup=@{startWithWindows=$false}
        window=@{position=@{saved=$true;centerX=450;top=36}}
    } | ConvertTo-Json -Depth 4 | Set-Content -Encoding utf8 $config
    Move-Pointer 5 5
    $app = Start-Process -FilePath $path -PassThru
    [Probe]::Begin($app.Handle)
    $window = [IntPtr]::Zero
    try {
        for ($i=0; $i -lt 80; $i++) {
            $window = [Probe]::FindWindow('DynamicIsland.Window','Dynamic Island')
            if ($window -ne [IntPtr]::Zero) { break }
            Start-Sleep -Milliseconds 125
        }
        if (!$window -or $app.HasExited) { throw 'Failed to start' }
        [uint32]$owner = 0
        [void][Probe]::GetWindowThreadProcessId($window, [ref]$owner)
        if ($owner -ne $app.Id) { $window = [IntPtr]::Zero; throw 'Unexpected island window' }
        Start-Sleep -Seconds 2
        $pill = Get-Bounds
        Measure-State startup 30
        $cpu = $app.TotalProcessorTime
        Move-Pointer (($pill.Left+$pill.Right)/2) (($pill.Top+$pill.Bottom)/2)
        Start-Sleep -Milliseconds 1000
        $panel = Get-Bounds
        if ($panel.Bottom-$panel.Top -le $pill.Bottom-$pill.Top) { throw 'Hover failed' }
        Write-Host "PERF $build hover CPU $(($app.TotalProcessorTime-$cpu).TotalMilliseconds) ms"
        Measure-State expanded
        $scale = ($panel.Right-$panel.Left)/448
        Move-Pointer ($panel.Left+365*$scale) ($panel.Top+50*$scale)
        Start-Sleep -Milliseconds 150
        [void][Probe]::SendMessage($window,0x201,1,0)
        [void][Probe]::SendMessage($window,0x202,0,0)
        Move-Pointer 5 5
        Start-Sleep -Milliseconds 250
        Measure-State settings
        Press-Key 9
        $prayer = Get-Bounds
        if ($prayer.Bottom-$prayer.Top -le $panel.Bottom-$panel.Top) { throw 'Prayer tab missing' }
        Measure-State prayer
        Start-Sleep -Milliseconds 1500
        Measure-State prayerIdle
        # Move to the last prayer row and open the map. Down stops at the end.
        for ($i=0; $i -lt 20; ++$i) { Press-Key 40 }
        Press-Key 13
        $map = Get-Bounds
        if ($map.Bottom-$map.Top -ge $prayer.Bottom-$prayer.Top) { throw 'Map did not open' }
        Measure-State map
        Press-Key 27
        foreach ($tab in 'adhan','sound','demos','app') { Press-Key 9; Measure-State $tab }
        Press-Key 27
        Start-Sleep -Seconds 3
        Measure-State collapsed 30
        for ($i=0; $i -lt 4; $i++) {
            Move-Pointer (($pill.Left+$pill.Right)/2) (($pill.Top+$pill.Bottom)/2)
            Start-Sleep -Milliseconds 650
            Move-Pointer 5 5
            Start-Sleep -Milliseconds 650
        }
        Measure-State repeated
        [void][Probe]::SendMessage($window,0x8001,1,0x202)
        if ([Probe]::IsWindowVisible($window)) { throw 'Hide failed' }
        Start-Sleep -Milliseconds 1500
        Measure-State hidden
        [void][Probe]::SendMessage($window,0x8001,1,0x202)
        Start-Sleep -Milliseconds 500
        if (![Probe]::IsWindowVisible($window)) { throw 'Restore failed' }
        Measure-State restored
        [Probe]::StopSampling()
        $uiPeak = [Probe]::PeakKiB
        Write-Host "PERF $build peak through restore $uiPeak KiB"
        Write-Host "PERF $build CPU total $($app.TotalProcessorTime.TotalMilliseconds) ms"
        # The hosted runner may not have an output device. Exercise the real
        # preview request separately, without claiming audible output.
        [Probe]::Begin($app.Handle)
        Move-Pointer (($pill.Left+$pill.Right)/2) (($pill.Top+$pill.Bottom)/2)
        Start-Sleep -Milliseconds 650
        Move-ToDashboardAction (Get-Bounds) 200
        Start-Sleep -Milliseconds 150
        [void][Probe]::SendMessage($window,0x201,1,0)
        [void][Probe]::SendMessage($window,0x202,0,0)
        Move-Pointer 5 5
        Start-Sleep -Milliseconds 150
        Press-Key 40
        Press-Key 80
        Measure-State preview 15
        Press-Key 27
        Start-Sleep -Seconds 3
        Measure-State afterPreview
        if ($IdleSeconds) {
            $app.Refresh()
            $cpu = $app.TotalProcessorTime
            $idle = [Diagnostics.Stopwatch]::StartNew()
            Start-Sleep -Seconds $IdleSeconds
            $app.Refresh()
            Write-Host "PERF $build idle CPU $(($app.TotalProcessorTime-$cpu).TotalMilliseconds) ms / $($idle.ElapsedMilliseconds) ms"
            Measure-State idle
        }
        [Probe]::StopSampling()
        $previewPeak = [Probe]::PeakKiB
        Write-Host "PERF $build peak through preview $previewPeak KiB"
        if ($build -ne 'baseline' -and [Math]::Max($uiPeak, $previewPeak) -gt 5120) {
            Write-Warning 'Sample exceeded the 5 MiB private working set target. Check the PERF rows.'
        }
        if ($build -ne 'baseline') {
            foreach ($percent in $ScalePercent) { Measure-ScaledUI $percent }
        }
    } finally {
        [Probe]::StopSampling()
        if ($window) { [void][Probe]::SendMessage($window,0x10,0,0) }
        if (!$app.WaitForExit(8000) -or $app.ExitCode -ne 0) { throw 'Unclean exit' }
    }
}
