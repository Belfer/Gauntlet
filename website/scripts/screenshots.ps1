# Takes the website's screenshots from a build of the editor and the player, on Windows.
# Run it before every release, check the pictures and commit them: the release freezes the
# docs with the screenshots in docs/img/ (scripts/version-docs.mjs), so each version of the
# docs keeps its own.
#
#   powershell -ExecutionPolicy Bypass -File website/scripts/screenshots.ps1 [-Bin <folder>] [-Only editor,levels]
#
# -Bin is the folder with GauntletEditor.exe and Gauntlet.exe (by default the Release build
# in out/build/windows/Release). Each shot starts the program on the Gilded Sin project, sizes
# its window to 1600x900 (client area), waits and captures the window, so keep it visible
# and don't touch the mouse or keyboard while it runs. Pictures go to:
#   editor  the editor with the project open  -> static/media/editor.jpg, docs/img/editor.jpg
#   levels  four levels of the --bench tour   -> docs/img/levels.jpg (2x2)
# The demo pages' pictures (static/media/<demo>/) are picked by hand from play, as they show
# the game at its best rather than the engine as it is.
param(
    [string]$Bin = '',
    [string[]]$Only = @('editor', 'levels'),
    [int]$EditorWait = 25,
    # Where to click in the editor before the shot (in the window, at 1600x900), to select
    # something for the inspector to show: the hero in the scene view of editor-shot/.
    [int[]]$EditorClick = @(770, 330)
)

$ErrorActionPreference = 'Stop'
Add-Type -AssemblyName System.Drawing
Add-Type @'
using System;
using System.Runtime.InteropServices;
public static class Shot {
    [StructLayout(LayoutKind.Sequential)] public struct RECT { public int L, T, R, B; }
    [StructLayout(LayoutKind.Sequential)] public struct POINT { public int X, Y; }
    [DllImport("user32.dll")] public static extern bool GetClientRect(IntPtr h, out RECT r);
    [DllImport("user32.dll")] public static extern bool GetWindowRect(IntPtr h, out RECT r);
    [DllImport("user32.dll")] public static extern bool ClientToScreen(IntPtr h, ref POINT p);
    [DllImport("user32.dll")] public static extern bool SetWindowPos(IntPtr h, IntPtr after, int x, int y, int w, int hh, uint flags);
    [DllImport("user32.dll")] public static extern bool SetForegroundWindow(IntPtr h);
    [DllImport("user32.dll")] public static extern bool ShowWindow(IntPtr h, int cmd);
    [DllImport("user32.dll")] public static extern bool SetProcessDPIAware();
    [DllImport("user32.dll")] public static extern bool SetCursorPos(int x, int y);
    [DllImport("user32.dll")] public static extern void mouse_event(uint f, int x, int y, uint d, UIntPtr e);
}
'@
[Shot]::SetProcessDPIAware() | Out-Null

$site = Split-Path -Parent $PSScriptRoot
$root = Split-Path -Parent $site
if (-not $Bin) { $Bin = Join-Path $root 'out/build/windows/Release' }
$project = Join-Path $root 'demo/GildedSin.project'
$ShotW = 1600; $ShotH = 900

function Get-Window($proc, [int]$seconds = 60) {
    for ($i = 0; $i -lt $seconds * 4; $i++) {
        $proc.Refresh() # MainWindowHandle is cached until then
        if ($proc.HasExited) { throw "$($proc.ProcessName) exited early" }
        if ($proc.MainWindowHandle -ne [IntPtr]::Zero) { return $proc.MainWindowHandle }
        Start-Sleep -Milliseconds 250
    }
    throw "No window from $($proc.ProcessName)"
}

