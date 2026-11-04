#!/usr/bin/env python3
import json
import os
import sys
import time
from pathlib import Path

os.environ.setdefault("OPENCV_LOG_LEVEL", "SILENT")

import cv2
import numpy as np


def _profile_path() -> Path:
    root = Path(__file__).resolve().parents[1]
    return root / "data" / "processed" / "face_profile.npz"


def _descriptors_path() -> Path:
    return _profile_path().with_suffix(".descriptors.npy")


def _meta_path() -> Path:
    return _profile_path().with_suffix(".meta.json")


def _load_profile(path: Path) -> tuple[list[np.ndarray], dict] | tuple[None, None]:
    desc_path = _descriptors_path()
    meta_path_file = _meta_path()

    if desc_path.exists():
        descriptors = _load_descriptors_safe(desc_path)
        meta = _load_meta_safe(meta_path_file) if meta_path_file.exists() else {}
        if descriptors:
            return descriptors, meta

    if not path.exists():
        return None, None

    descriptors, meta = _load_profile_npz(path)
    if not descriptors:
        return None, None

    _save_descriptors_safe(desc_path, descriptors)
    _save_meta_safe(meta_path_file, meta)

    return descriptors, meta


def _load_descriptors_safe(desc_path: Path) -> list[np.ndarray]:
    try:
        arr = np.load(str(desc_path), allow_pickle=False)
        if arr.ndim == 1:
            arr = arr.reshape(1, -1)
        descriptors: list[np.ndarray] = []
        for row in arr:
            r = np.asarray(row, dtype=np.float32).reshape(-1)
            if r.size == 0:
                continue
            n = float(np.linalg.norm(r))
            if n > 1e-8:
                descriptors.append(r / n)
        return descriptors
    except Exception:
        return []


def _load_meta_safe(meta_path: Path) -> dict:
    try:
        with open(meta_path, "r", encoding="utf-8") as f:
            return json.load(f)
    except Exception:
        return {}


def _save_descriptors_safe(desc_path: Path, descriptors: list[np.ndarray]) -> None:
    try:
        arr = np.stack(descriptors, axis=0).astype(np.float32)
        np.save(str(desc_path), arr, allow_pickle=False)
    except Exception:
        pass


def _save_meta_safe(meta_path: Path, meta: dict) -> None:
    try:
        with open(meta_path, "w", encoding="utf-8") as f:
            json.dump(meta, f)
    except Exception:
        pass


def _load_profile_npz(path: Path) -> tuple[list[np.ndarray], dict]:
    try:
        with open(path, "rb") as f:
            header = f.read(8)
            if header[:2] not in (b"\x93NUMPY", b"PK"):
                return [], {}
    except Exception:
        return [], {}

    try:
        data = np.load(str(path), allow_pickle=False)
    except ValueError:
        try:
            data = np.load(str(path), allow_pickle=True)
        except Exception:
            return [], {}

    descriptors: list[np.ndarray] = []

    single = data.get("descriptor")
    if single is not None:
        s = np.asarray(single, dtype=np.float32).reshape(-1)
        if s.size > 0:
            n = float(np.linalg.norm(s))
            if n > 1e-8:
                descriptors.append(s / n)

    many = data.get("descriptors")
    if many is not None:
        arr = np.asarray(many, dtype=np.float32)
        if arr.ndim == 1:
            arr = arr.reshape(1, -1)
        for row in arr:
            r = np.asarray(row, dtype=np.float32).reshape(-1)
            if r.size == 0:
                continue
            n = float(np.linalg.norm(r))
            if n > 1e-8:
                descriptors.append(r / n)

    if not descriptors:
        return [], {}

    dedup: list[np.ndarray] = []
    for d in descriptors:
        if not dedup:
            dedup.append(d)
            continue
        if all(float(np.dot(d, x)) < 0.9999 for x in dedup):
            dedup.append(d)

    meta = {}
    meta_blob = data.get("meta")
    if meta_blob is not None:
        try:
            meta = json.loads(str(meta_blob.item()))
        except Exception:
            meta = {}

    return dedup, meta


def _extract_descriptor(gray: np.ndarray, cascade: cv2.CascadeClassifier) -> np.ndarray | None:
    faces = _detect_faces(gray, cascade)
    if len(faces) == 0:
        return None

    # Use the largest face in frame to reduce background/false-positive noise.
    x, y, w, h = max(faces, key=lambda f: int(f[2] * f[3]))
    face = gray[y : y + h, x : x + w]
    if face.size == 0:
        return None

    face = cv2.resize(face, (64, 128), interpolation=cv2.INTER_LINEAR)
    face = cv2.equalizeHist(face)

    hog = cv2.HOGDescriptor(
        _winSize=(64, 128),
        _blockSize=(16, 16),
        _blockStride=(8, 8),
        _cellSize=(8, 8),
        _nbins=9,
    )
    vec = hog.compute(face)
    if vec is None:
        return None

    desc = vec.reshape(-1).astype(np.float32)
    norm = np.linalg.norm(desc)
    if norm <= 1e-8:
        return None
    return desc / norm


