#!/usr/bin/env bash
set -Eeuo pipefail

GATEWAY_CONFIG="${GATEWAY_CONFIG:-/tmp/inventory-gateway.json}"
GATEWAY_LOG="${GATEWAY_LOG:-/tmp/inventory-gateway.log}"
GATEWAY_STAMP="${GATEWAY_STAMP:-/tmp/inventory-gateway.stamp}"
FIRESTORM_ROOT="${FIRESTORM_ROOT:-/agent/repos/phoenix-firestorm}"
OUTLEAP_ROOT="${OUTLEAP_ROOT:-/agent/repos/outleap}"
OUTLEAP_VENV="${OUTLEAP_VENV:-$OUTLEAP_ROOT/.venv}"
MCP_SRC="${MCP_SRC:-}"
PLAYWRIGHT_PROXY_BUILD="${PLAYWRIGHT_PROXY_BUILD:-}"
WORKFLOW_MCP_BUILD="${WORKFLOW_MCP_BUILD:-}"
WORKFLOW_AUDIT_PATH="${WORKFLOW_AUDIT_PATH:-/tmp/sl-inventory-workflow/audit.jsonl}"
CACHE_ZIP="${CACHE_ZIP:-}"
CACHE_DIR="${CACHE_DIR:-${HOME}/.firestorm_x64/cache}"
PLAYWRIGHT_PROXY="${PLAYWRIGHT_PROXY:-/tmp/playwright-mcp-proxy}"
WORKFLOW_MCP="${WORKFLOW_MCP:-/tmp/sl-inventory-workflow-mcp}"
CHROME_LOG="${CHROME_LOG:-/tmp/chrome-cdp.log}"
PLAYWRIGHT_LOG="${PLAYWRIGHT_LOG:-/tmp/playwright-mcp.log}"
CDP_PORT="${CDP_PORT:-9399}"
PLAYWRIGHT_PORT="${PLAYWRIGHT_PORT:-8931}"
GATEWAY_PORT="${GATEWAY_PORT:-8000}"

export PATH="/usr/local/bin:${PATH}"
export DISPLAY="${DISPLAY:-:1}"
export XAUTHORITY="${XAUTHORITY:-$HOME/.Xauthority}"

port_open() {
    (echo >/dev/tcp/127.0.0.1/"$1") >/dev/null 2>&1
}

wait_port() {
    local port="$1"
    local label="$2"
    local tries="${3:-30}"
    local _
    for _ in $(seq 1 "$tries"); do
        if port_open "$port"; then
            return 0
        fi
        sleep 1
    done
    printf '%s did not listen on port %s.\n' "$label" "$port" >&2
    exit 1
}

gateway_pids() {
    pgrep -f "/usr/local/bin/supergateway --config ${GATEWAY_CONFIG}" || true
}

stop_gateway() {
    local pid child
    for pid in $(gateway_pids); do
        for child in $(pgrep -P "$pid" || true); do
            kill "$child" || true
        done
        kill "$pid" || true
    done
    for pid in $(pgrep -f 'firestorm-inventory-mcp' || true); do
        kill "$pid" || true
    done
    for _ in 1 2 3 4 5 6 7 8 9 10; do
        if ! port_open "$GATEWAY_PORT" && ! port_open 9063 && ! pgrep -f 'firestorm-inventory-mcp' >/dev/null; then
            return 0
        fi
        sleep 1
    done
    for pid in $(pgrep -f 'firestorm-inventory-mcp' || true); do
        kill -9 "$pid" || true
    done
    for _ in 1 2 3 4 5; do
        if ! port_open "$GATEWAY_PORT" && ! port_open 9063 && ! pgrep -f 'firestorm-inventory-mcp' >/dev/null; then
            return 0
        fi
        sleep 1
    done
    printf 'Inventory gateway stayed on port %s.\n' "$GATEWAY_PORT" >&2
    exit 1
}

