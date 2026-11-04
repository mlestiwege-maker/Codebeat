#!/usr/bin/env python3
"""Local, offline object/face detection via OpenCV's bundled Haar cascades.

No model downloads required — cv2 ships these cascade files. This
complements the Ollama/LLaVA screenshot description path (which needs a
vision-capable local model pulled) with a lightweight always-available
fallback for "what's in this image" style questions.
"""
import json
import sys
from pathlib import Path

import cv2

CASCADE_DIR = Path(cv2.data.haarcascades)

# label -> (cascade filename, minimum box size to reduce false positives)
CASCADES = {
    "face": ("haarcascade_frontalface_default.xml", (60, 60)),
    "eyes": ("haarcascade_eye.xml", (20, 20)),
    "smile": ("haarcascade_smile.xml", (30, 30)),
    "upper_body": ("haarcascade_upperbody.xml", (80, 80)),
    "full_body": ("haarcascade_fullbody.xml", (80, 160)),
}


def detect(image_path: str) -> dict:
    image = cv2.imread(image_path)
    if image is None:
        return {"error": f"could not read image: {image_path}"}

    gray = cv2.cvtColor(image, cv2.COLOR_BGR2GRAY)
    gray = cv2.equalizeHist(gray)

    detections: dict[str, list[dict[str, int]]] = {}
    for label, (filename, min_size) in CASCADES.items():
        cascade = cv2.CascadeClassifier(str(CASCADE_DIR / filename))
        if cascade.empty():
            continue
        boxes = cascade.detectMultiScale(gray, scaleFactor=1.1, minNeighbors=6, minSize=min_size)
        if len(boxes):
            detections[label] = [
                {"x": int(x), "y": int(y), "w": int(w), "h": int(h)} for (x, y, w, h) in boxes
            ]

    return {"image": image_path, "detections": detections}


def main() -> int:
    if len(sys.argv) != 3 or sys.argv[1] != "--detect":
        print(json.dumps({"error": "usage: vision_analyze.py --detect <image_path>"}))
        return 1
    print(json.dumps(detect(sys.argv[2])))
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
