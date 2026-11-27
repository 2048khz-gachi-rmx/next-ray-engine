#!/usr/bin/env python3
"""Prints a load trace (appdata/logs/load_trace_<n>.json, written by stat_load_trace or appdata/nextray_trace_load)
as an indented tree instead of the Perfetto timeline, so the first few levels can be pasted somewhere.

usage: load_trace_tree.py <trace.json> [--depth N] [--min-ms X] [--threads] [--tid ID] [--self] [--gaps]
  --depth N    levels to print (default 6)
  --min-ms X   hide scopes shorter than X ms (default 0.5)
  --threads    list the threads and what each spent its time on
  --tid ID     pick a thread (default: the one whose scopes span the most time)
  --self       also print each scope's self time (its time minus the nested scopes)
  --gaps       print the time inside a scope that no nested scope covers

The writer puts one event per line, so a 150 MB trace is read line by line instead of as one JSON document.
"""
import argparse
import re

EV = re.compile(r'\{"name":"(.*?)","ph":"X","ts":([0-9.]+),"dur":([0-9.]+),"pid":\d+,"tid":(\d+)\}')


def load(path):
    ev = {}
    with open(path, "r", encoding="utf-8", errors="replace") as f:
        for line in f:
            m = EV.search(line)
            if not m:
                continue
            name = m.group(1).replace('\\"', '"').replace("\\\\", "\\")
            ev.setdefault(int(m.group(4)), []).append((float(m.group(2)), float(m.group(3)), name))
    return ev


class Node:
    __slots__ = ("name", "ts", "dur", "kids", "self_us", "gaps")

    def __init__(self, name, ts, dur):
        self.name, self.ts, self.dur = name, ts, dur
        self.kids, self.gaps, self.self_us = [], [], 0.0

    @property
    def end(self):
        return self.ts + self.dur


def build(events):
    """Nested scopes of one thread -> tree. Events are complete ('X') and properly nested per thread."""
    events.sort(key=lambda e: (e[0], -e[1]))
    t0 = events[0][0]
    t1 = max(ts + dur for ts, dur, _ in events)
    root = Node("(thread)", t0, t1 - t0)
    stack = [root]
    for ts, dur, name in events:
        while len(stack) > 1 and stack[-1].end <= ts:
            stack.pop()
        node = Node(name, ts, dur)
        stack[-1].kids.append(node)
        stack.append(node)

    def walk(n):
        cursor = n.ts
        for c in n.kids:
            walk(c)
            if c.ts > cursor:
                n.gaps.append((cursor, c.ts - cursor))
            cursor = max(cursor, c.end)
        if n.end > cursor:
            n.gaps.append((cursor, n.end - cursor))
        n.self_us = max(0.0, n.dur - sum(c.dur for c in n.kids))

    walk(root)
    return root


def biggest(n):
    best = n
    for c in n.kids:
        b = biggest(c)
        if b.dur > best.dur:
            best = b
    return best


def print_node(n, indent, args):
    ms = n.dur / 1000.0
    if ms < args.min_ms:
        return
    pct = 100.0 * n.dur / args.total if args.total else 0.0
    line = "%s%10.2f ms  %5.1f%%  %s" % ("  " * indent, ms, pct, n.name)
    if args.self:
        line += "   [self %.2f]" % (n.self_us / 1000.0)
    print(line)
    if indent >= args.depth:
        if n.kids:
            rest = n.dur - sum(c.dur for c in n.kids)
            print("%s  ... %d children, %.2f ms in them, %.2f ms in no child" % (
                "  " * indent, len(n.kids), sum(c.dur for c in n.kids) / 1000.0, rest / 1000.0))
        return
    if args.gaps:
        items = [(c.ts, 0, c) for c in n.kids] + [(start, 1, dur) for start, dur in merge(n.gaps)]
    else:
        items = [(c.ts, 0, c) for c in n.kids]
    for _, kind, item in sorted(items, key=lambda i: i[0]):
        if kind:
            if item / 1000.0 >= args.min_ms:
                print("%s%10.2f ms  %5.1f%%  (no nested scope)" % ("  " * (indent + 1), item / 1000.0,
                                                                   100.0 * item / args.total if args.total else 0.0))
        else:
            print_node(item, indent + 1, args)


def merge(gaps):
    out = []
    for start, dur in sorted(gaps):
        if out and start <= out[-1][0] + out[-1][1] + 1:
            out[-1] = (out[-1][0], start + dur - out[-1][0])
        else:
            out.append((start, dur))
    return out


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("trace")
    ap.add_argument("--depth", type=int, default=6)
    ap.add_argument("--min-ms", type=float, default=0.5)
    ap.add_argument("--threads", action="store_true")
    ap.add_argument("--tid", type=int)
    ap.add_argument("--self", action="store_true")
    ap.add_argument("--gaps", action="store_true")
    args = ap.parse_args()

    ev = load(args.trace)
    trees = {tid: build(e) for tid, e in ev.items()}

    if args.threads:
        print("%-8s %10s %8s  %s" % ("tid", "span", "scopes", "biggest scope"))
        for tid, t in sorted(trees.items(), key=lambda kv: -kv[1].dur):
            top = max(t.kids, key=lambda c: c.dur) if t.kids else t
            print("%-8d %9.3f s %8d  %s" % (tid, t.dur / 1e6, len(ev[tid]), top.name))
        return

    tid = args.tid if args.tid is not None else max(trees, key=lambda k: trees[k].dur)
    root = trees[tid]
    args.total = root.dur
    print("thread %d: %.3f s, %d scopes, last scope ends %.3f s after the first\n" % (
        tid, root.dur / 1e6, len(ev[tid]),
        (max(ts + dur for ts, dur, _ in ev[tid]) - root.ts) / 1e6))
    print_node(root, 0, args)


if __name__ == "__main__":
    main()
