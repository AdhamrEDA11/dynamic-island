# Run on a fresh interactive Windows runner. Capture the actual layered
# window over a neutral background, including its native shadow.
$ErrorActionPreference = 'Stop'
$profileDir = Join-Path $env:APPDATA 'DynamicIsland'
if (Test-Path $profileDir) { throw 'Capture needs a fresh Windows profile' }
$config = Join-Path $profileDir 'config.json'
$destination = New-Item -ItemType Directory -Path build\screenshots -Force
Add-Type -AssemblyName System.Windows.Forms
Add-Type -AssemblyName System.Drawing
Add-Type @'
using System;
using System.Runtime.InteropServices;
public static class IslandDesktop {
    [StructLayout(LayoutKind.Sequential)]
    public struct Rect { public int Left, Top, Right, Bottom; }

    // Ask the disposable desktop for an advertised display mode tall enough
    // for the entire Prayer tab. No registry changes or custom display modes.
    [StructLayout(LayoutKind.Explicit, Size = 220)]
    public struct DisplayMode {
        [FieldOffset(68)] public ushort Size;
        [FieldOffset(72)] public uint Fields;
        [FieldOffset(172)] public int Width;
        [FieldOffset(176)] public int Height;
    }
    [DllImport("user32.dll", CharSet=CharSet.Unicode)]
    private static extern bool EnumDisplaySettings(string device, int i, ref DisplayMode mode);
    [DllImport("user32.dll", CharSet=CharSet.Unicode)]
    private static extern int ChangeDisplaySettings(ref DisplayMode mode, int flags);
    public static bool SelectTallDesktop() {
        var mode = new DisplayMode { Size = 220 };
        if (EnumDisplaySettings(null, -1, ref mode) && mode.Height >= 960) return true;
        for (int i = 0; EnumDisplaySettings(null, i, ref mode); ++i) {
            if (mode.Height < 960 || mode.Width < 1024) continue;
            mode.Fields = 0x180000; // DM_PELSWIDTH | DM_PELSHEIGHT
            if (ChangeDisplaySettings(ref mode, 0) == 0) return true;
        }
        return false;
    }

    [DllImport("user32.dll")] public static extern IntPtr SetThreadDpiAwarenessContext(IntPtr context);
    [DllImport("user32.dll", CharSet=CharSet.Unicode)]
    public static extern IntPtr FindWindow(string name, string title);
    [DllImport("user32.dll")] public static extern bool GetWindowRect(IntPtr window, out Rect rect);
    [DllImport("user32.dll")] public static extern bool SetCursorPos(int x, int y);
    [DllImport("user32.dll")] public static extern IntPtr SendMessage(IntPtr window, uint msg, IntPtr w, IntPtr l);
    [DllImport("user32.dll")] public static extern IntPtr GetDC(IntPtr window);
    [DllImport("user32.dll")] public static extern int ReleaseDC(IntPtr window, IntPtr dc);
    [DllImport("gdi32.dll")] public static extern bool BitBlt(IntPtr dest, int x, int y, int width,
        int height, IntPtr source, int left, int top, uint operation);
}
'@

function Get-IslandRect {
    $bounds = [IslandDesktop+Rect]::new()
    if (![IslandDesktop]::GetWindowRect($window, [ref]$bounds)) { throw 'Widget window closed' }
    $bounds
}

function Send-IslandKey([int]$key) {
    [void][IslandDesktop]::SendMessage($window, 0x100, $key, 0)
    [void][IslandDesktop]::SendMessage($window, 0x101, $key, 0)
}

function Invoke-IslandClick([double]$x, [double]$y) {
    $bounds = Get-IslandRect
    if (![IslandDesktop]::SetCursorPos($bounds.Left + $x * $scale, $bounds.Top + $y * $scale)) {
        throw 'Desktop input unavailable'
    }
    Start-Sleep -Milliseconds 150
    [void][IslandDesktop]::SendMessage($window, 0x201, 1, 0)
    [void][IslandDesktop]::SendMessage($window, 0x202, 0, 0)
    [void][IslandDesktop]::SetCursorPos(5, 5)
    Start-Sleep -Milliseconds 250
}

function Save-IslandScreenshot([string]$name) {
    [Windows.Forms.Application]::DoEvents()
    Start-Sleep -Milliseconds 300
    $bounds = Get-IslandRect
    # A short desktop may clip part of the shadow above the screen.
    $bounds.Top = [Math]::Max(0, $bounds.Top)
    $width = $bounds.Right - $bounds.Left
    $height = $bounds.Bottom - $bounds.Top
    Write-Host "$name $width x $height"
    $image = [Drawing.Bitmap]::new($width, $height, [Drawing.Imaging.PixelFormat]::Format24bppRgb)
    $graphics = [Drawing.Graphics]::FromImage($image)
    $dest = $graphics.GetHdc()
    $desktop = [IslandDesktop]::GetDC(0)
    try {
        # SRCCOPY | CAPTUREBLT includes layered windows.
        if (![IslandDesktop]::BitBlt($dest, 0, 0, $width, $height, $desktop,
                                     $bounds.Left, $bounds.Top, 0x40CC0020)) {
            throw 'Desktop capture failed'
        }
    } finally {
        [void][IslandDesktop]::ReleaseDC(0, $desktop)
        $graphics.ReleaseHdc($dest)
        $graphics.Dispose()
    }
    try {
        if ($image.GetPixel($width / 2, $height / 2).ToArgb() -eq $backdrop.BackColor.ToArgb()) {
            throw 'Widget missing from capture'
        }
        $image.Save((Join-Path $destination.FullName "$name.png"), [Drawing.Imaging.ImageFormat]::Png)
    } finally {
        $image.Dispose()
    }
}

