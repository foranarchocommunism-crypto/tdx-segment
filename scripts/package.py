"""Package a clean, tagged, validated source commit without deploying it."""
from __future__ import annotations

import argparse
import hashlib
import html
import json
import posixpath
import re
import subprocess
import zipfile
from pathlib import Path

from user_manual import render_manual, with_slot_picker

ROOT = Path(__file__).resolve().parents[1]
AUTHOR_NAME = "Sixun Huang"
USER_ASSETS = ("manager.jpg", "empty.jpg", "success.jpg", "formal-editor.jpg", "passed.jpg",
               "keyboard.jpg", "daily.jpg", "minute.jpg", "probe.jpg", "stroke.jpg",
               "features.svg", "kline.svg", "install-01.svg")


def git(*args: str) -> str:
    return subprocess.check_output(["git", *args], cwd=ROOT, text=True).strip()


def sha(path: Path) -> str:
    return hashlib.sha256(path.read_bytes()).hexdigest()


def source_files(commit: str) -> dict[str, bytes]:
    paths = subprocess.check_output(["git", "ls-tree", "-r", "--name-only", "-z", commit], cwd=ROOT)
    return {path.decode("utf-8"): subprocess.check_output(["git", "show", f"{commit}:{path.decode('utf-8')}"], cwd=ROOT) for path in paths.split(b"\0") if path}


