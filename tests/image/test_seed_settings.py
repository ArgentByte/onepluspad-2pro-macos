#!/usr/bin/env python3
# SPDX-License-Identifier: BSD-2-Clause-Patent
"""Data seed: wallpaper store and screen lock defaults in the structures the system reads."""
from pathlib import Path
import datetime
import plistlib
import sys
import unittest
from urllib.parse import unquote, urlsplit

REPO = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(REPO / 'image'))
import seed_settings as seed

HOME = 'Users/erhai'
INDEX = HOME + '/Library/Application Support/com.apple.wallpaper/Store/Index.plist'
USER_SAVER = HOME + '/Library/Preferences/com.apple.screensaver.plist'
GUEST = 'private/var/db/dslocal/nodes/Default/computers/guest.plist'
ACCOUNT = 'private/var/db/dslocal/nodes/Default/users/erhai.plist'


def seeded(**settings):
    entries = seed.files({'user': 'erhai', 'password': 'secret', **settings}, {})
    return {path: (plistlib.loads(data) if path.endswith('.plist') else data, mode, uid, gid)
            for path, data, mode, uid, gid in entries}


class WallpaperStore(unittest.TestCase):
    def test_still_desktop_with_drawn_screen_saver(self):
        store, mode, uid, gid = seeded()[INDEX]
        self.assertEqual((mode, uid, gid), (0o600, 501, 20))
        self.assertEqual((store['Displays'], store['Spaces']), ({}, {}))
        for key in ('AllSpacesAndDisplays', 'SystemDefault'):
            entry = store[key]
            self.assertEqual(set(entry), {'Type', 'Desktop', 'Idle'})
            self.assertEqual(entry['Type'], 'individual')
            for part in ('Desktop', 'Idle'):
                self.assertEqual(set(entry[part]), {'Content', 'LastSet', 'LastUse'})
                self.assertIsInstance(entry[part]['LastSet'], datetime.datetime)
                content = entry[part]['Content']
                self.assertEqual((content['Shuffle'], content['EncodedOptionValues']), ('$null', '$null'))
                self.assertEqual(len(content['Choices']), 1)
            desktop, = entry['Desktop']['Content']['Choices']
            self.assertEqual(desktop['Provider'], 'com.apple.wallpaper.choice.image')
            image = plistlib.loads(desktop['Configuration'])
            self.assertEqual(set(image), {'placement', 'backgroundColor'})
            self.assertIs(type(image['placement']), int)
            color = image['backgroundColor']
            self.assertEqual(len(color['components']), 4)
            self.assertTrue(all(type(c) is float for c in color['components']))
            self.assertEqual(plistlib.loads(color['colorSpace']), 'kCGColorSpaceSRGB')
            picture, = desktop['Files']
            self.assertEqual(urlsplit(picture['relative']).scheme, 'file')
            idle, = entry['Idle']['Content']['Choices']
            self.assertEqual((idle['Provider'], idle['Files']), ('com.apple.wallpaper.choice.screen-saver', []))
            module = plistlib.loads(idle['Configuration'])
            self.assertEqual(set(module), {'module'})
            url = urlsplit(module['module']['relative'])
            self.assertEqual((url.scheme, unquote(url.path)),
                             ('file', '/System/Library/Screen Savers/FloatingMessage.saver'))


class ScreenLock(unittest.TestCase):
    def assertForcesMigrationOff(self, record):
        flags, = record['mcx_flags']
        self.assertEqual(plistlib.loads(flags.encode()), {'has_mcx_settings': True})
        settings, = record['mcx_settings']
        self.assertTrue(settings.startswith('<?xml'))
        forced = plistlib.loads(settings.encode())['mcx_application_data']['com.apple.loginwindow']['Forced']
        self.assertEqual(forced, [{'mcx_preference_settings': {'oneTimeSSMigrationComplete': False}}])

    def test_password_less_boot_wakes_unlocked(self):
        entries = seeded(auto_login=True)
        guest, mode, uid, gid = entries[GUEST]
        self.assertEqual((mode, uid, gid), (0o600, 0, 0))
        self.assertEqual(guest['name'], ['guest'])
        self.assertForcesMigrationOff(guest)
        self.assertFalse({'mcx_settings', 'mcx_flags'} & set(entries[ACCOUNT][0]))
        self.assertFalse(any(path.startswith('Library/Managed Preferences/com.apple.loginwindow') for path in entries))
        default, mode, uid, gid = entries[seed.SCREEN_LOCK]
        self.assertEqual((mode, uid, gid), (0o644, 0, 0))
        self.assertIs(type(default['askForPassword']), int)
        self.assertEqual(default, {'askForPassword': 0})
        user, mode, uid, gid = entries[USER_SAVER]
        self.assertEqual((mode, uid, gid), (0o600, 501, 20))
        self.assertFalse({'askForPassword', 'askForPasswordDelay'} & set(user))

    def test_password_boot_keeps_system_lock(self):
        entries = seeded(auto_login=False)
        for path in (GUEST, seed.SCREEN_LOCK, USER_SAVER):
            self.assertNotIn(path, entries)
        self.assertFalse({'mcx_settings', 'mcx_flags'} & set(entries[ACCOUNT][0]))
        self.assertIn(INDEX, entries)


if __name__ == '__main__':
    unittest.main()
