# Runs the port and saves the game's own final image at one or more moments, using the runtime's F3 frame capture.
#
# usage: powershell -File tools\capture.ps1 -At 34,47,60 [-Name run] [-Script analysis\input.txt] [-Verbose2] [-Keep]
#   -At        seconds after launch at which to capture a frame; each is saved as analysis\<Name>-<seconds>.png
#   -Script    scripted pad input (see src\common\pad_input.cpp)
#   -Verbose2  the runtime's info lines in the log too (XBE_VERBOSE=1)
#   -Window    the game's window instead of its frame, as shown (the window alone), with its size
#   -Front     brings the window to the front at the first capture from this second on, for a game that is paused
#   -Drag      seconds:x1:y1:x2:y2, the left mouse button dragged in the window (the cursor goes there for
#              a second, without which Windows tells the window that the mouse has left, and back)
#   -Keep      leave the game running at the end instead of closing it
#   -Keys      window key presses as seconds:virtual-key pairs, e.g. 52:27 presses Esc at 52 s (27 = VK_ESCAPE,
#              112 = VK_F1); they go to the game window only, for the Recomp menu
#
# Every draw of the last captured frame stays in capture\<time>\ (frame.txt, textures,
# shaders, render targets).
#
# Screen grabs are deliberately not used: with display scaling or Windows HDR on, a desktop grab
# comes out cropped or with bright areas clipped to white.
param([string]$At = '34', [string]$Name = 'run', [string]$Script = '', [switch]$Verbose2, [switch]$Keep, [switch]$Window, [double]$Front = 0, [string]$Drag = '', [string]$Keys = '')
Add-Type -AssemblyName System.Drawing
Add-Type @'
using System; using System.Runtime.InteropServices;
public class Native {
    [DllImport("user32.dll")] public static extern bool PostMessage(IntPtr h, uint msg, IntPtr w, IntPtr l);
    [StructLayout(LayoutKind.Sequential)] public struct Rect { public int L, T, R, B; }
    [DllImport("user32.dll")] public static extern bool GetClientRect(IntPtr h, out Rect r);
    [DllImport("user32.dll")] public static extern bool PrintWindow(IntPtr h, IntPtr dc, uint flags);
    [DllImport("user32.dll")] public static extern bool SetProcessDPIAware();
    [StructLayout(LayoutKind.Sequential)] public struct Pt { public int X, Y; }
    [DllImport("user32.dll")] public static extern bool ClientToScreen(IntPtr h, ref Pt p);
    [DllImport("user32.dll")] public static extern bool GetCursorPos(out Pt p);
    [DllImport("user32.dll")] public static extern bool SetCursorPos(int x, int y);
    [DllImport("user32.dll")] public static extern bool ShowWindow(IntPtr h, int cmd);
}
'@
$root = Split-Path $PSScriptRoot -Parent
New-Item -ItemType Directory -Force (Join-Path $root 'analysis') | Out-Null   # where the images go
$out = Join-Path $root 'out\build\release'
$cap = Join-Path $out 'capture'
if (Get-Process MXUnleashed -ErrorAction SilentlyContinue) { 'The game is already running (someone may be playing): close it first.'; exit 1 }
$env:XBE_VERBOSE = if ($Verbose2) { '1' } else { '' }
$env:MX_INPUT_SCRIPT = if ($Script) { (Resolve-Path $Script).Path } else { '' }
$env:MX_INPUT_T0 = [string][DateTimeOffset]::UtcNow.ToUnixTimeMilliseconds()   # script times run on through the game's relaunches
$env:XBE_CAPTURE_DIR = 'capture'
Remove-Item $cap, (Join-Path $out 'logs'), (Join-Path $out 'CrashDumps') -Recurse -Force -ErrorAction SilentlyContinue
$p = Start-Process -FilePath (Join-Path $out 'MXUnleashed.exe') -WorkingDirectory $out -PassThru
$start = Get-Date
# the game relaunches itself, so this run's processes are the started one and its descendants; only these are closed
$mine = New-Object System.Collections.Generic.HashSet[int]
[void]$mine.Add($p.Id)
function Update-Mine {
    $all = Get-CimInstance Win32_Process -Filter "Name='MXUnleashed.exe'"
    foreach ($pass in 1..3) { foreach ($x in $all) { if ($mine.Contains([int]$x.ParentProcessId)) { [void]$mine.Add([int]$x.ProcessId) } } }
}
$pending = @($Keys -split ',' | Where-Object { $_ } | ForEach-Object { $kv = $_ -split ':'; [pscustomobject]@{ T = [double]$kv[0]; K = [int]$kv[1] } } | Sort-Object T)
function Send-Drag([double]$until) {
    if (-not $script:Drag) { return }
    $d = $script:Drag -split ':' | ForEach-Object { [double]$_ }
    if ($d[0] -gt $until) { return }
    $script:Drag = ''
    $w = $d[0] - ((Get-Date) - $start).TotalSeconds
    if ($w -gt 0) { Start-Sleep -Milliseconds ([int]($w * 1000)) }
    $gw = Get-Process MXUnleashed -ErrorAction SilentlyContinue | Where-Object { $_.MainWindowHandle -ne 0 } | Select-Object -First 1
    if (-not $gw) { return }
    $h = $gw.MainWindowHandle
    function At($f) { [IntPtr]([int]($d[1] + ($d[3] - $d[1]) * $f) + 65536 * [int]($d[2] + ($d[4] - $d[2]) * $f)) }
    [void][Native]::SetProcessDPIAware()
    [void][Native]::ShowWindow($h, 6); [void][Native]::ShowWindow($h, 9); Start-Sleep 1   # to the front
    $was = New-Object Native+Pt; [void][Native]::GetCursorPos([ref]$was)
    function Go($f) {
        $c = New-Object Native+Pt; $c.X = $d[1] + ($d[3] - $d[1]) * $f; $c.Y = $d[2] + ($d[4] - $d[2]) * $f
        [void][Native]::ClientToScreen($h, [ref]$c); [void][Native]::SetCursorPos($c.X, $c.Y)
    }
    Go 0
    [void][Native]::PostMessage($h, 0x200, [IntPtr]0, (At 0)); Start-Sleep -Milliseconds 60
    [void][Native]::PostMessage($h, 0x200, [IntPtr]0, (At 0)); [void][Native]::PostMessage($h, 0x201, [IntPtr]1, (At 0))
    foreach ($i in 1..10) { Start-Sleep -Milliseconds 60; Go ($i / 10); [void][Native]::PostMessage($h, 0x200, [IntPtr]1, (At ($i / 10))) }
    Start-Sleep -Milliseconds 60; [void][Native]::PostMessage($h, 0x202, [IntPtr]0, (At 1)); Start-Sleep -Milliseconds 60
    [void][Native]::SetCursorPos($was.X, $was.Y)
}
function Send-Due([double]$until) {
    foreach ($k in $script:pending) {
        if ($k.T -gt $until -or $k.Sent) { continue }
        $w = $k.T - ((Get-Date) - $start).TotalSeconds
        if ($w -gt 0) { Start-Sleep -Milliseconds ([int]($w * 1000)) }
        $gw = Get-Process MXUnleashed -ErrorAction SilentlyContinue | Where-Object { $_.MainWindowHandle -ne 0 } | Select-Object -First 1
        if ($gw) {
            [void][Native]::PostMessage($gw.MainWindowHandle, 0x100, [IntPtr]$k.K, [IntPtr]0)
            [void][Native]::PostMessage($gw.MainWindowHandle, 0x101, [IntPtr]$k.K, [IntPtr]0)
        }
        $k | Add-Member -NotePropertyName Sent -NotePropertyValue $true -Force
    }
}
foreach ($t in ($At -split ',' | ForEach-Object { [double]$_ } | Sort-Object)) {
    Update-Mine
    Send-Due $t
    Send-Drag $t
    $wait = $t - ((Get-Date) - $start).TotalSeconds
    if ($wait -gt 0) { Start-Sleep -Milliseconds ([int]($wait * 1000)) }
    $game = Get-Process MXUnleashed -ErrorAction SilentlyContinue | Where-Object { $_.MainWindowHandle -ne 0 } | Select-Object -First 1
    if (-not $game) { "${t}s: the game is not running"; break }
    if ($Front -and $t -ge $Front) {   # minimized and back: Windows lets that take the focus
        [void][Native]::ShowWindow($game.MainWindowHandle, 6); [void][Native]::ShowWindow($game.MainWindowHandle, 9)
        $Front = 0; Start-Sleep 2
    }
    if ($Window) {
        [void][Native]::SetProcessDPIAware()
        $c = New-Object Native+Rect
        [void][Native]::GetClientRect($game.MainWindowHandle, [ref]$c)
        $png = New-Object System.Drawing.Bitmap ([Math]::Max(1, $c.R)), ([Math]::Max(1, $c.B))
        $g = [System.Drawing.Graphics]::FromImage($png); $dc = $g.GetHdc()
        [void][Native]::PrintWindow($game.MainWindowHandle, $dc, 3)   # client area, composed content
        $g.ReleaseHdc($dc); $png.Save((Join-Path $root "analysis\$Name-$t.png")); $g.Dispose(); $png.Dispose()
        "${t}s: window $($c.R)x$($c.B)"
        continue
    }
    # the previous frame goes, a sound capture stays
    Get-ChildItem $cap -Directory -ErrorAction SilentlyContinue | Where-Object { -not (Test-Path (Join-Path $_.FullName 'sound.capture')) } |
        Remove-Item -Recurse -Force -ErrorAction SilentlyContinue
    [void][Native]::PostMessage($game.MainWindowHandle, 0x100, [IntPtr]0x72, [IntPtr]0)   # WM_KEYDOWN VK_F3
    [void][Native]::PostMessage($game.MainWindowHandle, 0x101, [IntPtr]0x72, [IntPtr]0)   # WM_KEYUP
    $final = $null
    foreach ($try in 1..16) {   # the frame is written at the game's next presents
        Start-Sleep -Milliseconds 250
        $final = Get-ChildItem $cap -Recurse -Filter final.bmp -ErrorAction SilentlyContinue | Select-Object -First 1
        if ($final) { break }
    }
    if (-not $final) { "${t}s: no frame (the game is not presenting)"; continue }
    Start-Sleep -Milliseconds 300
    $img = [System.Drawing.Image]::FromFile($final.FullName)
    $png = New-Object System.Drawing.Bitmap $img.Width, $img.Height, ([System.Drawing.Imaging.PixelFormat]::Format24bppRgb)
    $g = [System.Drawing.Graphics]::FromImage($png); $g.DrawImage($img, 0, 0, $img.Width, $img.Height)
    $png.Save((Join-Path $root "analysis\$Name-$t.png")); $g.Dispose(); $img.Dispose(); $png.Dispose()
    Copy-Item (Join-Path $final.DirectoryName 'frame.txt') (Join-Path $root "analysis\$Name-$t.frame.txt") -ErrorAction SilentlyContinue   # that frame's draw list
    "${t}s: saved analysis\$Name-$t.png"
}
Update-Mine
if (-not $Keep) { foreach ($id in $mine) { Stop-Process -Id $id -Force -ErrorAction SilentlyContinue } ; Wait-Process -Id @($mine) -Timeout 15 -ErrorAction SilentlyContinue }
