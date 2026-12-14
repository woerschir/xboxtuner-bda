# sign-test.ps1 - Firma di TEST del pacchetto driver (solo macchine/VM di prova).
#
# Cosa fa:   crea (una volta) un certificato di firma autofirmato, genera il
#            catalogo con Inf2Cat e firma xboxtuner.cat e xboxtuner.sys con signtool.
# Cosa NON fa: non installa il driver, non attiva il test-signing, non tocca
#            Secure Boot (regola di progetto n. 10: installazione sempre manuale).
#
# Requisiti: Windows 10/11 x64, PowerShell da amministratore, WDK installato
#            (Inf2Cat.exe e signtool.exe). Eseguire dalla cartella del pacchetto.

$ErrorActionPreference = 'Stop'
$here = Split-Path -Parent $MyInvocation.MyCommand.Path
Set-Location $here
$subject = 'CN=xboxtuner-bda TEST (non per distribuzione)'

function Find-Tool($name) {
    $kits = "${env:ProgramFiles(x86)}\Windows Kits\10\bin"
    $hit = Get-ChildItem -Path $kits -Recurse -Filter $name -ErrorAction SilentlyContinue |
        Where-Object { $_.FullName -match '\\x64\\|\\x86\\' } |
        Sort-Object FullName -Descending | Select-Object -First 1
    if (-not $hit) { throw "$name non trovato: installare il WDK (Windows Driver Kit)." }
    return $hit.FullName
}

$inf2cat  = Find-Tool 'Inf2Cat.exe'
$signtool = Find-Tool 'signtool.exe'
Write-Host "Inf2Cat : $inf2cat"
Write-Host "signtool: $signtool"

# 1) certificato di test (riusato se esiste gia')
$cert = Get-ChildItem Cert:\LocalMachine\My | Where-Object { $_.Subject -eq $subject } |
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

# 2) firma del .sys, poi catalogo (che include l'hash del .sys firmato), poi firma del .cat
& $signtool sign /v /fd sha256 /sm /s My /sha1 $cert.Thumbprint xboxtuner.sys
if ($LASTEXITCODE) { throw 'signtool (sys) fallito' }
Remove-Item -ErrorAction SilentlyContinue xboxtuner.cat
& $inf2cat /driver:$here /os:10_X64 /uselocaltime
if ($LASTEXITCODE) { throw 'Inf2Cat fallito' }
& $signtool sign /v /fd sha256 /sm /s My /sha1 $cert.Thumbprint xboxtuner.cat
if ($LASTEXITCODE) { throw 'signtool (cat) fallito' }

Write-Host ''
Write-Host 'Firma completata. Passi successivi (manuali, vedi README.md):'
Write-Host '  1. bcdedit /set testsigning on   (Secure Boot disattivato) e riavvio'
Write-Host '  2. copiare dvb-demod-mn88472-02.fw in C:\Windows\System32\drivers'
Write-Host '  3. Gestione dispositivi -> Aggiorna driver -> Sfoglia -> questa cartella'
