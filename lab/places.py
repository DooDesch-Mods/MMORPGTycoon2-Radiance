"""Prints where most buildings of the loaded world stand. Needs a running lab."""
import collections
import json
import lab

rows = lab.ask("gameplay.query", {"operation": "actors.list", "arguments": {}})
rows = rows.get("result") or rows
print(json.dumps(rows[:2] if isinstance(rows, list) else rows)[:600])
if isinstance(rows, list):
    cells = collections.Counter()
    for r in rows:
        x, y, z = r["position"]
        cells[(round(x / 150) * 150, round(z / 150) * 150)] += 1
    print(cells.most_common(12))
listed = lab.ask("objects.list", {"limit": 3})
print(json.dumps(listed)[:900])
