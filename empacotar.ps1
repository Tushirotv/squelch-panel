# Cria em dist/ o zip para distribuir. O conteudo vai direto para C:\ProgramData\obs-studio\plugins
$ErrorActionPreference = 'Stop'; $aqui = $PSScriptRoot; $dll = "$aqui\build\Release\squelch-panel.dll"
if (-not (Test-Path $dll)) { 'PLUGIN AINDA NAO COMPILADO'; exit 1 }
$versao = [regex]::Match([IO.File]::ReadAllText("$aqui\CMakeLists.txt"), 'VERSION (\d+\.\d+\.\d+)').Groups[1].Value
$dist = "$aqui\dist"; $pasta = "$dist\squelch-panel"; $zip = "$dist\squelch-panel-$versao-windows-x64.zip"
if (Test-Path $pasta) { Remove-Item $pasta -Recurse -Force }
New-Item -ItemType Directory -Force $pasta | Out-Null
Copy-Item $dll, "$aqui\LICENSE" $pasta; Copy-Item "$aqui\data" $pasta -Recurse
# Zip com barras normais: o Compress-Archive do Windows PowerShell grava barras invertidas
Add-Type -AssemblyName System.IO.Compression, System.IO.Compression.FileSystem
if (Test-Path $zip) { Remove-Item $zip }
$z = [IO.Compression.ZipFile]::Open($zip, 'Create')
foreach ($f in Get-ChildItem $pasta -Recurse -File) { [void][IO.Compression.ZipFileExtensions]::CreateEntryFromFile($z, $f.FullName, $f.FullName.Substring($dist.Length + 1).Replace('\', '/')) }
$z.Dispose(); Remove-Item $pasta -Recurse -Force
"PACOTE: $zip"; "SHA256: $((Get-FileHash $zip).Hash)"