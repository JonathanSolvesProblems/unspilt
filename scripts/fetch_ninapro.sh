#!/usr/bin/env bash
# Download Ninapro DB3 (11 transradial amputees) into data/ninapro_db3/.
# Source: https://ninapro.hevs.ch/instructions/DB3.html
# Cite: Atzori et al., "Electromyography data for non-invasive naturally-controlled
# robotic hand prostheses", Scientific Data 1, 140053 (2014).
set -euo pipefail
dest="$(cd "$(dirname "$0")/.." && pwd)/data/ninapro_db3"
mkdir -p "$dest"
for i in $(seq 1 11); do
  f="$dest/s${i}_0.zip"
  if [ -s "$f" ]; then echo "have s$i"; continue; fi
  curl -fL --retry 3 -o "$f" "https://ninapro.hevs.ch/files/db3_Preproc/s${i}_0.zip"
  echo "got s$i ($(stat -c %s "$f") bytes)"
done
