#!/usr/bin/env python3
# Copyright (c) 2026 SP9TKN, MIT license (see COPYING).
#
# Checks the output of test_wx_calib against an independent float64 reference
# of src/wx_calib.c and writes the test vectors for check_page_math.js.
#   check_wx_calib.py <test output> <vectors.json>
import json, math, sys

NRF_SUCCESS, NOT_SUPPORTED, INVALID_LENGTH, INVALID_DATA = 0, 6, 9, 11
EN, DEW, HEAT = 1, 2, 4

TAB4 = [(-15.00, -3.50, 2.00, 0.50), (0.00, -4.20, 1.00, 0.40), (12.50, -5.10, 0.00, 0.30), (30.00, -6.80, -1.50, 0.10)]
TABLES = {'tab4': TAB4, 'single': [TAB4[1]], 'empty': []}

EXPECT_SET = {'dew': (0, 1), 'invalid_keeps_old': (INVALID_DATA, 1), 'plain': (0, 1), 'single': (0, 1),
              'disabled': (0, 0), 'empty': (0, 0), 'heat': (0, 1), 'heat_dyn': (0, 1)}
EXPECT_CHECK = {'ok': 0, 'ok_padded3': 0, 'too_long': INVALID_LENGTH, 'too_short': INVALID_LENGTH,
                'header_only_short': INVALID_LENGTH, 'bad_version': NOT_SUPPORTED, 'max16': 0,
                'too_many17': INVALID_DATA, 'equal_t': INVALID_DATA, 'dt_too_big': INVALID_DATA,
                't_too_cold': INVALID_DATA, 'dp_too_big': INVALID_DATA, 'limits_ok': 0}


def interp(tab, col, t):
    if t <= tab[0][0]:
        return tab[0][col]
    for i in range(1, len(tab)):
        if t <= tab[i][0]:
            f = (t - tab[i - 1][0]) / (tab[i][0] - tab[i - 1][0])
            return tab[i - 1][col] + f * (tab[i][col] - tab[i - 1][col])
    return tab[-1][col]


def magnus(t):
    return 17.62 * t / (243.12 + t)


def correct(tab, flags, level, tr, hr, pr):
    if not (flags & EN) or not tab:
        return tr, hr, pr
    k = min(1.0, max(0.0, level)) if flags & HEAT else 1.0
    t = tr + k * interp(tab, 1, tr)
    h = hr * math.exp(magnus(tr) - magnus(t)) if flags & DEW else hr
    h = min(100.0, max(0.0, h + k * interp(tab, 2, tr)))
    return t, h, pr + interp(tab, 3, tr)


class Heating:
    """Replay of the warm-up events of test_wx_calib.c."""
    def __init__(self):
        self.heating, self.l0, self.t0, self.tau = False, 0.0, 0, 20

    def level(self, now):
        target = 1.0 if self.heating else 0.0
        return target + (self.l0 - target) * math.exp(-max(0, now - self.t0) / ((self.tau or 20) * 60000.0))

    def set_heating(self, on, now):
        if on != self.heating:
            self.l0, self.t0, self.heating = self.level(now), now, on

    def set_tau(self, tau, now):
        if self.heating or self.l0 != 0.0:
            self.l0, self.t0 = self.level(now), now
        self.tau = tau


m = Heating()
exp = {'cold_start': m.level(0)}
m.set_heating(True, 1000)
exp['on_0'] = m.level(1000)
exp['on_1tau'] = m.level(1000 + 1200000)
exp['on_3tau'] = m.level(1000 + 3600000)
m.set_heating(True, 2000000)
exp['on_repeat_3tau'] = m.level(1000 + 3600000)
m.set_heating(False, 1000 + 2400000)
exp['off_0'] = m.level(1000 + 2400000)
exp['off_1tau'] = m.level(1000 + 3600000)
exp['before_anchor'] = m.level(500)
m.set_tau(10, 1000 + 3600000)
exp['tau10_at_change'] = m.level(1000 + 3600000)
exp['tau10_plus_10min'] = m.level(1000 + 3600000 + 600000)
m.set_heating(True, 10000000)
m.set_tau(0, 10000000)
exp['tau0_at_change'] = m.level(10000000)
exp['tau0_plus_20min'] = m.level(10000000 + 1200000)

fails, n, maxerr, vectors, seen = 0, 0, 0.0, [], set()
for line in open(sys.argv[1]):
    r = json.loads(line)
    if 'case' in r:
        e = correct(TABLES[r['table']], r['flags'], r['level'], r['t_raw'], r['rh_raw'], r['p_raw'])
        err = max(abs(a - b) for a, b in zip(e, (r['t'], r['rh'], r['p'])))
        maxerr, n = max(maxerr, err), n + 1
        vectors.append({'table': r['table'], 'flags': r['flags'], 'level': r['level'], 't_raw': r['t_raw'],
                        'rh_raw': r['rh_raw'], 'p_raw': r['p_raw'], 't': e[0], 'rh': e[1], 'p': e[2]})
        if err > 2e-3:
            fails += 1
            print('FAIL', r, 'reference', e)
    elif 'set' in r:
        seen.add('set:' + r['set'])
        if (r['code'], r['active']) != EXPECT_SET[r['set']]:
            fails += 1
            print('FAIL set', r, 'expected', EXPECT_SET[r['set']])
    elif 'check' in r:
        seen.add('check:' + r['check'])
        if r['code'] != EXPECT_CHECK[r['check']]:
            fails += 1
            print('FAIL check', r, 'expected', EXPECT_CHECK[r['check']])
    elif 'dyn' in r:
        seen.add('dyn:' + r['dyn'])
        if abs(exp[r['dyn']] - r['level']) > 2e-6:
            fails += 1
            print('FAIL warm-up', r, 'expected', exp[r['dyn']])
    elif 'same' in r:
        seen.add('same')
        if not r['ok']:
            fails += 1
            print('FAIL', r)

expected = {'set:' + k for k in EXPECT_SET} | {'check:' + k for k in EXPECT_CHECK} | {'dyn:' + k for k in exp} | {'same'}
if expected - seen:
    fails += 1
    print('FAIL missing results:', sorted(expected - seen))

json.dump({'tables': {k: [list(r) for r in v] for k, v in TABLES.items()}, 'vectors': vectors}, open(sys.argv[2], 'w'))
print(f'check_wx_calib: {n} corrections (max difference C float32 vs float64: {maxerr:.1e}), '
      f'{len(EXPECT_CHECK)} validations, {len(exp)} warm-up levels, {fails} failed')
sys.exit(1 if fails else 0)
