"""Exercise the shipped CLI with a loopback service and disposable browser data."""
import fcntl
import hashlib
import http.server
import json
import os
from pathlib import Path
import sqlite3
import ssl
import subprocess
import sys
import tempfile
import threading
from contextlib import contextmanager

app = Path(sys.argv[1]).resolve()


def run(*args):
    return subprocess.run(args, check=True, capture_output=True, timeout=12).stdout


def cli(*args, error=None):
    result = subprocess.run([app, *args, '--json'], capture_output=True, timeout=15)
    if error is not None:
        assert result.returncode == 1 and not result.stdout, result
        message = json.loads(result.stderr)['error']
        assert error.lower() in message.lower(), message
        return
    assert result.returncode == 0 and not result.stderr, result
    return json.loads(result.stdout)


@contextmanager
def device(ca=False, san='IP:127.0.0.1,DNS:localhost'):
    run('openssl', 'req', '-x509', '-newkey', 'rsa:2048', '-nodes',
        '-keyout', 'key.pem', '-out', 'site.pem', '-days', '2', '-subj', '/CN=test.home.arpa',
        '-addext', 'subjectAltName=' + san, '-addext', 'basicConstraints=critical,CA:' + str(ca).upper())
    der = ssl.PEM_cert_to_DER_cert(Path('site.pem').read_text())
    ctx = ssl.SSLContext(ssl.PROTOCOL_TLS_SERVER)
    ctx.load_cert_chain('site.pem', 'key.pem')
    with http.server.HTTPServer(('127.0.0.1', 0), http.server.BaseHTTPRequestHandler) as server:
        server.socket = ctx.wrap_socket(server.socket, server_side=True)
        thread = threading.Thread(target=server.serve_forever, args=(0.02,), daemon=True)
        thread.start()
        try:
            yield f'https://127.0.0.1:{server.server_port}', hashlib.sha256(der).hexdigest(), der
        finally:
            server.shutdown()
            thread.join()


def damaged_records(records, sha, which):
    """Damaged records are named and skipped, and block nothing else."""
    good = (records/f'chromium_{sha}.json').read_text()
    bad = {
        f'chromium_{"11"*32}.json': 'not JSON',
        f'chromium_{"22"*32}.json': json.dumps(json.loads(good) | {'origin': 'ftp://localhost'}),
        f'chromium_{"33"*32}.json': json.dumps(json.loads(good) | {'der': ''}),
        # A sound record under another certificate's name proves nothing.
        f'chromium_{"44"*32}.json': good,
    }
    for name, text in bad.items():
        (records/name).write_text(text)
    (records/f'chromium_{"55"*32}.json').write_text(good)
    (records/f'chromium_{"55"*32}.json').chmod(0)
    if os.geteuid() != 0:  # root reads any file
        bad[f'chromium_{"55"*32}.json'] = good
    result = subprocess.run([app, 'list', '--json'], capture_output=True, timeout=15)
    assert result.returncode == 0, result
    assert [r['sha256'] for r in json.loads(result.stdout)] == [sha], result.stdout
    named = {r['file']: r['problem'] for r in json.loads(result.stderr)['damaged']}
    if os.geteuid() == 0:
        named.pop(str(records/f'chromium_{"55"*32}.json'), None)
    assert set(named) == {str(records/name) for name in bad}, named
    assert not any('HTTPS' in problem for problem in named.values()), named
    # In words too, naming every file.
    result = subprocess.run([app, 'list'], capture_output=True, timeout=15, text=True)
    assert result.returncode == 0 and sha in result.stdout
    assert all(str(records/name) in result.stderr for name in bad), result.stderr
    # The one behind a damaged record can't be removed here, and says so.
    cli('remove', '--target', 'chromium', '--sha256', '11'*32, error=f'chromium_{"11"*32}.json')
    cli('remove', '--target', 'chromium', '--sha256', '66'*32, error='No matching')
    cli('remove', *which)
    for file in records.iterdir():
        file.unlink()


