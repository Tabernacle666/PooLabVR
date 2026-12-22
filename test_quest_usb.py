"""Use a local Git remote and a simulated USB transport. No headset required."""
from pathlib import Path
import subprocess
import tempfile
import unittest
from unittest.mock import patch
import zipfile

import workshops as ws
import quest_usb as quest


class QuestUSB(unittest.TestCase):
    def setUp(self):
        tmp = tempfile.TemporaryDirectory(prefix='OASIS USB ')
        self.addCleanup(tmp.cleanup)
        self.root = Path(tmp.name)
        ws.git(self.root, 'init', '-b', 'integration')
        ws.git(self.root, 'config', 'user.name', 'OASIS')
        ws.git(self.root, 'config', 'user.email', 'local@example.org')
        (self.root / 'launcher.py').write_text('# integration')
        self.commit()
        self.initial = ws.git(self.root, 'rev-parse', 'HEAD')
        ws.git(self.root, 'switch', '-c', quest.BRANCH)
        apk = self.root / quest.APK
        apk.parent.mkdir(parents=True)
        with zipfile.ZipFile(apk, 'w') as z:
            z.writestr('AndroidManifest.xml', b'Android')
            z.writestr('lib/arm64-v8a/liboasis.so', b'\xff\x00\r\n\x80')
        self.binary = apk.read_bytes()
        (self.root / 'android/AndroidManifest.xml').write_text('android:versionName="0.2.0"')
        self.commit()
        ws.git(self.root, 'switch', 'integration')
        ws.git(self.root, 'remote', 'add', 'origin', str(self.root))
        self.progress, self.calls = [], []
        self.job = quest.Deployment(self.progress.append)
        self.usb, self.serial, self.running = 'device', 'one', False
        self.model, self.code = 'Quest 3S', 'panther'
        self.drop = self.crash = False
        self.install_error = ''
        self.real = subprocess.run
        for mock in (patch.object(ws, 'ROOT', self.root), patch.object(quest, 'find_adb', return_value='adb'),
                     patch.object(subprocess, 'run', self.invoke)):
            mock.start()
            self.addCleanup(mock.stop)

    def test_museum_usb_retry_and_read_without_redeploy(self):
        self.csv = ''
        self.usb = 'offline'
        with self.assertRaises(quest.Retry):
            self.job.report()
        self.usb = 'device'
        with self.assertRaisesRegex(quest.Retry, 'Aucun rapport'):
            self.job.report()
        self.csv = ('OASIS_MUSEUM_03,unix,verdict,saturated,rooms,width,height,target_hz\n'
                    'tour,1797780000,SATURATION,1,5,1680,1760,72\n'
                    'room,level,units,amount,frames,seconds,fps,late,worst_interval_ms,cpu_prepare_record_submit_ms,gpu_ms,exit\n'
                    '1,3,cups,1000,18,0.500,36.000,18,27.800,1.215,,saturated')
        self.assertIn('1 salle', self.job.report())
        path = quest.journal().with_name('quest3s-musee.csv')
        self.assertEqual(path.read_text().strip(), self.csv)
        self.nacre_csv = self.csv.replace('1797780000', '1797780010')
        self.job.report()
        self.assertEqual(path.read_text().strip(), self.nacre_csv)
        self.nacre_csv = self.csv.replace('1797780000', '1797779999')
        self.job.report()
        self.assertEqual(path.read_text().strip(), self.csv)
        self.nacre_csv = ''
        self.csv = 'invalid'
        with self.assertRaises(RuntimeError):
            self.job.report()
        self.assertIn('1000', path.read_text())
        self.assertFalse(any('install' in args or 'am' in args for args in self.calls))

    def test_ten_rooms_full_and_recovery(self):
        units = 'cups butterflies glass draws harmonics fetches mirrors plants ants sources'.split()
        self.csv = ('OASIS_MUSEUM_04,unix,verdict,saturated,rooms,width,height,target_hz\n'
                    'tour,1797780000,SATURATION,10,10,1680,1760,72\n'
                    'room,level,units,amount,frames,seconds,fps,late,worst_interval_ms,cpu_prepare_record_submit_ms,gpu_ms,triangles_per_view,active,exit\n'
                    + '\n'.join(f'{i},{j},{unit},1,18,0.500,36.000,18,27.800,1.2,,6.000,1.000,'
                                + ('saturated' if j==10 else 'step')
                                for i,unit in enumerate(units,1) for j in range(11)))
        self.assertIn('10 salle(s) saturée(s) sur 10',self.job.report())
        self.csv = self.csv.replace('SATURATION,10,10', 'SATURATION,9,10').replace(',saturated\n', ',restart\n', 1)
        self.assertIn('1 hors mesure',self.job.report())
        self.csv += '\n11,0,cups,0,0,0,0,0,0,0,,0,0,error'
        with self.assertRaises(RuntimeError):
            self.job.report()

    def test_mg2_calibration_and_old_room_count(self):
        self.csv = ('OASIS_MUSEUM_06,unix,verdict,saturated,rooms,width,height,target_hz\n'
                    'tour,1797780000,SATURATION,1,8,1680,1760,72\n'
                    'room,level,units,amount,frames,seconds,fps,late,worst_interval_ms,cpu_prepare_record_submit_ms,gpu_ms,triangles_per_view,active,base_triangles,pixels_per_view,material_passes,layers,fragments_per_view,exit\n'
                    '1,4,mirror_views,64,75,1.04,72.1,0,14,0.4,10,128,64,,,,,,step\n'
                    '8,5,layers,9,20,0.5,40,18,25,0.3,24.0,18,9,2,598752,4,9,5388768,saturated')
        self.assertIn('1 salle(s) saturée(s) sur 8', self.job.report())
        self.csv = self.csv.replace('8,5,layers', '9,5,layers')
        with self.assertRaises(RuntimeError):
            self.job.report()

    def commit(self):
        ws.git(self.root, 'add', '.')
        ws.git(self.root, 'commit', '-m', 'test')

    def invoke(self, args, **kwargs):
        if args[0] != 'adb':
            return self.real(args, **kwargs)
        self.calls.append(args)
        def reply(out='', err='', code=0):
            return subprocess.CompletedProcess(args, code, out, err)
        if args[1] == '-d':
            if self.usb != 'device':
                return reply(err='error: ' + self.usb, code=1)
            return reply('device' if args[2] == 'get-state' else self.serial)
        self.assertEqual(args[1:3], ['-s', self.serial])
        op = args[3:]
        if op[:2] == ['shell', 'getprop']:
            return reply(self.model if op[2].endswith('model') else self.code)
        if op == ['shell', 'run-as', quest.RUBIN, 'cat', 'files/rubin.csv']:
            return reply(self.race_csv) if self.race_csv else reply(err='No such file', code=1)
        if op == ['shell', 'run-as', quest.HUB, 'cat', 'files/strates.csv']:
            if getattr(self, 'strata', ''):
                return reply(self.strata)
            return reply(err='No such file', code=1)
        if op == ['shell', 'run-as', quest.HUB, 'cat', 'files/museum.csv']:
            return reply(err='run-as: unknown package: ' + quest.HUB, code=1)
        if op == ['shell', 'run-as', quest.TERRA, 'cat', 'files/museum.csv']:
            return reply(err='run-as: unknown package: ' + quest.TERRA, code=1)
        if op == ['shell', 'run-as', quest.NACRE, 'cat', 'files/museum.csv']:
            if getattr(self, 'nacre_csv', ''):
                return reply(self.nacre_csv)
            return reply(err='run-as: unknown package: ' + quest.NACRE, code=1)
        if op == ['shell', 'run-as', quest.PACKAGE, 'cat', 'files/museum.csv']:
            return reply(self.csv) if self.csv else reply(err='No such file or directory', code=1)
        if op[0] == 'install':
            self.assertEqual(op[1], '-r')
            self.assertEqual(Path(op[2]).read_bytes(), self.binary)
            if self.install_error:
                return reply(err=self.install_error, code=1)
            self.running = False
            return reply('Performing Streamed Install\nSuccess\n')
        if op[0] == 'logcat':
            if self.drop:
                self.drop = False
                return reply(err='error: device offline', code=1)
            if self.crash:
                self.running = self.crash = False
                return reply('90.000 I OASIS : First stereo frame submitted\n101.000 E OASIS : OpenXR error')
            return reply('101.000 I OASIS : First stereo frame submitted')
        if op[:2] == ['shell', 'date']:
            return reply('100')
        if op[:2] == ['shell', 'pidof']:
            return reply('726') if self.running else reply(code=1)
        if op[:3] == ['shell', 'am', 'start']:
            self.assertEqual(op[-1], getattr(self, 'expected_package', quest.PACKAGE) + '/android.app.NativeActivity')
            self.running = True
            return reply('Status: ok')
        self.fail(str(op))

    def installs(self):
        return sum(c[3:4] == ['install'] for c in self.calls)

    def test_rubin_separate_usb_deployment(self):
        ws.git(self.root, 'switch', quest.BRANCH)
        (self.root / 'rubin').mkdir()
        (self.root / 'rubin/AndroidManifest.xml').write_text(
            '<manifest package="com.oasis.rubin.quest3s" android:versionName="1.1.0"/>')
        (self.root / quest.RUBIN_APK).write_bytes(self.binary)
        (self.root / quest.APK).write_bytes(b'unrelated')
        self.commit()
        ws.git(self.root, 'switch', 'integration')
        self.expected_package = quest.RUBIN
        job = quest.Deployment(self.progress.append, rubin=True)
        self.assertEqual(job.run(), 'v1.1.0')
        self.assertEqual(job.apk.name, 'Rubin.apk')
        self.assertEqual(self.installs(), 1)
        self.assertFalse(any('uninstall' in args for args in self.calls))

    def test_rubin_read_without_reinstall(self):
        self.race_csv = ''
        with self.assertRaises(quest.Retry):
            self.job.race_report()
        self.race_csv = ('RUBIN_02,1797770000,120,12000,24\n'
                         'sector,start_m,end_m,profile,level,scale,sky,layers,fx_taps,width,height,min_hz,max_hz,frames,'
                         'seconds,fps,late,p95_ms,p99_ms,worst_ms,cpu95_ms,gpu95_ms,post95_ms,triangles_eye,pauses,verdict\n'
                         '1,0.000,500.543,0,2,100,1,1,0,1680,1760,120.000,120.000,374,3.117,119.990,0,8.340,8.425,8.500,0.890,3.100,,21000,0,ok\n'
                         '2,500.543,1000.431,1,3,100,2,1,4,1680,1760,120.000,120.000,166,2.767,60.000,166,16.700,16.900,17.200,1.020,11.100,4.230,23450,0,saturated')
        self.assertIn('premier S2', self.job.race_report())
        path = quest.journal().with_name('quest3s-rubin.csv')
        self.assertEqual(path.read_text().strip(), self.race_csv)
        previous = path.read_bytes()
        valid = self.race_csv
        self.race_csv = valid.replace('2,500.543,', '2,398.432,')
        with self.assertRaises(RuntimeError):
            self.job.race_report()
        self.race_csv = valid + ',corrupted'
        with self.assertRaises(RuntimeError):
            self.job.race_report()
        self.assertEqual(path.read_bytes(), previous)
        self.assertEqual(self.installs(), 0)

    def test_nacre_starts_separate_package(self):
        ws.git(self.root, 'switch', quest.BRANCH)
        (self.root / 'android/AndroidManifest.xml').write_text(
            '<manifest package="com.oasis.nacre.quest3s" android:versionName="0.7.0"/>')
        self.commit()
        ws.git(self.root, 'switch', 'integration')
        self.expected_package = quest.NACRE
        self.assertEqual(self.job.run(), 'v0.7.0')
        self.assertTrue(any(c[3:] == ['shell', 'pidof', quest.NACRE] for c in self.calls))
        self.assertFalse(any('uninstall' in c for c in self.calls))

    def test_hub_starts_separate_package(self):
        ws.git(self.root, 'switch', quest.BRANCH)
        (self.root / 'android/AndroidManifest.xml').write_text(
            '<manifest package="com.oasis.hub.quest3s" android:versionName="0.9.0"/>')
        self.commit()
        ws.git(self.root, 'switch', 'integration')
        self.expected_package = quest.HUB
        self.assertEqual(self.job.run(), 'v0.9.0')
        self.assertTrue(any(c[3:] == ['shell', 'pidof', quest.HUB] for c in self.calls))
        self.assertFalse(any('uninstall' in c for c in self.calls))

    def test_strata(self):
        self.usb = 'device'
        with self.assertRaisesRegex(quest.Retry, 'Bench voxel'):
            self.job.strata()
        self.strata = ('OASIS_STRATES_01,1797780000,72,1mm\n'
                       'test,level,load,seconds,frames,fps,late,worst_ms,cpu_ms,gpu_ms,faces,triangles_per_eye,draws,edits,width,height,mg2_px,exit\n'
                       'facets,1,2,0.5010,24,47.90,20,26.000,1.030,,20,120,1,0,1680,1760,1.1,saturated')
        self.assertIn('1/3', self.job.strata())
        path = quest.journal().with_name('quest3s-strates.csv')
        self.strata = ('OASIS_STRATES_02,1797780000,72,1mm\n'
                       'test,level,load,seconds,frames,fps,late,worst_ms,cpu_ms,gpu_ms,faces,triangles_per_eye,draws,edits,width,height,mg2_px,removed_mm3,exit\n'
                       'tunnel,1,4,0.5010,24,47.90,20,26.000,1.030,1.041,20,120,1,96,1680,1760,1.1,3111111,saturated')
        self.assertIn('1/3', self.job.strata())
        self.assertIn('removed_mm3', path.read_text())
        self.strata = 'broken'
        with self.assertRaises(RuntimeError):
            self.job.strata()
        self.assertIn('saturated', path.read_text())
        self.assertFalse(self.installs())

    def test_terra_starts_separate_package(self):
        ws.git(self.root, 'switch', quest.BRANCH)
        (self.root / 'android/AndroidManifest.xml').write_text(
            '<manifest package="com.oasis.terra.quest3s" android:versionName="0.8.0"/>')
        self.commit()
        ws.git(self.root, 'switch', 'integration')
        self.expected_package = quest.TERRA
        self.assertEqual(self.job.run(), 'v0.8.0')
        self.assertTrue(any(c[3:] == ['shell', 'pidof', quest.TERRA] for c in self.calls))
        self.assertFalse(any('uninstall' in c for c in self.calls))

    def test_unplugged_then_permission_then_ok(self):
        for state in ('no devices found', 'device unauthorized', 'more than one device'):
            self.usb = state
            with self.assertRaises(quest.Retry):
                self.job.run()
            self.assertEqual(self.installs(), 0)
        self.usb = 'device'
        self.assertEqual(self.job.run(), 'v0.2.0')
        self.assertEqual(self.installs(), 1)
        self.assertEqual(ws.git(self.root, 'rev-parse', 'HEAD'), self.initial)
        self.assertFalse((self.root / 'android').exists())
        self.assertIn('First stereo frame', quest.journal().read_text(encoding='utf8'))
        self.assertEqual(self.progress.count('Actualisation…'), 1)

    def test_other_device_never_receives_apk(self):
        self.model, self.code = 'Pixel', 'other'
        with self.assertRaisesRegex(quest.Retry, 'Pixel'):
            self.job.run()
        self.assertEqual(self.installs(), 0)

    def test_reconnect_after_install(self):
        self.drop = True
        with self.assertRaises(quest.Retry):
            self.job.run()
        self.serial = 'two'
        with self.assertRaisesRegex(quest.Retry, 'changé'):
            self.job.run()
        self.serial = 'one'
        self.job.run()
        self.assertEqual(self.installs(), 1)
        self.assertEqual(self.progress.count('Démarrage…'), 1)

    def test_old_marker_does_not_mask_crash(self):
        self.crash = True
        with patch.object(quest.time, 'sleep'), self.assertRaisesRegex(quest.Retry, 'quitté'):
            self.job.run()
        self.job.run()
        self.assertEqual(self.installs(), 1)
        self.assertEqual(self.progress.count('Démarrage…'), 2)

    def test_running_game_and_signature_conflict(self):
        self.running = True
        with self.assertRaisesRegex(quest.Retry, 'sauvegarder'):
            self.job.run()
        self.assertEqual(self.installs(), 0)
        self.install_error = 'INSTALL_FAILED_UPDATE_INCOMPATIBLE'
        with self.assertRaisesRegex(RuntimeError, 'Signature'):
            self.job.run()
        self.assertFalse(any('uninstall' in c for c in self.calls))

    def test_offline_requires_explicit_ok(self):
        self.job.fetch()
        self.job.target = None
        ws.git(self.root, 'remote', 'set-url', 'origin', str(self.root / 'missing'))
        with self.assertRaisesRegex(quest.Retry, 'copie locale'):
            self.job.run()
        self.assertFalse(self.calls)
        self.assertEqual(self.job.run(), 'v0.2.0')
