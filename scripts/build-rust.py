#!/usr/bin/env python3
"""Build a Rust program from work/<id> for mainline AROS with rust-aros: x86_64 (v1)
or the Raspberry Pi (raspi, AArch64 ABIv1).

    scripts/build-rust.sh v1|raspi <id> <binary> [cargo build arguments...]

Recipe of the eza port: rust-aros profile x86_64-v1-pc or aarch64-v1-raspi-unix (toolchain
IO_RUST_TOOLCHAIN or IO_RUST_TOOLCHAIN_RASPI) at IO_RUST_AROS_COMMIT, libc-aros
from the same commit with patches/platform/libc-aros applied, staged by rust-aros's
libc-dual.py so host build scripts keep the registry libc. Output:
build/<abi>-<arch>/bin/<binary> and build/<abi>-<arch>/rust/<id>/identity.json.
Environment from scripts/abi.sh: IO_ROOT, IO_TC, IO_SDK; from local.env: IO_RUST_*;
optional IO_RUST_OVERLAY (see below).
"""

import hashlib, io, json, os, re, shlex, shutil, subprocess, sys, tarfile, tempfile, urllib.request
from pathlib import Path

# abi -> rust-aros profile, EI_ABIVERSION, e_machine, architecture
PROFILES = {"v1": ("x86_64-v1-pc", 1, 62, "x86_64"),
            "raspi": ("aarch64-v1-raspi-unix", 1, 183, "aarch64")}
LIBC_CRATE = ("0.2.189", "3eaf3ede3fee6db1a4c2ee091bf8a8b4dccdc6d17f656fb07896ee72867612f2")


def out(cmd, **kw):
    return subprocess.check_output([str(c) for c in cmd], **kw)


def run(cmd, **kw):
    subprocess.run([str(c) for c in cmd], check=True, **kw)


def sha(p):
    return hashlib.sha256(Path(p).read_bytes()).hexdigest()


