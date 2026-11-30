# =====================================================================
# Vertex Engine: prepara o ambiente Android no Windows (x64) e testa.
#
#   powershell -ExecutionPolicy Bypass -File Tools\android\setup_android.ps1
#
# Mesmo que o setup_android.sh: JDK 17 (se nao houver 17-23), SDK
# command-line tools, platform-tools, build-tools 35.0.0, android-35,
# NDK 28.2.13676358, o CMake mais novo do SDK, licencas, variaveis do
# usuario (JAVA_HOME, ANDROID_HOME, ANDROID_SDK_ROOT, ANDROID_NDK_HOME,
# PATH) e o APK de teste (Tools\android\teste-minimo).
# Variaveis que ja existem nao sao trocadas; o PATH so ganha o que falta.
# =====================================================================
$ErrorActionPreference = 'Stop'
$ProgressPreference = 'SilentlyContinue'

$Aqui = Split-Path -Parent $MyInvocation.MyCommand.Path
$Projeto = Join-Path $Aqui 'teste-minimo'
$CmdlineZip = 'commandlinetools-win-11076708_latest.zip'
$Platform = 'platforms;android-35'
$BuildToolsVer = '35.0.0'
$NdkVer = '28.2.13676358'

function Passo($t) { Write-Host "`n== $t" -ForegroundColor Cyan }
function Ok($t)    { Write-Host "   ok  $t" -ForegroundColor Green }
function Falha($t) { Write-Host "`nERRO: $t" -ForegroundColor Red; exit 1 }

# ---------------------------------------------------------------------
Passo '1. Diagnostico'
$os = Get-CimInstance Win32_OperatingSystem
Write-Host "   sistema: $($os.Caption) $($os.Version)"
Write-Host "   processador: $env:PROCESSOR_ARCHITECTURE, $([Environment]::ProcessorCount) nucleos"
if ($env:PROCESSOR_ARCHITECTURE -ne 'AMD64') { Falha "o SDK/NDK do Windows e para x64 (aqui: $env:PROCESSOR_ARCHITECTURE)." }

$Sdk = if ($env:ANDROID_HOME) { $env:ANDROID_HOME } elseif ($env:ANDROID_SDK_ROOT) { $env:ANDROID_SDK_ROOT } else { Join-Path $env:LOCALAPPDATA 'Android\Sdk' }
New-Item -ItemType Directory -Force -Path $Sdk | Out-Null
$livre = [math]::Floor((Get-PSDrive ((Get-Item $Sdk).PSDrive.Name)).Free / 1GB)
Write-Host "   SDK em: $Sdk ($livre GB livres)"
if ($livre -lt 12) { Falha "pouco espaco: pede uns 12 GB livres (ha $livre GB)." }

foreach ($url in 'https://dl.google.com/android/repository/repository2-3.xml', 'https://maven.google.com/web/index.html', 'https://services.gradle.org/distributions/') {
    try { Invoke-WebRequest -UseBasicParsing -Uri $url -Method Head -TimeoutSec 20 | Out-Null; Ok "internet: $url" }
    catch { Falha "sem acesso a $url. O SDK, o NDK e o plugin Android vem desses enderecos." }
}

# ---------------------------------------------------------------------
Passo '2. Java (JDK 17 a 23)'
function VersaoJava($exe) {
    if (-not (Test-Path $exe)) { return 0 }
    $txt = (& $exe -version 2>&1 | Out-String)
    if ($txt -match 'version "(\d+)') { return [int]$Matches[1] } else { return 0 }
}
$JavaHome = $null
$candidatos = @()
if ($env:JAVA_HOME) { $candidatos += $env:JAVA_HOME }
$candidatos += Get-ChildItem 'C:\Program Files\Eclipse Adoptium', 'C:\Program Files\Java', 'C:\Program Files\Microsoft' -Directory -ErrorAction SilentlyContinue | ForEach-Object { $_.FullName }
foreach ($c in $candidatos) {
    $v = VersaoJava (Join-Path $c 'bin\java.exe')
    if ($v -ge 17 -and $v -le 23) { $JavaHome = $c; break }
}
if (-not $JavaHome) {
    Write-Host '   instalando o Temurin JDK 17 pelo winget...'
    winget install --id EclipseAdoptium.Temurin.17.JDK -e --accept-source-agreements --accept-package-agreements
    $JavaHome = (Get-ChildItem 'C:\Program Files\Eclipse Adoptium' -Directory | Where-Object Name -like 'jdk-17*' | Select-Object -First 1).FullName
    if (-not $JavaHome) { Falha 'o JDK 17 nao instalou.' }
}
$env:JAVA_HOME = $JavaHome
$env:Path = "$JavaHome\bin;$env:Path"
Ok "JAVA_HOME=$JavaHome"

# ---------------------------------------------------------------------
Passo '3. Android SDK command-line tools'
$SdkManager = Join-Path $Sdk 'cmdline-tools\latest\bin\sdkmanager.bat'
if (Test-Path $SdkManager) { Ok "ja existe: $SdkManager" }
else {
    $tmp = Join-Path $env:TEMP ('vx-android-' + [guid]::NewGuid())
    New-Item -ItemType Directory -Path $tmp | Out-Null
    Invoke-WebRequest -UseBasicParsing -Uri "https://dl.google.com/android/repository/$CmdlineZip" -OutFile "$tmp\$CmdlineZip"
    Expand-Archive "$tmp\$CmdlineZip" -DestinationPath $tmp
    New-Item -ItemType Directory -Force -Path (Join-Path $Sdk 'cmdline-tools') | Out-Null
    Move-Item "$tmp\cmdline-tools" (Join-Path $Sdk 'cmdline-tools\latest')
    Remove-Item -Recurse -Force $tmp
    Ok 'instalado'
}

