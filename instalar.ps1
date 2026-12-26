# Copia o plugin compilado para o OBS e abre o OBS (com -SemAbrir, so copia). So roda com ele fechado.
param([switch]$SemAbrir)
$aqui = $PSScriptRoot; $destino = "$env:ProgramData\obs-studio\plugins\squelch-panel"; $dll = "$aqui\build\Release\squelch-panel.dll"
if (Get-Process obs64 -ErrorAction SilentlyContinue) { 'OBS ABERTO, NADA FEITO: feche e rode de novo'; exit }
if (-not (Test-Path $dll)) { 'PLUGIN AINDA NAO COMPILADO'; exit }
try {
	New-Item -ItemType Directory -Force $destino -ErrorAction Stop | Out-Null
	Copy-Item $dll $destino -Force -ErrorAction Stop
	if (Test-Path "$destino\data") { Remove-Item "$destino\data" -Recurse -Force -ErrorAction Stop }
	Copy-Item "$aqui\data" $destino -Recurse -Force -ErrorAction Stop
} catch { 'FALHOU: ' + $_.Exception.Message; exit }
'PLUGIN INSTALADO'
if ($SemAbrir) { exit }
Start-Process 'C:\Program Files\obs-studio\bin\64bit\obs64.exe' -WorkingDirectory 'C:\Program Files\obs-studio\bin\64bit'
'OBS ABRINDO'