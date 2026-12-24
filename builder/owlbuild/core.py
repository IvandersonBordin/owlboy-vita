"""Build pipeline shared by the command line and (later) the window: check the player's Owlboy folder, fetch pinned public tools, decompile and
translate the game on this machine, compile the result for the Vita, make owlboy.vpk and the data folder. Standard library only; the same code
runs on Linux and Windows (no bash, no symlinks needed, no Pillow)."""
import contextlib, hashlib, io, multiprocessing, os, pathlib, platform, re, runpy, shlex, shutil, subprocess, sys, tarfile, threading, time
import ssl, urllib.request, zipfile

from . import art, pins
from .strings import INSTALL, t

FROZEN = getattr(sys, "frozen", False)
HERE = pathlib.Path(getattr(sys, "_MEIPASS", None) or pathlib.Path(__file__).resolve().parent.parent)   # the builder folder
IS_WIN = os.name == "nt"
PLAT = "windows" if IS_WIN else "linux"
EXE = ".exe" if IS_WIN else ""

# Fraction of the progress bar of each step.
WEIGHTS = [("verify", 0.01), ("tools", 0.09), ("decomp", 0.04), ("translate", 0.04), ("compile", 0.62), ("link", 0.03), ("data", 0.17)]
TITLE_ID = "OWLB00001"
NEED_GB = 4   # free space wanted on the cache drive (first run); keep in step with the "first_time" text in strings.py


def kill_tree(p):
    """Ends a program and everything it started (ninja's compilers would otherwise keep running after Cancel)."""
    if p.poll() is not None:
        return
    with contextlib.suppress(Exception):
        if IS_WIN:
            subprocess.run(["taskkill", "/T", "/F", "/PID", str(p.pid)], capture_output=True, creationflags=0x08000000, timeout=20)
        else:
            import signal
            os.killpg(p.pid, signal.SIGKILL)   # run() starts each program in its own session
    with contextlib.suppress(Exception):
        p.kill()


class BuildError(Exception):
    def __init__(self, key, **kw):
        self.key, self.kw = key, kw
        super().__init__(t(key, **kw))


class Cancelled(Exception):
    pass


def proc_start(pid):
    """A string that identifies when process pid started, "" if that cannot be known here, None if there is no such process."""
    try:
        if IS_WIN:
            import ctypes
            from ctypes import wintypes
            k = ctypes.windll.kernel32
            k.OpenProcess.restype = wintypes.HANDLE
            h = k.OpenProcess(0x1000, False, pid)   # PROCESS_QUERY_LIMITED_INFORMATION
            if not h:
                return None
            try:
                c, e, kt, ut = (wintypes.FILETIME() for _ in range(4))
                if not k.GetProcessTimes(h, ctypes.byref(c), ctypes.byref(e), ctypes.byref(kt), ctypes.byref(ut)):
                    return ""
                return str((c.dwHighDateTime << 32) | c.dwLowDateTime)
            finally:
                k.CloseHandle(h)
        os.kill(pid, 0)
        with contextlib.suppress(OSError, IndexError):
            return pathlib.Path(f"/proc/{pid}/stat").read_text().rsplit(")", 1)[1].split()[19]   # field 22: start time in ticks
        return ""
    except ProcessLookupError:
        return None
    except PermissionError:   # exists, owned by someone else
        return ""
    except OSError:
        return None


class CacheLock:
    """One builder per cache folder. The lock file holds the process id and start time; a lock whose process is gone (or whose id
    was reused by another program) is taken over."""
    def __init__(self, path):
        self.path = pathlib.Path(path)
        self.mine = False

    def __enter__(self):
        me = f"{os.getpid()} {proc_start(os.getpid()) or ''}"
        for _ in range(3):
            try:
                fd = os.open(self.path, os.O_CREAT | os.O_EXCL | os.O_WRONLY)
            except FileExistsError:
                try:
                    pid_s, _, start = self.path.read_text().strip().partition(" ")
                    now = proc_start(int(pid_s))
                except (OSError, ValueError):
                    now = None   # unreadable or damaged: stale
                else:
                    if now is not None and (not start or not now or now == start) and int(pid_s) != os.getpid():
                        raise BuildError("err_lock", pid=pid_s, path=self.path)
                with contextlib.suppress(FileNotFoundError):
                    self.path.unlink()
                continue
            with os.fdopen(fd, "w") as f:
                f.write(me + "\n")
            self.mine = True
            return self
        raise BuildError("err_lock", pid="?", path=self.path)

    def __exit__(self, *a):
        if self.mine:
            with contextlib.suppress(OSError):
                self.path.unlink()


def digest(path, algo=None):
    h = hashlib.new(algo or "sha256")
    with open(path, "rb") as f:
        for chunk in iter(lambda: f.read(1 << 20), b""):
            h.update(chunk)
    return h.hexdigest()


def _algo(expected):
    return "sha512" if len(expected) == 128 else "sha256"


def find_ci(folder, name):
    """Case-insensitive lookup of a relative path (Windows copies are often upper case, Linux is case sensitive)."""
    p = pathlib.Path(folder)
    for part in pathlib.PurePosixPath(name).parts:
        found = None
        try:
            for c in p.iterdir():
                if c.name.lower() == part.lower():
                    found = c
                    break
        except OSError:
            return None
        if found is None:
            return None
        p = found
    return p


