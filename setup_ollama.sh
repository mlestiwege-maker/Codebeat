#!/bin/bash
# Setup Ollama for Codebeat - Local AI Assistant
# This script installs Ollama and configures it for Codebeat

set -e

echo "======================================"
echo "Codebeat Ollama Setup"
echo "======================================"
echo ""

# Check if Ollama is already installed
if command -v ollama &> /dev/null; then
    echo "✓ Ollama is already installed"
    echo "  Version: $(ollama --version)"
else
    echo "Installing Ollama..."
    
    # Install Ollama
    curl -fsSL https://ollama.com/install.sh | sh
    
    if [ $? -eq 0 ]; then
        echo "✓ Ollama installed successfully"
    else
        echo "✗ Failed to install Ollama"
        echo "  Please install manually from: https://ollama.com/"
        exit 1
    fi
fi

echo ""
echo "Configuring Codebeat for Ollama..."

# Update .env to enable Ollama
if [ -f .env ]; then
    sed -i 's/CODEBEAT_OLLAMA_ENABLED=0/CODEBEAT_OLLAMA_ENABLED=1/' .env
    echo "✓ Updated .env: CODEBEAT_OLLAMA_ENABLED=1"
fi

echo ""
echo "Starting Ollama service..."

# Start Ollama in background
if pgrep -x "ollama" > /dev/null; then
    echo "✓ Ollama is already running"
else
    echo "Starting Ollama (this may take a moment)..."
    nohup ollama serve > /tmp/ollama.log 2>&1 &
    sleep 3
    
    if pgrep -x "ollama" > /dev/null; then
        echo "✓ Ollama started successfully"
    else
        echo "✗ Failed to start Ollama"
        echo "  Check logs: cat /tmp/ollama.log"
    fi
fi

echo ""
echo "Pulling Llama 3 model (this may take a few minutes)..."
echo "  (Download size: ~4.7GB)"

# Pull the Llama 3 model
ollama pull llama3

if [ $? -eq 0 ]; then
    echo "✓ Llama 3 model ready"
else
    echo "✗ Failed to pull Llama 3 model"
    echo "  You can try manually: ollama pull llama3"
fi

echo ""
echo "======================================"
echo "Setup Complete!"
echo "======================================"
echo ""
echo "Codebeat is now configured to use Ollama + Llama 3"
echo ""
echo "Test it out:"
echo "  In Codebeat GUI, type: 'What can you help me with?'"
echo ""
echo "Manual commands:"
echo "  Start Ollama:  ollama serve &"
echo "  Pull model:    ollama pull llama3"
echo "  Chat:          ollama run llama3"
echo ""
echo "Configure more models:"
echo "  Edit .env and set CODEBEAT_OLLAMA_MODEL"
echo "  Available: llama3, mistral, codellama, etc."
echo ""

