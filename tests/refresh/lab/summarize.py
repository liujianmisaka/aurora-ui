"""Validate complete P30 profiles and summarize each idle phase (standard 120 s x 5 protocol)."""
import argparse
import csv
from pathlib import Path
import re
import statistics
import sys


def check(value, path, message):
    if not value:
        raise ValueError(f"{path}: {message}")


def profiles(folder):
    for path in sorted(folder.glob("*/progress.log")):
        yield from profile(path.parent)


def profile(folder):
    mode = folder.name
    logs = (folder / "progress.log").read_text(encoding="utf-8-sig").splitlines()
    check(logs, folder, "missing progress")
    summary = re.fullmatch(r"verified (\S+) n=2160 p50_ms=([\d.]+) p95_ms=([\d.]+)", logs[-1])
    check(summary and summary[1] == mode, folder, "not a completed 2,160-operation run")
    events = list(csv.DictReader(logs[:-1]))
    with (folder / "resources.csv").open(newline="", encoding="utf-8-sig") as stream:
        samples = list(csv.DictReader(stream))
    seconds = [s for s in range(1, 1321) if s <= 120 or (s-1)//120 % 2 or s % 30 == 0]
    for rows in (events, samples):
        check([int(row["second"]) for row in rows] == seconds, folder, "missing or duplicate sample")

    manual = mode.startswith("manual")
    callbacks = not manual and mode not in ("async", "sync")
    stats = ("bytes", "threads", "handles", "gdi", "user", "server_bytes", "server_threads", "server_handles")
    rounds = []
    for cycle in range(1, 6):
        stop = 120 + 240 * cycle
        idle = [i for i, sec in enumerate(seconds) if stop-120 < sec <= stop]
        count = 360 * (cycle+1)
        server = 0 if manual else count
        # The first idle sample can fall behind on a busy host. The last two must be quiescent.
        for index in idle[-2:]:
            row = events[index]
            expected = dict(started=count, finished=count, callbacks=count if callbacks else 0,
                            subscriptions=0, live=0, cycle=cycle)
            check(row["phase"] == "idle" and all(int(row[k]) == v for k, v in expected.items()),
                  folder, f"not quiescent at {seconds[index]}")
            check(int(samples[index]["requests"]) == server, folder, "HTTP request count")
        averages = {k: statistics.mean(int(samples[i][k]) for i in idle[-2:]) for k in stats}
        end = events[idle[-1]]
        rounds.append(dict(group=folder.parent.name, mode=mode, cycle=cycle, second=stop, requests=server,
                           completed=count, callbacks=end["callbacks"], cancelled=end["cancelled"],
                           live=end["live"], subscriptions=end["subscriptions"], **averages,
                           run_p50_ms=summary[2], run_p95_ms=summary[3], review=""))

    flags = []
    for prefix in ("", "server_"):
        for name, limit in (("bytes", 1048576), ("handles", 8), ("threads", 2)):
            key = prefix + name
            values = [row[key] for row in rounds]
            if values[2] < values[3] < values[4] and values[4]-values[1] > limit:
                flags.append(key)
    rounds[-1]["review"] = "|".join(flags)
    yield from rounds


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("folders", type=Path, nargs="+", help="one or more observe.py output roots")
    parser.add_argument("-o", "--output", type=Path, required=True)
    args = parser.parse_args()
    rows = []
    for folder in args.folders:
        group = list(profiles(folder))
        check(group, folder, "no profiles")
        rows.extend(group)
    with args.output.open("w", newline="", encoding="utf-8") as stream:
        writer = csv.DictWriter(stream, rows[0].keys(), lineterminator="\n")
        writer.writeheader()
        writer.writerows(rows)
    flagged = [row for row in rows if row["review"]]
    for row in flagged:
        print("Review", row["group"], row["mode"], row["review"])
    print(len(rows) // 5, "profiles,", len(flagged), "for review")
    return 1 if flagged else 0


if __name__ == "__main__":
    sys.exit(main())