def check_platform():
    m = platform.machine().lower()
    if m not in ("x86_64", "amd64") or sys.platform not in ("win32", "linux"):
        raise BuildError("err_platform", want=t("plat_" + PLAT), have=f"{platform.system()} {platform.machine()}")


def default_cache():
    if os.environ.get("OWL_BUILDER_CACHE"):
        return pathlib.Path(os.environ["OWL_BUILDER_CACHE"])
    if IS_WIN:   # short: the VitaSDK tree has long paths
        return pathlib.Path(os.environ.get("LOCALAPPDATA", str(pathlib.Path.home()))) / "OwlboyBuilder"
    return pathlib.Path.home() / ".cache" / "owlboy-vita-builder"


def default_out():
    d = pathlib.Path.home() / "Desktop"
    return (d if d.is_dir() else pathlib.Path.home()) / "Owlboy-Vita"


def ninja_path(p):
    """A path as ninja wants it inside a build file: forward slashes, `$`, space and `:` escaped."""
    s = str(p).replace("\\", "/")
    return s.replace("$", "$$").replace(" ", "$ ").replace(":", "$:")


def lp(p):
    """A path for file calls: on Windows the extended-length form (prefix backslash backslash ? backslash), with no 260 character limit."""
    s = str(p)
    if IS_WIN and not s.startswith("\\\\"):
        s = "\\\\?\\" + os.path.abspath(s)
    return s


# ninja reads its files as bytes in the ANSI code page on Windows; UTF-8 elsewhere.
NINJA_ENC = "mbcs" if IS_WIN else "utf-8"


def nj(text):
    """Text for a ninja variable value or a command: `$` is ninja's escape character."""
    return str(text).replace("$", "$$")


def q(p):
    """A path inside a command line: forward slashes and double quotes (works in sh and in cmd.exe)."""
    if not IS_WIN:
        return shlex.quote(str(p))   # sh: spaces, quotes, `$` and backticks in a folder name stay literal
    return '"' + str(p).replace("\\", "/") + '"'


# ---- the game folder ----------------------------------------------------------------------------------------------------------------

def find_game_root(folder):
    """The folder that really holds Owlboy.exe: the chosen one or one of its direct children."""
    folder = pathlib.Path(folder)
    if folder.is_dir() and find_ci(folder, "Owlboy.exe"):
        return folder
    if folder.is_dir():
        for c in sorted(folder.iterdir()):
            if c.is_dir() and find_ci(c, "Owlboy.exe"):
                return c
    raise BuildError("err_no_exe")


def check_game(folder, allow_unknown=False, cb=None):
    """Verify the folder by sha256 against the supported editions. Returns (folder, edition name or None). Raises BuildError."""
    folder = find_game_root(folder)
    # Each edition has its own file list (the Windows build has no GamedevUtility.dll): only editions whose files are all present count.
    present = {n for e in pins.EDITIONS.values() for n in e if find_ci(folder, n)}
    complete = [e for e in pins.EDITIONS.values() if all(n in present for n in e)]
    if not complete:
        closest = min(pins.EDITIONS.values(), key=lambda e: sum(n not in present for n in e))
        raise BuildError("err_missing", names=", ".join(n for n in closest if n not in present))
    got = {n: digest(find_ci(folder, n)) for e in complete for n in e}
    for name, files in pins.EDITIONS.items():
        if files in complete and all(got[n] == h for n, h in files.items()):
            return folder, name
    if allow_unknown:
        return folder, None
    best = max(complete, key=lambda e: sum(got[n] == h for n, h in e.items()))
    lines = [t("err_version_line", name=n, found=t("err_version_diff", h=got[n][:12])) for n, h in best.items() if got[n] != h]
    raise BuildError("err_version", details="\n".join(lines), editions="; ".join(pins.EDITIONS))


def is_merged(folder):
    """The Windows layout: GamedevUtility and TimSort are inside Owlboy.exe (ILMerge) and no Mono class libraries are beside it."""
    return not find_ci(folder, "GamedevUtility.dll") and not find_ci(folder, "mscorlib.dll")


# Where each top-level entry of the decompiled merged Owlboy.exe goes: the Linux build's folders (Owlboy, GamedevUtility, TimSort), or
# None for the merged libraries, which the Linux build has as separate files that are references, not sources.
def merged_target(name):
    if name in ("GamedevUtility", "TimSort"):
        return pathlib.PurePosixPath(name, name)
    if name == "System.Linq":                       # TimSort's extension class
        return pathlib.PurePosixPath("TimSort", name)
    if name == "Owlboy" or name.startswith("Owlboy.") or name in ("Properties", "XNAFileDialog.cs", "app.ico"):
        return pathlib.PurePosixPath("Owlboy", name)
    if name.startswith(("K4os.", "SharpFont", "System", "FxResources.")) or name.endswith("-PrivateImplementationDetails-.cs"):
        return None
    raise BuildError("err_version", details="  Owlboy.exe: " + name, editions="; ".join(pins.EDITIONS))   # unknown: never guess


def split_merged(src, dec):
    """Moves the decompiled merged program into the Linux build's folder layout (the translator's edits name those paths)."""
    for e in sorted(pathlib.Path(src).iterdir()):
        to = merged_target(e.name)
        if to is None:
            continue
        d = pathlib.Path(dec) / to
        d.parent.mkdir(parents=True, exist_ok=True)
        shutil.move(str(e), str(d))


# ---- the builder --------------------------------------------------------------------------------------------------------------------

