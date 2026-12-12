class AppError(Exception):
    pass

class CodeError(AppError):
    def __init__(self, code: int, why: str = "because"):
        super().__init__(f"code {code}")
        self.code = code
        self.why = why

class Loud(Exception):
    def __str__(self):
        return "LOUD!"

class Silent(ValueError):
    def __init__(self):
        super().__init__()

def thrower(k: int):
    if k == 0:
        raise ValueError("v")
    if k == 1:
        raise KeyError("k")
    if k == 2:
        raise CodeError(7)
    if k == 3:
        raise AppError()
    if k == 4:
        raise Loud("quiet")
    if k == 5:
        raise Silent
    if k == 6:
        return [1][5]
    if k == 7:
        return 1 // (k - 7)
    if k == 8:
        return {"a": 1}["b"]
    if k == 9:
        raise RuntimeError
    return k

def catch(k: int):
    try:
        print("ok", thrower(k))
    except (IndexError, KeyError) as e:
        print("lookup", e, repr(e))
    except CodeError as e:
        print("code", e.code, e.why, e)
    except AppError as e:
        print("app [" + str(e) + "]", repr(e))
    except ArithmeticError as e:
        print("arith", e)
    except ValueError as e:
        print("value [" + str(e) + "]", repr(e))
    except Exception as e:
        print("other", e)
    else:
        print("else")
    finally:
        print("finally", k)

def fin_return(x: int):
    try:
        if x == 0:
            return "try"
        if x == 1:
            raise ValueError("inner")
        print("body")
    except ValueError:
        return "except"
    finally:
        print("cleanup", x)
    return "end"

def nested():
    try:
        try:
            raise KeyError("inner")
        finally:
            print("f1")
    except KeyError as e:
        print("outer caught", e)
        try:
            raise ValueError("second")
        except ValueError as e2:
            print(e2)
    try:
        try:
            thrower(0)
        except ValueError as e:
            print("re-raising", e)
            raise
    except ValueError as e:
        print("again", e)
    try:
        try:
            thrower(0)
        except KeyError:
            print("no")
    except ValueError:
        print("passed through")

def loop():
    for i in range(5):
        try:
            if i == 1:
                continue
            if i == 3:
                break
            print("i", i)
        finally:
            print("fin", i)
    n = 0
    while n < 5:
        n += 1
        try:
            if n == 2:
                raise ValueError("two")
        except ValueError:
            continue
        finally:
            print("w", n)
    print("done")

def deep(n: int):
    if n == 0:
        raise IndexError("bottom")
    try:
        deep(n - 1)
    finally:
        print("unwind", n)

def swallow():
    try:
        raise ValueError("first")
    except ValueError:
        try:
            raise KeyError("second")
        except KeyError as k:
            return "got " + str(k)

def rethrow_other():
    try:
        try:
            raise ValueError("a")
        except ValueError as e:
            raise RuntimeError("wrapped " + str(e))
    except RuntimeError as e:
        return str(e)

def recurse(n: int) -> int:
    return recurse(n + 1) + 1

def values():
    x = 1
    try:
        x = 2
        thrower(0)
        x = 3
    except ValueError:
        x += 10
    return x

def main():
    for k in range(11):
        catch(k)
    for x in range(3):
        print(fin_return(x))
    nested()
    loop()
    try:
        deep(3)
    except IndexError as e:
        print(e)
    print(swallow(), rethrow_other(), values())
    try:
        recurse(0)
    except RecursionError:
        print("too deep")
    try:
        recurse(0)
    except RuntimeError:
        print("too deep again")
    e = ValueError("kept")
    try:
        raise e
    except ValueError as f:
        print(f is e, f)
    es = [ValueError("1"), KeyError("2"), CodeError(3, why="w")]
    for q in es:
        print(q, repr(q), isinstance(q, LookupError), isinstance(q, CodeError))
    try:
        raise es[2]
    except CodeError as c:
        print(c.why)
    try:
        pass
    except ValueError:
        print("never")
    else:
        print("else ran")
    try:
        print("in")
    finally:
        print("out")
    try:
        int("zz")
    except:
        print("bare")
    raise CodeError(99)
