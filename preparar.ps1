# Baixa para dependencias/ o que falta para compilar: codigo do OBS, obs-deps e Qt (cerca de 330 MB).
$ErrorActionPreference = 'Stop'; $ProgressPreference = 'SilentlyContinue'; [Net.ServicePointManager]::SecurityProtocol = 'Tls12'
$deps = "$PSScriptRoot\dependencias"; $obs = '33.0.3'; $v = '2026-10-23'; $base = "https://github.com/obsproject/obs-deps/releases/download/$v"
$itens = @(
	@{ pasta = 'obs-studio'; pronto = "obs-studio-$obs\libobs\obs.h"; url = "https://github.com/obsproject/obs-studio/archive/refs/tags/$obs.zip" }
	@{ pasta = 'obs-deps'; pronto = 'include'; url = "$base/windows-deps-$v-x64.zip"; sha = '7508972a867a0ef68c26cd8bdba61fd999edd0a92fa9eb9585774de9bf51bfbe' }
	@{ pasta = 'qt6'; pronto = 'lib\cmake\Qt6'; url = "$base/windows-deps-qt6-$v-x64.zip"; sha = '78cd7a138464bb6edcdd3b85fcd63a5a7c69e369629963f3bc395bab74fb3f47' }
)
foreach ($i in $itens) {
	$destino = "$deps\$($i.pasta)"
	if (Test-Path "$destino\$($i.pronto)") { "$($i.pasta): ja esta pronto"; continue }
	New-Item -ItemType Directory -Force $destino | Out-Null
	$zip = "$deps\$($i.pasta).zip"; "$($i.pasta): baixando"
	Invoke-WebRequest $i.url -OutFile $zip -UseBasicParsing
	if ($i.sha -and (Get-FileHash $zip -Algorithm SHA256).Hash -ne $i.sha) { Remove-Item $zip; "$($i.pasta): ARQUIVO DIFERENTE DO ESPERADO, NADA FEITO"; exit 1 }
	Expand-Archive $zip $destino -Force; Remove-Item $zip
}
'PRONTO: agora rode compilar.ps1'