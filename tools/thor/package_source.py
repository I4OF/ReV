#!/usr/bin/env python3
"""Pack this fork and its matching patched dependency sources, excluding game-derived files.

Developer release tool. Source trees and the authenticated upstream APK must already be local.
The original APK is an offline build input, never a generated game library. No network calls.
"""
import argparse
import hashlib
import io
import json
import os
from pathlib import Path
import tarfile

from prepare_sdk_imports import UPSTREAM_APK_SHA256, digest

EXCLUDE = {
    "tools/scripttools/fn2name.txt", "tools/scripttools/ptrs.txt",
    "tools/scripttools/handlers.txt", "tools/scripttools/buckets.txt",
    "tools/scripttools/pro1.natives",
}
GAME_EXT = {".xex", ".xexp", ".iso", ".rpf", ".stfs"}
PREFIX = "Thor-GTAV-Native-0.5.0-thor3-source"
SOURCE_ROOTS = ("gtav", "loader", "tools", "docs", "tests")
ROOT_SOURCE_EXT = {".md", ".txt", ".toml", ".json", ".cmake", ".cmd", ".sh", ".py", ".patch", ".yml", ".yaml"}
ROOT_SOURCE_NAMES = {"LICENSE", "CMakeLists.txt", ".gitignore", ".gitattributes", ".gitmodules"}
OMITTED_PREFIXES = ("derive/", "data/", "assets/", "gtav/generated/", "build/", "dist/", "build_inputs/", "verification/")
BUILD_ARTIFACT_EXT = {".apk", ".aab", ".dex", ".class", ".so", ".o", ".obj", ".a", ".lib", ".exe", ".dll", ".jks", ".keystore", ".p12", ".log"}


def fork_source_paths(root):
    """Select authored fork files in a Git checkout or an extracted source archive.

    The prior source manifest preserves less-common root build inputs, while
    explicit source trees include newly added source files. Output/data trees,
    private signing material and stale verification artifacts never enter here.
    Dependency trees and the authenticated APK are added separately below.
    """
    candidates = set()
    previous = root / "SOURCE-MANIFEST.json"
    if previous.is_file():
        for record in json.loads(previous.read_text())["fork_source_files"]:
            relative = Path(record["path"])
            if relative.is_absolute() or ".." in relative.parts:
                raise RuntimeError(f"Unsafe prior source manifest path: {relative}")
            candidates.add(relative.as_posix())
    for name in SOURCE_ROOTS:
        folder = root / name
        if not folder.is_dir():
            continue
        for current, directories, files in os.walk(folder, followlinks=False):
            current = Path(current)
            directories[:] = [d for d in directories if d not in {".git", "__pycache__"}
                and not (current / d).relative_to(root).as_posix().startswith("gtav/generated")]
            candidates.update((current / name).relative_to(root).as_posix() for name in files)
    for path in root.iterdir():
        if path.is_file() and (path.name in ROOT_SOURCE_NAMES or path.suffix.lower() in ROOT_SOURCE_EXT):
            candidates.add(path.name)
    selected = []
    for relative in sorted(candidates):
        path = root / relative
        if (relative == "SOURCE-MANIFEST.json" or relative in EXCLUDE
                or relative.startswith(OMITTED_PREFIXES) or relative.startswith("thirdparty/")
                or relative.startswith("rexglue-sdk/") or any(p in {".git", "__pycache__"} for p in Path(relative).parts)):
            continue
        if not path.is_file() or path.is_symlink():
            continue
        if not path.resolve().is_relative_to(root):
            raise RuntimeError(f"Source path escapes the project: {relative}")
        if path.suffix.lower() in GAME_EXT | BUILD_ARTIFACT_EXT:
            raise RuntimeError(f"Unexpected compiled, private or game-format file in source tree: {relative}")
        selected.append(relative)
    return selected

