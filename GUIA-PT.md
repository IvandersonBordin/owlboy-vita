# Owlboy para PS Vita — guia em português

<p align="center"><img src="docs/media/cover.png" alt="Tela de título do Owlboy rodando no port" width="720"></p>

Um port nativo e não oficial do *Owlboy* para o PS Vita. O código C# do jogo é traduzido para C++ e compilado para o console: não é emulador.

> **Beta.** Roda a 60 FPS na maior parte das cenas e já foi jogado num PS Vita de verdade em muitas áreas, mas o jogo inteiro ainda não foi
> testado até o fim. Se algo der errado, [conte pra gente](#-relatar-problemas) (em português ou inglês).

<p align="center">
  <img src="docs/media/vita-cliffs.png" alt="Voando entre penhascos num PS Vita" width="49%">
  <img src="docs/media/vita-sky.png" alt="Uma ilha no céu ao entardecer num PS Vita" width="49%">
</p>
<p align="center"><sub>Fotos tiradas num PS Vita de verdade. O número verde no canto é o contador de quadros de um plugin do console, não faz parte do jogo.</sub></p>

## 📊 Situação

| Parte | Estado |
| --- | --- |
| Gráficos | ✅ Desenhado na escala 2x do jogo e reduzido com suavidade para a tela 960x544, como na versão de PC |
| Velocidade | ✅ 60 FPS na maior parte das cenas, inclusive água, neblina e noite |
| Carregamento | ✅ De 1 a 4 segundos ao trocar de área |
| Som | ✅ Funcionando |
| Saves | ✅ Funcionando |
| Jogo inteiro | 🟡 Ainda não foi jogado até o fim no console |

## 🚀 Como montar

Você precisa da **sua própria cópia do Owlboy da Steam** e de um PS Vita com **HENkaku/Ensō**, VitaShell e o **libshacccg.suprx** extraído.
Nada do jogo é distribuído aqui: você monta a versão do Vita no seu computador, com um clique.

### Antes de começar

- **Arquivos do jogo.** A ferramenta aceita a versão **Steam** do Owlboy, tanto os arquivos de **Linux** quanto os de **Windows** (qualquer
  um dos dois serve em qualquer computador; os de Windows dão o mesmo programa). Se os seus arquivos forem diferentes, ela para no primeiro
  passo e mostra quais são diferentes; nada é montado. A versão **GOG** ainda **não foi verificada**: pode ser recusada. Relatos são bem-vindos.
- **Espaço no cartão de memória.** Uns **0,6 GB** no Vita: a pasta de dados do jogo tem uns 510 MB e o `owlboy.vpk` instalado, uns 22 MB.
  O arquivo VPK pode ser apagado depois de instalar. No computador, precisa de uns 4 GB livres durante a montagem.
- **libshacccg.suprx** é o compilador de shaders da Sony, que não podemos distribuir. Muitos jogos homebrew precisam dele, então você talvez já
  o tenha em `ur0:data/libshacccg.suprx`. Se não, os guias de homebrew do PS Vita em [vita.hacks.guide](https://vita.hacks.guide) explicam
  como extraí-lo do seu próprio console.
- **Plugins de overclock.** O jogo ajusta os próprios clocks (CPU 444 MHz, GPU 166 MHz). Plugins de overclock podem sobrescrevê-los e
  causar travamentos; se o jogo travar, desligue-os para o Owlboy.

### 1. Monte a versão do Vita

Baixe a ferramenta para o seu computador na **[versão mais recente](../../releases/latest)**:

| Seu computador | Baixe | Depois |
| --- | --- | --- |
| 🪟 **Windows** 10/11 (64 bits) | `OwlboyVitaBuilder-WINDOWS.zip` | extraia e dê dois cliques em `OwlboyVitaBuilder.exe` |
| 🐧 **Linux** (64 bits) | `OwlboyVitaBuilder-LINUX.tar.gz` | extraia e dê dois cliques (ou rode) `OwlboyVitaBuilder` |

Abre uma janela em português com três passos: **escolha a pasta do seu Owlboy**, escolha onde salvar o resultado e clique em
**Montar meu jogo de Vita**.

> O Windows pode dizer que "protegeu o computador", porque o programa não tem assinatura digital: clique em **Mais informações** e depois
> em **Executar assim mesmo**. A primeira montagem leva de 20 a 60 minutos, baixa uns 140 MB de ferramentas gratuitas e precisa de uns
> 4 GB livres no disco.

### 2. Instale no Vita

No fim, a ferramenta abre uma pasta com duas coisas:

1. **`owlboy.vpk`**: copie para o Vita e instale com o VitaShell (abra o arquivo e aperte ✕).
2. **`owlboy/`**: copie a pasta inteira para `ux0:data/`.

Abra a bolha do **Owlboy** na LiveArea e jogue. Esses arquivos contêm a sua cópia do jogo: não compartilhe.

**Saves.** Ficam em `ux0:data/owlboy/user`, nunca nos arquivos que a ferramenta gera. Para atualizar para uma versão nova, instale o novo
`owlboy.vpk` e copie a nova pasta `owlboy/` por cima da antiga, escolhendo "substituir": a pasta `user` (seus saves) é mantida. **Não**
apague a pasta `owlboy/` antiga antes. Vale fazer uma cópia de segurança da pasta `user` antes de qualquer atualização.

## ⚠️ Problemas conhecidos (ainda estamos trabalhando neles)

- **Área da lava: cerca de 45 FPS.** A área de lava da segunda dungeon roda a cerca de 45 FPS em vez de 60. O efeito de calor (a imagem
  tremendo sobre a lava) é o que mais pesa no chip gráfico do Vita. Mantivemos o efeito para o jogo ficar igual ao original, e seguimos
  procurando um jeito de deixar mais rápido. Todo o resto que medimos roda a 60 FPS; alguns momentos bem cheios podem cair um pouco.
- **O console pode desligar (crash da GPU).** Nos testes, o Vita às vezes desligou sozinho com um erro gráfico. Todos esses casos foram com
  o clock gráfico mais alto; o jogo agora usa um menor (166 MHz) e não travou com ele nos nossos testes até agora, mas foram testes curtos.
  Sessões longas ainda estão sendo testadas. **Salve com frequência.** Também pode ser um problema só do nosso console de testes: só foi
  visto no PS Vita em que testamos, e esse mesmo console já teve crash gráfico em jogos oficiais. Se acontecer no seu, relate para a gente.
- **Memória em sessões muito longas.** Antes das correções, uma sessão muito longa ficou sem memória. Não aconteceu mais, mas ainda não
  confirmamos isso em muitas horas seguidas de jogo. Se o jogo fechar depois de muito tempo, mande o registro.
- **Pausas curtas.** Trocar de área leva de 2 a 3 segundos e fica um pouco mais lento quanto mais tempo você joga; logo depois pode haver
  uma travadinha curta (cerca de 0,2 s). Abrir o menu de pausa muitas vezes seguidas também pode dar uma travadinha.
- **Um erro raro do jogo fecha o jogo** em vez de mostrar uma mensagem. O registro (`log.txt`) guarda o que aconteceu; mande para a gente.
- **Ainda não foi jogado até o fim.** Muitas áreas foram testadas num Vita de verdade, mas não o jogo inteiro; as áreas finais são as menos
  testadas.
- Só o PS Vita (portátil) foi testado, não o PS TV. A versão **GOG** do jogo ainda não foi verificada com a ferramenta.
- **Plugins de overclock** (por exemplo VitaGrafix ou os que mudam o clock) podem passar por cima dos clocks do jogo e aumentar a chance de
  travar: desligue-os para o Owlboy.

## 🎮 Controles

| Vita | Faz o papel de |
| --- | --- |
| L / R | L2 / R2 |
| Tocar na metade esquerda / direita da tela | L1 / R1 |

Os ícones de botões do jogo foram redesenhados pixel a pixel no estilo original, para o Vita.

## 🐞 Relatar problemas

Se o jogo travar, fechar sozinho, o som ficar estranho, algo não funcionar como no original, ou a ferramenta der erro no seu computador,
conte para a gente. Cada relato ajuda a deixar o port melhor para todo mundo.

**1. Crie uma conta no GitHub** (é grátis): [github.com/signup](https://github.com/signup). Só precisa fazer isso uma vez.

**2. Pegue o registro do jogo no Vita** (se o problema foi no jogo):
1. Abra o **VitaShell** no Vita.
2. Aperte **SELECT** para ligar o FTP (aparece um endereço como `ftp://192.168.x.x:1337`) ou ligue o cabo USB e escolha **USB** no menu do VitaShell.
3. No computador, entre em `ux0:/data/owlboy/` e copie os arquivos **`log.txt`** (a última sessão) e **`log-old.txt`** (a sessão anterior).
   Se o jogo fechou sozinho, copie os registros antes de abrir o jogo de novo.
4. Se puder, tire uma foto da tela no momento do problema (**PS + Start**; as fotos ficam no aplicativo Fotos do Vita).

**3. Se o erro foi na ferramenta (builder):** na tela de erro, clique em **"Abrir os registros"** e pegue o arquivo da etapa que falhou.
Antes de anexar, abra o arquivo num editor de texto e troque o seu **nome de usuário** e nomes de pastas pessoais por `XXX`, se não quiser
que fiquem públicos. Na mesma tela, o botão **"Relatar um problema"** abre a página de relato.

**4. Abra o relato:** vá em **[Relatar um erro](../../issues/new/choose)**, escolha **"Bug report / Relatar um erro"** e preencha:
o que aconteceu, onde (área do jogo ou etapa da ferramenta), o que você estava fazendo e se acontece sempre. Arraste os arquivos e as fotos
para a caixa de texto para anexar. Pode escrever em português ou inglês.

**Antes de enviar**, dê uma olhada se alguém já relatou o mesmo problema na lista de [issues](../../issues). Se sim, comente lá com o que
você viu. Nunca coloque senhas, e-mail ou dados pessoais no relato: tudo ali fica público.

Lemos todos os relatos e corrigimos o que der o mais rápido possível.

## 🙏 Créditos

- **D-Pad Studio**, pelo *Owlboy*. Se você gosta do jogo, apoie comprando.
- **ladxhd-vita**, de Maximilian Vogt: o tradutor e o runtime partem dele.
- **vitaGL** e **vitaShaRK**, de Rinnegatamante.
- **FNA**, **FNA3D**, **FAudio** e **Theorafile**, de Ethan Lee e colaboradores.
- **MojoShader**, de Ryan C. Gordon, e **MonoKickstart**, de Ethan Lee.
- **VitaSDK**, **SDL2**, **HENkaku**, **Ensō**, **VitaShell** e a comunidade de homebrew do PS Vita.
- O coletor de memória **Boehm-Demers-Weiser**, **ILSpy** (ICSharpCode.Decompiler), **Roslyn** e **.NET**, **Mono**, **SharpFont**,
  **K4os.Compression.LZ4**, os codecs da **Xiph.Org**, **FreeType**, **Python**, **PyInstaller** e **Ninja**.
- A skill **vita-port**, de yannis100.
- A lista completa, com as licenças, está em [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md).

Feito com ajuda de IA ([Claude Code](https://claude.com/claude-code), da Anthropic). Ivanderson Bordin dirige o trabalho e testa cada versão
num PS Vita de verdade. Código sob a licença GNU GPL versão 3. Projeto não oficial, sem fins comerciais, sem ligação com a D-Pad Studio.
