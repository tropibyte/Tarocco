# Tarocco: architecture and plan

Status: **every step of the plan is built and tested**, including paint (6), saved images, record and replay (7), the live window (8) and Android (9). One thing is still to be seen: the Android app has run in an emulator of our own and against a stand-in for the phone, but not yet on a real one. Section 11 marks every step; section 14 records your decisions and the choices made while building.

Contents:
1 Goal · 2 Rules · 3 System overview · 4 Stack format · 5 Script language · 6 Message path ·
7 Compiler · 8 Runtime · 9 Renderer · 10 Testing · 11 Steps · 12 What was measured · 13 Risks · 14 Decisions

---

## 1. Goal

A stack of cards, described in XML with typed-Python scripts, is compiled ahead of time into **one static native binary** with no interpreter inside. A software renderer draws cards into a pixel buffer.

**Success means all three hold, automatically:**

| ID | Criterion |
|---|---|
| OK-1 | For every sample stack and recorded input, the reference interpreter and the compiled binary give byte-identical output. |
| OK-2 | They also reach byte-identical final state, and an identical state hash after every event. |
| OK-3 | Every golden image matches pixel for pixel, from both engines. |

`build/release/report.html`, written by `./check`, shows all three with links to the compared files.

**Not needed for success:** paint layer, image save and replay, live window (all built since), Android.

## 2. Rules that shape everything

| ID | Rule | How it is enforced |
|---|---|---|
| R1 | Compiler, runtime, renderer and interpreter are C++20. Stacks are XML. Nothing third-party ships in them except the statically linked C and C++ standard libraries. | Test scans source extensions and the link map. |
| R2 | Output binaries contain no interpreter, script parser or script text. (They do contain the small XML reader, for recorded input only.) String literals of the program are data and do appear. | Binary audit (section 10.6). |
| R3 | **Agree or trap.** A program the compiler accepts either behaves exactly as CPython would, or stops the event with a defined script error. It never silently differs. Applies to the plain language; Tarocco vocabulary and messages have no CPython meaning and are specified here instead. Documented exceptions are in section 5.4. | CPython oracle, tests only. |
| R4 | Determinism. No wall clock, locale, environment, address or hash order reaches a script or a pixel. Time and randomness are part of the state. | Runs repeated under varied environment, ASLR and CPU features must match. |
| R5 | Rendering is integer-only. Antialiasing uses 16×16 samples per pixel, so it is exact. | The renderer and text libraries must contain no floating-point instructions (objdump test). |
| R6 | Every feature has an ID and at least one automated test. Untested features fail the build. | Traceability gate (section 10.1). |
| R7 | Every test must be able to fail. Each component has at least one planted fault the suite must catch. | Fault-injection suite (section 10.5). |
| R8 | Everything runs headless from one command, `./check`. | It is the only entry point. |

## 3. System overview

```
 stack.xml ──► XML parser ──► stack loader ──► Stack model ─────────────┐
                                   │ script text                        │
                                   ▼                                    │
                          lexer ► parser ► AST                          │
                                   │                                    │
                    name + message resolution                           │
                                   │                                    │
                       type inference (accept/reject)                   │
                    ┌──────────────┴──────────────┐                     │
                    ▼                             ▼                     ▼
       taroi: reference interpreter       typed IR ► x86-64 ► ELF writer ◄─ initial state
       walks the AST, dynamically                         │
       typed, ignores inferred types                      ▼
                    │                      one static binary:
                    │                      prelinked runtime + your code + your stack
                    ▼                             ▼
            World (object state) ── renderer ── pixel buffer ── PNG
                    │                             │
                    └── trace, state dump, hashes, frames ──► tarodiff compares
```

**Programs**

| Name | Purpose |
|---|---|
| `taroc` | Compiler: `taroc project.xml -o app`, with `--target=android-arm64` or `android-x64` for Android. Also `--check` and `--dump=c14n,tokens,ast,types,path,ir,asm,canonical,scripts,reserved,encoder`. |
| `taroi` | Reference interpreter. Same options as a compiled binary, plus `--check-types`. |
| `app` | A compiled project: `app --input events.xml --trace t --state s --frames dir --scale 2 --max-steps n --max-heap n --state-dir dir --date d --load i --save i --images dir --save-each --record r --live --gc-stress`. |
| `./play` | Opens stacks in windows you can click and type in: the shelf, a sample by name, or any stack of yours. |
| `./apk` | Packs stacks into an Android app (section 8.5). |
| `taroarm` | Tests only: a 64-bit ARM processor in software. |
| `taroview` | Live window for a binary or a project, over plain X11 (section 8.4). |
| `tarodiff` | Runs both engines, or compares two runs, and reports the first difference: trace line and event, state line with the object and attribute, frame with the pixel. |
| `tarogen` | Seeded generator of random programs, stacks, pictures and inputs. |
| `tarofuzz` | Fuzzers for every reader, the front end and the code generator. |
| `tarotest` | Unit tests (our own small framework). |
| `tarotrace` | Traceability gate: features against tests. |
| `taroimg`, `taronum` | Image comparison and contact sheet; number routines for the CPython suite. |
| `tarofont` | Build-time converter from TrueType outlines to the compact font format. |

**Folders**

```
Tarocco/
  Architecture.MD  README.md  check  CMakeLists.txt
  spec/features.xml   every feature and the session that delivers it
  src/base    UTF-8, hashing, diagnostics, numbers, deterministic maths
  src/xml     XML reader and canonical writer
  src/text    fonts, the font-name table, metrics, fallback, line layout
  src/raster  pixel buffer, paths, flood fill, PNG
  src/world   live object state, navigation, editing, painting, recorded input, state dump, saved state
  src/stack   stack and project loader, validator, canonical form
  src/lang    lexer, parser, resolver, type inference
  src/interp  reference interpreter
  src/ir      typed IR, lowering, verifier
  src/x64     instruction encoder and code generator
  src/a64     the same for 64-bit ARM
  src/elf     ELF reader and writer
  src/rt      runtime linked into output binaries: heap, collector, strings, lists, dicts, dispatch
  src/render  buttons, fields, cards, layers
  src/app     command line, event loop, saved images, recording and live mode, shared by both engines
  tools/      the programs above
  tests/      unit, conf (CPython), suites, golden images
  android/    the app around a stack (Java), and a stand-in for Android to test it with
  samples/    thirteen sample projects with recorded input
  assets/     font files with their licences
```

**Dependency rule, checked by a test:** `rt`, `raster`, `world`, `app` and `render` may not include `lang`, `ir`, `x64`, `elf`, `stack` or `interp`. `interp` may not include `ir`, `x64`, `rt` or the inferred types. (`--check-types` is a separate observer in `taroi` that compares values with types from outside.)

### What the two engines share

Comparing two engines proves nothing about code both use. Each shared part therefore has its own independent check.

| Part | Shared? | Independent check |
|---|---|---|
| XML parser | yes | `xmllint` accept/reject, expat's canonical output |
| Script parser | yes | CPython's `ast` module on the same source |
| Type inference | accept/reject only | Interpreter run with `--check-types`: every runtime value must match its inferred type |
| Arithmetic, strings, containers | **no**, written twice | Differential test, plus CPython |
| Message dispatch | **no**: live name lookup against compiled tables | Differential test, plus hand-written path traces |
| World (object state) | yes | Hand-written expected state, property tests |
| Renderer | yes | Slow per-pixel reference rasteriser, hand-drawn ASCII goldens |

