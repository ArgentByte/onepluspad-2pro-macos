#!/usr/bin/env python3
# SPDX-License-Identifier: BSD-2-Clause-Patent
"""Compile the native service using the pinned build environment."""
from pathlib import Path
import runpy
here = Path(__file__).resolve().parent
source = Path('/build/audio/source/package')
drivers = runpy.run_path('/project/tools/build-support/drivers.py')
drivers['compile_driver']('PianoTorch', [here/'PianoTorch.cpp'],
    [here, source/'include'], descriptor=here/'PianoTorch.json')