def cmake_metadata(build: Path) -> dict:
    cache = (build / "CMakeCache.txt").read_text(encoding="utf-8")
    compiler_files = list((build / "CMakeFiles").glob("*/CMakeCXXCompiler.cmake"))
    if len(compiler_files) != 1:
        raise RuntimeError("Expected exactly one configured compiler version")
    compiler = compiler_files[0].read_text(encoding="utf-8")
    version = re.search(r'set\(CMAKE_CXX_COMPILER_VERSION "([^"]+)"\)', compiler)
    source = re.search(r"^CMAKE_HOME_DIRECTORY:INTERNAL=(.*)$", cache, re.M)
    if not source or Path(source[1]).resolve() != ROOT:
        raise RuntimeError("Build cache does not belong to this source checkout")
    def value(name: str) -> str:
        match = re.search(rf"^{name}:[^=]+=(.*)$", cache, re.M)
        return match[1] if match else ""
    project = (build / "TDXSegment.vcxproj").read_text(encoding="utf-8-sig")
    config = re.search(r"<ItemDefinitionGroup Condition=\"[^\"]*'Release\|[^\"]*\">(.*?)</ItemDefinitionGroup>", project, re.S)
    if not config or "MultiThreaded</RuntimeLibrary>" not in config[1] or "TreatWarningAsError>true" not in config[1]:
        raise RuntimeError("Release project is missing static CRT or strict warnings")
    core = (build / "tdx_segment_core.vcxproj").read_text(encoding="utf-8-sig")
    for xml in (project, core):
        release = re.search(r'<PropertyGroup Condition="[^"]*Release\|[^"]*" Label="Configuration">(.*?)</PropertyGroup>', xml, re.S)
        if not release or "<WholeProgramOptimization>true" not in release[1]:
            raise RuntimeError("Expected Release whole-program optimization")
    if "/Ob3" not in core or any("/fp:fast" in xml or "<FloatingPointModel>Fast" in xml for xml in (project, core)):
        raise RuntimeError("Check Release inlining and floating point configuration")
    return {"compiler": "MSVC", "compiler_version": version[1] if version else "unknown", "generator": value("CMAKE_GENERATOR"), "platform": value("CMAKE_GENERATOR_PLATFORM"), "cxx_standard": 17, "configuration": "Release", "runtime": "/MT", "strict_options": ["/W4", "/WX", "/permissive-", "/utf-8", "/EHsc"], "release_flags": value("CMAKE_CXX_FLAGS_RELEASE"), "ipo": True, "core_inline": "/Ob3", "fast_math": False}


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--build-root", type=Path, default=ROOT / "build")
    parser.add_argument("--validation-report", type=Path, required=True)
    parser.add_argument("--output", type=Path)
    parser.add_argument("--source-ref", default="HEAD", help="Accepted source ref; a different HEAD may change packaging/docs only")
    args = parser.parse_args()
    version = (ROOT / "VERSION").read_text().strip()
    tag = f"v{version}"
    packaging_commit = git("rev-parse", "HEAD")
    commit = git("rev-parse", f"{args.source_ref}^{{commit}}")
    if git("status", "--porcelain", "--untracked-files=all"):
        raise RuntimeError("Refuse to package a dirty checkout")
    if git("rev-parse", f"{tag}^{{commit}}") != commit:
        raise RuntimeError("Release tag and accepted source ref must identify the same commit")
    accepted_files = source_files(commit)
    current_files = source_files(packaging_commit)
    # A packaging refresh can reuse accepted DLLs only while every production
    # source, ABI declaration and build setting remains byte-identical.
    build_paths = {name for name in set(accepted_files) | set(current_files) if name.startswith(("src/", "include/", "compat/")) or name in {"CMakeLists.txt", "VERSION"}}
    if any(accepted_files.get(name) != current_files.get(name) for name in build_paths):
        raise RuntimeError("Packaging refresh changed computation sources or build settings; build and validate a new release")
    report = json.loads(args.validation_report.read_text(encoding="utf-8"))
    if not report.get("passed") or report.get("source_commit") != commit or report.get("version") != version:
        raise RuntimeError("Validation receipt does not bind this version and commit")
    if not report.get("source_archive_smoke", {}).get("passed") or not report.get("public_tree_checks", {}).get("passed"):
        raise RuntimeError("Independent archive smoke/public file checks are required")
    pen = report.get("pen_migration", {})
    if not pen.get("passed") or pen.get("random_groups", 0) < 5000 or pen.get("seed") != 20260828:
        raise RuntimeError("Pen migration needs the extended frozen-formula validation receipt")
    if any(pen.get("architectures", {}).get(a, {}).get("mismatches") != 0 for a in ("x86", "x64")):
        raise RuntimeError("Both pen migration architectures must pass with zero differences")
    replay = report.get("replay", {})
    architectures = {}
    for arch in ("x86", "x64"):
        dll = args.build_root.resolve() / arch / "Release" / "TDXSegment.dll"
        actual = sha(dll)
        if actual != report["architectures"][arch]["dll_sha256"] or actual != replay["files"][arch]["dll"]:
            raise RuntimeError(f"Validated DLL was replaced: {arch}")
        architectures[arch] = {"dll_sha256": actual, **cmake_metadata(dll.parent.parent)}
    output = args.output.resolve() if args.output else ROOT / "dist" / tag
    if output.exists():
        raise RuntimeError(f"Refuse to overwrite release directory: {output}")
    output.mkdir(parents=True)
    source_zip = output / f"tdx-segment-{tag}-source.zip"
    subprocess.run(["git", "archive", "--format=zip", f"--prefix=tdx-segment-{tag}/", f"--output={source_zip}", packaging_commit], cwd=ROOT, check=True)
    if sha(source_zip) != report["source_archive_smoke"]["source_archive_sha256"]:
        raise RuntimeError("Source archive differs from independently tested archive")
    report_text = json.dumps(report, ensure_ascii=False, indent=2) + "\n"
    (output / "validation-report.json").write_text(report_text, encoding="utf-8")
    notes = f"""# 通达信缠论画线 {tag}

**下载带 windows 的 ZIP，按通达信程序的位数选择。** [32 位 x86](https://github.com/foranarchocommunism-crypto/tdx-segment/releases/download/{tag}/TDXSegment-{tag}-windows-x86.zip) · [64 位 x64](https://github.com/foranarchocommunism-crypto/tdx-segment/releases/download/{tag}/TDXSegment-{tag}-windows-x64.zip)

解压后打开 **使用说明.html**，按图绑定空号，选择同一个号复制 02 主图公式。白线为笔，黄线为已经确认的线段。旧版用户请同步更新公式和插件，保留原文件以便回退。无需安装 Python。

- 修订特征序列第一元素、缺口及第二种情况的新高等待。保留通达信原公式计算笔，单次调用 DLL 计算正式线段。05 是实验对照，实机存在差异。
- 32 位 V7.71 实测自检和主图。64 位已做 DLL 加载、计算回归，仍需客户端实测。
- 历史转折的位置可能早于实际确认时点。[验证与性能](https://github.com/foranarchocommunism-crypto/tdx-segment/blob/{tag}/docs/release/validation.md)

单独的 DLL 和公式压缩包供已有安装的用户取用。完整用户包已经包含它们。文件校验见 SHA256SUMS.txt。作者 {AUTHOR_NAME}，MIT。
"""
    (output / "RELEASE_NOTES.md").write_text(notes, encoding="utf-8")
    formulas = {name: blob for name, blob in accepted_files.items() if name.startswith("examples/tdx/") and name.endswith(".txt")}
    if len(formulas) != 5:
        raise RuntimeError("Expected four daily formulas and one host comparison formula")
    with zipfile.ZipFile(output / f"TDXSegment-{tag}-formulas.zip", "w", zipfile.ZIP_DEFLATED) as z:
        for name, blob in sorted(formulas.items()):
            z.writestr("公式/" + posixpath.basename(name), blob)
        z.writestr("LICENSE", current_files["LICENSE"])
    for arch, metadata in architectures.items():
        binary = (args.build_root.resolve() / arch / "Release" / "TDXSegment.dll").read_bytes()
        (output / f"TDXSegment-{tag}-{arch}.dll").write_bytes(binary)
        package = output / f"TDXSegment-{tag}-windows-{arch}.zip"
        with zipfile.ZipFile(package, "w", zipfile.ZIP_DEFLATED, compresslevel=9) as archive:
            archive.writestr("TDXSegment.dll", binary)
            license_text = current_files["LICENSE"].decode("utf-8")
            if f"Copyright (c) 2026 {AUTHOR_NAME}" not in license_text:
                raise RuntimeError("Current MIT copyright and project author disagree")
            archive.writestr("LICENSE", current_files["LICENSE"])
            for name in USER_ASSETS:
                archive.writestr("docs/assets/" + name, current_files["docs/assets/" + name])
            for name, blob in sorted(formulas.items()):
                archive.writestr("公式/" + posixpath.basename(name), blob)
            bits = "32" if arch == "x86" else "64"
            website = f"https://github.com/foranarchocommunism-crypto/tdx-segment/blob/{packaging_commit}/"
            user_readme = current_files["README.md"].decode("utf-8")
            for dest in ("README.DEV.md", "docs/release/validation.md"):
                user_readme = user_readme.replace(f"]({dest})", f"]({website}{dest})")
            user_readme = user_readme.replace("](docs/algorithm/guide.md)", "](算法原理.html)")
            user_readme = f"**{tag}　·　适用于 {bits} 位通达信　·　已解压，请从第二步开始。**\n\n" + user_readme
            guide = current_files["docs/algorithm/guide.md"].decode("utf-8")
            guide = guide.replace("](../assets/", "](docs/assets/").replace("](../../README.md)", "](使用说明.html)")
            for dest in ("../release/validation.md", "left-a-scope.md", "recovery.md"):
                doc = posixpath.normpath("docs/algorithm/" + dest)
                guide = guide.replace(f"]({dest})", f"]({website}{doc})")
            formal = next(blob.decode("utf-8") for name, blob in formulas.items() if "/02_" in name)
            archive.writestr("README.md", user_readme)
            archive.writestr("使用说明.html", with_slot_picker(render_manual(user_readme), formal))
            archive.writestr("算法原理.html", render_manual(guide).replace("自动划分 · 使用说明", "自动划分 · 算法原理"))
        # Keep user documentation navigable after extraction; developer files
        # stay in the source archive and release-page attachments.
        with zipfile.ZipFile(package) as archive:
            names = set(archive.namelist())
            expected = {"TDXSegment.dll", "LICENSE", "README.md", "使用说明.html", "算法原理.html"} | {"docs/assets/" + name for name in USER_ASSETS} | {"公式/" + posixpath.basename(name) for name in formulas}
            if names != expected:
                raise RuntimeError("User ZIP contains files outside the DLL/formulas/manual/license allowlist")
            for name in names:
                if not name.endswith((".md", ".html")):
                    continue
                text = archive.read(name).decode("utf-8")
                targets = re.findall(r"\]\(([^\s)]+)\)", text) if name.endswith(".md") else re.findall(r'(?:href|src)="([^"]+)"', text)
                for target in targets:
                    target = html.unescape(target)
                    if target.startswith(("http://", "https://", "#", "mailto:")):
                        continue
                    destination = posixpath.normpath(posixpath.join(posixpath.dirname(name), target.split("#", 1)[0]))
                    if destination not in names:
                        raise RuntimeError(f"Broken package documentation link: {name} -> {target}")
        metadata["package"] = package.name
        metadata["package_sha256"] = sha(package)
        with zipfile.ZipFile(package) as archive:
            metadata["package_files"] = {name: hashlib.sha256(archive.read(name)).hexdigest() for name in sorted(archive.namelist())}
    manifest = {"schema": "tdx-segment-release-manifest-v1", "version": version, "tag": tag, "source_commit": commit, "packaging_commit": packaging_commit, "author": {"name": AUTHOR_NAME, "github": "foranarchocommunism-crypto"}, "copyright": f"Copyright (c) 2026 {AUTHOR_NAME}", "package_contents": "user-dll-formulas-manual-license", "license": "MIT", "source_archive": {"file": source_zip.name, "source_commit": packaging_commit, "sha256": sha(source_zip)}, "architectures": architectures, "validation_report_sha256": sha(output / "validation-report.json"), "source_files": {name: hashlib.sha256(blob).hexdigest() for name, blob in current_files.items()}}
    (output / "release-manifest.json").write_text(json.dumps(manifest, ensure_ascii=False, indent=2) + "\n", encoding="utf-8")
    files = sorted(p for p in output.iterdir() if p.is_file())
    (output / "SHA256SUMS.txt").write_text("".join(f"{sha(p)}  {p.name}\n" for p in files), encoding="utf-8")
    print(json.dumps({"release_directory": str(output), "source_commit": commit, "files": [{"name": p.name, "bytes": p.stat().st_size} for p in sorted(output.iterdir())]}, ensure_ascii=False, indent=2))


if __name__ == "__main__":
    main()
