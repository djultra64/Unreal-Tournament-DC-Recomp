"""Partition dream-translate's large C++ unit at guest-function boundaries."""

import re
import sys
from pathlib import Path


def write(path, text):
    # An untouched unit keeps its time stamp, so the build does not compile it again.
    if not path.exists() or path.read_text(encoding="utf-8") != text:
        path.write_text(text, encoding="utf-8")


def main():
    source = Path(sys.argv[1]).read_text(encoding="utf-8")
    output = Path(sys.argv[2])
    count = int(sys.argv[3])
    # The address registry lives in one translation unit. Its resume pointers
    # must also be linkable when the corresponding function is in another unit.
    source = re.sub(r"^static void (fn_[0-9a-f]+__resume\()", r"void \1", source, flags=re.M)
    start = source.index("// fn_")
    registry = source.index("namespace {\nconst FunctionEntry kTable[]", start)
    declarations = source[:start]
    body = source[start:registry]
    boundaries = [0]
    for match in re.finditer(r"^void fn_[0-9a-f]+\(Ctx& c, Memory& m\) \{[^\n]+\}\n", body, re.M):
        boundaries.append(match.end())
    if not boundaries[1:] or body[boundaries[-1]:].strip():
        raise ValueError("Unrecognized function boundaries in generated code")
    output.mkdir(exist_ok=True, parents=True)
    write(output / "declarations.inc", declarations)
    for i in range(count):
        first = boundaries[i * (len(boundaries) - 1) // count]
        last = boundaries[(i + 1) * (len(boundaries) - 1) // count]
        footer = source[registry:] if i == count - 1 else "} // namespace dream::gen\n"
        write(output / f"part{i}.cpp", '#include "declarations.inc"\n' + body[first:last] + footer)


if __name__ == "__main__":
    main()