def _detect_faces(gray: np.ndarray, cascade: cv2.CascadeClassifier):
    passes = [
        (1.15, 3, (48, 48)),
        (1.12, 3, (40, 40)),
        (1.10, 2, (32, 32)),
        (1.08, 2, (24, 24)),
    ]

    for scale, neighbors, min_size in passes:
        faces = cascade.detectMultiScale(
            gray,
            scaleFactor=scale,
            minNeighbors=neighbors,
            minSize=min_size,
        )
        if len(faces) > 0:
            return faces

    clahe = cv2.createCLAHE(clipLimit=2.0, tileGridSize=(8, 8))
    enhanced = clahe.apply(gray)
    for scale, neighbors, min_size in passes:
        faces = cascade.detectMultiScale(
            enhanced,
            scaleFactor=scale,
            minNeighbors=max(1, neighbors - 1),
            minSize=min_size,
        )
        if len(faces) > 0:
            return faces

    return []


def _open_best_camera(camera_candidates: list[int], cascade: cv2.CascadeClassifier):
    best = None
    best_idx = None
    best_score = -1.0
    best_hits = 0

    for idx in camera_candidates:
        if not Path(f"/dev/video{idx}").exists():
            continue
        cap = cv2.VideoCapture(idx)
        if not cap.isOpened():
            cap.release()
            continue

        hits = 0
        sharp_sum = 0.0
        sampled = 0
        for _ in range(12):
            ok, frame = cap.read()
            if not ok:
                continue
            gray = cv2.cvtColor(frame, cv2.COLOR_BGR2GRAY)
            sampled += 1
            if len(_detect_faces(gray, cascade)) > 0:
                hits += 1
            sharp_sum += float(cv2.Laplacian(gray, cv2.CV_64F).var())

        avg_sharp = (sharp_sum / sampled) if sampled > 0 else 0.0
        score = hits * 1000.0 + avg_sharp

        if score > best_score:
            if best is not None:
                best.release()
            best = cap
            best_idx = idx
            best_score = score
            best_hits = hits
        else:
            cap.release()

    return best, best_idx, best_hits


def _cosine_similarity(a: np.ndarray, b: np.ndarray) -> float:
    if a.shape != b.shape:
        return -1.0
    return float(np.dot(a, b) / (np.linalg.norm(a) * np.linalg.norm(b) + 1e-8))


def main() -> int:
    profile_file = _profile_path()
    enrolled_descs, meta = _load_profile(profile_file)
    if enrolled_descs is None:
        print(
            "No enrolled owner face profile found. Run: ./face_auth.sh --enroll",
            file=sys.stderr,
        )
        return 14

    threshold = float(meta.get("threshold", 0.88)) if isinstance(meta, dict) else 0.88
    env_threshold = os.environ.get("CODEBEAT_FACE_THRESHOLD", "").strip()
    if env_threshold:
        try:
            threshold = float(env_threshold)
        except ValueError:
            pass

    threshold = max(0.80, min(0.95, threshold))

    cascade_path = cv2.data.haarcascades + "haarcascade_frontalface_default.xml"
    cascade = cv2.CascadeClassifier(cascade_path)
    if cascade.empty():
        print("Could not load OpenCV face cascade.", file=sys.stderr)
        return 2

    requested_idx = os.environ.get("CODEBEAT_CAMERA_INDEX", "").strip()
    camera_candidates: list[int] = []
    if requested_idx:
        try:
            camera_candidates.append(int(requested_idx))
        except ValueError:
            pass
    for idx in (0, 1, 2):
        if idx not in camera_candidates:
            camera_candidates.append(idx)

    cap, opened_idx, probe_hits = _open_best_camera(camera_candidates, cascade)

    if cap is None:
        tried = ", ".join(str(i) for i in camera_candidates)
        print(f"Could not open camera device. Tried indexes: {tried}", file=sys.stderr)
        return 3

    timeout_sec = 20.0
    deadline = time.time() + timeout_sec
    matched_frames = 0
    required_matches = 2
    best_score = -1.0

    try:
        while time.time() < deadline:
            ok, frame = cap.read()
            if not ok:
                continue

            gray = cv2.cvtColor(frame, cv2.COLOR_BGR2GRAY)
            live_desc = _extract_descriptor(gray, cascade)
            if live_desc is None:
                matched_frames = max(0, matched_frames - 1)
                continue

            score = max(_cosine_similarity(d, live_desc) for d in enrolled_descs)
            if score > best_score:
                best_score = score

            if score >= threshold:
                matched_frames += 1
                if matched_frames >= required_matches:
                    print(f"Owner face recognized (camera {opened_idx}, probe_face_hits={probe_hits}/12)")
                    return 0
            else:
                # Decay more slowly for moderate-to-high thresholds
                # to allow for borderline matches and real-world variation
                if threshold >= 0.85:
                    matched_frames = max(0, matched_frames - 1)
                elif threshold >= 0.78:
                    matched_frames = max(0, matched_frames - 1)
                else:
                    matched_frames = max(0, matched_frames - 2)

        print(
            f"Face did not match enrolled owner profile (best={best_score:.3f}, need>={threshold:.3f}).",
            file=sys.stderr,
        )
        return 4
    finally:
        cap.release()
        cv2.destroyAllWindows()


if __name__ == "__main__":
    raise SystemExit(main())