Number parsing, number formatting and the elementary functions live in `base` and are also shared. They are checked directly: against CPython for every format, and against 200-bit arithmetic for the functions.

## 4. Stack format (XML)

```xml
<stack format="1" name="Counter" width="480" height="300" theme="light">
  <script><![CDATA[
    total: int = 0

    def bump(by):
        global total
        total += by
        bg_field("count").text = str(total)
  ]]></script>

  <background id="b1" name="main">
    <field id="f1" name="count" rect="24,64,160,108" text_size="26" align="right" lock_text="true"/>
    <button id="u1" name="Next" rect="356,244,456,280" style="default">
      <script><![CDATA[
        def mouse_up():
            go_next()
      ]]></script>
    </button>
  </background>

  <card id="c1" name="one" background="b1">
    <fieldtext field="f1">0</fieldtext>
    <button id="u2" name="Add" rect="24,124,124,160" label="Add 1" style="shadow">
      <script><![CDATA[
        def mouse_up():
            bump(1)
      ]]></script>
    </button>
  </card>
  <card id="c2" name="two" background="b1" fill="#e8f0ff"/>
</stack>
```

A **project** joins several stacks into one binary. One stack may be marked `home="true"`:

```xml
<project format="1" name="Museum" start="Lobby">
  <stack src="lobby.xml"/>
  <stack src="dinosaurs.xml"/>
  <stack src="home.xml"/>
</project>
```

- **Objects:** `stack` ⊃ `background`*, `card`+. Backgrounds and cards hold `button` and `field` parts; document order is z-order.
- **Pictures:** `<image id="leaf" src="leaf.png"/>` in a stack embeds a picture that scripts can paint; `<paint src="meadow.png"/>` in a card or background is its paint layer at the start. PNG, read at compile time, transparency kept.
- **Identity:** every object has a unique `id`. Names may repeat; lookup takes the first in z-order.
- **Background fields** hold separate text per card unless `shared="true"`.
- **Rects** are `left,top,right,bottom`, integers, right and bottom exclusive.
- **Looks:** any size up to 8192×8192, themes `light`, `dark` and `classic`, and per object `fill color border radius border_width font text_size text_style align`. Colors are names, `#rgb`, `#rrggbb`, `#rrggbbaa`, `auto` (theme) or `none`.
- **Button styles:** transparent, opaque, rectangle, roundrect, shadow, default, link, checkbox, radio. **Field styles:** transparent, opaque, rectangle, roundrect, shadow, scrolling.
- **Scripts** are inline, or `<script src="file.py"/>`, read at compile time only. Common indentation is removed as `textwrap.dedent` does; tabs in indentation are an error.
- **Parser:** our own, UTF-8 only. No DTD, no external entities, no custom entities, which removes whole classes of attack. Limits on depth and size are fixed and tested.
- **Validation:** unknown elements or attributes are errors with file, line and column. Nothing is ignored silently.
- **Known XML traps, each with a test:**
  - `a[b[i]]>0` contains `]]>` and ends CDATA early. The diagnostic says so and suggests a space or `src=`.
  - XML turns line breaks in attributes into spaces, so multi-line text is only allowed as element content.
  - CRLF becomes LF.
  - Control characters cannot appear in XML 1.0 even when escaped, so state dumps use our own escape for them.
- **Canonical form:** one fixed attribute order, spacing and escaping. Load → write → load is the identity, and state dumps use the same writer.

**Font names.** One table, `src/text/fonts.def`, maps every name a stack may use to a bundled font. Names match without regard to case; the spelling in the table is what scripts read back.

| Name | Drawn with | Name | Drawn with |
|---|---|---|---|
| `sans` | Carlito | `New York`, `Times` | Caladea |
| `serif` | Caladea | `Courier`, `Monaco` | DejaVu Sans Mono |
| `mono` | DejaVu Sans Mono | `Geneva`, `Helvetica` | Carlito |
| | | `Chicago` | Carlito Bold |

**Missing characters** are looked for in the chosen font, then sans, mono, serif, in the same style; if none has the character, a hollow box is drawn. Layout, clicking and drawing use the same choice, so a caret never lands inside a fallback character. Tested against the font files themselves, character by character.

## 5. Script language: a typed Python subset

Every accepted script is syntactically valid Python 3.12.

### 5.1 In version 1

| Area | Included |
|---|---|
| Types | `int` (64-bit), `float`, `bool`, `str`, `list[T]`, `dict[K,V]` (K is `int` or `str`), `tuple[...]`, `T | None`, classes, object types `Stack Background Card Button Field Object` |
| Classes | single inheritance, `__init__`, virtual methods, `super()`, class-level constants, `__str__ __repr__ __eq__ __lt__ __le__ __gt__ __ge__ __len__ __contains__ __getitem__ __setitem__ __add__ __sub__ __mul__ __truediv__ __floordiv__ __mod__ __neg__` |
| Exceptions | `try/except/else/finally`, `raise`, re-raise, `except (A, B) as e`, own exception classes, Python's built-in hierarchy plus `TaroError` |
| Statements | assignment, tuple unpacking, augmented assignment, `if/elif/else`, `while`, `for`, `break`, `continue`, `return`, `pass`, `global`, `assert`, `del`, `def` and `class` at script level, `import math` |
| Expressions | arithmetic, bit operations, chained comparison, `and/or/not`, conditional, indexing, slices with step, `in`, `is`, calls with keywords and defaults, literals, list and dict comprehensions, f-strings with format specifications |
| Builtins | `print len str repr int float bool abs min max sum round sorted reversed enumerate range zip any all ord chr divmod isinstance list dict`, string, list and dict methods, the `math` functions |
| Annotations | optional; needed only where inference has no evidence |

A handler whose name starts with `_` is private to its script and takes no part in the message path.

### 5.2 Left out of version 1, rejected with a clear message

Lambdas, nested functions, generators and generator expressions, decorators, `with`, `match`, `async`, sets, `*args/**kwargs`, default values on message handlers, multiple inheritance, `loop ... else`, slice assignment, imports other than `math`, changing a variable's type.

`eval`, `exec` and any `do` command that runs text as script are out permanently: they would need an interpreter in the binary.

### 5.2b Reserved words

There is exactly one list of words that already mean something, `src/lang/reserved.def`, which the checker, the interpreter and the tests all read (`taroc --dump=reserved` prints it). What it forbids depends on who can see the name:

| Words | Inside one handler (variables, parameters, loop, comprehension and exception variables) | What other scripts can see (script variables, globals, handlers, classes) |
|---|---|---|
| Python's keywords; `Stack Background Card Button Field Object` | reserved | reserved |
| everything else: `lines items card random len list me target KeyError` ... | **free, as in Python** | reserved |

So `lines = text.splitlines()` is fine. As in Python, the word then means the variable in that whole handler, and calling it there is an error that says so, at compile time instead of Python's `UnboundLocalError`:

```
card.py:4:9: error R001: 'Card' is reserved (an object type) and cannot be the name of a variable
card.py:7:13: error C005: 'lines' is a variable in this whole handler, so lines(...) cannot be called here
```

Script variables, handlers and classes stay reserved because they are visible along the containment: a stack with a handler called `card` would change what `card("x")` means in every script below it. Attributes and methods (`self.items`, `def find(self)`) are always free, because they are only reached through an object.

