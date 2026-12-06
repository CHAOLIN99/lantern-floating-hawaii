#!/usr/bin/env bash
# Build each commit named in web/src/content/journey.json from a git archive
# (never checkout/reset/clean) and render stills with that commit's binary.
# Camera names and --no-ui come from the binary's own usage, not from a list
# baked in here. PNG originals stay in the work directory. WebP copies and
# captures.json are written to web/public/journey only after every render
# in this run has succeeded.
set -euo pipefail

ROOT=$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)
WORK=${JOURNEY_WORK:-/private/tmp/claude-501/s/124062243149/scratchpad/journey-work}
WORK=${WORK%/}
JOURNEY_JSON="$ROOT/web/src/content/journey.json"
PUBLIC="$ROOT/web/public/journey"
CWEBP=/opt/homebrew/bin/cwebp
FFMPEG=/opt/homebrew/bin/ffmpeg
FFPROBE=/opt/homebrew/bin/ffprobe
WINDOW=1280x720
FRAMES=240
QUALITY=85

ONLY=""
if [[ $# -gt 0 ]]; then
  if [[ $# -eq 2 && "$1" == "--only" && -n "$2" ]]; then
    ONLY=$2
  else
    echo "usage: $0 [--only <shorthash>]" >&2
    exit 2
  fi
fi

die() {
  echo "$*" >&2
  exit 1
}

# Partials use a .partial suffix. The trap removes only those, and only under
# the work directory and the journey output directory.
cleanup() {
  local d f
  for d in "$WORK/png" "$WORK/webp" "$PUBLIC"; do
    [[ -d "$d" ]] || continue
    for f in "$d"/*.partial "$d"/.captures.json.partial; do
      [[ -e "$f" ]] || continue
      rm -f "$f"
    done
  done
}
trap cleanup EXIT

if [[ -z "$WORK" || "$WORK" != /* || "$WORK" == "/" ]]; then
  die "refusing work directory: ${WORK:-<empty>}"
fi
case "$WORK" in
  "$ROOT"|"$ROOT"/*) die "work directory must be outside the repo: $WORK" ;;
esac

for tool in "$CWEBP" "$FFMPEG" "$FFPROBE"; do
  [[ -x "$tool" ]] || die "missing tool: $tool"
done
command -v git >/dev/null || die "git is not on PATH"
command -v cmake >/dev/null || die "cmake is not on PATH"
command -v ninja >/dev/null || die "ninja is not on PATH"
command -v clang >/dev/null || die "clang is not on PATH"
command -v python3 >/dev/null || die "python3 is not on PATH"
[[ -f "$JOURNEY_JSON" ]] || die "missing $JOURNEY_JSON"

export PATH="/opt/homebrew/bin:/usr/bin:/bin:${PATH:-}"

mkdir -p "$WORK/src" "$WORK/png" "$WORK/webp" "$WORK/logs" "$PUBLIC"

# First line of each tool, without a pipefail+head SIGPIPE race.
first_line() {
  local out
  out=$("$@" 2>&1 || true)
  printf '%s\n' "${out%%$'\n'*}"
}
TOOL_CMAKE=$(first_line cmake --version)
TOOL_CLANG=$(first_line clang --version)
TOOL_CWEBP=$(first_line "$CWEBP" -version)
TOOL_FFMPEG=$(first_line "$FFMPEG" -version)

list_file="$WORK/commits.txt"
python3 - "$JOURNEY_JSON" "$ONLY" >"$list_file" <<'PY'
import json, sys
path, only = sys.argv[1], sys.argv[2]
with open(path, encoding="utf-8") as f:
    data = json.load(f)
if not isinstance(data, list) or not data:
    sys.exit("journey.json must be a non-empty list of chapters")
seen = []
known = []
for i, ch in enumerate(data):
    if not isinstance(ch, dict):
        sys.exit(f"chapter {i} is not an object")
    for key in ("before", "after"):
        h = ch.get(key)
        if not isinstance(h, str) or not h:
            sys.exit(f"chapter {i} has no {key} hash")
        if h not in known:
            known.append(h)
            seen.append(h)
if only:
    if only not in known:
        sys.exit(f"--only {only} is not a before or after hash in journey.json")
    seen = [only]
sys.stdout.write("\n".join(seen) + "\n")
PY

shorts=()
while IFS= read -r line || [[ -n "$line" ]]; do
  [[ -z "$line" ]] && continue
  shorts+=("$line")
done <"$list_file"
[[ ${#shorts[@]} -gt 0 ]] || die "no commits to capture"

records="$WORK/records.jsonl"
: >"$records"

# Usage text from the commit's binary. --help exits before a window; if that
# text has no camera list, a rejected camera name prints usage and exits too.
probe_usage() {
  local bin=$1
  local text
  text=$("$bin" --help 2>&1) || true
  if [[ "$text" != *"--camera"* ]]; then
    local probe
    probe=$("$bin" --camera __journey_probe__ 2>&1) || true
    text+=$'\n'"$probe"
  fi
  printf '%s\n' "$text"
}

parse_usage() {
  local text=$1
  python3 -c '
import re, sys
text = sys.stdin.read()
m = re.search(r"--camera\s+<([^>\n]+)>", text)
cams = []
if m:
    cams = [p.strip() for p in m.group(1).split("|") if p.strip()]
noui = "1" if re.search(r"(?m)^\s*--no-ui(?:\s|$)", text) else "0"
print(",".join(cams))
print(noui)
' <<<"$text"
}

has_cam() {
  local name=$1 list=$2
  [[ ",$list," == *",$name,"* ]]
}

remove_tree() {
  local tree=$1
  case "$tree" in
    "$WORK"/src/[0-9a-f]*) rm -rf "$tree" ;;
    *) die "refusing to remove $tree" ;;
  esac
}

append_record() {
  CAP_HASH=$1
  CAP_SHORT=$2
  CAP_DATE=$3
  CAP_VIEW=$4
  CAP_FLAGS=$5
  CAP_DEFAULTS=$6
  CAP_PNG_MD5=$7
  CAP_WEBP=$8
  CAP_WEBP_MD5=$9
  CAP_WIDTH=${10}
  CAP_HEIGHT=${11}
  export CAP_HASH CAP_SHORT CAP_DATE CAP_VIEW CAP_FLAGS CAP_DEFAULTS
  export CAP_PNG_MD5 CAP_WEBP CAP_WEBP_MD5 CAP_WIDTH CAP_HEIGHT
  python3 - "$records" <<'PY'
import json, os, sys
flags = [line for line in os.environ["CAP_FLAGS"].split("\n") if line != ""]
rec = {
    "hash": os.environ["CAP_HASH"],
    "shortHash": os.environ["CAP_SHORT"],
    "date": os.environ["CAP_DATE"],
    "view": os.environ["CAP_VIEW"],
    "flags": flags,
    "defaults": os.environ["CAP_DEFAULTS"],
    "pngMd5": os.environ["CAP_PNG_MD5"],
    "webpFile": os.environ["CAP_WEBP"],
    "webpMd5": os.environ["CAP_WEBP_MD5"],
    "width": int(os.environ["CAP_WIDTH"]),
    "height": int(os.environ["CAP_HEIGHT"]),
}
with open(sys.argv[1], "a", encoding="utf-8") as f:
    f.write(json.dumps(rec) + "\n")
PY
}

render_view() {
  local bin=$1 short=$2 full=$3 view=$4 noui=$5 date=$6
  local partial="$WORK/png/${short}-${view}.png.partial"
  local final="$WORK/png/${short}-${view}.png"
  local webp_partial="$WORK/webp/${short}-${view}.webp.partial"
  local webp_final="$WORK/webp/${short}-${view}.webp"
  local log="$WORK/logs/${short}-${view}.log"
  local -a args
  args=(--window "$WINDOW" --frames "$FRAMES" --screenshot "$partial" --camera "$view")
  local defaults="default"
  if [[ "$noui" == "1" ]]; then
    args+=(--no-ui)
  else
    defaults="default; no --no-ui in this commit's usage"
  fi

  rm -f "$partial" "$webp_partial"
  echo "$(date +%H:%M:%S) RENDER $short $view"
  set +e
  (
    cd "$(dirname "$bin")/.."
    "$bin" "${args[@]}"
  ) >"$log" 2>&1
  local code=$?
  set -e
  if [[ $code -ne 0 ]]; then
    rm -f "$partial"
    echo "render failed: commit $short ($full) view $view (exit $code)" >&2
    tail -n 40 "$log" >&2 || true
    exit 1
  fi
  if [[ ! -s "$partial" ]]; then
    echo "render failed: commit $short ($full) view $view produced a missing or empty PNG" >&2
    tail -n 40 "$log" >&2 || true
    rm -f "$partial"
    exit 1
  fi
  if ! "$FFMPEG" -v error -i "$partial" -f null -; then
    echo "PNG does not decode: commit $short ($full) view $view" >&2
    rm -f "$partial"
    exit 1
  fi
  local png_dims png_w png_h
  png_dims=$("$FFPROBE" -v error -select_streams v:0 -show_entries stream=width,height -of csv=p=0:s=x "$partial")
  png_w=${png_dims%x*}
  png_h=${png_dims#*x}
  mv -f "$partial" "$final"

  if ! "$CWEBP" -q "$QUALITY" -resize 1280 720 "$final" -o "$webp_partial" >"$WORK/logs/${short}-${view}.cwebp" 2>&1; then
    echo "cwebp failed: commit $short ($full) view $view" >&2
    tail -n 20 "$WORK/logs/${short}-${view}.cwebp" >&2 || true
    rm -f "$webp_partial"
    exit 1
  fi
  if [[ ! -s "$webp_partial" ]]; then
    echo "cwebp wrote an empty file: commit $short ($full) view $view" >&2
    rm -f "$webp_partial"
    exit 1
  fi
  if ! "$FFMPEG" -v error -i "$webp_partial" -f null -; then
    echo "WebP does not decode: commit $short ($full) view $view" >&2
    rm -f "$webp_partial"
    exit 1
  fi
  local dims w h
  dims=$("$FFPROBE" -v error -select_streams v:0 -show_entries stream=width,height -of csv=p=0:s=x "$webp_partial")
  w=${dims%x*}
  h=${dims#*x}
  if [[ "$w" != "1280" || "$h" != "720" ]]; then
    echo "WebP is ${w}x${h}, expected 1280x720: commit $short ($full) view $view" >&2
    rm -f "$webp_partial"
    exit 1
  fi
  mv -f "$webp_partial" "$webp_final"

  local png_md5 webp_md5 webp_bytes flags
  png_md5=$(md5 -q "$final")
  webp_md5=$(md5 -q "$webp_final")
  webp_bytes=$(stat -f%z "$webp_final")
  flags=$(printf '%s\n' "${args[@]}")
  append_record "$full" "$short" "$date" "$view" "$flags" "$defaults" "$png_md5" \
    "${short}-${view}.webp" "$webp_md5" "$w" "$h"
  echo "CAPTURE $short $view png=$png_md5 ${png_w}x${png_h} webp=$webp_md5 bytes=$webp_bytes ${w}x${h}"
}

build_commit() {
  local short=$1
  local full resolved
  if ! resolved=$(git -C "$ROOT" rev-parse --verify "${short}^{commit}" 2>&1); then
    die "commit does not resolve: $short ($resolved)"
  fi
  full=$resolved
  [[ "$full" =~ ^[0-9a-f]{40}$ ]] || die "refusing hash $full"
  [[ "$full" == "$short"* ]] || die "resolved $short to $full, which is not that commit"

  local date
  date=$(git -C "$ROOT" log -1 --format=%ad --date=format:%Y-%m-%d "$full")
  [[ "$date" =~ ^[0-9]{4}-[0-9]{2}-[0-9]{2}$ ]] || die "no author date for $full"

  local tree="$WORK/src/$full"
  local bin="$tree/build/lanterns"
  local marker="$tree/build-ok"
  local log="$WORK/logs/${short}-build.log"

  if [[ -f "$marker" && -x "$bin" && "$(head -n 1 "$marker")" == "$full" ]]; then
    echo "$(date +%H:%M:%S) REUSE build $short $full"
  else
    echo "$(date +%H:%M:%S) BUILD $short $full"
    if [[ -e "$tree" ]]; then
      remove_tree "$tree"
    fi
    mkdir -p "$tree"
    if ! git -C "$ROOT" archive "$full" | tar -x -C "$tree"; then
      remove_tree "$tree"
      die "git archive failed: commit $short ($full)"
    fi
    if ! cmake -S "$tree" -B "$tree/build" -G Ninja -DCMAKE_BUILD_TYPE=Release >"$log" 2>&1; then
      echo "build failed: commit $short ($full) during cmake configure" >&2
      tail -n 50 "$log" >&2 || true
      exit 1
    fi
    if ! cmake --build "$tree/build" >>"$log" 2>&1; then
      echo "build failed: commit $short ($full) during cmake --build" >&2
      tail -n 50 "$log" >&2 || true
      exit 1
    fi
    [[ -x "$bin" ]] || die "build failed: commit $short ($full) did not produce $bin"
    printf '%s\n' "$full" >"$marker"
  fi

  local usage parsed cams noui
  usage=$(probe_usage "$bin")
  parsed=$(parse_usage "$usage")
  cams=${parsed%%$'\n'*}
  noui=${parsed##*$'\n'}
  if ! has_cam reference "$cams"; then
    echo "commit $short ($full) does not accept camera reference (usage cameras: ${cams:-none})" >&2
    exit 1
  fi
  echo "$(date +%H:%M:%S) CAMERAS $short ${cams} no-ui=$noui"

  local view
  for view in reference lantern high; do
    if [[ "$view" == "reference" ]] || has_cam "$view" "$cams"; then
      render_view "$bin" "$short" "$full" "$view" "$noui" "$date"
    fi
  done
}

for short in "${shorts[@]}"; do
  build_commit "$short"
done

export JOURNEY_JSON RECORDS="$records" PUBLIC WORK ONLY
export TOOL_CMAKE TOOL_CLANG TOOL_CWEBP TOOL_FFMPEG WINDOW FRAMES QUALITY
python3 <<'PY'
import hashlib, json, os, shutil, sys
from datetime import datetime, timezone
from pathlib import Path

public = Path(os.environ["PUBLIC"])
work = Path(os.environ["WORK"])
records_path = Path(os.environ["RECORDS"])
journey_path = Path(os.environ["JOURNEY_JSON"])
only = os.environ.get("ONLY", "")
webp_dir = work / "webp"
png_dir = work / "png"

records = []
for line in records_path.read_text(encoding="utf-8").splitlines():
    if line.strip():
        records.append(json.loads(line))
if not records:
    sys.exit("no capture records were written")

def md5(path: Path) -> str:
    h = hashlib.md5()
    with path.open("rb") as f:
        for chunk in iter(lambda: f.read(1 << 20), b""):
            h.update(chunk)
    return h.hexdigest()

for rec in records:
    src = webp_dir / rec["webpFile"]
    if not src.is_file() or src.stat().st_size == 0:
        sys.exit(f"missing webp for {rec['shortHash']} {rec['view']}")
    if md5(src) != rec["webpMd5"]:
        sys.exit(f"webp md5 changed before publish: {rec['webpFile']}")
    tmp = public / (rec["webpFile"] + ".partial")
    shutil.copyfile(src, tmp)
    os.replace(tmp, public / rec["webpFile"])
    if md5(public / rec["webpFile"]) != rec["webpMd5"]:
        sys.exit(f"published webp md5 mismatch: {rec['webpFile']}")

chapters = json.loads(journey_path.read_text(encoding="utf-8"))
order = []
for ch in chapters:
    for key in ("before", "after"):
        if ch[key] not in order:
            order.append(ch[key])
view_rank = {"reference": 0, "lantern": 1, "high": 2}

merged = records
if only:
    existing = public / "captures.json"
    if existing.is_file():
        old = json.loads(existing.read_text(encoding="utf-8"))
        if not isinstance(old, dict) or not isinstance(old.get("captures"), list):
            sys.exit("existing captures.json is not usable for --only; refusing to overwrite it")
        kept = [c for c in old["captures"] if c.get("shortHash") != only]
        merged = kept + records

rank = {h: i for i, h in enumerate(order)}
merged.sort(key=lambda c: (rank.get(c["shortHash"], 999), view_rank.get(c["view"], 9), c["view"]))

if not only:
    keep = {c["webpFile"] for c in merged}
    for path in public.glob("*.webp"):
        if path.name not in keep:
            path.unlink()

doc = {
    "schemaVersion": 1,
    "generatedAt": datetime.now(timezone.utc).strftime("%Y-%m-%dT%H:%M:%SZ"),
    "tools": {
        "cmake": os.environ["TOOL_CMAKE"],
        "clang": os.environ["TOOL_CLANG"],
        "cwebp": os.environ["TOOL_CWEBP"],
        "ffmpeg": os.environ["TOOL_FFMPEG"],
    },
    "settings": {
        "window": os.environ["WINDOW"],
        "frames": int(os.environ["FRAMES"]),
        "quality": int(os.environ["QUALITY"]),
    },
    "captures": merged,
}
tmp = public / ".captures.json.partial"
tmp.write_text(json.dumps(doc, indent=2) + "\n", encoding="utf-8")
os.replace(tmp, public / "captures.json")

by = {}
for rec in merged:
    by.setdefault(rec["shortHash"], {})[rec["view"]] = rec

print("IDENTICAL before/after (every shared view):")
found = False
for ch in chapters:
    if only and only not in (ch["before"], ch["after"]):
        continue
    before = by.get(ch["before"], {})
    after = by.get(ch["after"], {})
    shared = [v for v in ("reference", "lantern", "high") if v in before and v in after]
    # A view rendered on a previous run still counts if its PNG is on disk.
    disk_shared = []
    for view in ("reference", "lantern", "high"):
        b = png_dir / f"{ch['before']}-{view}.png"
        a = png_dir / f"{ch['after']}-{view}.png"
        if b.is_file() and a.is_file():
            disk_shared.append(view)
    views = disk_shared or shared
    if not views:
        print(f"  SKIP {ch['id']} (no shared view on disk)")
        continue
    same = True
    for view in views:
        b = png_dir / f"{ch['before']}-{view}.png"
        a = png_dir / f"{ch['after']}-{view}.png"
        if not b.is_file() or not a.is_file() or md5(b) != md5(a):
            same = False
            break
    if same:
        found = True
        print(f"  IDENTICAL {ch['id']} {ch['title']} views={','.join(views)}")
if not found:
    print("  none")
print("CAPTURE_DONE")
PY
