#!/bin/bash
# Manual Ollama Installation Script
# Run this script yourself (it will ask for your sudo password)

set -e

echo "╔═══════════════════════════════════════════════════════════════╗"
echo "║          Ollama Installation (Requires Sudo)                  ║"
echo "╚═══════════════════════════════════════════════════════════════╝"
echo ""
echo "This script will install Ollama system-wide."
echo "You will be prompted for your password."
echo ""

# Check if already installed
if command -v ollama &> /dev/null; then
    echo "✓ Ollama is already installed"
    exit 0
fi

# Run the official installer
echo "Running official Ollama installer..."
curl -fsSL https://ollama.com/install.sh | sudo sh

# Verify installation
if command -v ollama &> /dev/null; then
    echo ""
    echo "✓ Ollama installed successfully!"
else
    echo ""
    echo "✗ Installation may have failed"
    exit 1
fi

# Start service
echo ""
echo "Starting Ollama service..."
sudo systemctl start ollama 2>/dev/null || ollama serve &
sleep 2

# Check if running
if pgrep -x ollama > /dev/null; then
    echo "✓ Ollama service is running"
else
    echo "⚠ Service may not be running yet"
    echo "  Try: ollama serve &"
fi

# Pull Llama 3
echo ""
echo "Downloading Llama 3 model (~4.7GB)..."
echo "This will take a few minutes depending on your connection."
ollama pull llama3

echo ""
echo "╔═══════════════════════════════════════════════════════════════╗"
echo "║              Installation Complete!                           ║"
echo "╚═══════════════════════════════════════════════════════════════╝"
echo ""
echo "Test: ollama list"
echo "Then run Codebeat: ./build_gui/codebeat_repl"
echo ""

