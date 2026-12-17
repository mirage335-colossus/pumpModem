#!/usr/bin/env python3
"""50-callsign-and-exchange-entropy.py -- stdlib-only research calculation.

Purpose (research note 50, content and context modelling for a Morse decoder):
  Ground a labelled comparison of how much information a decoder must extract
  from the channel for (a) amateur callsigns and (b) contest exchange fields,
  versus ordinary English text, using a public callsign list (Super Check
  Partial MASTER.SCP) and published format rules.

Labels used in the output:
  MEASURED    -- counted directly from the input list (an activity-unweighted
                 list of calls seen in contest logs; NOT on-air frequencies).
  MODELLED    -- cross-entropy of a held-out split under a smoothed character
                 n-gram model trained on the other split (depends on the model).
  THEORETICAL -- uniform-prior bounds from format rules (ITU RR Art. 19 table,
                 contest rules); upper bounds, not measured on-air entropies.
  CITED       -- constants copied from the cited literature (Shannon 1951).

Usage:
  python3 -I 50-callsign-and-exchange-entropy.py /path/to/MASTER.SCP

The MASTER.SCP file itself is a re-obtainable download
(https://www.supercheckpartial.com/MASTER.SCP) and is deliberately not stored
in the repository; the output records its release line, size and SHA-256.
"""

import collections
import hashlib
import math
import random
import re
import sys

MORSE = {
    'A': '.-', 'B': '-...', 'C': '-.-.', 'D': '-..', 'E': '.', 'F': '..-.',
    'G': '--.', 'H': '....', 'I': '..', 'J': '.---', 'K': '-.-', 'L': '.-..',
    'M': '--', 'N': '-.', 'O': '---', 'P': '.--.', 'Q': '--.-', 'R': '.-.',
    'S': '...', 'T': '-', 'U': '..-', 'V': '...-', 'W': '.--', 'X': '-..-',
    'Y': '-.--', 'Z': '--..',
    '0': '-----', '1': '.----', '2': '..---', '3': '...--', '4': '....-',
    '5': '.....', '6': '-....', '7': '--...', '8': '---..', '9': '----.',
    '/': '-..-.',
}
ALPHABET = sorted(MORSE.keys())


def log2(x):
    return math.log(x, 2)


def element_edit_distance(a, b):
    """Levenshtein distance over Morse elements (dot/dash strings)."""
    prev = list(range(len(b) + 1))
    for i, ca in enumerate(a, 1):
        cur = [i]
        for j, cb in enumerate(b, 1):
            cur.append(min(prev[j] + 1, cur[j - 1] + 1,
                           prev[j - 1] + (ca != cb)))
        prev = cur
    return prev[-1]


def load_scp(path):
    raw = open(path, 'rb').read()
    sha = hashlib.sha256(raw).hexdigest()
    release = ''
    calls = []
    for line in raw.decode('ascii', 'replace').splitlines():
        s = line.strip().upper()
        if not s:
            continue
        if s.startswith('#') or s.startswith('!!'):
            if 'RELEASE' in s:
                release = s.lstrip('# ').strip()
            continue
        calls.append(s)
    return raw, sha, release, calls


def base_call(call):
    """Pick the segment of a '/'-call that looks like the home call."""
    if '/' not in call:
        return call
    parts = [p for p in call.split('/') if p]
    cand = [p for p in parts if re.search(r'[0-9]', p) and re.search(r'[A-Z]', p)]
    if not cand:
        return max(parts, key=len)
    return max(cand, key=len)


def wpx_prefix(call):
    """CQ WPX-style prefix of the base call: up to and including the last digit
    that is followed only by letters (simplified; portable rules ignored)."""
    b = base_call(call)
    m = re.match(r'^([A-Z0-9]*?[0-9])([A-Z]+)$', b)
    if m:
        return m.group(1), m.group(2)
    return None, None


def entropy(counter):
    n = sum(counter.values())
    return -sum(c / n * log2(c / n) for c in counter.values() if c)


