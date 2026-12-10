OPL3 emulator library for OPL3 GM VSTi by Zoltan Bacsko (Falcosoft)
version 2.3


Selectable OPL3-compatible backends
-----------------------------------

The `opl3-cqm` branch adds a fourth emulator to `opl3emu4v.dll`:

* 0: DOSBox OPL3 (default)
* 1: Nuked OPL3
* 2: ESFMu OPL3
* 3: Nuked CQM (Creative Quadratic Modulation)

All four use the existing OPL3 MIDI driver, shared patch banks, SBI/IBK customization,
controllers and voice allocation. ESFMu is used in OPL3-compatible mode; the
standalone native ESFM instrument remains on the `esfm-gm-vsti` branch.
No separate ESFM DLL or ESS native-mode bank is required here.

New cdecl exports are `opl3emu_setemulator(context, id)` (1 on success, 0 for an
invalid ID/context) and `opl3emu_getemulator(context)` (-1 for a null context).
The obsolete `opl3emu_usenukedopl3` export has been removed. Clients must use
`opl3emu_setemulator(context, id)` and the matching updated DLL.
Changing emulators stops current notes and restores the selected chip's OPL3
register setup, while retaining the selected bank and MIDI programs/controllers.
ESFMu renders at 49716 Hz and continuously resamples to the host rate; block
boundaries retain interpolation state. No additional 3x native-ESFM gain is used.

Nuked CQM uses the same fixed 49716 Hz native rate and keeps its internal
resampler state across render calls. Each context owns one cqm_t, including
its buffered register writes. The adapter queues ordinary writes at the current
native sample, separating opposite key edges by one sample without delaying
every controller write. Switching cores restores register setup immediately
on the reset chip. Existing IDs 0..2 retain their meanings.
CQM additionally caches register-derived pitch, attenuation, routing and
envelope parameters. Fixed envelope levels retain their exact key transitions
without recalculating zero steps. All 48 slot states and original noise/
pipeline sequencing are preserved. The cache is per context and does not
allocate during rendering or require newer compiler/CPU features.

No export or bank-sharing change is needed; clients select CQM using ID 3.
Use the matching plugin from its opl3-cqm branch. Its saved chunks retain
actual core IDs, while normalized host automation changes to four steps.

Build the existing `opl3emu_sol.sln` in VS 2005 (Release | Win32 or x64). The ESFMu and
Nuked CQM C files are compiled as C++ with scoped compatibility headers in
`vs2005/compat`; all other sources retain their original settings.
The x64 compiler/tools must be installed for an x64 build.

The solution and project format, compiler target and build configurations are
unchanged. No CMake, newer Visual Studio or additional build system is required.
Build the plugin with its original Delphi toolchain. The backend tests in
`tests/` cover all four engines; actual VS2005 and Delphi builds require those
compilers and have not been performed in the development environment.

ESFMu is by Kagamiin~ and contributors, based on Nuked OPL3 by Nuke.YKT.
Its upstream license and acknowledgements are included in `src/ESFMu/`.
See `THIRD_PARTY.md` for the vendored version and local modifications.


Voyetra Super SAPI banks and instrument-download SysEx
-----------------------------------------------------

Bank IDs are now 0 Fat Man, 1 Maui, 2 FMSynth, 3 Voyetra Super SAPI (factory),
4 Voyetra SysEx upload, and 5 Custom IBK. Custom remains last. Older saved
projects selecting bank 3 must be changed to bank 5 to retain Custom IBK.
The normalized host bank parameter also changes range from 0..3 to 0..5.
SBI loading accepts bank 5 for Custom and retains bank 3 as a legacy SBI-file
alias; this alias does not change the meaning of `opl3emu_setbank(context, 3)`.

The factory bank contains the 128 melodic instruments from the supplied
SAPI!OPL.DRV, matching OPL34OP.MID, together with the driver's percussion data.
Its four operators are two layered 2-op voices, with independent detuning and
software pitch modulation. Native OPL3 4-op linking remains disabled. The
original 10 ms control period is implemented in bounded rendering blocks,
including bank-defined pitch sweeps/waves, shared phases and gated effects.
Existing banks use their original MIDI/rendering path. The Voyetra bank works
with DOSBox, Nuked OPL3, ESFMu in OPL3 compatibility mode and Nuked CQM.

Voyetra uses three chip channels for the five hardware rhythm voices. The
remaining 15 channels serve the layered melodic instruments and melodic drum
patches: up to seven full two-layer notes per unit, with fewer when melodic
drum patches also need channels. Two synth units provide two independent pools.
The active-voice counter counts each 2-op layer and active hardware drum voice.
Rhythm key edges are separated in the audio stream so repeated and zero-tick
drum events can trigger. This does not change the old banks' rendering.

Supported download: `F0 03 30 01 09 pp <152 nibbles> F7` (159 bytes). Each packet
replaces one of 128 instruments, preserving all 76 decoded bytes, including names
and modulation settings. Invalid lengths/nibbles/programs are ignored atomically.
Bank 4 starts with the 128 two-operator instruments from OPL32OP.MID,
while bank 3 retains the factory OPL34OP.MID instruments. The second layer
of each default bank-4 instrument is muted and is not allocated, allowing
up to 15 melodic notes per unit before melodic drums consume channels.
Both banks use the same fixed percussion data.
Accepted uploads automatically select bank 4 and replace only the addressed
instrument; all other programs retain their current contents. OPL32OP.MID
and OPL34OP.MID are both supported. Fixed banks are never overwritten.
This implements instrument downloads, not the complete Voyetra SysEx command set.