There is one test per word: every place a name can stand is tried, and for the free words a program that uses the word in every such place must print what CPython prints, in every engine.

### 5.3 Static rules

- One type per variable per handler. A name must be assigned on every path before use.
- `T | None` is narrowed by `is None`, `is not None`, truth tests, `isinstance` and early returns. Attributes and script variables lose their narrowing at any call. Using an attribute or index on a value that is None at run time raises the same error as CPython.
- **No silent int-to-float conversion on assignment.** `x: float = 1` is rejected, because Python would keep the int and print `1`. Mixed arithmetic such as `1 + 0.5` is fine.
- `bool` is not an int in arithmetic. Comparing unrelated types is rejected.
- `int ** int` needs a non-negative literal exponent, since Python's result type depends on the value.
- Evaluation order is left to right, as in Python.
- A class whose objects are printed needs `__repr__` or `__str__`: CPython would print an address.
- `__eq__` must be introduced in the base class of a hierarchy; ordering methods only in classes without one. This keeps Python's reflected-operator rules out of the way.

### 5.4 Numbers, text and errors

| Topic | Rule |
|---|---|
| Int overflow | Script error. Never wraps. (Python would grow the number.) |
| `//` and `%` | Python's floor rules, not C++'s. |
| int / int | Correctly rounded as in Python. Converting both to double first is **wrong** in about a third of large cases (section 12). |
| Float to text | Shortest round-trip digits in Python's layout. |
| `sin exp log pow` ... | Our own implementations, not libm, which gives CPU-dependent results (section 12). **Documented exception to R3:** may differ from CPython in the last digits. `sqrt` is exact. |
| `str` | Unicode code points, stored UTF-8, with an ASCII fast path. `upper/lower` on non-ASCII text is a script error in version 1. |
| Dict order | Insertion order. |
| Recursion | 900 calls, then `RecursionError`, same in both engines. |
| Runaway loops | A step budget per event (20 million by default), counted at loop back-edges and handler entry in both engines. Cannot be caught. |
| Heap exhaustion | A budget per event (1 GiB by default) from one size formula: joined and repeated text, list and dict growth, new objects, consumed iterables, printed text. Never real memory or collector timing, which would differ between engines. Cannot be caught. |
| Script error | Ends the current event. Changes already made stay. Error, object, handler and line go to the trace. The next event runs normally. |

Overflow, depth, step and heap limits are the other documented exceptions to R3: they stop where CPython would carry on. So are: text methods on non-ASCII letters, `int()`/`float()` on non-ASCII digits, sorting NaN, and a dict changed during iteration (always an error here).

### 5.5 Tarocco vocabulary, first cut

- **Objects:** `me` (or `me()`), `target()`, `this_card()`, `this_stack()`, `card("x")`, `background("x")`, `cd_button`, `bg_button`, `cd_field`, `bg_field`. Literal names are checked at compile time, so a typo is a compile error.
- **Properties:** `.name .text .visible .rect .hilite .enabled .style`, typed per object.
- **Navigation:** `go(card)`, `go_next()`, `go_prev()`, `go_first()`, `go_last()`, `go_back()`.
- **Text chunks:** `words(t)`, `lines(t)`, `items(t)` return `list[str]`; `set_word`, `set_line`, `set_item` return changed text. 0-based like Python.
- **Messages:** `send(obj, "name", args...)` with a literal message name, and `forward()`.
- **Cards:** `make_card()`, `remove_card()`, `find(text)`, `card("x")`, `card_at(i)`, `stack("x").card("y")`, `card("x").field("y")`. (`new_card` and `delete_card` are the messages these send.)
- **Dialogs:** `answer(...)`, `ask(...)` take replies from the recorded input.
- **Time and chance:** `ticks()`, `wait(n)`, `beep()`, `random(n)` (0 to n-1), `today()` (`2026-03-14`), `clock_time()` (`09:26:53`), all from virtual state. The recorded input sets the date: `<input format="1" date="2026-03-14T09:26:53">`; without it, it is 2000-01-01. Ticks move it on.
- **The mouse:** `mouse_loc()` is the position of the event being handled, or of the last mouse event before it; `click_loc()` is where the button was last pressed; both are `(x, y)` in card units, `(-1, -1)` before the first one. `mouse()` is `"down"` or `"up"`. They come from the recorded events and are part of the saved state, never from a live pointer, so replay gives the same answers. A handler sees no events while it runs: `while mouse() == "down"` would never end. Use `mouse_still_down`, which is sent on every tick while the button is held.
- **Painting:** on a card or background: `paint_line paint_rect paint_round paint_oval paint_poly paint_text paint_fill paint_clear paint_image paint_pixel`. Color `none` erases. `choose(tool)`, `pen(color, width, filled)` and `drag(x0, y0, x1, y1)` use the same tools as a person.

### 5.6 Variables

Handler variables are local. A variable assigned at script level belongs to that script's object, is part of saved state, and is visible to scripts further down the containment: own script, then background, stack and Home.

`global x` in a handler means the script variable `x` when one is visible by containment. Otherwise it is a **project-wide global**: one variable per name for the whole project, empty at first (`0`, `""`, `False`, `[]`, `{}`), usable in any handler that declares it.

## 6. Message path

```
 button/field ──► card ──► background ──► stack ──► [current card, background, stack] ──► Home ──► engine
                                                     only after navigation
```

Rules (each has its own feature ID and tests; the path suite checks all 640 combinations of start object, handler placement and navigation):

1. A message goes to its target first. The first handler found runs, and the message **stops** there.
2. `forward()` passes the same message and arguments to the next object, and **ends the current handler**. `finally` blocks still run.
3. A button or field on a **background** passes to the **current card** if that card uses the background, then the background, then the stack.
4. Calling `bump(1)` looks for `bump` starting at `me` and walks the same path. A handler in the same script is simply the first one found, so ordinary function calls and messages are one mechanism.
5. `me` is the object whose script is running. `target()` is the object that first received the original event, and **stays so** while handlers call each other or `forward()`. Only an explicit `send(obj, "name")` starts a new message with a new target; when it returns, the old target is back.
6. **Dynamic path:** when the current card is no longer the one the message started from, the current card, its background and its stack follow the static path. No object is visited twice.
7. The **Home** stack comes last, before the engine.
8. Engine messages with no handler are ignored. A user message with no handler on its path is a script error, and one with no handler **anywhere** is a compile error.
9. `go` sends its messages immediately: `exit_field`/`close_field`, `close_card`, then `close_background` and `close_stack` if they change, the switch, `open_stack`, `open_background`, `open_card`. If a handler navigates elsewhere, the rest is abandoned.
10. Engine default for `key_down`, `return_key` and `tab_key` happens only if the message reaches the engine, so a handler that does not `forward()` swallows the key.

**Typing across the path.** All handlers of one message name in a stack must share one parameter and return signature. That is what makes a dynamic send safe without runtime type checks.

**Compiling it.** Scripts cannot change at run time, so:

- Each script gets a table: message number → code address or none.
- If the first handler is provable, the call is direct (`taroc --dump=path` shows which).
- Otherwise a short runtime walk over at most eight tables finds it.

### 6.1 How one message is handled, step by step

Someone clicks the button "Add" on card "one". What happens:

1. **The event loop** (shared by both engines) takes the click, finds the topmost visible, enabled part under it, and sends `mouse_down`, then `mouse_up`, to that object. A message is four things: a name, its arguments, the object it **starts** at, and the **target** it reports.
2. **The path** is computed from the live objects: Add → card "one" → its background → the stack → Home. It is never stored, so hiding, making or removing objects cannot leave a stale path.
3. **The walk.** At each object the runtime asks "does this script have a handler for this message?" The first one that has runs; nothing further along hears the message.
4. **In the handler**, `me` is the object whose script this is; `target()` is Add. Three things can happen next:

| The handler does | Path starts at | `target()` becomes | Result |
|---|---|---|---|
| `bump(1)` | `me`, the caller's object | unchanged | the value `bump` returns |
| `send(obj, "bump", 1)` | `obj` | `obj`, until `send` returns | the value `bump` returns |
| `forward()` | the object after `me` on the same path | unchanged | the handler ends; its result is what the later handler returns |

5. **At the end of the path** is the engine: it performs the default (typing a key, moving the focus), or ignores an engine message, or raises "no handler" for a message of yours.
6. **Errors.** An uncaught error ends the whole event, wherever it happened. The trace names the object, handler and line. Changes already made stay.

In the compiled program, each script with handlers has a small table, message number → code address. A call whose first handler can only be one place is a direct machine call (`taroc --dump=path` lists which). All others walk at most eight tables. No names are compared at run time, and nothing about types is checked: that was settled at compile time, by the rule that all handlers of a message share a signature. The interpreter instead looks names up in the live objects, and the two must agree on every event.

### 6.2 What would different signatures for one message cost?

Today, `bump(n: int)` in one script and `bump(a: str, b: str)` in another is a compile error that shows both places. `_private` functions and methods of classes are already free of the rule.

The rule exists because the receiver is usually unknown until run time. `send(target(), "bump", 1)` may land anywhere, the current card changes while the program runs, and `forward()` hands the same arguments on. With one signature, one check at compile time makes every send safe.

| Option | Benefit | Cost | Drawback |
|---|---|---|---|
| **A. One signature per name** (now) | Every send checked before the program runs; no run-time checks; errors show both places; simplest code in both engines | built | Two unrelated scripts cannot use the same name differently |
| **B. Overload by number of arguments** (`bump/1` and `bump/2` are different messages) | Common helper names can be reused; still fully static | small: naming, messages, tests | A send silently skips a nearer handler with another number of arguments. A forgotten argument is then "wrong handler", not an error |
| **C. One signature per group of scripts that can reach each other** | Independent stacks stop constraining each other | medium: a reachability analysis that must understand `go`, Home and the dynamic path | One new `send`, or a handler in Home, can merge two groups and cause an error far away |
| **D. Forgiving style: missing arguments are `None`, extra ones dropped** | Closest to classic card-stack scripting; very forgiving | medium: adapters per handler; all parameters become optional | Every parameter needs a `None` check; mistakes go quiet |
| **E. Checked at run time** | Complete freedom, as in Python | large: arguments carry their types, a check at every entry, a second calling convention, in both engines and all tests; slower sends | Type errors move from compile time to the user's screen. A `send`'s result type is unknown, so it must be annotated or tested |

Recommendation: keep A. If it pinches in practice, C is the natural next step for projects of several stacks and B for libraries; both stay static. E gives up the main benefit of typed scripts.

### 6.3 Engine messages

**Engine messages, version 1:** `open_stack close_stack open_background close_background open_card close_card new_card delete_card mouse_down mouse_still_down mouse_up mouse_enter mouse_within mouse_leave key_down return_key tab_key open_field close_field exit_field idle`.

## 7. Compiler

1. **Lex and parse** → AST with exact source positions.
2. **Resolve** names, object references, message names and script variables.
3. **Infer types.** Whole-project and monomorphic. Every variable, parameter, result, attribute and element type is a cell; passes repeat until no cell grows, joining types (`None` with `T`, subclasses to their common base) and unifying element types. Message signatures join all handlers and all sends. Anything left unknown is an error that names the spot to annotate.
4. **Check definite assignment**, return paths and reachability of `forward()`.
5. **Lower** to a typed IR: basic blocks, three-address code, explicit checks for overflow, bounds, steps and depth. An IR verifier runs after every pass, always on.
6. **Generate x86-64.** First version puts every value in a stack slot, with no register allocation and no optimisation. Correct first; speed is not a success criterion.
7. **Two processors.** The same IR is turned into x86-64 or 64-bit ARM code by two generators with the same plan. On ARM an overflow of `+` and `-` is read from the flags, that of `*` from the upper half of the product; comparisons with NaN need other condition codes than those for integers; plain `char` is signed and multiply-add is never fused, so that results are the same bits as on x86-64.
8. **Link.** `taroc` carries a prelinked static runtime with reserved empty segments. It appends the generated code and data, points those segments at them, drops symbols, and writes the file. No assembler, linker or C++ compiler is needed to compile a stack.

**Why direct machine code instead of emitting C++ (confirmed):**

| | Direct x86-64 (chosen) | Emit C++, call g++ |
|---|---|---|
| Compile one small stack | ~10 ms for the link step (measured) | 0.65 s at -O0, 2.9 s at -O2 (measured) |
| Random tests in 10 minutes (estimate) | tens of thousands | hundreds to a few thousand |
| Tools needed by users | none | a full C++ toolchain |
| Risk of miscompiling | ours, so heavy differential testing | low |
| Android | needed an ARM64 generator (built) | NDK compiles it |

The IR is target-neutral, so a C++ or ARM64 generator can be added later behind the same interface.

## 8. Runtime

- **Static, fixed-address ELF**, about 3.2 MB of which 1.6 MB are fonts, compiled without C++ exceptions or RTTI.
- **Memory:** mark-sweep collector, precise. Every reference in generated code lives in a known stack slot. Collection happens only at loop back-edges and handler entry, so C++ helpers can use plain pointers, except those that call back into script, which root their arguments. `--gc-stress` collects at every chance.
- **Exceptions:** `try` records the stack position; raising restores it and jumps to the landing block. Every value lives in memory, so nothing is lost. Rule: a helper owns nothing that needs cleanup when it can raise. Tested by a run of 12,000 errors under a memory cap.
- **World:** objects, properties, script variables, current card, history, focus, clock, RNG state.
- **Event loop:** take event → advance virtual clock → dispatch → run to completion → hash state → optionally render.
- **Recorded input** is XML: clock ticks, mouse, keys, dialog replies, snapshot requests, and message injection for tests. It is needed from session 2 on. The later replay phase adds recording and restoring, not a new format.
- **Output** has three parts, all compared: the *trace* (prints, dialogs, beeps, script errors), the *state* (canonical XML plus a hash per event), and the *frames*.

### 8.1 Paint

Each card and each background may have a paint layer, a transparent picture the size of the card. Tools (`pencil brush eraser line rect round oval bucket`) work from recorded events, from live use and from scripts, through one piece of code. While a tool other than `browse` is chosen, the mouse paints and sends no messages; keys still do. Layers are part of the state: their pixels are hashed after every event.

**Palettes.** A button with `palette="true"` (or `.palette = True`) belongs to a palette: it answers clicks whatever tool is chosen, as a floating tool palette does, and nothing is painted on it. Everything else on the card is painted on. A stroke that has begun goes on under a palette.

### 8.2 Saved image

