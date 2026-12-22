#!/bin/bash
# Offline check of the hero's camera feel (docs/audits/hero_camera_feel_1222.md) and of what is held before the lens:
# a drink at the mouth and a book read in the hands (fpview_sim.py, docs/audits/fp_drink_read_1222.md), and the pocket
# drink's level across a save, a cut and a finish (pocket_drink_sim.py, docs/audits/robust_hands_1222.md).
set -e
python3 "$(dirname "$0")/camfeel_sim.py" "$@"
python3 "$(dirname "$0")/fpview_sim.py"
python3 "$(dirname "$0")/pocket_drink_sim.py"