# Sizes the window so its client area is $W x $H, at the top left of the screen.
function Set-Size($h) {
    [Shot]::ShowWindow($h, 9) | Out-Null # SW_RESTORE
    $wr = New-Object Shot+RECT; $cr = New-Object Shot+RECT
    [Shot]::GetWindowRect($h, [ref]$wr) | Out-Null
    [Shot]::GetClientRect($h, [ref]$cr) | Out-Null
    $dw = ($wr.R - $wr.L) - $cr.R; $dh = ($wr.B - $wr.T) - $cr.B
    [Shot]::SetWindowPos($h, [IntPtr]::Zero, 0, 0, $ShotW + $dw, $ShotH + $dh, 0x0040) | Out-Null # SWP_SHOWWINDOW
    [Shot]::SetForegroundWindow($h) | Out-Null
}

function Get-Capture($h) {
    [Shot]::SetForegroundWindow($h) | Out-Null
    $cr = New-Object Shot+RECT; $p = New-Object Shot+POINT
    [Shot]::GetClientRect($h, [ref]$cr) | Out-Null
    if ($cr.R -ne $ShotW -or $cr.B -ne $ShotH) { Write-Warning "The window is $($cr.R)x$($cr.B), not ${ShotW}x${ShotH}" }
    [Shot]::ClientToScreen($h, [ref]$p) | Out-Null
    $bmp = New-Object System.Drawing.Bitmap($cr.R, $cr.B)
    $g = [System.Drawing.Graphics]::FromImage($bmp)
    $g.CopyFromScreen($p.X, $p.Y, 0, 0, $bmp.Size)
    $g.Dispose()
    return $bmp
}

$jpeg = [System.Drawing.Imaging.ImageCodecInfo]::GetImageEncoders() | Where-Object { $_.MimeType -eq 'image/jpeg' }
function Save-Jpeg($bmp, [string[]]$paths, [int]$width = 0) {
    $img = $bmp
    if ($width -gt 0 -and $bmp.Width -ne $width) {
        $height = [int]($bmp.Height * $width / $bmp.Width)
        $img = New-Object System.Drawing.Bitmap($width, $height)
        $g = [System.Drawing.Graphics]::FromImage($img)
        $g.InterpolationMode = [System.Drawing.Drawing2D.InterpolationMode]::HighQualityBicubic
        $g.DrawImage($bmp, 0, 0, $width, $height)
        $g.Dispose()
    }
    $params = New-Object System.Drawing.Imaging.EncoderParameters(1)
    $params.Param[0] = New-Object System.Drawing.Imaging.EncoderParameter([System.Drawing.Imaging.Encoder]::Quality, [long]88)
    foreach ($p in $paths) {
        New-Item -ItemType Directory -Force (Split-Path -Parent $p) | Out-Null
        $img.Save($p, $jpeg, $params)
        Write-Host "  $p"
    }
}

function Stop-App($proc) {
    if (-not $proc.HasExited) { $proc.CloseMainWindow() | Out-Null; if (-not $proc.WaitForExit(10000)) { $proc.Kill() } }
}

