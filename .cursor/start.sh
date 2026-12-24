#!/usr/bin/env bash
set -Eeuo pipefail

READY_FILE="${READY_FILE:-$HOME/.cache/cloud-vm-fork-install}"
GATEWAY_CONFIG="${GATEWAY_CONFIG:-/tmp/inventory-gateway.json}"
GATEWAY_LOG="${GATEWAY_LOG:-/tmp/inventory-gateway.log}"

if ! pgrep -x pulseaudio >/dev/null; then
    pulseaudio --start --exit-idle-time=-1
fi

if [[ ! -f "$READY_FILE" ]]; then
    printf 'Fork install marker is missing: %s\n' "$READY_FILE" >&2
    exit 0
fi

if [[ ! -x /usr/local/bin/firestorm-inventory-mcp ]]; then
    printf 'firestorm-inventory-mcp is missing.\n' >&2
    exit 0
fi

if [[ ! -x /usr/local/bin/supergateway ]]; then
    printf 'supergateway is missing.\n' >&2
    exit 0
fi

cat > "$GATEWAY_CONFIG" <<'EOF'
{
  "mcpServers": {
    "inventory": {
      "command": "/usr/local/bin/firestorm-inventory-mcp",
      "processSharing": "all",
      "minProcesses": 1,
      "maxProcesses": 1
    }
  }
}
EOF

if ! (echo >/dev/tcp/127.0.0.1/8000) >/dev/null 2>&1; then
    nohup /usr/local/bin/supergateway \
        --config "$GATEWAY_CONFIG" \
        --outputTransport streamableHttp \
        --port 8000 \
        --streamableHttpPath /mcp \
        --stateful \
        >"$GATEWAY_LOG" 2>&1 &
fi
