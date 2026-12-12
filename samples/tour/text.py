def demo() -> list[str]:
    s = "  The quick brown fox  "
    w = s.strip()
    out = [f"[{s.lstrip()}] [{s.rstrip()}] {w.title()} {w.swapcase()} {w.upper()}"]
    out.append(f"{w.rfind('o')} {w.find('o')} {w.index('q')} {w.count('o')} {w.replace('o', '0')} {w.startswith('The')} {w.endswith('x')}")
    out.append(f"[{'mid'.center(9, '*')}] [{'left'.ljust(8)}] [{'right'.rjust(8)}] {'42'.zfill(6)} {'prefix-name'.removeprefix('prefix-')} {'file.txt'.removesuffix('.txt')}")
    out.append(f"{'abc1'.isalnum()} {'abc'.islower()} {'ABC'.isupper()} {' '.isspace()} {'12'.isdigit()} {'ab'.isalpha()} {'word'.capitalize()}")
    out.append("slices: " + w[4:9] + " " + w[::-1] + " " + w[::4] + " " + w[-3:])
    out.append("code points: " + " ".join([f"{ch}={ord(ch)}" for ch in "Aé→😀"]) + " " + "".join([chr(k) for k in range(9312, 9317)]))
    out.append("chunks: " + set_item("a,b,c", 1, "B") + " " + set_line("one\ntwo", 1, "2").replace("\n", "/") + " " + set_word("to be or", -1, "and"))
    out.append(" | ".join("a\nb\r\nc".splitlines()) + " " + repr("it's") + " " + " ".join(sorted("zebra")) + " " + "-".join(reversed(["x", "y"])))
    return out