def profile(folder):
    folder.mkdir(parents=True)
    db = sqlite3.connect(folder/'ServerCertificate')
    with db:
        db.executescript("""
            CREATE TABLE meta(key LONGVARCHAR NOT NULL UNIQUE PRIMARY KEY, value LONGVARCHAR);
            INSERT INTO meta VALUES('version', '1'),('last_compatible_version', '1');
            CREATE TABLE certificates(sha256hash_hex TEXT PRIMARY KEY,der_cert BLOB NOT NULL,trust_settings BLOB NOT NULL);
        """)
    return db


def test(home):
    os.chdir(home)
    os.environ.update(HOME=str(home), XDG_CONFIG_HOME=str(home/'.config'),
                      XDG_DATA_HOME=str(home/'.local/share'), XDG_CACHE_HOME=str(home/'.cache'),
                      PATH=f'{home}:{os.environ["PATH"]}')
    for var in ('DISPLAY', 'WAYLAND_DISPLAY'):
        os.environ.pop(var, None)
    for name in ('chromium', 'opera', 'firefox', 'zen-browser', 'ladybird', 'forest-browser'):
        (home/name).symlink_to('/usr/bin/true')
    apps = home/'.local/share/applications'
    apps.mkdir(parents=True)
    for name in ('forest', 'duplicate', 'hidden', 'unrelated', 'missing'):
        exe = 'no-browser-here' if name == 'missing' else 'forest-browser'
        label = 'Forest' if name in ('forest', 'duplicate') else name
        category = 'Utility' if name == 'unrelated' else 'WebBrowser'
        (apps/f'{name}.desktop').write_text(
            f'[Desktop Entry]\nName={label}\nType=Application\nExec={exe} %U\nIcon=forest\n'
            f'Categories=Network;{category};\nHidden={str(name=="hidden").lower()}\n')
    opera = profile(home/'.config/opera')
    root = home/'.config/chromium'
    first = profile(root/'Default')
    other = profile(root/'Profile 2')
    nss = home/'.pki/nssdb'
    nss.mkdir(parents=True)
    db = f'sql:{nss}'
    run('certutil', '-d', db, '-N', '--empty-password')
    targets = {t['id']: t for t in cli('targets')}
    assert targets['opera']['ready'] and targets['opera']['database'].endswith('opera/ServerCertificate')
    for name in ('firefox', 'zen', 'ladybird'):
        assert not targets[name]['ready'] and targets[name]['reason'] and not targets[name]['database']
    assert len([t for t in targets.values() if t['name'] == 'Forest' and not t['ready']]) == 1
    assert all('desktop-'+n not in targets for n in ('hidden', 'unrelated', 'missing'))
    assert cli('notify') == dict(enabled=False, sent=False)
    assert targets['chromium-2']['ready'] and targets['shared-nss']['database'] == str(nss/'cert9.db')
    cli('inspect', 'http://localhost', error='HTTPS')
    cli('inspect', 'https://name:secret@localhost', error='credentials')
    cli('inspect', 'https://localhost:65536', error='credentials')
    assert cli('list') == []
    with device() as (url, sha, der):
        details = cli('inspect', url + '/private?key=token')
        assert details['origin'] == url and details['sha256'] == sha and not details['problem'], details
        assert details['selfSigned'] and not details['sharedOnly']
        which = ('--target', 'chromium', '--sha256', sha)
        cli('install', url, '--target', 'chromium', '--sha256', '00'*32, error='mismatch')
        cli('install', url, '--target', 'shared-nss', '--sha256', sha, error='compatible')
        # The presence of a socket or a recycled lock PID says nothing about
        # the specific profile database. A real conflicting lock must block it.
        (root/'SingletonSocket').touch()
        (root/'SingletonLock').symlink_to(f'old-host-{os.getpid()}')
        with (root/'Default/ServerCertificate').open('r+b') as handle:
            fcntl.lockf(handle, fcntl.LOCK_SH, 510, 1073741826)
            locked = {t['id']: t for t in cli('targets')}
            assert locked['chromium']['running'] and locked['chromium']['lockPid'] == os.getpid()
            assert not locked['chromium-2']['running']
            cli('install', url, *which, error='close all windows')
        released = {t['id']: t for t in cli('targets')}
        assert not released['chromium']['running'] and released['chromium']['lockPid'] == 0
        assert (root/'SingletonSocket').exists() and (root/'SingletonLock').is_symlink()
        with first:
            first.execute("UPDATE meta SET value='2' WHERE key='version'")
        cli('install', url, *which, error='unsupported')
        with first:
            first.execute("UPDATE meta SET value='1' WHERE key='version'")
        assert cli('list') == []
        assert not first.execute('SELECT * FROM certificates').fetchall()
        assert cli('install', url, *which)['sha256'] == sha
        assert first.execute('SELECT * FROM certificates').fetchall() == [(sha, der, bytes.fromhex('0a020803'))]
        assert not other.execute('SELECT * FROM certificates').fetchall()
        assert cli('list')[0]['sha256'] == sha
        state = cli('audit', '--local')[0]
        assert state['store'] == 'present' and state['server'] == 'unchecked' and not state['attention']
        assert state['days'] <= 2
        with (root/'Default/ServerCertificate').open('r+b') as handle:
            fcntl.lockf(handle, fcntl.LOCK_SH, 510, 1073741826)
            assert cli('audit', '--local')[0]['store'] == 'unchecked'
        cli('install', url, '--target', 'ladybird', '--sha256', sha, error='Ladybird')
        alt = ('--target', 'opera', '--sha256', sha)
        cli('install', url, *alt)
        results = cli('audit')
        assert len(results) == 2 and all(r['store'] == 'present' and r['server'] == 'match' for r in results)
        assert results[0]['checkedAt'] == results[1]['checkedAt']
        cli('remove', *alt)
        assert not opera.execute('SELECT * FROM certificates').fetchall()
        with opera:
            opera.execute("UPDATE meta SET value='7' WHERE key='version'")
        assert not next(t for t in cli('targets') if t['id'] == 'opera')['ready']
        cli('install', url, *alt, error='unsupported')
        with first:
            first.execute('DELETE FROM certificates')
        missing = cli('audit')[0]
        assert missing['store'] == 'missing' and missing['server'] == 'match' and missing['attention']
        assert cli('install', url, *which)['sha256'] == sha
        assert cli('audit', '--local')[0]['store'] == 'present'
        cli('install', url, *which, error='Dashboard')
        with first:
            first.execute("UPDATE certificates SET trust_settings=x'0a020802'")
        assert cli('audit')[0]['store'] == 'changed'
        cli('install', url, *which, error='Dashboard')
        cli('remove', *which, error='changed')
        assert first.execute('SELECT trust_settings FROM certificates').fetchone()[0] == bytes.fromhex('0a020802')
        with first:
            first.execute("UPDATE certificates SET trust_settings=x'0a020803'")
        damaged_records(home/'.local/share/omacertinstall/records', sha, which)
        assert not first.execute('SELECT * FROM certificates').fetchall()
        assert cli('list') == []
        with first:
            first.execute("INSERT INTO certificates VALUES(?,?,x'0a020802')", (sha, der))
        cli('install', url, *which, error='unchanged')
        cli('remove', *which, error='No matching')
    with device(san='DNS:wrong.example') as (url, sha, _):
        cli('install', url, '--target', 'chromium', '--sha256', sha, error='alternative name')
    with device(ca=True) as (url, sha, der):
        assert cli('inspect', url)['sharedOnly']
        cli('install', url, '--target', 'chromium', '--sha256', sha, error='compatible')
        which = ('--target', 'shared-nss', '--sha256', sha)
        cli('install', url, *which)
        assert cli('audit')[0]['store'] == 'present'
        nickname = 'OmaCertInstall-' + sha
        assert run('certutil', '-d', db, '-L', '-n', nickname, '-r') == der
        assert b'P,,' in run('certutil', '-d', db, '-L')
        cli('remove', *which)
        assert nickname.encode() not in run('certutil', '-d', db, '-L')
        run('certutil', '-d', db, '-A', '-t', ',,', '-n', 'Existing', '-i', 'site.pem')
        cli('install', url, *which, error='already contains')
        assert b'Existing' in run('certutil', '-d', db, '-L')
    assert cli('list') == []
    opera.close()
    first.close()
    other.close()


if __name__ == '__main__':
    with tempfile.TemporaryDirectory() as tmp:
        test(Path(tmp))
