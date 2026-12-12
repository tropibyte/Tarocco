# Tarocco

Card stacks, compiled: stacks in XML, scripts in typed Python, one self-contained native binary. No interpreter inside, no GUI toolkit.
The design, the language, how messages work, and the list of steps are in [Architecture.MD](Architecture.MD).

## Use it

```
./play                  # a shelf of stacks in a window: click a picture to open that stack
./play calendar         # one stack
./play my/stack.xml     # your own
```

These are real windows: click the buttons, type into fields. ctrl+Q or the close button ends a stack. `./play --keep addressbook` remembers your changes until next time. The first start builds the compiler, which takes about a minute.

## Build and test

```
./check quick        # build and run the fast suites, about three minutes
./check              # everything, about 45 minutes; writes build/release/report.html
./check soak 10      # random programs and stacks for ten minutes
```

Needs g++, CMake and Ninja. The tests also use clang++, Python 3.12 (with Pillow, numpy, mpmath, sympy, fontTools, freetype-py), xmllint, objdump, strace, bubblewrap, and for the live window Xvfb and xdotool. The Android parts need the Android NDK (found in `~/Uploads`, or `-DTARO_NDK=path`), the SDK's build tools and Java; without the NDK everything else still builds and is checked.

## Compile, run, watch

```
build/release/taroc samples/addressbook/addressbook.xml -o addressbook     # one static binary
build/release/taroview ./addressbook                                       # in a window; ctrl+q quits
```

Headless, from recorded input:

```
mkdir -p frames
./addressbook --input samples/addressbook/input.xml --trace trace.txt --state state.xml --frames frames
```

`trace.txt` holds prints, errors, dialogs and a state hash after every event. `frames` receives one PNG per `<snap>` in the input.
`--save file` and `--load file` keep the state between runs; `--record file` writes what happened as new input.
The reference interpreter takes the same options: `build/release/taroi samples/museum/museum.xml --input ...`

## On Android

```
./apk                                                    # all samples in one app: build/android/tarocco.apk
./apk -o mine.apk -n "My Stack" -i com.me.mine my/stack.xml
adb install -r build/android/tarocco.apk
```

The stacks are compiled to ARM machine code like everywhere else. See section 8.5 of the architecture for what has been tested and how.

## When the engines differ

```
build/release/tarodiff run project.xml input.xml out       # the first difference, located
python3 tests/shrink.py project.xml input.xml out        # the smallest project that still shows it
```

## Samples

| | |
|---|---|
| `addressbook` | people, search, sorting, birthdays, import and export |
| `scientific` | calculator with trigonometry, algebra, calculus, equations and graphs |
| `shelf` | the pictures `./play` starts with |
| `calendar` | months, moon phases, rise and set times of sun and moon for eight cities (London, New York, Los Angeles, Berlin, Tokyo, Sydney, Quito, Tromso) |
| `paintbox` | drawing tools, and cards that paint themselves |
| `life`, `adventure` | a simulation and a small text adventure |
| `tour` | the language, topic by topic |
| `counter`, `contacts`, `calculator` | small ones to read first |
| `museum` | three stacks with Home, and how messages travel |
| `gallery` | every widget and font in three themes |

## Where to look

| | |
|---|---|
| `build/release/report.html` | the success report |
| `build/release/contact-sheet.png` | every approved golden image on one page |
| `build/release/faults.txt` | every planted bug and the test that caught it |
| `build/release/coverage.txt` | line and branch coverage per component |
| `build/release/construct-coverage.txt` | every construct and the samples that use it |
| `spec/features.xml` | every feature, checked to have a passing test |
