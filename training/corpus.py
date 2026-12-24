"""Map English and Russian to shared physical key positions."""
import re
import numpy as np

# IDs 17..42 keep their US values. Reuse 3, 13, 14 and 15 for four extra positions.
# The seven punctuation positions correspond to letters in the Russian layout.
BOS, SPACE, T = 1, 9, 64
EN = "abcdefghijklmnopqrstuvwxyz"
RU = ("\u0451\u0439\u0446\u0443\u043a\u0435\u043d\u0433\u0448\u0449\u0437\u0445\u044a"
      "\u0444\u044b\u0432\u0430\u043f\u0440\u043e\u043b\u0434\u0436\u044d"
      "\u044f\u0447\u0441\u043c\u0438\u0442\u044c\u0431\u044e")
PHYSICAL = chr(96) + "qwertyuiop[]asdfghjkl;'zxcvbnm,."
KEYS = dict(zip(EN, range(17, 43)))
KEYS.update({"'": 10, ".": 11, ",": 12, "[": 13, "]": 14, chr(96): 15, ";": 3})
assert len(set(RU)) == len(set(PHYSICAL)) == len(KEYS) == len(set(KEYS.values())) == 33
KEY_ID = {**KEYS, " ": SPACE, **{c: KEYS[k] for c, k in zip(RU, PHYSICAL)}}
LABEL = {v: k for k, v in KEYS.items()}
LABEL[SPACE] = " "
WORD = re.compile("[" + RU + EN + "]+")


def encode(text):
    return [KEY_ID[c] for c in text]


def chunks(text):
    return [text[i:i + T - 1] for i in range(0, len(text), T - 1)]


def pack(lines):
    ids, tags = [], []
    for line in lines:
        for chunk in chunks(line):
            if len(chunk) < 2:
                continue
            ids.append([BOS] + encode(chunk) + [0] * (T - 1 - len(chunk)))
            # Script labels are only used by the evaluator. The network never sees them.
            tags.append([0] + [1 if c in RU else 2 if c in EN else 0 for c in chunk]
                        + [0] * (T - 1 - len(chunk)))
    return np.asarray(ids, dtype=np.uint8), np.asarray(tags, dtype=np.uint8)
