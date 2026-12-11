#!/usr/bin/env python3
"""Every patch parameter (app/dsp/sub_patch.h, P_*) has a row in the curriculum's coverage table (Curriculum v3.0,
Appendix A.1), so a new parameter is not finished until a lesson teaches it. Run by tests/run_tests.sh."""
import re
import sys
from pathlib import Path

root = Path(__file__).resolve().parent.parent
h = (root / "app/dsp/sub_patch.h").read_text()
block = h[h.index("enum {\n    P_OSC1_WAVE"):h.index("P_N")]
ids = re.findall(r"\b(P_[A-Z0-9_]+)\b", block)
doc = (root / "docs/design/curriculum-design.md").read_text()
table = doc[doc.index("#### A.1"):doc.index("#### A.2")]
missing = [i for i in ids if f"`{i}`" not in table]
if missing:
    print("curriculum coverage: no row in Appendix A.1 for", ", ".join(missing))
    sys.exit(1)
print(f"curriculum coverage: all {len(ids)} parameters taught")
