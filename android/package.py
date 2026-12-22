"""Package a self-contained NativeActivity without Gradle. Run from repository root."""
import os
import sys
import platform
import subprocess
import zipfile
import zlib
from pathlib import Path

root = Path(__file__).resolve().parents[1]
os.chdir(root)
sdk = Path(os.environ.get('ANDROID_HOME', os.environ.get('ANDROID_SDK_ROOT', '')))
ndk = Path(os.environ.get('ANDROID_NDK_HOME', sdk / 'ndk/27.3.13750724'))
tools = Path(os.environ.get('BUILD_TOOLS', sdk / 'build-tools/35.0.0'))
android_jar = Path(os.environ.get('ANDROID_JAR', sdk / 'platforms/android-35/android.jar'))
rubin = '--rubin' in sys.argv
out = root / ('build/rubin' if rubin else 'build/android')
manifest = 'rubin/AndroidManifest.xml' if rubin else 'android/AndroidManifest.xml'
host = {'Windows':'windows-x86_64', 'Linux':'linux-x86_64', 'Darwin':'darwin-x86_64'}[platform.system()]
suffix = '.exe' if os.name=='nt' else ''
def run(*args):
    subprocess.run([str(x) for x in args], check=True)
def tool(name):
    return tools / (name + suffix)
def sign(*args):
    run('java','-jar', tools/'lib/apksigner.jar', *args)

if not android_jar.is_file() or not (ndk/'build/cmake/android.toolchain.cmake').exists():
    raise SystemExit('Set ANDROID_HOME, install platform 35, build-tools 35.0.0 and NDK 27.3.13750724.')
out.mkdir(exist_ok=True, parents=True)
if not os.environ.get('OASIS_PRECONFIGURED'):
    run('cmake','-S','.', '-B', out, '-G','Ninja', '-DCMAKE_BUILD_TYPE=Release',
        '-DCMAKE_TOOLCHAIN_FILE='+str(ndk/'build/cmake/android.toolchain.cmake'),
        '-DANDROID_ABI=arm64-v8a','-DANDROID_PLATFORM=android-29','-DANDROID_STL=c++_static',
        '-DANDROID_SUPPORT_FLEXIBLE_PAGE_SIZES=ON','-DTORQUE_VK_XR=ON','-DOASIS_RUBIN='+('ON' if rubin else 'OFF'))
run('cmake','--build',out,'--target','TorqueVkXR','--parallel','4')
strip = ndk / 'toolchains/llvm/prebuilt' / host / 'bin' / ('llvm-strip'+suffix)
run(strip,'--strip-unneeded','-o',out/'oasis-stripped.so',out/'liboasis.so')
unsigned = out/'unsigned.apk'
aligned = out/'aligned.apk'
apk = root/'build'/('Rubin.apk' if rubin else 'OASIS-Quest3S.apk')
run(tool('aapt2'),'link','-o',unsigned,'-I',android_jar,'--manifest',manifest)
with zipfile.ZipFile(unsigned,'a',compression=zipfile.ZIP_DEFLATED) as z:
    z.write(out/'oasis-stripped.so','lib/arm64-v8a/liboasis.so')
    z.write('android/NOTICE.txt','assets/NOTICE.txt')
    if not rubin:
        z.writestr('assets/red.mesh',zlib.decompress(Path('nacre/red.bin').read_bytes()))
        z.write('museum/guide.adpcm','assets/guide.adpcm')
run(tool('zipalign'),'-f','-P','16','4',unsigned,aligned)
# A local development identity, never stored in the repository or installer.
key = Path(os.environ.get('RUBIN_DEBUG_KEY',Path.home()/'.android/rubin-test.p12') if rubin
           else os.environ.get('OASIS_DEBUG_KEY',Path.home()/'.android/oasis-arcade-test.p12'))
if not key.is_file():
    key.parent.mkdir(exist_ok=True, parents=True)
    run('keytool','-genkeypair','-noprompt','-keystore',key,'-storetype','PKCS12',
        '-alias','oasis-test','-keyalg','RSA','-keysize','3072','-validity','3650',
        '-dname','CN=OASIS Quest 3S Test','-storepass','android','-keypass','android')
    if os.name!='nt': key.chmod(0o600)
sign('sign','--ks',key,'--ks-key-alias','oasis-test','--ks-pass','pass:android',
     '--min-sdk-version','24','--v2-signing-enabled','true','--v3-signing-enabled','true','--v4-signing-enabled','false','--out',apk,aligned)
sign('verify','--min-sdk-version','24','--verbose','--print-certs',apk)
run(tool('zipalign'),'-c','-P','16','4',apk)
print(apk)
