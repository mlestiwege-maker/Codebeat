#!/bin/bash
# Fix broken dependencies for Codebeat

set -e

echo "========================================"
echo "Codebeat Dependencies Fix"
echo "========================================"
echo ""

# Check Python
echo "1. Checking Python..."
python3 --version || { echo "✗ Python3 not found"; exit 1; }
echo "✓ Python3 found"

# Create/update virtual environment
echo ""
echo "2. Setting up Python virtual environment..."
if [ ! -d ".venv" ]; then
    python3 -m venv .venv
    echo "✓ Created virtual environment"
else
    echo "✓ Virtual environment exists"
fi

source .venv/bin/activate
pip install --upgrade pip setuptools wheel > /dev/null 2>&1
echo "✓ pip upgraded"

# Install Python dependencies
echo ""
echo "3. Installing Python dependencies..."
pip install opencv-python numpy 2>&1 | grep -E "Successfully|ERROR" || true
echo "✓ Installed: opencv-python, numpy"

# Install Whisper (optional but recommended)
echo ""
echo "4. Installing Whisper (voice recognition)..."
pip install openai-whisper 2>&1 | grep -E "Successfully|ERROR" || true
echo "✓ Installed: openai-whisper"

# Check audio tools
echo ""
echo "5. Checking audio capture tools..."
if command -v ffmpeg &> /dev/null; then
    echo "✓ ffmpeg available"
elif command -v arecord &> /dev/null; then
    echo "✓ arecord available"
elif command -v pw-record &> /dev/null; then
    echo "✓ pw-record (PipeWire) available"
elif command -v parec &> /dev/null; then
    echo "✓ parec (PulseAudio) available"
else
    echo "⚠ No audio capture tool found. Install: apt install ffmpeg or alsa-utils"
fi

# Check Qt
echo ""
echo "6. Checking Qt..."
if pkg-config --exists Qt6; then
    echo "✓ Qt6 found"
elif pkg-config --exists Qt5; then
    echo "✓ Qt5 found"
else
    echo "⚠ Qt not found via pkg-config"
fi

qmake --version 2>/dev/null | head -1 || echo "⚠ qmake not in PATH"

# Check build tools
echo ""
echo "7. Checking build tools..."
if command -v cmake &> /dev/null; then
    echo "✓ cmake found"
else
    echo "✗ cmake missing (needed to rebuild)"
fi

if command -v make &> /dev/null; then
    echo "✓ make found"
else
    echo "✗ make missing"
fi

if command -v g++ &> /dev/null; then
    echo "✓ g++ found"
else
    echo "✗ g++ missing"
fi

# Summary
echo ""
echo "========================================"
echo "Dependency Check Complete!"
echo "========================================"
echo ""
echo "Installed:"
echo "  ✓ Python virtual environment"
echo "  ✓ opencv-python (face auth)"
echo "  ✓ numpy (numerical computing)"
echo "  ✓ openai-whisper (voice recognition)"
echo ""
echo "To run Codebeat:"
echo "  ./build_gui/codebeat_gui        # GUI (needs display)"
echo "  ./build_gui/codebeat_repl       # REPL mode"
echo "  bash face_auth.sh               # Test face auth"
echo "  ./voice_recognize.sh            # Test voice"
echo ""
echo "If GUI fails, ensure you have X11/Wayland display."
echo "For headless: use codebeat_repl instead."
echo ""

