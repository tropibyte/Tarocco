# A small text adventure: type commands into the field. Rooms and things are objects; the map is text.
class CannotDo(Exception):
    pass

class Locked(CannotDo):
    def __init__(self, what: str, need: str):
        super().__init__(f"The {what} is locked. You need the {need}.")
        self.need = need

class Thing:
    def __init__(self, name: str, look: str, weight: int = 1):
        self.name = name
        self.look = look
        self.weight = weight

    def use(self, game: "Game") -> str:
        raise CannotDo(f"You turn the {self.name} around. Nothing happens.")

    def __str__(self) -> str:
        return self.name

    def __eq__(self, other: "Thing") -> bool:
        return self.name == other.name

class Lamp(Thing):
    def __init__(self, name: str, look: str, fuel: int = 12):
        super().__init__(name, look, weight=2)
        self.fuel = fuel
        self.lit = False

    def use(self, game: "Game") -> str:
        if self.fuel == 0:
            raise CannotDo("The lamp is empty.")
        self.lit = not self.lit
        return "The lamp is " + ("lit." if self.lit else "out.")

    def __str__(self) -> str:
        return super().__str__() + (" (lit)" if self.lit else "")

class Food(Thing):
    def use(self, game: "Game") -> str:
        game.strength += 5
        game.bag.remove(self)
        return f"You eat the {self.name}. You feel stronger."

class Key(Thing):
    def use(self, game: "Game") -> str:
        opened = [d for d, k in game.here().locks.items() if k == self.name]
        if not opened:
            return super().use(game)
        for d in opened:
            del game.here().locks[d]
        return "Click. The way " + " and ".join(opened) + " is open."

class Room:
    def __init__(self, title: str, look: str, dark: bool = False):
        self.title = title
        self.look = look
        self.dark = dark
        self.exits: dict[str, str] = {}
        self.locks: dict[str, str] = {}
        self.things: list[Thing] = []
        self.seen = False

class Game:
    def __init__(self):
        self.rooms: dict[str, Room] = {}
        self.bag: list[Thing] = []
        self.place = "gate"
        self.strength = 4
        self.turns = 0
        self.over = False

    def here(self) -> Room:
        return self.rooms[self.place]

    def lamp(self) -> Lamp | None:
        for t in self.bag + self.here().things:
            if isinstance(t, Lamp):
                return t
        return None

    def can_see(self) -> bool:
        l = self.lamp()
        return not self.here().dark or (l is not None and l.lit)

    def find_in(self, where: list[Thing], name: str) -> Thing:
        for t in where:
            if name in t.name.split():
                return t
        raise CannotDo(f"There is no {name} here.")

    def describe(self) -> str:
        r = self.here()
        if not self.can_see():
            return "It is pitch dark."
        s = f"{r.title.title()}. {r.look}"
        if r.things:
            s += " You see: " + ", ".join([str(t) for t in r.things]) + "."
        s += " Ways: " + ", ".join(sorted(r.exits.keys())) + "."
        return s

    def walk(self, way: str) -> str:
        r = self.here()
        if way not in r.exits:
            raise CannotDo("You cannot go that way.")
        if way in r.locks:
            raise Locked("way " + way, r.locks[way])
        self.place = r.exits[way]
        n = self.here()
        first = not n.seen
        n.seen = self.can_see()
        return self.describe() if first else n.title.title() + "."

    def load(self) -> int:
        return sum([t.weight for t in self.bag])

    def take(self, name: str) -> str:
        if not self.can_see():
            raise CannotDo("You grope about in the dark and find nothing.")
        t = self.find_in(self.here().things, name)
        if self.load() + t.weight > self.strength:
            raise CannotDo("That is more than you can carry.")
        self.here().things.remove(t)
        self.bag.insert(0, t)
        return "Taken."

    def drop(self, name: str) -> str:
        t = self.find_in(self.bag, name)
        self.bag.remove(t)
        self.here().things.append(t)
        if self.place == "garden" and name == "crown":
            self.over = True
            return f"You crown the statue. It smiles. You have won in {self.turns} turns."
        return "Dropped."

    def burn(self) -> str:
        l = self.lamp()
        if l is None or not l.lit:
            return ""
        l.fuel -= 1
        if l.fuel == 0:
            l.lit = False
            return " The lamp flickers and goes out."
        return " The lamp burns low." if l.fuel == 3 else ""

