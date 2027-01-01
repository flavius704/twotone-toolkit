#!/usr/bin/env python3
"""The manual has to know the same functions, constants and numbers as the header, and all its
code has to compile. Blocks of C are whole programs, or declarations, which the compiler
compares with the header, or short pieces, which are put into a function.
Usage: check_manual.py COMPILER HEADER MANUAL [FOLDER], which gets the whole programs."""
import os
import re
import subprocess
import sys

PIECE = """
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>
#include <twotone.h>
void stop_machine(void);
void start_machine(void);
void piece(int window, int field, int label, int start, int stop, tt_event event);
void piece(int window, int field, int label, int start, int stop, tt_event event)
{
    (void)window, (void)field, (void)label, (void)start, (void)stop, (void)event;
#line %d
%s}
"""


def without_comments(text):
    return re.sub(r"/\*.*?\*/", "", text, flags=re.DOTALL)


def names(pattern, text):
    return set(re.findall(pattern, text))


compiler, header_path, manual_path = sys.argv[1:4]
folder = sys.argv[4] if len(sys.argv) > 4 else None
with open(header_path, encoding="utf-8") as file:
    header = without_comments(file.read())
with open(manual_path, encoding="utf-8") as file:
    manual = file.read()
faults = []

public = names(r"TT_PUBLIC [\w ]*\**(tt_\w+)\(", header)
types = names(r"\} (tt_\w+);", header)
described = names(r"\btt_\w+", manual) - types
constants = names(r"\bTT_[A-Z0-9_]+\b", header) - {"TT_PUBLIC"}
mentioned = names(r"\bTT_[A-Z0-9_]+\b", manual) - {"TT_BACKEND", "TT_SCALE", "TT_HAS_PRINT",
                                                    "TT_PRINT_HELPER"}
if len(public) < 80 or len(constants) < 50:
    faults.append("Too little was found in the header")
for missing in sorted(public - described) + sorted(constants - mentioned):
    faults.append(f"{missing} is not in the manual")
for unknown in sorted(described - public) + sorted(mentioned - constants - {"TT_COLOURS"}):
    faults.append(f"{unknown} is not in the header")
errors = dict(re.findall(r"(TT_ERROR_\w+) = (-\d+)", header))
if dict(re.findall(r"\| `(TT_ERROR_\w+)` \| (-\d+) \|", manual)) != errors:
    faults.append("The numbers of the errors differ")
fields = names(r"\b(\w+)[;,\[]", re.search(r"typedef struct \{(.*?)\} tt_event", header,
                                            re.DOTALL).group(1)) - {"reserved"}
for missing in sorted(field for field in fields if f"`{field}`" not in manual):
    faults.append(f"{missing} of tt_event is not in the manual")

declared = set()
explained = manual # without the blocks that only declare functions
programs = 0
for block in re.finditer(r"^```(\w+)\n(.*?)^```$", manual, re.DOTALL | re.MULTILINE):
    kind, code = block.groups()
    line = manual[:block.start()].count("\n") + 2
    if kind == "python":
        compile(code, f"{manual_path}:{line}", "exec")
        if folder and '"Hello"' in code:
            with open(os.path.join(folder, "hello.py"), "w", encoding="utf-8") as file:
                file.write(code)
        continue
    if kind != "c":
        faults.append(f"Line {line}: code of an unknown kind, {kind}")
        continue
    if "int main(" in code:
        whole = f"#line {line}\n{code}"
        programs += 1
        if folder and programs == 1:
            with open(os.path.join(folder, "hello.c"), "w", encoding="utf-8") as file:
                file.write(code)
    elif re.match(r"(int|void|const char \*) ?tt_\w+\(", code):
        whole = f"#include <twotone.h>\n#line {line}\n{code}"
        declared |= names(r"\b(tt_\w+)\(", code)
        explained = explained.replace(code, "")
    else:
        whole = PIECE % (line, code)
    result = subprocess.run(
        [compiler, "-x", "c", "-std=c99", "-Wall", "-Wextra", "-Wpedantic", "-Werror",
         "-Wno-unused-but-set-variable", "-D_DEFAULT_SOURCE", "-fsyntax-only",
         "-I", os.path.dirname(header_path), "-"], input=whole, capture_output=True, text=True)
    if result.returncode != 0:
        faults.append(f"Line {line} of the manual:\n{result.stderr}")
for missing in sorted(public - declared):
    faults.append(f"{missing} is not declared in the manual")
for missing in sorted(public - names(r"\btt_\w+", explained)):
    faults.append(f"{missing} is declared in the manual, but not explained or used")
if programs != 2: # the first window, and one copy of a program
    faults.append(f"{programs} whole programs instead of 2")

# The first program is the same in the manual, in the README and in a file.
root = os.path.join(os.path.dirname(manual_path), "..")
with open(os.path.join(root, "README.md"), encoding="utf-8") as file:
    readme = file.read()
with open(os.path.join(root, "examples/hello.c"), encoding="utf-8") as file:
    hello = f"```c\n{file.read()}```\n"
build = "\n    cc hello.c -o hello $(pkg-config --cflags --libs twotone)\n"
for name, text in (("manual", manual), ("README", readme)):
    if hello not in text or build not in text:
        faults.append(f"The {name} has not the program of examples/hello.c, or not its command")

# twotone.py has all constants, with the numbers of the header.
with open(os.path.join(os.path.dirname(manual_path), "../examples/twotone.py"),
          encoding="utf-8") as file:
    python = dict(re.findall(r"^([A-Z][A-Z0-9_]*) = (\S+)$", file.read(), re.MULTILINE))
if {f"TT_{name}" for name in python} != constants:
    faults.append(f"twotone.py has other constants: {constants ^ {'TT_' + n for n in python}}")
else:
    checks = "\n".join(f"typedef char is_{name}[TT_{name} == {value} ? 1 : -1];"
                       for name, value in python.items())
    result = subprocess.run([compiler, "-x", "c", "-fsyntax-only", "-I",
                             os.path.dirname(header_path), "-"], capture_output=True, text=True,
                            input=f"#include <twotone.h>\n{checks}\n")
    if result.returncode != 0:
        faults.append(f"twotone.py has other numbers:\n{result.stderr}")

# A link leads to a heading or to a file. Nobody is asked about those to other places.
headings = {re.sub(r"[^\w -]", "", heading.lower()).replace(" ", "-")
            for heading in re.findall(r"^#+ (.*)$", manual, re.MULTILINE)}
for link in re.findall(r"\]\(([^):]+)\)", manual):
    if link.startswith("#") and link[1:] not in headings:
        faults.append(f"No heading for {link}")
    elif not link.startswith("#") and not os.path.exists(
            os.path.join(os.path.dirname(manual_path), link)):
        faults.append(f"No file {link}")
for link in re.findall(r"\]\(([^):]+)\)", readme):
    if not os.path.exists(os.path.join(root, link)):
        faults.append(f"No file {link} for the README")

if faults:
    sys.exit("\n".join(faults))
print(f"{len(public)} functions and {len(constants)} constants")