def main():
    ap=argparse.ArgumentParser(description=__doc__)
    ap.add_argument("--root",type=Path,default=Path(__file__).resolve().parents[2])
    ap.add_argument("--upstream-apk",type=Path,required=True)
    ap.add_argument("--out",type=Path,required=True)
    args=ap.parse_args();root=args.root.resolve();apk=args.upstream_apk.resolve()
    if digest(apk)!=UPSTREAM_APK_SHA256: raise SystemExit("Original APK authentication failed.")
    release_apk=root/"dist/Thor-GTAV-Native-0.5.0-thor3.apk"
    release_record=None
    if release_apk.is_file():
        metadata_path=release_apk.with_suffix(".build.json")
        metadata=json.loads(metadata_path.read_text())
        if digest(release_apk)!=metadata["apk_sha256"]:
            raise SystemExit("Current APK differs from its build metadata.")
        if digest(root/"tools/android/app/AndroidManifest.xml")!=metadata["manifest_sha256"]:
            raise SystemExit("Manifest changed after the packaged build.")
        for relative,expected in metadata["java_source_files"].items():
            if digest(root/relative)!=expected:raise SystemExit(f"Java source changed after packaging: {relative}")
        resources=root/"tools/android/app/res"
        current_resources={p.relative_to(resources).as_posix():digest(p) for p in sorted(resources.rglob("*")) if p.is_file()}
        if current_resources!=metadata["app_resource_files"]:
            raise SystemExit("Android resources changed after packaging.")
        if not (root/"dist/test-results.txt").is_file():
            raise SystemExit("The current release needs dist/test-results.txt before source archival.")
        release_record={"file":release_apk.name,"sha256":metadata["apk_sha256"],
                        "bytes":release_apk.stat().st_size,"version_code":metadata["version_code"],
                        "version_name":metadata["version_name"],"build_metadata_sha256":digest(metadata_path)}
    files=fork_source_paths(root)
    dependencies={"rexglue-sdk":root/"rexglue-sdk", "thirdparty/XenosRecomp":root/"thirdparty/XenosRecomp",
                  "thirdparty/plume":root/"thirdparty/plume", "thirdparty/libadrenotools":root/"thirdparty/libadrenotools"}
    for path in dependencies.values():
        if not path.is_dir():raise SystemExit(f"Missing corresponding source: {path}")
    manifest=[]
    verification=[]
    def accept(info):
        relative=Path(info.name).relative_to(PREFIX)
        if any(p in {".git","__pycache__"} for p in relative.parts):return None
        # Upstream smol-v includes optional binary shader-dump test corpora
        # (including Dota 2 and Unity-labelled dumps). They are not build inputs
        # for XenosRecomp or this Android fork and are not release source code.
        shader_corpus="thirdparty/XenosRecomp/thirdparty/smol-v/tests"
        if relative.as_posix()==shader_corpus or relative.as_posix().startswith(shader_corpus+"/"):
            return None
        if relative.as_posix().startswith(("rexglue-sdk/out/", "rexglue-sdk/build/", "thirdparty/libadrenotools/build/")):
            return None
        if relative.suffix.lower() in GAME_EXT:raise RuntimeError(f"Forbidden game-format source artifact: {relative}")
        if info.issym():
            target=Path(info.linkname)
            if target.is_absolute():raise RuntimeError(f"Absolute dependency symlink: {relative}")
        info.uid=info.gid=0;info.uname=info.gname="";info.mtime=1795651200
        return info
    args.out.parent.mkdir(parents=True,exist_ok=True)
    with tarfile.open(args.out,"w:xz",preset=3) as tar:
        for relative in sorted(files):
            p=root/relative
            if relative in EXCLUDE or relative.startswith(("derive/","data/","assets/","gtav/generated/","build/","dist/")):continue
            if relative in dependencies or relative.startswith("thirdparty/"):continue
            if not p.is_file() or p.is_symlink():continue
            tar.add(p,arcname=PREFIX+"/"+relative,recursive=False,filter=accept)
            manifest.append({"path":relative,"sha256":digest(p),"bytes":p.stat().st_size})
        for relative,path in dependencies.items():
            # Resolve only these intentional top-level links. Internal source symlinks stay relative.
            tar.add(path.resolve(),arcname=PREFIX+"/"+relative,recursive=True,filter=accept)
        tar.add(apk,arcname=PREFIX+"/build_inputs/GTAV-upstream-0.5.0.apk",recursive=False,filter=accept)
        for name in ("test-results.txt","Thor-GTAV-Native-0.5.0-thor3.build.json"):
            file=root/"dist"/name
            if file.is_file():
                tar.add(file,arcname=PREFIX+"/verification/"+name,filter=accept)
                verification.append({"path":"verification/"+name,"sha256":digest(file)})
        for name in ("final-apk-checks-thor3.json", "ui-render-checks-thor3.txt",
                     "ui-render-provenance-thor3.json", "native-menu-tests.txt",
                     "storage-maintenance-tests-thor3.txt", "ui-render-focus-investigation-thor3.txt"):
            file=root/"verification"/name
            if file.is_file():
                tar.add(file,arcname=PREFIX+"/verification/"+name,filter=accept)
                verification.append({"path":"verification/"+name,"sha256":digest(file)})
        receipt=root/"build/thor/native-build-receipt.json"
        if receipt.is_file():
            if release_record and digest(receipt)!=metadata["native_build_receipt_sha256"]:
                raise SystemExit("Native build receipt differs from packaged metadata.")
            name="verification/native-build-receipt-thor3.json"
            tar.add(receipt,arcname=PREFIX+"/"+name,filter=accept)
            verification.append({"path":name,"sha256":digest(receipt)})
        # The recovered thor2 records remain explicitly dated historical evidence.
        # They are never presented as a fresh thor3 native/gameplay test run.
        for name in ("test-results.txt", "Thor-GTAV-Native-0.5.0-thor2.build.json",
                     "arm64-smoke-results.json", "native-launch-host-tests.txt",
                     "final-apk-checks-thor2.json"):
            file=root/"verification"/name
            if file.is_file():tar.add(file,arcname=PREFIX+"/verification/historical-thor2/"+name,filter=accept)
        data=(json.dumps({"upstream_tag":"v0.5.0-android","upstream_revision":"0b0850623c7f24cefd6081a18d1df3996ee167cf",
            "original_apk_sha256":UPSTREAM_APK_SHA256,"current_release":release_record,
            "current_verification":verification,"fork_source_files":manifest,
            "dependencies":"Complete corresponding build source included; optional smol-v binary shader-dump test corpus omitted. See SOURCE-THOR.txt. Upstream patches are already applied.",
            "game_assets_included":False,"gameplay_tested_on_thor":False},indent=2)+"\n").encode()
        info=tarfile.TarInfo(PREFIX+"/SOURCE-MANIFEST.json");info.size=len(data);info.mode=0o644;info.mtime=1795651200
        tar.addfile(info,io.BytesIO(data))
    sha=digest(args.out);args.out.with_suffix(args.out.suffix+".sha256").write_text(sha+"  "+args.out.name+"\n")
    print(json.dumps({"file":str(args.out.resolve()),"bytes":args.out.stat().st_size,"sha256":sha,
        "fork_files":len(manifest),"game_files_excluded":sorted(EXCLUDE)},indent=2))

if __name__=="__main__":main()
