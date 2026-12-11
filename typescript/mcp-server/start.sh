#!/usr/bin/env bash
# Bootstraps and launches the TurboTwin MCP server.
#
# Works in both layouts:
#   - Monorepo:  @turbotwin/sdk at packages/turbotwin-sdk, @turbotwin/import-core
#                at packages/turbotwin-import-core (relative to repo root)
#   - Published: ../sdk and ../import-core (relative to mcp-server)
#
# Both paths are resolved from mcp-server/package.json's `file:<path>`
# dependencies, so the script stays correct after publish-sdk.sh rewrites them.

set -euo pipefail

MCP_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"

# ── Resolve the file: deps from package.json (single source of truth) ────────
dep_dir() {
  MCP_DIR="$MCP_DIR" DEP="$1" node -e '
    const fs = require("fs"), p = require("path");
    const dir = process.env.MCP_DIR, name = process.env.DEP;
    const pkg = JSON.parse(fs.readFileSync(p.join(dir, "package.json"), "utf8"));
    const dep = (pkg.dependencies || {})[name] || "";
    const m = dep.match(/^file:(.+)$/);
    if (!m) { console.error(name + " dep is not a file: reference: " + dep); process.exit(2); }
    console.log(p.resolve(dir, m[1]));
  '
}
SDK_DIR="$(dep_dir @turbotwin/sdk)" || {
  echo "[start.sh] ERROR: could not resolve @turbotwin/sdk path from package.json" >&2
  exit 1
}
IMPORT_CORE_DIR="$(dep_dir @turbotwin/import-core)" || {
  echo "[start.sh] ERROR: could not resolve @turbotwin/import-core path from package.json" >&2
  exit 1
}

SDK_SRC="$SDK_DIR/src"

# ── Helpers ──────────────────────────────────────────────────────────────────
dist_is_stale() {
  # dist_is_stale <built file> <input>...: true when the built file is missing
  # or any file under an input is newer. One find per input that stops at the
  # first hit: process spawns are slow under Git Bash, and the
  # find|sort|tail pipeline this replaced cost seconds on every start.
  local built="$1" input
  shift
  [ -f "$built" ] || return 0
  for input in "$@"; do
    [ -n "$(find "$input" -newer "$built" -print -quit 2>/dev/null)" ] && return 0
  done
  return 1
}

ensure_deps_installed() {
  local dir="$1"
  # npm writes node_modules/.package-lock.json on every install, so it's a
  # reliable "last installed" sentinel (node_modules/ dir mtime is not).
  local sentinel="$dir/node_modules/.package-lock.json"
  if [ ! -f "$sentinel" ] || [ "$dir/package.json" -nt "$sentinel" ]; then
    echo "[start.sh] Installing deps in $(basename "$dir")..." >&2
    # npm 12 defaults allow-remote to none, which refuses import-core's
    # xlsx tarball pin (cdn.sheetjs.com) and kills the server at startup.
    (cd "$dir" && npm install --silent --allow-remote=all)
  fi
}

ensure_sdk_built() {
  ensure_deps_installed "$SDK_DIR"
  if dist_is_stale "$SDK_DIR/dist/index.js" "$SDK_SRC"; then
    echo "[start.sh] turbotwin-sdk dist is stale vs. src/ — rebuilding..." >&2
    (cd "$SDK_DIR" && npm run build --silent)
  fi
}

# The server runs from its build, not `npx tsx src/index.ts`: transpiling on
# every start took 5-30+ s and tripped Claude Code's 30 s MCP connect timeout
# whenever the machine was busy. The SDK and import-core stay external to the
# bundle, so only this package's own inputs can make it stale.
ensure_mcp_built() {
  if dist_is_stale "$MCP_DIR/dist/index.js" "$MCP_DIR/src" "$MCP_DIR/package.json" "$MCP_DIR/vite.config.ts"; then
    echo "[start.sh] mcp-server dist is stale vs. src/ — rebuilding..." >&2
    (cd "$MCP_DIR" && npm run build --silent)
  fi
}

# ── Main ─────────────────────────────────────────────────────────────────────
ensure_sdk_built
# mcp-server's install runs this file: dep's prepare (its build), which needs
# the package's own devDependencies, and the server imports its dependencies.
ensure_deps_installed "$IMPORT_CORE_DIR"
ensure_deps_installed "$MCP_DIR"
ensure_mcp_built

# Reported by --version and get_connection_status; the plugin bundle sets its own.
export TT_MCP_VERSION="${TT_MCP_VERSION:-dev}" TT_MCP_COMMIT="${TT_MCP_COMMIT:-$(git -C "$MCP_DIR" rev-parse --short=10 HEAD 2>/dev/null || true)}"
exec node "$MCP_DIR/dist/index.js"
