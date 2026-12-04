# Downloading

The APK is published as a **GitHub Release asset**, not in Git history. This keeps the normal source checkout smaller and provides permanent release-version downloads.

After this repository has been published under the GitHub account **I4OF** with name **gtav-thor-offline**, the links will be:

- Latest release: `https://github.com/I4OF/gtav-thor-offline/releases/latest`
- Direct latest APK: `https://github.com/I4OF/gtav-thor-offline/releases/latest/download/Thor-GTAV-Native-0.5.0-thor3.apk`
- Tagged release: `https://github.com/I4OF/gtav-thor-offline/releases/tag/0.5.0-thor3`

Those addresses become active **only after** the GitHub repository and release asset are published. If your GitHub username differs from `I4OF`, replace the owner in the URLs.

Other ways to get the same release APK:

```sh
# Download from the latest release using GitHub CLI
gh release download --repo I4OF/gtav-thor-offline --pattern 'Thor-GTAV-Native-*.apk'

# Or download directly from GitHub after the release is published
curl -fL -o Thor-GTAV-Native-0.5.0-thor3.apk \
  https://github.com/I4OF/gtav-thor-offline/releases/latest/download/Thor-GTAV-Native-0.5.0-thor3.apk
```

For Android users, open the Releases page and select the APK under Assets. This is a standalone download, not a game image and not an installer for a game copied from another device. No third-party APK mirror is maintained.

Verify SHA-256 against the checksum file attached to the same release before installing. The Android app itself needs no internet connection.
