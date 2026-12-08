#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
# Copyright (C) 2026 Charles Vestal
"""Deprecated: the carols are generated from art/*.mid by midi_to_song.py.

This shim keeps older commands working (--check now verifies every generated
file, not just song_data.h).
"""
import sys

from midi_to_song import main

if __name__ == "__main__":
    sys.exit(main())
