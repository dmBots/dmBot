#!/usr/bin/env bash
# 配置 Linux SocketCAN 接口（需要 root）。
# 用法: ./setup_can.sh [can0] [仲裁段波特率] [数据段波特率]
set -euo pipefail

IFACE="${1:-can0}"
BITRATE="${2:-1000000}"
DBITRATE="${3:-5000000}"

sudo ip link set "${IFACE}" down 2>/dev/null || true
sudo ip link set "${IFACE}" type can bitrate "${BITRATE}" dbitrate "${DBITRATE}" fd on
sudo ip link set "${IFACE}" up
ip -details link show "${IFACE}"
