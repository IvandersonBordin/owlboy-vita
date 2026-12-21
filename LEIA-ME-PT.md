<h1 align="center">Owlboy para PlayStation Vita</h1>

<p align="center">
  <img src="docs/media/cover.png" alt="Tela de título do Owlboy rodando no port" width="720">
</p>

<p align="center">
  <b>Port nativo e não oficial de <i>Owlboy</i> para o PS Vita.</b><br>
  O código C# do jogo é traduzido para C++ e compilado para o console, sem emulador.<br>
  <a href="README.md">Read in English</a>
</p>

> [!IMPORTANT]
> **Ainda não há nada para baixar.** Esta página só apresenta o projeto. Por enquanto, o código é privado e não há data de lançamento.

<p align="center">
  <img src="docs/media/jungle.png" alt="Uma fase na selva" width="49%">
  <img src="docs/media/temple.png" alt="O templo das corujas" width="49%">
</p>
<p align="center"><sub>Capturas da versão traduzida rodando em um PC, o mesmo código que é compilado para o Vita.</sub></p>

<p align="center">
  <img src="docs/media/vita-cliffs.png" alt="Voando entre penhascos em um PS Vita, com as dicas dos botões L e R" width="49%">
  <img src="docs/media/vita-sky.png" alt="Uma ilha no céu ao entardecer em um PS Vita" width="49%">
</p>
<p align="center"><sub>Capturas tiradas em um PS Vita de verdade. O número verde no canto é o contador de quadros de um plugin do console, não faz parte do jogo.</sub></p>

## 📊 Situação atual

O jogo roda em um PS Vita de verdade e já foi jogado em sessões de 10 a 15 minutos, passando por várias áreas: a vila, as casas, o templo das corujas, cavernas, ilhas no céu e cenas noturnas.

| Área | Situação |
| --- | --- |
| Tela de título e menus | ✅ Funcionando |
| Gráficos | ✅ Desenhados na escala 2x do próprio jogo e reduzidos com suavização para a tela de 960x544 do Vita, com o mesmo visual da versão de PC |
| Velocidade | 🟡 60 FPS na maior parte das cenas; de 31 a 50 FPS com efeitos pesados (cachoeiras, neblina, noite). Em otimização |
| Carregamento | ✅ De 1 a 4 segundos ao trocar de área (antes levava até 10) |
| Som | ✅ Funcionando; os arquivos de som são lidos por um cache na memória, sem atrasos de áudio nos últimos registros |
| Controles | ✅ Adaptados ao Vita, com as dicas de botões do jogo redesenhadas no padrão do Vita |
| Estabilidade | 🟡 Depois de muitas trocas de área o jogo pode ficar sem memória e fechar; a causa está sendo corrigida |
| Salvamento | ⚪ Ainda não testado no console |

## 🎮 Controles

O port usa o próprio esquema de PlayStation do jogo. O Vita não tem L2/R2 nem L1/R1, então:

| Vita | Faz o papel de |
| --- | --- |
| L / R | L2 / R2 |
| Tocar na metade esquerda / direita da tela | L1 / R1 |

As dicas de botões do jogo foram redesenhadas pixel a pixel no estilo original: teclas **L** e **R**, uma pequena tela de toque para as ações de toque, e **START** / **SELECT**.

## ⚙️ Como funciona

*Owlboy* foi escrito em C# e normalmente roda sobre um ambiente .NET, pesado para o Vita. Este port traduz o código antes:

1. Um tradutor converte o código C# do jogo para C++.
2. Uma pequena biblioteca fornece o que o jogo espera do .NET.
3. O resultado é compilado para o processador ARM do Vita, com gráficos pela vitaGL e som pela FAudio.

Em um PC, a versão traduzida precisa de cerca de 1,8 vez menos ciclos de processador que a original.

## ❓ Perguntas

**Vou precisar ter o jogo?** Sim. Nada do jogo é distribuído aqui, e qualquer versão futura vai exigir a sua própria cópia.

**Quando será lançado?** Não há data. Antes, o jogo inteiro precisa ser testado no console.

**Posso ver ou usar o código?** Ainda não.

## 🤖 Como este port é feito

O projeto é feito com ajuda de IA. O código é escrito com um assistente de programação ([Claude Code](https://claude.com/claude-code), da Anthropic). Ivanderson Bordin dirige o trabalho, decide o que construir e testa as versões em um PS Vita de verdade.

## 🙏 Créditos

- **[D-Pad Studio](https://www.dpadstudio.com)**, por *Owlboy*. Se você gosta do jogo, apoie o estúdio comprando-o.
- **ladxhd-vita**, de Maximilian Vogt, projeto do qual o tradutor e a biblioteca derivam.
- **[FNA](https://fna-xna.github.io)**, **[vitaGL](https://github.com/Rinnegatamante/vitaGL)**, **[VitaSDK](https://vitasdk.org)** e a comunidade homebrew do PS Vita.

## 📜 Direitos

O texto desta página é © 2026 Ivanderson Bordin, todos os direitos reservados. Não é concedida licença para copiar, modificar ou redistribuir.

*Owlboy* e suas marcas pertencem aos respectivos donos. Este projeto é não oficial e sem fins comerciais, e não tem vínculo com a D-Pad Studio nem aprovação dela. As capturas de tela, incluindo a capa, mostram a arte e o logotipo do próprio jogo, que pertencem à D-Pad Studio.
