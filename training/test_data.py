"""Run offline regression tests for physical keys, word streams and scoring."""
import numpy as np
from corpus import BOS, KEYS, LABEL, RU, SPACE, T, encode, pack
from evaluate import metrics
from frequency import stream
from train import mixed_windows


def test_data():
    assert encode("ghbdtn") == encode("\u043f\u0440\u0438\u0432\u0435\u0442")
    assert len(set(encode(RU))) == len(KEYS) == 33
    assert "".join(LABEL[i] for i in encode(RU)) == chr(96) + "qwertyuiop[]asdfghjkl;'zxcvbnm,."
    ids, tags = pack(["abc " + RU[:5] + " xyz"])
    assert ids[0, 0] == BOS and ids[0, 4] == SPACE
    assert tags[0, :14].tolist() == [0, 2, 2, 2, 0, 1, 1, 1, 1, 1, 0, 2, 2, 2]
    assert not tags[0, 14:].any()
    assert encode("her") == encode("\u0440\u0443\u043a")
    assert metrics(np.array([[False, True, False], [True, False, False]]),
                   np.array([True, True]))["top3"] == 100
    a, b = {"a": 1}, {"b": 1}
    rng = np.random.default_rng(42)
    rows = stream(a, 50, .55, rng)
    assert rows.shape == (50, T) and (rows[:, 0] == BOS).all()
    assert (rows[:, 1::2] == KEYS["a"]).all() and (rows[:, 2::2] == SPACE).all()
    alt = stream(a, 50, .55, rng, b, 1., np.random.default_rng(22))
    assert (alt[:, 1::4] == KEYS["a"]).all() and (alt[:, 3::4] == KEYS["b"]).all()
    mixed = mixed_windows(rows, stream(b, 50, .55, rng), 50, 42)
    for row in mixed:
        # A spliced suffix can be shorter than the available space.
        used = np.count_nonzero(row)
        assert not row[used:].any()
        assert (row[2:used:2] == SPACE).all()
        assert np.count_nonzero(np.diff(row[1:used:2])) == 1


if __name__ == "__main__":
    test_data()
    print("Physical key tests passed.")
