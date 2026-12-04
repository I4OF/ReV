# Storage and cleanup

The app's **Storage and cleanup** screen shows the actual directories and file sizes for the chosen installation. Android may store app files on internal or selected external storage; do not assume the path is identical on every device.

| Item | Safe to delete? |
| --- | --- |
| Original Install ISO | After full verification, two successful launches and explicit cleanup confirmation |
| Original Play ISO | After the same checks; manually using your file manager |
| Installed `data/game` | No |
| Installed `data/update` | No |
| Installed `data/user` | No; includes essential installed data and save information |
| Compiled game library and receipts | No |
| `shader_cache` and `spirv` | Optional via Shader cache maintenance; they are rebuilt |
| Leftover setup `build` objects | Via Clear leftover setup build files only after verified completion |

The original ISO files are not required as streaming inputs after all required assets are installed. Keep independent backups for recovery. Avoid Android Settings > Clear storage, which may erase the installed game and saves.
