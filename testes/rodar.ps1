# Compila e roda os testes, as duas metades ao mesmo tempo. Uso: rodar.ps1 <pasta para as imagens>
param([Parameter(Mandatory)][string]$Pasta)
$raiz = Split-Path $PSScriptRoot
$vs = & "${env:ProgramFiles(x86)}\Microsoft Visual Studio\Installer\vswhere.exe" -products * -version '[17,18)' -property installationPath | Select-Object -First 1
$cmake = "$vs\Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin\cmake.exe"
$r = & $cmake --build "$raiz\build" --config Release --target teste
if ($LASTEXITCODE -ne 0) { $r | Select-String 'error' | Select-Object -First 16 | ForEach-Object { $_.Line.Replace($raiz, '') }; 'NAO COMPILOU'; exit 1 }
New-Item -ItemType Directory -Force $Pasta, "$Pasta\perfil" | Out-Null
$env:PATH = "C:\Program Files\obs-studio\bin\64bit;$env:PATH"
$env:QT_PLUGIN_PATH = 'C:\Program Files\obs-studio\bin\64bit'
$servidores = @(
	Start-Process python -ArgumentList "`"$PSScriptRoot\eco.py`" 48123" -WindowStyle Hidden -PassThru
	Start-Process python -ArgumentList "`"$PSScriptRoot\api.py`" 48124" -WindowStyle Hidden -PassThru -RedirectStandardError "$Pasta\api.txt"
)
Start-Sleep 1
$exe = "$raiz\build\Release\teste.exe"
$metades = @(
	Start-Process $exe -ArgumentList "48123 `"$Pasta`"" -WindowStyle Hidden -PassThru -RedirectStandardOutput "$Pasta\geral.txt" -RedirectStandardError "$Pasta\geral-erros.txt"
	Start-Process $exe -ArgumentList "contas 48124 `"$Pasta\perfil`"" -WindowStyle Hidden -PassThru -RedirectStandardOutput "$Pasta\contas.txt" -RedirectStandardError "$Pasta\contas-erros.txt"
)
foreach ($m in $metades) { $null = $m.Handle; if (-not $m.WaitForExit(90000)) { 'PASSOU DO TEMPO'; Stop-Process -Id $m.Id -Force } }
$servidores | ForEach-Object { Stop-Process -Id $_.Id -Force -ErrorAction SilentlyContinue }
foreach ($n in 'geral', 'contas') { "== $n"; Get-Content "$Pasta\$n.txt" -Encoding utf8 }
"saidas: $($metades[0].ExitCode) e $($metades[1].ExitCode)"
Get-Content "$Pasta\api.txt" -ErrorAction SilentlyContinue | Select-Object -Last 8
exit 0