`--save f` writes the whole state at the end, `--save-each --images dir` after every event, `<save name="x"/>` at a point in the recorded input. `--load f` continues from there. An image holds the format version, the hash of the program, the world, every script variable (shared and cyclic data included) and a SHA-256 of it all. It can only be taken between events, since a running handler's native stack cannot be saved.

Images from the interpreter and from the binary are byte-identical, and each loads in the other. A wrong program, another version, any single damaged byte or a truncated file is refused with exit code 5. A checksum is not a signature, so an image forged on purpose is also checked for consistency object by object: it is refused or it runs, but it cannot crash the program (tested with 1,000 forgeries under sanitizers).

### 8.3 Record and replay

`--record f` writes every event and every reply that was used, with the starting date, as ordinary input. Replaying it gives the same hash after every event, from the start or from a saved image, in either engine. Recording a replay gives the same file. A date given together with an image (`--date`, or in the recorded input) moves the clock of the image to that date; without one it goes on where it was saved.

### 8.4 Live window

`--live` turns a binary into a server on standard input and output: one event per line in (`<click x="5" y="9"/>`), and out `FRAME w h` with pixels, `NOTE` for prints and errors, `ASK`/`ANSWER` for dialogs, `FOCUS 1` or `0` when typing begins or ends, `READY` when the next event may come. `taroview app` or `taroview project.xml` is the window: our own X11 client over the socket, no toolkit and no Xlib, so the compiled binary stays free of windowing code. It draws dialogs, sends ticks, starts the clock at the real date, and quits with ctrl+q. Every live session can be recorded and replayed headless. Tested with a virtual screen, real key and mouse events and screenshots.

`./play` wraps this: it builds if needed, compiles, and opens the window. Without a name it shows the **shelf**, itself a stack: it prints `open calendar` when a picture is clicked, and `./play` opens that stack.

### 8.5 Android

```
stack.xml ──► taroc --target=android-arm64 ──► one static ARM program ─┐
                                                                     ├─► ./apk ──► app.apk
android/src (Java, 4 small classes) ──► touch, keyboard, dialogs ────┘
```

- **The stack stays one native program with no interpreter inside.** It is the same runtime, compiled by the Android NDK against Android's C library, plus generated ARM code. Memory pages of 16 KB, which recent phones use, are respected. `android-x64` is the same for the Android emulator and Chromebooks.
- **The app around it** starts the program and speaks the live protocol of 8.4 with it. A touch is `mouse_down`, `mouse_move`, `mouse_up`; two fingers scroll; the keyboard appears when the stack reports `FOCUS 1`; dialogs are Android's. It asks for no permissions and knows nothing about buttons or fields. This part is Java, because that is what Android starts; the compiler, runtime and renderer stay C++.
- **Leaving the app** saves an image (8.2), and coming back goes on from it. An image of an older version of the stack is refused by its program hash, and the stack starts afresh.
- **`./apk`** makes an installable file from one or several stacks without a network: `aapt2`, `javac`, `d8`, `zipalign`, `apksigner`. It signs with a debug key; a store needs your own (`TARO_KEYSTORE`).

How it is tested without a phone:

| Part | Check |
|---|---|
| ARM instructions we emit | all forms read back by LLVM's disassembler |
| `taroarm`, our ARM emulator | names every instruction of a 200,000-instruction program as LLVM does; stops at anything it does not know; our C++ unit tests, compiled for ARM by the NDK, pass in it |
| ARM code generator and runtime | language, card features, path, samples, random programs and replay suites, in the emulator, against the interpreter: same traces, states, frames. Images are byte-identical on Linux, ARM and x86-64 |
| Android x86-64 programs | the same suites, run directly |
| The Java part | the real classes, on a stand-in for Android, with real Android x86-64 programs as stacks: what is shown equals a headless run |
| The package | contents, alignment, signature, permissions, and no call newer than Android 8 (API 26) |

Not covered: a real phone, its graphics, its keyboards, and speed.

## 9. Renderer

- 32-bit pixel buffer, integer maths only, any card size, `--scale 1..4` for high-density output.
- **Paths:** nonzero winding, 16×16 samples per pixel. A fast scanline version and a slow "test every sample" version must agree exactly; over 100,000 random shapes they do.
- **Layers, back to front:** card fill, background paint, background parts, card paint, card parts, the shape being dragged.
- **Fonts:** vector outlines compiled in as a subset: Carlito (sans), Caladea (serif), DejaVu Sans Mono. All have open licences, kept next to the files. Chicago and Geneva belong to Apple and are not used. Classic names are mapped by a table and missing characters fall back (section 4).
- **Text:** layout is one pure function used by drawing, clicking and editing. Word wrap, alignment, styles, scrolling, caret and selection.
- **Parts:** every button and field style in every state, hover, pressed, focus ring, three themes.
- **PNG:** our own writer and reader, checked against Pillow. Comparison is on decoded pixels.
- Rendering never changes state: hashing before and after a render must match.

## 10. Testing

One command, `./check`, builds everything and runs every suite (about 45 minutes) and writes the success report. `./check quick` takes about three minutes, `./check SUITE...` runs named suites, and `./check soak <minutes>` (or `soak 50000x`, a number of tests) runs random tests. Two differing engines can be cut down to a few lines with `python3 tests/shrink.py project.xml input.xml out`.

### 10.1 Traceability gate
`spec/features.xml` lists every feature with an ID and the session that delivers it. Each test names the IDs it covers. `tarotrace` fails if a delivered feature has no passing test, a test names an unknown ID, or a test is skipped.

### 10.2 Suites

| Suite | Checks | Oracle |
|---|---|---|
| unit | each library, including rendering and the back end | hand-written values, published vectors, reference rasteriser |
| xmlconf | XML parser, valid, invalid and mutated documents | `xmllint` and expat |
| parseconf | tokens, syntax trees with positions, dedent | CPython `tokenize`, `ast`, `textwrap` |
| reject | every diagnostic code: exact line and column | hand-written; a meta test fails if a code has no case |
| reserved | one test per reserved word, the one list | generated from the list |
| infer | inferred types, static handler resolution | hand-written |
| pyconf | language behaviour, error messages, error lines; all engines, also under GC stress | CPython |
| num | numbers, formatting, elementary functions | CPython, mpmath |
| path | who gets each message, 640 combinations | a model written from section 6 |
| taro | Card features: objects, navigation, cards, chunks, dialogs, globals | hand-written traces |
| limits | step, memory and depth limits strike at the same step | interpreter against binary |
| samples | sample projects: trace, state, hashes, frames | each other, recorded traces |
| random, soak | random programs and random stacks with input | CPython, and interpreter against binary |
| encode | every instruction form and register | `objdump` |
| audit | no interpreter in the binary | section 10.6 |
| determinism | environment, ASLR, CPU features, folder; reproducible output | identical bytes |
| cli, deps | options and exit codes; layering rules | hand-written |
| golden | frames pixel for pixel, workflow, PNG | approved PNGs, Pillow |
| fonts | advances, outlines, coverage, ASCII glyphs | fontTools, FreeType |
| purity | renderer has no floating point and no outside world | `objdump`, `nm` |
| image | save and load at many events of every sample and of random stacks, in all engine pairs; refusal | the run that was not interrupted |
| replay | recordings of every sample | the original run |
| live, window | live protocol; a real window on a virtual screen | headless frames and traces |
| scientific | arithmetic, algebra, calculus, equations, factoring | sympy |
| calendar | sun and moon, rise and set, phases, dates, clock changes (section 10.7) | gravity, JPL moments, Meeus, `datetime`, `zoneinfo` |
| addressbook | 160 random operations, lists, dates, checking of entries | a model in Python, `csv`, `datetime` |
| life | every generation; the cell under every click and drag | numpy, a model in Python |
| play | `./play` on a virtual screen: shelf, clicks, keeping changes | headless frames |
| arm | ARM instructions, emulator, our C++ and numbers on ARM | LLVM, x86-64 results confirmed by CPython |
| armlang, android | the other suites with the Android targets | the interpreter |
| shell | the Android app on a stand-in for the phone | headless frames |
| apk | the packed app | Android's own tools, its API table |
| corpus | the samples use all 484 constructs of the language and the formats | extracted from sources and corpora |
| differ | differences planted in trace, state and pixels are found and located | planted |
| generator | random code uses all 484 constructs, compiles, is reproducible | measured |
| shrink | seven planted bugs found by random code shrink to under 20 lines | planted |
| forge | edited images with a fresh checksum never crash | sanitizers |
| report | OK-1, OK-2, OK-3 on one page | planted differences turn it |
| trace | the gate, the unit framework and the differential harness can fail | planted failures |
| builds | g++ debug, clang++, ASan+UBSan; same results from both compilers | identical bytes |
| fuzz | every reader, the whole front end and code generator, under sanitizers | no crash |
| coverage | lines per component | threshold 90% |
| faults | every planted bug is caught | section 10.5 |

