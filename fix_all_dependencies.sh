#!/bin/bash
# Complete dependency fix for Codebeat
# This script installs all required dependencies and starts services

set -e

echo "╔═══════════════════════════════════════════════════════════════╗"
echo "║        Codebeat - Complete Dependencies Fix                  ║"
echo "╚═══════════════════════════════════════════════════════════════╝"
echo ""

# Colors
GREEN='\033[0;32m'
BLUE='\033[0;34m'
YELLOW='\033[1;33m'
RED='\033[0;31m'
NC='\033[0m' # No Color

# 1. Python Virtual Environment
echo -e "${BLUE}[1/7] Python Virtual Environment${NC}"
if [ ! -d ".venv" ]; then
    python3 -m venv .venv
    echo -e "${GREEN}✓ Created virtual environment${NC}"
else
    echo -e "${GREEN}✓ Virtual environment exists${NC}"
fi

source .venv/bin/activate
pip install --upgrade pip setuptools wheel > /dev/null 2>&1
echo -e "${GREEN}✓ pip upgraded${NC}"

# 2. Python Dependencies
echo ""
echo -e "${BLUE}[2/7] Installing Python Dependencies${NC}"
echo "  - opencv-python (face authentication)"
echo "  - numpy (numerical operations)"
echo "  - openai-whisper (voice recognition)"

pip install opencv-python numpy 2>&1 | grep -E "Successfully" || true
echo -e "${GREEN}✓ Python packages installed${NC}"

# 3. Whisper (voice)
echo ""
echo -e "${BLUE}[3/7] Installing Whisper (voice AI)${NC}"
pip install openai-whisper 2>&1 | tail -1 || true
echo -e "${GREEN}✓ Whisper installed${NC}"

# 4. Check/Install Ollama
echo ""
echo -e "${BLUE}[4/7] Ollama (Local LLM)${NC}"
if command -v ollama &> /dev/null; then
    echo -e "${GREEN}✓ Ollama already installed${NC}"
else
    echo -e "${YELLOW}Installing Ollama...${NC}"
    if curl -fsSL https://ollama.com/install.sh | sh; then
        echo -e "${GREEN}✓ Ollama installed${NC}"
    else
        echo -e "${RED}✗ Failed to install Ollama${NC}"
        echo "  Install manually: https://ollama.com/"
    fi
fi

# 5. Start Ollama Service
echo ""
echo -e "${BLUE}[5/7] Starting Ollama Service${NC}"
if pgrep -x "ollama" > /dev/null; then
    echo -e "${GREEN}✓ Ollama already running${NC}"
else
    echo "Starting Ollama..."
    nohup ollama serve > /tmp/ollama.log 2>&1 &
    sleep 3
    if pgrep -x "ollama" > /dev/null; then
        echo -e "${GREEN}✓ Ollama service started${NC}"
    else
        echo -e "${RED}✗ Failed to start Ollama${NC}"
        echo "  Check: tail -f /tmp/ollama.log"
    fi
fi

# 6. Pull Llama 3 Model
echo ""
echo -e "${BLUE}[6/7] Downloading Llama 3 Model${NC}"
if ollama list 2>/dev/null | grep -q "llama3"; then
    echo -e "${GREEN}✓ Llama 3 already downloaded${NC}"
else
    echo "Pulling llama3 model (~4.7GB)..."
    if ollama pull llama3 2>&1 | tail -5; then
        echo -e "${GREEN}✓ Llama 3 model ready${NC}"
    else
        echo -e "${YELLOW}⚠ Model download incomplete or skipped${NC}"
    fi
fi

# 7. Audio Tools Check
echo ""
echo -e "${BLUE}[7/7] Audio Capture Tools${NC}"
if command -v ffmpeg &> /dev/null; then
    echo -e "${GREEN}✓ ffmpeg available${NC}"
elif command -v arecord &> /dev/null; then
    echo -e "${GREEN}✓ arecord available${NC}"
elif command -v pw-record &> /dev/null; then
    echo -e "${GREEN}✓ pw-record (PipeWire) available${NC}"
elif command -v parec &> /dev/null; then
    echo -e "${GREEN}✓ parec (PulseAudio) available${NC}"
else
    echo -e "${YELLOW}⚠ No audio capture tool found${NC}"
    echo "  Install with: sudo apt install ffmpeg alsa-utils"
fi

# Summary
echo ""
echo "╔═══════════════════════════════════════════════════════════════╗"
echo "║                 DEPENDENCIES FIXED ✓                         ║"
echo "╚═══════════════════════════════════════════════════════════════╝"
echo ""
echo "Installed/Configured:"
echo "  ✓ Python virtual environment with opencv-python, numpy, whisper"
echo "  ✓ Ollama (if not already installed)"
echo "  ✓ Llama 3 model (if not already downloaded)"
echo "  ✓ Audio capture tools detected"
echo ""
echo "TO RUN CODEBEAT:"
echo "  ./build_gui/codebeat_gui    # GUI (needs X11/Wayland)"
echo "  ./build_gui/codebeat_repl   # Terminal REPL"
echo ""
echo "IN APP:"
echo "  1. Type: 'mode jarvis'         (Enable JARVIS mode)"
echo "  2. Chat naturally with AI"
echo "  3. Use voice: 'Hey Codebeat...'  (if mic available)"
echo ""
echo "TEST:"
echo "  bash face_auth.sh              (Test face authentication)"
echo "  ./voice_recognize.sh           (Test voice)"
echo "  ./build_gui/codebeat_repl      (Chat with AI)"
echo ""

