"""Exercise a timing edit without touching the source sheets."""
from pathlib import Path
import sys
from unittest.mock import patch

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "tools"))
import movesets as m

def throws():
    return [line for line in m.compile_tables(m.ROOT / "moves")["move_defs.inc"]
            if "PAIR_HipToss," in line]

before = throws()
assert len(before) == 2
with patch.dict(m.REFINED, HipToss=(26, 48)):
    assert throws() == [row.replace("{63,", "{65,").replace(", 25}", ", 26}") for row in before]
for timing in ((0, 48), (48, 48), (64, 65)):
    with patch.dict(m.REFINED, HipToss=timing):
        try:
            throws()
        except ValueError:
            continue
        raise AssertionError(timing)
try:
    m.definition("Trip", {"Trip": {"events": ""}}, {"Trip": 31})
except ValueError as error:
    assert "missing impact" in str(error)
else:
    raise AssertionError("missing contact accepted")
