#!/usr/bin/env python3
"""Bind the completed host build to the SDK libraries against which it linked."""
import argparse
import json
from pathlib import Path
from prepare_sdk_imports import digest, write_changed

HOST_LIBRARIES = {
    "libgtav_fast.so": "libgtav_fast.so",
    "libgtav_setup.so": "libgtav_setup.so",
    "libmain.so": "libmain.so",
    "libgtav_driver.so": "libgtav_driver.so",
    **{name: "adrenotools/src/hook/" + name for name in (
        "libmain_hook.so", "libhook_impl.so", "libfile_redirect_hook.so", "libgsl_alloc_hook.so")},
}


def make_receipt(build):
    native = build / "native"
    return {
        "sdk_import_receipt_sha256": digest(build / "upstream-binaries.json"),
        "native_libraries": {name: digest(native / relative) for name, relative in HOST_LIBRARIES.items()},
        "game_interface_sha256": {name: digest(native / "game_interface" / name)
                                  for name in ("gtav_hooks.h", "gtav_game.exports")},
        "target": "aarch64-linux-android30", "ndk_revision": "29.0.14206865",
    }


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--build", type=Path, required=True)
    args = parser.parse_args()
    write_changed(args.build / "native-build-receipt.json", json.dumps(make_receipt(args.build), indent=2) + "\n")
    print("Recorded native build and SDK import hashes.")