start_gateway() {
    nohup /usr/local/bin/supergateway --config "$GATEWAY_CONFIG" >>"$GATEWAY_LOG" 2>&1 &
    wait_port "$GATEWAY_PORT" "Inventory gateway" 10
    wait_port 9063 "Inventory LEAP" 10
}

binary_stamp() {
    sha256sum "$PLAYWRIGHT_PROXY" "$WORKFLOW_MCP" | awk '{print $1}' | paste -sd' ' -
}

inspector() {
    timeout --kill-after=5 30 \
        npx -y @modelcontextprotocol/inspector --cli --quiet --format json \
        --connect-timeout 15000 "$@"
}

check_mcp() {
    local name="$1"
    shift
    local output status
    if output=$(inspector "$@" 2>&1); then
        return 0
    else
        status=$?
    fi
    STACK_FAIL="$name"
    if [[ "$status" -eq 124 || "$status" -eq 137 ]]; then
        STACK_ERR="Inspector timed out."
        if [[ -n "$output" ]]; then
            STACK_ERR="${STACK_ERR} ${output}"
        fi
    elif [[ -n "$output" ]]; then
        STACK_ERR="$output"
    else
        STACK_ERR="Inspector gave no error text."
    fi
    return 1
}

stack_ok() {
    check_mcp inventory --protocol-era modern \
        "http://127.0.0.1:${GATEWAY_PORT}/inventory/mcp" \
        --method tools/list || return 1
    check_mcp workflow \
        "http://127.0.0.1:${GATEWAY_PORT}/workflow/mcp" \
        --method tools/list || return 1
    check_mcp playwright \
        "http://127.0.0.1:${GATEWAY_PORT}/playwright/mcp" \
        --method tools/call --tool-name browser_tabs --tool-arg action=list || return 1
}

wait_stack() {
    local _
    for _ in $(seq 1 10); do
        if stack_ok; then
            return 0
        fi
        sleep 1
    done
    return 1
}

if ! pgrep -x pulseaudio >/dev/null; then
    pulseaudio --start --exit-idle-time=-1
fi

if [[ -n "$CACHE_ZIP" && -f "$CACHE_ZIP" ]]; then
    mkdir -p "$CACHE_DIR"
    python3 - "$CACHE_ZIP" "$CACHE_DIR" <<'PY'
import sys
import zipfile
from pathlib import Path

zip_path = Path(sys.argv[1])
cache_dir = Path(sys.argv[2])
with zipfile.ZipFile(zip_path) as archive:
    for info in archive.infolist():
        name = Path(info.filename).name
        if not name.endswith(".inv.llsd.gz"):
            continue
        dest = cache_dir / name
        if dest.exists():
            continue
        dest.write_bytes(archive.read(info))
PY
fi

git -C "$FIRESTORM_ROOT" fetch origin fork
git -C "$FIRESTORM_ROOT" checkout --detach origin/fork
git -C "$OUTLEAP_ROOT" fetch origin fork
git -C "$OUTLEAP_ROOT" checkout --detach origin/fork

if [[ ! -x "$OUTLEAP_VENV/bin/firestorm-inventory-mcp" ]]; then
    printf 'firestorm-inventory-mcp is missing.\n' >&2
    exit 1
fi

if ! "$OUTLEAP_VENV/bin/python" -c "from outleap.inventory_mcp import main"; then
    printf 'outleap.inventory_mcp failed to import.\n' >&2
    exit 1
fi

if [[ ! -x /usr/local/bin/supergateway ]]; then
    printf 'supergateway is missing.\n' >&2
    exit 1
fi

if [[ ! -x /usr/local/bin/google-chrome ]]; then
    printf 'google-chrome is missing.\n' >&2
    exit 1
fi

if [[ -z "$MCP_SRC" || -z "$PLAYWRIGHT_PROXY_BUILD" || -z "$WORKFLOW_MCP_BUILD" ]]; then
    printf 'Set MCP_SRC, PLAYWRIGHT_PROXY_BUILD, and WORKFLOW_MCP_BUILD.\n' >&2
    exit 1
fi