if ($Only -contains 'editor') {
    Write-Host 'Editor...'
    # The editor in the layout, camera and window size of scripts/editor-shot/, not yours:
    # your editor state (those files in demo/user/) is set aside for the shot and put back
    # after it. To change the shot, arrange the editor, close it and copy those files there.
    $userDir = Join-Path $root 'demo/user'
    $userFiles = @('imgui.ini', 'editor.json', 'system.json')
    $backup = Join-Path ([System.IO.Path]::GetTempPath()) ("gauntlet-shot-" + [guid]::NewGuid())
    New-Item -ItemType Directory -Force $backup | Out-Null
    foreach ($f in $userFiles) {
        $p = Join-Path $userDir $f
        if (Test-Path $p) { Copy-Item $p (Join-Path $backup $f) }
        Copy-Item -Force (Join-Path $PSScriptRoot "editor-shot/$f") $p
    }
    $proc = Start-Process (Join-Path $Bin 'GauntletEditor.exe') -ArgumentList "`"$project`"" -WorkingDirectory $Bin -PassThru
    try {
        $h = Get-Window $proc
        Set-Size $h
        Start-Sleep -Seconds $EditorWait
        $h = Get-Window $proc # the window the editor ends up with, once loaded
        Set-Size $h
        Start-Sleep -Seconds 2
        if ($EditorClick.Count -eq 2) {
            $p = New-Object Shot+POINT
            [Shot]::ClientToScreen($h, [ref]$p) | Out-Null
            [Shot]::SetCursorPos($p.X + $EditorClick[0], $p.Y + $EditorClick[1]) | Out-Null
            [Shot]::mouse_event(0x2, 0, 0, 0, [UIntPtr]::Zero); Start-Sleep -Milliseconds 80
            [Shot]::mouse_event(0x4, 0, 0, 0, [UIntPtr]::Zero)
            [Shot]::SetCursorPos($p.X + $ShotW + 50, $p.Y + 10) | Out-Null # out of the picture
        }
        Start-Sleep -Seconds 2
        $bmp = Get-Capture $h
        Save-Jpeg $bmp @((Join-Path $site 'static/media/editor.jpg'), (Join-Path $site 'docs/img/editor.jpg'))
    } finally {
        Stop-App $proc
        foreach ($f in $userFiles) {
            $saved = Join-Path $backup $f
            if (Test-Path $saved) { Copy-Item -Force $saved (Join-Path $userDir $f) } else { Remove-Item -Force -ErrorAction SilentlyContinue (Join-Path $userDir $f) }
        }
        Remove-Item -Recurse -Force $backup
    }
}

if ($Only -contains 'levels') {
    # The --bench tour (demo/assets/Scripts/director.wren, benchStops): each stop plays for
    # 2 s, then is measured for the given seconds. The player's log says when each level's
    # scene has loaded; each is captured a few seconds after.
    $stops = [ordered]@{ hall = 'main.scene'; crypt = 'crypt.scene'; sanctum = 'sanctum.scene'; breach = 'breach.scene' }
    $stopSeconds = 6
    $log = Join-Path $env:APPDATA 'GildedSin/log.txt'
    Write-Host 'Levels (the --bench tour)...'
    $started = Get-Date
    $proc = Start-Process (Join-Path $Bin 'Gauntlet.exe') -ArgumentList "`"$project`"", '--bench', $stopSeconds -WorkingDirectory $Bin -PassThru
    $shots = @()
    try {
        $h = Get-Window $proc
        Set-Size $h
        foreach ($name in $stops.Keys) {
            $pattern = "Loaded \[assets\]/.*\b$([regex]::Escape($stops[$name])):"
            for ($t = 0; $t -lt 240; $t++) {
                if ($proc.HasExited) { throw 'The player exited before the tour was over' }
                if ((Test-Path $log) -and (Get-Item $log).LastWriteTime -gt $started -and
                    (Get-Content -Raw $log) -match $pattern) { break }
                Start-Sleep -Milliseconds 250
            }
            Start-Sleep -Seconds 7 # past the level title (each stop lasts 2 + $stopSeconds s)
            $h = Get-Window $proc
            $shots += Get-Capture $h
        }
    } finally { Stop-App $proc }

    # docs/img/levels.jpg: the four, 2x2.
    $tw = 800; $th = [int]($tw * $ShotH / $ShotW)
    $grid = New-Object System.Drawing.Bitmap(($tw * 2), ($th * 2))
    $g = [System.Drawing.Graphics]::FromImage($grid)
    $g.InterpolationMode = [System.Drawing.Drawing2D.InterpolationMode]::HighQualityBicubic
    for ($i = 0; $i -lt $shots.Count; $i++) {
        $g.DrawImage($shots[$i], ($i % 2) * $tw, [math]::Floor($i / 2) * $th, $tw, $th)
    }
    $g.Dispose()
    Save-Jpeg $grid @((Join-Path $site 'docs/img/levels.jpg'))
}

Write-Host 'Done. Check the pictures, then commit them.'
