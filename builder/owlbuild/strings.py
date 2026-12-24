"""User-visible texts (English and Brazilian Portuguese). t(key, **kw) formats with the active language."""
import locale, os

LANG = "en"


def detect(force=None):
    global LANG
    code = force or os.environ.get("OWL_LANG", "")
    if not code:
        try:
            code = locale.getlocale()[0] or ""
        except Exception:
            code = ""
        if not code:
            code = os.environ.get("LANG", "")
        if not code and os.name == "nt":
            try:
                import ctypes
                code = locale.windows_locale.get(ctypes.windll.kernel32.GetUserDefaultUILanguage(), "")
            except Exception:
                code = ""
    LANG = "pt" if code.lower().startswith("pt") else "en"
    return LANG


def t(key, **kw):
    table = S.get(key)
    if table is None:
        return key
    return table.get(LANG, table["en"]).format(**kw)


S = {
    "plat_windows": {"en": "Windows", "pt": "Windows"},
    "plat_linux": {"en": "Linux", "pt": "Linux"},
    "st_verify": {"en": "Checking your Owlboy folder", "pt": "Verificando a pasta do seu Owlboy"},
    "st_edition": {"en": "Game edition: {name}", "pt": "Edição do jogo: {name}"},
    "st_dl": {"en": "Downloading {name} ({size})", "pt": "Baixando {name} ({size})"},
    "st_extract": {"en": "Unpacking {name}", "pt": "Descompactando {name}"},
    "st_decomp": {"en": "Reading the game's program ({name})", "pt": "Lendo o programa do jogo ({name})"},
    "st_translate": {"en": "Translating the game to C++", "pt": "Traduzindo o jogo para C++"},
    "st_compile0": {"en": "Compiling for the Vita", "pt": "Compilando para o Vita"},
    "st_compile": {"en": "Compiling for the Vita ({done}/{total})", "pt": "Compilando para o Vita ({done}/{total})"},
    "st_link": {"en": "Linking and packing owlboy.vpk", "pt": "Ligando e empacotando o owlboy.vpk"},
    "st_art": {"en": "Drawing the LiveArea pictures", "pt": "Desenhando as imagens da LiveArea"},
    "st_data": {"en": "Preparing the data folder", "pt": "Preparando a pasta de dados"},
    "st_icons": {"en": "Drawing the Vita button pictures", "pt": "Desenhando as imagens dos botões do Vita"},
    "st_pack": {"en": "Converting the textures for the Vita's GPU", "pt": "Convertendo as texturas para a GPU do Vita"},
    "st_copy": {"en": "Copying the game's files", "pt": "Copiando os arquivos do jogo"},
    "st_done": {"en": "Done", "pt": "Pronto"},
    "err_platform": {"en": "This builder needs {want} on a 64-bit Intel/AMD computer (found: {have}).",
                     "pt": "Este construtor precisa de {want} em um computador Intel/AMD de 64 bits (encontrado: {have})."},
    "err_nogame": {"en": "Choose the folder of your Owlboy (the one with Owlboy.exe).",
                   "pt": "Escolha a pasta do seu Owlboy (a que tem o Owlboy.exe)."},
    "err_no_exe": {"en": "Owlboy.exe was not found in that folder. Choose the folder where Owlboy is installed.",
                   "pt": "O Owlboy.exe não foi encontrado nessa pasta. Escolha a pasta onde o Owlboy está instalado."},
    "err_missing": {"en": "These files of the game are missing: {names}. The installation looks incomplete.",
                    "pt": "Faltam estes arquivos do jogo: {names}. A instalação parece incompleta."},
    "err_version": {"en": "This version of Owlboy is not supported.\n{details}\nSupported: {editions}.\n"
                          "Use the Steam edition of Owlboy, up to date; if it is that one, tell us the file names above so that we can add it.",
                    "pt": "Esta versão do Owlboy não é suportada.\n{details}\nSuportada: {editions}.\n"
                          "Use a edição Steam do Owlboy, atualizada; se for essa, conte-nos os nomes dos arquivos acima para a adicionarmos."},
    "err_version_line": {"en": "  {name}: {found}", "pt": "  {name}: {found}"},
    "err_version_absent": {"en": "missing", "pt": "ausente"},
    "err_version_diff": {"en": "different file (sha256 {h}...)", "pt": "arquivo diferente (sha256 {h}...)"},
    "warn_version": {"en": "WARNING: unknown game version, going on because you asked for it. It may fail or play wrongly.",
                     "pt": "AVISO: versão do jogo desconhecida; seguindo porque você pediu. Pode falhar ou funcionar errado."},
    "err_download": {"en": "Could not download {name}: {why}\nCheck your internet connection and try again.",
                     "pt": "Não foi possível baixar {name}: {why}\nVerifique sua conexão com a internet e tente de novo."},
    "err_sha": {"en": "The file of {name} is not the expected one (checksum mismatch). Try again; if it repeats, report it.",
                "pt": "O arquivo de {name} não é o esperado (soma de verificação diferente). Tente de novo; se repetir, avise."},
    "err_nokit": {"en": "The release files ({name}) are not published yet. Pass --kit and --pctools with local files.",
                  "pt": "Os arquivos da versão ({name}) ainda não foram publicados. Use --kit e --pctools com arquivos locais."},
    "err_lock": {"en": "Another builder (process {pid}) is already using this cache folder. Wait for it to finish, or close it, and try again.\nIf no builder is running, delete the file {path}.",
                 "pt": "Outro construtor (processo {pid}) já está usando esta pasta de cache. Espere terminar, ou feche-o, e tente de novo.\nSe nenhum estiver rodando, apague o arquivo {path}."},
    "err_space": {"en": "Not enough free disk space on {path}: about {need} GB are needed, {have} GB are free.",
                  "pt": "Pouco espaço livre em {path}: são necessários cerca de {need} GB, há {have} GB livres."},
    "err_step": {"en": "A step failed: {step}\nSee the log: {log}\n{tail}",
                 "pt": "Uma etapa falhou: {step}\nVeja o registro: {log}\n{tail}"},
    "err_novpk": {"en": "The VPK was not made. See {log}", "pt": "O VPK não foi feito. Veja {log}"},
    "err_cancel": {"en": "Cancelled.", "pt": "Cancelado."},
    "cli_done": {"en": "Done. Output folder:", "pt": "Pronto. Pasta de saída:"},
    "cli_time": {"en": "Total time: {s} s", "pt": "Tempo total: {s} s"},
    # window
    "title": {"en": "Owlboy Vita Builder 0.1.0 beta ({plat})", "pt": "Montador de Owlboy para Vita 0.1.0 beta ({plat})"},
    "intro": {"en": "Makes the PS Vita version of Owlboy from your own copy of the game. Nothing from the game is distributed: "
                    "the game is read, translated and compiled on this computer.",
              "pt": "Monta a versão de PS Vita do Owlboy a partir da sua própria cópia do jogo. Nada do jogo é distribuído: "
                    "ele é lido, traduzido e compilado neste computador."},
    "step1": {"en": "1. Choose your Owlboy folder", "pt": "1. Escolha a pasta do seu Owlboy"},
    "step1_hint": {"en": "The folder that holds Owlboy.exe. Steam installs it in:\n  Windows: C:\\Program Files (x86)\\Steam\\steamapps\\common\\Owlboy\n"
                         "  Linux: ~/.local/share/Steam/steamapps/common/Owlboy",
                   "pt": "A pasta onde fica o Owlboy.exe. A Steam instala em:\n  Windows: C:\\Program Files (x86)\\Steam\\steamapps\\common\\Owlboy\n"
                         "  Linux: ~/.local/share/Steam/steamapps/common/Owlboy"},
    "step2": {"en": "2. Choose where to save the result", "pt": "2. Escolha onde salvar o resultado"},
    "step2_hint": {"en": "A folder will receive owlboy.vpk and the folder owlboy (about 0.5 GB).",
                   "pt": "Essa pasta vai receber o owlboy.vpk e a pasta owlboy (cerca de 0,5 GB)."},
    "step3": {"en": "3. Build", "pt": "3. Montar"},
    "build_btn": {"en": "Build my Vita game", "pt": "Montar meu jogo de Vita"},
    "first_time": {"en": "The first time takes 20 to 60 minutes (depending on your processor) and downloads about 140 MB of free tools; "
                         "it needs about 4 GB of free disk space. The computer stays busy: leave it alone until it ends.",
                   "pt": "A primeira vez leva de 20 a 60 minutos (conforme o processador) e baixa cerca de 140 MB de ferramentas gratuitas; "
                         "precisa de uns 4 GB livres no disco. O computador fica ocupado: deixe-o em paz até terminar."},
    "choose": {"en": "Choose...", "pt": "Escolher..."},
    "none": {"en": "(nothing chosen)", "pt": "(nada escolhido)"},
    "pick_game_title": {"en": "Choose the Owlboy folder", "pt": "Escolha a pasta do Owlboy"},
    "pick_out_title": {"en": "Choose the output folder", "pt": "Escolha a pasta de saída"},
    "game_ok": {"en": "Found: {edition}", "pt": "Encontrado: {edition}"},
    "autodetected": {"en": "Found it for you.", "pt": "Encontrei para você."},
    "elapsed": {"en": "Elapsed: {m}:{s:02d}", "pt": "Tempo: {m}:{s:02d}"},
    "remaining": {"en": "   about {m} min left", "pt": "   faltam cerca de {m} min"},
    "stage_line": {"en": "Stage {n} of {total}: {name}", "pt": "Etapa {n} de {total}: {name}"},
    "stages": {"en": ["Check the game", "Tools", "Read the game", "Translate", "Compile (the longest)", "Link and pack", "Data folder"],
               "pt": ["Verificar o jogo", "Ferramentas", "Ler o jogo", "Traduzir", "Compilar (a mais longa)", "Ligar e empacotar", "Pasta de dados"]},
    "cancel": {"en": "Cancel", "pt": "Cancelar"},
    "credits_btn": {"en": "Credits", "pt": "Créditos"},
    "credits_title": {"en": "Credits", "pt": "Créditos"},
    "credits": {"en": "Port by Ivanderson Bordin, made with the help of AI.\n\n"
                      "Owlboy is by D-Pad Studio: if you like it, support them by buying it.\n\n"
                      "Built on the work of:\n"
                      "\u2022 ladxhd-vita (Maximilian Vogt): the translator and the runtime start from it\n"
                      "\u2022 vitaGL and vitaShaRK (Rinnegatamante)\n"
                      "\u2022 FNA, FNA3D, FAudio, Theorafile and MonoKickstart (Ethan Lee and contributors); MojoShader (Ryan C. Gordon)\n"
                      "\u2022 VitaSDK, SDL2, HENkaku, Ens\u014d, VitaShell and the PS Vita homebrew community\n"
                      "\u2022 Boehm-Demers-Weiser garbage collector; libogg, libvorbis and libtheora (Xiph.Org); zlib, libpng, bzip2, FreeType, math-neon\n"
                      "\u2022 ILSpy (ICSharpCode.Decompiler), Roslyn and .NET (.NET Foundation and Microsoft); Mono; SharpFont; K4os.Compression.LZ4 (Milosz Krajewski)\n"
                      "\u2022 Python, Tcl/Tk, PyInstaller and Ninja\n"
                      "\u2022 the vita-port skill (yannis100)\n\n"
                      "Full list with licences: THIRD_PARTY_NOTICES.md in the project on GitHub.",
                "pt": "Port de Ivanderson Bordin, feito com ajuda de IA.\n\n"
                      "Owlboy é da D-Pad Studio: se você gosta do jogo, apoie comprando.\n\n"
                      "Feito sobre o trabalho de:\n"
                      "\u2022 ladxhd-vita (Maximilian Vogt): o tradutor e o runtime partem dele\n"
                      "\u2022 vitaGL e vitaShaRK (Rinnegatamante)\n"
                      "\u2022 FNA, FNA3D, FAudio, Theorafile e MonoKickstart (Ethan Lee e colaboradores); MojoShader (Ryan C. Gordon)\n"
                      "\u2022 VitaSDK, SDL2, HENkaku, Ens\u014d, VitaShell e a comunidade de homebrew do PS Vita\n"
                      "\u2022 coletor de memória Boehm-Demers-Weiser; libogg, libvorbis e libtheora (Xiph.Org); zlib, libpng, bzip2, FreeType, math-neon\n"
                      "\u2022 ILSpy (ICSharpCode.Decompiler), Roslyn e .NET (.NET Foundation e Microsoft); Mono; SharpFont; K4os.Compression.LZ4 (Milosz Krajewski)\n"
                      "\u2022 Python, Tcl/Tk, PyInstaller e Ninja\n"
                      "\u2022 a skill vita-port (yannis100)\n\n"
                      "Lista completa com as licenças: THIRD_PARTY_NOTICES.md no projeto do GitHub."},
    "report_btn": {"en": "Report a problem", "pt": "Relatar um problema"},
    "report_hint": {"en": "To report it, open \u201cReport a problem\u201d (a free GitHub account is needed) and attach the log of the step that failed. "
                          "Before attaching, replace your user name and folder names in it with XXX if you do not want them public.",
                    "pt": "Para relatar, abra \u201cRelatar um problema\u201d (precisa de uma conta grátis no GitHub) e anexe o registro da etapa que falhou. "
                          "Antes de anexar, troque o seu nome de usuário e os nomes de pastas por XXX se não quiser que fiquem públicos."},
    "lang_btn": {"en": "Idioma: Português", "pt": "Language: English"},
    "done_title": {"en": "Done! Your Vita game is ready.", "pt": "Pronto! Seu jogo para o Vita está pronto."},
    "done_folder": {"en": "Saved in: {path}", "pt": "Salvo em: {path}"},
    "done1": {"en": "1. Copy owlboy.vpk to your Vita (USB cable or FTP) and install it with VitaShell.",
              "pt": "1. Copie o owlboy.vpk para o Vita (cabo USB ou FTP) e instale com o VitaShell."},
    "done2": {"en": "2. Copy the whole folder owlboy to ux0:data/ on the Vita.",
              "pt": "2. Copie a pasta inteira owlboy para ux0:data/ no Vita."},
    "done3": {"en": "3. Open the Owlboy bubble on the LiveArea screen and play. INSTALL.txt in that folder repeats these steps.",
              "pt": "3. Abra a bolha do Owlboy na tela LiveArea e jogue. O INSTALL.txt dessa pasta repete estes passos."},
    "done_note": {"en": "The Vita needs custom firmware (HENkaku/Enso) and libshacccg.suprx. These files contain your game: do not share them.",
                  "pt": "O Vita precisa de firmware customizado (HENkaku/Enso) e do libshacccg.suprx. Estes arquivos contêm o seu jogo: não os compartilhe."},
    "open_out": {"en": "Open the folder", "pt": "Abrir a pasta"},
    "close": {"en": "Close", "pt": "Fechar"},
    "failed_title": {"en": "Something went wrong", "pt": "Algo deu errado"},
    "err_generic": {"en": "Unexpected error: {why}", "pt": "Erro inesperado: {why}"},
    "open_logs": {"en": "Open the logs", "pt": "Abrir os registros"},
    "again": {"en": "Back", "pt": "Voltar"},
}

