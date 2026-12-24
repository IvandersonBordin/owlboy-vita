"""Tk window: three plain steps (Owlboy folder, output folder, build), a progress screen with the stages, a log box and a
'what to do next' screen. Layout after Handkerchief's builder window; colours are our own, no game art, fonts or text are used."""
import os, pathlib, subprocess, sys, threading, time, webbrowser
import tkinter as tk
from tkinter import filedialog, font as tkfont, messagebox, ttk

from . import pins, core, strings
from .strings import S, t

BG, PANEL, INK = "#101820", "#1c2a38", "#0a1016"
BORDER, BORDER_IN, BAR = "#4f86a8", "#33566e", "#2b5d7d"
GOLD, CREAM, TEXT, DIM = "#f2c94c", "#f4f1e6", "#d6dde2", "#8d9ba5"
OKC, ERRC = "#7fe3a8", "#ff7a7a"
FONT_FAMILIES = ("Segoe UI", "Noto Sans", "DejaVu Sans", "Liberation Sans", "Cantarell", "Ubuntu", "Arial", "Helvetica")


def host_env():
    """A PyInstaller bundle on Linux points LD_LIBRARY_PATH at its own libraries, which breaks xdg-open; restore the original."""
    env = dict(os.environ)
    if getattr(sys, "frozen", False) and not core.IS_WIN:
        orig = env.get("LD_LIBRARY_PATH_ORIG")
        if orig is not None:
            env["LD_LIBRARY_PATH"] = orig
        else:
            env.pop("LD_LIBRARY_PATH", None)
    return env


def open_folder(p):
    if os.environ.get("OWL_NO_OPEN"):
        return
    try:
        if core.IS_WIN:
            os.startfile(str(p))   # noqa: S606
        else:
            subprocess.Popen(["xdg-open", str(p)], env=host_env(), stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL, start_new_session=True)
    except Exception:
        try:
            webbrowser.open(str(p))
        except Exception:
            pass


def autodetect_game():
    """Steam's usual places for Owlboy (and the library folders listed in libraryfolders.vdf). None if not found."""
    home = pathlib.Path.home()
    roots = [pathlib.Path(p) for p in (os.environ.get("ProgramFiles(x86)", r"C:\Program Files (x86)"), os.environ.get("ProgramFiles", r"C:\Program Files"))
             if core.IS_WIN for p in [p + r"\Steam"]]
    roots += [home / ".local/share/Steam", home / ".steam/steam", home / ".var/app/com.valvesoftware.Steam/.local/share/Steam"]
    libs = []
    for r in roots:
        libs.append(r)
        try:
            for line in (r / "steamapps" / "libraryfolders.vdf").read_text(errors="replace").splitlines():
                parts = line.split('"')
                if len(parts) >= 4 and parts[1] == "path":
                    libs.append(pathlib.Path(parts[3].replace("\\\\", "\\")))
        except Exception:
            pass
    for lib in libs:
        d = lib / "steamapps" / "common" / "Owlboy"
        try:
            if d.is_dir() and core.find_ci(d, "Owlboy.exe"):
                return d
        except Exception:
            pass
    return None


class Btn(tk.Frame):
    """Flat button with a border; Return / Space / click press it."""

    def __init__(self, parent, text, command, font, width=None, pad=(14, 6), primary=False):
        super().__init__(parent, bg=BORDER, highlightthickness=0, bd=0, takefocus=1)
        self.cmd, self.primary, self.hover = command, primary, False
        self.lbl = tk.Label(self, text=text, font=font, bg=BAR if primary else PANEL, fg=CREAM, width=width, padx=pad[0], pady=pad[1], cursor="hand2")
        self.lbl.pack(padx=2, pady=2, fill="both", expand=True)
        for w in (self, self.lbl):
            w.bind("<Button-1>", lambda e: self.press())
            w.bind("<Enter>", lambda e: self.set_hover(True))
            w.bind("<Leave>", lambda e: self.set_hover(False))
        self.bind("<FocusIn>", lambda e: self.refresh())
        self.bind("<FocusOut>", lambda e: self.refresh())
        self.bind("<Return>", lambda e: self.press())
        self.bind("<space>", lambda e: self.press())
        self.refresh()

    def invoke(self):
        self.press()

    def press(self):
        self.focus_set()
        self.cmd()

    def set_hover(self, v):
        self.hover = v
        self.refresh()

    def refresh(self):
        on = self.hover or self.focus_get() is self
        self.lbl.config(bg=BORDER_IN if on else (BAR if self.primary else PANEL))
        self.config(bg=GOLD if self.focus_get() is self else BORDER)


