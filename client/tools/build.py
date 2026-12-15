#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
import argparse,json,os,shutil,subprocess,zipfile
from pathlib import Path
ROOT=Path(__file__).resolve().parents[1]
WORKSPACE=Path(os.environ.get('S3KEY_WORKSPACE',ROOT/'workspace')).expanduser().resolve()
BUILD=WORKSPACE/'build/client'
def environment():
    if WORKSPACE==ROOT or WORKSPACE in ROOT.parents:raise ValueError('Workspace cannot contain the client source')
    if WORKSPACE.is_relative_to(ROOT) and not WORKSPACE.is_relative_to(ROOT/'workspace'):raise ValueError('A workspace inside the client source must be under workspace/')
    for name in ('build/client','packages','env/tmp','env/pycache','deps/pub-cache','deps/gradle'):(WORKSPACE/name).mkdir(parents=True,exist_ok=True)
    env=dict(os.environ,S3KEY_WORKSPACE=str(WORKSPACE),PUB_CACHE=str(WORKSPACE/'deps/pub-cache'),GRADLE_USER_HOME=str(WORKSPACE/'deps/gradle'),PYTHONPYCACHEPREFIX=str(WORKSPACE/'env/pycache'),FLUTTER_SUPPRESS_ANALYTICS='true')
    for name in ('TMPDIR','TMP','TEMP'):env[name]=str(WORKSPACE/'env/tmp')
    return env
def project(env):
    flutter=shutil.which('flutter')
    if not flutter:raise RuntimeError('Install Flutter and add flutter to PATH')
    target=BUILD/'project';target.mkdir(parents=True,exist_ok=True)
    subprocess.run([flutter,'create','--overwrite','--no-pub','--platforms=linux,android','--org','rocks.halhadus','--project-name','s3key_client',str(target)],env=env,check=True)
    shutil.copy2(ROOT/'pubspec.yaml',target/'pubspec.yaml')
    if (ROOT/'pubspec.lock').is_file():shutil.copy2(ROOT/'pubspec.lock',target/'pubspec.lock')
    for name in ('lib','bin','test','assets'):
        if (target/name).exists():shutil.rmtree(target/name)
        shutil.copytree(ROOT/name,target/name)
    (target/'analysis_options.yaml').unlink(missing_ok=True);shutil.copytree(ROOT/'platforms/android',target/'android',dirs_exist_ok=True)
    generated=target/'android/app/src/main/kotlin/rocks/halhadus/s3key_client'
    if generated.exists():shutil.rmtree(generated)
    linux=target/'linux/CMakeLists.txt';linux.write_text(linux.read_text().replace('rocks.halhadus.s3key_client','rocks.halhadus.s3key'))
    runner=target/'linux/runner/my_application.cc';runner.write_text(runner.read_text().replace('s3key_client','S3Key'))
    subprocess.run([flutter,'pub','get'],cwd=target,env=env,check=True);return flutter,target
def main():
    parser=argparse.ArgumentParser();parser.add_argument('command',choices=['linux','android','check','extension']);parser.add_argument('--debug',action='store_true');args=parser.parse_args();env=environment()
    version=next(line.split(':',1)[1].strip().split('+')[0] for line in (ROOT/'pubspec.yaml').read_text().splitlines() if line.startswith('version:'))
    if args.command=='extension':
        extension_version=json.loads((ROOT/'extension/manifest.json').read_text())['version'];output=WORKSPACE/'packages'/('s3key-firefox-'+extension_version+'.zip')
        with zipfile.ZipFile(output,'w',zipfile.ZIP_DEFLATED) as archive:
            for path in sorted((ROOT/'extension').iterdir()):
                if path.is_file():archive.write(path,path.name)
        print(output);return
    if args.command=='android' and not args.debug and not all(env.get(name) for name in ('S3KEY_ANDROID_KEYSTORE','S3KEY_ANDROID_STORE_PASSWORD','S3KEY_ANDROID_KEY_ALIAS','S3KEY_ANDROID_KEY_PASSWORD')):raise RuntimeError('Configure the Android release signing key or use --debug')
    flutter,target=project(env)
    if args.command=='check':
        subprocess.run([flutter,'analyze'],cwd=target,env=env,check=True);subprocess.run([flutter,'test'],cwd=target,env=env,check=True)
        node=shutil.which('node')
        if node:subprocess.run([node,str(ROOT/'test/extension_test.js')],env=env,check=True)
        return
    mode='debug' if args.debug else 'release';subprocess.run([flutter,'build','linux' if args.command=='linux' else 'apk','--'+mode,'--no-pub'],cwd=target,env=env,check=True)
    if args.command=='android':
        output=WORKSPACE/'packages'/('s3key-client-'+version+'-'+mode+'.apk');shutil.copy2(target/('build/app/outputs/flutter-apk/app-'+mode+'.apk'),output);print(output);return
    matches=list((target/'build/linux').glob('*/'+mode+'/bundle'))
    if len(matches)!=1:raise RuntimeError('Linux bundle was not produced')
    destination=BUILD/'linux'
    if destination.exists():shutil.rmtree(destination)
    shutil.copytree(matches[0],destination);(destination/'s3key_client').rename(destination/'s3key-client')
    for name in ('LICENSE','NOTICE'):shutil.copy2(ROOT/name,destination/name)
    dart=Path(flutter).parent/'dart';host=BUILD/'native-host'
    (host/'bin').mkdir(parents=True,exist_ok=True);(host/'lib/core').mkdir(parents=True,exist_ok=True)
    shutil.copy2(ROOT/'bin/native_host.dart',host/'bin/native_host.dart');shutil.copy2(ROOT/'lib/core/private_socket.dart',host/'lib/core/private_socket.dart')
    (host/'pubspec.yaml').write_text("name: s3key_native_host\npublish_to: none\nenvironment:\n  sdk: '>=3.13.0 <4.0.0'\ndependencies:\n  ffi: ^2.1.0\n")
    subprocess.run([str(dart),'pub','get'],cwd=host,env=env,check=True)
    subprocess.run([str(dart),'compile','exe','bin/native_host.dart','-o',str(destination/'native-host')],cwd=host,env=env,check=True)
    print(destination)
if __name__=='__main__':
    try:main()
    except (RuntimeError,ValueError) as error:raise SystemExit(str(error))
