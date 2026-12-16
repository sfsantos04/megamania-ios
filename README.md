# MegaMania iOS — remaster fiel ao Atari 2600

Porte do **Megamania** (Activision, 1982, Atari 2600) para iPhone, com regras,
tabelas e sprites extraídos do disassembly do jogo original e arte moderna
(ilustrada, com volume e brilho) no lugar dos blocos de 8 px.

- App: Swift + SpriteKit (`App/GameScene.swift`), tela retrato.
- Motor: C99 (`core/mm.c`), roda em 60 Hz fixos no espaço nativo do TIA (160×192).
- Som: `scripts/make_sounds.py` sintetiza os 5 efeitos do ROM (TIA: AUDC/AUDF/AUDV
  extraidos de `ref/megamania.asm`) em WAV 31400 Hz, tocados por `App/Sfx.swift` (AVAudioPlayer).
- Arte: sprites 3D renderizados por ray marching (`tools/sdf_sprites.c`) e assados em PNG por
  `scripts/sdf_render.py` — a caixa 8×h e os frames de animação continuam os do ROM.
- Build: XcodeGen + GitHub Actions (`macos-15`) → IPA sem assinatura + capturas no simulador.

## O que veio do ROM (fonte: disassembly de Dennis Debro, milnak/atari-vcs-disassembly)

`tools/extract_tables.py` lê `ref/megamania.asm` e extrai byte a byte:

| dado | ROM | onde |
|---|---|---|
| sprites 8 px de cada inimigo e de cada frame de animação | `Hamburgers_0..2`, `Cookies_0..2`, `Bugs_0..2`, `RadialTires_0..2`, `Diamonds_0..3`, `SteamIrons_0..2`, `BowTies_0..3`, `SpaceDice` | `tools/sprites.json` |
| nave do jogador (22 linhas) | `BlasterGraphics` | idem |
| ordem/pontos das ondas | `PointValueTable` (BCD $20..$90: 20, 30, 40, 50, 60, 70, 80, 90, 90) | `core/mm.c` |
| energia | `MAX_ENERGY_VALUE = 83`, −1 a cada `frameCount & $1F` (32 frames ≈ 44 s) | `core/mm.c` |
| vidas | `INIT_NUM_LIVES = 3`, `MAX_NUM_LIVES = 6`, vida extra a cada 10.000 | idem |
| eixo X do jogador | `PLAYER_XMIN 24`, `PLAYER_XMAX 132`, `PLAYER_START_X 80` | idem |
| campo | `XMAX 160`, `H_KERNEL 144`, `H_ODD_ENEMY_WAVES 12`, `H_EVEN_ENEMY_WAVES 9` | idem |
| seções das ondas ímpares | 6 seções, rotação quando `oddAttackWaveVertPos >= 29` (só em frames com `frameCount & $50 == 0`) | `scroll_sections_down()` |
| padrão de movimento dos pneus | `(INIT_ENEMY_HORIZ_MOVE << 4) \| INIT_ENEMY_HORIZ_MOVE = $AA`, `rol` por seção | `move_formation_horizontally()` |
| cookies | ±1 px por frame conforme o bit 7 de `frameCount` | `mm_update()` |
| ferros | passeio aleatório limitado a 26..64 (`IRON_XMIN/XMAX`) | `mm_update()` |
| ondas pares depois do 1º ciclo | pausa nos frames 80..127 e passo duplo a partir de 128 | `mm_update()` |

## O que é aproximação (documentado, não é byte-exato)

- **Aleatoriedade**: o LFSR `NextRandom` do ROM não foi extraído; o motor usa um
  xorshift8 determinístico. Os tiros inimigos não caem nos mesmos frames do console.
- **Layout das ondas pares**: o kernel original desenha as 6 colunas com cópias
  NUSIZ (3 seções × esquerda/direita). O porte usa 6 colunas × 3 linhas
  escalonadas (18 inimigos), que é o que se vê na tela do console.
- **Ondas ímpares**: cada seção é um bloco de 12 linhas com 3 chunks de 4 linhas;
  cookies e ferros têm 2 chunks visíveis (12 inimigos), pneus e dados têm 3 (18).
- **Arte**: a caixa 8×h, os frames de animação e a ordem dos sprites são os do ROM; o
  objeto é um modelo 3D procedural (SDF) renderizado com luz key/fill/rim, sombra suave,
  AO e reflexo de ambiente. Os chunks das ondas ímpares são recortes do mesmo render.
- **Escala da nave**: a nave aparece 1,5× maior que os 8×12 px do kernel (liberdade de
  remaster; o resto da geometria de tela é 160×192 como no console).
- **Fundo**: nebulosa, planeta e estrelas são cenário do app, não existem no console.
- **Modos de jogo**: só o Game 1 (1 jogador, míssil guiado, fogo contínuo).
  Game 3 (míssil reto) e o modo 2 jogadores não foram implementados.
- **Som**: não implementado (o app é silencioso).
- **Tela de título/atract**: o app entra direto na onda 1 e tem piloto automático
  até o primeiro toque.

## O que está provado e o que não está

Provado neste repositório (rodando no Linux):
- `gcc -O2 -std=c99 tools/sdf_sprites.c -lm` e `python3 scripts/sdf_render.py`: 131 imagens
  (26 frames + 104 chunks + nave) geradas em ~22 s;
- `gcc -std=c99 -Wall -Wextra -Werror core/mm.c core/mm_test.c` e `./mm_test`:
  28/28 checagens (energia −1/32 frames, 20 pontos por hambúrguer, bônus de
  energia, 18/12 inimigos por onda, rotação das seções, game over, invariantes
  em 120 s de jogo com bot, determinismo).

Não executado ainda:
- compilação Swift/Xcode (não há Mac aqui; o primeiro build é no CI);
- build do IPA e capturas no simulador (dependem do repositório no GitHub);
- comparação frame a frame contra o ROM rodando em emulador 6507 (não foi feita).

## Rodar localmente (Linux)

```bash
gcc -std=c99 -Wall -Wextra -Werror -O2 -o mm_test core/mm.c core/mm_test.c && ./mm_test
gcc -std=c99 -Wall -Wextra -Werror -O2 -o mm_cli core/mm.c core/mm_cli.c
./mm_cli 210 0 > /tmp/frame.json
python3 scripts/render_preview.py /tmp/frame.json docs/preview_wave1.png
python3 scripts/make_sprites.py && python3 scripts/make_app_icon.py
```

`render_preview.py` é um **render de preview** (PIL) do frame do motor com a
mesma arte e o mesmo layout da cena; não é captura do simulador.

## Build iOS

CI em `.github/workflows/ios.yml`: job `core` (testes C no Ubuntu) e job `ipa`
(macos-15: XcodeGen, build iphoneos → IPA sem assinatura, build simulador,
boot do simulador, capturas em `docs/sim/`, release `build-<run>` com IPA +
PNGs). Instalação no aparelho: Sideloadly, SideStore ou ESign com Apple ID.