WORLD = """gate,the gate,An iron gate in a high wall.,light
hall,great hall,Dust lies on everything.,light
cellar,cellar,Cold and damp.,dark
tower,tower room,The wind sings in the windows.,light
garden,secret garden,A statue stands bare-headed among roses.,light"""
MAP = """gate north hall
hall south gate
hall down cellar
hall up tower
cellar up hall
tower down hall
hall east garden
garden west hall"""
game: Game | None = None
SHORT = {"n": "north", "s": "south", "e": "east", "w": "west", "u": "up", "d": "down"}

def new_game():
    global game
    g = Game()
    for row in lines(WORLD):
        cells = items(row)
        g.rooms[cells[0]] = Room(cells[1], cells[2], dark=cells[3] == "dark")
    for row in lines(MAP):
        a, way, b = words(row)
        g.rooms[a].exits[way] = b
    g.rooms["hall"].locks.update({"east": "rusty key", "up": "silver key"})
    g.rooms["gate"].things.extend([Lamp("brass lamp", "It holds a little oil."), Thing("sign", set_word("Trespassers will be welcomed", 2, "not be"), 99)])
    g.rooms["hall"].things = [Food("apple", "Red and shiny."), Thing("suit of armour", "Empty. Probably.", 30)]
    g.rooms["cellar"].things = [Key("rusty key", "Older than you."), Key("silver key", "Very small.")]
    g.rooms["tower"].things = [Thing("golden crown", "Heavier than it looks.", 4)]
    g.here().seen = True
    game = g
    cd_field("log").text = g.describe()
    show_status()

def say(t: str):
    f = cd_field("log")
    f.text += "\n" + t
    f.scroll = 99999
    print(t)

def show_status():
    g = game
    if g is None:
        return
    bag = ", ".join([str(t) for t in g.bag]) if g.bag else "nothing"
    cd_field("bag").text = f"{g.here().title.capitalize():<14}| turn {g.turns:>3} | load {g.load()}/{g.strength} | {bag}"

def obey(command: str):
    g = game
    if g is None:
        new_game()
        return
    w = words(command.lower())
    if not w:
        return
    say("> " + command)
    if g.over:
        say("It is over. Press New game.")
        return
    g.turns += 1
    try:
        verb = SHORT.get(w[0], w[0])
        noun = w[1] if len(w) > 1 else w[0]
        if verb in list(SHORT.values()):
            reply = g.walk(verb)
        elif verb in ("go", "walk"):
            reply = g.walk(SHORT.get(noun, noun))
        elif verb == "look":
            reply = g.describe() if len(w) == 1 else g.find_in(g.bag + g.here().things, noun).look
        elif verb == "take" and noun == "all":
            got: list[str] = []
            for t in list(g.here().things):
                try:
                    g.take(t.name.split()[-1])
                except CannotDo:
                    continue
                else:
                    got.append(t.name)
            reply = "Taken: " + ", ".join(got) if got else "Nothing you can carry."
        elif verb == "take":
            reply = g.take(noun)
        elif verb == "drop":
            reply = g.drop(noun)
        elif verb in ("use", "light", "eat", "open"):
            reply = g.find_in(g.bag, noun).use(g)
        else:
            raise CannotDo(f"I do not know how to {verb!r}.")
    except Locked as e:
        say(str(e))
        beep()
    except CannotDo as e:
        say(str(e))
    else:
        say(reply + g.burn())
    finally:
        show_status()

def open_card():
    if game is None:
        new_game()

def return_key():
    f = cd_field("command")
    t = f.text
    f.text = ""
    obey(t.strip())

def mouse_up():
    t = target()
    if isinstance(t, Button):
        if t.name == "again":
            new_game()
        else:
            obey(t.name)
