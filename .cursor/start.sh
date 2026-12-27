#!/usr/bin/env bash
set -Eeuo pipefail

GATEWAY_CONFIG="${GATEWAY_CONFIG:-/tmp/inventory-gateway.json}"
GATEWAY_LOG="${GATEWAY_LOG:-/tmp/inventory-gateway.log}"
FIRESTORM_ROOT="${FIRESTORM_ROOT:-/agent/repos/phoenix-firestorm}"
OUTLEAP_ROOT="${OUTLEAP_ROOT:-/agent/repos/outleap}"
OUTLEAP_VENV="${OUTLEAP_VENV:-$OUTLEAP_ROOT/.venv}"
FS_INVENTORY_ROOT="${FS_INVENTORY_ROOT:-/agent/repos/fs-inventory}"

if ! pgrep -x pulseaudio >/dev/null; then
    pulseaudio --start --exit-idle-time=-1
fi

git -C "$FIRESTORM_ROOT" fetch origin fork
git -C "$FIRESTORM_ROOT" checkout --detach origin/fork
git -C "$OUTLEAP_ROOT" fetch origin fork
git -C "$OUTLEAP_ROOT" checkout --detach origin/fork

if [[ -d "$FS_INVENTORY_ROOT/.git" ]]; then
    git -C "$FS_INVENTORY_ROOT" fetch origin main
    if [[ ! -f "$FS_INVENTORY_ROOT/go.mod" \
        || ! -d "$FS_INVENTORY_ROOT/tools/sl-inventory-workflow-mcp" \
        || ! -d "$FS_INVENTORY_ROOT/tools/playwright-mcp-proxy" ]]; then
        git -C "$FS_INVENTORY_ROOT" checkout origin/main -- go.mod go.sum tools .cursor/mcp.json
    fi
fi

if [[ ! -f "$FS_INVENTORY_ROOT/go.mod" \
    || ! -d "$FS_INVENTORY_ROOT/tools/sl-inventory-workflow-mcp/cmd/sl-inventory-workflow-mcp" \
    || ! -d "$FS_INVENTORY_ROOT/tools/playwright-mcp-proxy" ]]; then
    printf 'fs-inventory MCP sources are missing at %s.\n' "$FS_INVENTORY_ROOT" >&2
    exit 1
fi

if [[ ! -x /usr/local/bin/go ]]; then
    printf 'go is missing at /usr/local/bin/go.\n' >&2
    exit 1
fi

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

cat > "$GATEWAY_CONFIG" <<'EOF'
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
    }
  },
  "port": 8000,
  "host": "127.0.0.1",
  "logLevel": "info"
}
EOF

if ! (echo >/dev/tcp/127.0.0.1/8000) >/dev/null 2>&1; then
    nohup /usr/local/bin/supergateway --config "$GATEWAY_CONFIG" >"$GATEWAY_LOG" 2>&1 &
fi

for _ in 1 2 3 4 5 6 7 8 9 10; do
    if (echo >/dev/tcp/127.0.0.1/8000) >/dev/null 2>&1; then
        exit 0
    fi
    sleep 1
done
printf 'Inventory gateway did not listen on port 8000.\n' >&2
exit 1