class WittenBell:
    """Interpolated Witten-Bell character n-gram (Chen & Goodman 1999 style)."""

    def __init__(self, order, vocab):
        self.n = order
        self.V = len(vocab)
        self.counts = [collections.defaultdict(collections.Counter)
                       for _ in range(order)]

    def train(self, seqs):
        for s in seqs:
            padded = '^' * (self.n - 1) + s + '$'
            for i in range(self.n - 1, len(padded)):
                sym = padded[i]
                for k in range(self.n):  # k = context length
                    ctx = padded[i - k:i]
                    self.counts[k][ctx][sym] += 1

    def _stats(self, k, c, table):
        key = (k, c)
        st = self._cache.get(key)
        if st is None:
            st = (sum(table.values()), len(table))
            self._cache[key] = st
        return st

    def prob(self, ctx, sym):
        if not hasattr(self, '_cache'):
            self._cache = {}
        p = 1.0 / self.V
        for k in range(0, self.n):
            c = ctx[len(ctx) - k:] if k else ''
            table = self.counts[k].get(c)
            if not table:
                continue
            tot, types = self._stats(k, c, table)
            p = (table.get(sym, 0) + types * p) / (tot + types)
        return p

    def seq_bits(self, s):
        padded = '^' * (self.n - 1) + s + '$'
        bits = 0.0
        for i in range(self.n - 1, len(padded)):
            ctx = padded[max(0, i - (self.n - 1)):i]
            bits -= log2(self.prob(ctx, padded[i]))
        return bits