class App:
    def __init__(self, root, kit=None, pctools=None):
        self.root, self.kit, self.pctools = root, kit or os.environ.get("OWL_KIT"), pctools or os.environ.get("OWL_PCTOOLS")
        strings.detect()
        root.geometry("860x720")
        root.minsize(780, 640)
        root.configure(bg=BG)
        self.game = tk.StringVar()
        self.out = tk.StringVar(value=str(core.default_out()))
        have = set(tkfont.families(root))
        family = next((f for f in FONT_FAMILIES if f in have), tkfont.nametofont("TkDefaultFont").cget("family"))
        for named in ("TkDefaultFont", "TkTextFont", "TkFixedFont", "TkMenuFont"):
            try:
                tkfont.nametofont(named).configure(family=family, size=-15)
            except tk.TclError:
                pass
        self.fonts = {n: tkfont.Font(family=family, size=sz, weight=w) for n, (w, sz) in
                      {"big": ("bold", -18), "h1": ("bold", -22), "h2": ("bold", -27), "norm": ("normal", -15), "mono": ("normal", -13)}.items()}
        self.builder, self.queue, self.lock, self.frame = None, [], threading.Lock(), None
        self.running = False
        self.progress = 0.0
        self.result = None   # "done" or "failed", for the self test
        st = ttk.Style(root)
        try:
            st.theme_use("clam")
        except tk.TclError:
            pass
        st.configure("Owl.Horizontal.TProgressbar", troughcolor=INK, background=GOLD, bordercolor=BORDER, lightcolor=GOLD, darkcolor=GOLD, thickness=22)
        root.after(100, self.pump)
        self.main_screen()
        g = autodetect_game()
        if g:
            self.set_game(g, auto=True)

    # ---- helpers ---------------------------------------------------------------------------------------------------------
    def L(self, parent, text, kind="text", **kw):
        fg = {"text": TEXT, "head": GOLD, "dim": DIM, "sel": CREAM, "ok": OKC, "err": ERRC}[kind]
        kw.setdefault("font", self.fonts["big"] if kind in ("head", "sel") else self.fonts["norm"])
        kw.setdefault("justify", "left")
        kw.setdefault("anchor", "w")
        return tk.Label(parent, text=text, bg=parent["bg"], fg=fg, **kw)

    def sep(self, parent):
        tk.Frame(parent, bg=BORDER_IN, height=2).pack(fill="x", pady=9)

    def card(self, parent, **kw):
        outer = tk.Frame(parent, bg=BORDER_IN)
        inner = tk.Frame(outer, bg=PANEL, **kw)
        inner.pack(padx=2, pady=2, fill="both", expand=True)
        return outer, inner

    def new_frame(self):
        if self.frame:
            self.frame.destroy()
        self.root.title(t("title", plat=t("plat_" + core.PLAT)))
        self.frame = tk.Frame(self.root, bg=BG, padx=24, pady=14)
        self.frame.pack(fill="both", expand=True)
        return self.frame

    def header(self, f):
        tk.Label(f, text="OWLBOY \u2014 Vita Builder", font=self.fonts["h2"], bg=BG, fg=GOLD).pack(pady=(4, 6))
        tk.Frame(f, bg=BORDER, height=3).pack(fill="x")
        tk.Frame(f, bg=BORDER_IN, height=2).pack(fill="x", pady=(1, 6))

    def pump(self):
        with self.lock:
            items, self.queue = self.queue, []
        for fn in items:
            fn()
        self.root.after(100, self.pump)

    def post(self, fn):
        with self.lock:
            self.queue.append(fn)

    def toggle_lang(self):
        strings.LANG = "en" if strings.LANG == "pt" else "pt"
        self.main_screen()
        if self.game.get():
            self.set_game(self.game.get())

    # ---- screen 1: the three steps -----------------------------------------------------------------------------------------
    def main_screen(self):
        f = self.new_frame()
        top = tk.Frame(f, bg=BG)
        top.pack(fill="x")
        Btn(top, t("lang_btn"), self.toggle_lang, self.fonts["norm"], pad=(8, 2)).pack(side="right")
        Btn(top, t("credits_btn"), self.show_credits, self.fonts["norm"], pad=(8, 2)).pack(side="left")
        self.header(f)
        wl = 740
        self.L(f, t("intro"), wraplength=wl).pack(fill="x", pady=(2, 8))
        self.L(f, t("step1"), "head").pack(fill="x")
        self.L(f, t("step1_hint"), "dim", wraplength=wl).pack(fill="x")
        r = tk.Frame(f, bg=BG)
        r.pack(fill="x", pady=5)
        Btn(r, t("choose"), self.pick_game, self.fonts["big"]).pack(side="left")
        self.game_lbl = self.L(r, self.game.get() or t("none"), "sel", wraplength=560, font=self.fonts["norm"])
        self.game_lbl.pack(side="left", padx=10)
        self.game_msg = self.L(f, "", wraplength=wl)
        self.game_msg.pack(fill="x")
        self.sep(f)
        self.L(f, t("step2"), "head").pack(fill="x")
        self.L(f, t("step2_hint"), "dim", wraplength=wl).pack(fill="x")
        r = tk.Frame(f, bg=BG)
        r.pack(fill="x", pady=5)
        Btn(r, t("choose"), self.pick_out, self.fonts["big"]).pack(side="left")
        self.out_lbl = self.L(r, self.out.get(), "sel", wraplength=560, font=self.fonts["norm"])
        self.out_lbl.pack(side="left", padx=10)
        self.sep(f)
        self.L(f, t("step3"), "head").pack(fill="x")
        self.L(f, t("first_time"), "dim", wraplength=wl).pack(fill="x")
        self.build_btn = Btn(f, t("build_btn"), self.start, self.fonts["h1"], width=26, pad=(20, 10), primary=True)
        self.build_btn.pack(pady=14)

    def show_credits(self):
        w = tk.Toplevel(self.root, bg=BG, padx=20, pady=14)
        w.title(t("credits_title"))
        w.transient(self.root)
        self.L(w, t("credits_title"), "head").pack(fill="x")
        self.L(w, t("credits"), wraplength=680).pack(fill="x", pady=(6, 10))
        Btn(w, "OK", w.destroy, self.fonts["big"], pad=(16, 4)).pack()

    def pick_game(self):
        d = filedialog.askdirectory(title=t("pick_game_title"), mustexist=True)
        if d:
            self.set_game(d)

    def pick_out(self):
        d = filedialog.askdirectory(title=t("pick_out_title"))
        if d:
            self.out.set(d)
            self.out_lbl.config(text=d)

    def set_game(self, d, auto=False):
        try:
            g, edition = core.check_game(d)
        except core.BuildError as e:
            self.game.set("")
            self.game_lbl.config(text=str(d))
            self.game_msg.config(text=str(e), fg=ERRC)
            return
        self.game.set(str(g))
        self.game_lbl.config(text=str(g))
        self.game_msg.config(text=(t("autodetected") + "  " if auto else "") + t("game_ok", edition=f"Owlboy ({edition})"), fg=OKC)

    # ---- screen 2: progress ------------------------------------------------------------------------------------------------
    def start(self):
        if not self.game.get():
            messagebox.showwarning(t("step1"), t("err_nogame"))
            return
        try:
            core.check_platform()
        except core.BuildError as e:
            messagebox.showerror(t("title", plat=t("plat_" + core.PLAT)), str(e))
            return
        game, out = self.game.get(), self.out.get()
        f = self.new_frame()
        self.header(f)
        self.L(f, t("step3"), "head", font=self.fonts["h1"]).pack(fill="x", pady=(6, 6))
        self.stage_lbl = self.L(f, "", "sel", wraplength=760)
        self.stage_lbl.pack(fill="x")
        self.st_lbl = self.L(f, "", wraplength=760)
        self.st_lbl.pack(fill="x", pady=(2, 6))
        self.bar = ttk.Progressbar(f, maximum=1000, length=760, style="Owl.Horizontal.TProgressbar")
        self.bar.pack(fill="x", pady=4)
        self.time_lbl = self.L(f, "", "dim")
        self.time_lbl.pack(fill="x")
        self.L(f, t("first_time"), "dim", wraplength=760).pack(fill="x", pady=6)
        self.cancel_btn = Btn(f, t("cancel"), lambda: self.builder.cancel(), self.fonts["big"], pad=(20, 5))
        self.cancel_btn.pack(side="bottom", pady=6)   # packed first so a small screen cuts the log, not the button
        outer, box = self.card(f)
        outer.pack(fill="both", expand=True, pady=6)
        self.log = tk.Text(box, wrap="word", height=8, bg=INK, fg=TEXT, bd=0, padx=8, pady=6, font=self.fonts["mono"], state="disabled")
        sb = tk.Scrollbar(box, command=self.log.yview)
        self.log.config(yscrollcommand=sb.set)
        sb.pack(side="right", fill="y")
        self.log.pack(fill="both", expand=True)
        self.t0 = time.time()
        self.running, self.progress, self.stage_idx, self.result = True, 0.0, -1, None
        self.tick()
        self.builder = core.Builder(core.default_cache(), out)
        self.builder.cb = self.on_event
        threading.Thread(target=self.work, args=(game,), daemon=True).start()

    def add_log(self, line):
        self.log.config(state="normal")
        self.log.insert("end", line.rstrip() + "\n")
        self.log.see("end")
        self.log.config(state="disabled")

    def stage_of(self, p):
        acc = 0.0
        for i, (_, w) in enumerate(core.WEIGHTS):
            acc += w
            if p < acc - 1e-9:
                return i
        return len(core.WEIGHTS) - 1

    def on_event(self, ev, **d):
        if ev == "status":
            def f():
                if not self.running:
                    return
                self.st_lbl.config(text=d["text"])
                if "/" not in d["text"].rsplit("(", 1)[-1]:   # not the per-file compile counter
                    self.add_log(d["text"])
            self.post(f)
        elif ev == "progress":
            def g():
                if not self.running:
                    return
                self.progress = d["value"]
                self.bar.config(value=d["value"] * 1000)
                i = self.stage_of(d["value"])
                if i != self.stage_idx:
                    self.stage_idx = i
                    self.stage_lbl.config(text=t("stage_line", n=i + 1, total=len(core.WEIGHTS), name=S["stages"].get(strings.LANG, S["stages"]["en"])[i]))
            self.post(g)
        elif ev == "log":
            self.post(lambda: self.running and self.add_log(d["line"]))

    def tick(self):
        if self.running:
            e = int(time.time() - self.t0)
            txt = t("elapsed", m=e // 60, s=e % 60)
            if self.progress > 0.12 and e > 90:   # the compile stage dominates: extrapolate only once it is under way
                txt += t("remaining", m=max(1, int(e * (1 - self.progress) / self.progress / 60 + 0.5)))
            self.time_lbl.config(text=txt)
            self.root.after(1000, self.tick)

    def work(self, game):
        try:
            out = self.builder.build(game, self.kit, self.pctools)
            self.post(lambda: self.done(out))
        except core.Cancelled:
            self.post(lambda: (setattr(self, "running", False), self.main_screen()))
        except core.BuildError as e:
            self.post(lambda: self.failed(str(e)))
        except Exception as e:   # never leave the user with a frozen window
            self.post(lambda: self.failed(t("err_generic", why=f"{type(e).__name__}: {e}")))

    # ---- screen 3: done / failed -------------------------------------------------------------------------------------------
    def done(self, out):
        self.running = False
        self.result = "done"
        f = self.new_frame()
        self.header(f)
        self.L(f, t("done_title"), "head", font=self.fonts["h2"]).pack(fill="x", pady=(10, 0))
        self.L(f, t("done_folder", path=out), wraplength=760).pack(fill="x", pady=(4, 10))
        for k in ("done1", "done2", "done3"):
            outer, box = self.card(f, padx=12, pady=8)
            outer.pack(fill="x", pady=5)
            self.L(box, t(k), "sel", wraplength=720, font=self.fonts["norm"]).pack(fill="x")
        self.L(f, t("done_note"), "dim", wraplength=760).pack(fill="x", pady=8)
        r = tk.Frame(f, bg=BG)
        r.pack(pady=6)
        Btn(r, t("open_out"), lambda: open_folder(out), self.fonts["big"], pad=(16, 7), primary=True).pack(side="left", padx=6)
        Btn(r, t("close"), self.root.destroy, self.fonts["big"], pad=(16, 7)).pack(side="left", padx=6)
        open_folder(out)

    def failed(self, msg):
        self.running = False
        self.result = "failed"
        f = self.new_frame()
        self.L(f, t("failed_title"), "err", font=self.fonts["h2"]).pack(fill="x")
        outer, box = self.card(f)
        outer.pack(fill="both", expand=True, pady=10)
        txt = tk.Text(box, wrap="word", height=14, bg=INK, fg=TEXT, bd=0, padx=10, pady=8, font=self.fonts["norm"])
        txt.insert("1.0", msg)
        txt.config(state="disabled")
        txt.pack(fill="both", expand=True)
        r = tk.Frame(f, bg=BG)
        r.pack(pady=4)
        Btn(r, t("open_logs"), lambda: open_folder(core.default_cache() / "logs"), self.fonts["big"], pad=(14, 6)).pack(side="left", padx=6)
        Btn(r, t("report_btn"), lambda: webbrowser.open(pins.ISSUES), self.fonts["big"], pad=(14, 6)).pack(side="left", padx=6)
        Btn(r, t("again"), self.main_screen, self.fonts["big"], pad=(14, 6), primary=True).pack(side="left", padx=6)
        self.L(f, t("report_hint"), "dim", wraplength=740).pack(fill="x", pady=(6, 0))


def main():
    try:
        core.check_platform()
    except core.BuildError as e:
        strings.detect()
        r = tk.Tk()
        r.withdraw()
        messagebox.showerror(t("title", plat=t("plat_" + core.PLAT)), str(e))
        return 1
    if core.IS_WIN:   # crisp text on high-DPI screens
        try:
            import ctypes
            ctypes.windll.shcore.SetProcessDpiAwareness(1)
        except Exception:
            pass
    root = tk.Tk()
    App(root)
    root.mainloop()
    return 0


def shot(root, path):
    """Screenshot of this window only (headless test only; needs ImageMagick's import and an X display)."""
    try:
        subprocess.run(["import", "-window", hex(root.winfo_id()), str(path)], check=False, timeout=30)
    except Exception:
        pass


def selftest(args):
    """Headless test: selftest <game> <out> <kit> <pctools> [screenshot prefix]. Fills the window like a user would, presses the build
    button, waits for the end and returns 0 only if the done screen came up and owlboy.vpk exists."""
    game, out, kit, pctools = args[:4]
    prefix = args[4] if len(args) > 4 else None
    os.environ["OWL_NO_OPEN"] = "1"
    root = tk.Tk()
    app = App(root, kit, pctools)
    app.out.set(out)
    state = {"rc": 3, "shots": set()}

    def snap(name):
        if prefix and name not in state["shots"]:
            state["shots"].add(name)
            root.update()
            shot(root, f"{prefix}-{name}.png")

    def step1():
        app.set_game(game)
        app.out_lbl.config(text=out)
        root.update()
        if not app.game.get():
            print("selftest: game rejected:", app.game_msg.cget("text"))
            state["rc"] = 2
            root.destroy()
            return
        snap("1-choose")
        if os.environ.get("OWL_SELFTEST_SHOT_ONLY"):   # window test without a build (used under Wine)
            state["rc"] = 0
            root.destroy()
            return
        app.build_btn.invoke()
        root.after(2000, watch)

    def watch():
        if app.running:
            if app.progress > 0.3:
                snap("2-progress")
            root.after(1000, watch)
            return
        snap("3-end")
        ok = app.result == "done" and (pathlib.Path(out) / "owlboy.vpk").is_file()
        print("selftest:", app.result, "vpk" if ok else "no vpk")
        state["rc"] = 0 if ok else 1
        root.after(500, root.destroy)

    root.after(800, step1)
    root.mainloop()
    return state["rc"]
