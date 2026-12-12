def down(n):
    return down(n + 1)

def main():
    hits = 0
    for i in range(3):
        try:
            down(0)
        except RecursionError:
            hits += 1
    print(hits)
    raise KeyError("end")
