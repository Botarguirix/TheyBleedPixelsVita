# Instala un VPK en el Vita3K de ESTE proyecto (work\vita3k), lo lanza, captura su ventana y cierra solo ese proceso.
# Uso: pwsh tools\vita3k.ps1 [-Segundos 60] [-Teclas '300:start,360:cross'] [-Fotos '290,600'] [-Nombre titulo] [-Dejar]
param([int]$Segundos = 60, [string]$Teclas = '', [string]$Fotos = '', [string]$Nombre = 'v3k', [string]$Fin = '', [switch]$Dejar, [switch]$SinInstalar, [switch]$Jugar)
$ErrorActionPreference = 'Stop'
$r = Split-Path $PSScriptRoot; $v = "$r\work\vita3k"; $id = $Jugar ? 'TBPX00001' : 'TBPX00002'; $vpk = $Jugar ? 'tbp' : 'tbp_pruebas'; $app = "$v\fs\ux0\app\$id"; $datos = "$v\fs\ux0\data\theybleedpixels"; $reg = "$datos\log.txt"
New-Item -ItemType Directory -Force $app, $datos, "$r\work\capturas" | Out-Null
if (-not $SinInstalar) { Add-Type -AssemblyName System.IO.Compression.FileSystem; [IO.Compression.ZipFile]::ExtractToDirectory("$r\build\vita\$vpk.vpk", $app, $true) }
Remove-Item "$datos\shot-*.bmp", $reg -ErrorAction SilentlyContinue
foreach ($x in @(@('keys.txt', $Teclas), @('shots.txt', $Fotos))) { if ($x[1]) { [IO.File]::WriteAllText("$datos\$($x[0])", $x[1]) } else { Remove-Item "$datos\$($x[0])" -ErrorAction SilentlyContinue } }
$p = Start-Process "$v\emu\Vita3K.exe" -ArgumentList '--keep-config', '--frontend', 'sdl', '-c', "`"$v\config.yml`"", '-r', $id -WorkingDirectory "$v\emu" -PassThru -RedirectStandardOutput "$v\salida.log" -RedirectStandardError "$v\error.log"
for ($i = 0; $i -lt $Segundos -and -not $p.HasExited; $i++) { Start-Sleep 1; if ($Fin -and (Select-String -Quiet -SimpleMatch $Fin "$v\salida.log" -ErrorAction SilentlyContinue)) { Start-Sleep 1; break } }
if ($p.HasExited) { "SE CERRO SOLO (codigo $($p.ExitCode)) a los $i s" } else {
    "vivo a los $i s"
    Add-Type -AssemblyName System.Drawing
    Add-Type 'using System; using System.Runtime.InteropServices; public class VtCap { public struct R{public int l,t,r,b;} [DllImport("user32.dll")] public static extern bool GetClientRect(IntPtr h,out R r); [DllImport("user32.dll")] public static extern bool PrintWindow(IntPtr h,IntPtr d,uint f); [DllImport("user32.dll")] public static extern bool SetProcessDPIAware(); }'
    [void][VtCap]::SetProcessDPIAware(); $p.Refresh(); $c = New-Object VtCap+R; [void][VtCap]::GetClientRect($p.MainWindowHandle, [ref]$c)
    if ($c.r -gt 0) { $b = [Drawing.Bitmap]::new($c.r, $c.b); $g = [Drawing.Graphics]::FromImage($b); $d = $g.GetHdc(); [void][VtCap]::PrintWindow($p.MainWindowHandle, $d, 3); $g.ReleaseHdc($d); $b.Save("$r\work\capturas\$Nombre.png"); "captura: work\capturas\$Nombre.png" }
    if ($Dejar) { "sigue abierto, PID $($p.Id)" } else { Stop-Process -Id $p.Id }
}
Select-String -SimpleMatch 'TBP|' "$v\salida.log" | Select-Object -Last 40 | ForEach-Object { $_.Line -replace '^.*TBP\|', '' }
