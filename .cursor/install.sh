#!/usr/bin/env bash
set -Eeuo pipefail

if [[ -d /agent/repos/phoenix-firestorm ]]; then
    FIRESTORM_ROOT="/agent/repos/phoenix-firestorm"
else
    FIRESTORM_ROOT="${FIRESTORM_ROOT:-$PWD}"
fi
OUTLEAP_ROOT="${OUTLEAP_ROOT:-/agent/repos/outleap}"
SRC_ROOT="${SRC_ROOT:-$HOME/src}"
BUILD_VARIABLES_ROOT="${BUILD_VARIABLES_ROOT:-$SRC_ROOT/fs-build-variables}"
BUILD_VARIABLES_COMMIT="c17312d38377c003977cf5b6dcc83c6042eba194"
AUTOBUILD_ROOT="${AUTOBUILD_ROOT:-$SRC_ROOT/autobuild}"
AUTOBUILD_COMMIT="main"
VENV_ROOT="${VENV_ROOT:-$HOME/.venvs/firestorm-build}"
OUTLEAP_VENV="${OUTLEAP_VENV:-/opt/outleap}"
FIRESTORM_RELEASE_REF="Firestorm_Release_7.2.5.81788"
BUILD_LOG="${BUILD_LOG:-$HOME/.cache/firestorm-fork-releasefs-open-avx2.log}"
READY_FILE="${READY_FILE:-$HOME/.cache/cloud-vm-fork-install}"
CONFIGURE_FLAGS=(--avx2 --no-opensim --chan Releasex64)
BUILD_CACHE="$FIRESTORM_ROOT/build-linux-x86_64/CMakeCache.txt"
GO_VERSION="1.25.5"
NODE_VERSION="22.24.0"
SUPERGATEWAY_VERSION="4.5.0"

require_cache_flag() {
    local expected="$1"
    if ! grep -qx "$expected" "$BUILD_CACHE"; then
        printf 'Build cache is missing %s.\n' "$expected" >&2
        exit 1
    fi
}

require_agreed_cache() {
    require_cache_flag 'USE_AVX2_OPTIMIZATION:BOOL=ON'
    require_cache_flag 'OPENSIM:BOOL=OFF'
    require_cache_flag 'USE_KDU:BOOL=OFF'
    require_cache_flag 'USE_FMODSTUDIO:BOOL=OFF'
    require_cache_flag 'VIEWER_CHANNEL:STRING=Firestorm-Releasex64'
}

checkout_fork() {
    local root="$1"
    git -C "$root" fetch origin fork
    git -C "$root" checkout --detach origin/fork
}

mkdir -p "$SRC_ROOT" "$HOME/.config" "$(dirname "$BUILD_LOG")" /opt /usr/local/lib

if [[ ! -f "$FIRESTORM_ROOT/.cursor/start.sh" ]]; then
    printf 'Start script is missing before the fork checkout.\n' >&2
    exit 1
fi
install -m 0755 "$FIRESTORM_ROOT/.cursor/start.sh" /usr/local/lib/cloud-vm-start.sh

if ! command -v pulseaudio >/dev/null || ! command -v python3.11 >/dev/null; then
    apt-get update
    apt-get install -y --no-install-recommends pulseaudio python3.11 python3.11-venv
fi

checkout_fork "$FIRESTORM_ROOT"
if [[ ! -f "$FIRESTORM_ROOT/indra/newview/llinventorylistener.cpp" ]]; then
    printf 'Inventory LEAP listener is missing after checkout of origin/fork.\n' >&2
    exit 1
fi
git -C "$FIRESTORM_ROOT" fetch --tags origin
if ! git -C "$FIRESTORM_ROOT" merge-base --is-ancestor "$FIRESTORM_RELEASE_REF" HEAD; then
    printf 'Fork checkout does not contain %s.\n' "$FIRESTORM_RELEASE_REF" >&2
    exit 1
fi

if [[ ! -d "$OUTLEAP_ROOT/.git" ]]; then
    printf 'Outleap repository is missing at %s.\n' "$OUTLEAP_ROOT" >&2
    exit 1
fi
checkout_fork "$OUTLEAP_ROOT"

if [[ ! -d "$BUILD_VARIABLES_ROOT/.git" ]]; then
    git clone https://github.com/KaerisTasaan/fs-build-variables.git "$BUILD_VARIABLES_ROOT"
fi
git -C "$BUILD_VARIABLES_ROOT" fetch --tags origin
git -C "$BUILD_VARIABLES_ROOT" checkout --detach "$BUILD_VARIABLES_COMMIT"

if [[ ! -d "$AUTOBUILD_ROOT/.git" ]]; then
    git clone https://github.com/KaerisTasaan/autobuild.git "$AUTOBUILD_ROOT"
fi
git -C "$AUTOBUILD_ROOT" fetch origin "$AUTOBUILD_COMMIT"
git -C "$AUTOBUILD_ROOT" checkout --detach "origin/$AUTOBUILD_COMMIT"

python3 -m venv "$VENV_ROOT"
# shellcheck disable=SC1091
source "$VENV_ROOT/bin/activate"
python -m pip install --upgrade pip
python -m pip install "$AUTOBUILD_ROOT"
python -m pip install -r "$FIRESTORM_ROOT/requirements.txt"

