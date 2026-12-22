"""Install the signed Quest build from Git. No checkout, SDK build or Tk calls."""
from datetime import datetime
import hashlib
import os
from pathlib import Path
import re
import shutil
import subprocess
import tempfile
import time
import urllib.request
import zipfile

import workshops as ws

BRANCH = 'team/quest3s'
REF = 'refs/remotes/origin/' + BRANCH
APK = 'android/test/OASIS-Quest3S.apk'
PACKAGE = 'com.oasis.maree.quest3s'
NACRE = 'com.oasis.nacre.quest3s'
TERRA = 'com.oasis.terra.quest3s'
HUB = 'com.oasis.arcade.quest3s'
LEGACY_HUB = 'com.oasis.hub.quest3s'
RUBIN = 'com.oasis.rubin.quest3s'
RUBIN_APK = 'android/test/Rubin.apk'
EDITIONS = (HUB, LEGACY_HUB, TERRA, NACRE, PACKAGE)
TOOLS = 'https://dl.google.com/android/repository/platform-tools-latest-windows.zip'
USB_HINT = ('Branche ton Quest 3S, quitte Quest Link et garde le casque éveillé. '
            'Accepte le débogage USB dans le casque, puis clique sur OK.')


class Retry(Exception):
    """The same worker job can be submitted again after the user's OK."""


def journal():
    return ws.ROOT / '.oasis-local' / 'quest3s.log'


def log(message):
    file = journal()
    file.parent.mkdir(parents=True, exist_ok=True)
    with file.open('a', encoding='utf-8') as stream:
        print(datetime.now().isoformat(timespec='seconds'), message, file=stream)


def manifest_at(target, rubin):
    folder = 'rubin' if rubin else 'android'
    return ws.git(ws.ROOT, 'show', f'{target}:{folder}/AndroidManifest.xml')


def revision(target, rubin=False):
    manifest = manifest_at(target, rubin)
    version = re.search(r'android:versionName="([0-9.]+)"', manifest)
    return 'v' + version[1] if version else target[:7]


def extract_apk(target, source=APK):
    # Git's text-mode helpers would corrupt a binary on Windows.
    blob = ws.git(ws.ROOT, 'rev-parse', '--verify', target + ':' + source)
    result = subprocess.run(['git', 'cat-file', 'blob', blob], cwd=ws.ROOT, env=ws.ENV,
                            creationflags=ws.FLAGS, capture_output=True, timeout=45)
    data = result.stdout
    if result.returncode or not data.startswith(b'PK'):
        raise RuntimeError('APK absent ou illisible sur la révision ' + target[:8])
    dest = journal().parent / 'quest3s'
    dest.mkdir(parents=True, exist_ok=True)
    apk = dest / Path(source).name
    temp = apk.with_suffix('.tmp')
    temp.write_bytes(data)
    try:
        if ws.git(ws.ROOT, 'hash-object', '--no-filters', str(temp)) != blob:
            raise RuntimeError('Contenu reçu différent du paquet Git.')
        with zipfile.ZipFile(temp) as archive:
            if not {'AndroidManifest.xml', 'lib/arm64-v8a/liboasis.so'} <= set(archive.namelist()) or archive.testzip():
                raise RuntimeError('APK ARM64 incomplet.')
        temp.replace(apk)
    finally:
        temp.unlink(missing_ok=True)
    log(f'APK {target} · {len(data)} octets · SHA256 {hashlib.sha256(data).hexdigest()}')
    return apk


def find_adb():
    base = Path(os.environ['LOCALAPPDATA'])
    cache = base / 'OASIS/Quest3S/google'
    for folder in (cache, os.getenv('ANDROID_SDK_ROOT'), os.getenv('ANDROID_HOME'), base / 'Android/Sdk'):
        if folder:
            adb = Path(folder) / 'platform-tools/adb.exe'
            if adb.is_file():
                return adb
    # Same cache as the original standalone deployer. Publish only a complete download.
    cache.mkdir(parents=True, exist_ok=True)
    log('Téléchargement des outils Android depuis Google')
    with tempfile.TemporaryDirectory(dir=cache) as work:
        dest = Path(work)
        with urllib.request.urlopen(TOOLS, timeout=45) as response, (dest / 'tools.zip').open('wb') as out:
            shutil.copyfileobj(response, out)
        with zipfile.ZipFile(dest / 'tools.zip') as archive:
            for name in ('adb.exe', 'AdbWinApi.dll', 'AdbWinUsbApi.dll'):
                archive.extract('platform-tools/' + name, dest)
        tools = cache / 'platform-tools'
        tools.mkdir(exist_ok=True)
        for name in ('AdbWinApi.dll', 'AdbWinUsbApi.dll', 'adb.exe'):
            (dest / 'platform-tools' / name).replace(tools / name)
    return tools / 'adb.exe'


