#!/bin/bash
# Install Ollama locally without sudo

set -e

echo "╔═══════════════════════════════════════════════════════════════╗"
echo "║            Ollama Local Installation (No Sudo)                ║"
echo "╚═══════════════════════════════════════════════════════════════╝"
echo ""

# Create local bin directory
mkdir -p ~/.local/bin
echo "✓ Created ~/.local/bin"

# Download Ollama binary
echo "Downloading Ollama (Linux amd64)..."
curl -fsSL https://ollama.com/download -o /tmp/ollama_download.tar.gz

# Extract
echo "Extracting..."
tar -xzf /tmp/ollama_download.tar.gz -C ~/.local/bin/

# Make executable
chmod +x ~/.local/bin/ollama
echo "✓ Installed: ~/.local/bin/ollama"

# Add to PATH for current session
export PATH="$HOME/.local/bin:$PATH"
echo 'export PATH="$HOME/.local/bin:$PATH"' >> ~/.bashrc
echo "✓ Added to PATH in ~/.bashrc"

# Start Ollama service
echo ""
echo "Starting Ollama service..."
nohup ~/.local/bin/ollama serve > /tmp/ollama.log 2>&1 &
sleep 2

# Check if running
if pgrep -x ollama > /dev/null; then
    echo "✓ Ollama service is running"
else
    echo "⚠ Service may not have started properly"
    echo "  Check log: tail -f /tmp/ollama.log"
fi

# Pull Llama 3 model
echo ""
echo "Downloading Llama 3 model (~4.7GB)..."
echo "This may take a few minutes."
~/.local/bin/ollama pull llama3

echo ""
echo "╔═══════════════════════════════════════════════════════════════╗"
echo "║              Ollama Installation Complete!                    ║"
echo "╚═══════════════════════════════════════════════════════════════╝"
echo ""
echo "Ollama is now installed and running!"
echo ""
echo "Test it:"
echo "  ~/.local/bin/ollama list"
echo ""
echo "Restart your terminal or run:"
echo "  source ~/.bashrc"
echo ""
echo "Then run Codebeat:"
echo "  ./build_gui/codebeat_repl"
echo "  > What is programming?"
echo ""
