# sign-test.ps1 - Firma di TEST del pacchetto driver (solo macchine/VM di prova).
#
# Cosa fa:   crea (una volta) un certificato di firma autofirmato, genera il
#            catalogo con Inf2Cat e firma xboxtuner.cat e xboxtuner.sys con signtool.
# Cosa NON fa: non installa il driver, non attiva il test-signing, non tocca
#            Secure Boot (regola di progetto n. 10: installazione sempre manuale).
#
# Requisiti: Windows 10/11 x64, PowerShell da amministratore, WDK installato
#            (Inf2Cat.exe e signtool.exe). Eseguire dalla cartella del pacchetto.

# Percorsi espliciti facoltativi, se la ricerca automatica non trova gli strumenti:
#   .\sign-test.ps1 -Inf2Cat 'C:\...\Inf2Cat.exe' -SignTool 'C:\...\signtool.exe'
param([string]$Inf2Cat = '', [string]$SignTool = '')

$ErrorActionPreference = 'Stop'
$here = Split-Path -Parent $MyInvocation.MyCommand.Path
Set-Location $here
$subject = 'CN=xboxtuner-bda TEST (non per distribuzione)'

# Il driver e' compilato per x64: su Windows ARM64 (per esempio una VM su Mac
# con Apple Silicon) non puo' caricarsi in nessun caso.
$arch = $env:PROCESSOR_ARCHITECTURE
if ($env:PROCESSOR_ARCHITEW6432) { $arch = $env:PROCESSOR_ARCHITEW6432 }
if ($arch -ne 'AMD64') {
    throw "Windows $arch rilevato: il driver xboxtuner.sys e' solo x64 (AMD64). Serve una VM Windows x64."
}
# Il certificato sta nell'archivio del computer: serve PowerShell da amministratore.
$me = [Security.Principal.WindowsPrincipal][Security.Principal.WindowsIdentity]::GetCurrent()
if (-not $me.IsInRole([Security.Principal.WindowsBuiltInRole]::Administrator)) {
    throw 'Avviare PowerShell come amministratore (clic destro -> Esegui come amministratore).'
}

function Find-Tool([string]$name, [string]$given) {
    if ($given) {
        if (Test-Path $given) { return (Resolve-Path $given).Path }
        throw "$name indicato ma non trovato: $given"
    }
    # 1) gia' nel PATH (per esempio da un "Developer PowerShell")
    $cmd = Get-Command $name -ErrorAction SilentlyContinue | Select-Object -First 1
    if ($cmd) { return $cmd.Source }
    # 2) tutte le cartelle Windows Kits (WDK/SDK installano in posti diversi
    #    secondo la versione: bin\<versione>\x86, bin\x86, Tools\...)
    #    3) la cartella del pacchetto (per esempio i pacchetti NuGet
    #       Microsoft.Windows.WDK.x64 / Microsoft.Windows.SDK.BuildTools estratti qui)
    $roots = @("${env:ProgramFiles(x86)}\Windows Kits", "$env:ProgramFiles\Windows Kits", $here) |
        Where-Object { Test-Path $_ }
    $hits = foreach ($r in $roots) {
        Get-ChildItem -Path $r -Recurse -Filter $name -ErrorAction SilentlyContinue
    }
    $hits = @($hits | Where-Object { $_.FullName -notmatch '\\arm(64)?\\' })
    if ($hits.Count -eq 0) {
        throw "$name non trovato sotto 'Windows Kits'. Verificare l'installazione del WDK " +
              "(e dei Windows SDK Signing Tools per signtool) o passare -Inf2Cat/-SignTool."
    }
    # preferenza: x64, poi x86, poi il resto; a parita' la versione piu' recente
    $best = $hits | Sort-Object @{ Expression = {
            if ($_.FullName -match '\\x64\\') { 0 } elseif ($_.FullName -match '\\x86\\') { 1 } else { 2 } } },
        @{ Expression = { $_.FullName }; Descending = $true } | Select-Object -First 1
    return $best.FullName
}

# Se Inf2Cat o signtool mancano, scarica una volta i pacchetti NuGet ufficiali
# Microsoft (versione fissa, contenuto verificato) in .\tools ed estrae li'.
function Get-NuGetTools {
    $ver = '10.0.28000.3231'
    $tools = Join-Path $here 'tools'
    New-Item -ItemType Directory -Force -Path $tools | Out-Null
    foreach ($pkg in 'microsoft.windows.wdk.x64', 'microsoft.windows.sdk.buildtools') {
        $dest = Join-Path $tools $pkg
        if (Test-Path $dest) { continue }
        $zip = Join-Path $tools "$pkg.zip"
        $url = "https://api.nuget.org/v3-flatcontainer/$pkg/$ver/$pkg.$ver.nupkg"
        Write-Host "Scarico $pkg $ver da nuget.org..."
        $ProgressPreference = 'SilentlyContinue'   # Invoke-WebRequest e' lentissimo con la barra
        Invoke-WebRequest -UseBasicParsing -Uri $url -OutFile $zip
        Expand-Archive -Path $zip -DestinationPath $dest -Force
        Remove-Item $zip
    }
}
$needInf2Cat  = -not $Inf2Cat  -and -not (Get-Command Inf2Cat.exe  -ErrorAction SilentlyContinue)
$needSignTool = -not $SignTool -and -not (Get-Command signtool.exe -ErrorAction SilentlyContinue)
if ($needInf2Cat -or $needSignTool) {
    $kits = @("${env:ProgramFiles(x86)}\Windows Kits", "$env:ProgramFiles\Windows Kits", $here) |
        Where-Object { Test-Path $_ }
    $found = @(foreach ($k in $kits) {
        Get-ChildItem -Path $k -Recurse -Include Inf2Cat.exe, signtool.exe -ErrorAction SilentlyContinue })
    if (-not ($found | Where-Object Name -eq 'Inf2Cat.exe') -or
        -not ($found | Where-Object Name -eq 'signtool.exe')) { Get-NuGetTools }
}