class Deployment:
    def __init__(self, progress, rubin=False):
        self.rubin = rubin
        self.progress = progress
        self.target = self.apk = self.adb = self.serial = None
        self.warned = self.installed = self.started = False
        self.epoch = 0
        self.pid = ''
        self.first = True
        self.version = ''
        self.package = PACKAGE

    def stage(self, title):
        log(title)
        self.progress(title)

    def fetch(self):
        self.stage('Actualisation…')
        try:
            fetch = subprocess.run(['git', 'fetch', '--no-tags', '--no-write-fetch-head', '--refmap=',
                                    'origin', '+refs/heads/' + BRANCH + ':' + REF],
                                   cwd=ws.ROOT, env=ws.ENV, creationflags=ws.FLAGS,
                                   capture_output=True, timeout=45)
            if fetch.returncode:
                raise RuntimeError(fetch.stderr.decode('utf-8', 'replace')[-500:])
        except (subprocess.TimeoutExpired, RuntimeError) as error:
            log('Échec Git · ' + str(error))
            try:
                cached = ws.git(ws.ROOT, 'rev-parse', '--verify', REF)
                version = revision(cached, self.rubin)
            except RuntimeError:
                raise Retry('Git inaccessible. Vérifie le réseau puis clique sur OK pour réessayer.') from error
            self.target = cached
            raise Retry(f'Actualisation impossible. OK pour utiliser la copie locale {version} '
                        f'({cached[:7]}), Annuler pour ne rien envoyer.') from error
        self.target = ws.git(ws.ROOT, 'rev-parse', '--verify', REF)

    def call(self, *args, usb=False, timeout=12, optional=False):
        selector = ['-d'] if usb else ['-s', self.serial]
        try:
            result = subprocess.run([str(self.adb), *selector, *args], capture_output=True,
                                    timeout=timeout, creationflags=ws.FLAGS, encoding='utf-8', errors='replace')
        except subprocess.TimeoutExpired:
            raise Retry('ADB ne répond plus. ' + USB_HINT) from None
        text = result.stdout.strip()
        if not result.returncode:
            return text
        error = (result.stderr + '\n' + text).strip()
        if self.serial:
            error = error.replace(self.serial, '[Quest]')
        low = error.lower()
        log('ADB ' + args[0] + ' · ' + (error[-850:] or str(result.returncode)))
        if 'unauthorized' in low or 'authorizing' in low:
            raise Retry('Dans le casque, autorise le débogage USB de ce PC puis clique sur OK.')
        if 'more than one' in low:
            raise Retry('Plusieurs appareils Android USB. Garde uniquement le Quest puis clique sur OK.')
        if any(term in low for term in ('no device', 'not found', 'offline', 'disconnected', 'closed',
                                        'connection reset', 'transport error', 'cannot connect')):
            raise Retry(USB_HINT)
        if optional and not error:
            return ''
        if 'update_incompatible' in low or 'version_downgrade' in low:
            raise RuntimeError('Signature différente ou version plus récente sur le casque. '
                               'Installation existante conservée. Consulte le journal.')
        raise Retry((error[-300:] or 'Échec ADB') + '\nCorrige le problème puis clique sur OK.')

    def connect(self):
        self.stage('Connexion USB…')
        if self.call('get-state', usb=True) != 'device':
            raise Retry(USB_HINT)
        serial = self.call('get-serialno', usb=True)
        if not serial or serial == 'unknown':
            raise Retry(USB_HINT)
        if self.serial and self.serial != serial:
            raise Retry('Le casque a changé. Rebranche le premier Quest ou annule et relance.')
        self.serial = serial
        model = self.call('shell', 'getprop', 'ro.product.model')
        code = self.call('shell', 'getprop', 'ro.product.device')
        log(f'USB · {model} / {code}')
        if re.sub('[ _]', '', model.lower()) not in ('quest3s', 'metaquest3s') and code.lower() != 'panther':
            self.serial = None
            raise Retry(f'Appareil détecté · {model}. Branche ton Quest 3S puis clique sur OK.')

    def race_report(self):
        if not self.adb:
            self.adb = find_adb()
        self.connect()
        self.stage('Lecture du benchmark Rubin…')
        try:
            text = self.call('shell', 'run-as', RUBIN, 'cat', 'files/rubin.csv')
        except Retry as error:
            if any(t in str(error).lower() for t in ('unknown package', 'no such file', 'not installed')):
                raise Retry('Lance Benchmark dans Rubin puis clique sur OK après le premier palier.') from error
            raise
        rows = text.splitlines()
        header = ('sector,start_m,end_m,profile,level,scale,sky,layers,fx_taps,width,height,min_hz,max_hz,frames,'
                  'seconds,fps,late,p95_ms,p99_ms,worst_ms,cpu95_ms,gpu95_ms,post95_ms,triangles_eye,pauses,verdict')
        if len(rows) == 2 and rows[1] == header:
            raise Retry('Tour lancé. Attends les premiers 500 m puis clique sur OK.')
        if (len(text) > 12000 or not 3 <= len(rows) <= 26
                or not re.fullmatch(r'RUBIN_02,[0-9]{1,10},120,12000,24', rows[0]) or rows[1] != header):
            raise RuntimeError('Rapport incompatible. Déploie Rubin 1.1 et lance le tour de 12 km.')
        end = '0.000'
        failures = []
        for i, row in enumerate(rows[2:], 1):
            fields = row.split(',')
            if (len(fields) != 26 or fields[0] != str(i) or fields[1] != end
                    or fields[3] != str((i-1) % 3) or fields[5] not in ('70', '85', '100')
                    or fields[6] not in ('1', '2') or fields[7] not in ('1', '3')
                    or fields[8] not in ('0', '4', '8', '16', '32', '64', '128', '256')
                    or any(not re.fullmatch(r'[0-9]{1,9}(?:[.][0-9]{3})?', value)
                           for j, value in enumerate(fields[:-1]) if value or j not in (21, 22))
                    or fields[-1] not in ('ok', 'marginal', 'saturated', 'short', 'rate', 'cancel')):
                raise RuntimeError('Mesures Rubin invalides. Copie locale conservée.')
            end = fields[2]
            if fields[-1] == 'cancel':
                valid = i == len(rows)-2 and float(fields[1]) <= float(end) <= i*500+3
            else:
                valid = i*500 <= float(end) <= min(i*500+3, 12000)
            if not valid:
                raise RuntimeError('Tour Rubin discontinu. Copie locale conservée.')
            if fields[-1] == 'saturated':
                failures.append(fields)
        path = journal().with_name('quest3s-rubin.csv')
        tmp = path.with_suffix('.tmp')
        try:
            path.parent.mkdir(parents=True, exist_ok=True)
            tmp.write_text(text.rstrip() + chr(10), encoding='ascii')
            tmp.replace(path)
        except PermissionError as error:
            raise Retry('Ferme le rapport Rubin puis clique sur OK.') from error
        partial = len(rows) < 26 or rows[-1].endswith(',cancel')
        result = f'Rubin · {float(end)/1000:.2f} km' + (' · partiel' if partial else '')
        if failures:
            first = failures[0]
            result += f' · {len(failures)} saturés · premier S{first[0]} à {float(first[15]):.1f} ips'
        else:
            result += ' · saturation non confirmée'
        if any(row.endswith(',rate') for row in rows):
            result += ' · fréquence à vérifier'
        log(result + chr(10) + text)
        return result

    def strata(self):
        if not self.adb:
            self.adb = find_adb()
        self.connect()
        self.stage('Lecture du benchmark voxel…')
        try:
            text = self.call('shell', 'run-as', HUB, 'cat', 'files/strates.csv')
        except Retry as error:
            if any(term in str(error).lower() for term in ('unknown package', 'no such file', 'not installed')):
                raise Retry('Lance Bench voxel depuis le portail OASIS puis clique sur OK.') from error
            raise
        rows = text.splitlines()
        header = ('test,level,load,seconds,frames,fps,late,worst_ms,cpu_ms,gpu_ms,'
                  'faces,triangles_per_eye,draws,edits,width,height,mg2_px,exit')
        second = text.startswith('OASIS_STRATES_02,')
        if second:
            header = header.replace('mg2_px,exit', 'mg2_px,removed_mm3,exit')
        stages = 'relief|grain|tunnel' if second else 'facets|edits|light'
        sample = re.compile('(' + stages + r'),[0-9],[0-9]+,[0-9]+\.[0-9]+,[0-9]+,[0-9.]+,'
                            r'[0-9]+,[0-9.]+,[0-9.]+,[0-9.]*,(?:[0-9]+,){6}'
                            r'[0-9]+\.[0-9],' + (r'[0-9]+,' if second else '') +
                            r'(step|saturated|stall|guard|ceiling|cancel)')
        if (len(text) > 12000 or not 3 <= len(rows) <= 32
                or not re.fullmatch(r'OASIS_STRATES_0[12],[0-9]{1,10},72,1mm', rows[0])
                or rows[1] != header or not all(sample.fullmatch(row) for row in rows[2:])):
            raise RuntimeError('Rapport voxel non reconnu. Copie locale conservée.')
        path = journal().with_name('quest3s-strates.csv')
        tmp = path.with_suffix('.tmp')
        try:
            tmp.write_text(text.rstrip() + '\n', encoding='ascii')
            tmp.replace(path)
        except PermissionError as error:
            raise Retry('Ferme le rapport voxel puis clique sur OK.') from error
        saturated = sum(line.endswith(',saturated') for line in rows[2:])
        complete = rows[-1].startswith('tunnel,' if second else 'light,') and not rows[-1].endswith((',step', ',cancel'))
        result = f'Strates · {saturated}/3 saturés' + ('' if complete else ' · partiel')
        log(f'{result} · {path.name}\n{text}')
        return result

    def report(self):
        """Only read the last atomically published CSV. Do not touch the running game."""
        if not self.adb:
            self.adb = find_adb()
        self.connect()
        self.stage('Lecture du musée…')
        # Several standalone editions may be installed. Keep the newest completed tour.
        reports = []
        for package in EDITIONS:
            try:
                data = self.call('shell', 'run-as', package, 'cat', 'files/museum.csv')
            except Retry as error:
                if any(term in str(error).lower() for term in ('unknown package', 'no such file', 'not installed')):
                    continue
                raise
            stamp = re.search(r'^tour,([0-9]+),', data, re.MULTILINE)
            reports.append((int(stamp[1]) if stamp else 0, data))
        if not reports:
            raise Retry('Aucun rapport disponible. Termine la visite dans Musée Vulkan puis clique sur OK.')
        text = max(reports, key=lambda item: item[0])[1]
        rows = text.splitlines()
        calibration = text.startswith('OASIS_MUSEUM_06,')
        extended = calibration or text.startswith('OASIS_MUSEUM_04,')
        version, rooms = ('06', 8) if calibration else ('04', 10) if extended else ('03', 5)
        units = 'cups|butterflies|glass|draws|harmonics'
        if extended:
            units += '|fetches|mirrors|plants|ants|sources'
        metrics = 'triangles_per_view,active,' if extended else ''
        extra = r'[0-9.]+,[0-9.]+,' if extended else ''
        if calibration:
            units = 'mirror_views|ants|harmonics|sources|grid_side|area_pct|material_passes|layers'
            metrics += 'base_triangles,pixels_per_view,material_passes,layers,fragments_per_view,'
            # No synthetic zeros for old exhibits or a room skipped after restart.
            extra += r'(?:[0-9]+,[0-9.]+,[0-9]+,[0-9]+,[0-9.]+,|,,,,,)'
        summary = r'tour,[0-9]{1,10},(SATURATION|FAILED_NO_SATURATION|INCOMPLETE),([0-9]|10),'
        sample = re.compile(r'([1-9]|10),([0-9]|10),(' + units + r'),'
                            r'[0-9]+,[0-9]+,[0-9.]+,[0-9.]+,[0-9]+,[0-9.]+,[0-9.]+,[0-9.]*,'
                            + extra + r'(step|guard|saturated|ceiling|interrupted|error|timeout|restart)')
        if (len(text) > 48000 or not 3 <= len(rows) <= 3 + rooms * 11
                or rows[0] != f'OASIS_MUSEUM_{version},unix,verdict,saturated,rooms,width,height,target_hz'
                or not re.fullmatch(summary + str(rooms) + r',[0-9]+,[0-9]+,72', rows[1])
                or int(rows[1].split(',')[3]) > rooms
                or rows[2] != 'room,level,units,amount,frames,seconds,fps,late,worst_interval_ms,cpu_prepare_record_submit_ms,gpu_ms,' + metrics + 'exit'
                or any(not sample.fullmatch(line) or int(line.partition(',')[0]) > rooms for line in rows[3:])):
            raise RuntimeError('Rapport du musée non reconnu. Copie locale conservée.')
        path = journal().with_name('quest3s-musee.csv')
        tmp = path.with_suffix('.tmp')
        try:
            tmp.write_text(text + '\n', encoding='ascii')
            tmp.replace(path)
        except PermissionError as error:
            raise Retry('Ferme le rapport ouvert dans Windows puis clique sur OK.') from error
        fields = rows[1].split(',')
        stamp = datetime.fromtimestamp(int(fields[1])).strftime('%d/%m %H:%M')
        result = {'INCOMPLETE': 'Visite interrompue', 'FAILED_NO_SATURATION': 'Échec · aucune saturation',
                  'SATURATION': f'{fields[3]} salle(s) saturée(s) sur {rooms}'}[fields[2]]
        skipped = sum(line.endswith((',restart', ',error', ',timeout')) for line in rows[3:])
        if skipped:
            result += f' · {skipped} hors mesure'
        log(f'Musée · {stamp} · {result} · {path.name}\n{text}')
        return f'{stamp} · {result}'

    def process(self):
        pid = self.call('shell', 'pidof', self.package, optional=True)
        return pid if pid.isdigit() else ''

    def traces(self):
        filters = ['--pid=' + self.pid, '-s', 'OASIS:I', 'AndroidRuntime:E', 'libc:F'] if self.pid else ['-s', 'OASIS:I']
        lines = self.call('logcat', '-d', '-v', 'epoch', '-T', str(self.epoch) + '.000', *filters)
        return '\n'.join(line for line in lines.splitlines()
                         if line.split() and line.split()[0].partition('.')[0].isdigit()
                         and int(line.split()[0].partition('.')[0]) >= self.epoch)

    def wait_frame(self):
        self.stage('Attente de la stéréo…')
        start = time.monotonic()
        previous = ''
        while time.monotonic() - start < 90:
            pid = self.process()
            if pid:
                self.pid = pid
            lines = self.traces()
            if lines and lines != previous:
                log(lines[len(previous):].strip() if lines.startswith(previous) else lines)
                previous = lines
            if pid and 'First stereo frame submitted' in lines:
                return
            if not pid and (self.pid or time.monotonic() - start > 10):
                self.started = False
                raise Retry('Le jeu a quitté avant la première image. OK pour le relancer sans réinstaller.')
            time.sleep(1)
        raise Retry('APK installé. Aucune image confirmée. Réveille le casque puis OK pour reprendre la vérification.')

    def run(self):
        if self.first:
            file = journal()
            if file.exists() and file.stat().st_size > 1024 * 1024:
                file.replace(file.with_suffix('.previous.log'))
            log('--- Déploiement OASIS Quest 3S ---')
            self.first = False
        try:
            if not self.target:
                self.fetch()
            if not self.apk:
                self.version = revision(self.target, self.rubin)
                manifest = manifest_at(self.target, self.rubin)
                name = re.search(r'\bpackage="([^"]+)"', manifest)
                self.package = name[1] if name else PACKAGE
                if self.package not in ((RUBIN,) if self.rubin else EDITIONS):
                    raise RuntimeError("Édition Quest inconnue. Actualise le lanceur avant installation.")
                log('Application · ' + self.package)
                self.apk = extract_apk(self.target, RUBIN_APK if self.rubin else APK)
            if not self.adb:
                self.stage('Préparation ADB…')
                self.adb = find_adb()
            self.connect()
            if not self.installed:
                if not self.warned and self.process():
                    # Android may retain the process after NativeActivity finishes.
                    self.warned = True
                    raise Retry('OASIS est encore en mémoire. Si tu joues, quitte la partie pour sauvegarder. '
                                'OK installe la mise à jour et ferme la session restante.')
                self.stage('Installation ' + self.version + '…')
                result = self.call('install', '-r', str(self.apk), timeout=120)
                log(result)
                if 'Success' not in result.splitlines():
                    raise Retry('Installation non confirmée. Vérifie le casque puis clique sur OK.')
                self.installed = True
            if not self.started:
                self.stage('Démarrage…')
                self.pid = ''
                stamp = self.call('shell', 'date', '+%s')
                if not stamp.isdigit():
                    raise Retry('Horloge du casque indisponible. Réessaie avec OK.')
                self.epoch = int(stamp)
                result = self.call('shell', 'am', 'start', '-W', '-n', self.package + '/android.app.NativeActivity', timeout=50)
                log(result)
                if 'Error:' in result or 'Status: ok' not in result:
                    raise Retry('Android ne confirme pas le lancement. OK pour relancer.')
                self.started = True
            self.wait_frame()
            log('Première image stéréo confirmée · ' + self.version)
            return self.version
        except (OSError, subprocess.SubprocessError, zipfile.BadZipFile, KeyError) as error:
            log('Erreur · ' + str(error))
            self.adb = None
            raise Retry(str(error)[:250] + '\nOK pour reprendre.') from error
        except (Retry, RuntimeError) as error:
            log('Interruption · ' + str(error))
            raise
