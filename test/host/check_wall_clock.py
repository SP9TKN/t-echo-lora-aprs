#!/usr/bin/env python3
# Copyright (c) 2026 SP9TKN, MIT license (see COPYING).
#
# Checks the output of test_wall_clock against the IANA time zone database.
#   check_wall_clock.py <test output>
# Needs time zone data: present on Linux; on Windows: pip install tzdata
import sys
from datetime import datetime, timezone, timedelta

try:
    from zoneinfo import ZoneInfo
    ZONES = {  # zone in the test -> (IANA zone, label standard time, label summer time)
        'CET-EU': (ZoneInfo('Europe/Warsaw'), 'CET', 'CEST'),
        'EET-EU': (ZoneInfo('Europe/Helsinki'), 'EET', 'EEST'),
        'UTC-EU': (ZoneInfo('Europe/London'), 'UTC', 'UTC+1'),
    }
except Exception as e:
    sys.exit(f'no time zone data ({e}); on Windows: pip install tzdata')

FIXED = {'UTC+1': 60, 'UTC+2': 120, 'UTC': 0, 'UTC+5:30': 330, 'UTC-3:30': -210, 'UTC-12': -720, 'UTC+14': 840, 'EARLY': -300}
EXPECT_F = {'60,1': 'CET/CEST', '120,1': 'EET/EEST', '0,0': 'UTC', '60,0': 'UTC+1', '120,0': 'UTC+2', '330,0': 'UTC+5:30',
            '-210,0': 'UTC-3:30', '0,1': 'UTC DST', '-300,1': 'UTC-5 DST', '840,0': 'UTC+14', '-720,0': 'UTC-12', '45,0': 'UTC+0:45'}
EXPECT_V = {'enc_-210': '1,-210,0', 'enc_60_eu': '1,60,1', 'len3': '0,60,1', 'len5': '0,60,1', 'off841': '0,60,1',
            'off-721': '0,60,1', 'off840': '1,840,0', 'off-720': '1,-720,0', 'rule2': '0,-720,0', 'reserved_ignored': '1,60,1'}
EXPECT_B = ['3c0001aa', '2eff0000']

fails, n, msgs, counts = 0, 0, [], {}
def fail(m):
    global fails
    fails += 1
    if len(msgs) < 20:
        msgs.append(m)

for line in open(sys.argv[1]):
    p = line.rstrip('\r\n').split(',')
    if p[0] == 'Z':
        n += 1
        zone, t = p[1], int(p[2])
        utc = datetime.fromtimestamp(t, timezone.utc)
        if zone in ZONES:
            tz, std, dst = ZONES[zone]
            local = utc.astimezone(tz)
            label = dst if local.dst() else std
        else:
            local = datetime.fromtimestamp(max(0, t + FIXED[zone] * 60), timezone.utc)
            label = 'UTC-5' if zone == 'EARLY' else zone
        expected = local.strftime('%Y-%m-%d %H:%M:%S')
        if p[3] != expected or p[4] != label:
            fail(f'FAIL {line.strip()}  expected {expected},{label}')
        counts[zone] = counts.get(zone, 0) + 1
    elif p[0] == 'F':
        k = p[1] + ',' + p[2]
        if EXPECT_F.pop(k, None) != p[3]:
            fail('FAIL format ' + line.strip())
    elif p[0] == 'V':
        if EXPECT_V.get(p[1]) != ','.join(p[2:5]):
            fail(f'FAIL validate {line.strip()} expected {EXPECT_V.get(p[1])}')
    elif p[0] == 'B':
        if not EXPECT_B or EXPECT_B.pop(0) != p[1]:
            fail('FAIL bytes ' + line.strip())
    elif p[0] == 'D':
        if p[1:3] != ['0', '0']:
            fail('FAIL default zone ' + line.strip())
    elif p[0] == 'S':
        if p[1:3] != ['CET', '3']:
            fail('FAIL small buffer ' + line.strip())
    elif p[0] == 'T':
        if p[1] != '0':
            fail('FAIL tiny buffer ' + line.strip())
    elif p[0] == 'E':
        fail(line.strip())

if EXPECT_F:
    fail('FAIL missing format cases: ' + ' '.join(EXPECT_F))
if EXPECT_B:
    fail('FAIL missing byte checks')
for m in msgs:
    print(m)
print(f'check_wall_clock: {n} timestamps in {len(counts)} zones, {fails} failed')
sys.exit(1 if fails or n == 0 else 0)
