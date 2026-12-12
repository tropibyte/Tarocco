def idx(s: str, i: int):
    try:
        return s[i]
    except IndexError as e:
        return str(e)

def main():
    s = "Hello, World"
    u = "héllo wörld ✓ 日本語 😀"
    print(s, len(s), u, len(u))
    print(s[0], s[-1], s[4:], s[:4], s[2:8:2], s[::-1], s[-3:], s[5:2], s[100:], s[:-100], u[1], u[-1], u[::-1], u[6:11])
    print(idx(s, 50), idx(s, -50), idx(u, 20), idx("", 0))
    print(s.upper(), s.lower(), s.title(), s.capitalize(), s.swapcase(), "hello wORLD 3x".title())
    print("  pad\t\n".strip(), "xxabcxx".strip("x"), "xxabcxx".lstrip("x"), "xxabcxx".rstrip("x"), "abcba".strip("ab"), "[" + "  x ".lstrip() + "]", "[" + " x  ".rstrip() + "]")
    print("a,b,,c".split(","), "  a b  c ".split(), "a--b--c".split("--"), "abc".split("x"), "".split(), "".split(","), "a,b,c,d".split(",", 2))
    print("-".join(["a", "b", "c"]), "".join([]), ", ".join(["x"]), "-".join("abc"))
    print("banana".replace("an", "AN"), "banana".replace("x", "y"), "aaa".replace("a", ""), "abc".replace("", "-"), "aaaa".replace("aa", "b"))
    print("banana".find("an"), "banana".rfind("an"), "banana".find("x"), "banana".count("a"), "banana".count("an"), "banana".count(""), "banana".index("nan"), u.find("wör"), u.rfind("l"), "aaaa".count("aa"))
    try:
        print("abc".index("z"))
    except ValueError as e:
        print(e)
    print("abc".startswith("ab"), "abc".endswith("bc"), "abc".startswith("x"), "abc".startswith(""), "".endswith("a"))
    print("123".isdigit(), "12a".isdigit(), "".isdigit(), "abc".isalpha(), "ab1".isalpha(), "ab1".isalnum(), "  ".isspace(), "ABC".isupper(), "aBC".isupper(), "abc1".islower(), "123".isupper())
    print("42".zfill(5), "-42".zfill(5), "+1".zfill(4), "12345".zfill(3), "ab".ljust(5) + "|", "ab".rjust(5) + "|", "ab".center(5) + "|", "abc".center(6, "*"), "ab".center(7, "-"), "é".rjust(3, "."))
    try:
        print("a".ljust(4, "xy"))
    except TypeError as e:
        print(e)
    print("line1\nline2\r\nline3\n".splitlines(), "a\x0bb\x1cc".splitlines(), "".splitlines(), "x".splitlines())
    print("prefix-body".removeprefix("prefix-"), "body.txt".removesuffix(".txt"), "abc".removeprefix("x"), "abc".removesuffix(""))
    print("a" + "b", "ab" * 3, 3 * "ab", "x" * 0, "x" * -1)
    print("a" < "b", "abc" < "abd", "Z" < "a", "" < "a", "abc" == "abc", "é" > "z", "a" >= "a")
    print("ell" in s, "xyz" in s, "" in s, "xyz" not in s)
    print(ord("A"), ord("é"), ord("😀"), chr(65), chr(233), chr(128512))
    for bad in ["", "ab"]:
        try:
            print(ord(bad))
        except TypeError as e:
            print(e)
    for n in [-1, 0x110000]:
        try:
            print(chr(n))
        except ValueError as e:
            print(e)
    print(repr("it's"), repr('say "hi"'), repr("both ' and \""), repr("tab\tnl\ncr\r\\"), repr("\x00\x1f\x7f"), repr("é✓"), repr("\u200b\u00ad\ue000"))
    for c in "añ😀":
        print(c, len(c))
    t = ""
    for ch in reversed("stressed"):
        t += ch
    print(t, [c for c in "abc"], list("héy"), sorted("banana"), max("hello"), min("hello"))
    print('single', "double", '''triple
line''', """a "quoted" b""", r"raw\n", "con" "cat" 'ed', "esc\u00e9\x41\101")
    print("tab\there", "nl\\n", 'q\'q', "a\
b")
    try:
        print("a b".split(""))
    except ValueError as e:
        print(e)
    print("\u00a0x\u2003y".split(), "\u00a0x\u00a0".strip() + "|", str(5) + str(2.5) + str(True) + str(None))
    print(not "", not "a", bool(""), bool("x"))
    w = "x"
    w += "yz"
    w *= 2
    print(w)