if [[ ! -d "$MCP_SRC" ]]; then
    printf 'MCP source checkout is missing.\n' >&2
    exit 1
fi

if ! port_open "$CDP_PORT"; then
    nohup /usr/local/bin/google-chrome >"$CHROME_LOG" 2>&1 &
fi
wait_port "$CDP_PORT" "Chrome CDP" 30

if ! port_open "$PLAYWRIGHT_PORT"; then
    nohup npx -y @playwright/mcp@0.0.88 --port "$PLAYWRIGHT_PORT" --host 127.0.0.1 \
        --cdp-endpoint="http://127.0.0.1:${CDP_PORT}" \
        --shared-browser-context \
        --codegen none \
        --snapshot-mode none >"$PLAYWRIGHT_LOG" 2>&1 &
fi
wait_port "$PLAYWRIGHT_PORT" "Playwright MCP" 30

(
    cd "$MCP_SRC"
    go build -o "$PLAYWRIGHT_PROXY" "$PLAYWRIGHT_PROXY_BUILD"
    go build -o "$WORKFLOW_MCP" "$WORKFLOW_MCP_BUILD"
)

mkdir -p "$(dirname "$WORKFLOW_AUDIT_PATH")"

cat > "${GATEWAY_CONFIG}.next" <<EOF
{
  "mcpServers": {
    "inventory": {
      "command": "/agent/repos/outleap/.venv/bin/firestorm-inventory-mcp",
      "outputTransport": "streamableHttp",
      "stateful": true,
      "processSharing": "all",
      "minProcesses": 1,
      "maxProcesses": 1,
      "streamableHttpPath": "/mcp"
    },
    "playwright": {
      "command": "${PLAYWRIGHT_PROXY}",
      "env": {
        "MCP_URL": "http://127.0.0.1:${PLAYWRIGHT_PORT}/mcp"
      },
      "outputTransport": "streamableHttp",
      "stateful": true,
      "processSharing": "all",
      "minProcesses": 1,
      "maxProcesses": 1,
      "streamableHttpPath": "/mcp"
    },
    "workflow": {
      "command": "${WORKFLOW_MCP}",
      "env": {
        "SL_INVENTORY_MCP_URL": "http://127.0.0.1:${GATEWAY_PORT}/inventory/mcp",
        "SL_WORKFLOW_AUDIT_PATH": "${WORKFLOW_AUDIT_PATH}"
      },
      "outputTransport": "streamableHttp",
      "stateful": true,
      "processSharing": "all",
      "minProcesses": 1,
      "maxProcesses": 1,
      "streamableHttpPath": "/mcp"
    }
  },
  "port": ${GATEWAY_PORT},
  "host": "127.0.0.1",
  "logLevel": "info"
}
EOF

stamp_now="$(binary_stamp)"
restart=0
if port_open "$GATEWAY_PORT"; then
    if [[ ! -f "$GATEWAY_CONFIG" ]] || ! cmp -s "$GATEWAY_CONFIG" "${GATEWAY_CONFIG}.next"; then
        restart=1
    elif [[ ! -f "$GATEWAY_STAMP" ]] || [[ "$(cat "$GATEWAY_STAMP")" != "$stamp_now" ]]; then
        restart=1
    fi
fi
if [[ "$restart" -eq 1 ]]; then
    stop_gateway
fi
mv "${GATEWAY_CONFIG}.next" "$GATEWAY_CONFIG"

if ! port_open "$GATEWAY_PORT"; then
    start_gateway
fi

if ! wait_stack; then
    stop_gateway
    start_gateway
    if ! wait_stack; then
        if [[ -n "${STACK_FAIL:-}" ]]; then
            printf '%s check failed.\n' "$STACK_FAIL" >&2
            printf '%s\n' "$STACK_ERR" >&2
        fi
        printf 'MCP stack is not working.\n' >&2
        exit 1
    fi
fi

printf '%s\n' "$stamp_now" >"$GATEWAY_STAMP"
printf 'MCP stack ok.\n'