[void][IslandDesktop]::SetThreadDpiAwarenessContext(-4)
Write-Host "Tall desktop available: $([IslandDesktop]::SelectTallDesktop())"
Start-Sleep -Milliseconds 700
Write-Host "Desktop: $([Windows.Forms.Screen]::PrimaryScreen.Bounds)"
$backdrop = [Windows.Forms.Form]::new()
$backdrop.FormBorderStyle = 'None'
$backdrop.StartPosition = 'Manual'
$backdrop.Bounds = [Windows.Forms.Screen]::PrimaryScreen.Bounds
$backdrop.BackColor = [Drawing.Color]::FromArgb(38, 49, 67)
$window = [IntPtr]::Zero
try {
    $backdrop.Show()
    $backdrop.Refresh()
    [Windows.Forms.Application]::DoEvents()
    [void][IslandDesktop]::SetCursorPos(5, 5)
    New-Item -ItemType Directory -Path $profileDir | Out-Null
    @{
        schemaVersion = 6
        startup = @{ startWithWindows = $false }
        window = @{
            reduceMotion = $true
            position = @{ saved = $true; centerX = 450; top = 36 }
        }
    } | ConvertTo-Json -Depth 4 | Set-Content -Encoding utf8 $config

    $app = Start-Process -FilePath build\release\DynamicIsland.exe -PassThru
    for ($i=0; $i -lt 80; $i++) {
        $window = [IslandDesktop]::FindWindow('DynamicIsland.Window', 'Dynamic Island')
        if ($window -ne [IntPtr]::Zero) { break }
        Start-Sleep -Milliseconds 150
    }
    if (!$window -or $app.HasExited) { throw 'Release failed to start' }
    Start-Sleep -Seconds 1
    Save-IslandScreenshot 'collapsed-prayer-countdown'
    $pill = Get-IslandRect
    [void][IslandDesktop]::SetCursorPos(($pill.Left+$pill.Right)/2, ($pill.Top+$pill.Bottom)/2)
    Start-Sleep -Milliseconds 550
    $panel = Get-IslandRect
    if ($panel.Bottom - $panel.Top -le $pill.Bottom - $pill.Top) { throw 'Hover failed' }
    $scale = ($panel.Right - $panel.Left) / (404 + 2 * 22)
    Invoke-IslandClick 373 (($panel.Bottom - $panel.Top) / $scale - 53)  # Pin
    Save-IslandScreenshot 'daily-prayer-dashboard'
    [void][IslandDesktop]::SetCursorPos(($panel.Left+$panel.Right)/2, $panel.Top+45*$scale)
    Start-Sleep -Milliseconds 300
    [void][IslandDesktop]::SetCursorPos(5, 5)
    Save-IslandScreenshot 'adhkar-next'
    Invoke-IslandClick 365 50   # Settings
    Save-IslandScreenshot 'settings-look-and-tabs'

    Send-IslandKey 9 # Tab
    Save-IslandScreenshot 'settings-prayer'
    # The real Prayer page lets a reader select either seasonal cycle on any date.
    foreach ($mode in 'ramadan', 'dhul_hijjah', 'auto') {
        Send-IslandKey 36
        1..7 | ForEach-Object { Send-IslandKey 40 }
        Send-IslandKey 39
        if ($mode -eq 'auto') { Send-IslandKey 39; Send-IslandKey 39 }
        if ((Get-Content -Raw $config | ConvertFrom-Json).prayer.adhkar -ne $mode) {
            throw "Could not select $mode in Prayer"
        }
        Send-IslandKey 27
        Start-Sleep -Milliseconds 300
        if ($mode -ne 'auto') { Save-IslandScreenshot ("adhkar-" + $mode.Replace('_','-')) }
        Invoke-IslandClick 365 50
    }
    Send-IslandKey 36
    1..3 | ForEach-Object { Send-IslandKey 40 } # Down to city search
    foreach ($tool in 'offline-city-search', 'weekly-prayer-timetable', 'qibla-direction') {
        Send-IslandKey 13
        Save-IslandScreenshot $tool
        Send-IslandKey 27
        Send-IslandKey 40
    }
    foreach ($tab in 'adhan', 'sound', 'demos', 'app') {
        Send-IslandKey 9
        Save-IslandScreenshot "settings-$tab"
    }
    Send-IslandKey 40
    Send-IslandKey 40
    Send-IslandKey 32 # Toggle Classic panel
    if (!(Get-Content -Raw $config | ConvertFrom-Json).window.classicPanel) {
        throw 'Classic panel was not enabled through Settings'
    }
    Save-IslandScreenshot 'settings-app-classic-panel-enabled'
    Send-IslandKey 27
    Save-IslandScreenshot 'classic-media-panel'
} finally {
    if ($window -ne [IntPtr]::Zero) { [void][IslandDesktop]::SendMessage($window, 0x10, 0, 0) }
    $backdrop.Dispose()
}
