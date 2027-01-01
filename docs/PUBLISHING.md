# Publishing a new version (for the maintainer)

The licence is decided: GNU AGPL, version 3, with the credit rules in [NOTICE.md](../NOTICE.md). It fits JUCE, which is used under the
same licence.

## 1. Build, test, pack

```powershell
.\scripts\Build-And-Test.ps1      # everything, and every test
.\scripts\Make-Installer.ps1      # build\installer\PNORDE Setup <version>.exe
.\scripts\Make-Release.ps1        # build\dist: one ZIP for each format (VST3, Standalone, LV2) and one with everything
```

Both refuse files that changed after the tests.

**The Mac version:** on GitHub, *Actions → Mac → Run workflow*. It builds and tests on one of GitHub's Macs. When it is green, download **PNORDE-Mac** at the
bottom of its page and add the ZIP to the release. Until somebody has used it in a DAW on a Mac, the release notes call it "untested".
In 1.0 beta 2 it was left out for that reason.

**The Linux version:** *Actions → Linux → Run workflow*. When every test has passed, *Linux files into a release* (`linux-release.yml`, see 3.) copies its files
into the release. Nothing has to be downloaded for that.

## 2. Look at it once more

- Try it in a real DAW, at a low volume.
- The number in `Source/PnordeProjectVersion.h` and in `CMakeLists.txt` is the new one, and `RELEASE_NOTES.md` is about it.
- `git status`: no build folders, crash files, private presets or paths of your computer.
- The source of exactly this version is in the repository. The AGPL asks for that: whoever gets the program can get its code.

## 3. Publish

```powershell
git push
gh release create v1.0.0-beta.2 (Get-Item build\dist\*.zip) "build\installer\PNORDE Setup 1.0.0.exe" --title "PNORDE 1.0 beta 2" --notes-file RELEASE_NOTES.md --prerelease --draft
gh workflow run linux-release.yml -f run=<number of the Linux run> -f tag=v1.0.0-beta.2
gh release edit v1.0.0-beta.2 --draft=false
```

`--prerelease` for a beta. For a finished version leave it out.

**The download links on the main page** (README.md, "Get it") have the number of the release in them. Change it there, too, and click on every one.

The installer is not signed. Windows may say "Windows protected your PC": *More info → Run anyway*. The release notes say so.
