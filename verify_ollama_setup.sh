#!/bin/bash
# Verify Ollama installation and Codebeat integration

RED='\033[0;31m'
GREEN='\033[0;32m'
YELLOW='\033[1;33m'
BLUE='\033[0;34m'
NC='\033[0m'

echo "╔═══════════════════════════════════════════════════════════════╗"
echo "║    Codebeat + Ollama - Integration Verification & Troubleshoot║"
echo "╚═══════════════════════════════════════════════════════════════╝"
echo ""

# Check Ollama
echo -e "${BLUE}1. Checking Ollama installation...${NC}"
if ! command -v ollama &> /dev/null; then
    echo -e "${RED}   ✗${NC} Ollama not found in PATH"
    echo "   Install with: curl -fsSL https://ollama.com/install.sh | sudo sh"
    exit 1
fi
VERSION=$(ollama --version 2>/dev/null | grep -oP '(?<=is )[^ ]+' || echo "unknown")
echo -e "${GREEN}   ✓${NC} Ollama v${VERSION} found: $(which ollama)"

# Check service
echo ""
echo -e "${BLUE}2. Checking Ollama service status...${NC}"
if systemctl is-active --quiet ollama 2>/dev/null; then
    echo -e "${GREEN}   ✓${NC} Ollama service running (systemd)"
elif pgrep -f "ollama serve" > /dev/null; then
    echo -e "${GREEN}   ✓${NC} Ollama process running (PID: $(pgrep -f 'ollama serve' | head -1))"
else
    echo -e "${YELLOW}   ⚠${NC} Ollama service not running"
    echo "   Starting: ollama serve &"
    ollama serve &
    sleep 2
    if pgrep -f "ollama serve" > /dev/null; then
        echo -e "${GREEN}   ✓${NC} Service started"
    else
        echo "   ✗ Failed to start service"
        exit 1
    fi
fi

# Check model
echo ""
echo "3. Checking Llama 3 model..."
if ollama list 2>/dev/null | grep -q "llama3"; then
    echo "   ✓ Llama 3 model is available"
    ollama list | grep llama3
else
    echo "   ⚠ Llama 3 model not downloaded"
    echo "   Download with: ollama pull llama3"
    echo "   (This will take a few minutes)"
fi

# Test Ollama API
echo ""
echo "4. Testing Ollama API..."
if curl -s http://localhost:11434/api/tags > /dev/null; then
    echo "   ✓ API responding on port 11434"
else
    echo "   ✗ API not responding"
    echo "   Check: ollama serve"
    exit 1
fi

# Check Codebeat config
echo ""
echo "5. Checking Codebeat configuration..."
if [ -f .env ]; then
    source .env
    if [ "$CODEBEAT_OLLAMA_ENABLED" = "1" ]; then
        echo "   ✓ Ollama enabled in .env"
    else
        echo "   ⚠ Ollama disabled in .env (should be 1)"
        echo "   Fix: echo 'CODEBEAT_OLLAMA_ENABLED=1' >> .env"
    fi
    echo "   Model: ${CODEBEAT_OLLAMA_MODEL:-llama3}"
else
    echo "   ✗ .env file not found"
fi

# Test AI via REPL
echo ""
echo "6. Testing Codebeat AI integration..."
if [ -x ./build_gui/codebeat_repl ]; then
    echo "   ✓ REPL binary exists"
    # Quick test
    RESPONSE=$(echo "hello" | timeout 10 ./build_gui/codebeat_repl 2>&1 | tail -3)
    if echo "$RESPONSE" | grep -qi "hello\|hi\|hey"; then
        echo "   ✓ AI response received"
        echo "   Response: $RESPONSE"
    else
        echo "   ⚠ AI response unclear (may need Ollama running)"
        echo "   Output: $RESPONSE"
    fi
else
    echo "   ✗ REPL binary not found"
fi

# Summary
echo ""
echo "╔═══════════════════════════════════════════════════════════════╗"
echo "║                   Verification Complete!                       ║"
echo "╚═══════════════════════════════════════════════════════════════╝"
echo ""
echo "If all checks passed:"
echo "  ✓ Ollama is installed and running"
echo "  ✓ Llama 3 model is available"
echo "  ✓ Codebeat is configured correctly"
echo ""
echo "You're ready to use full AI! Launch:"
echo "  ./build_gui/codebeat_gui        # GUI"
echo "  ./build_gui/codebeat_repl       # Terminal"
echo ""
echo "Try: mode jarvis"
echo "Then: What is quantum computing?"
echo ""