def main():
    abi, cid, binary, *cargo_args = sys.argv[1:]
    profile, abiversion, machine, arch = PROFILES[abi]
    raspi = arch == "aarch64"
    env0 = os.environ
    R, tc, sdk = Path(env0["IO_ROOT"]), Path(env0["IO_TC"]), env0["IO_SDK"]
    rust, commit = Path(env0["IO_RUST_AROS"]), env0["IO_RUST_AROS_COMMIT"]
    toolchain = env0["IO_RUST_TOOLCHAIN_RASPI" if raspi else "IO_RUST_TOOLCHAIN"]
    cross = f"{arch}-aros"
    gcc = tc / (f"{cross}-clang" if raspi else f"{cross}-gcc")
    ar, nm = tc / f"{cross}-ar", tc / f"{cross}-nm"
    root = R / "build" / f"{abi}-{arch}" / "rust" / cid
    root.mkdir(parents=True, exist_ok=True)
    src = root / "src"
    if src.exists():
        shutil.rmtree(src)
    shutil.copytree(R / "work" / cid, src, symlinks=True, ignore=shutil.ignore_patterns(".git", "target"))
    # IO_RUST_OVERLAY="<id>=<subdir> ...": put work/<id> at <subdir> of the copy (git submodules).
    for item in env0.get("IO_RUST_OVERLAY", "").split():
        oid, sub = item.split("=", 1)
        dst = src / sub
        if dst.exists():
            shutil.rmtree(dst)
        shutil.copytree(R / "work" / oid, dst, symlinks=True, ignore=shutil.ignore_patterns(".git", "target"))
    record = {"id": cid, "abi": abi, "rust_aros_commit": commit, "toolchain": toolchain,
              "rustc": out(["rustc", "+" + toolchain, "--version"], text=True).strip(),
              "gcc": out([gcc, "--version"], text=True).splitlines()[0], "sdk": sdk}
    # libc-aros with our patches
    libc = root / "libc-aros"
    if libc.exists():
        shutil.rmtree(libc)
    with tempfile.TemporaryDirectory(dir=root) as tmp:
        with tarfile.open(fileobj=io.BytesIO(out(["git", "-C", rust, "archive", "--format=tar", commit, "std-groundwork/libc-aros", "tools/libc-dual.py"]))) as t:
            t.extractall(tmp, filter="data")
        staged = Path(tmp) / "std-groundwork/libc-aros"
        pdir = R / "patches/platform/libc-aros"
        for name in (pdir / "series").read_text().split():
            run(["patch", "--quiet", "--forward", "--batch", "-p1", "-i", pdir / name], cwd=staged)
            record.setdefault("libc_patches", {})[name] = sha(pdir / name)
        staged.rename(libc)
        cargo_home = root / "cargo-home"
        cache = cargo_home / "registry/cache/index.crates.io-1949cf8c6b5b557f"
        cache.mkdir(parents=True, exist_ok=True)
        crate = cache / f"libc-{LIBC_CRATE[0]}.crate"
        if not crate.exists():
            data = urllib.request.urlopen(f"https://static.crates.io/crates/libc/libc-{LIBC_CRATE[0]}.crate", timeout=60).read()
            if hashlib.sha256(data).hexdigest() != LIBC_CRATE[1]:
                raise RuntimeError("libc archive checksum mismatch")
            crate.write_bytes(data)
        dual = root / "libc-dual"
        if dual.exists():
            shutil.rmtree(dual)
        run([sys.executable, Path(tmp) / "tools/libc-dual.py", libc, dual, "--cargo-home", cargo_home])
    target = json.loads(out(["git", "-C", rust, "show", f"{commit}:profiles/{profile}.json"]))
    cc = gcc
    if raspi:
        # cc-rs derives a Clang --target from the Rust target; its "abiv1"
        # environment is unknown to Clang, and the SDK's driver already selects
        # the target (the eza port's wrapper).
        cc = root / f"{cross}-cc"
        cc.write_text("#!/bin/sh\nfor a do shift; case \"$a\" in --target=*) ;; *) set -- \"$@\" \"$a\" ;; esac; done\n"
                      "exec " + shlex.quote(str(gcc)) + ' "$@"\n')
        cc.chmod(0o755)
    target["linker"] = str(cc)
    target["pre-link-args"]["gnu-cc"] = [f"--sysroot={sdk}"]
    target["late-link-args"] = {"gnu-cc": ["-lpthread"]}
    target_json = root / f"{cross}.json"
    target_json.write_text(json.dumps(target, indent=2) + "\n")
    triple = cross.replace("-", "_")
    cflags = [f"--sysroot={sdk}", "-fno-pic", "-O2", f"-ffile-prefix-map={root}=/build",
              f"-ffile-prefix-map={cargo_home}=/cargo", f"-ffile-prefix-map={sdk}=/sdk"] + (
        ["-fsigned-char", "-femulated-tls", "-D_GNU_SOURCE", "-DPNG_ARM_NEON_OPT=0"] if raspi else ["-mcmodel=large"])
    env = dict(env0, CARGO_HOME=str(cargo_home), CARGO_TARGET_DIR=str(root / "target"),
               AROS_GCC=str(gcc), AROS_AR=str(ar), AROS_SDK=sdk, LIBZ_SYS_STATIC="1")
    env.update({f"CC_{triple}": str(cc), f"AR_{triple}": str(ar), f"CFLAGS_{triple}": " ".join(cflags)})
    for k in ("RUSTFLAGS", "CARGO_ENCODED_RUSTFLAGS", "CARGO_BUILD_RUSTFLAGS"):
        env.pop(k, None)
    patches = ["--config", "patch.crates-io.libc.path=" + json.dumps(str(dual))]
    # Crates from crates.io with AROS changes: patches/crates/<name>-<version>/
    # (series + patches, -p1 on the crate's root), for the projects whose lock
    # file has that exact version; the crate comes from the lock file's checksum.
    lock_text = (src / "Cargo.lock").read_text() if (src / "Cargo.lock").exists() else ""
    for pdir in sorted((R / "patches/crates").glob("*-*")):
        name, version = pdir.name.rsplit("-", 1)
        m = re.search(r'name = "%s"\nversion = "%s"\nsource = "registry[^"]*"\nchecksum = "([0-9a-f]+)"' % (re.escape(name), re.escape(version)), lock_text)
        if not m:
            continue
        crate = cache / f"{name}-{version}.crate"
        if not crate.exists():
            data = urllib.request.urlopen(f"https://static.crates.io/crates/{name}/{name}-{version}.crate", timeout=60).read()
            crate.write_bytes(data)
        if hashlib.sha256(crate.read_bytes()).hexdigest() != m.group(1):
            raise RuntimeError(f"{name} {version}: archive checksum differs from Cargo.lock")
        dst = root / "crates" / pdir.name
        if dst.exists():
            shutil.rmtree(dst)
        dst.parent.mkdir(parents=True, exist_ok=True)
        with tarfile.open(crate) as t:
            t.extractall(dst.parent, filter="data")
        for pname in (pdir / "series").read_text().split():
            run(["patch", "--quiet", "--forward", "--batch", "-p1", "-i", pdir / pname], cwd=dst)
            record.setdefault("crate_patches", {})[f"{pdir.name}/{pname}"] = sha(pdir / pname)
        patches += ["--config", f"patch.crates-io.{name}.path=" + json.dumps(str(dst))]
    version = re.search(r'^version = "([^"]+)"', (dual / "Cargo.toml").read_text(), re.M).group(1)
    lock = src / "Cargo.lock"
    if lock.exists():
        for old in sorted(set(re.findall(r'name = "libc"\nversion = "([^"]+)"', lock.read_text()))):
            if old != version:
                run(["cargo", "+" + toolchain, "update", "--manifest-path", src / "Cargo.toml", *patches, "-p", f"libc@{old}", "--precise", version], env=env)
    # No path of this machine in the program: the Rust sources (the toolchain's
    # sysroot, built with -Zbuild-std), the crates and the build copy get fixed names.
    sysroot = out(["rustc", "+" + toolchain, "--print", "sysroot"], text=True).strip()
    flags = ["-Cpanic=abort", f"--remap-path-prefix={root}=/build", f"--remap-path-prefix={cargo_home}=/cargo",
             f"--remap-path-prefix={sysroot}=/rust", "-Clink-arg=" + env0["IO_STACK_O"]]
    cmd = ["cargo", "+" + toolchain, "build", "--release", "--bin", binary, "--target", target_json,
           "-Zbuild-std=std,panic_abort", "-Zjson-target-spec",
           "--config", "profile.release.panic=\"abort\"", "--config", "profile.release.strip=false",
           "--config", "build.rustflags=" + json.dumps(flags), *patches, *cargo_args]
    log = root / "build.log"
    with log.open("wb") as f:
        r = subprocess.run([str(c) for c in cmd], cwd=src, env=env, stdout=f, stderr=subprocess.STDOUT)
    if r.returncode:
        raise RuntimeError(f"build failed; see {log}")
    exe = root / "target" / cross / "release" / binary
    undef = out([nm, "-u", exe], text=True).split()
    if undef:
        raise RuntimeError(f"undefined symbols: {undef[:20]}")
    head = exe.read_bytes()[:20]
    if head[:8] != bytes.fromhex("7f454c460201010f") or head[8] != abiversion or int.from_bytes(head[18:20], "little") != machine:
        raise RuntimeError(f"{exe} is not an AROS ELF64 for {abi}: {head.hex()}")
    dest = R / "build" / f"{abi}-{arch}" / "bin" / binary
    dest.parent.mkdir(parents=True, exist_ok=True)
    shutil.copy2(exe, dest)
    record.update(binary_sha256=sha(dest), bytes=dest.stat().st_size, cargo_args=cargo_args,
                  target_json_sha256=sha(target_json))
    (root / "identity.json").write_text(json.dumps(record, indent=2) + "\n")
    print(dest, record["bytes"])


if __name__ == "__main__":
    try:
        main()
    except (RuntimeError, subprocess.CalledProcessError) as e:
        print(f"build-rust: {e}", file=sys.stderr)
        sys.exit(1)
