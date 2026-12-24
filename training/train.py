"""Train an MKS1 next-key model with no explicit language input."""
import argparse
import hashlib
import json
import math
import time
from pathlib import Path

import numpy as np
import torch
import torch.nn.functional as F

from model import Model, SYMBOLS
from corpus import BOS, SPACE


def batch(lines, n):
    return lines[torch.randint(len(lines), (n,), device=lines.device)]


def mixed_windows(ru, en, size, seed):
    """Splice complete word boundaries without inserting a layout marker."""
    rng = np.random.default_rng(seed)
    mixed = np.zeros((size, ru.shape[1]), dtype=np.uint8)
    for i in range(size):
        left, right = (ru, en) if i % 2 else (en, ru)
        while True:
            row = left[rng.integers(len(left))]
            cuts = np.flatnonzero(row[8:44] == SPACE) + 9
            if len(cuts):
                cut = rng.choice(cuts)
                break
        mixed[i, :cut] = row[:cut]
        while True:
            row = right[rng.integers(len(right))]
            starts = np.flatnonzero(row[0:40] == SPACE) + 1
            if len(starts):
                pos = rng.choice(starts)
                if row[pos + 8]:
                    break
        n = min(len(row)-pos, len(row)-cut)
        mixed[i, cut:cut+n] = row[pos:pos+n]
    assert (mixed[:, 0] == BOS).all()
    return mixed


def loss_for(model, rows):
    logits = model(rows[:, :-1])
    return F.cross_entropy(logits.reshape(-1, SYMBOLS), rows[:, 1:].reshape(-1), ignore_index=0)


@torch.no_grad()
def validation(model, rows):
    total = sum(loss_for(model, r) * (r[:, 1:] > 0).sum() for r in rows.split(128))
    return (total / (rows[:, 1:] > 0).sum()).item()


def main(args):
    out = args.out
    out.mkdir(exist_ok=True, parents=True)
    if (out / "train.json").exists():
        raise FileExistsError("Use a new run directory to preserve previous results")
    torch.manual_seed(args.seed)
    device = torch.device(args.device)
    gpu = device.type == "cuda"
    if gpu:
        torch.set_float32_matmul_precision("high")
    data = np.load(args.data / "data.npz", allow_pickle=False)
    ru, en, val_ru, val_en = [torch.as_tensor(data[k], device=device, dtype=torch.long)
                              for k in ("ru", "en", "val_ru", "val_en")]
    model = Model()
    if args.init:
        model.load_packed(args.init)
    model.to(device)
    graph = gpu and not args.eager
    lr = torch.tensor(args.lr * .05, device=device)
    opt = torch.optim.AdamW(model.parameters(), lr=lr, betas=(.9, .98), weight_decay=.02,
                            fused=gpu, capturable=graph)
    train_loss = torch.zeros((), device=device)
    n = args.batch // 2
    mix = int(n * args.mix)
    if not 0 <= args.mix <= 1:
        raise ValueError("Invalid mixing fraction")
    if mix:
        extra = torch.as_tensor(mixed_windows(data["ru"], data["en"], 20000, args.seed),
                                dtype=torch.long, device=device)

    def step():
        opt.zero_grad(set_to_none=True)
        parts = [batch(ru, n - mix), batch(en, n - mix)]
        if mix:
            parts.append(batch(extra, 2 * mix))
        loss = loss_for(model, torch.cat(parts))
        loss.backward()
        torch.nn.utils.clip_grad_norm_(model.parameters(), 1.)
        opt.step()
        train_loss.copy_(loss.detach())

    meta = dict(device=torch.cuda.get_device_name(device) if gpu else "cpu", torch=torch.__version__,
                seed=args.seed, batch=2*n, steps=args.steps, lr=args.lr, cuda_graph=graph,
                init_sha256=hashlib.sha256(args.init.read_bytes()).hexdigest() if args.init else None,
                mixed_rows_per_batch=2*mix, parameters=sum(p.numel() for p in model.parameters()), history=[])
    print({k: v for k, v in meta.items() if k != "history"}, flush=True)
    start = time.perf_counter()
    if graph:
        side = torch.cuda.Stream()
        side.wait_stream(torch.cuda.current_stream())
        with torch.cuda.stream(side):
            for _ in range(5):
                step()
        torch.cuda.current_stream().wait_stream(side)
        g = torch.cuda.CUDAGraph()
        with torch.cuda.graph(g):
            step()
        run = g.replay
    else:
        for _ in range(5):
            step()
        run = step
    if gpu:
        torch.cuda.synchronize()
    meta["setup_seconds"] = round(time.perf_counter() - start, 3)
    start = time.perf_counter()
    best = math.inf
    warmup = min(200, args.steps // 10)
    for i in range(1, args.steps + 1):
        frac = (i - warmup) / max(1, args.steps - warmup)
        scale = i / warmup if i <= warmup else .06 + .94 * .5 * (1 + math.cos(math.pi * frac))
        lr.fill_(args.lr * scale)
        run()
        if i in (1, 100, args.steps) or i % 500 == 0:
            tl = train_loss.item()
            a, b = validation(model, val_ru), validation(model, val_en)
            row = dict(step=i, loss=round(tl, 4), val_ru=round(a, 4), val_en=round(b, 4),
                       seconds=round(time.perf_counter() - start, 3))
            if not all(map(math.isfinite, (a, b, tl))):
                raise ValueError("Non-finite training loss")
            if (a+b)/2 < best:
                best = (a+b)/2
                meta["best_step"] = i
                torch.save(model.state_dict(), out / "best.pt")
                model.export(out / "model.bin")
            print(row, flush=True)
            meta["history"].append(row)
    if gpu:
        torch.cuda.synchronize()
        meta["peak_tensors_mib"] = round(torch.cuda.max_memory_allocated() / 2**20, 1)
        meta["peak_reserved_mib"] = round(torch.cuda.max_memory_reserved() / 2**20, 1)
    meta["training_seconds"] = round(time.perf_counter() - start, 3)
    meta["sha256"] = hashlib.sha256((out / "model.bin").read_bytes()).hexdigest()
    meta["warmup_updates_before_loop"] = 5
    print({k: v for k, v in meta.items() if k != "history"}, flush=True)
    (out / "train.json").write_text(json.dumps(meta, indent=2) + "\n")


if __name__ == "__main__":
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("--data", type=Path, required=True)
    p.add_argument("--out", type=Path, required=True)
    p.add_argument("--init", type=Path)
    p.add_argument("--steps", type=int, default=6000)
    p.add_argument("--batch", type=int, default=64)
    p.add_argument("--lr", type=float, default=.003)
    p.add_argument("--seed", type=int, default=75)
    p.add_argument("--mix", type=float, default=0.0)
    p.add_argument("--device", default="cuda")
    p.add_argument("--eager", action="store_true")
    main(p.parse_args())
