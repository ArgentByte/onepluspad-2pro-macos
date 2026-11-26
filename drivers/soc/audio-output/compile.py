#!/usr/bin/env python3
# SPDX-License-Identifier: BSD-2-Clause-Patent
"""Build the pinned native frontend after the board's audio transport."""
from pathlib import Path
import runpy
import shutil
import subprocess

repo = Path('/project')
local = repo / 'drivers/soc/audio-output'
work = Path('/build/audio')
source = work / 'source/package/PianoAudio'
stage = work / 'output-frontend'
stage.mkdir(exist_ok=True)
shutil.copyfile(source / 'PianoAudioDevice.cpp', stage / 'PianoAudioDevice.cpp')
subprocess.run(['patch', '--batch', '-p1', '-d', str(stage), '-i', str(local / 'output-only.patch')], check=True)
drivers = runpy.run_path(str(repo / 'tools/build-support/drivers.py'))
drivers['compile_driver']('ErhaiAudioOutput',
    [local / 'ErhaiAudioOutput.cpp', stage / 'PianoAudioDevice.cpp'],
    [source, drivers['INCLUDE']], descriptor=local / 'ErhaiAudioOutput.json')