**Component by component**

| Component | Suites that test it |
|---|---|
| `base` | unit, num, determinism, fuzz |
| `xml` | unit, xmlconf, reject, fuzz |
| `text` | unit, fonts, golden, purity |
| `raster` | unit (reference rasteriser), golden, purity, fuzz |
| `world`, `app` | unit, taro, path, samples, random, determinism, image, replay, live, forge |
| `stack` | parseconf, reject, samples |
| `lang` | parseconf, reject, infer, pyconf, fuzz, `--check-types` in every run |
| `interp` | pyconf, taro, path, limits, random |
| `ir` | unit (verifier), pyconf, random, fuzz |
| `x64`, `elf` | encode, audit, determinism, pyconf |
| `a64` | arm, armlang, android |
| `rt` | pyconf, taro, path, limits, random, all under GC stress |
| `render` | unit (reference rasteriser), golden, fonts, purity |
| tools and `./check` | cli, trace, differ, window, shrink, generator, report |
| all of the above | coverage, faults, builds |

### 10.3 Differential testing
The harness compares trace (with a hash of the state after every event), final state and every frame, and reports the first line that differs. `tarogen` makes random programs and stacks from a seed. `tarodiff` locates a difference down to the object and attribute or the pixel, and the shrinker removes events, stacks, parts, statements and parts of expressions for as long as the difference stays. Both are tested with planted bugs.

### 10.4 Golden images
Tests never update goldens. `./check bless <name>` does, one at a time, and records a checksum. On failure: expected, actual and difference PNGs, plus the coordinates of the first wrong pixel. Because a golden only proves "unchanged", a new one is accepted only with a human look, and basic shapes and glyphs also have hand-typed ASCII-art expectations.

### 10.5 Fault injection
Fault builds contain 73 planted bugs, one switched on at a time by the `TARO_FAULT` variable: swapped operands, `//` truncating, the path skipping the background, a glyph one pixel off, a GC root missed. The suites must fail for every one of them, and pass with none. `build/release/faults.txt` lists which test caught what.

### 10.6 "No interpreter inside" audit
1. Static ELF: no `PT_INTERP`, no dynamic section, no segment both writable and executable.
2. No object file from `lang`, `interp`, `ir`, `x64` or `elf` in the runtime's link map.
3. Unique marker words in script comments, docstrings, parameter and local names must not appear in the binary.
4. Runs in an empty filesystem with no network (`bwrap`).
5. System calls stay on an allow-list: no `execve` after start, no executable `mmap` or `mprotect`.
   Each check is also run on a deliberately bad program, which it must reject.
6. Changing one operator in a script changes bytes in the code segment, not only in data.

### 10.7 The calendar: cities and accuracy

| City | Latitude, longitude | Clock |
|---|---|---|
| London | 51.5074, -0.1278 | UTC, EU summer time |
| New York | 40.7128, -74.0060 | UTC-5, US summer time |
| Los Angeles | 34.0522, -118.2437 | UTC-8, US summer time |
| Berlin | 52.5200, 13.4050 | UTC+1, EU summer time |
| Tokyo | 35.6762, 139.6503 | UTC+9 |
| Sydney | -33.8688, 151.2093 | UTC+10, Australian summer time |
| Quito | -0.1807, -78.4678 | UTC-5 |
| Tromso | 69.6492, 18.9553 | UTC+1, EU summer time |

They cover both hemispheres, the equator, both sides of the date line and, with Tromso, midnight sun and polar night. Today's summer-time rules are applied to all years. The list is at the top of `samples/calendar/calendar.py`.

**What the times are compared with.** No almanac can be reached from the build machine, so the reference is physics: `tests/astro/gravity.py` moves the sun, the earth, the moon and five planets by Newton's law and computes every rise and set from that orbit, with the convention almanacs use (upper edge at the horizon, 34' of refraction). Absolute positions are pinned by eight moments of 2018 known to the second from NASA's JPL ephemeris DE421. Differences, all rise and set times of 2026 (about 10,900):

| | Largest, seven cities | Mean | Same minute shown | Tromso: largest, mean, same minute |
|---|---|---|---|---|
| Sunrise, sunset | 0.12 s | 0.03 s | 99.7 % or more | 2.5 s, 0.1 s, 100 % |
| Moonrise, moonset | 1.2 s | 0.2 s | 99.4 % or more | 16 s, 0.9 s, 98.7 % |
| New, full, quarter moon | 11 s | 4 s | about 93 % | |

- A different minute can only appear when the moment falls within that difference of a half minute. Two printed almanacs differ in the same way.
- Times are rounded to the nearest minute, as almanacs do, and belong to the local day their rounded minute falls in. Days when the clocks change are handled to the minute.
- In Tromso the sun or moon can graze the horizon for many minutes. There the real air matters far more than the calculation.
- Taking the observer on the flattened earth and the sun's true radius would shift times by up to 4 seconds (Tromso: 80 on grazing days). Almanacs do not do that, so neither does the calendar.
- `tests/astro/almanac.txt` takes printed times. Every line must match to the minute.

## 11. Steps

Each step ends with its test green under `./check`, its features in `features.xml`, and its planted faults caught. ✔ marks finished steps.

### Session 1: XML stack format and script parser