# Certificates for HTTPS. The packaged program carries its own OpenSSL, which looks for them where the build machine (Ubuntu) keeps them;
# other Linux systems keep them elsewhere (Arch/Manjaro, Fedora, openSUSE...). Windows and macOS load the system store. Verification stays on.
_CA_FILES = ["/etc/ssl/certs/ca-certificates.crt", "/etc/pki/tls/certs/ca-bundle.crt", "/etc/ssl/ca-bundle.pem", "/etc/ssl/cert.pem",
             "/etc/pki/ca-trust/extracted/pem/tls-ca-bundle.pem", "/usr/local/share/certs/ca-root-nss.crt", "/etc/certs/ca-certificates.crt"]
_TLS = None


def tls_context():
    global _TLS
    if _TLS is None:
        ctx = ssl.create_default_context()
        if not ctx.cert_store_stats().get("x509_ca"):
            for f in _CA_FILES:
                if os.path.isfile(f):
                    try:
                        ctx.load_verify_locations(cafile=f)
                    except (OSError, ssl.SSLError):
                        continue
                    if ctx.cert_store_stats().get("x509_ca"):
                        break
            if not ctx.cert_store_stats().get("x509_ca") and os.path.isdir("/etc/ssl/certs"):
                ctx.load_verify_locations(capath="/etc/ssl/certs")   # hashed folder: loaded on demand, not counted above
        _TLS = ctx
    return _TLS


