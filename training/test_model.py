"""CPU regression tests for the physical-key transformer's MKS1 interface."""

from pathlib import Path
import tempfile

import torch
from torch.nn import functional as F

from evaluate import REFERENCE, examples
from model import CONTEXT, HEADER, Model, PACKED_SIZE, SYMBOLS


def test_model():
    torch.manual_seed(42)
    m = Model()
    assert sum(p.numel() for p in m.parameters()) == 35856
    ids = torch.randint(SYMBOLS, (2, CONTEXT))
    y = m(ids)
    assert y.shape == (*ids.shape, SYMBOLS)
    # A different future must not change earlier positions.
    changed = ids.clone()
    changed[:, 13:] = (changed[:, 13:] + 1) % SYMBOLS
    torch.testing.assert_close(y[:, :13], m(changed)[:, :13])
    F.cross_entropy(y[:, :-1].reshape(-1, SYMBOLS), ids[:, 1:].reshape(-1)).backward()
    assert all(p.grad is not None and torch.isfinite(p.grad).all() for p in m.parameters())
    with tempfile.TemporaryDirectory() as work, torch.no_grad():
        path = Path(work) / "model.bin"
        m.export(path)
        data = path.read_bytes()
        assert len(data) == PACKED_SIZE and data.startswith(HEADER)
        packed = Model().load_packed(path)
        for before, after in zip(m._tables(), packed._tables()):
            assert (after - before).abs().max() <= before.abs().max() / 254 + 1e-6
        torch.testing.assert_close(packed(ids), packed(ids, emulate_kv=True), atol=1e-3, rtol=0)
        for invalid in [data[:-1], data + b"x", b"XXXX" + data[4:],
                        data[:16] + bytes(4) + data[20:]]:
            path.write_bytes(invalid)
            try:
                packed.load_packed(path)
            except ValueError:
                continue
            raise AssertionError("Invalid MKS1 payload was accepted")
        m.load_packed(REFERENCE).export(path)
        assert path.read_bytes() == REFERENCE.read_bytes()
        predictions = examples(m)
        for text, expected in [("the keyboard fix", "ibe"), ("see you tomo", "run"), ("ghbd", "tks")]:
            assert predictions[text] == expected, (text, predictions[text], expected)


if __name__ == "__main__":
    test_model()
    print("MKS1 model tests passed.")