Super SAPI volume uses `(effectiveVelocity >> 1) + (CC7 >> 1)`, followed by
expression and master attenuation. Each operator's bypass flag replaces only
its velocity input with 127; CC7 remains effective regardless of the flag.
Thus the organ carriers can ignore velocity, while bass/cello patches with
modulator-only flags retain velocity-sensitive carriers. The bank data and
other flags are unchanged. The half-sum curve is retained: CC7=0 alone does
not fully mute a sounding note. Use expression, master volume or All Sound
Off when silence is required.

The uploaded bank is private to each context and survives `opl3emu_init`, while
MIDI voices/controllers are reset normally. `opl3emu_getbank` returns the selected
bank. `opl3emu_get_sapibank(context, data, capacity)` returns 9728 after an upload,
or 0 if no private upload exists; NULL/short storage only queries the size.
`opl3emu_set_sapibank(context, data, 9728)` restores those bytes without selecting
a bank; NULL/0 resets the private bank to the OPL32OP.MID two-operator set. The plugin copies
this state to a newly enabled second unit and stores it in an optional VSP1
chunk extension. Old chunks remain readable; no-upload chunks retain 28 bytes.
Switching bank selections does not clear uploads.

This is instrument-bank playback in the plugin's MIDI framework, not a
bit-exact port of every controller, voice-stealing and timing behavior in the
original Windows driver. Audio comparison with real hardware remains useful.
Original Voyetra credits and extraction provenance are in THIRD_PARTY.md.


based on
OPL3 software synthesizer WinMM driver
======================================

Original code (C) 2011-2013 Alex Khokolov
Additions (C) 2013 dj.tuBIG/MaliceX (http://www.codingchords.com)
Customizations for VSTi (C) 2017 by Zoltan Bacsko (http://falcosoft.hu)
Distributed under LGPL

License
-------

LGPL parts:

Copyright (C) 2003, 2004, 2005, 2011 Dean Beeler, Jerome Fisher
Copyright (C) 2011, 2012 Dean Beeler, Jerome Fisher, Sergey V. Mikayev
Copyright (C) 2002-2013  The DOSBox Team

This library is free software; you can redistribute it and/or
modify it under the terms of the GNU Lesser General Public
License as published by the Free Software Foundation; either
version 2.1 of the License, or (at your option) any later version.

This library is distributed in the hope that it will be useful,
but WITHOUT ANY WARRANTY; without even the implied warranty of
MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU
Lesser General Public License for more details.

You should have received a copy of the GNU Lesser General Public
License along with this library; if not, write to the Free Software
Foundation, Inc., 51 Franklin Street, Fifth Floor, Boston, MA  02110-1301  USA

MS-LPL parts:

Copyright (c) 1996-2000 Microsoft Corporation.

Microsoft Limited Public License

This license governs use of code marked as “sample” or “example” available on this web site without a license agreement, as provided under the section above titled “NOTICE SPECIFIC TO SOFTWARE AVAILABLE ON THIS WEB SITE.” If you use such code (the “software”), you accept this license. If you do not accept the license, do not use the software.
1.Definitions

  The terms “reproduce,” “reproduction,” “derivative works,” and “distribution” have the same meaning here as under U.S. copyright law.

  A “contribution” is the original software, or any additions or changes to the software.

  A “contributor” is any person that distributes its contribution under this license.

  “Licensed patents” are a contributor’s patent claims that read directly on its contribution.
  
2.Grant of Rights

  A.Copyright Grant - Subject to the terms of this license, including the license conditions and limitations in section 3, each contributor grants you a non-exclusive, worldwide, royalty-free copyright license to reproduce its contribution, prepare derivative works of its contribution, and distribute its contribution or any derivative works that you create.
  
  B.Patent Grant - Subject to the terms of this license, including the license conditions and limitations in section 3, each contributor grants you a non-exclusive, worldwide, royalty-free license under its licensed patents to make, have made, use, sell, offer for sale, import, and/or otherwise dispose of its contribution in the software or derivative works of the contribution in the software.

3.Conditions and Limitations 
  
  A.No Trademark License- This license does not grant you rights to use any contributors’ name, logo, or trademarks.
  B.If you bring a patent claim against any contributor over patents that you claim are infringed by the software, your patent license from such contributor to the software ends automatically.
  C.If you distribute any portion of the software, you must retain all copyright, patent, trademark, and attribution notices that are present in the software.
  D.If you distribute any portion of the software in source code form, you may do so only under this license by including a complete copy of this license with your distribution.  If you distribute any portion of the software in compiled or object code form, you may only do so under a license that complies with this license.
  E.The software is licensed “as-is.” You bear the risk of using it. The contributors give no express warranties, guarantees or conditions.  You may have additional consumer rights under your local laws which this license cannot change. To the extent permitted under your local laws, the contributors exclude the implied warranties of merchantability, fitness for a particular purpose and non-infringement.
  F.Platform Limitation - The licenses granted in sections 2(A) and 2(B) extend only to the software or derivative works that you create that run on a Microsoft Windows operating system product.
  
