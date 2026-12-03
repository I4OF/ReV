# GitHub file placement

Repository name: `gtav-thor-offline`. Owner/display name: **I4OF — Itching-4-Offline-Fun**.

Upload the **contents of this repository folder** to the repository root. Do not create a second nested `I4OF-GTAV-Thor-Repo` folder in the GitHub repo.

| Local path | GitHub location | Purpose |
| --- | --- | --- |
| `README.md` | `/README.md` | Main project page |
| `LICENSE` | `/LICENSE` | GPL-3.0-or-later project licence |
| `RELEASE_NOTES.md` | `/RELEASE_NOTES.md` | Text for release notes |
| `.gitignore`, `.gitattributes` | Repository root | Ignore binaries and build data |
| `.github/ISSUE_TEMPLATE/` | `/.github/ISSUE_TEMPLATE/` | Issue forms |
| `docs/` | `/docs/` | Usage, status, storage and developer documentation |
| `docs/screenshots/` | `/docs/screenshots/` | UI previews used by README |
| `gtav/` | `/gtav/` | Game host, JNI and native renderer source |
| `loader/` | `/loader/` | Installer and launcher logic |
| `tools/android/` | `/tools/android/` | Android application, build scripts and icon/backdrop assets |
| `tools/android/artwork/` | `/tools/android/artwork/` | Icon/background editable sources and notice |
| `tools/thor/` | `/tools/thor/` | Fork build, packager, tests and licence collection |
| `rexglue-sdk/` | `/rexglue-sdk/` | Corresponding patched SDK source |
| `thirdparty/` | `/thirdparty/` | Corresponding dependency source |
| `tests/` | `/tests/` | Test sources |
| `verification/` | `/verification/` | Prior build test records, clearly labelled host tests |
| `scripts/` | `/scripts/` | Source tooling and publication precheck |
| `build_inputs/README.md` | `/build_inputs/README.md` | Where developers place the upstream APK locally |

**Do not commit the 181 MB APK or the 180 MB upstream APK build input.** GitHub release assets go to **Releases > Draft a new release > Attach binaries**, not the Code tab. Attach `Thor-GTAV-Native-0.5.0-thor3.apk` and `Thor-GTAV-thor3-SHA256SUMS.txt`, plus complete corresponding source. If source is already pushed to GitHub, also attach the matching archived dependency sources for binary licence compliance.

Use tag `0.5.0-thor3`, release title `0.5.0-thor3 (experimental)`. Copy the text from `RELEASE_NOTES.md` into the release description. Mark it **Pre-release**. See `docs/RELEASING.md` for the exact `git` and `gh` commands.
