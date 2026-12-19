"""Run in Blender with -b --factory-startup -P. Add -- --lineup after both builds."""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
from creature_review import lineup, review

review('hellhound')
if '--lineup' in sys.argv:
    lineup()