class Builder:
    """cb(event, **data) gets: status(text), progress(value 0..1), log(line). Safe to call from a worker thread."""

    def __init__(self, cache, out, cb=None, jobs=None):
        self.cache = pathlib.Path(cache).resolve()
        self.out = pathlib.Path(out).resolve()
        self.cb = cb or (lambda *a, **k: None)
        self.jobs = max(1, jobs or multiprocessing.cpu_count())
        self.cancel_flag = threading.Event()
        self.procs = []
        self._base = self._span = 0.0
        self.logs = self.cache / "logs"
        self.timings = []
        self.downloaded = 0

    # progress
    def status(self, text):
        self.cb("status", text=text)

    def frac(self, f):
        self.cb("progress", value=min(1.0, self._base + self._span * max(0.0, min(1.0, f))))

    def begin(self, name, share=1.0, offset=0.0):
        base = 0.0
        for n, w in WEIGHTS:
            if n == name:
                self._base, self._span = base + w * offset, w * share
                break
            base += w
        self.frac(0)

    def cancel(self):
        self.cancel_flag.set()
        for p in list(self.procs):
            kill_tree(p)

    def check_cancel(self):
        if self.cancel_flag.is_set():
            raise Cancelled()

    # downloading and unpacking
    def download(self, spec, name):
        url, want, size = spec
        d = self.cache / "downloads"
        d.mkdir(parents=True, exist_ok=True)
        arc = d / url.rsplit("/", 1)[1]
        if arc.exists() and digest(arc, _algo(want)) == want:
            return arc
        part = arc.with_name(arc.name + ".part")
        last = None
        for attempt in range(3):
            self.check_cancel()
            try:
                req = urllib.request.Request(url, headers={"User-Agent": "OwlboyVitaBuilder"})
                with urllib.request.urlopen(req, timeout=60, context=tls_context()) as r, open(part, "wb") as f:
                    if not r.geturl().lower().startswith("https://"):   # a redirect to plain http: refuse (TLS only)
                        raise OSError("redirected to a connection without TLS: " + r.geturl().split("?")[0])
                    total = int(r.headers.get("Content-Length") or size or 1)
                    cap = (size or 64 << 20) * 21 // 20 + (1 << 20)   # a server must not be able to fill the disk before the hash is checked
                    got = 0
                    while True:
                        self.check_cancel()
                        b = r.read(1 << 18)
                        if not b:
                            break
                        f.write(b)
                        got += len(b)
                        if got > cap:
                            raise OSError("the download is larger than expected")
                        self.frac(got / total)
                last = None
                break
            except Cancelled:
                raise
            except Exception as e:   # network errors: retry, then explain
                last = e
                time.sleep(2)
        if last is not None:
            with contextlib.suppress(OSError):
                part.unlink()   # never leave a half file that could be mistaken for a download
            raise BuildError("err_download", name=name, why=str(last))
        if digest(part, _algo(want)) != want:
            part.unlink()
            raise BuildError("err_sha", name=name)
        self.downloaded += part.stat().st_size
        part.replace(arc)
        return arc

    def unpack(self, arc, dest, strip=0, skip_dot=False):
        """Extracts a .tar.* or .zip safely into dest (streaming). strip: leading path parts to drop."""
        arc = pathlib.Path(arc)
        dest = pathlib.Path(dest)
        dest.mkdir(parents=True, exist_ok=True)
        base = dest.resolve()
        size = max(1, arc.stat().st_size)

        def target_of(name):
            parts = pathlib.PurePosixPath(name.replace("\\", "/")).parts[strip:]
            if not parts or (skip_dot and parts[0].startswith(".")):
                return None
            tg = (base.joinpath(*parts)).resolve()
            if base not in tg.parents and tg != base:
                raise BuildError("err_sha", name=arc.name)
            return tg
        if arc.name.endswith(".zip"):
            with zipfile.ZipFile(arc) as z:
                infos = z.infolist()
                for i, m in enumerate(infos):
                    self.check_cancel()
                    tg = target_of(m.filename)
                    if tg is None:
                        continue
                    if m.is_dir():
                        os.makedirs(lp(tg), exist_ok=True)
                    else:
                        os.makedirs(lp(tg.parent), exist_ok=True)
                        with z.open(m) as s, open(lp(tg), "wb") as o:
                            shutil.copyfileobj(s, o)
                        if not IS_WIN:
                            os.chmod(tg, 0o755 if (m.external_attr >> 16) & 0o111 else 0o644)
                    self.frac((i + 1) / len(infos))
            return
        with open(arc, "rb") as raw, tarfile.open(fileobj=raw, mode="r|*") as tf:
            for m in tf:
                self.check_cancel()
                if hasattr(tarfile, "data_filter"):   # Python 3.12+ and the 3.9 to 3.11 security releases: the standard safety checks, first
                    try:                              # (links out of the folder, absolute names, special files); the checks below stay as fallback
                        m = tarfile.data_filter(m, str(base))
                    except tarfile.FilterError:
                        raise BuildError("err_sha", name=arc.name)
                tg = target_of(m.name)
                if tg is None:
                    continue
                if m.isdir():
                    os.makedirs(lp(tg), exist_ok=True)
                elif m.isfile():
                    os.makedirs(lp(tg.parent), exist_ok=True)
                    with tf.extractfile(m) as s, open(lp(tg), "wb") as o:
                        shutil.copyfileobj(s, o)
                    if not IS_WIN:
                        os.chmod(tg, (m.mode & 0o777) | 0o600)
                elif m.issym() or m.islnk():
                    link = m.linkname
                    if m.islnk():   # hard link: the target is a path inside the archive
                        src = target_of(link)
                        if src is None or not src.exists():
                            continue
                        os.makedirs(lp(tg.parent), exist_ok=True)
                        shutil.copy2(lp(src), lp(tg))
                        continue
                    if pathlib.PurePosixPath(link).is_absolute() or base not in (tg.parent / link).resolve().parents:
                        raise BuildError("err_sha", name=arc.name)
                    tg.parent.mkdir(parents=True, exist_ok=True)
                    if tg.is_symlink() or tg.exists():
                        tg.unlink()
                    try:
                        os.symlink(link, tg)
                    except OSError:   # Windows without the privilege: a copy of what it points to (made later if missing now)
                        src = (tg.parent / link)
                        if src.is_file():
                            shutil.copy2(src, tg)
                self.frac(raw.tell() / size)

    # ---- the pinned tools ------------------------------------------------------------------------------------------------------------
    def _stamped(self, folder, key, make):
        stamp = folder / ".owl-ready"
        if stamp.exists() and stamp.read_text().strip() == key:
            return folder
        shutil.rmtree(folder, ignore_errors=True)
        make()
        stamp.write_text(key + "\n")
        return folder

    def ensure_sdk(self):
        key = pins.SDK[PLAT][1] + pins.SDL2[1]

        def make():
            sdk = self.cache / "vitasdk"
            self.status(t("st_dl", size=f"{pins.SDK[PLAT][2] // 10**6} MB", name="VitaSDK"))
            arc = self.download(pins.SDK[PLAT], "VitaSDK")
            self.status(t("st_extract", name="VitaSDK"))
            self.unpack(arc, sdk, strip=1)
            self.status(t("st_dl", size="1 MB", name="SDL2"))
            self.unpack(self.download(pins.SDL2, "SDL2"), sdk, skip_dot=True)   # what `vdpm install sdl2` does: files go into the SDK root
        return self._stamped(self.cache / "vitasdk", key, make)

    def ensure_dotnet(self):
        def make():
            self.status(t("st_dl", size=f"{pins.DOTNET[PLAT][2] // 10**6} MB", name=".NET 10"))
            arc = self.download(pins.DOTNET[PLAT], ".NET 10 runtime")
            self.status(t("st_extract", name=".NET 10"))
            self.unpack(arc, self.cache / "dotnet")
        d = self._stamped(self.cache / "dotnet", pins.DOTNET[PLAT][1][:32], make)
        if not (d / ("dotnet" + EXE)).exists():
            raise BuildError("err_sha", name=".NET 10 runtime")
        return d

    def ensure_ninja(self):
        def make():
            self.status(t("st_dl", size="~1 MB", name="Ninja"))
            self.unpack(self.download(pins.NINJA[PLAT], "Ninja"), self.cache / "ninja")
            if not IS_WIN:
                os.chmod(self.cache / "ninja" / "ninja", 0o755)
        return self._stamped(self.cache / "ninja", pins.NINJA[PLAT][1][:32], make)

    def ensure_release(self, local, spec, name, folder):
        """The kit or the pctools archive: a local file (--kit / --pctools) or the pinned release download. Returns the unpacked folder."""
        if local:
            arc = pathlib.Path(local).resolve()
            if not arc.is_file():
                raise BuildError("err_download", name=name, why=str(arc))
            key = f"{arc.name}:{arc.stat().st_size}:{int(arc.stat().st_mtime)}"
        else:
            if not spec:
                raise BuildError("err_nokit", name=name)
            arc = None
            key = spec[1]

        def make():
            a = arc
            if a is None:
                self.status(t("st_dl", size=f"{spec[2] // 10**6} MB", name=name))
                a = self.download(spec, name)
            self.status(t("st_extract", name=name))
            self.unpack(a, self.cache / folder)
        return self._stamped(self.cache / folder, key, make)

    def ensure_refs(self, game, key):
        """For the merged (Windows) build: the class libraries of pins.REFS plus the game's own FNA/Steamworks/Galaxy, in one folder."""
        lib = self.cache / "refs"

        def make():
            lib.mkdir(parents=True)
            for url, sha, size, member in pins.REFS:
                name = url.rsplit("/", 1)[1]
                self.status(t("st_dl", size=f"{max(1, size // 10**6)} MB", name=name))
                arc = self.download((url, sha, size), name)
                if member is None:
                    shutil.copy2(arc, lib / name)
                else:
                    with zipfile.ZipFile(arc) as z:
                        (lib / pathlib.PurePosixPath(member).name).write_bytes(z.read(member))
        self._stamped(lib, hashlib.sha256(repr(pins.REFS).encode()).hexdigest()[:32], make)
        refs = self.cache / "work" / key / "refs"
        shutil.rmtree(refs, ignore_errors=True)
        shutil.copytree(lib, refs, ignore=shutil.ignore_patterns(".owl-ready"))
        for n in pins.REFS_FROM_GAME:
            f = find_ci(game, n)
            if not f:
                raise BuildError("err_missing", names=n)
            shutil.copy2(f, refs / f.name)
        return refs

    # ---- running programs ------------------------------------------------------------------------------------------------------------
    def run(self, cmd, env, logname, step, cwd=None, on_line=None, shell=False):
        self.logs.mkdir(parents=True, exist_ok=True)
        log = self.logs / logname
        flags = 0x08000000 if IS_WIN else 0   # CREATE_NO_WINDOW
        with open(log, "w", encoding="utf-8", errors="replace") as lf:
            lf.write("$ " + (cmd if shell else " ".join(str(c) for c in cmd)) + "\n")
            p = subprocess.Popen(cmd if shell else [str(c) for c in cmd], env=env, cwd=cwd, stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
                                 text=True, encoding="utf-8", errors="replace", creationflags=flags, shell=shell,
                                 start_new_session=not IS_WIN)
            self.procs.append(p)
            if self.cancel_flag.is_set():   # Cancel arrived between the check and the start
                kill_tree(p)
            try:
                for line in p.stdout:
                    lf.write(line)
                    if on_line:
                        on_line(line)
                rc = p.wait()
            finally:
                if p.poll() is None:
                    kill_tree(p)
                self.procs.remove(p)
        self.check_cancel()
        if rc:
            tail = "".join(open(log, encoding="utf-8", errors="replace").readlines()[-15:])
            raise BuildError("err_step", step=step, log=log, tail=tail)

    def script(self, path, args, logname, step, env=None, cwd=None):
        """Runs one of our Python scripts inside this process (works from a packaged exe too); stdout and stderr go to the log."""
        self.logs.mkdir(parents=True, exist_ok=True)
        log = self.logs / logname
        old = (sys.argv, os.getcwd(), {k: os.environ.get(k) for k in (env or {})})
        err = None
        with open(log, "w", encoding="utf-8", errors="replace") as lf, contextlib.redirect_stdout(lf), contextlib.redirect_stderr(lf):
            try:
                sys.argv = [str(path)] + [str(a) for a in args]
                os.environ.update(env or {})
                if cwd:
                    os.chdir(cwd)
                runpy.run_path(str(path), run_name="__main__")
            except SystemExit as e:
                if e.code not in (None, 0):
                    err = e.code
                    print(e.code if isinstance(e.code, str) else f"exit {e.code}")
            except Exception as e:
                err = e
                import traceback
                traceback.print_exc()
            finally:
                sys.argv = old[0]
                os.chdir(old[1])
                for k, v in old[2].items():
                    if v is None:
                        os.environ.pop(k, None)
                    else:
                        os.environ[k] = v
        if err is not None:
            tail = "".join(open(log, encoding="utf-8", errors="replace").readlines()[-15:])
            raise BuildError("err_step", step=step, log=log, tail=tail)

    def dotnet(self, dn, dll, args, logname, step, extra_env=None):
        env = dict(os.environ, DOTNET_ROOT=str(dn), DOTNET_CLI_HOME=str(self.cache / "dotnet-home"), DOTNET_NOLOGO="1",
                   DOTNET_CLI_TELEMETRY_OPTOUT="1", DOTNET_gcServer="0", **(extra_env or {}))
        self.run([dn / ("dotnet" + EXE), dll] + list(args), env, logname, step)

    # ---- the steps -------------------------------------------------------------------------------------------------------------------
    def decompile(self, dn, tools, game, key, refs=None):
        """refs: the reference folder of a merged (Windows) build, None for the Linux build (its references are beside the game)."""
        work = self.cache / "work" / key
        dec = work / "decomp"
        stamp = dec / ".owl-ready"
        if stamp.exists():
            return dec
        merged = work / "decomp-merged"
        shutil.rmtree(dec, ignore_errors=True)
        shutil.rmtree(merged, ignore_errors=True)
        self.begin("decomp")
        if refs is None:
            names = [("Owlboy", "Owlboy.exe"), ("GamedevUtility", "GamedevUtility.dll"), ("TimSort", "TimSort.dll"), ("FNA", "FNA.dll")]
        else:
            names = [("Owlboy", "Owlboy.exe"), ("FNA", "FNA.dll")]
        errors = []

        def one(n, f):
            try:
                out = merged if (refs is not None and n == "Owlboy") else dec / n
                self.dotnet(dn, tools / "decomp" / "decomp.dll", [find_ci(game, f), refs or game, out], f"decomp-{n}.log", t("st_decomp", name=f))
            except BaseException as e:
                errors.append(e)
        threads = [threading.Thread(target=one, args=nf) for nf in names]
        self.status(t("st_decomp", name=", ".join(f for _, f in names)))
        for th in threads:
            th.start()
        while any(th.is_alive() for th in threads):
            time.sleep(0.5)
            self.check_cancel()
            self.frac(min(0.95, sum(not th.is_alive() for th in threads) / len(threads)))
        if errors:
            raise errors[0]
        if refs is not None:
            split_merged(merged, dec)
            shutil.rmtree(merged, ignore_errors=True)
        stamp.write_text("ok\n")
        return dec

    def translate(self, dn, tools, kit, game, dec, key, refs=None):
        gen = self.cache / "work" / key / "gen"
        stamp = gen / ".owl-ready"
        if stamp.exists():
            return gen
        shutil.rmtree(gen, ignore_errors=True)
        gen.mkdir(parents=True)
        self.begin("translate")
        self.status(t("st_translate"))
        srcs = [dec / "Owlboy", dec / "GamedevUtility", dec / "TimSort", dec / "FNA"]
        port = self.cache / "work" / key / "port"       # an empty "port" folder: the translator looks for optional extras in it
        port.mkdir(parents=True, exist_ok=True)
        dll = tools / "cs2cpp" / "Cs2Cpp.dll"
        env = {"PATCH_DIR": str(tools / "edits")}
        stubs = gen.parent / "stubs.h"
        self.dotnet(dn, dll, ["stubs", stubs, kit / "include" / "rt", refs or game] + srcs, "stubs.log", t("st_translate"), env)
        self.frac(0.3)
        self.dotnet(dn, dll, ["gen", gen, port, refs or game] + srcs, "translate.log", t("st_translate"), env)
        shutil.copy2(stubs, gen / "stubs.h")     # open problem 1 of step 2: the compiler looks for stubs.h next to the generated sources
        stamp.write_text("ok\n")
        return gen

    def compile_vita(self, sdk, ninja, kit, gen, key):
        """tools/build_from_kit.sh in Python: ninja over the generated sources, then link, strip, fself, sfo."""
        out = self.cache / "work" / key / "vita"
        out.mkdir(parents=True, exist_ok=True)
        for sub in ("pch", "gen", "host", "log"):
            (out / sub).mkdir(exist_ok=True)
        # lib/ and sysroot/ next to the build: the link script reads them with relative -L options
        for n in ("lib", "sysroot"):
            if not (out / n).exists():
                try:
                    os.symlink(kit / n, out / n, target_is_directory=True)
                except (OSError, NotImplementedError):
                    shutil.copytree(kit / n, out / n)
        types = gen / "types.h"
        if not types.is_file() or not (kit / "lib" / "libvitaGL.a").is_file():
            raise BuildError("err_step", step=t("st_compile0"), log=self.logs, tail="not a generated source folder or not a kit")
        if not (out / "pch" / "types.h").exists() or (out / "pch" / "types.h").read_bytes() != types.read_bytes():
            shutil.copy2(types, out / "pch" / "types.h")
        gxx = nj(q(sdk / "bin" / ("arm-vita-eabi-g++" + EXE)))   # quoted: a Windows profile folder often has a space in its name
        arch = "-mcpu=cortex-a9 -mfpu=neon -mfloat-abi=hard -mthumb -ffunction-sections -fdata-sections"
        cxx = (f"-std=gnu++20 {arch} -g0 -w -fwrapv -fno-strict-aliasing -fno-delete-null-pointer-checks -fnon-call-exceptions -ffp-contract=off "
               f"-DOWL_THREADS=0 -fmax-errors=0 -ftemplate-backtrace-limit=1 -fno-diagnostics-show-caret -I{q(kit / 'include')} -I{q(gen)} "
               f"-I{q(kit / 'sysroot' / 'include')} -I{q(kit / 'sysroot' / 'include' / 'freetype2')}")
        sources = sorted(gen.glob("*.cpp"))
        ex = EXE
        rules = [
            ("pch", "pch", f"{gxx} $cxx $opt -MMD -MF $out.d -x c++-header $in -o $out", True),
            ("cc", "cc $out", f"{gxx} $cxx $opt -include pch/types.h -MMD -MF $out.d -c $in -o $out 2> $out.log", True),
            ("rt", "rt $out", f"{gxx} $cxx -O2 -fsigned-char -MMD -MF $out.d -c $in -o $out 2> $out.log", True),
        ]
        lines = [f"cxx = {nj(cxx)}", "opt = -O2"]
        for name, desc, cmd, dep in rules:
            if IS_WIN:   # ninja runs the command line without a shell on Windows; "2>" needs cmd.exe
                cmd = f'cmd /s /c "{cmd}"'
            lines += [f"rule {name}", f"  description = {desc}", f"  command = {cmd}", "  depfile = $out.d", "  deps = gcc"]
        lines.append(f"build pch/types.h.gch: pch {ninja_path(types)}")
        objs = []
        for f in sources:
            o = "gen/" + f.stem + ".o"
            objs.append(o)
            lines.append(f"build {ninja_path(o)}: cc {ninja_path(f)} | pch/types.h.gch")
        lines.append(f"build host/shells.o: rt {ninja_path(kit / 'src' / 'shells.cpp')}")
        lines.append(f"build host/timing.o: cc {ninja_path(kit / 'src' / 'timing.cpp')} | pch/types.h.gch")
        lines.append("build objs: phony " + " ".join(ninja_path(o) for o in objs) + " host/shells.o host/timing.o")
        lines.append("default objs")
        (out / "build.ninja").write_text("\n".join(lines) + "\n", encoding=NINJA_ENC)
        self.begin("compile")
        self.status(t("st_compile0"))
        env = dict(os.environ, VITASDK=str(sdk), PATH=os.pathsep.join([str(sdk / "bin"), str(ninja), os.environ.get("PATH", "")]))

        def line(s):
            m = re.match(r"\[(\d+)/(\d+)\]", s)
            if m:
                d, n = int(m.group(1)), int(m.group(2))
                self.status(t("st_compile", done=d, total=n))
                self.frac(d / n)
        try:
            self.run([ninja / ("ninja" + EXE), "-j", str(self.jobs), "-k", "0"], env, "compile.log", t("st_compile0"), cwd=out, on_line=line)
        except BuildError as e:
            errs = []
            for lg in list(out.glob("gen/*.log")) + list(out.glob("host/*.log")):
                errs += [x[:200] for x in lg.read_text(errors="replace").splitlines() if "error:" in x]
            if errs:
                e.args = (e.args[0] + "\n" + "\n".join(errs[:12]),)
            raise
        return out, env

    def link_vpk(self, sdk, kit, out, env, textures):
        """Link as tools/link_vita.py does, then strip, vita-elf-create, fself, sfo and the VPK with its LiveArea pictures."""
        self.begin("link")
        self.status(t("st_link"))
        bins = sdk / "bin"
        lst = [str(p) for p in sorted((out / "gen").glob("*.o"))] + [str(p) for p in sorted((kit / "obj" / "rt").glob("*.o"))]
        lst += [str(kit / "obj" / "main.o"), str(out / "host" / "shells.o"), str(out / "host" / "timing.o"), str(kit / "obj" / "audio_cache.o"),
                str(kit / "obj" / "gc.o"), str(kit / "obj" / "gl_bridge.o")]
        # link_vita.py splits this file on white space and the linker reads a response file where "\" escapes: write forward slashes,
        # relative to the folder the link runs in (no spaces from "C:/Users/Some Name/...").
        def rel(x):
            try:
                return os.path.relpath(x, out).replace("\\", "/")
            except ValueError:   # another drive
                return pathlib.Path(x).as_posix()
        (out / "objects.txt").write_text("\n".join(rel(x) for x in lst) + "\n", encoding=NINJA_ENC)
        self.script(kit / "tools" / "link_vita.py", [], "link.log", t("st_link"), env={"OWL_LINK_DIR": str(out), "VITASDK": str(sdk)})
        self.frac(0.5)
        run = lambda cmd, log: self.run(cmd, env, log, t("st_link"), cwd=out)
        run([bins / f"arm-vita-eabi-strip{EXE}", "-g", "owlboy.elf", "-o", "owlboy-s.elf"], "strip.log")
        run([bins / f"vita-elf-create{EXE}", "owlboy-s.elf", "owlboy.velf"], "elf-create.log")
        run([bins / f"vita-make-fself{EXE}", "-c", "owlboy.velf", "eboot.bin"], "fself.log")
        run([bins / f"vita-mksfoex{EXE}", "-d", "ATTRIBUTE2=12", "-s", "APP_VER=00.10", "-s", f"TITLE_ID={TITLE_ID}", "Owlboy", "param.sfo"], "sfo.log")
        sce = out / "vpk" / "sce_sys"
        shutil.rmtree(out / "vpk", ignore_errors=True)
        sce.mkdir(parents=True)
        self.script(kit / "tools" / "make_placeholder_assets.py", [sce], "placeholder.log", t("st_link"))
        self.status(t("st_art"))
        try:
            art.draw(textures, str(sce))
        except Exception as e:      # the placeholder pictures stay: the VPK still installs
            self.cb("log", line=f"LiveArea art failed ({type(e).__name__}: {e}); placeholder pictures kept")
        add = []
        for p in sorted(sce.rglob("*")):
            if p.is_file():
                rel = p.relative_to(sce).as_posix()
                add += ["-a", f"vpk/sce_sys/{rel}=sce_sys/{rel}"]
        vpk = out / "owlboy.vpk"
        vpk.unlink(missing_ok=True)
        run([bins / f"vita-pack-vpk{EXE}", "-s", "param.sfo", "-b", "eboot.bin"] + add + ["owlboy.vpk"], "pack-vpk.log")
        self.script(kit / "tools" / "check_vpk.py", [vpk], "check-vpk.log", "check_vpk")
        if not vpk.exists():
            raise BuildError("err_novpk", log=self.logs / "pack-vpk.log")
        return vpk

    def make_data(self, dn, tools, game, dec, key):
        """The same layout as tools/vita_data.sh: Data/ (the game's own files, with the Vita's changes), res/ (FNA's embedded effects)."""
        dest = self.out / "owlboy"
        # Only our own two folders are replaced: on the console the folder ux0:data/owlboy also holds the player's saves ("user"), and the
        # output folder may be the memory card itself.
        for sub in ("Data", "res"):
            shutil.rmtree(dest / sub, ignore_errors=True)
        (dest / "res").mkdir(parents=True, exist_ok=True)
        gdata = find_ci(game, "Data")
        self.begin("data", 0.4, 0.0)
        self.status(t("st_icons"))
        ic = self.cache / "work" / key / "icons"
        shutil.rmtree(ic, ignore_errors=True)
        icons = HERE / "tools" / "vita_icons.py"
        if not icons.exists():
            icons = HERE.parent / "tools" / "vita_icons.py"
        self.script(icons, [gdata, ic], "icons.log", t("st_icons"))
        self.begin("data", 0.3, 0.4)
        self.status(t("st_pack"))
        pv = self.cache / "work" / key / "Pack-vita.pak"
        self.dotnet(dn, tools / "pack" / "OwlPack.dll", [ic / "Textures", pv], "pack.log", t("st_pack"))
        self.begin("data", 0.3, 0.7)
        self.status(t("st_copy"))
        files = [p for p in gdata.rglob("*") if p.is_file()]
        for i, p in enumerate(files):
            self.check_cancel()
            d = dest / "Data" / p.relative_to(gdata)
            d.parent.mkdir(parents=True, exist_ok=True)
            shutil.copy2(p, d)
            self.frac((i + 1) / len(files))
        if is_merged(game):   # the Windows build's sound banks, to where the Linux build has them (pins.MOVED_DATA)
            for src, to in pins.MOVED_DATA:
                f = find_ci(game, src)
                if not f:
                    raise BuildError("err_missing", names=src)
                shutil.copy2(f, dest / "Data" / to)
        # What the Vita changes: the options screen's highlights, the game's pack with the Vita buttons, the converted pack.
        shutil.copy2(ic / "Maps" / "Menus" / "optionScreen.ini", dest / "Data" / "Maps" / "Menus" / "optionScreen.ini")
        for n in ("Pack-header.pak", "Pack-body.pak"):
            shutil.copy2(ic / "Textures" / n, dest / "Data" / "Textures" / n)
        shutil.copy2(pv, dest / "Data" / "Textures" / "Pack-vita.pak")
        for f in sorted((dec / "FNA").glob("*.fxb")):
            shutil.copy2(f, dest / "res" / f.name)
        return dest

    # ---- the whole thing -------------------------------------------------------------------------------------------------------------
    def build(self, game, kit=None, pctools=None, allow_unknown=False, clean=False):
        """Full pipeline. Returns the output folder. Raises BuildError / Cancelled."""
        check_platform()
        if not kit and not pins.KIT:   # before anything is downloaded: the release archives are not published yet
            raise BuildError("err_nokit", name="kit")
        if not pctools and not pins.PCTOOLS:
            raise BuildError("err_nokit", name="pctools")
        self.cache.mkdir(parents=True, exist_ok=True)
        with CacheLock(self.cache / ".owl-lock"):
            return self._build(game, kit, pctools, allow_unknown, clean)

    def _build(self, game, kit, pctools, allow_unknown, clean):
        self.begin("verify")
        self.status(t("st_verify"))
        game, edition = check_game(game, allow_unknown)
        self.status(t("st_edition", name=edition) if edition else t("warn_version"))
        self.cache.mkdir(parents=True, exist_ok=True)
        free = shutil.disk_usage(self.cache).free / 1e9
        if free < NEED_GB:
            raise BuildError("err_space", need=NEED_GB, path=self.cache, have=f"{free:.1f}")
        probe = self.out
        while not probe.exists() and probe != probe.parent:
            probe = probe.parent
        free_out = shutil.disk_usage(probe).free / 1e9
        if free_out < 1:   # the output folder (often another drive) gets the vpk and the game's data, about 0.5 GB
            raise BuildError("err_space", need=1, path=self.out, have=f"{free_out:.1f}")
        if clean:
            shutil.rmtree(self.cache / "work", ignore_errors=True)
        self.begin("tools")
        t0 = time.time()
        sdk = self.ensure_sdk()
        self._base += self._span * 0.5
        self._span *= 0.5
        dn = self.ensure_dotnet()
        ninja = self.ensure_ninja()
        kitdir = self.ensure_release(kit, pins.KIT, "kit", "kit")
        tools = self.ensure_release(pctools, pins.PCTOOLS, "pctools", "pctools")
        self.timings.append(("tools", time.time() - t0))
        # Results are kept per game file and per version of our programs and kit: a new release starts again, the same one resumes.
        ident = (self.cache / "pctools" / ".owl-ready").read_text() + (self.cache / "kit" / ".owl-ready").read_text()
        key = digest(find_ci(game, "Owlboy.exe"))[:12] + "-" + hashlib.sha256(ident.encode()).hexdigest()[:8]
        refs = self.ensure_refs(game, key) if is_merged(game) else None
        t0 = time.time(); dec = self.decompile(dn, tools, game, key, refs); self.timings.append(("decompile", time.time() - t0))
        t0 = time.time(); gen = self.translate(dn, tools, kitdir, game, dec, key, refs); self.timings.append(("translate", time.time() - t0))
        t0 = time.time(); out, env = self.compile_vita(sdk, ninja, kitdir, gen, key); self.timings.append(("compile", time.time() - t0))
        t0 = time.time(); vpk = self.link_vpk(sdk, kitdir, out, env, find_ci(game, "Data/Textures")); self.timings.append(("link+vpk", time.time() - t0))
        self.out.mkdir(parents=True, exist_ok=True)
        shutil.copy2(vpk, self.out / "owlboy.vpk")
        t0 = time.time(); self.make_data(dn, tools, game, dec, key); self.timings.append(("data", time.time() - t0))
        (self.out / "INSTALL.txt").write_text(INSTALL["pt"] + "\n----------------------------------------\n\n" + INSTALL["en"], encoding="utf-8")
        self._base, self._span = 0.0, 1.0
        self.frac(1.0)
        return self.out