| Step | Build | Automated acceptance |
|---|---|---|
| ✔ 1.1 | Repository, CMake, warnings as errors, debug / release / ASan+UBSan / coverage builds, git | `./check` passes from a clean clone with g++, and the code compiles with clang++ |
| ✔ 1.2 | Test framework, `features.xml`, `tarotrace`, fault-switch mechanism | Framework's own tests, including that a failing test, an uncovered feature and a skipped test each fail the run |
| ✔ 1.3 | Base: diagnostics with line and column, stable hash, UTF-8 | Unit tests; hash against published vectors; every malformed UTF-8 class |
| ✔ 1.4 | XML reader | Agrees with `xmllint` on a corpus within our subset; each limit and rejected construct has a case |
| ✔ 1.5 | Canonical XML writer | Load → write → load identity on 10,000 generated documents |
| ✔ 1.6 | Stack model, loader, validator | One reject test per validation rule; section 4's example loads |
| ✔ 1.7 | Script extraction: CDATA, dedent, `src=` | Dedent matches Python's `textwrap`; positions map back to the XML line; `]]>` trap diagnosed |
| ✔ 1.8 | Lexer | Token dumps match Python's `tokenize` on the subset |
| ✔ 1.9 | Parser and AST, `--dump=ast` | Dump matches CPython's `ast` on all accepted scripts |
| ✔ 1.10 | Rejection of everything in section 5.2 | One case per construct with exact message and position |
| ✔ 1.11 | Fuzzers for XML and scripts | 1 million inputs each, sanitizers clean, fixed seeds |
| ✔ 1.12 | Three sample stacks, including section 4's | All parse; canonical form checked in |

**Gate 1:** any stack file is either loaded into a checked model or refused with an exact position. **Reached.** 

### Session 2: type inference and message path

The reference interpreter belongs here: without it, message-path behaviour could not be run or tested until session 3.

| Step | Build | Automated acceptance |
|---|---|---|
| ✔ 2.1 | Name, object and message resolver | Dump tests; typo in an object name is a compile error |
| ✔ 2.2 | Type inference: expressions, statements, containers | Infer suite; reject suite |
| ✔ 2.3 | Message signatures across all handlers and sends | Mismatch reports both places |
| ✔ 2.4 | Definite assignment and return checks | Accept and reject tables |
| ✔ 2.5 | World, object properties, state dump and hash | Dump round trip; hash changes for every single-property change |
| ✔ 2.6 | Recorded-input format and event loop, virtual clock, RNG | Unit tests; same input twice gives the same hashes |
| ✔ 2.7 | Interpreter: pure language | python-conf suite against CPython |
| ✔ 2.8 | Interpreter: objects, navigation, cards, text chunks | Hand-written expected states |
| ✔ 2.9 | Message path, `forward`, `send`, `target`, engine messages | Path suite: every rule in section 6, every start object, every handler placement (2^4 combinations) |
| ✔ 2.10 | Hit testing by rectangle and z-order, mouse and key events | Click-grid test over overlapping parts |
| ✔ 2.11 | Script errors, step, depth and heap limits | One case each, state after error checked |
| ✔ 2.12 | `--check-types` soundness mode | On for every interpreter test |
| ✔ 2.13 | `tarogen` first version (pure language) | 10,000 programs: accepted, sound, agree with CPython or trap |

**Gate 2:** sample stacks run in the interpreter from recorded input, with fixed traces and state. **Reached.** 

### Session 3: code generation to a standalone binary

| Step | Build | Automated acceptance |
|---|---|---|
| ✔ 3.1 | Typed IR, printer, verifier | Verifier rejects a table of malformed IR |
| ✔ 3.2 | Lowering AST → IR | IR dump tests, verifier always on |
| ✔ 3.3 | x86-64 encoder | Every form and register agrees with `objdump` |
| ✔ 3.4 | Runtime template with reserved segments, ELF writer | Hello-world binary runs in an empty filesystem; output byte-reproducible |
| ✔ 3.5 | Integers, floats, bools, control flow | python-conf on binaries |
| ✔ 3.6 | Own maths functions | Accuracy bounds against high-precision values; same bits with CPU features off |
| ✔ 3.7 | Heap, collector, strings, lists, dicts, tuples | python-conf and gc-stress |
| ✔ 3.8 | Handlers, dispatch tables, direct and walked sends, `forward` | Path suite on binaries |
| ✔ 3.9 | Objects, navigation, dialogs, script variables | Session 2's expected states on binaries |
| ✔ 3.10 | Errors with script line, all limits | Same trace as the interpreter |
| ✔ 3.11 | Initial state embedded in the binary | First state dump equals interpreter's |
| ✔ 3.12 | No-interpreter audit | Section 10.6, all six checks; a deliberately bad binary fails each |

**Gate 3:** every session 2 test passes on compiled binaries, with no change to expected results. **Reached.** Spec texts live in this file instead of separate files.

### Session 4: software renderer

| Step | Build | Automated acceptance |
|---|---|---|
| ✔ 4.1 | Pixel buffer, clip, PNG read and write | Round trip; files open in an independent decoder |
| ✔ 4.2 | Primitives and the slow reference rasteriser | 100,000 random shapes match; ASCII goldens |
| ✔ 4.3 | Outline fonts, our own converter | ASCII goldens of glyphs; advances and outlines equal fontTools; coverage close to FreeType |
| ✔ 4.4 | Text layout | Table tests; properties: nothing lost, nothing wider than the field |
| ✔ 4.5 | Click-to-character, caret, selection, typing, focus | Layout inverse test: every character's box maps back to it |
| ✔ 4.6 | Buttons, all styles × states | Golden for each combination |
| ✔ 4.7 | Fields, all styles, scrolling, alignment | Golden for each combination |
| ✔ 4.8 | Card compositing, visibility, z-order | Goldens; render twice is identical; render changes no state |
| ✔ 4.9 | Frames from recorded input in both engines | Frame hashes equal |
| ✔ 4.10 | Contact sheet (one page of all goldens for review) | Generated by `./check`, complete against the golden list |
| ✔ 4.11 | Renderer purity | objdump: no float arithmetic instructions; no system calls |

**Gate 4:** both engines produce the same frames, and goldens are reviewed and blessed. **Reached.** Changed on your request: colour, any size, antialiased vector fonts instead of black-and-white bitmaps; the golden set covers three themes.

### Session 5: differential and golden tests

| Step | Build | Automated acceptance |
|---|---|---|
| ✔ 5.1 | `tarodiff` with first-difference report | Self-test with planted differences in trace, state and pixels |
| ✔ 5.2 | `tarogen` full: stacks, parts, messages, navigation, inputs | Each language and path feature appears in generated code (measured) |
| ✔ 5.3 | Automatic shrinking | Planted bug shrinks to under 20 lines |
| ✔ 5.4 | At least ten sample stacks covering every feature (twelve now) | Every construct of language, stack format and input format is used by a sample (measured) |
| ✔ 5.5 | Golden workflow: bless, checksums, difference images | A one-pixel change fails and is located |
| ✔ 5.6 | Determinism suite | Environment, ASLR, CPU features, working folder, g++ and clang++ builds all agree |
| ✔ 5.7 | Full fault run | Every planted fault caught; list of which suite caught it |
| ✔ 5.8 | Soak | 50,000 random programs, zero differences |
| ✔ 5.9 | Success report | One generated page with OK-1, OK-2 and OK-3, each linked to evidence |

**Gate 5: project success**, section 1. **Reached**, see `build/release/report.html`.

### Later phases