python3.11 -m venv "$OUTLEAP_VENV"
"$OUTLEAP_VENV/bin/pip" install --upgrade pip
"$OUTLEAP_VENV/bin/pip" install "$OUTLEAP_ROOT"
ln -sfn "$OUTLEAP_VENV/bin/outleap-agent" /usr/local/bin/outleap-agent
ln -sfn "$OUTLEAP_VENV/bin/firestorm-inventory-mcp" /usr/local/bin/firestorm-inventory-mcp

if [[ ! -x /usr/local/go/bin/go ]] || ! /usr/local/go/bin/go version | grep -q "go${GO_VERSION} "; then
    curl -fsSL "https://go.dev/dl/go${GO_VERSION}.linux-amd64.tar.gz" -o /tmp/go.tgz
    rm -rf /usr/local/go
    tar -C /usr/local -xzf /tmp/go.tgz
    rm -f /tmp/go.tgz
fi
ln -sfn /usr/local/go/bin/go /usr/local/bin/go
ln -sfn /usr/local/go/bin/gofmt /usr/local/bin/gofmt

if [[ ! -x /usr/local/bin/node ]] || ! /usr/local/bin/node --version | grep -qx "v${NODE_VERSION}"; then
    curl -fsSL "https://nodejs.org/dist/v${NODE_VERSION}/node-v${NODE_VERSION}-linux-x64.tar.xz" -o /tmp/node.tar.xz
    tar -C /usr/local --strip-components=1 -xJf /tmp/node.tar.xz
    rm -f /tmp/node.tar.xz
fi
/usr/local/bin/npm install -g --prefix /usr/local "supergateway@${SUPERGATEWAY_VERSION}"

export AUTOBUILD_VARIABLES_FILE="$BUILD_VARIABLES_ROOT/variables"
export CC=gcc-14
export CXX=g++-14
export PATH="$VENV_ROOT/bin:$PATH"

cat > "$HOME/.config/firestorm-build.env" <<EOF
export FIRESTORM_ROOT=$(printf '%q' "$FIRESTORM_ROOT")
export BUILD_VARIABLES_ROOT=$(printf '%q' "$BUILD_VARIABLES_ROOT")
export AUTOBUILD_VARIABLES_FILE=$(printf '%q' "$AUTOBUILD_VARIABLES_FILE")
export CC=$(printf '%q' "$CC")
export CXX=$(printf '%q' "$CXX")
export PATH=$(printf '%q' "$VENV_ROOT/bin"):\$PATH
EOF

(
    cd "$FIRESTORM_ROOT"
    {
        printf 'Source commit: %s\n' "$(git rev-parse HEAD)"
        printf 'Release ancestor: %s\n' "$FIRESTORM_RELEASE_REF"
        printf 'Configure flags: %s\n' "${CONFIGURE_FLAGS[*]}"
        printf 'Started: %s\n' "$(date --iso-8601=seconds)"
        /usr/bin/time -v "$VENV_ROOT/bin/autobuild" configure -A 64 -c ReleaseFS_open -- "${CONFIGURE_FLAGS[@]}"
        require_agreed_cache
        /usr/bin/time -v "$VENV_ROOT/bin/autobuild" build -A 64 -c ReleaseFS_open -- "${CONFIGURE_FLAGS[@]}"
        require_agreed_cache
        printf 'Completed: %s\n' "$(date --iso-8601=seconds)"
    } 2>&1 | tee "$BUILD_LOG"
)

VIEWER_BIN=""
for candidate in \
    "$FIRESTORM_ROOT/build-linux-x86_64/newview/packaged/firestorm" \
    "$FIRESTORM_ROOT/build-linux-x86_64/newview/firestorm" \
    "$FIRESTORM_ROOT/build-linux-x86_64/newview/packaged/bin/do-not-directly-run-firestorm-bin" \
    "$FIRESTORM_ROOT/build-linux-x86_64/newview/firestorm-bin"
do
    if [[ -e "$candidate" ]]; then
        VIEWER_BIN="$candidate"
        break
    fi
done
if [[ -z "$VIEWER_BIN" ]]; then
    printf 'Fork viewer binary is missing after the build.\n' >&2
    exit 1
fi

{
    printf 'firestorm_commit=%s\n' "$(git -C "$FIRESTORM_ROOT" rev-parse HEAD)"
    printf 'outleap_commit=%s\n' "$(git -C "$OUTLEAP_ROOT" rev-parse HEAD)"
    printf 'viewer=%s\n' "$VIEWER_BIN"
    printf 'outleap_agent=/usr/local/bin/outleap-agent\n'
    printf 'inventory_mcp=/usr/local/bin/firestorm-inventory-mcp\n'
} > "$READY_FILE"

printf 'Build environment ready.\n'
printf 'Source: %s\n' "$FIRESTORM_ROOT"
printf 'Firestorm fork: %s\n' "$(git -C "$FIRESTORM_ROOT" rev-parse HEAD)"
printf 'Outleap fork: %s\n' "$(git -C "$OUTLEAP_ROOT" rev-parse HEAD)"
printf 'Viewer: %s\n' "$VIEWER_BIN"
printf 'Build variables: %s\n' "$BUILD_VARIABLES_ROOT"
printf 'Autobuild: %s\n' "$("$VENV_ROOT/bin/autobuild" --version)"
printf 'Build log: %s\n' "$BUILD_LOG"
printf 'Ready file: %s\n' "$READY_FILE"
