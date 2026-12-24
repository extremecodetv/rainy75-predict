"""Score next-position LEDs on held-out text and generate offline engine fixtures."""
import argparse
import hashlib
import json
from pathlib import Path

import numpy as np
import torch

from corpus import BOS, KEYS, LABEL, PHYSICAL, encode
from model import Model
from controls import controls

REFERENCE = Path(__file__).resolve().parents[1] / "models/switch25.bin"
POSITIONS = list(KEYS.values())
SAMPLES = ("ghbd", "ghbdt", "rkfdbf", "ghjuhfvv", "ytqhjct", "rfr ltk", "hell",
           "keyb", "the keyboard fix", "see you tomo", "hello worl", "rust",
           "ghbdtn hello worl", "hello world ghbd", "hello world ghbdt",
           "hello world rkfdbf", "ghbdtn the keyb", "ghbdtn see you tomo")


def metrics(hit, mask):
    examples = hit[mask]
    n = len(examples)
    if not n:
        return {"n": 0}
    top1 = int(examples[:, 0].sum())
    top3 = int(examples.any(1).sum())
    return dict(n=n, hits1=top1, hits3=top3, top1=round(100*top1/n, 3), top3=round(100*top3/n, 3))


@torch.inference_mode()
def score(model, rows, tags, device, by_position=False):
    candidates = torch.tensor(POSITIONS, device=device)
    hits = []
    for start in range(0, len(rows), 128):
        ids = torch.as_tensor(rows[start:start+128], device=device, dtype=torch.long)
        scores = model(ids[:, :-1], emulate_kv=True)
        predictions = candidates[scores.index_select(-1, candidates).topk(3).indices]
        hits.append((predictions == ids[:, 1:, None]).cpu().numpy())
    hit = np.concatenate(hits)
    # Each control retains only target letters. Masks exclude context and spaces.
    targets = tags[:, 1:] != 0
    if by_position:
        index = np.cumsum(targets, axis=1)
        return [metrics(hit, targets & (index == i)) for i in range(1, 6)]
    return metrics(hit, targets)


@torch.inference_mode()
def examples(model):
    result = {}
    for s in SAMPLES:
        ids = torch.tensor([[BOS] + encode(s)])
        logits = model(ids, emulate_kv=True)[0, -1]
        top = logits[POSITIONS].topk(3).indices.tolist()
        result[s] = "".join(LABEL[POSITIONS[i]] for i in top)
    return result


@torch.inference_mode()
def fixtures(model, path):
    vectors = []
    for phrase in ("ghbdtn vbh rfr ltkf ", "hello world see you tomorrow ",
                   "hello world ghbdtn rkfdbfnehf ", PHYSICAL + " "):
        ids = [BOS] + encode((phrase * 4)[:63])
        assert len(ids) == 64
        logp = model(torch.tensor([ids]), emulate_kv=True)[0].log_softmax(-1)
        vectors.append(dict(ids=ids, logp=logp.tolist()))
    path.write_text(json.dumps(vectors) + "\n")


def main(args):
    torch.set_float32_matmul_precision("highest")
    model = Model().load_packed(args.model).eval().to(args.device)
    result = {"sha256": hashlib.sha256(args.model.read_bytes()).hexdigest(),
              "controls": {}, "paired": {}}
    for label, (ids, tags) in controls(args.controls, args.download).items():
        paired = "_to_" in label
        group = result["paired" if paired else "controls"]
        group[label] = score(model, ids, tags, args.device, by_position=paired)
    result["examples"] = examples(model.cpu())
    print({k: v["top3"] for k, v in result["controls"].items()})
    args.out.mkdir(parents=True, exist_ok=True)
    (args.out / "evaluation.json").write_text(json.dumps(result, indent=2) + "\n")
    fixtures(model, args.out / "vectors.json")


if __name__ == "__main__":
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("--model", type=Path, default=REFERENCE)
    p.add_argument("--controls", type=Path, default=Path(".work/open-words"))
    p.add_argument("--download", action="store_true")
    p.add_argument("--out", type=Path, required=True)
    p.add_argument("--device", default="cpu")
    main(p.parse_args())
