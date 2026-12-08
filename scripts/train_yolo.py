#!/usr/bin/env python3
"""
Dokoro YOLOv8-cls training + ONNX export.

Trains a YOLOv8n-cls model on the dataset produced by prepare_dataset.py
and exports it to ONNX for the Raspberry Pi C++ inference engine.

Usage:
    python3 scripts/train_yolo.py --data dataset/data.yaml --epochs 20 --imgsz 224
"""
import argparse
import sys
from pathlib import Path

try:
    from ultralytics import YOLO
except ImportError:
    print("ERROR: `ultralytics` is required: pip install ultralytics")
    sys.exit(1)


def main():
    ap = argparse.ArgumentParser(description="Train + export Dokoro card classifier")
    ap.add_argument("--data", required=True, help="Path to data.yaml")
    ap.add_argument("--model", default="yolov8n-cls.pt",
                    help="Base YOLOv8 classification model")
    ap.add_argument("--epochs", type=int, default=20)
    ap.add_argument("--imgsz", type=int, default=224)
    ap.add_argument("--device", default="cpu",
                    help="cuda:0, cpu, or 'mps'")
    ap.add_argument("--project", default="runs/dokoro_cls")
    ap.add_argument("--name", default="train")
    args = ap.parse_args()

    data_path = Path(args.data)
    if not data_path.exists():
        print(f"ERROR: data.yaml not found: {data_path}")
        sys.exit(1)

    print(f"[train] base model: {args.model}")
    print(f"[train] data: {data_path}")
    print(f"[train] epochs={args.epochs} imgsz={args.imgsz} device={args.device}")

    model = YOLO(args.model)
    model.train(data=str(data_path), epochs=args.epochs, imgsz=args.imgsz,
                device=args.device, project=args.project, name=args.name)

    best = Path(args.project) / args.name / "weights" / "best.pt"
    if not best.exists():
        print(f"ERROR: best.pt not found at {best}")
        sys.exit(1)

    print(f"[train] exporting {best} -> ONNX ...")
    exported = YOLO(str(best)).export(format="onnx", imgsz=args.imgsz)
    print(f"[train] ONNX exported: {exported}")
    print()
    print("Copy the .onnx file to the Pi and run Dokoro with --onnx <model.onnx>")


if __name__ == "__main__":
    main()