def main():
    if len(sys.argv) != 2:
        sys.exit(__doc__)
    raw, sha, release, calls = load_scp(sys.argv[1])
    uniq = sorted(set(calls))
    N = len(uniq)
    print('=== Input (MEASURED) ===')
    print(f'file bytes={len(raw)} sha256={sha}')
    print(f'release line: {release!r}')
    print(f'call lines={len(calls)} unique calls N={N}')

    lens = collections.Counter(len(c) for c in uniq)
    mean_len = sum(len(c) for c in uniq) / N
    print('\n=== Length distribution (MEASURED, list-unweighted) ===')
    for L in sorted(lens):
        print(f'  len {L:2d}: {lens[L]:6d} ({100.0 * lens[L] / N:5.2f} %)')
    print(f'  mean length = {mean_len:.3f} characters')
    slash = sum(1 for c in uniq if '/' in c)
    print(f'  calls containing "/": {slash} ({100.0 * slash / N:.2f} %)')
    bad_chars = sum(1 for c in uniq if any(ch not in MORSE for ch in c))
    print(f'  calls with characters outside A-Z0-9/: {bad_chars}')

    print('\n=== Closed-vocabulary prior (MEASURED list, THEORETICAL uniform) ===')
    h_closed = log2(N)
    print(f'  uniform over list: log2(N) = {h_closed:.2f} bits/call '
          f'= {h_closed / mean_len:.2f} bits/char (mean length)')

    prefixes = collections.Counter()
    suffix_by_prefix = collections.defaultdict(collections.Counter)
    suffix_len = collections.Counter()
    unparsed = 0
    for c in uniq:
        p, s = wpx_prefix(c)
        if p is None:
            unparsed += 1
            continue
        prefixes[p] += 1
        suffix_by_prefix[p][s] += 1
        suffix_len[len(s)] += 1
    parsed = sum(prefixes.values())
    h_pre = entropy(prefixes)
    print('\n=== WPX-style prefix structure (MEASURED, list-unweighted) ===')
    print(f'  parsed calls={parsed}, unparsed={unparsed}, distinct prefixes={len(prefixes)}')
    print(f'  H(prefix) over list = {h_pre:.2f} bits; '
          f'log2(N) - H(prefix) = H(suffix|prefix) over list = {h_closed - h_pre:.2f} bits '
          '(list entries are distinct, so H(call)=log2 N)')
    print('  suffix length distribution:',
          ', '.join(f'{k}:{100.0 * v / parsed:.1f}%' for k, v in sorted(suffix_len.items())))
    top = prefixes.most_common(12)
    print('  12 most frequent prefixes in list:',
          ', '.join(f'{p}({100.0 * n / parsed:.1f}%)' for p, n in top))

    print('\n=== Open-vocabulary char n-gram, held-out (MODELLED) ===')
    vocab = ALPHABET + ['$']
    rng = random.Random(50)
    shuffled = uniq[:]
    rng.shuffle(shuffled)
    for frac in (0.5, 0.9):
        cut = int(len(shuffled) * frac)
        train, test = shuffled[:cut], shuffled[cut:]
        print(f'  split train={len(train)} test={len(test)} (test calls never seen in training)')
        test_chars = sum(len(c) + 1 for c in test)  # +1 end symbol
        for order in (1, 2, 3, 4, 5, 6):
            m = WittenBell(order, vocab)
            m.train(train)
            bits = sum(m.seq_bits(c) for c in test)
            print(f'    order {order}: {bits / test_chars:.3f} bits/symbol '
                  f'(incl. end), {bits / len(test):.2f} bits/call')

    print('\n=== Morse-confusable neighbours inside the list (MEASURED) ===')
    S = set(uniq)
    morse_near = {}
    for a in ALPHABET:
        morse_near[a] = [b for b in ALPHABET
                         if b != a and element_edit_distance(MORSE[a], MORSE[b]) == 1]
    has_ham1 = has_morse1 = 0
    for c in uniq:
        h1 = m1 = False
        for i, ch in enumerate(c):
            for b in ALPHABET:
                if b == ch:
                    continue
                v = c[:i] + b + c[i + 1:]
                if v in S:
                    h1 = True
                    if b in morse_near.get(ch, ()):
                        m1 = True
            if m1:
                break
        has_ham1 += h1
        has_morse1 += m1
    print(f'  calls with >=1 other list call at one-character substitution: '
          f'{has_ham1} ({100.0 * has_ham1 / N:.1f} %)')
    print(f'  ... where the substituted characters differ by ONE Morse element '
          f'(insert/delete/flip one dot or dash): {has_morse1} ({100.0 * has_morse1 / N:.1f} %)')
    t_ins = sum(1 for c in uniq if ('T' + c) in S or ('E' + c) in S)
    print(f'  calls X with "T"+X or "E"+X also in list (leading-element busts '
          f'that SCP cannot reject): {t_ins} ({100.0 * t_ins / N:.2f} %)')

    print('\n=== ITU RR Art. 19 amateur formation space (THEORETICAL, ITU table) ===')
    per_series = [260, 6760, 175760, 4569760]  # suffix length 1..4, one series
    tot = sum(per_series)
    print(f'  one prefix series (e.g. XX0A..XX9XXXZ): {tot} combinations '
          f'= {log2(tot):.2f} bits; suffix-length shares '
          + ', '.join(f'{100.0 * x / tot:.2f}%' for x in per_series))
    print(f'  ratio of format space per series to SCP list size: {tot / N:.0f}x')

    print('\n=== Contest exchange fields, uniform upper bounds (THEORETICAL) ===')
    rows = [
        ('CQ WW: RST sent as fixed "5NN"', 1),
        ('CQ WW: CQ zone 1..40, ignoring callsign', 40),
        ('CQ WPX / SS / CQP: serial, uniform 1..100', 100),
        ('CQ WPX / SS / CQP: serial, uniform 1..1000', 1000),
        ('CQ WPX / SS / CQP: serial, uniform 1..5000', 5000),
        ('ARRL SS: precedence (Q,A,B,U,M,S)', 6),
        ('ARRL SS: check, two digits', 100),
        ('ARRL SS / FD: section, ASSUMED ~85 values (count not verified)', 85),
        ('CQP: California county (58)', 58),
        ('Field Day: transmitters 1..20 x class A..F (upper bound)', 120),
    ]
    for name, n in rows:
        print(f'  {name:62s} {log2(n):5.2f} bits')
    print('  (Conditioning on the decoded callsign, zone/state/section/name/member'
          ' number are usually determined; a serial heard in successive QSOs of one'
          ' running station is usually previous+1 -- see note 50 text.)')

    print('\n=== English text references (CITED, Shannon 1951, BSTJ 30(1)) ===')
    print('  27-letter alphabet: F0=4.76 F1=4.03 F2=3.32 F3=3.1 Fword=2.14 bits/letter')
    print('  26-letter alphabet: F0=4.70 F1=4.14 F2=3.56 F3=3.3 Fword=2.62 bits/letter')
    print('  long-range (up to 100 letters): of the order of 1 bit/letter')


if __name__ == '__main__':
    main()
