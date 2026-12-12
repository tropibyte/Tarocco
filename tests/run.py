"""run.py --build DIR [--quick] [--suites a,b] [--fault NAME] [--soak N]"""
import argparse, sys, time
sys.path.insert(0, __import__('os').path.dirname(__import__('os').path.abspath(__file__)))
from lib import Ctx
import suite_front
SUITES = {'xmlconf': suite_front.xmlconf, 'parseconf': suite_front.parseconf}
for m in ('suite_sem', 'suite_run', 'suite_bin', 'suite_render', 'suite_image', 'suite_apps', 'suite_diff', 'suite_meta', 'suite_arm', 'suite_report'):
    try: SUITES.update(__import__(m).SUITES)
    except ModuleNotFoundError as e:
        if e.name != m: raise
def main():
    a = argparse.ArgumentParser(); a.add_argument('--build', default='build/release'); a.add_argument('--quick', action='store_true'); a.add_argument('--suites', default=''); a.add_argument('--fault'); a.add_argument('--soak', type=int, default=0); a.add_argument('--count', type=int, default=0); a.add_argument('--bless'); o = a.parse_args()
    c = Ctx(o.build, o.quick, o.fault, o.soak); c.count = o.count
    if o.bless: import suite_render; return suite_render.bless(c, o.bless)
    names = o.suites.split(',') if o.suites else [n for n in SUITES if n not in ('faults', 'fuzz', 'coverage', 'soak', 'builds', 'shrink', 'forge', 'report')]
    import suite_arm
    if not o.suites and not suite_arm.ndk(c): names = [n for n in names if n not in suite_arm.SUITES]; print('no Android NDK: the Android suites are left out')
    for n in names:
        if n not in SUITES: print('no suite named', n); return 2
        c.suite = n; t = time.time(); k = len(c.results.get(n, []))
        try: SUITES[n](c)
        except Exception as e:
            import traceback; traceback.print_exc(); c.test('crashed', '', repr(e)); c.results[n][-1] += 'HARNESS'
        r = c.results.get(n, []); print(f'{n}: {len(r)} tests, {sum(x.startswith("FAIL") for x in r)} failed, {time.time() - t:.1f} s', flush=True)
    if not o.fault: c.save()
    return 1 if c.fails else 0
if __name__ == '__main__': sys.exit(main())
