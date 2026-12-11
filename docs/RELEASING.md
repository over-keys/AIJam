# Maintainer release checklist (v0.1.0)

Use this checklist to review sources and validate candidate binaries. Binary distribution requires the license and test gates below, including when a source-only release already exists.

## 1. Source repository

Review source and license ownership; this preparation uses AGPL-3.0-only for AI Jam. Confirm the right to release the included code, remove any machine-specific paths and inspect the complete tree. No model, recordings or personal settings are included. Create an empty repository on GitHub (initially private for review if preferred). Extract the source ZIP into a fresh folder; execute from the repository root:

```powershell
git init -b main
git add .
git diff --cached --stat
git commit -m "Prepare AI Jam v0.1.0 public preview"
git remote add origin https://github.com/over-keys/AIJam.git
git push -u origin main
```

If using a different repository name, change the URL. These commands assume an empty repository and authenticated Git. Do not overwrite an existing repository. The included core-tests workflow runs the portable C++ tests on push/PR. Windows CUDA compile-only workflow is manually triggered and is not a public binary publishing workflow. Public repository visibility is a maintainer decision after review.

## 2. Build Windows candidates

On a trusted Windows x64 computer, install VS 2022 C++ Desktop tools, Git, CMake and compatible CUDA Toolkit >=12.9. Keep the existing developer build untouched. From a fresh checkout:

```powershell
powershell -NoProfile -File .\prepare-release.ps1 -IncludeCudaRuntime -CudaLicense <path-to-downloaded-NVIDIA-CUDA-12.9.1-EULA.pdf>
```

The script builds the pinned engine with SM 75/86/89/120 in separate `build-engine-public` and `build-app-public` directories, builds both host targets, stages binaries, uses dumpbin to inspect direct PE imports recursively, optionally stages CUDA DLL candidates from the matching local toolkit, copies dependency notices, and creates separate ZIPs with SHA-256 checksums in a unique `dist/candidate-*` folder. It does not upload anything. This portable candidate includes the required CUDA and app-local Microsoft VC++ runtime files. The display driver is installed separately. Dynamic runtime loads are not comprehensively discovered by dumpbin; check all actual loaded modules during testing. Do not treat a successful build as a successful release test.

## 3. License gate (required)

The public binary scope is VST3 only. The standalone ASIO build stays private. The VST3 target excludes the ASIO SDK. CUDA redistribution compatibility with the selected JUCE license still needs to be cleared before uploading the VST3 binary.

See NOTICE.md. JUCE 8 is dual AGPLv3/commercial; ASIO is dual GPLv3/proprietary; VST3 SDK in JUCE 8.0.12 is MIT. NVIDIA CUDA 12.9 EULA sections 1.2 and 2.6 govern use and redistributables. NVIDIA permits redistribution of specific files subject to conditions, but that does not establish compatibility with AGPL/GPL obligations for combined binaries. Confirm applicable permissions (including any necessary exceptions or commercial licenses) with the licensors or qualified counsel before distributing a combined CUDA build. If not resolved, publish source only after source-rights review and hold binary distribution; a separately downloaded DLL is not an automatic solution to license compatibility. Check the exact toolkit version's license and complete list of redistributable files; include required notices, license terms, and complete corresponding source for AGPL/GPL components (including exact pinned upstream dependencies and build scripts, not just AI Jam source). Verify any additional vendored dependencies and dynamically loaded DLLs; Copy-Notices is a collection aid, not a legal audit. Preserve notices for the model and let users accept applicable upstream terms directly. Never upload weights as part of the ZIP. No third-party redistribution clearance has been obtained by this preparation.

## 4. Windows validation gate

Test the **extracted ZIPs** on a machine with current NVIDIA driver and VC++ redistributable but no Visual Studio or CUDA Toolkit installed (if CUDA DLLs are bundled). Clear any developer PATH additions. Confirm standalone launch and VST3 scan, model download and checksum, manual F16 selection, ASIO mono/stereo selection at 44.1 and 48 kHz, 256-sample buffer, Start/Stop/Start and Unload, silence/restart, preset storage, generation sliders, 80-second recording, Diagnostics with Gaps/Late zero under stable conditions, and Gig Performer routing without feedback. Measure Q8/F16 on the RTX 5070. Before claiming RTX 20/30/40 support, test representative cards and record model/VRAM/driver/latency results. Test multi-hour sessions or disclose limits. The candidate skips live waveform accumulation, and the fixed build was measured for about three minutes in Standalone. Validate on fresh Windows profiles, no model present, both variants present, network error, DLL dependency missing, and user account without admin privileges for standalone. Test the VST3 bundle using a standard plugin validator or host. See the README for completed Windows/GPU checks and remaining tests.

## 5. Publish the approved VST3 binary

Once license and test gates are signed off, retain the exact reviewed source commit and complete corresponding source. Remove CANDIDATE from the filenames only after the checks, regenerate SHA-256 for the final filenames and attach the VST3 ZIP, checksums and required source/license materials to a **draft prerelease** on GitHub. Tag the reviewed commit `v0.1.0`. Review the draft from a clean account before publishing. Each asset must be under 2 GiB ([GitHub Releases limits](https://docs.github.com/en/repositories/releasing-projects-on-github/about-releases)). The initial packages are unsigned; disclose that clearly. Do not ask users to disable security protections. State supported/untested GPUs, required driver and known issues. GitHub release creation/upload remains a maintainer action; this ZIP does not automatically create or publish a repository or release.
