"""Run with blender -b --factory-startup -P build_model.py"""
from pathlib import Path
import sys

HERE = Path(__file__).resolve().parent
sys.path[:0] = [str(HERE), str(HERE.parent)]

from creature_mesh import build
import imp_body
import imp_surface

build(HERE, imp_body, imp_surface)
