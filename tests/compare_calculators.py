#!/usr/bin/env python3
"""Two versions of the Calculator have to show the same after the same keys.
Usage: compare_calculators.py CALCULATOR CALCULATOR COUNT [SEED]"""
import random
import sys

from check_calculator import answers, random_keys

seed = int(sys.argv[4]) if len(sys.argv) > 4 else random.randrange(10 ** 9)
random.seed(seed)
questions = [random_keys() for _ in range(int(sys.argv[3]))]
# Every character there is, also those that are no keys.
questions += [chr(a) + "7" + chr(a) + "2=" for a in range(1, 127)] + ["\u00d7", ""]
first, second = answers(sys.argv[1], questions), answers(sys.argv[2], questions)
assert len(first) == len(second) == len(questions), "one line for each"
wrong = [each for each in zip(questions, first, second) if each[1] != each[2]]
for keys, one, other in wrong[:20]:
    print(f"{keys!r}: {one} and {other}")
print(f"{len(questions)} compared, seed {seed}: {len(wrong)} different")
sys.exit(len(wrong) > 0)