Passo '4. Licencas'
$yes = ('y' + [Environment]::NewLine) * 30
$yes | & $SdkManager "--sdk_root=$Sdk" --licenses | Out-Null
Ok 'licencas aceitas'

Passo '5. Pacotes do SDK'
& $SdkManager "--sdk_root=$Sdk" --install 'cmdline-tools;latest' 'platform-tools' "build-tools;$BuildToolsVer" $Platform "ndk;$NdkVer"
if ($LASTEXITCODE -ne 0) { Falha 'o sdkmanager falhou (veja acima).' }
$cmakePkg = (& $SdkManager "--sdk_root=$Sdk" --list 2>$null | Select-String -Pattern 'cmake;\d+\.\d+\.\d+' -AllMatches | ForEach-Object { $_.Matches.Value } |
             Sort-Object { [version]($_ -replace 'cmake;', '') } -Unique | Select-Object -Last 1)
if (-not $cmakePkg) { Falha 'o sdkmanager nao listou nenhum CMake.' }
& $SdkManager "--sdk_root=$Sdk" --install $cmakePkg
$CmakeVer = $cmakePkg -replace 'cmake;', ''
Ok "instalados (CMake $CmakeVer)"

# ---------------------------------------------------------------------
Passo '6. Variaveis de ambiente (do usuario)'
$Ndk = Join-Path $Sdk "ndk\$NdkVer"
function Definir($nome, $valor) {
    $atual = [Environment]::GetEnvironmentVariable($nome, 'User')
    if ($atual -and $atual -ne $valor) { Write-Host "   $nome ja era '$atual': mantido" -ForegroundColor Yellow; Set-Item "env:$nome" $atual; return }
    [Environment]::SetEnvironmentVariable($nome, $valor, 'User'); Set-Item "env:$nome" $valor; Ok "$nome=$valor"
}
Definir 'JAVA_HOME' $JavaHome
Definir 'ANDROID_HOME' $Sdk
Definir 'ANDROID_SDK_ROOT' $Sdk
Definir 'ANDROID_NDK_HOME' $Ndk
Definir 'VERTEX_ANDROID_CMAKE' $CmakeVer
$userPath = [Environment]::GetEnvironmentVariable('Path', 'User')
$partes = @("$JavaHome\bin", "$Sdk\cmdline-tools\latest\bin", "$Sdk\platform-tools", "$Sdk\build-tools\$BuildToolsVer", "$Sdk\cmake\$CmakeVer\bin")
foreach ($p in $partes) {
    if (-not (($userPath -split ';') -contains $p)) { $userPath = ($userPath.TrimEnd(';') + ";$p").TrimStart(';'); Ok "PATH + $p" }
}
[Environment]::SetEnvironmentVariable('Path', $userPath, 'User')
$env:Path = ($partes -join ';') + ";$env:Path"

# ---------------------------------------------------------------------
Passo '7. Testes'
& java -version
& $SdkManager --version
& adb --version
& aapt2 version
if (-not (Test-Path "$Sdk\platforms\android-35\android.jar")) { Falha 'falta a platform android-35.' }
Select-String -Path "$Ndk\source.properties" -Pattern 'Pkg.Revision'
& "$Ndk\toolchains\llvm\prebuilt\windows-x86_64\bin\clang.exe" --version
& "$Sdk\cmake\$CmakeVer\bin\cmake.exe" --version
Push-Location $Projeto
& .\gradlew.bat --version
Pop-Location

Passo '8. Projeto de teste: APK'
"sdk.dir=$($Sdk -replace '\\', '\\')" | Set-Content -Encoding ASCII (Join-Path $Projeto 'local.properties')
Push-Location $Projeto
& .\gradlew.bat --no-daemon assembleDebug
$codigo = $LASTEXITCODE
Pop-Location
if ($codigo -ne 0) { Falha 'o Gradle falhou (veja acima).' }
$Apk = Join-Path $Projeto 'app\build\outputs\apk\debug\app-debug.apk'
if (-not (Test-Path $Apk)) { Falha "o APK nao apareceu em $Apk." }
Ok "APK criado: $Apk ($([math]::Round((Get-Item $Apk).Length / 1MB, 1)) MB)"
Add-Type -AssemblyName System.IO.Compression.FileSystem
$zip = [IO.Compression.ZipFile]::OpenRead($Apk)
$temArm = $zip.Entries | Where-Object FullName -eq 'lib/arm64-v8a/libvertexteste.so'
$zip.Dispose()
if (-not $temArm) { Falha 'o APK nao tem a biblioteca arm64-v8a.' }
Ok 'dentro do APK: lib/arm64-v8a/libvertexteste.so'
& "$Sdk\build-tools\$BuildToolsVer\apksigner.bat" verify $Apk
if ($LASTEXITCODE -eq 0) { Ok 'assinatura de depuracao valida (instalavel)' }

Passo 'Pronto'
Write-Host '   Abra um terminal novo para ter as variaveis.'
Write-Host "   Instalar no celular (depuracao USB ligada): adb install -r `"$Apk`""
