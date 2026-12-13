<#
  xboxtuner-probe.ps1 - Fase 0 (sola lettura) per lo Xbox One Digital TV Tuner (USB 045E:02D5)

  COSA FA (solo letture):
    1. Informazioni di sistema (versione Windows/PowerShell).
    2. Elenca i nodi PnP del dispositivo 045E:02D5 e le loro proprieta'
       (Hardware ID, Compatible ID, driver/servizio, problem code, posizione, parent).
    3. Chiede all'hub USB a cui e' collegato (come fa USBView):
         - informazioni di connessione (velocita', descrittore del dispositivo)
         - descrittore di configurazione completo (interfacce, alternate setting, endpoint)
         - stringhe USB (produttore, prodotto, seriale, interfacce)

  COSA NON FA:
    - NON installa driver, NON modifica il sistema, NON invia comandi vendor al tuner.

  USO (PowerShell normale, non serve amministratore):
    powershell -NoProfile -ExecutionPolicy Bypass -File .\xboxtuner-probe.ps1

  Il risultato viene mostrato a schermo e salvato in "xboxtuner-probe.txt" sul Desktop.
#>

$ErrorActionPreference = 'Continue'
$VidPid  = 'VID_045E&PID_02D5'
$HubGuid = '{f18a0e88-c30c-11d0-8815-00a0c906bed8}'   # GUID_DEVINTERFACE_USB_HUB

$desktop = [Environment]::GetFolderPath('Desktop')
if (-not $desktop) { $desktop = $PWD.Path }
$outFile = Join-Path $desktop 'xboxtuner-probe.txt'
try { Start-Transcript -Path $outFile -Force | Out-Null } catch { Write-Host "Transcript non disponibile: $_" }

function Hex([byte[]]$b) { if ($null -eq $b -or $b.Length -eq 0) { return '' }; ($b | ForEach-Object { $_.ToString('X2') }) -join ' ' }

Add-Type -TypeDefinition @'
using System;
using System.Runtime.InteropServices;
using Microsoft.Win32.SafeHandles;
public static class XbtUsb {
    [DllImport("kernel32.dll", SetLastError = true, CharSet = CharSet.Unicode)]
    public static extern SafeFileHandle CreateFile(string name, uint access, uint share,
        IntPtr sa, uint disposition, uint flags, IntPtr template);
    [DllImport("kernel32.dll", SetLastError = true)]
    static extern bool DeviceIoControl(SafeFileHandle h, uint code, byte[] inBuf, int inSize,
        byte[] outBuf, int outSize, out int returned, IntPtr overlapped);
    public static int LastError;
    public static byte[] Ioctl(SafeFileHandle h, uint code, byte[] buf) {
        byte[] o = (byte[])buf.Clone();
        int ret;
        if (!DeviceIoControl(h, code, buf, buf.Length, o, o.Length, out ret, IntPtr.Zero)) {
            LastError = Marshal.GetLastWin32Error();
            return null;
        }
        LastError = 0;
        byte[] r = new byte[ret];
        Array.Copy(o, r, ret);
        return r;
    }
}
'@

# CTL_CODE(FILE_DEVICE_USB=0x22, fn, METHOD_BUFFERED, FILE_ANY_ACCESS)
$IOCTL_USB_GET_NODE_CONNECTION_INFORMATION_EX  = [uint32]0x220448   # fn 274
$IOCTL_USB_GET_DESCRIPTOR_FROM_NODE_CONNECTION = [uint32]0x220410   # fn 260

function Get-UsbDescriptor($hub, [uint32]$port, [int]$type, [int]$index, [int]$langId, [int]$length) {
    # USB_DESCRIPTOR_REQUEST (packed): ULONG ConnectionIndex; 8 byte setup packet; data
    $buf = New-Object byte[] (12 + $length)
    [BitConverter]::GetBytes($port).CopyTo($buf, 0)
    $buf[4]  = 0x80                      # bmRequestType: device-to-host
    $buf[5]  = 0x06                      # GET_DESCRIPTOR
    $buf[6]  = [byte]$index              # wValue low  = indice
    $buf[7]  = [byte]$type               # wValue high = tipo
    $buf[8]  = [byte]($langId -band 0xFF)
    $buf[9]  = [byte](($langId -shr 8) -band 0xFF)
    $buf[10] = [byte]($length -band 0xFF)
    $buf[11] = [byte](($length -shr 8) -band 0xFF)
    $r = [XbtUsb]::Ioctl($hub, $IOCTL_USB_GET_DESCRIPTOR_FROM_NODE_CONNECTION, $buf)
    if ($null -eq $r) { Write-Host ("    [errore IOCTL descrittore tipo {0} indice {1}: Win32 {2}]" -f $type, $index, [XbtUsb]::LastError); return $null }
    if ($r.Length -le 12) { return $null }
    $data = New-Object byte[] ($r.Length - 12)
    [Array]::Copy($r, 12, $data, 0, $data.Length)
    return ,$data
}

function Get-UsbString($hub, [uint32]$port, [int]$index, [int]$langId) {
    if ($index -eq 0) { return '(nessuna)' }
    $d = Get-UsbDescriptor $hub $port 3 $index $langId 255
    if ($null -eq $d -or $d.Length -lt 2) { return '(non leggibile)' }
    $len = [Math]::Min([int]$d[0], $d.Length)
    if ($len -le 2) { return '' }
    return [Text.Encoding]::Unicode.GetString($d, 2, $len - 2)
}

Write-Host "===== xboxtuner-probe ====="
Write-Host ("Data: {0}" -f (Get-Date -Format 's'))
Write-Host ("Windows: {0} build {1}" -f [Environment]::OSVersion.VersionString, (Get-ItemProperty 'HKLM:\SOFTWARE\Microsoft\Windows NT\CurrentVersion' -ErrorAction SilentlyContinue).DisplayVersion)
Write-Host ("PowerShell: {0}  64bit: {1}" -f $PSVersionTable.PSVersion, [Environment]::Is64BitProcess)
Write-Host ""

# ---------- 1. Nodi PnP ----------
Write-Host "===== 1. Nodi PnP con $VidPid ====="
$devs = @(Get-PnpDevice -ErrorAction SilentlyContinue | Where-Object { $_.InstanceId -like "*$VidPid*" })
if ($devs.Count -eq 0) {
    Write-Host "NESSUN dispositivo $VidPid trovato (presente o passato)."
    Write-Host "Dispositivi Microsoft (VID_045E) presenti, per confronto:"
    Get-PnpDevice -PresentOnly -ErrorAction SilentlyContinue | Where-Object { $_.InstanceId -like '*VID_045E*' } |
        Format-Table Status, Class, FriendlyName, InstanceId -AutoSize -Wrap
}
$keys = 'DEVPKEY_Device_HardwareIds','DEVPKEY_Device_CompatibleIds','DEVPKEY_Device_BusReportedDeviceDesc',
        'DEVPKEY_Device_DeviceDesc','DEVPKEY_Device_Manufacturer','DEVPKEY_Device_Service','DEVPKEY_Device_Class',
        'DEVPKEY_Device_DriverInfPath','DEVPKEY_Device_DriverProvider','DEVPKEY_Device_DriverVersion',
        'DEVPKEY_Device_ProblemCode','DEVPKEY_Device_IsPresent','DEVPKEY_Device_LocationInfo',
        'DEVPKEY_Device_LocationPaths','DEVPKEY_Device_Address','DEVPKEY_Device_Parent','DEVPKEY_Device_Children'
foreach ($d in $devs) {
    Write-Host ("--- {0}" -f $d.InstanceId)
    Write-Host ("    Nome: {0} | Stato: {1} | Classe: {2} | Presente: {3}" -f $d.FriendlyName, $d.Status, $d.Class, $d.Present)
    foreach ($k in $keys) {
        $p = Get-PnpDeviceProperty -InstanceId $d.InstanceId -KeyName $k -ErrorAction SilentlyContinue
        if ($p -and $null -ne $p.Data -and "$($p.Data)" -ne '') { Write-Host ("    {0} = {1}" -f $k.Replace('DEVPKEY_Device_',''), (($p.Data) -join ' ; ')) }
    }
}
Write-Host ""

# ---------- 2. Descrittori USB tramite l'hub ----------
Write-Host "===== 2. Descrittori USB (letti dall'hub) ====="
$main = $devs | Where-Object { $_.Present -and $_.InstanceId -match '^USB\\VID_045E&PID_02D5\\' } | Select-Object -First 1
if (-not $main) {
    Write-Host "Dispositivo principale non presente: collegarlo e rieseguire lo script."
} else {
    $parent = (Get-PnpDeviceProperty -InstanceId $main.InstanceId -KeyName DEVPKEY_Device_Parent -ErrorAction SilentlyContinue).Data
    $port   = (Get-PnpDeviceProperty -InstanceId $main.InstanceId -KeyName DEVPKEY_Device_Address -ErrorAction SilentlyContinue).Data
    Write-Host "Hub (parent): $parent"
    Write-Host "Porta (ConnectionIndex): $port"
    $hubPath = '\\?\' + ($parent -replace '\\', '#') + '#' + $HubGuid
    Write-Host "Percorso hub: $hubPath"
    # Come USBView: GENERIC_WRITE, condivisione lettura/scrittura, OPEN_EXISTING. Solo IOCTL di lettura.
    $hub = [XbtUsb]::CreateFile($hubPath, [uint32]0x40000000, [uint32]3, [IntPtr]::Zero, [uint32]3, [uint32]0, [IntPtr]::Zero)
    if ($hub.IsInvalid) {
        Write-Host ("ERRORE: impossibile aprire l'hub (Win32 {0}). Riprovare da PowerShell come amministratore." -f [Runtime.InteropServices.Marshal]::GetLastWin32Error())
    } else {
        # --- informazioni di connessione ---
        $ci = New-Object byte[] (35 + 32 * 11)
        [BitConverter]::GetBytes([uint32]$port).CopyTo($ci, 0)
        $r = [XbtUsb]::Ioctl($hub, $IOCTL_USB_GET_NODE_CONNECTION_INFORMATION_EX, $ci)
        if ($null -eq $r) {
            Write-Host ("ERRORE informazioni di connessione: Win32 {0}" -f [XbtUsb]::LastError)
        } else {
            $speeds = @{ 0 = 'Low (1.5 Mb/s)'; 1 = 'Full (12 Mb/s)'; 2 = 'HIGH (480 Mb/s)'; 3 = 'Super (5 Gb/s)' }
            $dd = $r[4..21]
            Write-Host "--- Informazioni di connessione"
            Write-Host ("    Velocita': {0} (valore {1})" -f $speeds[[int]$r[23]], $r[23])
            Write-Host ("    Configurazione corrente: {0}  | Indirizzo USB: {1}  | Pipe aperte: {2}  | ConnectionStatus: {3}" -f $r[22], [BitConverter]::ToUInt16($r, 25), [BitConverter]::ToUInt32($r, 27), [BitConverter]::ToUInt32($r, 31))
            Write-Host "--- Device descriptor (raw): $(Hex $dd)"
            Write-Host ("    bcdUSB={0:X4} Class={1:X2} SubClass={2:X2} Protocol={3:X2} bMaxPacketSize0={4}" -f [BitConverter]::ToUInt16($r, 6), $r[8], $r[9], $r[10], $r[11])
            Write-Host ("    idVendor={0:X4} idProduct={1:X4} bcdDevice={2:X4} iManufacturer={3} iProduct={4} iSerial={5} bNumConfigurations={6}" -f [BitConverter]::ToUInt16($r, 12), [BitConverter]::ToUInt16($r, 14), [BitConverter]::ToUInt16($r, 16), $r[18], $r[19], $r[20], $r[21])
            $npipes = [BitConverter]::ToUInt32($r, 27)
            for ($p = 0; $p -lt $npipes -and (35 + $p * 11 + 7) -le $r.Length; $p++) {
                $o = 35 + $p * 11
                Write-Host ("    Pipe aperta {0}: EP=0x{1:X2} attr=0x{2:X2} maxpkt={3} interval={4}" -f $p, $r[$o + 2], $r[$o + 3], [BitConverter]::ToUInt16($r, $o + 4), $r[$o + 6])
            }

            # --- stringhe ---
            $lang = 0x0409
            $l = Get-UsbDescriptor $hub ([uint32]$port) 3 0 0 255
            if ($l -and $l.Length -ge 4) { $lang = [BitConverter]::ToUInt16($l, 2); Write-Host ("--- Lingue stringhe: {0}" -f (Hex $l)) }
            Write-Host ("    Manufacturer: {0}" -f (Get-UsbString $hub ([uint32]$port) $r[18] $lang))
            Write-Host ("    Product     : {0}" -f (Get-UsbString $hub ([uint32]$port) $r[19] $lang))
            Write-Host ("    Serial      : {0}" -f (Get-UsbString $hub ([uint32]$port) $r[20] $lang))

            # --- configurazioni ---
            $ncfg = [int]$r[21]; if ($ncfg -lt 1) { $ncfg = 1 }
            for ($c = 0; $c -lt $ncfg; $c++) {
                $hdr = Get-UsbDescriptor $hub ([uint32]$port) 2 $c 0 9
                if ($null -eq $hdr -or $hdr.Length -lt 4) { Write-Host "Configurazione $c non leggibile"; continue }
                $total = [BitConverter]::ToUInt16($hdr, 2)
                $cfg = Get-UsbDescriptor $hub ([uint32]$port) 2 $c 0 $total
                Write-Host ""
                Write-Host "--- Configurazione indice $c (wTotalLength=$total)"
                Write-Host "    RAW: $(Hex $cfg)"
                $i = 0
                while ($i -lt $cfg.Length) {
                    $len = [int]$cfg[$i]
                    if ($len -lt 2 -or ($i + $len) -gt $cfg.Length) { Write-Host "    [descrittore troncato/non valido all'offset $i]"; break }
                    $t = [int]$cfg[$i + 1]
                    switch ($t) {
                        2 { Write-Host ("    CONFIG: bNumInterfaces={0} bConfigurationValue={1} iConfiguration={2} bmAttributes=0x{3:X2} MaxPower={4}mA" -f $cfg[$i+4], $cfg[$i+5], $cfg[$i+6], $cfg[$i+7], (2 * $cfg[$i+8])) }
                        4 { Write-Host ("      INTERFACE: bInterfaceNumber={0} bAlternateSetting={1} bNumEndpoints={2} Class={3:X2} SubClass={4:X2} Protocol={5:X2} iInterface={6} '{7}'" -f $cfg[$i+2], $cfg[$i+3], $cfg[$i+4], $cfg[$i+5], $cfg[$i+6], $cfg[$i+7], $cfg[$i+8], (Get-UsbString $hub ([uint32]$port) $cfg[$i+8] $lang)) }
                        5 {
                            $addr = $cfg[$i+2]; $attr = $cfg[$i+3]; $mps = [BitConverter]::ToUInt16($cfg, $i + 4)
                            $dir = if ($addr -band 0x80) { 'IN' } else { 'OUT' }
                            $typ = @('Control','Isochronous','Bulk','Interrupt')[$attr -band 3]
                            Write-Host ("        ENDPOINT: bEndpointAddress=0x{0:X2} ({1} EP{2}) bmAttributes=0x{3:X2} ({4}) wMaxPacketSize={5} (size {6}, extra {7}) bInterval={8}" -f $addr, $dir, ($addr -band 0x0F), $attr, $typ, $mps, ($mps -band 0x7FF), (($mps -shr 11) -band 3), $cfg[$i+6])
                        }
                        11 { Write-Host ("      IAD: bFirstInterface={0} bInterfaceCount={1} Class={2:X2} SubClass={3:X2} Protocol={4:X2}" -f $cfg[$i+2], $cfg[$i+3], $cfg[$i+4], $cfg[$i+5], $cfg[$i+6]) }
                        default {
                            $seg = New-Object byte[] $len; [Array]::Copy($cfg, $i, $seg, 0, $len)
                            Write-Host ("      ALTRO descrittore tipo 0x{0:X2}: {1}" -f $t, (Hex $seg))
                        }
                    }
                    $i += $len
                }
            }

            # --- device qualifier (presente solo su dispositivi high-speed) ---
            $q = Get-UsbDescriptor $hub ([uint32]$port) 6 0 0 10
            if ($q) { Write-Host ""; Write-Host "--- Device qualifier: $(Hex $q)" }
        }
        $hub.Dispose()
    }
}

Write-Host ""
Write-Host "===== Fine. Output salvato in: $outFile ====="
try { Stop-Transcript | Out-Null } catch { }
