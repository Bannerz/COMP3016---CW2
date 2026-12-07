"""Height rules shared by editable and exported field saplings."""

from collections import defaultdict
from math import floor
from zlib import crc32


class WallCrests:
    cell = 3.2

    def __init__(self, vertices):
        self.buckets = defaultdict(list)
        for x, y, z in vertices:
            self.buckets[floor(x / self.cell), floor(y / self.cell)].append((x, y, z))

    def near(self, x, y):
        col, row = floor(x / self.cell), floor(y / self.cell)
        return max((z for i in range(col - 1, col + 2) for j in range(row - 1, row + 2)
                    for wx, wy, z in self.buckets.get((i, j), ())
                    if (x - wx)**2 + (y - wy)**2 <= self.cell**2), default=float('-inf'))


def target_top(name, base, wall):
    variety = (crc32(name.encode('utf-8')) % 100) / 100
    return max(base + 1.98 + .24 * variety, wall + .12)
