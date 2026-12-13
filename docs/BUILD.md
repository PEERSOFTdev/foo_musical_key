# Build documentation

This project builds with MSBuild and vcpkg. The repository already contains the foobar2000 SDK sources; `libkeyfinder` is resolved through `vcpkg.json`.

## Requirements

- Windows
- Visual Studio 2022 or Visual C++ Build Tools 2022
- MSBuild for VS 2022
- C++ desktop toolchain
- ATL/MFC headers and libraries available to MSVC
- WTL 10.x headers copied into the active MSVC `atlmfc\include` directory
- vcpkg

## One-time setup

### 1. Clone the repository

```powershell
git clone --recursive <repo-url>
cd foo_musical_key
```

### 2. Ensure ATL/MFC is available

If your Visual Studio installation already includes ATL/MFC support, nothing else is needed.

If it does not, install the ATL/MFC component through the Visual Studio installer. On locked-down systems, manual installation is also possible as long as the `atlmfc\include` and `atlmfc\lib` trees end up under the active MSVC toolset directory.

### 3. Install WTL headers

WTL is not bundled with the foobar2000 SDK, but the SDK projects expect it.

```powershell
$nuget = "$env:TEMP\nuget.exe"
Invoke-WebRequest "https://dist.nuget.org/win-x86-commandline/latest/nuget.exe" -OutFile $nuget
& $nuget install WTL -OutputDirectory "$env:TEMP\wtl_pkg" -NonInteractive
```

Copy `lib\native\include\*` from the downloaded `wtl.*` package directory into your current MSVC toolset's `atlmfc\include` directory.

> `WTL 9.10` is not enough here. The foobar2000 SDK projects build with conforming mode enabled, and older WTL headers fail with modern MSVC. Use the NuGet package that installs WTL 10.x headers.

### 4. Bootstrap and integrate vcpkg

```powershell
C:\vcpkg\bootstrap-vcpkg.bat -disableMetrics
C:\vcpkg\vcpkg integrate install
```

If your vcpkg lives somewhere else, set `VCPKG_ROOT` accordingly.

`vcpkg integrate install` takes precedence: the projects import vcpkg through `VCPKG_ROOT` only when no user-wide integration has already loaded it, because a second import raises warning MSB4011. To build with a different vcpkg clone, run `vcpkg integrate install` from that clone (or `vcpkg integrate remove` first).

## Building

### x64 Release

```powershell
"C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\MSBuild\Current\Bin\amd64\MSBuild.exe" `
  foo_musical_key.sln `
  /p:Configuration=Release `
  /p:Platform=x64 `
  /p:PlatformToolset=v143 `
  /p:VcpkgEnableManifest=true `
  /m /v:m /nologo
```

### x86 Release

```powershell
"C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\MSBuild\Current\Bin\amd64\MSBuild.exe" `
  foo_musical_key.sln `
  /p:Configuration=Release `
  /p:Platform=x86 `
  /p:PlatformToolset=v143 `
  /p:VcpkgEnableManifest=true `
  /m /v:m /nologo
```

Expected outputs:

- `x64\Release\foo_musical_key.dll`
- `Win32\Release\foo_musical_key.dll`
- `x64\Release\foo_musical_key_tests.exe` and `Win32\Release\foo_musical_key_tests.exe` (unit tests, not shipped)

Library versions are pinned in `vcpkg.json`: `builtin-baseline` fixes every port, and `overrides` name the exact versions of libkeyfinder, FFTW and doctest. To move to newer versions, change the baseline and the overrides together in one commit.

## Running the tests

```powershell
pwsh -NoProfile -File .\scripts\run-tests.ps1                 # build x64 Release, then test
pwsh -NoProfile -File .\scripts\run-tests.ps1 -Platform x86   # the 32-bit build
pwsh -NoProfile -File .\scripts\run-tests.ps1 -Rebuild        # full rebuild, so every file's warnings are seen
```

The script prints its progress one line at a time and ends with a high tone on success or a low tone on failure (`-NoTone` turns the tone off). It fails when:

- the build fails;
- a file under `src\` or `tests\` produces a warning (warnings in the foobar2000 SDK are only counted and listed in `<platform>\Release\run-tests-warnings.log`);
- any test fails;
- the number of test cases is not exactly `$ExpectedTestCases` from the top of the script.

An incremental build only reports warnings from the files it recompiles, so use `-Rebuild` before declaring a change warning-free.

## Checking that the component loads in foobar2000

```powershell
pwsh -NoProfile -File .\scripts\fb2k-smoke.ps1             # x64 and x86
pwsh -NoProfile -File .\scripts\fb2k-smoke.ps1 -Arch x64   # one architecture
```

This never touches a real foobar2000. It uses throwaway portable foobar2000 2.26.3 installs in `..\fb2k-test\musical-key\<arch>`, created on first use by unpacking (not running) the pinned, hash- and signature-checked installers in `..\fb2k-test\installers`, and restores the profile from `..\fb2k-test\<arch>-profile-baseline` before each run. These installers and baselines come from the sibling project foo_codepage_fixer (`scripts/setup-test-fb2k.ps1`, `scripts/fb2k-save-baseline.ps1`), which must have been set up once.

The script refuses to start while any foobar2000 is running, including a real one, so that neither the test launch nor `/exit` can reach it; close foobar2000 first. foobar2000 starts **minimised** for a few seconds per architecture, and a screen reader may announce it, so announce each run beforehand. The script passes when Windows lists `foo_musical_key.dll` among the process's modules and foobar2000 then exits cleanly on `foobar2000.exe /exit`; on failure it kills only the test process it started. It ends with a tone like `run-tests.ps1`.

## Packaging for foobar2000

After both architectures are built:

```powershell
pwsh .\scripts\package.ps1 -RequireBothArchitectures
```

This creates a `.fb2k-component` package in `dist\`.

If `-Version` is omitted, the script reads the version from `src\foo_musical_key.cpp`.

## GitHub Actions

### `build.yml`

- checks out submodules
- installs WTL headers
- prepares vcpkg, first fetching its history so the `builtin-baseline` commit pinned in `vcpkg.json` can be resolved
- builds Release x64 and Win32 and runs the unit tests, through `scripts/run-tests.ps1` (fails on a warning in `src\` or `tests\`, a failed test or a wrong test count)
- packages the component
- uploads DLLs and the `.fb2k-component` package as artifacts

### `release.yml`

- runs on `v*` tags
- performs the same build, test and packaging steps, so a release is never published when the tests fail
- publishes the `.fb2k-component` file as a GitHub Release asset

## Troubleshooting

### `CDCHandle` / WTL template errors

You are probably using old WTL headers. Replace them with WTL 10.x.

### `atlapp.h` / `atlctrls.h` not found

ATL or WTL is missing from the active MSVC include path. Verify the active toolset directory under:

```text
<VS>\VC\Tools\MSVC\<version>\atlmfc\include
```

### `libkeyfinder` headers or libs not found

Make sure:

- vcpkg is bootstrapped
- `vcpkg integrate install` has run
- the build includes `/p:VcpkgEnableManifest=true`

### GPG-signed commits hang locally

If your global git config enables `commit.gpgsign=true`, non-interactive commit commands may block waiting for the passphrase. Use your normal interactive signing flow or temporarily commit with `--no-gpg-sign`.
