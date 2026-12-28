#!/usr/bin/env python3
"""The arithmetic of the Calculator: the table in demo/keys.txt, then random
keys against a second calculator, written here in a different way with exact
fractions. Usage: check_calculator.py CALCULATOR TABLE [COUNT] [SEED]"""
import random
import subprocess
import sys
from fractions import Fraction


def as_text(value):
    """Rounds to 12 digits, at most 11 after the point; None if too large."""
    for places in range(11, -1, -1):
        scaled = abs(value) * 10 ** places
        digits = int(scaled + Fraction(1, 2))  # half away from zero
        # A 0 before the point counts as a digit.
        if digits < 10 ** 12 and scaled < 10 ** 12:
            break
    else:
        return None
    text = str(digits).rjust(places + 1, "0")
    if places:
        text = f"{text[:-places]}.{text[-places:]}".rstrip("0").rstrip(".")
    return "-" + text if value < 0 and text != "0" else text


class Model:
    """Keeps every number as the text on the display."""

    def __init__(self):
        self.total = "0"
        self.entry = None    # the second number, or None
        self.editable = False
        self.pending = None
        self.repeat = None

    def shown(self):
        return "Error" if self.total is None else self.entry or self.total

    def apply(self, operation, number):
        a, b = Fraction(self.total), Fraction(number)
        if operation == "/" and b == 0:
            self.total = None
        else:
            self.total = as_text({"+": lambda: a + b, "-": lambda: a - b, "*": lambda: a * b,
                                  "/": lambda: a / b}[operation]())

    def press(self, key):
        if key == "C":
            self.__init__()
        elif self.total is None:
            pass
        elif key in "0123456789.":
            text = self.entry if self.entry and self.editable else "0"
            digits = sum(c.isdigit() for c in text)
            if key == ".":
                if "." not in text and digits < 12:
                    text += "."
            elif text == "0":
                text = key
            elif digits < 12:
                text += key
            self.entry, self.editable = text, True
        elif key == "<":
            if self.entry and self.editable:
                text = self.entry[:-1]
                if text in ("", "-"):
                    text = "0"
                if Fraction(text) == 0:
                    text = text.lstrip("-")
                self.entry = text
        elif key == "~":
            if not self.entry:
                self.entry, self.editable = self.total, False
            if Fraction(self.entry) != 0:
                self.entry = self.entry[1:] if self.entry[0] == "-" else "-" + self.entry
        elif key in "+-*/":
            if self.entry:
                if self.pending:
                    self.apply(self.pending, self.entry)
                else:
                    self.total = as_text(Fraction(self.entry))
            self.entry, self.pending = None, key
        elif key == "=":
            if self.pending:
                self.repeat = self.pending, self.entry or self.total
            elif self.entry:
                self.total = as_text(Fraction(self.entry))
            if self.repeat:
                self.apply(*self.repeat)
            self.entry = self.pending = None


def model(keys):
    calculator = Model()
    for key in keys:
        calculator.press(key)
    return calculator.shown()


def random_keys():
    """Mostly sums that make sense, with long numbers; sometimes any keys."""
    if random.random() < 0.3:
        return "".join(random.choice("0123456789.+-*/=~<C") for _ in range(random.randint(1, 30)))
    keys = ""
    for _ in range(random.randint(1, 5)):
        digits = "".join(random.choice("0123456789" if random.random() < 0.7 else "059")
                         for _ in range(random.randint(1, 12)))
        point = random.randint(0, len(digits))
        keys += digits[:point] + random.choice([".", "", ""]) + digits[point:]
        keys += random.choice(["", "", "~"]) + random.choice("+-*/=")
    return keys + random.choice(["", "="])


def answers(program, questions):
    found = []
    for at in range(0, len(questions), 1000):
        found += subprocess.run([program, "--test", *questions[at:at + 1000]], check=True,
                                capture_output=True, text=True).stdout.splitlines()
    return found


def main():
    program, table = sys.argv[1:3]
    count = int(sys.argv[3]) if len(sys.argv) > 3 else 5000
    seed = int(sys.argv[4]) if len(sys.argv) > 4 else random.randrange(10 ** 9)
    random.seed(seed)
    with open(table) as file:
        rows = [line.split() for line in file if line.strip() and line[0] != "#"]
    wrong = 0
    expected = [(keys, shown, "table") for keys, shown in rows]
    expected += [(keys, shown, "table, model") for keys, shown in
                 ((keys, model(keys)) for keys, _ in rows)]
    expected += [(keys, model(keys), "random") for keys in
                 (random_keys() for _ in range(count))]
    found = answers(program, [keys for keys, _, _ in expected])
    assert len(found) == len(expected), "one line for each"
    for (keys, shown, where), got in zip(expected, found):
        if shown != got:
            wrong += 1
            if wrong <= 20:
                print(f"{where}: {keys}  should show {shown}, shows {got}")
    errors = sum(got == "Error" for got in found)
    print(f"{len(rows)} rows, {count} random, seed {seed}: {wrong} wrong ({errors} show Error)")
    sys.exit(wrong > 0)


if __name__ == "__main__":
    main()
