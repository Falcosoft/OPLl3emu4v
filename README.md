OPL3 emulator library for OPL3 GM VSTi by Zoltan Bacsko (Falcosoft)
version 2.2


ESFMu in OPL3 compatibility mode
--------------------------------

The `opl3-esfmu` branch adds a third emulator to `opl3emu4v.dll`:

* 0: DOSBox OPL3 (default)
* 1: Nuked OPL3
* 2: ESFMu OPL3

All three use the existing OPL3 MIDI driver, patch banks, SBI/IBK customization,
controllers and voice allocation. ESFMu is used in OPL3-compatible mode; the
standalone native ESFM instrument remains on the `esfm-gm-vsti` branch.
No separate ESFM DLL or ESS native-mode bank is required here.

New cdecl exports are `opl3emu_setemulator(context, id)` (1 on success, 0 for an
invalid ID/context) and `opl3emu_getemulator(context)` (-1 for a null context).
The original `opl3emu_usenukedopl3(context, bool)` export retains its 0/1 meaning.
Changing emulators stops current notes and restores the selected chip's OPL3
register setup, while retaining the selected bank and MIDI programs/controllers.
ESFMu renders at 49716 Hz and continuously resamples to the host rate; block
boundaries retain interpolation state. No additional 3x native-ESFM gain is used.

Build the existing `opl3emu_sol.sln` in VS 2005 (Release | Win32 or x64). The two
ESFMu C files are compiled as C++ with scoped compatibility headers in
`vs2005/compat`, the same location used by the native ESFM branch. The project
uses `$(ProjectDir)vs2005\compat` in every configuration and lists both headers
in Solution Explorer; all other sources retain their original settings.
The x64 compiler/tools must be installed for an x64 build.

The solution and project format, compiler target and build configurations are
unchanged. No CMake, newer Visual Studio or additional build system is required.
Build the plugin with its original Delphi toolchain. The backend tests in
`tests/` cover all three engines; actual VS2005 and Delphi builds require those
compilers and have not been performed in the development environment.

ESFMu is by Kagamiin~ and contributors, based on Nuked OPL3 by Nuke.YKT.
Its upstream license and acknowledgements are included in `src/ESFMu/`.
See `THIRD_PARTY.md` for the vendored version and local modifications.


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
  