| Step | Build | Automated acceptance |
|---|---|---|
| ✔ 6.1 | Paint layer per background and card, paint tools as events | Raster and golden suites |
| ✔ 6.2 | Paint from scripts, and embedded images | Differential suite |
| ✔ 7.1 | Image save: canonical state, version, program hash, checksum. Only between events, since a handler's native stack cannot be saved | Save → load → same hash after every event of every sample |
| ✔ 7.2 | Image rejection: wrong program, version, damage | Each single-byte corruption refused |
| ✔ 7.3 | Record and replay, including from a saved image | Hash chain equals the original run; image from one engine loads in the other |
| ✔ 8.1 | Optional live window | Injected events give the same frames as headless |
| ✔ 8.2 | `mouse_loc()`, `click_loc()`, `mouse()` from recorded events | Hand-written traces; replay; the Life sample against a model |
| ✔ 8.3 | Palettes that work while painting | Hand-written traces; the Paintbox sample |
| ✔ 8.4 | `./play` and the shelf | Real clicks on a virtual screen |
| ✔ 9.1 | Android: ARM64 generator, shell app | Same sample traces, states and frames on an emulator (our own, `taroarm`) |
| ✔ 9.2 | `./apk` | Package checked with Android's tools |
| open 9.3 | On a real phone | Yours to try: `adb install -r build/android/tarocco.apk` |

## 12. What was measured for this plan

Throwaway experiments on this machine (Ubuntu 24.04, g++ 13.3, clang 18, x86-64, 4 cores). Deleted afterwards; steps 3.4, 3.6 and 1.7 rebuild the useful ones as tests.

| Question | Result | Effect on plan |
|---|---|---|
| Can code be appended to a prelinked static binary with no linker? | Yes. Generated code called the runtime, read its own data, 845 KB, byte-identical twice, link step 9 ms | Section 7 design |
| Does it run with nothing else present? | Yes, in an empty filesystem with no network | Audit check 4 |
| Cost of the emit-C++ alternative, 60 small functions, static | 0.65 s at -O0, 2.9 s at -O2 | Direct code generation |
| Is static libm the same on all CPUs? | **No.** Same binary, CPU features masked: different results | Own maths functions |
| Can compilers fuse multiply-add on their own? | Yes with `-march=haswell`; no with `-ffp-contract=off` | Flag fixed in build |
| Is int/int via doubles good enough? | **No.** 33,524 of 100,000 large random cases differ from CPython | Own division routine |
| Does Python code break CDATA? | **Yes**, `a[b[i]]>0` | Section 4 diagnostics |
| Are sanitizers available? | g++ ASan, UBSan, TSan yes. **clang has none here, no libFuzzer or MSan**, and valgrind is missing | Own fuzzers under g++ sanitizers |
| Which C++ version? | C++20. clang 18 here cannot use `std::expected`; `<print>` is missing | Rule R1 |
| Free fonts? | X11 misc-fixed, marked public domain, present | Font fallback |
| Can Android be tested here? | Not with Google's tools: there was no NDK at first, and there is still no emulator image, ARM hardware or QEMU | You attached the NDK; the ARM processor is our own emulator |

Measured after building, on the same machine:

| What | Result |
|---|---|
| Random programs and stacks, all engines (and CPython for programs) compared | 23,200 programs and 6,960 stacks on this build, 3,248 of them also on 64-bit ARM; 50,180 on the build before. No difference |
| Constructs of the language and the formats | 484, all used by the samples and by the generator |
| Success criteria | 16 recorded runs of 13 samples: 1,535 trace lines, 614 states, 110 golden images, all identical |
| Mutated inputs under sanitizers | 1,000,000 each for XML and scripts, 166,000 through the whole compiler, 1,000 forged images, no crash |
| Line coverage | 97% to 100% in every component; branch coverage 72% (interpreter) to 98% |
| Planted bugs | 73 of 73 caught |
| Planted bugs found by random code and shrunk | from 162 to 1,289 lines down to 3 to 10 |
| Compiling the Museum project (3 stacks) to a binary | about 20 ms |
| Rise and set times in seven cities against gravity | sun within 0.12 seconds, moon within 1.2 seconds |
| Our C++ unit tests on 64-bit ARM, in the emulator | 87 of 87, 75 billion instructions |

## 13. Risks

| Risk | Response |
|---|---|
| Own code generator has bugs | Simplest possible code first, differential tests, encoder checked by `objdump`, planted faults |
| Both engines share a mistake | Independent check for every shared part (section 3) |
| Inference errors are hard to understand | Reject suite fixes the wording; every error shows both conflicting places |
| Collector bugs hide | `--gc-stress` over everything; precise slots only |
| Session 2 is the largest | It ends at 2.12; 2.13 may move to session 5 without blocking session 3 |
| Language grows without end | Additions need a feature ID, a reject-to-accept test change, and both engines |
| Golden images approved without looking | Contact sheet, ASCII goldens, reference rasteriser |
| Unclear classic behaviour | No original to compare with here, so section 6 is our specification, and your decisions go into it |

## 14. Decisions

| ID | Question | Decision |
|---|---|---|
| Q1 | Code generation and target | Direct x86-64 machine code, Linux only in version 1 |
| Q2 | Look | Modern: colour, any size, antialiased, themes. Classic look kept as a theme |
| Q3 | Python, `xmllint`, `objdump` in tests | Yes, tests only |
| Q4 | Dynamic message path | Yes |
| Q5 | `forward()` ends the handler | Yes |
| Q6 | Integers | 64-bit, stop on overflow |
| Q7 | Classes, exceptions, comprehensions, `None` | All included. You named classes and exceptions; `None` and comprehensions came along because classes are hard to use without them |
| Q8 | Text chunks | 0-based |
| Q9 | Several stacks and Home | Yes, one binary per project |
| Q10 | Changes kept between runs | Only through saved images (`--save`, `--load`) |
| Q11 | Samples | You asked for an address book, a scientific calculator and a calendar with moon and sun; twelve samples now |
| Q12 | Live window | Built: `taroview` |
| Q13 | Saved image | Data file |
| Q14 | Script variables | By containment, plus project-wide globals |
| Q15 | After a script error | Changes are kept |
| Q16 | Fonts | Bundled fonts stay; a table maps the classic names, with a tested fallback for missing characters |
| Q17 | Reserved words | Python's keywords and the script type names are reserved; built-in names may be reused inside a handler as Python allows. One list, one error naming the clash, one test per word |
| Q18 | Different signatures for one message | Not in version 1; costs and options in section 6.2 |
| Q19 | `target()` | Stays the object that first received the event; only `send` changes it. `me()` is the object whose script is running |
| Q20 | Mouse position | As in classic card stacks, but always that of the recorded event being handled |
| Q21 | Clicks while a paint tool is chosen | They paint; palette buttons still answer |
| Q22 | Calculator in degrees | Derivatives keep the factor pi/180 |
| Q23 | Android | Built with the NDK you attached |

Choices made while building, easy to change now:

| Choice | Reason |
|---|---|
| Open-licence fonts (Carlito, Caladea, DejaVu Sans Mono) instead of fonts we draw | A modern look needs scalable outlines |
| All handlers of one message share one signature across the project | Makes dynamic sends safe without run-time type checks; private `_functions` and methods are free |
| A deleted card is removed after `close_card` and before the next `open_card` | New card sees the new count |
| Clicking outside a focused field closes it | As in classic card stacks |
| Built-in names stay reserved for script variables, globals, handlers and classes | Other scripts see those names; see section 5.2b |
| `scroll` keeps the value a script gives it, but drawing and clicking stop at the end of the text | As with the mouse wheel |
| The scientific calculator in degrees differentiates in degrees (`d/dx sin(x) = pi/180 cos(x)`) | It is what the slope on its screen is |
