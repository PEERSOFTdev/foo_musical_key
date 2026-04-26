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
- prepares vcpkg
- builds Release x64 and Win32
- packages the component
- uploads DLLs and the `.fb2k-component` package as artifacts

### `release.yml`

- runs on `v*` tags
- performs the same build and packaging steps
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
