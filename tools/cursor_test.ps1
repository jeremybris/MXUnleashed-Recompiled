# Starts the game in a display mode and prints whether the mouse cursor shows over it: playing, with the settings panel
# open and closed again, and after a change of focus. Moves the mouse for a few seconds. The settings come back at the end.
param([string]$Mode = 'borderless')
$dir = Join-Path (Split-Path $PSScriptRoot) 'out\build\release'; $set = "$dir\settings.toml"
if (Get-Process MXUnleashed -ErrorAction SilentlyContinue) { 'the game is already running: left alone'; exit 1 }
Add-Type @'
using System; using System.Runtime.InteropServices;
public static class C {
 [StructLayout(LayoutKind.Sequential)] public struct P { public int X, Y; }
 [StructLayout(LayoutKind.Sequential)] public struct R { public int L, T, R_, B; }
 [StructLayout(LayoutKind.Sequential)] public struct I { public int size, flags; public IntPtr cur; public P at; }
 [DllImport("user32")] public static extern bool GetCursorInfo(ref I i);
 [DllImport("user32")] public static extern bool SetCursorPos(int x, int y);
 [DllImport("user32")] public static extern bool GetWindowRect(IntPtr h, out R r);
 [DllImport("user32")] public static extern IntPtr GetForegroundWindow();
 [DllImport("user32")] public static extern bool SetForegroundWindow(IntPtr h);
 [DllImport("user32")] public static extern bool ShowWindow(IntPtr h, int c);
 [DllImport("user32")] public static extern bool SetProcessDPIAware();
 [DllImport("user32")] public static extern bool PostMessage(IntPtr h, uint m, IntPtr w, IntPtr l);
 [DllImport("user32")] public static extern int GetSystemMetrics(int i);
 [DllImport("user32")] public static extern IntPtr GetCursor();
 [DllImport("user32")] public static extern bool AttachThreadInput(uint a, uint b, bool on);
 [DllImport("user32")] public static extern uint GetWindowThreadProcessId(IntPtr h, out uint pid);
 [DllImport("kernel32")] public static extern uint GetCurrentThreadId();
 // the cursor the window's own thread has set: true even where Windows draws none (no mouse, a remote session)
 public static IntPtr Of(IntPtr h) {
  uint pid, t = GetWindowThreadProcessId(h, out pid), me = GetCurrentThreadId();
  if (!AttachThreadInput(me, t, true)) return new IntPtr(-1);
  IntPtr c = GetCursor(); AttachThreadInput(me, t, false); return c;
 }
 public static string Front() { uint pid; GetWindowThreadProcessId(GetForegroundWindow(), out pid);
  try { return System.Diagnostics.Process.GetProcessById((int)pid).ProcessName; } catch { return "?"; } }
 public static I Get() { I i = new I(); i.size = Marshal.SizeOf(i); GetCursorInfo(ref i); return i; }
}
'@
[void][C]::SetProcessDPIAware()
$keep = [IO.File]::ReadAllText($set); $start = [C]::Get().at
[IO.File]::WriteAllText($set, "display_mode = `"$Mode`"`nwidth = $(if ($Mode -eq 'windowed') {1280} else {0})`nheight = $(if ($Mode -eq 'windowed') {720} else {0})`nhdr_output = false`npause_on_focus_loss = false`n")
function Say($what, $move) {
    if ($move) { foreach ($d in 0..3) { [void][C]::SetCursorPos($script:x + $d * 5, $script:y); Start-Sleep -Milliseconds 60 } }
    Start-Sleep -Milliseconds 400
    $c = if ($script:h -ne [IntPtr]::Zero) { [C]::Of($script:h) } else { [C]::Get().cur }; $at = [C]::Get().at
    '{0,-30} game cursor {1,-7} in front: {2}  mouse at {3},{4}' -f $what, $(if ($c -eq -1) {'?'} elseif ($c -eq [IntPtr]::Zero) {'hidden'} else {'SHOWN'}), [C]::Front(), $at.X, $at.Y
}
$script:h = [IntPtr]::Zero; $script:x = $start.X; $script:y = $start.Y; "mouse present $([C]::GetSystemMetrics(19)), remote session $([C]::GetSystemMetrics(0x1000))"
$p = Start-Process "$dir\MXUnleashed.exe" -WorkingDirectory $dir -PassThru
try {
    foreach ($n in 1..40) { Start-Sleep -Milliseconds 250; $p.Refresh(); $h = $p.MainWindowHandle; if ($h -ne 0) { break } }
    Start-Sleep 5; $p.Refresh(); $h = $p.MainWindowHandle
    foreach ($n in 1..4) { if ([C]::GetForegroundWindow() -eq $h) { break }; [void][C]::ShowWindow($h, 6); Start-Sleep -Milliseconds 700; [void][C]::ShowWindow($h, 9); Start-Sleep 1 }
    $r = New-Object C+R; [void][C]::GetWindowRect($h, [ref]$r); "window $($r.L),$($r.T) $($r.R_ - $r.L)x$($r.B - $r.T)"
    $x = [int](($r.L + $r.R_) / 2); $y = [int](($r.T + $r.B) / 2)
    Say 'playing, mouse moved' $true
    [void][C]::PostMessage($h, 0x104, [IntPtr]0x79, [IntPtr]0); Say 'panel opened, mouse still' $false
    Say 'panel open, mouse moved' $true
    [void][C]::PostMessage($h, 0x104, [IntPtr]0x79, [IntPtr]0); Say 'panel closed, mouse still' $false
    Say 'panel closed, mouse moved' $true
    [void][C]::ShowWindow($h, 6); Start-Sleep 1; Say 'game minimized' $true
    [void][C]::ShowWindow($h, 9); Start-Sleep 1; Say 'game back, mouse still' $false
} finally {
    Stop-Process -Id $p.Id -Force -ErrorAction SilentlyContinue; [void]$p.WaitForExit(8000)
    [IO.File]::WriteAllText($set, $keep); [void][C]::SetCursorPos($start.X, $start.Y)
}
