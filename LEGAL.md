# Legal notes

## Licence of the component

foo_musical_key is licensed under the GNU General Public License, version 3
only (GPL-3.0-only); see [LICENSE](LICENSE). The GPL is required because the
component includes libkeyfinder, which is licensed under the GPL.

## Third-party material

These libraries are compiled into `foo_musical_key.dll`. The released
`.fb2k-component` package holds two builds of it, x86 and x64:

- **libkeyfinder** 2.2.8 by the Mixxx project:
  <https://github.com/mixxxdj/libkeyfinder>. Licence: GPL-3.0-or-later.
  Linked statically, through vcpkg.
- **FFTW** 3.3.10 by Matteo Frigo and the Massachusetts Institute of
  Technology: <https://www.fftw.org/>. Licence: GPL-2.0-or-later. Linked
  statically, through vcpkg; libkeyfinder needs it, and the component also
  uses its thread support for parallel analysis.
- **foobar2000 SDK** (version 2026-12-03) by Peter Pawlowski:
  <https://www.foobar2000.org/SDK>. Licence: a BSD-style licence, in
  [`foobar2000-sdk/sdk-license.txt`](foobar2000-sdk/sdk-license.txt). Its
  `pfc` and `libPPUI` libraries carry their own zlib-style licences, in
  [`foobar2000-sdk/pfc/pfc-license.txt`](foobar2000-sdk/pfc/pfc-license.txt)
  and
  [`foobar2000-sdk/libPPUI/libPPUI-license.txt`](foobar2000-sdk/libPPUI/libPPUI-license.txt).
  The SDK is kept in this repository under those licences.

Used only to build and run the tests, and not part of the released
component:

- **doctest** 2.5.2 by Viktor Kirilov: <https://github.com/doctest/doctest>.
  Licence: MIT.

Needed only to compile the foobar2000 SDK's helper library, and not used
by the component:

- **WTL** (Windows Template Library) 10.01 by Microsoft Corporation and the
  WTL Team: <https://github.com/Win32-WTL/WTL>. Licence: Microsoft Public
  License (MS-PL). Header-only; it is not in this repository, and the build
  installs it from NuGet (see [docs/BUILD.md](docs/BUILD.md)). The SDK's
  helper library includes the WTL headers in all its files. The linker map
  of the component shows that the only part of WTL that reaches
  `foo_musical_key.dll` is the declaration of one variable, `atlTraceUI`, a
  label for ATL's debug-message filter; no WTL code, window or dialog is
  used. The component's own dialogs are plain Win32. Removing even this
  build dependency is planned.

The major and minor key profiles used by the manual (by-ear) dialog are the
probe-tone ratings published by Krumhansl and Kessler (1982), from the music
psychology literature (see `src/core/key_profile.h`).

## Privacy

The component does not collect, send or share any data, and it makes no
network connections of its own. Its help link opens the project's GitHub
page in your browser only when you choose it, and tracks that foobar2000
itself reads over a network are read by foobar2000, not by the component.

It stores only:

- its settings, in foobar2000's own configuration;
- the detected keys, in foobar2000's metadata database and, when you choose
  "Write key tag to file" or turn on "Automatically write key tag to file
  after detection", in the tags of your audio files.

The built-in self-test writes a report file only when it is started on
purpose, through `FMK_SELFTEST_*` environment variables (used by the
project's test scripts).

The only audio files in this repository are short chord cadences generated
for this project (`tests/fixtures/detect`); it holds no third-party
recordings. Music used to try the component during development is not part
of it.
