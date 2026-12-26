# Compila o plugin. Gera obs.lib e obs-frontend-api.lib a partir do OBS instalado, sem recompilar o OBS.
$ErrorActionPreference = 'Stop'; $aqui = $PSScriptRoot; $obs = 'C:\Program Files\obs-studio\bin\64bit'
$vs = & "${env:ProgramFiles(x86)}\Microsoft Visual Studio\Installer\vswhere.exe" -products * -version '[17,18)' -property installationPath
if (-not $vs) { 'SEM COMPILADOR'; exit 1 }
$bin = (Get-ChildItem "$vs\VC\Tools\MSVC" | Sort-Object Name | Select-Object -Last 1).FullName + '\bin\Hostx64\x64'
$cmake = "$vs\Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin\cmake.exe"
$lib = "$aqui\dependencias\lib-obs"; New-Item -ItemType Directory -Force $lib | Out-Null
foreach ($n in 'obs', 'obs-frontend-api') {
	$nomes = & "$bin\dumpbin.exe" /nologo /exports "$obs\$n.dll" | ForEach-Object { if ($_ -match '^\s+\d+\s+[0-9A-F]+\s+[0-9A-F]{8}\s+(\S+)') { $Matches[1] } }
	if ($nomes.Count -lt 50) { "POUCAS FUNCOES EM $n"; exit 1 }
	[IO.File]::WriteAllLines("$lib\$n.def", @("LIBRARY $n", 'EXPORTS') + ($nomes | ForEach-Object { "  $_" }))
	& "$bin\lib.exe" /nologo "/def:$lib\$n.def" "/out:$lib\$n.lib" /machine:x64 | Out-Null
	"$n.lib com $($nomes.Count) funcoes"
}
& $cmake -S $aqui -B "$aqui\build" -G 'Visual Studio 17 2022' -A x64 | Select-Object -Last 4
if ($LASTEXITCODE) { 'FALHOU AO CONFIGURAR'; exit 1 }
& $cmake --build "$aqui\build" --config Release -- /nologo /v:minimal
if ($LASTEXITCODE) { 'FALHOU AO COMPILAR'; exit 1 }
'COMPILADO: ' + (Get-Item "$aqui\build\Release\squelch-panel.dll").Length + ' bytes'