#!/usr/bin/env python3
# SPDX-License-Identifier: BSD-2-Clause-Patent
"""Data seed: macOS defaults kept (wallpaper, screen saver, lock delay); the keybag-less lock fix."""
from pathlib import Path
import plistlib
import sys
import unittest

REPO = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(REPO / 'image'))
import seed_settings as seed

HOME = 'Users/erhai'
GUEST = 'private/var/db/dslocal/nodes/Default/computers/guest.plist'
ACCOUNT = 'private/var/db/dslocal/nodes/Default/users/erhai.plist'


def seeded(**settings):
    entries = seed.files({'user': 'erhai', 'password': 'secret', **settings}, {})
    return {path: (plistlib.loads(data) if path.endswith('.plist') else data, mode, uid, gid)
            for path, data, mode, uid, gid in entries}


class NativeDefaults(unittest.TestCase):
    def test_wallpaper_screen_saver_and_lock_delay_stay_macos_defaults(self):
        for auto in (True, False):
            entries = seeded(auto_login=auto)
            self.assertFalse([p for p in entries if 'com.apple.wallpaper' in p or p.startswith('private/var/db/Wallpapers')])
            self.assertFalse([p for p in entries if p.endswith('com.apple.screensaver.plist')])


class ScreenLock(unittest.TestCase):
    def assertForcesMigrationOff(self, record):
        flags, = record['mcx_flags']
        self.assertEqual(plistlib.loads(flags.encode()), {'has_mcx_settings': True})
        settings, = record['mcx_settings']
        self.assertTrue(settings.startswith('<?xml'))
        forced = plistlib.loads(settings.encode())['mcx_application_data']['com.apple.loginwindow']['Forced']
        self.assertEqual(forced, [{'mcx_preference_settings': {'oneTimeSSMigrationComplete': False}}])

    def test_keybag_less_lock_uses_the_stock_delay(self):
        for auto in (True, False):
            entries = seeded(auto_login=auto)
            guest, mode, uid, gid = entries[GUEST]
            self.assertEqual((mode, uid, gid), (0o600, 0, 0))
            self.assertEqual(guest['name'], ['guest'])
            self.assertForcesMigrationOff(guest)
            self.assertFalse({'mcx_settings', 'mcx_flags'} & set(entries[ACCOUNT][0]))
            self.assertFalse(any(path.startswith('Library/Managed Preferences/com.apple.loginwindow') for path in entries))


if __name__ == '__main__':
    unittest.main()
