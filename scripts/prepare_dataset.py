#!/usr/bin/env python3
"""
Dokoro dataset preparation.

Loads Hcs101/French-Playing-Cards from Hugging Face, keeps only the 24
Doppelkopf classes (ranks 9, 10, Bube, Dame, Koenig, Ass x suits
Kreuz/Pik/Herz/Karo), normalizes labels to standard codes
(9C, 10C, BC, DC, KC, AC, 9S, ...), makes a stratified train/val split and
writes an ImageFolder dataset plus labels.txt + data.yaml ready for
YOLOv8-cls training and ONNX export.

Usage:
    python3 scripts/prepare_dataset.py --out dataset
"""
import argparse
import json
import random
import sys
from pathlib import Path

try:
    from datasets import load_dataset
except ImportError:
    print("ERROR: the `datasets` library is required: pip install datasets")
    sys.exit(1)

SUIT_TO_CODE = {"clubs": "C", "spades": "S", "hearts": "H", "diamonds": "D"}
SUIT_TO_NAME = {"clubs": "KREUZ", "spades": "PIK", "hearts": "HERZ", "diamonds": "KARO"}
RANK_TO_CODE = {"9": "9", "10": "10", "jack": "B", "queen": "D", "king": "K", "ace": "A"}
RANK_TO_NAME = {"9": "NEUN", "10": "ZEHN", "jack": "BUBE", "queen": "DAME",
                "king": "KOENIG", "ace": "ASS"}
KEEP_RANKS = set(RANK_TO_CODE)

# Canonical 24 classes: suit outer, rank inner (matches card.hpp index()).
SUITS = ["KREUZ", "PIK", "HERZ", "KARO"]
RANKS = ["9", "10", "B", "D", "K", "A"]
CODE_TO_SUIT = {"C": "KREUZ", "S": "PIK", "H": "HERZ", "D": "KARO"}


def canonical_classes():
    return [r + CODE_TO_SUIT[s] for s in SUITS for r in RANKS]


def normalize_label(raw_label):
    """Map a Hugging-Face label like '10_of_hearts' -> '10H', or None."""
    if not raw_label:
        return None
    parts = str(raw_label).lower().replace("_", " ").split()
    if len(parts) < 2:
        return None
    rank_tok = parts[0]
    suit_tok = parts[-1]
    if rank_tok not in KEEP_RANKS:
        return None
    suit = SUIT_TO_CODE.get(suit_tok)
    if suit is None:
        return None
    return RANK_TO_CODE[rank_tok] + suit


def main():
    ap = argparse.ArgumentParser(description="Prepare the Doppelkopf card dataset")
    ap.add_argument("--dataset", default="Hcs101/French-Playing-Cards",
                    help="Hugging Face dataset id")
    ap.add_argument("--split", default="train", help="HF split to load")
    ap.add_argument("--out", default="dataset", help="Output directory")
    ap.add_argument("--val-split", type=float, default=0.15,
                    help="Fraction per class to use for validation")
    ap.add_argument("--seed", type=int, default=42, help="RNG seed")
    args = ap.parse_args()

    print(f"[dataset] loading {args.dataset} [{args.split}] ...")
    ds = load_dataset(args.dataset, split=args.split)
    print(f"[dataset] loaded {len(ds)} images")

    rows = []
    skipped = 0
    for ex in ds:
        label = ex.get("label")
        if isinstance(label, int):
            names = ds.features["label"].names
            label = names[label]
        code = normalize_label(label)
        if code is None:
            skipped += 1
            continue
        rows.append({"image": ex["image"], "label": code, "hf_label": str(label)})

    classes = canonical_classes()
    class_to_idx = {c: i for i, c in enumerate(classes)}
    print(f"[dataset] kept {len(rows)} Doppelkopf images "
          f"({skipped} skipped), {len(classes)} classes")

    # Stratified train/val split.
    rng = random.Random(args.seed)
    by_class = {}
    for r in rows:
        by_class.setdefault(r["label"], []).append(r)
    train, val = [], []
    for c, items in by_class.items():
        rng.shuffle(items)
        n_val = max(1, int(len(items) * args.val_split))
        val.extend(items[:n_val])
        train.extend(items[n_val:])

    out = Path(args.out)
    for split_name in ("train", "val"):
        for c in classes:
            (out / split_name / c).mkdir(parents=True, exist_ok=True)

    def save_split(split_name, items):
        for i, item in enumerate(items):
            ext = ".png"
            name = f"{split_name}_{i:05d}{ext}"
            item["image"].save(out / split_name / item["label"] / name)

    save_split("train", train)
    save_split("val", val)

    # labels.txt: one code per line in canonical order (index == class id).
    with open(out / "labels.txt", "w") as f:
        for c in classes:
            f.write(c + "\n")

    # data.yaml for ultralytics YOLOv8-cls.
    yaml = (
        "path: " + str(out.resolve()) + "\n"
        "train: train\n"
        "val: val\n"
        f"nc: {len(classes)}\n"
        "names: " + json.dumps(classes) + "\n"
    )
    with open(out / "data.yaml", "w") as f:
        f.write(yaml)

    print(f"[dataset] wrote {out.resolve()}")
    print(f"[dataset] train={len(train)}  val={len(val)}")
    print(f"[dataset] classes: {classes}")
    print()
    print("Next: python3 scripts/train_yolo.py --data dataset/data.yaml "
          "--epochs 20 --imgsz 224")


if __name__ == "__main__":
    main()
