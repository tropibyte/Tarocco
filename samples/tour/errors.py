class Refused(Exception):
    pass

def attempt(k: int) -> str:
    try:
        if k == 0:
            return str([1, 2, 3][k + 5])
        elif k == 1:
            return {"a": "b"}["c"]
        elif k == 2:
            return str(1 // (k - 2))
        elif k == 3:
            return str(int("twelve"))
        elif k == 4:
            raise Refused("not today")
        elif k == 5:
            assert k < 5, "k is too large"
        elif k == 6:
            return str(deep(0))
        elif k == 7:
            nobody: Refused | None = None
            return missing(nobody)
        elif k == 8:
            card("nowhere" + str(k))
        elif k == 9:
            d = {1: 1}
            for q in d:
                d[q + 1] = 2
        elif k == 10:
            return str(chr(-1))
        elif k == 11:
            raise NameError("nobody by that name")
    except (IndexError, KeyError) as e:
        return f"LookupError? {isinstance(e, LookupError)} {e!s}"
    except ArithmeticError as e:
        return "arithmetic: " + str(e)
    except Refused as e:
        return "refused " + str(e)
    except AssertionError as e:
        return "assertion: " + str(e)
    except RecursionError:
        return "too deep"
    except RuntimeError as e:
        return "runtime: " + str(e)
    except (TypeError, AttributeError) as e:
        return "none: " + str(e)
    except NameError as e:
        return "name: " + str(e)
    except TaroError as e:
        return "Tarocco: " + str(e)
    except:
        return "something else"
    else:
        return "fine"
    finally:
        print("attempt", k)
    return "unreachable"

def deep(n: int) -> int:
    return deep(n + 1) + 1

def missing(r: Refused | None) -> str:
    return str(len(names(r)))

def names(r: Refused | None) -> list[str]:
    try:
        if r is None:
            raise TypeError("there is nobody")
        return [str(r)]
    except TypeError:
        print("passing it on")
        raise

def demo() -> list[str]:
    return [f"{k}: {attempt(k)}" for k in range(13)]
