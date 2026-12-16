#!/usr/bin/env python3
"""Mirror the bundled models into a GitHub release as parts of at most 1900 MiB.

GitHub release files must be smaller than 2 GiB, and the models are 4.7 to 18.6 GB, so each model
is published as <file>.001, <file>.002, ... Users join them with tools/join-models.cmd.

The script downloads one part at a time with an HTTP range request, uploads it with `gh release
upload` and deletes it, so the runner only needs about 2 GB of free disk. Parts already in the
release with the right size are skipped, which makes a re-run resume where it stopped.

Writes SHA-256 lines for every part and every whole model to --sums (appended).

Usage: python3 tools/mirror_models.py --tag v1.0.0 --models qwen3-coder-30b-a3b,qwen2.5-coder-7b \
           --sums SHA256SUMS.models.txt
Needs: curl, gh (GH_TOKEN set), GITHUB_REPOSITORY.
"""
import argparse, hashlib, json, os, re, subprocess, sys, tempfile

PART = 1900 * 1024 * 1024
HERE = os.path.dirname(os.path.abspath(__file__))


def run(cmd, **kw):
    print("+", " ".join(cmd), flush=True)
    return subprocess.run(cmd, check=True, **kw)


def remote_info(url):
    """Size and (when the host publishes it) SHA-256 of the file behind url."""
    out = subprocess.run(["curl", "-sSI", "--retry", "5", url], check=True,
                         capture_output=True, text=True).stdout
    size = sha = None
    for line in out.splitlines():
        k, _, v = line.partition(":")
        k, v = k.strip().lower(), v.strip().strip('"')
        if k == "x-linked-size":
            size = int(v)
        elif k == "x-linked-etag" and re.fullmatch(r"[0-9a-f]{64}", v):
            sha = v
    if size is None:  # not a Hugging Face LFS redirect: follow it and read Content-Length
        out = subprocess.run(["curl", "-sSIL", "--retry", "5", url], check=True,
                             capture_output=True, text=True).stdout
        lengths = re.findall(r"(?im)^content-length:\s*(\d+)", out)
        if not lengths:
            sys.exit(f"cannot find the size of {url}")
        size = int(lengths[-1])
    return size, sha


def release_assets(repo, tag):
    out = subprocess.run(["gh", "api", f"repos/{repo}/releases/tags/{tag}"], check=True,
                         capture_output=True, text=True).stdout
    rel = json.loads(out)
    assets = {}
    page = 1
    while True:
        out = subprocess.run(["gh", "api", f"repos/{repo}/releases/{rel['id']}/assets?per_page=100&page={page}"],
                             check=True, capture_output=True, text=True).stdout
        batch = json.loads(out)
        assets.update({a["name"]: a for a in batch})
        if len(batch) < 100:
            return assets
        page += 1


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--tag", required=True)
    ap.add_argument("--models", required=True, help="comma separated ids from models/models.json")
    ap.add_argument("--sums", required=True)
    args = ap.parse_args()

    repo = os.environ["GITHUB_REPOSITORY"]
    catalog = json.load(open(os.path.join(HERE, "..", "models", "models.json")))["models"]
    wanted = [m.strip() for m in args.models.split(",") if m.strip()]
    unknown = set(wanted) - {m["id"] for m in catalog}
    if unknown:
        sys.exit(f"unknown model id(s): {', '.join(sorted(unknown))}")

    assets = release_assets(repo, args.tag)
    work = tempfile.mkdtemp(prefix="models-")
    with open(args.sums, "a") as sums:
        for m in (m for m in catalog if m["id"] in wanted):
            size, remote_sha = remote_info(m["url"])
            nparts = (size + PART - 1) // PART
            print(f"\n{m['file']}: {size} bytes, {nparts} part(s)", flush=True)
            whole = hashlib.sha256()
            for i in range(nparts):
                start = i * PART
                end = min(size, start + PART) - 1
                name = f"{m['file']}.{i + 1:03d}"
                path = os.path.join(work, name)
                run(["curl", "-L", "--fail", "-sS", "--retry", "8", "--retry-all-errors", "--retry-delay", "5",
                     "-r", f"{start}-{end}", "-o", path, m["url"]])
                got = os.path.getsize(path)
                if got != end - start + 1:
                    sys.exit(f"{name}: got {got} bytes, expected {end - start + 1} (range request not honoured?)")
                h = hashlib.sha256()
                with open(path, "rb") as f:
                    for chunk in iter(lambda: f.read(16 << 20), b""):
                        h.update(chunk)
                        whole.update(chunk)
                sums.write(f"{h.hexdigest()}  {name}\n")
                if name in assets and assets[name]["size"] == got:
                    print(f"  {name} already in the release, skipping upload", flush=True)
                else:
                    run(["gh", "release", "upload", args.tag, path, "--clobber", "--repo", repo])
                os.remove(path)
            digest = whole.hexdigest()
            if remote_sha and digest != remote_sha:
                sys.exit(f"{m['file']}: SHA-256 {digest} does not match the published {remote_sha}")
            sums.write(f"{digest}  {m['file']}\n")
            sums.flush()
            print(f"  {m['file']} sha256 {digest}" + (" (matches Hugging Face)" if remote_sha else ""), flush=True)


if __name__ == "__main__":
    main()
