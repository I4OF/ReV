# Publishing a release

Do not put APK files or game content in a Git commit. Use GitHub Releases for prebuilt application downloads.

1. Create `I4OF/gtav-thor-offline` on GitHub, or change the commands to the actual owner/repository name.
2. Push this source tree to the repository. It has Git ignore rules for release assets, build output, source game media and the authenticated upstream APK build input.
3. Check `LICENSE`, the third-party licence and source trees, and the copyright notices.
4. Run the upstream clean-room/taint scan with your locally held retail reference inputs against the exact final APK and corresponding-source archive. Do not upload reference game files. **That full scan has not been run here.**
5. Sign the chosen APK with a release key you control. Existing thor3 APK updates require the same signing key as the earlier thor builds.
6. Place the final APK and checksum file in a local directory outside Git. Verify the checksums.
7. Create a GitHub release tagged `0.5.0-thor3`, attach APK, checksum, corresponding-source archive and release notes.
8. Confirm the public asset download succeeds and its checksum matches.

Example after those checks:

```sh
git init
git add .
git commit -m 'Initial I4OF Android fork'
git branch -M main
git remote add origin https://github.com/I4OF/gtav-thor-offline.git
git push -u origin main

# Run from a machine with GitHub CLI authenticated and the release files available:
gh release create 0.5.0-thor3 \
  /path/to/Thor-GTAV-Native-0.5.0-thor3.apk \
  /path/to/Thor-GTAV-thor3-SHA256SUMS.txt \
  /path/to/Thor-GTAV-Native-0.5.0-thor3-source.tar.xz \
  --repo I4OF/gtav-thor-offline --title '0.5.0-thor3 (experimental)' \
  --notes-file RELEASE_NOTES.md --prerelease
```

A release source archive is provided separately because downstream GPL/LGPL recipients must have complete corresponding source, not just proprietary/opaque binary build inputs. When an updated binary is released, archive the exact updated sources and matching build information, not an older source package.

Do not publish `.iso`, `tu00000009_00000000`, `default.xex`, `gtav_game.*`, game shaders, game caches, save files, or generated game code.