$inf2cat  = Find-Tool 'Inf2Cat.exe' $Inf2Cat
# signtool e' facoltativo: se manca si usa Set-AuthenticodeSignature (integrato
# in PowerShell). Percorso di riserva, non ancora provato su questo driver.
$signtool = $null
try { $signtool = Find-Tool 'signtool.exe' $SignTool } catch {
    if ($SignTool) { throw }
    Write-Warning 'signtool.exe non trovato: uso Set-AuthenticodeSignature di PowerShell.'
}
Write-Host "Inf2Cat : $inf2cat"
Write-Host "signtool: $(if ($signtool) { $signtool } else { '(Set-AuthenticodeSignature)' })"

function Sign-File([string]$file) {
    if ($signtool) {
        # firma dal file .pfx: evita i problemi di selezione dall'archivio
        # ("No certificates were found that met all the given criteria")
        & $signtool sign /v /fd sha256 /f $pfx /p $pfxPass $file
        if ($LASTEXITCODE) { throw "signtool ($file) fallito" }
    } else {
        $r = Set-AuthenticodeSignature -FilePath (Join-Path $here $file) -Certificate $cert `
            -HashAlgorithm SHA256
        # 'UnknownError' qui puo' solo voler dire catena non verificabile; lo stato
        # reale si controlla sotto con Get-AuthenticodeSignature
        if (-not $r.SignerCertificate) { throw "Set-AuthenticodeSignature ($file) fallito: $($r.StatusMessage)" }
    }
    $v = Get-AuthenticodeSignature (Join-Path $here $file)
    Write-Host "  $file -> $($v.Status) ($($v.SignerCertificate.Subject))"
}

# 1) certificato di test (riusato se esiste gia')
$cert = Get-ChildItem Cert:\LocalMachine\My | Where-Object { $_.Subject -eq $subject -and $_.HasPrivateKey } |
    Select-Object -First 1
if (-not $cert) {
    Write-Host 'Creo il certificato di test...'
    $cert = New-SelfSignedCertificate -Type CodeSigningCert -Subject $subject `
        -CertStoreLocation Cert:\LocalMachine\My -KeyUsage DigitalSignature `
        -NotAfter (Get-Date).AddYears(2)
    $cer = Join-Path $here 'xboxtuner-test.cer'
    Export-Certificate -Cert $cert -FilePath $cer | Out-Null
    # fiducia locale, necessaria perche' Windows accetti la firma in test-signing
    Import-Certificate -FilePath $cer -CertStoreLocation Cert:\LocalMachine\Root | Out-Null
    Import-Certificate -FilePath $cer -CertStoreLocation Cert:\LocalMachine\TrustedPublisher | Out-Null
}
Write-Host "Certificato: $($cert.Thumbprint)"

# copia .pfx temporanea (password casuale) per signtool; cancellata alla fine
$pfx = Join-Path $env:TEMP 'xboxtuner-test.pfx'
$pfxPass = [guid]::NewGuid().ToString('N')
if ($signtool) {
    try {
        Export-PfxCertificate -Cert $cert -FilePath $pfx -Force `
            -Password (ConvertTo-SecureString $pfxPass -AsPlainText -Force) | Out-Null
    } catch {
        Write-Warning "Esportazione .pfx non riuscita ($($_.Exception.Message)): uso Set-AuthenticodeSignature."
        $signtool = $null
    }
}

# 2) firma del .sys, poi catalogo (che include l'hash del .sys firmato), poi firma del .cat
Sign-File xboxtuner.sys
Remove-Item -ErrorAction SilentlyContinue xboxtuner.cat
# Inf2Cat analizza TUTTA la cartella indicata: lo si fa girare su una copia che
# contiene solo i file del pacchetto (non la cartella tools con WDK/SDK).
$stage = Join-Path $env:TEMP 'xboxtuner-cat'
Remove-Item -Recurse -Force -ErrorAction SilentlyContinue $stage
New-Item -ItemType Directory -Path $stage | Out-Null
Copy-Item xboxtuner.inf, xboxtuner.sys, dvb-usb-dib0700-1.20.fw -Destination $stage
Write-Host 'Inf2Cat in corso (stampa dei puntini, attendere)...'
& $inf2cat /driver:$stage /os:10_X64 /uselocaltime
if ($LASTEXITCODE) { throw 'Inf2Cat fallito' }
Copy-Item (Join-Path $stage 'xboxtuner.cat') -Destination $here
Remove-Item -Recurse -Force $stage
Sign-File xboxtuner.cat
Remove-Item -ErrorAction SilentlyContinue $pfx

Write-Host ''
Write-Host 'Firma completata. Passi successivi (manuali, vedi README.md):'
Write-Host '  1. bcdedit /set testsigning on   (Secure Boot disattivato) e riavvio'
Write-Host '  2. copiare dvb-demod-mn88472-02.fw in C:\Windows\System32\drivers'
Write-Host '  3. Gestione dispositivi -> Aggiorna driver -> Sfoglia -> questa cartella'
