# install.ps1 - Copia il plugin VLC per lo Xbox One Digital TV Tuner (045E:02D5).
#
# Cosa fa:     copia libxboxtuner_plugin.dll e i firmware in <VLC>\plugins\access.
#              Il firmware del demodulatore (non incluso) viene copiato solo se
#              indicato con -DemodFirmware e se l'impronta SHA-256 e' riconosciuta.
# Cosa NON fa: non installa driver e non cambia il driver USB della chiavetta
#              (per WinUSB usare Zadig, vedi README.md).
#
# Uso (PowerShell da amministratore, nella cartella del pacchetto):
#   .\install.ps1 -DemodFirmware C:\percorso\dvb-demod-mn88472-02.fw
#   .\install.ps1 -VlcDir 'D:\VLC'            # se VLC non e' nel percorso standard
#   .\install.ps1 -Uninstall
param([string]$VlcDir = '', [string]$DemodFirmware = '', [switch]$Uninstall)

$ErrorActionPreference = 'Stop'
$me = [Security.Principal.WindowsPrincipal][Security.Principal.WindowsIdentity]::GetCurrent()
if (-not $me.IsInRole([Security.Principal.WindowsBuiltInRole]::Administrator)) {
    throw 'Serve PowerShell come amministratore (clic destro -> Esegui come amministratore): VLC e'' in Program Files.'
}
if (Get-Process vlc -ErrorAction SilentlyContinue) { throw 'Chiudere VLC prima di installare o rimuovere il plugin.' }
$here = Split-Path -Parent $MyInvocation.MyCommand.Path
$known = @{
    '7C5F7CD2675D0C69CAE61BC4F0A442D9A0F7907FDC16FBD4C2CA34AB6C8CB94E' = 2005
    '7BE4B8304B5FBF5330B7565B82A7BBC16C46850278782C639643056C2E9C6196' = 2012
}

if (-not $VlcDir) {
    foreach ($k in 'HKLM:\SOFTWARE\VideoLAN\VLC', 'HKLM:\SOFTWARE\WOW6432Node\VideoLAN\VLC') {
        $v = Get-ItemProperty -Path $k -Name InstallDir -ErrorAction SilentlyContinue
        if ($v -and (Test-Path (Join-Path $v.InstallDir 'vlc.exe'))) { $VlcDir = $v.InstallDir; break }
    }
}
if (-not $VlcDir) { $VlcDir = "$env:ProgramFiles\VideoLAN\VLC" }
if (-not (Test-Path (Join-Path $VlcDir 'vlc.exe'))) {
    throw "VLC non trovato in '$VlcDir'. Indicare la cartella con -VlcDir."
}
# Il plugin e' a 64 bit: VLC deve esserlo (in Program Files, non Program Files (x86))
$pe = [IO.File]::ReadAllBytes((Join-Path $VlcDir 'vlc.exe'))
$off = [BitConverter]::ToInt32($pe, 0x3C)
if ([BitConverter]::ToUInt16($pe, $off + 4) -ne 0x8664) {
    throw "Il VLC in '$VlcDir' non e' a 64 bit: serve VLC 3.0.x per Windows 64 bit."
}
$dest = Join-Path $VlcDir 'plugins\access'
$files = 'libxboxtuner_plugin.dll', 'dvb-usb-dib0700-1.20.fw', 'LICENSE.dib0700', 'dvb-demod-mn88472-02.fw'

if ($Uninstall) {
    foreach ($f in $files) { Remove-Item -ErrorAction SilentlyContinue (Join-Path $dest $f) }
    Write-Host "Plugin rimosso da $dest"
    return
}

Copy-Item (Join-Path $here 'libxboxtuner_plugin.dll') $dest -Force
Copy-Item (Join-Path $here 'dvb-usb-dib0700-1.20.fw') $dest -Force
Copy-Item (Join-Path $here 'LICENSE.dib0700') $dest -Force
Write-Host "Plugin copiato in $dest"

if ($DemodFirmware) {
    $h = (Get-FileHash -Algorithm SHA256 $DemodFirmware).Hash
    if (-not $known.ContainsKey($h)) { throw "Firmware non riconosciuto (SHA-256 $h): non copiato." }
    Copy-Item $DemodFirmware (Join-Path $dest 'dvb-demod-mn88472-02.fw') -Force
    Write-Host 'Firmware del demodulatore copiato (impronta riconosciuta).'
} elseif (-not (Test-Path (Join-Path $dest 'dvb-demod-mn88472-02.fw'))) {
    Write-Warning "Manca dvb-demod-mn88472-02.fw in $dest : rilanciare con -DemodFirmware <file>."
}
Write-Host 'Fatto. In VLC: Media -> Apri dispositivo di acquisizione -> TV - digitale.'
