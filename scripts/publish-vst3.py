"""Publish the verified Windows VST3 ZIP from a successful manual build."""
import hashlib
import json
import os
from pathlib import Path
import re
import subprocess
import tempfile
from zipfile import ZipFile


def require(condition, message):
    if not condition:
        raise SystemExit(message)


def output(*args):
    return subprocess.check_output(args, text=True).strip()


def verify_package(folder, version, tested):
    archive = folder / f"AIJam-{version}-Windows-VST3.zip"
    manifest = folder / "SHA256SUMS.txt"
    require(set(folder.iterdir()) == {archive, manifest}, "Expected exactly the VST3 ZIP and SHA256SUMS.txt.")
    with archive.open("rb") as stream:
        digest = hashlib.file_digest(stream, "sha256").hexdigest()
    require(digest == tested, "The downloaded ZIP differs from the tested ZIP.")
    require(manifest.read_text("ascii").strip() == f"{digest}  {archive.name}", "Invalid checksum manifest.")
    with ZipFile(archive) as bundle:
        names = bundle.namelist()
        bin_dir = "AI Jam.vst3/Contents/x86_64-win/"
        require([n for n in names if n.lower().endswith((".exe", ".vst3", ".gguf"))]
                == [bin_dir + "AI Jam.vst3"], "Expected one Windows VST3 and no standalone or model.")
        require(bin_dir + "audiocpp.dll" in names and "DISTRIBUTION-TERMS.md" in names,
                "Incomplete VST3 bundle.")
    return archive, manifest


def main():
    repo = os.environ["GITHUB_REPOSITORY"]
    run_id = os.environ["BUILD_RUN_ID"].strip()
    tested = os.environ["TESTED_SHA256"].strip().lower()
    require(repo == "over-keys/AIJam" and os.environ["GITHUB_REF"] == "refs/heads/main",
            "Publish only from over-keys/AIJam main.")
    require(re.fullmatch(r"[0-9]+", run_id) and re.fullmatch(r"[0-9a-f]{64}", tested),
            "Enter the build run ID and the SHA-256 of the tested inner ZIP.")

    def api(path):
        return json.loads(output("gh", "api", f"repos/{repo}/{path}"))

    run = api(f"actions/runs/{run_id}")
    require(run["path"] == ".github/workflows/windows-build.yml"
            and run["head_repository"]["full_name"] == repo
            and run["event"] == "workflow_dispatch" and run["conclusion"] == "success",
            "Use a successful manual VST3 build in this repository.")
    source = run["head_sha"]
    require(re.fullmatch(r"[a-f0-9]{40}", source), "Invalid build commit.")
    # Preserve the exact commit for the release tag. Reject other changes on main.
    subprocess.run(["git", "merge-base", "--is-ancestor", source, "HEAD"], check=True)
    require(output("git", "rev-parse", source + "^{tree}") == output("git", "rev-parse", "HEAD^{tree}"),
            "The main tree differs from the tested build. Build and test the merged source.")
    tests = api(f"actions/workflows/core-tests.yml/runs?event=push&head_sha={source}")
    require(any(r["head_sha"] == source and r["conclusion"] == "success" for r in tests["workflow_runs"]),
            "The tested commit needs a successful Portable core tests run.")
    version = re.search(r"project\(AIJam VERSION (\d+\.\d+\.\d+) ", Path("CMakeLists.txt").read_text()).group(1)
    tag = "v" + version
    require(not output("git", "tag", "--list", tag), f"Tag {tag} already exists.")
    artifact = f"Windows-VST3-{run_id}-{run['run_attempt']}"
    with tempfile.TemporaryDirectory() as tmp:
        subprocess.run(["gh", "run", "download", run_id, "--repo", repo, "--name", artifact, "--dir", tmp],
                       check=True)
        archive, manifest = verify_package(Path(tmp), version, tested)
        require(api("git/ref/heads/main")["object"]["sha"] == os.environ["GITHUB_SHA"],
                "main moved while publishing. Recheck before retrying.")
        notes = (f"[Distribution terms / 配布条件](https://github.com/{repo}/blob/{source}/DISTRIBUTION-TERMS.md)\n\n"
                 "Windows x64 VST3 only. The ZIP is unsigned. Verify it against SHA256SUMS.txt.\n\n"
                 "Windows x64 VST3版のみ。ZIPは未署名です。SHA256SUMS.txtで照合してください。")
        subprocess.run(["gh", "release", "create", tag, "--repo", repo, "--target", source,
                        "--title", f"AI Jam {tag} — Windows VST3", "--notes", notes,
                        str(archive), str(manifest)], check=True)


if __name__ == "__main__":
    main()
