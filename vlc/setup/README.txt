Xbox One TV Tuner for VLC
=========================

Tuner: Xbox One Digital TV Tuner (Microsoft, USB 045E:02D5).
Requires 64-bit VLC 3.0.x.

HOW TO WATCH TV
1. Open VLC.
2. Media -> Open Capture Device.
3. Capture mode: "TV - digital".
4. Choose DVB-T, DVB-T2 or DVB-C.
5. Enter the frequency in kHz (for example 610000).
   - DVB-T/T2: bandwidth 8 MHz (7 MHz for some VHF channels).
   - DVB-C: symbol rate (for example 6900000) and modulation.
     DVB-C has not been tested on a real cable network yet.
6. Click Play.
7. Pick the channel from Playback -> Program.

FIRMWARE
The folder <VLC>\plugins\access needs:
- dvb-usb-dib0700-1.20.fw (installed by the setup);
- dvb-demod-mn88472-02.fw (2005 bytes, not redistributable).
  Put it IN THE SAME FOLDER as the setup (after extracting the zip):
  the setup finds it, checks it and copies it. Otherwise pick it with
  "Browse..." or copy it by hand later.

DRIVER
The setup assigns Microsoft's WinUSB driver to the tuner, as Zadig did.
To do so it creates, on this computer only, a certificate valid for code
signing only, and adds it to "Trusted Root Certification Authorities" and
"Trusted Publishers". It signs the driver package catalog with it and
immediately destroys the private key: the certificate cannot sign anything
else.
No non-Microsoft kernel driver is installed. Secure Boot and driver
signature enforcement stay enabled.
Uninstalling (Settings -> Installed apps) removes the plugin, the driver
package and the certificate.

If this project's test BDA driver was installed, the setup replaces it on
the tuner: the tuner then works in VLC and no longer in BDA programs. The
BDA driver can be reassigned from Device Manager -> Update driver.

TROUBLESHOOTING
- Setup log: C:\Program Files\Xbox One TV Tuner VLC\setup.log
- VLC log: Tools -> Messages, verbosity 2, filter "xboxtuner".