INSTALL = {
    "pt": """COMO INSTALAR NO PS VITA (Owlboy)

1. Instale o owlboy.vpk no Vita (VitaShell: copie para o Vita, abra o arquivo e confirme).
2. Copie a pasta "owlboy" desta pasta para ux0:data/ do Vita (fica ux0:data/owlboy).
3. O Vita precisa do libshacccg.suprx em ur0:data/ (o compilador de shaders da Sony, que não distribuímos).
   Se você roda homebrew com shaders, já tem; se não, siga o guia do VitaShell/"libshacccg" da comunidade.
4. Abra o Owlboy na LiveArea. Os jogos salvos ficam em ux0:data/owlboy/user.

Isto foi feito do seu próprio Owlboy neste computador; não compartilhe estes arquivos: eles contêm o jogo.
""",
    "en": """HOW TO INSTALL ON THE PS VITA (Owlboy)

1. Install owlboy.vpk on the Vita (VitaShell: copy it to the Vita, open the file and confirm).
2. Copy the folder "owlboy" from this folder to ux0:data/ on the Vita (it becomes ux0:data/owlboy).
3. The Vita needs libshacccg.suprx in ur0:data/ (Sony's shader compiler, which we do not distribute).
   If you already run homebrew that uses shaders you have it; if not, follow the community libshacccg guide for VitaShell.
4. Open Owlboy from the LiveArea. Saved games go to ux0:data/owlboy/user.

This was made from your own copy of Owlboy on this computer; do not share these files: they contain the game.
""",
}
