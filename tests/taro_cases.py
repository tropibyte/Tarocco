"""Hand-written behaviour of Tarocco features: (name, features, files, input body, expected trace without hashes and event lines)."""
def S(script, body='<background id="b" name="B"/><card id="c1" name="one" background="b"/><card id="c2" name="two" background="b"/><card id="c3" name="three" background="b"/>', attrs=''):
    from lib import esc
    return f'<stack format="1" name="S" width="300" height="200"{attrs}><script>\n{esc(script)}\n</script>{body}</stack>'
def P(*names): return '<project format="1" name="P">' + ''.join(f'<stack src="{n}.xml"/>' for n in names) + '</project>'
RUN = '<send target="S" message="run"/>'
def one(script, body=None, attrs=''): return {'p.xml': S(script, body, attrs) if body else S(script, attrs=attrs)}
PARTS = '<background id="b" name="B"><field id="bf" name="per" rect="0,0,50,20"/><field id="bs" name="sh" rect="0,20,50,40" shared="true"><text>all</text></field><button id="bb" name="Go" rect="60,0,90,20"/></background><card id="c1" name="one" background="b"><fieldtext field="bf">first</fieldtext><field id="f" name="own" rect="0,50,80,80"><text>mine</text></field><button id="k" name="K" rect="100,50,140,80" style="checkbox"/></card><card id="c2" name="two" background="b"><field id="f2" name="own" rect="0,50,80,80"><text>yours</text></field></card>'
CASES = [
 ('properties', 'TARO-OBJ', one('''def run():
    k = cd_button("K")
    print(k.name, k.id, k.kind, k.index, k.label, k.style, k.visible, k.enabled, k.hilite, k.left, k.top, k.width, k.height, k.rect)
    k.left = 120
    k.width = 30
    k.label = "new"
    k.hilite = not k.hilite
    k.text_size += 4
    k.fill = "red"
    k.text_style = "bold italic"
    l, t, r, b = k.rect
    k.rect = (l, t + 5, r, b + 5)
    print(k.rect, k.label, k.hilite, k.text_size, k.fill, k.text_style, k.font, k.align)
    print(this_card().name, this_card().index, this_stack().name, this_stack().card_count, this_background().name, this_stack().width, me.kind, me.name)
    for bad in range(5):
        try:
            if bad == 0:
                k.style = "scrolling"
            elif bad == 1:
                k.fill = "nope"
            elif bad == 2:
                k.rect = (9, 9, 1, 1)
            elif bad == 3:
                k.text_size = 999
            else:
                k.width = -1
        except TaroError as e:
            print(e)
''', PARTS), RUN, '''> K k button 1 K checkbox True True False 100 50 40 30 (100, 50, 140, 80)
> (120, 55, 150, 85) new True 20 #ff0000 bold italic sans left
> one 0 S 2 B 300 stack S
> bad style 'scrolling'
> bad fill 'nope'
> rect must have left <= right and top <= bottom
> bad text_size 999
> bad width -1'''),
 ('background_text', 'TARO-OBJ WORLD-TEXT', one('''def run():
    print(bg_field("per").text, bg_field("sh").text, cd_field("own").text, field("per").text, field("own").text)
    bg_field("per").text += "!"
    go(card("two"))
    print(repr(bg_field("per").text), bg_field("sh").text, cd_field("own").text)
    bg_field("per").text = "second"
    bg_field("sh").text = "changed"
    print(card("one").field("per").text, card("one").field("own").text, card("one").field("sh").text)
    card("one").field("per").text = "from afar"
    go_prev()
    print(bg_field("per").text, bg_field("sh").text)
    try:
        print(cd_button("Nope2").name)
    except TaroError as e:
        print(e)
    this_card().name = "renamed"
    print(card("renamed").index)
    try:
        go(card("one"))
    except TaroError as e:
        print(e)
''', PARTS), RUN, '''> first all mine first mine
> '' all yours
> first! mine changed
> from afar changed
> there is no button 'Nope2' on this card
> 0
> there is no card 'one' in stack 'S\''''),
 ('navigation', 'TARO-NAV', one('''def log(m):
    print(m, this_card().name)
def close_card():
    log("close")
def open_card():
    log("open")
def run():
    go_next()
    go_next()
    go_next()
    go_prev()
    go_first()
    go_last()
    go(card_at(1))
    go_back()
    go_back()
    go_back()
    go(this_card())
    print("done", this_card().index)
    try:
        card_at(7)
    except TaroError as e:
        print(e)
'''), RUN, '''> open one
> close one
> open two
> close two
> open three
> close three
> open one
> close one
> open three
> close three
> open one
> close one
> open three
> close three
> open two
> close two
> open three
> close three
> open one
> close one
> open three
> done 2
> there is no card at index 7'''),
 ('open_close_order', 'TARO-NAV MSG-ENGINE', {'p.xml': P('a', 'b'), 'a.xml': S('''def say(m):
    print(m, me.name, this_card().name)
def open_stack():
    say("open_stack")
def close_stack():
    say("close_stack")
def open_background():
    say("open_background")
def close_background():
    say("close_background")
def open_card():
    say("open_card")
def close_card():
    say("close_card")
def run():
    go(card("y"))
    go(card("z"))
    go(stack("T"))
''', '<background id="b1"/><background id="b2"/><card id="x" name="x" background="b1"/><card id="y" name="y" background="b1"/><card id="z" name="z" background="b2"/>'), 'b.xml': '<stack format="1" name="T"><script>\ndef open_stack():\n    print("T open_stack")\ndef open_background():\n    print("T open_background")\ndef open_card():\n    print("T open_card")\n</script><background id="b"/><card id="q" name="q" background="b"/></stack>'}, RUN, '''> open_stack S x
> open_background S x
> open_card S x
> close_card S x
> open_card S y
> close_card S y
> close_background S y
> open_background S z
> open_card S z
> close_card S z
> close_background S z
> close_stack S z
> T open_stack
> T open_background
> T open_card'''),
 ('go_inside_go', 'TARO-NAV', one('''def open_card():
    print("open", this_card().name)
def close_card():
    print("close", this_card().name)
    if this_card().name == "one" and not diverted():
        go(card("three"))
done = False
def diverted() -> bool:
    global done
    was = done
    done = True
    return was
def run():
    go(card("two"))
    print("at", this_card().name)
'''), RUN, '''> open one
> close one
> close one
> open three
> at three'''),
 ('make_and_remove_cards', 'TARO-NAV WORLD-CARD', one('''def new_card():
    print("new", this_card().index, this_stack().card_count)
def open_card():
    print("open", this_card().index)
def close_card():
    print("close", this_card().index)
def delete_card():
    print("delete", target().name, me.name)
def run():
    c = make_card()
    c.name = "made"
    print(c.index, this_card().name, c == this_card())
    remove_card()
    print(this_card().name, this_stack().card_count)
    try:
        print(c.name)
    except TaroError as e:
        print(e)
    go_first()
    remove_card()
    remove_card()
    try:
        remove_card()
    except TaroError as e:
        print(e)
    print(this_stack().card_count)
'''), RUN, '''> open 0
> close 0
> new 1 4
> open 1
> 1 made True
> delete made S
> close 1
> open 1
> two 3
> the card was deleted
> close 1
> open 0
> delete one S
> close 0
> open 0
> delete two S
> close 0
> open 0
> cannot delete the only card in a stack
> 1'''),
 ('find_text', 'WORLD-FIND TARO-NAV', one('''def run():
    print(find("YOURS"), this_card().name)
    print(find("mine"), this_card().name)
    print(find("zzz"), this_card().name)
    print(find("all"), this_card().name)
''', PARTS), RUN, '''> True two
> True one
> False one
> True two'''),
 ('chunks', 'TARO-CHUNK', one('''def run():
    t = "one  two\\tthree\\nfour,five, six"
    print(words(t), lines(t), items(t))
    print(set_word(t, 1, "2"), set_line(t, -1, "last"), set_item("a,b,c", 1, "B"), set_word("  x  y ", -1, "Z") + "|")
    print(words(""), lines(""), items(""))
    for k in range(3):
        try:
            if k == 0:
                set_word("a", 5, "x")
            elif k == 1:
                set_line("a", 1, "x")
            else:
                set_item("", -2, "x")
        except IndexError as e:
            print(e)
    print(repr(set_item("", 0, "x")), len(words("a\\u00a0b")))
'''), RUN, '''> ['one', 'two', 'three', 'four,five,', 'six'] ['one  two\\\\tthree', 'four,five, six'] ['one  two\\\\tthree\\\\nfour', 'five', ' six']
> one  2\tthree\\u{a}four,five, six one  two\tthree\\u{a}last a,B,c   x  Z |
> [] [''] ['']
> word index out of range
> line index out of range
> item index out of range
> 'x' 2'''),
 ('dialogs_time_random', 'TARO-DIALOG TARO-TIME RNG', one('''def run():
    print(answer("Proceed?", "Yes", "No"), answer("Sure?"), ask("Name?"), ask("Age?", "7"))
    print(ticks())
    wait(30)
    beep()
    print(ticks(), [random(10) for _ in range(8)], random(1))
    for n in [0, -5]:
        try:
            random(n)
        except TaroError as e:
            print(e)
    try:
        wait(-1)
    except TaroError as e:
        print(e)
'''), '<tick n="5"/>' + RUN + '<reply>No</reply><reply>hm</reply>', '''? answer 'Proceed?' -> 'No'
? answer 'Sure?' -> 'hm'
? ask 'Name?' -> ''
? ask 'Age?' -> '7'
> No hm  7
> 5
* beep
> 35 [5, 9, 0, 5, 1, 8, 5, 3] 0
> random() needs a positive number
> random() needs a positive number
> wait() needs 0 to 1000000000 ticks'''),
 ('send_and_target', 'MSG-SEND', one('''def run():
    send(cd_button("K"), "hello", 5)
    send(this_card(), "hello", 6)
    send(me, "hello", 7)
    print(send(cd_button("K"), "double", 21))
    send(bg_button("Go"), "hello", 8)
    try:
        send(this_card(), "lonely")
    except TaroError as e:
        print(e)
def hello(n: int):
    print("stack hello", n, me.name, target().name)
def double(n: int) -> int:
    return n * 2
''', PARTS.replace('style="checkbox"/>', 'style="checkbox"><script>\ndef hello(n: int):\n    print("button hello", n, me.name, target().name)\n    forward()\ndef lonely():\n    pass\n</script></button>').replace('name="Go" rect="60,0,90,20"/>', 'name="Go" rect="60,0,90,20"><script>\ndef hello(n: int):\n    print("go hello", n)\n    helper()\n    print("not reached" if n == 99 else "after helper")\ndef helper():\n    print("helper target", target().name, "me", me.name)\n</script></button>')), RUN, '''> button hello 5 K K
> stack hello 5 S K
> stack hello 6 S one
> stack hello 7 S S
> 42
> go hello 8
> helper target Go me Go
> after helper
> no handler for message 'lonely\''''),
 ('forward_ends_handler', 'MSG-FORWARD', one('''def mouse_up():
    print("stack")
def calc(n: int) -> int:
    return n + 100
def run():
    print(send(cd_button("K"), "calc", 5))
''', PARTS.replace('style="checkbox"/>', 'style="roundrect"><script>\ndef mouse_up():\n    print("button")\n    try:\n        forward()\n    finally:\n        print("cleanup")\n    print("never")\ndef calc(n: int) -> int:\n    n = 1\n    if n == 1:\n        return forward()\n    return 0\n</script></button>')), '<click x="110" y="60"/>' + RUN, '''> button
> stack
> cleanup
> 105'''),
 ('script_variables_by_containment', 'LNG-VARS', one('''count = 10
name = "stack"
def run():
    print(count, name)
    send(this_background(), "show")
    send(cd_button("K"), "show")
    print(count, name)
''', PARTS.replace('<background id="b" name="B">', '<background id="b" name="B"><script>\nname = "bg"\ndef show():\n    global count, name\n    count += 1\n    name += "!"\n    print(count, name)\n</script>').replace('style="checkbox"/>', 'style="checkbox"><script>\nmine = [1]\ndef show():\n    global count\n    mine.append(count)\n    count = len(mine)\n    print(count, name, mine)\n</script></button>')), RUN + RUN, '''> 10 stack
> 11 bg!
> 2 bg! [1, 11]
> 2 stack
> 2 stack
> 3 bg!!
> 3 bg!! [1, 11, 3]
> 3 stack'''),
 ('project_globals', 'LNG-GLOBAL', {'p.xml': P('a', 'b'), 'a.xml': S('''def run():
    global score, words_seen, best, ratio, on
    print(score, words_seen, best, ratio, on)
    score += 5
    words_seen += ["a"]
    best = "me"
    ratio = 0.5
    on = True
    go(stack("T"))
    bump_t()
    print(score, words_seen, best)
'''), 'b.xml': '<stack format="1" name="T"><script>\ndef bump_t():\n    global score, words_seen\n    score *= 2\n    words_seen.append(str(score))\n</script><background id="b"/><card id="q" name="q" background="b"/></stack>'}, RUN, '''> 0 []  0.0 False
> 10 ['a', '10'] me'''),
 ('initialisers_run_in_order', 'LNG-VARS', one('''a = 2
b = a * 3
c = [a, b]
def helper():
    return d + 1
e = len(c) + b
d = 5
def run():
    print(a, b, c, d, e, helper())
'''), RUN, '''> 2 6 [2, 6] 5 8 6'''),
 ('variable_read_before_it_is_set', 'LNG-VARS', one('''def peek():
    return late
early = peek()
late = 1
'''), '', '''! NameError: name 'late' is not defined
!   at p.xml:3 in peek'''),
 ('script_error_ends_event_keeps_changes', 'LNG-LIMIT MSG-ERROR', one('''n = 0
def run():
    global n
    n = 5
    go(card("two"))
    print(1 // (n - 5))
    n = 6
def again():
    print(n, this_card().name)
'''), RUN + '<send target="S" message="again"/>', '''! ZeroDivisionError: integer division or modulo by zero
!   at p.xml:7 in run
> 5 two'''),
 ('uncaught_error_reports', 'MSG-ERROR', one('''class Custom(Exception):
    def __str__(self):
        return "custom text"
class Broken(Exception):
    def __str__(self):
        raise ValueError("inner")
class Thing:
    def boom(self):
        raise Custom("x")
def a():
    raise KeyError("k")
def b():
    Thing().boom()
def c():
    raise Broken("y")
def d():
    x = [1]
    try:
        x[5] = 2
    finally:
        print("fin")
def e():
    assert len("abc") == 4, "length"
'''), ''.join(f'<send target="S" message="{m}"/>' for m in 'abcde'), '''! KeyError: 'k'
!   at p.xml:12 in a
! Custom: custom text
!   at p.xml:10 in Thing.boom
! Broken: <exception str() failed>
!   at p.xml:16 in c
> fin
! IndexError: list assignment index out of range
!   at p.xml:20 in d
! AssertionError: length
!   at p.xml:24 in e'''),
 ('isinstance_of_objects', 'TARO-OBJ SEM-OPT', one('''def mouse_up():
    t = target()
    if isinstance(t, Button):
        print("button", t.label)
    elif isinstance(t, Field):
        print("field", t.text)
    elif isinstance(t, Card):
        print("card", t.name)
    print(isinstance(t, Stack), t == cd_button("K"))
def run():
    chosen: Button | None = None
    print(chosen is None)
    chosen = cd_button("K")
    if chosen:
        print(chosen.name)
    objs = [cd_button("K"), bg_button("Go")]
    print([o.name for o in objs], cd_button("K") in objs)
    x: Card | None = card("two") if len(objs) > 1 else None
    print(x.name if x is not None else "none")
''', PARTS), '<click x="110" y="60"/><click x="200" y="150"/>' + RUN, '''> button K
> False True
> card one
> False False
> True
> K
> ['K', 'Go'] True
> two'''),
 ('engine_message_arguments', 'MSG-ENGINE LOOP-KEY', one('''def key_down(key):
    print("key", key)
    if key != "x":
        forward()
def return_key():
    print("return")
    forward()
def open_field():
    print("open", target().name)
def close_field():
    print("close", target().name, cd_field("own").text)
def exit_field():
    print("exit", target().name)
''', PARTS), '<click x="40" y="60"/><key name="end"/><type>axb</type><key name="return"/><click x="200" y="150"/><click x="40" y="60"/><click x="200" y="150"/>', '''> open own
> key end
> key a
> key x
> key b
> return
> close own mineab\\u{a}
> open own
> exit own'''),
 ('idle_and_mouse_still_down', 'LOOP-TICK MSG-ENGINE', one('''n = 0
def idle():
    global n
    n += 1
def mouse_still_down():
    print("still", target().name, n)
def mouse_up():
    print("up", n)
def mouse_enter():
    print("enter", target().name)
def mouse_leave():
    print("leave", target().name)
def mouse_within():
    print("within", target().name)
''', PARTS), '<tick n="3"/><mouse_down x="110" y="60"/><tick n="2"/><mouse_up x="110" y="60"/><mouse_move x="70" y="10"/>', '''> enter K
> still K 3
> still K 4
> up 5
> leave K
> enter Go
> within Go'''),
 ('deleted_card_handles', 'WORLD-CARD', one('''def run():
    a = card("one")
    b = card("two")
    f = a.field("own")
    remove_card()
    print(this_card().name, b.name)
    for k in range(4):
        try:
            if k == 0:
                print(a.name)
            elif k == 1:
                print(f.text)
            elif k == 2:
                go(a)
            else:
                send(a, "ping")
        except TaroError as e:
            print(e)
def ping():
    print("ping")
''', PARTS), RUN, '''> two two
> the card was deleted
> the field was deleted
> the card was deleted
> the card was deleted'''),
 ('injected_messages', 'MSG-INJECT', one('''def take(i: int, f: float, b: bool, s: str):
    print(i, f, b, repr(s))
def lst(x: list[int]):
    print(x)
def run():
    lst([1])
'''), '<send target="S" message="take"><arg type="int">-3</arg><arg type="float">2.5</arg><arg type="bool">true</arg><arg type="str">h\\u{9}i</arg></send><send target="S" message="take"/><send target="S" message="lst"><arg type="int">1</arg></send><send target="S/c1" message="open_card"/><send target="S/c1" message="nothing"/>', '''> -3 2.5 True 'h\\\\ti'
! bad arguments for take
! bad arguments for lst
! TaroError: no handler for message 'nothing'
!   at engine:0 in send'''),
 ('background_script_and_parts', 'MSG-BG', one('''def ping():
    print("stack ping")
''', '<background id="b" name="B"><script>\ndef ping():\n    print("bg ping", me.name, this_card().name)\n    forward()\n</script><button id="bb" name="Go" rect="0,0,50,20"><script>\ndef mouse_up():\n    ping()\n</script></button></background><card id="c1" name="one" background="b"><script>\ndef ping():\n    print("card one ping")\n    forward()\n</script></card><card id="c2" name="two" background="b"/>'), '<click x="10" y="10"/><key name="right"/><click x="10" y="10"/>', '''> card one ping
> bg ping B one
> stack ping
> bg ping B two
> stack ping'''),
 ('integer_overflow', 'LNG-INT LNG-LIMIT', one("""import math
big = 9223372036854775807
small = -9223372036854775808
def attempt(k: int) -> int:
    if k == 0: return big + 1
    if k == 1: return small - 1
    if k == 2: return big * 2
    if k == 3: return -small
    if k == 4: return abs(small)
    if k == 5: return small // -1
    if k == 6: return 10 ** 19
    if k == 7: return 1 << 63
    if k == 8: return int("9223372036854775808")
    if k == 9: return round(1e19)
    if k == 10: return int(-1e19)
    if k == 11: return sum([big, 1])
    if k == 12: return math.floor(1e300)
    if k == 13: return big + 0
    if k == 14: return small + 0
    if k == 15: return small % -1
    if k == 16: return (-2) ** 63
    if k == 17: return -1 << 63
    return 0
def run():
    for k in range(18):
        try:
            print(k, attempt(k))
        except OverflowError as e:
            print(k, e)
    x = big
    x += 1
"""), RUN, """> 0 integer overflow
> 1 integer overflow
> 2 integer overflow
> 3 integer overflow
> 4 integer overflow
> 5 integer overflow
> 6 integer overflow
> 7 integer overflow
> 8 integer overflow
> 9 integer overflow
> 10 integer overflow
> 11 integer overflow
> 12 integer overflow
> 13 9223372036854775807
> 14 -9223372036854775808
> 15 0
> 16 -9223372036854775808
> 17 -9223372036854775808
! OverflowError: integer overflow
!   at p.xml:32 in run"""),
 ('dict_changed_during_iteration', 'LNG-DICT', one("""def run():
    d = {"a": 1, "b": 2, "c": 3}
    try:
        for k in d:
            del d[k]
            d[k + "x"] = 1
    except RuntimeError as e:
        print(e, d)
    try:
        for k, v in d.items():
            d["new" + k] = v
    except RuntimeError as e:
        print(e)
    for k in d:
        d[k] = 5
    print(d)
"""), RUN, """> dictionary keys changed during iteration {'b': 2, 'c': 3, 'ax': 1}
> dictionary changed size during iteration
> {'b': 5, 'c': 5, 'ax': 5, 'newb': 5}"""),
 ('target_follows_the_event', 'MSG-SEND MSG-TARGET', one("""def who(tag: str):
    print(tag, "me", me.name, me().name, "target", target().name)
class Helper:
    def show(self):
        print("method target", target().name)
def mouse_up():
    who("stack")
    Helper().show()
    _private()
    send(this_card(), "poke", 1)
    who("after send")
    go(card("two"))
    who("after go")
def _private():
    print("private target", target().name)
    who("from private")
def poke(n: int):
    who("poke")
    if n == 1:
        send(this_background(), "poke", 2)
        who("poke again")
def open_card():
    who("open")
start_target = target().name
def run():
    print(start_target)
""", PARTS.replace('style="checkbox"/>', 'style="roundrect"><script>\ndef mouse_up():\n    who("button")\n    local_helper()\n    forward()\ndef local_helper():\n    print("helper me", me.name, "target", target().name)\n    who("deeper")\n</script></button>').replace('<card id="c1" name="one" background="b">', '<card id="c1" name="one" background="b"><script>\ndef mouse_up():\n    who("card")\n    forward()\ndef who(tag: str):\n    print("card who", tag, me.name, target().name)\n    forward()\n</script>')), '<click x="110" y="60"/><send target="S" message="run"/>', """> open me S S target one
> card who button one K
> button me S S target K
> helper me K target K
> card who deeper one K
> deeper me S S target K
> card who card one K
> card me S S target K
> stack me S S target K
> method target K
> private target K
> from private me S S target K
> poke me S S target one
> poke me S S target B
> poke again me S S target one
> after send me S S target K
> open me S S target two
> after go me S S target K
> S"""),
 ('classic_fonts', 'FONT-CLASSIC TARO-OBJ', one("""def run():
    f = cd_field("own")
    print(f.font)
    for n in ["Chicago", "geneva", "NEW YORK", "Times", "helvetica", "Courier", "monaco", "serif"]:
        f.font = n
        print(f.font)
    try:
        f.font = "Arial"
    except TaroError as e:
        print(e, f.font)
""", PARTS.replace('name="own" rect="0,50,80,80"><text>mine', 'name="own" font="new york" rect="0,50,80,80"><text>mine')), RUN, """> New York
> Chicago
> Geneva
> New York
> Times
> Helvetica
> Courier
> Monaco
> serif
> bad font 'Arial' serif"""),
 ('painting_from_scripts', 'PNT-SCRIPT', one("""def run():
    c = this_card()
    c.paint_rect(2, 2, 30, 30, "red")
    c.paint_line(0, 50, 60, 50, "#0000ff", 3)
    c.paint_oval(40, 2, 60, 22, "teal", 4)
    c.paint_round(70, 2, 110, 42, 10, "gold")
    c.paint_poly([(120, 0), (160, 0), (120, 40)], "black")
    c.paint_text(2, 60, "Hi", "black", 30, "Chicago")
    c.paint_text(100, 60, "dflt")
    this_background().paint_fill(5, 5, "navy")
    print(c.paint_pixel(5, 5), c.paint_pixel(31, 31), c.paint_pixel(20, 50), c.paint_pixel(50, 3), c.paint_pixel(50, 12), c.paint_pixel(90, 20), c.paint_pixel(125, 5), this_background().paint_pixel(299, 199))
    c.paint_rect(10, 10, 20, 20, "none")
    print(c.paint_pixel(15, 15), card("two").paint_pixel(5, 5), c.paint_pixel(-1, 5), c.paint_pixel(9999, 0))
    choose("line")
    pen("green", 5)
    drag(0, 100, 60, 100)
    pen("#ff0000", 1, True)
    choose("rect")
    drag(100, 100, 120, 120)
    print(c.paint_pixel(30, 100), c.paint_pixel(30, 102), c.paint_pixel(30, 104), c.paint_pixel(110, 110))
    choose("browse")
    for k in range(7):
        try:
            if k == 0: c.paint_rect(0, 0, 5, 5, "reddish")
            if k == 1: c.paint_line(0, 0, 5, 5, "red", 0)
            if k == 2: c.paint_poly([(1, 2)], "red")
            if k == 3: choose("spray")
            if k == 4: drag(1, 2, 3, 4)
            if k == 5: pen("red", 999)
            if k == 6: c.paint_text(0, 0, "x", "red", 10, "Arial")
        except TaroError as e:
            print(k, e)
    c.paint_clear()
    c.paint_poly([(10.0, 10.0), (20.5, 10.0), (20.5, 20.25), (10.0, 20.25)], "black")
    print(c.paint_pixel(15, 15), c.paint_pixel(20, 15), c.paint_pixel(15, 20), c.paint_pixel(21, 15))
    for bad in [[(0.0, 0.0), (1e9, 0.0), (0.0, 5.0)]]:
        try:
            c.paint_poly(bad, "red")
        except TaroError as e:
            print(e)
    c.paint_clear()
    print(c.paint_pixel(5, 5))
""", PARTS), RUN, """> #ff0000 none #0000ff #008080 none #ffd700 #000000 #000080
> none none none none
> #008000 #008000 none #ff0000
> 0 bad color 'reddish'
> 1 bad line width 0
> 2 a polygon needs at least three points
> 3 there is no tool 'spray'
> 4 choose a paint tool before dragging
> 5 bad line width 999
> 6 bad font 'Arial'
> #000000 #00000080 #00000040 none
> paint position is out of range
> none"""),
 ('scroll_past_the_end', 'TARO-OBJ', one('''def run():
    f = cd_field("F")
    f.scroll = 5000
    print(f.scroll)
def show():
    print(cd_field("F").scroll)
def close_field():
    print(repr(cd_field("F").text))
''', '<background id="b" name="B"/><card id="c1" name="one" background="b"><field id="f" name="F" rect="10,10,150,60" style="scrolling" text_size="16"><text>one\ntwo\nthree\nfour\nfive\nsix</text></field></card><card id="c2" name="two" background="b"/>'), RUN + '<click x="30" y="50"/><type>!</type><send target="S" message="show"/><wheel x="30" y="30" n="-10"/><send target="S" message="show"/><send target="S" message="run"/><wheel x="30" y="30" n="-10"/><send target="S" message="show"/><wheel x="30" y="30" n="99"/><send target="S" message="show"/><click x="250" y="150"/>', '''> 5000
> 84
> 74
> 5000
> 74
> 84
> 'one\\\\ntwo\\\\nthree\\\\nfour\\\\nfive\\\\nsix!\''''),
 ('mouse_position', 'TARO-MOUSE', one('''def say(what: str):
    x, y = mouse_loc()
    print(what, (x, y), click_loc(), mouse(), me.kind)
def open_card(): say("open")
def mouse_down(): say("down")
def mouse_still_down(): say("still")
def mouse_up():
    say("up")
    wait(30)
    say("up, later")
def mouse_enter(): say("enter")
def mouse_within(): say("within")
def mouse_leave(): say("leave")
def idle(): say("idle")
def key_down(key): say("key")
def run():
    at = click_loc()
    print(at[0] + at[1], at == mouse_loc(), [at, mouse_loc()], type_of(at))
    cell = (at[0] // 10, at[1] // 10)
    print("cell", cell)
def type_of(p: tuple[int, int]) -> str:
    a, b = p
    return f"{a}x{b}"
''', PARTS), RUN + '<click x="250" y="150"/><mouse_move x="70" y="10"/><mouse_move x="71" y="11"/><mouse_down x="72" y="12"/><tick/><mouse_move x="200" y="99"/><tick/><mouse_up x="201" y="98"/><key name="left"/><wheel x="5" y="6" n="3"/><send target="S" message="say"><arg type="str">sent</arg></send><tool name="pencil"/><mouse_down x="30" y="31"/><send target="S" message="say"><arg type="str">painting</arg></send><mouse_move x="40" y="41"/><mouse_up x="50" y="51"/><send target="S" message="say"><arg type="str">painted</arg></send><click x="20" y="21"/>' + RUN, '''> open (-1, -1) (-1, -1) up stack
> -2 True [(-1, -1), (-1, -1)] -1x-1
> cell (-1, -1)
> down (250, 150) (250, 150) down stack
> up (250, 150) (250, 150) up stack
> up, later (250, 150) (250, 150) up stack
> enter (70, 10) (250, 150) up stack
> within (70, 10) (250, 150) up stack
> within (71, 11) (250, 150) up stack
> down (72, 12) (72, 12) down stack
> still (72, 12) (72, 12) down stack
> idle (72, 12) (72, 12) down stack
> leave (200, 99) (72, 12) down stack
> still (200, 99) (72, 12) down stack
> idle (200, 99) (72, 12) down stack
> key (201, 98) (72, 12) up stack
> sent (5, 6) (72, 12) up stack
> painting (30, 31) (30, 31) down stack
> painted (50, 51) (30, 31) up stack
> 41 True [(20, 21), (20, 21)] 20x21
> cell (2, 2)'''),
 ('palette_works_while_painting', 'PNT-PALETTE', one('''def mouse_down():
    print("down", target().name)
def mouse_up():
    t = target()
    print("up", t.name, mouse_loc())
    if t.name == "pen": choose("pencil")
    if t.name == "arrow": choose("browse")
    if t.name == "wipe": this_card().paint_clear()
def mouse_enter(): print("enter", target().name)
def mouse_leave(): print("leave", target().name)
def mouse_within(): print("within", target().name)
def show():
    c = this_card()
    print([c.paint_pixel(x, 50) for x in [10, 60, 110, 160, 210]], [cd_button(n).hilite for n in ["pen", "check", "plain"]])
def flip():
    b = cd_button("plain")
    b.palette = not b.palette
    print(b.palette, cd_button("pen").palette)
''', '<background id="b" name="B"/><card id="c1" name="one" background="b"><button id="p" name="pen" rect="0,0,40,20" palette="true"/><button id="a" name="arrow" rect="50,0,90,20" palette="true"/><button id="w" name="wipe" rect="100,0,140,20" palette="true" enabled="false"/><button id="k" name="check" rect="150,0,190,20" style="checkbox" palette="true"/><button id="q" name="plain" rect="200,0,240,20" style="checkbox"/><button id="over" name="over" rect="0,40,299,60" visible="false" palette="true"/></card>'), '<click x="10" y="10"/><mouse_move x="12" y="12"/><mouse_down x="5" y="50"/><mouse_move x="100" y="50"/><mouse_move x="60" y="10"/><mouse_up x="60" y="50"/><send target="S" message="show"/><click x="210" y="10"/><click x="160" y="10"/><click x="110" y="10"/><send target="S" message="show"/><mouse_move x="160" y="12"/><mouse_move x="100" y="100"/><mouse_down x="160" y="10"/><mouse_move x="280" y="190"/><mouse_up x="280" y="190"/><send target="S" message="show"/><send target="S" message="flip"/><click x="210" y="10"/><send target="S" message="show"/><click x="60" y="10"/><click x="210" y="10"/><click x="210" y="50"/><send target="S" message="show"/>', '''> enter pen
> down pen
> up pen (10, 10)
> ['#000000', '#000000', 'none', 'none', 'none'] [False, False, False]
> leave pen
> enter check
> down check
> up check (160, 10)
> leave check
> enter wipe
> ['#000000', '#000000', 'none', 'none', 'none'] [False, True, False]
> leave wipe
> enter check
> leave check
> enter check
> down check
> leave check
> ['#000000', '#000000', 'none', 'none', 'none'] [False, True, False]
> True True
> enter plain
> down plain
> up plain (210, 10)
> ['#000000', '#000000', 'none', 'none', 'none'] [False, True, True]
> leave plain
> enter arrow
> down arrow
> up arrow (60, 10)
> leave arrow
> enter plain
> down plain
> up plain (210, 10)
> leave plain
> down one
> up one (210, 50)
> ['#000000', '#000000', 'none', 'none', 'none'] [False, True, False]'''),
 ('date_and_time', 'TARO-DATE', one("""def run():
    print(today(), clock_time())
    wait(60 * 75)
    print(today(), clock_time())
"""), RUN, """> 2000-01-01 00:00:00
> 2000-01-01 00:01:15"""),
 ('home_is_last', 'MSG-HOME', {'p.xml': P('a', 'h'), 'a.xml': S('''def run():
    print(helper(5))
    go(stack("H"))
    print(helper(6))
    go_back()
def mouse_down():
    forward()
'''), 'h.xml': '<stack format="1" name="H" home="true"><script>\nuses = 0\ndef helper(n: int) -> int:\n    global uses\n    uses += 1\n    return n * 10 + uses\ndef mouse_down():\n    print("home saw", target().name)\n</script><background id="b"/><card id="q" name="q" background="b"/></stack>'}, RUN + '<click x="5" y="5"/>', '''> 51
> 62
> home saw one'''),
]
