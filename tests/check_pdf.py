#!/usr/bin/env python3
"""Writes texts into PDF files with test_pdf and reads them again with the programs of others:
the text has to come back letter for letter, all fonts have to be in the file, and qpdf must
have nothing to complain about.
Usage: check_pdf.py TEST_PDF"""
import glob
import os
import shutil
import subprocess
import sys
import tempfile

LEAVE_OUT = 77
TEXT = [
    "Įlinkdama fechtuotojo špaga sublykčiojusi pragręžė apvalų arbūzą.",
    "ĄČĘĖĮŠŲŪŽ ąčęėįšųūž „Taip“ – sakė jis, 50 % ir 20 °C",
    "0O 1lI| 5S 8B 2Z rn m (a) [b] {c} \\ / <d> \"e\" 'f' & # $ @ ~ ^ ` * + = _ ; : ? !",
    "The Quick Wood Elf Jumps Over a Lazy Battleaxeman Guard",
    "Ünïcödé: ÄÖÜß àéîõñç Łódź Příliš žluťoučký kůň",
    "Съешь же ещё этих мягких французских булок",
    "Ξεσκεπάζω την ψυχοφθόρα βδελυγμία",
]


def words(text):
    """What a reader sees: programs may write any number of spaces between two words."""
    return text.split()


def run(*command):
    return subprocess.run(command, check=True, stdout=subprocess.PIPE).stdout.decode()


def fonts():
    """The bundled one, and one of each kind that this system has."""
    found = ["", "sans", "monospace", "serif:italic"]
    if shutil.which("fc-list") is not None:
        for kind in ("CFF", "Type 1"):
            names = run("fc-list", f":fontformat={kind}:lang=lt:color=False:variable=False",
                        "family", "style").splitlines()
            for name in sorted(names)[:1]:
                family, _, style = name.partition(":style=")
                found.append(f"exact:{family.split(',')[0]}:{style.split(',')[0]}")
    return found


def ink(path):
    """The box around everything black on the first page, in units of a window: 96 are an inch."""
    picture = subprocess.run(["pdftoppm", "-r", "96", "-gray", "-singlefile", path], check=True,
                             stdout=subprocess.PIPE).stdout
    _, width, height, _ = picture.split(maxsplit=4)[:4]
    width, height = int(width), int(height)
    pixels = picture[-width * height:]
    rows = [y for y in range(height) if min(pixels[y * width:(y + 1) * width]) < 128]
    columns = [x for x in range(width) if min(pixels[x::width]) < 128]
    return columns[0], rows[0], columns[-1] + 1, rows[-1] + 1


def check_size(program, folder, font):
    """Are letters as wide and as high as the program believes?"""
    text = os.path.join(folder, "wide")
    with open(text, "w", encoding="utf-8") as file:
        file.write("HHHH\n")
    result = run(program, folder, font, text, "wide", "100")
    width, height = (int(number) for number in result.split()[:2])
    left, top, right, bottom = ink(os.path.join(folder, "wide.pdf"))
    start = 20 / 25.4 * 96  # the margin
    assert start - 1 <= left < start + 15 and top > 15 / 25.4 * 96, (font, left, top)
    # Those reach out of their width, the higher the more: up to 14 degrees.
    lean = height // 4 if "talic" in font or "blique" in font else 1
    assert width - 15 < right - start <= width + lean, f"{font}: {right - start} of {width}"
    assert abs(bottom - top - height) <= 2, f"{font}: {bottom - top} high, and not {height}"


def check(program, folder, font, number):
    name = f"text{number}"
    path = os.path.join(folder, name + ".pdf")
    text = os.path.join(folder, "text")
    result = subprocess.run([program, folder, font, text, name, "12"], stdout=subprocess.PIPE)
    if result.returncode == LEAVE_OUT:
        print(f"{font}: not on this system")
        return True
    assert result.returncode == 0, font
    kind = result.stdout.decode().splitlines()[1]
    print(f"{font or 'Terminus'}: {kind}, {os.path.getsize(path)} bytes")
    expected = words(open(text, encoding="utf-8").read())
    if shutil.which("pdftotext"):
        assert words(run("pdftotext", "-layout", path, "-")) == expected, f"{font}: pdftotext"
        rows = run("pdffonts", path).splitlines()[2:]
        assert rows and all(kind in row for row in rows), rows
        # The columns are "emb", "sub" and "uni", and then two numbers.
        assert all(row.split()[-5] == "yes" and row.split()[-3] == "yes" for row in rows), rows
        check_size(program, folder, font)
    if shutil.which("mutool"):
        assert words(run("mutool", "draw", "-q", "-F", "txt", path)) == expected, f"{font}: mutool"
    if shutil.which("qpdf"):
        assert "No syntax or stream encoding errors" in run("qpdf", "--check", path)
    return True


def main():
    program = os.path.abspath(sys.argv[1])
    if not any(shutil.which(tool) for tool in ("pdftotext", "mutool", "qpdf")):
        print("Skipped: no program here can read PDF files")
        return LEAVE_OUT
    folder = tempfile.mkdtemp(prefix="twotone-pdf-")
    try:
        with open(os.path.join(folder, "text"), "w", encoding="utf-8") as file:
            for i in range(130):
                file.write(f"{i} {TEXT[i % len(TEXT)]}\n")
        for number, font in enumerate(fonts()):
            check(program, folder, font, number)
    finally:
        for path in glob.glob(os.path.join(folder, "*")):
            os.remove(path)
        os.rmdir(folder)
    return 0


sys.exit(main())
