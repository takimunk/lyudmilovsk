#!/bin/bash
# Offline check of the hero's camera feel (docs/audits/hero_camera_feel_1222.md).
exec python3 "$(dirname "$0")/camfeel_sim.py" "$@"
