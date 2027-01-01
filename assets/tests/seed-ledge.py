"""Prepare repeatable synthetic first adoptions in the replay's scratch directory."""
from pathlib import Path
from shutil import copyfile
import sqlite3


# The public SINGLE replay has already adopted and closed this profile.
# These are the only fixture inputs. Energy and activity evolve in pet_core.
source = sqlite3.connect("file:initial.sqlite3?mode=ro", uri=True)
try:
    if (source.execute("PRAGMA application_id").fetchone() != (0x50563138,) or
            source.execute("PRAGMA user_version").fetchone() != (5,)):
        raise ValueError("Expected PV18 SINGLE v5")
    # Only clone a fresh, bound adoption. Never reset consent, history or a
    # pending trip to make a used profile look like a new one.
    desktop = source.execute("""
        SELECT instance_id = (SELECT active_instance_id FROM app_state WHERE singleton=1 AND epoch=1),
               revision, options, gift, due_ms, stars, leaves, letters, calm, play, correction, anniversary
        FROM pet_desktop
    """).fetchall()
    if desktop != [(1, 0, 15, 0, 0, 0, 0, 0, 0, 0, 0, 0)]:
        raise ValueError("Expected one fresh pet_desktop row")
finally:
    source.close()

for seed in (1, 4, 11, 12, 16, 18, 19, 20):
    target = Path(f"seed-{seed}.sqlite3")
    if target.exists():
        raise FileExistsError(target.name)
    copyfile("initial.sqlite3", target)
    db = sqlite3.connect(target)
    try:
        with db:
            for statement in ("UPDATE pet SET seed=?", "UPDATE pet_life SET rng_state=?"):
                if db.execute(statement, (seed,)).rowcount != 1:
                    raise ValueError("Expected one new synthetic adoption")
    finally:
        db.close()
