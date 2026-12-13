#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Apply a hash-checked source update without replacing the workspace or Git index."""
import argparse,hashlib,json,os,shutil,tempfile,uuid
from datetime import datetime,timezone
from pathlib import Path,PurePosixPath

def digest(data):return hashlib.sha256(data).hexdigest()
def safe_path(root,name):
    relative=PurePosixPath(name)
    if relative.as_posix()!=name or not relative.parts or relative.is_absolute() or any(p in ('..','.git','workspace') for p in relative.parts):raise ValueError('Unsafe package path: '+name)
    path=root.joinpath(*relative.parts)
    for parent in (path,*path.parents):
        if parent==root:break
        if parent.is_symlink():raise ValueError('Refusing symlink: '+str(parent))
    return path

def apply(repo,package,check=False):
    repo=Path(repo).resolve();package=Path(package).resolve();manifest=json.loads((package/'manifest.json').read_text())
    if not isinstance(manifest,dict) or not {'files'}<=set(manifest)<= {'files','remove'} or not isinstance(manifest['files'],list) or not isinstance(manifest.get('remove',[]),list) or not (repo/'partitions.csv').is_file() or not (repo/'tools/config.py').is_file():raise ValueError('Expected an S3Key source checkout and source package')
    workspace=Path(os.environ.get('S3KEY_WORKSPACE',repo/'workspace')).expanduser().resolve()
    if workspace.is_relative_to(repo) and not workspace.is_relative_to(repo/'workspace'):raise ValueError('A workspace inside the checkout must be under workspace/')
    changes=[];seen=set()
    for row in manifest['files']:
        name=row['path']
        if name in seen:raise ValueError('Duplicate package path: '+name)
        seen.add(name);path=safe_path(repo,name);source=safe_path(package/'files',name)
        if not source.is_file() or digest(source.read_bytes())!=row['after']:raise ValueError('Corrupt package payload: '+name)
        current=digest(path.read_bytes()) if path.is_file() else None
        if current==row['after']:continue
        if current not in (row['before'] if isinstance(row['before'],list) else [row['before']]):raise ValueError('Source conflict, no files changed: '+name)
        changes.append((path,source,row['mode']))
    obsolete=[]
    for row in manifest.get('remove',[]):
        if row['path'] in seen:raise ValueError('Duplicate package path: '+row['path'])
        seen.add(row['path']);path=safe_path(repo,row['path'])
        if not path.exists():continue
        if not path.is_file() or digest(path.read_bytes()) not in (row['sha256'] if isinstance(row['sha256'],list) else [row['sha256']]):raise ValueError('Changed obsolete source retained, no files changed: '+row['path'])
        obsolete.append(path)
    if check:return len(changes),len(obsolete),None
    if not changes and not obsolete:return 0,0,None
    workspace.mkdir(parents=True,exist_ok=True);backup=workspace/'backups'/('source-'+datetime.now(timezone.utc).strftime('%Y%m%dT%H%M%SZ')+'-'+uuid.uuid4().hex[:8]);backup.mkdir(parents=True)
    temp=workspace/'env/tmp';temp.mkdir(parents=True,exist_ok=True);staged=[];applied=[]
    try:
        for path in [p for p,_,_ in changes]+obsolete:
            if path.is_file():destination=backup/path.relative_to(repo);destination.parent.mkdir(parents=True,exist_ok=True);shutil.copy2(path,destination)
        for path,source,mode in changes:
            fd,name=tempfile.mkstemp(prefix='source-',dir=temp);staged.append((path,Path(name),mode))
            with os.fdopen(fd,'wb') as f:f.write(source.read_bytes());f.flush();os.fsync(f.fileno())
            os.chmod(name,mode)
        for path,stage,mode in staged:
            path.parent.mkdir(parents=True,exist_ok=True);os.replace(stage,path);applied.append(path)
        for path in obsolete:path.unlink();applied.append(path)
    except BaseException:
        for path in reversed(applied):
            old=backup/path.relative_to(repo)
            if old.exists():shutil.copy2(old,path)
            elif path.exists():path.unlink()
        raise
    finally:
        for _,stage,_ in staged:
            if stage.exists():stage.unlink()
    for path in sorted({parent for p in obsolete for parent in p.parents if parent!=repo and parent.is_relative_to(repo)},key=lambda p:len(p.parts),reverse=True):
        if path!=repo and path.exists() and not any(path.iterdir()):path.rmdir()
    return len(changes),len(obsolete),backup

def main():
    p=argparse.ArgumentParser(description=__doc__);p.add_argument('--repo',type=Path,default=Path.cwd());p.add_argument('--package',type=Path,default=Path(__file__).resolve().parent);p.add_argument('--check',action='store_true');a=p.parse_args()
    try:changed,removed,backup=apply(a.repo,a.package,a.check)
    except (ValueError,OSError,KeyError) as error:raise SystemExit(str(error))
    print(('Checked' if a.check else 'Applied')+f': {changed} source files, {removed} obsolete paths')
    if backup:print('Backup:',backup)
if __name__=='__main__':main()
