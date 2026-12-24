"""Causal character transformer compatible with the Rainy75 MKS1 engine."""

import math
import struct
from pathlib import Path

import torch
from torch import nn
from torch.nn import functional as F


SYMBOLS, WIDTH, LAYERS, HEADS, HIDDEN, CONTEXT = 43, 24, 5, 4, 64, 64
HEAD_SIZE = WIDTH // HEADS
THETA = 100.0
HEADER = struct.pack("<4s6B2xf", b"MKS1", SYMBOLS, WIDTH, LAYERS, HEADS, HIDDEN, CONTEXT, THETA)
PACKED_SIZE = 36060


def _norm(x, weight):
    # Match the firmware's epsilon even on PyTorch versions without RMSNorm.
    return x * torch.rsqrt(x.square().mean(dim=-1, keepdim=True) + 1e-6) * weight


def _kv(x):
    # ms_step stores one int16 scale per token across all four heads.
    scale = x.abs().amax(dim=(-2, -1), keepdim=True).clamp_min(1e-12) / 32767.0
    scaled = x / scale
    return (scaled.abs() + 0.5).floor() * scaled.sign() * scale


class Block(nn.Module):
    def __init__(self):
        super().__init__()
        self.attention_norm = nn.Parameter(torch.ones(WIDTH))
        self.qkv = nn.Linear(WIDTH, WIDTH * 3, bias=False)
        self.out = nn.Linear(WIDTH, WIDTH, bias=False)
        self.mlp_norm = nn.Parameter(torch.ones(WIDTH))
        self.gate_up = nn.Linear(WIDTH, HIDDEN * 2, bias=False)
        self.down = nn.Linear(HIDDEN, WIDTH, bias=False)
        # Keep initial residual updates small relative to the token embedding.
        nn.init.normal_(self.out.weight, std=0.02)
        nn.init.normal_(self.down.weight, std=0.02)

    def forward(self, x, cos, sin, emulate_kv):
        b, t, _ = x.shape
        h = self.qkv(_norm(x, self.attention_norm)).view(b, t, 3, HEADS, HEAD_SIZE)
        # RoPE pairs the first half of each head with the second half.
        a, b_half = h[:, :, :2].chunk(2, dim=-1)
        q, k = torch.cat((a * cos - b_half * sin, b_half * cos + a * sin), dim=-1).unbind(2)
        v = h[:, :, 2]
        if emulate_kv:
            k, v = _kv(k), _kv(v)
        mixed = F.scaled_dot_product_attention(
            q.transpose(1, 2), k.transpose(1, 2), v.transpose(1, 2), is_causal=True
        )
        x = x + self.out(mixed.transpose(1, 2).reshape(b, t, WIDTH))
        gate, up = self.gate_up(_norm(x, self.mlp_norm)).chunk(2, dim=-1)
        return x + self.down(F.silu(gate) * up)


class Model(nn.Module):
    """Map [batch, time] symbol IDs to [batch, time, 43] next-symbol logits."""

    def __init__(self):
        super().__init__()
        self.symbols = nn.Embedding(SYMBOLS, WIDTH)
        nn.init.normal_(self.symbols.weight, std=0.12)
        self.stack = nn.ModuleList(Block() for _ in range(LAYERS))
        self.final_norm = nn.Parameter(torch.ones(WIDTH))
        rates = THETA ** (-torch.arange(0, HEAD_SIZE, 2, dtype=torch.float32) / HEAD_SIZE)
        angle = torch.outer(torch.arange(CONTEXT, dtype=torch.float32), rates)
        self.register_buffer("cos", angle.cos().view(CONTEXT, 1, 1, -1), persistent=False)
        self.register_buffer("sin", angle.sin().view(CONTEXT, 1, 1, -1), persistent=False)

    def forward(self, ids, *, emulate_kv=False):
        """Enable int16 cache emulation only for inference comparisons."""
        if ids.ndim != 2 or not 1 <= ids.shape[1] <= CONTEXT:
            raise ValueError(f"Expected [batch, time] with 1 <= time <= {CONTEXT}")
        cos, sin = self.cos[: ids.shape[1]], self.sin[: ids.shape[1]]
        x = self.symbols(ids)
        for layer in self.stack:
            x = layer(x, cos, sin, emulate_kv)
        return F.linear(_norm(x, self.final_norm), self.symbols.weight)

    def _tables(self):
        # The engine needs one signed-byte table and float scale per matrix.
        # Split the fused training layers into the original C reader order.
        yield self.symbols.weight
        for layer in self.stack:
            yield layer.attention_norm
            yield from layer.qkv.weight.chunk(3)
            yield layer.out.weight
            yield layer.mlp_norm
            yield from layer.gate_up.weight.chunk(2)
            yield layer.down.weight
        yield self.final_norm

    @torch.no_grad()
    def export(self, path):
        """Write the full MKS1 payload, including its 16-byte header."""
        data = bytearray(HEADER)
        for table in self._tables():
            w = table.detach().cpu().float().reshape(-1)
            if not torch.isfinite(w).all():
                raise ValueError("Non-finite model weights")
            step = w.abs().amax().clamp_min(1e-12) / 127.0
            q = (w / step).round().clamp(-127, 127).to(torch.int8)
            data.extend(struct.pack("<f", step.item()))
            data.extend(q.view(torch.uint8).tolist())
        if len(data) != PACKED_SIZE:
            raise RuntimeError(f"Unexpected MKS1 size {len(data)}")
        Path(path).write_bytes(data)

    @torch.no_grad()
    def load_packed(self, path):
        """Load a packed MKS1 model in place, dequantizing each weight table."""
        data = bytearray(Path(path).read_bytes())
        if len(data) != PACKED_SIZE or not data.startswith(HEADER):
            raise ValueError("Incompatible MKS1 header or payload size")
        offset = len(HEADER)
        tables = []
        for table in self._tables():
            step, = struct.unpack_from("<f", data, offset)
            if not math.isfinite(step) or step <= 0:
                raise ValueError(f"Invalid MKS1 table scale at {offset}")
            offset += 4
            q = torch.frombuffer(data, dtype=torch.int8, count=table.numel(), offset=offset)
            tables.append((table, q.view_as(table).float() * step))
            offset += table.numel()
        if offset != len(data):
            raise ValueError("Unexpected MKS1 trailing data")
        for table, weights in tables:
            table.copy_(weights)
        return self
