# SPDX-FileCopyrightText: 2020-2026 Alex Spataru
# SPDX-License-Identifier: GPL-3.0-or-later
"""Session report standard deviation must survive a large mean (catastrophic cancellation).

Executes the readings aggregate that ReportData.cpp prepares, against the readings table that
DatabaseSchema.cpp creates, in an in-memory SQLite database. The one-pass E[x^2] - E[x]^2 form
reported a standard deviation of 0 for 1e6 +/- 0.01; the two-pass form must match the
population standard deviation to 1e-6 relative.
"""

import math
import random
import re
import sqlite3
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]

_LITERAL = re.compile(r'\s*"((?:[^"\\]|\\.)*)"')


def _literal_run(text: str, start: int) -> str:
    """Concatenates the adjacent C++ string literals that begin at or after start."""
    out = []
    pos = start
    while True:
        m = _LITERAL.match(text, pos)
        if not m:
            break
        out.append(m.group(1))
        pos = m.end()
    return "".join(out)


def _readings_aggregate_sql() -> str:
    src = (ROOT / "core/Storage/Sessions/ReportData.cpp").read_text(encoding="utf-8")
    body = src[src.index("static bool loadNumericAggregates") :]
    idx = body.index(": QStringLiteral(") + len(": QStringLiteral(")
    sql = _literal_run(body, idx)
    assert "FROM readings" in sql, sql
    return sql


def _readings_schema_sql() -> str:
    path = ROOT / "core/Storage/Sessions/DatabaseManager/DatabaseSchema.cpp"
    src = path.read_text(encoding="utf-8")
    idx = src.index('q.exec("CREATE TABLE IF NOT EXISTS readings') + len("q.exec(")
    return _literal_run(src, idx)


def test_report_stddev_survives_large_mean():
    sql = _readings_aggregate_sql()
    db = sqlite3.connect(":memory:")
    db.execute(_readings_schema_sql())
    rng = random.Random(1)
    cases = {1: (1.0e6, 0.01), 2: (1.0e8, 0.1), 3: (1.7e9, 1.0), 4: (0.0, 1.0)}
    expected = {}
    for uid, (mu, sd) in cases.items():
        values = [mu + sd * rng.gauss(0.0, 1.0) for _ in range(20000)]
        db.executemany(
            "INSERT INTO readings (session_id, timestamp_ns, unique_id, final_numeric_value, "
            "is_numeric) VALUES (7, ?, ?, ?, 1)",
            [(i, uid, v) for i, v in enumerate(values)],
        )
        mean = math.fsum(values) / len(values)
        var = math.fsum((v - mean) ** 2 for v in values) / len(values)
        expected[uid] = (len(values), mean, math.sqrt(var))

    params = (7,) * sql.count("?")
    rows = {r[0]: r for r in db.execute(sql, params)}
    assert set(rows) == set(cases)
    for uid, (count, mean, sd) in expected.items():
        row = rows[uid]
        assert row[1] == count
        assert math.isclose(row[4], mean, rel_tol=1e-12, abs_tol=1e-12)
        reported = math.sqrt(max(0.0, row[5]))
        assert math.isclose(reported, sd, rel_tol=1e-6), (uid, reported, sd)
