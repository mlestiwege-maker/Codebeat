#!/bin/bash
# Quick start guide for Codebeat

echo "╔═══════════════════════════════════════════════════════════════╗"
echo "║              CODEBEAT - Quick Start Guide                     ║"
echo "╚═══════════════════════════════════════════════════════════════╝"
echo ""
echo "1. Checking Python dependencies..."
source .venv/bin/activate 2>/dev/null && echo "   ✓ Virtual environment active" || echo "   ✗ Activate: source .venv/bin/activate"

python3 -c "import cv2, numpy, whisper" 2>/dev/null && echo "   ✓ Python packages: OpenCV, NumPy, Whisper" || echo "   ✗ Run: pip install -r requirements.txt"

echo ""
echo "2. Testing Face Authentication..."
bash face_auth.sh 2>&1 | head -1

echo ""
echo "3. Testing Voice System..."
if [ -x ./voice_recognize.sh ]; then
    echo "   ✓ Voice script exists"
    echo "   Test: ./voice_recognize.sh (requires microphone)"
fi

echo ""
echo "4. Testing AI System..."
if pgrep -x ollama > /dev/null; then
    echo "   ✓ Ollama is running"
    echo "   Test: ./build_gui/codebeat_repl (type: hello)"
else
    echo "   ⚠ Ollama not running"
    echo "   Install: curl -fsSL https://ollama.com/install.sh | sudo sh"
    echo "   Start: ollama serve &"
    echo "   Pull model: ollama pull llama3"
fi

echo ""
echo "5. Build Status..."
if [ -x ./build_gui/codebeat_gui ]; then
    echo "   ✓ GUI binary ready"
fi
if [ -x ./build_gui/codebeat_repl ]; then
    echo "   ✓ REPL binary ready"
fi

echo ""
echo "╔═══════════════════════════════════════════════════════════════╗"
echo "║                    READY TO USE                               ║"
echo "╚═══════════════════════════════════════════════════════════════╝"
echo ""
echo "LAUNCH OPTIONS:"
echo "  • GUI Mode:    ./build_gui/codebeat_gui"
echo "  • REPL Mode:   ./build_gui/codebeat_repl"
echo "  • Face Test:   bash face_auth.sh"
echo "  • Voice Test:  ./voice_recognize.sh"
echo ""
echo "FIRST TIME SETUP (if not done):"
echo "  1. Install Ollama: curl -fsSL https://ollama.com/install.sh | sudo sh"
echo "  2. Start Ollama: ollama serve &"
echo "  3. Download model: ollama pull llama3"
echo "  4. Run Codebeat: ./build_gui/codebeat_gui"
echo "  5. Enable JARVIS: Type 'mode jarvis'"
echo ""
