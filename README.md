# Freelancer Reworked — r8 0.10.028

Source snapshot of the current r8 playtest, VER 0.10.028 x64, from commit d8215711621e911744b685b6551992796ae6f9cd. It includes the current x64 engine, RP11 renderer, global nebula sampling changes, and shader, UI and tuning sources.

## Build on Windows

Install Visual Studio 2022 with **Desktop development with C++**, the v143 toolset, the Windows SDK, and Python 3 on PATH. The reference toolchain is MSVC 14.43.34808 and SDK 10.0.22621.0.

From an **x64 Native Tools Command Prompt for VS 2022**, at the checkout root:

```cmd
msbuild src\Freelancer.sln /t:Build /m:1 /p:Configuration=Release /p:Platform=x64 /p:FreelancerWalkMode=1
cl /nologo /std:c++17 /EHsc /O2 /DUNICODE /D_UNICODE /D_WIN32_WINNT=0x0A00 /Isrc\include /Fo:bin64\PlaytestRecorder.obj /Fe:bin64\PlaytestRecorder.exe tools\diagnostics\recorder.cpp dbghelp.lib psapi.lib user32.lib
```

The solution builds the x64 engine and copies the checked-in configuration templates to `bin64/`. The second command builds the diagnostic launcher the client expects at startup. Both commands work with source files and the toolchain alone.

## Use a local runtime

Start with a separate working copy of your matching local r8 0.10.028 playtest installation. Keep its `DATA/`, `DATA_EXTRA/` and `EXE/` structure. Apply the rebuilt `freelancer.exe`, `PlaytestRecorder.exe`, engine DLLs and their matching PDBs from `bin64/` to its `EXE/`. Keep the local install's configuration, campaign templates and resource-only DLLs. Merge the supplied `DATA_EXTRA/` source files at the same relative paths if you edit them. Launch `freelancer.exe` with `EXE/` as the working directory.

The local install supplies the eight resource-only DLLs (`resources.dll`, `serverresources.dll`, `InfoCards.dll`, `MiscText.dll`, `MiscTextInfo2.dll`, `NameResources.dll`, `EquipResources.dll` and `OfferBribeResources.dll`), game data, art, and campaign and initial-world templates. The donor also supplies the splash art and texture maps for Modern materials. The editable material recipes and their generator are in this snapshot.

The export writes diagnostics to `%LOCALAPPDATA%\FreelancerReworked\sessions`, with the system temp directory as a fallback. It retains the original numeric version metadata and omits the stock executable icon.

## Attribution

This project builds on [Freelancer Decomp](https://github.com/FreelancerDecomp/Freelancer-Decomp). Its source license is preserved in [LICENSE](LICENSE). Vendored components keep their own license and copyright files alongside the source, including Lua, zlib, Qhull, FreeType, Dear ImGui and RmlUi. This export preserves the existing license notices and leaves the licensing of Reworked-specific contributions to their authors.

Keep game files and runtime assets in your local installation. The checkout is suitable for a private source repository.

