"""Deterministic random numbers that do not depend on the Python version (SplitMix64).

Tile seeds are also used by the game to generate ambient traffic and crowds on each phone (docs/02_Technical_design.md),
so the algorithm is fixed and simple to port to C++: seed = fnv1a64(city seed + ":" + tile id).
"""

MASK = (1 << 64) - 1


def fnv1a64(text):
    h = 0xCBF29CE484222325
    for byte in text.encode("utf-8"):
        h ^= byte
        h = (h * 0x100000001B3) & MASK
    return h


def tile_seed(city_seed, tile_id):
    return fnv1a64("%d:%s" % (city_seed, tile_id))


class SplitMix64:
    def __init__(self, seed):
        self.state = seed & MASK

    def next_u64(self):
        self.state = (self.state + 0x9E3779B97F4A7C15) & MASK
        z = self.state
        z = ((z ^ (z >> 30)) * 0xBF58476D1CE4E5B9) & MASK
        z = ((z ^ (z >> 27)) * 0x94D049BB133111EB) & MASK
        return z ^ (z >> 31)

    def random(self):
        """Uniform float in [0, 1) from the top 53 bits."""
        return (self.next_u64() >> 11) * (1.0 / (1 << 53))

    def uniform(self, lo, hi):
        return lo + (hi - lo) * self.random()

    def randint(self, lo, hi):
        """Inclusive range."""
        return lo + int(self.random() * (hi - lo + 1))

    def choice(self, seq):
        return seq[int(self.random() * len(seq))]

    def weighted(self, weights):
        """Picks a key of a {key: weight} dict; keys are visited in sorted order so results are stable."""
        items = sorted((k, w) for k, w in weights.items() if w > 0)
        total = sum(w for _, w in items)
        if not items:
            raise ValueError("no positive weights")
        x = self.random() * total
        for k, w in items:
            x -= w
            if x < 0:
                return k
        return items[-1][0]
