# Développer une app

> Les noms de tuiles cités ici sont ceux de l'iPod compilé en français
> (`NANOPEN_LANG=fr` dans `linux/.env`). En anglais, la langue par défaut :
> Réglages = Settings, Musique = Music, Télécom. = Remote,
> Outils = Tools, Lien PC = PC link.

Ce guide suffit pour écrire une app, l'essayer dans l'émulateur et la mettre
sur l'iPod. Pour une app qui parle en Bluetooth, lis ensuite
[BLUETOOTH.md](BLUETOOTH.md). Les limites sont dans le
[README](../../README.fr.md#limites-à-garder-en-tête).

Sommaire : [comment ça tourne](#1-comment-ça-tourne) ·
[première app](#2-première-app-en-cinq-minutes) ·
[le squelette](#3-le-squelette-dune-app) · [l'écran](#4-lécran) ·
[le tactile et les boutons](#5-le-tactile-et-les-boutons) ·
[la tuile](#6-la-tuile) · [scripts et outils](#7-scripts-et-outils-sans-écran) ·
[ce qu'une app peut utiliser](#8-ce-quune-app-peut-utiliser) ·
[compiler](#9-compiler) · [émulateur](#10-essayer-dans-lémulateur) ·
[vrai iPod](#11-essayer-sur-le-vrai-ipod) · [tests](#12-écrire-un-test) ·
[règles du dépôt](#13-règles-du-dépôt) · [avant de copier](#14-avant-de-copier-sur-lipod)

## 1. Comment ça tourne

```
iPod (son système d'origine + NanoApps)
 └─ tuile « Linux » : charge iOS/linux.bin en mémoire et lui passe la main
     └─ Linux 6.18, tout en mémoire vive (rien n'est installé sur l'iPod)
         └─ /init                       initramfs/init
             ├─ un shell sur la console série
             └─ /bin/launcher           = perso/home.c, l'écran d'accueil
                 └─ une tape sur une tuile : fork + exec du programme
                    quand il se termine, l'accueil revient
```

- `linux.bin` (4,3 Mo) contient le noyau **et** tous les programmes (un
  « initramfs » dans le noyau). Changer une app, c'est refaire ce fichier.
- Une app est un processus Linux ordinaire, écrit en **C**, lié
  **statiquement** avec musl. Elle dessine dans `/dev/fb0` et lit le tactile et
  les boutons dans `/dev/input/event*`. `initramfs/ui.h` fait ce travail.
- Il n'y a pas de bibliothèque graphique, pas de gestionnaire de fenêtres :
  une seule app a l'écran à la fois, en entier.
- Linux a 62 Mo de mémoire. L'accueil affiche ce qui reste (42 Mo libres au
  démarrage dans l'émulateur).
- Rien n'est conservé d'un démarrage à l'autre : Linux ne sait pas écrire sur
  l'iPod (voir [§8](#8-ce-quune-app-peut-utiliser)).

Les trois dossiers où tu poses un fichier, sans rien déclarer ailleurs :

| Tu poses | Ça devient | Pour |
|---|---|---|
| `perso/apps/NOM.c` | `/apps/NOM` | une app avec l'écran |
| `perso/tools/NOM.c` | `/bin/NOM` | un programme sans écran, pour le shell |
| `perso/scripts/NOM` | `/bin/NOM` | un script shell |

`perso/template/hello.c` est le modèle à copier pour une nouvelle app. Il
est compilé à chaque `make`, pour être sûr qu'il compile encore, mais il
n'est **pas** dans `linux.bin` et n'a pas de tuile.

Le texte qu'une app affiche n'est pas écrit dans son `.c` : il est dans
`lang/en.txt` (l'anglais, la référence) et `lang/fr.txt`, une ligne
`CLÉ = "texte"` par texte, et le C écrit `L_CLÉ`
([§4](#les-textes-et-les-langues)).

## 2. Première app en cinq minutes

Cette recette a été déroulée telle quelle (8 décembre 2026) : l'app s'ouvre
dans l'émulateur, compte les appuis et revient à l'accueil avec Home.

1. Copie le modèle et renomme-le, lui et ses textes :

   ```sh
   cp perso/template/hello.c perso/apps/essai.c
   sed -i 's/hello/essai/g; s/HELLO/ESSAI/g' perso/apps/essai.c
   for f in lang/en.txt lang/fr.txt; do
   	grep '^HELLO_' $f | sed 's/^HELLO_/ESSAI_/' > keys.tmp && cat keys.tmp >> $f
   done; rm keys.tmp
   ```

   Les lignes `ESSAI_...` sont maintenant à la fin des deux fichiers :
   change leur texte. Le commentaire en tête du `.c` décrit le modèle :
   remplace-le par ce que fait ton app.

2. Ajoute sa tuile au tableau `tiles[]` de `perso/home.c`, avant la ligne
   des outils (`L_HOME_TOOLS`) :

   ```c
   	{ L_HOME_ESSAI, L_HOME_ESSAI_HINT, 0x03, 0xff9a6700u, { "/apps/essai", NULL } },
   ```

   et son nom dans `lang/en.txt` et `lang/fr.txt` :

   ```
   HOME_ESSAI           = "Essai"
   HOME_ESSAI_HINT      = "ma 1re app"
   ```

3. Compile (une dizaine de secondes une fois la première compilation faite) :

   ```sh
   make
   ```

4. Regarde-la tourner ([§10](#10-essayer-dans-lémulateur)) :

   ```sh
   make run EMU_ARGS="-vnc 127.0.0.1:5"
   ```

   puis ouvre un visionneur VNC sur `127.0.0.1:5905`. La tuile est sur la
   liste de l'accueil, en bas (fais défiler du doigt, ou flèche bas du clavier
   = Volume −, puis Espace = Lecture pour l'ouvrir).

5. Mets-la sur l'iPod : `make copy` ([README](../../README.fr.md#la-copie)).

## 3. Le squelette d'une app

`perso/template/hello.c` (une centaine de lignes) est le modèle complet :
un titre, un bouton qui compte les appuis, le nom du dernier bouton pressé.

<img src="img/hello.png" width="240" alt="L'app modèle, iPod en français">

Voici son ossature ; ce bloc compile tel quel si tu le poses dans
`perso/apps/` (le texte y est écrit en dur pour faire court ; une vraie app
le prend dans `lang/`, comme `hello.c`) :

```c
// SPDX-License-Identifier: GPL-2.0
#include <poll.h>

#include "ui.h"

static int taps;

static void draw(void)
{
	char line[32];

	ui_rect(0, 0, VW, VH, 0xff0d1117u);               /* le fond */
	ui_text_c(VW / 2, 60, "Touche l'écran", 2, 0xffe6edf3u);
	snprintf(line, sizeof(line), "%d", taps);
	ui_text_c(VW / 2, 120, line, 4, 0xffffffffu);
	ui_flush();                                        /* à l'écran, d'un coup */
}

int main(void)
{
	struct ui_touch t = { 0 };
	int ts, keys, tty;

	if (ui_open() < 0 || (ts = ui_input("touch")) < 0) {
		fprintf(stderr, "essai: no screen or touch\n");
		return 1;
	}
	keys = ui_input("buttons");
	/* la console texte de Linux ne dessine plus par-dessus */
	tty = open("/dev/tty1", O_RDWR | O_CLOEXEC);
	if (tty >= 0)
		ioctl(tty, KDSETMODE, KD_GRAPHICS);
	printf("essai: ready\n");                          /* pour les tests */
	fflush(stdout);
	for (;;) {
		struct pollfd p[2] = { { ts, POLLIN, 0 }, { keys, POLLIN, 0 } };
		struct input_event e;

		draw();
		poll(p, 2, -1);                            /* dort jusqu'à un événement */
		while (read(keys, &e, sizeof(e)) == sizeof(e))
			if (e.type == EV_KEY && e.value == 1 && e.code == KEY_HOME)
				return 0;                  /* Home : retour à l'accueil */
		while (read(ts, &e, sizeof(e)) == sizeof(e)) {
			if (!ui_touch_event(&t, &e))
				continue;
			if (!t.down && t.was)              /* le doigt se lève en (t.x, t.y) */
				taps++;
			t.was = t.down;
		}
	}
}
```

Ce qu'il faut retenir :

- **Tout redessiner, puis `ui_flush()`.** Les fonctions `ui_*` dessinent dans
  une copie en mémoire ; `ui_flush()` l'envoie à l'écran en une fois, donc sans
  scintillement. Redessiner les 240 × 432 points à chaque événement est assez
  rapide.
- **Dormir dans `poll()`.** Ne boucle jamais sans attendre : l'iPod chauffe et
  la batterie fond. Pour une animation ou une horloge, donne un délai à
  `poll()` (en millisecondes) au lieu de `-1`, et sers-toi de `ui_ms()`.
- **Home doit quitter.** C'est à l'app de le faire (`return 0`). Si elle ne
  le fait pas, il reste Home tenu une seconde, que l'accueil gère
  lui-même ([§5](#5-le-tactile-et-les-boutons)).
- **`printf("nom: ...")` + `fflush(stdout)`** à chaque moment utile : c'est ce
  que les tests attendent ([§12](#12-écrire-un-test)), et c'est ton journal
  dans l'émulateur.

## 4. L'écran

L'iPod se tient **debout, bouton Home sous l'écran**, comme les anciens iPod.
Dans ce sens l'écran fait **240 points de large (`VW`) sur 432 de haut
(`VH`)**, `x` vers la droite, `y` vers le bas, origine en haut à gauche : c'est
l'écran physique tel quel, sans rotation.

| Fonction | Rôle |
|---|---|
| `ui_open()` | ouvre l'écran ; `0`, ou `-1` s'il n'y en a pas |
| `ui_flush()` | envoie le dessin à l'écran |
| `ui_px(x, y, c)` | un point (ignoré hors de l'écran) |
| `ui_rect(x, y, w, h, c)` | un rectangle plein |
| `ui_round(x, y, w, h, r, c)` | un rectangle plein aux coins arrondis de rayon `r` |
| `ui_text(x, y, s, sc, c, max_w)` | du texte à l'échelle `sc` ; coupé avec `..` s'il dépasse `max_w` points (`0` : jamais coupé) ; rend la largeur dessinée |
| `ui_text_c(cx, y, s, sc, c)` | du texte centré sur `cx` |
| `ui_text_wrap(x, y, s, sc, c, max_w, n)` | du texte sur `n` lignes au plus, coupé entre les mots ; rend la hauteur utilisée |
| `ui_text_wrap_c(cx, y, s, sc, c, max_w, n)` | la même chose, chaque ligne centrée sur `cx` |
| `ui_text_w(s, sc)` | la largeur qu'aurait ce texte |
| `ui_glyph(x, y, ch, sc, c)` | un seul caractère, par son code (table ci-dessous) |
| `ui_ms()` | le temps écoulé en millisecondes (horloge qui ne recule jamais) |

**Couleurs** : `0xAARRGGBB`, et **`AA` doit valoir `ff`**. Sur le vrai iPod un
point dont l'alpha est `00` s'affiche noir. Exemple : `0xffd9480fu` est un
orange.

**Texte** : une seule police, 8 × 8 points, grossie par l'échelle `sc`.

| Échelle | Hauteur | Caractères par ligne |
|---|---|---|
| 1 | 8 | 30 |
| 2 | 16 | 15 |
| 3 | 24 | 10 |
| 4 | 32 | 7 |

L'écran est étroit : un texte de plus d'une ligne passe par `ui_text_wrap()`.

Les chaînes sont en UTF-8. Lettres accentuées affichées : `é è ê ë à á â ä å
ç í ì î ï ñ ó ò ô ö ú ù û ü ÿ É Ç Ä Å Ö Ü Ñ ß æ Æ`, plus `« » ° · £ •`. Tout
autre caractère hors ASCII devient `?` : pas de `œ`, pas de `À È Ê`, pas
d'apostrophe courbe `’` ni de `…` (écris `'` et `...`).

### Les textes et les langues

Tout ce que l'iPod affiche est dans `lang/` : `lang/en.txt` (l'anglais, la
référence, avec en tête le mode d'emploi) et `lang/fr.txt`. La langue se
choisit à la compilation, `NANOPEN_LANG=fr` dans `linux/.env` (anglais
sinon) ; on ne la change pas sur l'iPod. `make` lance `tools/lang.py`, qui
fait de la langue choisie `build/lang.h` (une ligne
`#define L_CLÉ "texte"` par clé, inclus par `ui.h`) et `/etc/nanopen-lang`
(les clés `SH_`, pour les scripts).

- Un texte de plus : une ligne `CLÉ = "texte"` dans `lang/en.txt`, la même
  traduite dans `lang/fr.txt`, puis `L_CLÉ` dans le C.
- Une clé absente d'une langue affiche le texte anglais (`make` le dit) ; un
  `%s` ou un `%d` doit rester, dans le même ordre (sinon `make` refuse) ; une
  lettre que la police ne sait pas dessiner donne un avertissement.
- `python3 tools/lang.py --check` vérifie tous les fichiers sans rien écrire.
- Une nouvelle langue : copie `lang/en.txt` en `lang/XX.txt`, traduis entre
  les guillemets, `NANOPEN_LANG=XX` dans `.env`, `make`.

**Icônes** : la police contient 256 dessins (code page 437). `ui_glyph()` les
affiche par leur code, et c'est aussi ce code qu'on donne à une tuile. Le code
se lit ligne puis colonne : le cœur est `0x03`, la note de musique `0x0e`.

<img src="img/glyphs.png" width="240" alt="Les 256 caractères de la police">

## 5. Le tactile et les boutons

`ui_input("touch")` et `ui_input("buttons")` rendent chacun un descripteur de
fichier non bloquant (`-1` si absent). On y lit des `struct input_event`.

**Tactile** : un seul doigt. Passe chaque événement à `ui_touch_event(&t, &e)` ;
quand elle rend `1`, `t.x` et `t.y` sont la position dans le repère de l'écran
(240 × 432, iPod debout) et `t.down` dit si le doigt touche. `t.was` est à toi : mets-le à jour
(`t.was = t.down`) pour reconnaître les trois moments.

| Condition | Moment |
|---|---|
| `t.down && !t.was` | le doigt se pose |
| `t.down && t.was` | il glisse |
| `!t.down && t.was` | il se lève |

Convention des apps de ce dépôt : un bouton s'active **au lever du doigt, s'il
est encore sur le bouton où il s'est posé** (voir `in_button()` dans
`perso/template/hello.c`). Dans une app, un glissement horizontal de plus de
48 points tourne la page ; à l'accueil, un
glissement vertical fait défiler la liste.

`ui_drain(fd)` jette ce qui attend dans un descripteur : à appeler après une
opération longue pendant laquelle l'utilisateur a pu toucher l'écran.

**Boutons** : `e.type == EV_KEY`, `e.value` vaut `1` à l'appui et `0` au
relâchement.

| Bouton | `e.code` | Usage dans ce dépôt |
|---|---|---|
| Home | `KEY_HOME` | quitter l'app ; **tenu 1 s : l'accueil ferme l'app** |
| Marche/veille | (aucun) | au noyau, jamais transmis aux apps : appui court, écran éteint ou rallumé ; **tenu 2 s : retour à l'iPod** |
| Lecture/pause | `KEY_PLAYPAUSE` | à l'accueil : ouvre la ligne en surbrillance ; « Entrée » dans le terminal |
| Volume + | `KEY_VOLUMEUP` | à l'accueil : ligne du dessus |
| Volume − | `KEY_VOLUMEDOWN` | à l'accueil : ligne du dessous |

Trois gestes ne sont pas à toi :

- **Power tenu 2 secondes** redémarre l'iPod sur son système d'origine. C'est
  le noyau qui le fait, quoi que fasse l'app.
- **Power, appui court** : le noyau éteint l'écran (`mach-nano7/sleep.c`) ; il
  l'éteint aussi tout seul après 3 minutes sans toucher ni bouton. Ton app
  continue de tourner, écran éteint : Lecture/pause et Volume lui arrivent
  toujours, pas l'appui sur Power ou Home qui rallume (Home ne la fait donc
  pas quitter). Rien à faire de ton côté ; ce qu'elle dessine pendant ce
  temps s'affiche au réveil.
- **Home tenu 1 seconde** : l'accueil envoie `SIGTERM` à l'app, puis `SIGKILL`
  1,5 seconde après si elle est encore là. Une app n'a rien à faire pour ça,
  et c'est la porte de sortie quand elle est bloquée. Réagis donc à l'*appui*
  sur Home (quitter tout de suite), pas à son relâchement.

**Un menu dans ton app** : `ui.h` a une liste verticale toute faite,
`struct ui_list`, celle de l'accueil, de Réglages et de Télécom. Elle gère le
défilement au doigt, la surbrillance avec Volume + / −, et rend la ligne
ouverte (tape ou Lecture/pause). Exemple complet : `perso/apps/remote.c`.

```c
static struct ui_list list = { 3, 0, 0, -1, 24, VH, 0, 0, 0 };	/* 3 lignes, de y 24 au bas */

/* dessin */
for (int i = ui_list_first(&list), y; i < list.n && (y = ui_list_y(&list, i)) < list.y1; i++) {
	int hi = ui_list_row(&list, i, y);	/* fond, 1 si en surbrillance */
	ui_text(16, y + 14, noms[i], 2, C_TEXT, VW - 32);	/* lignes de 44 points */
}
ui_list_bar(&list);			/* puis la barre du haut par-dessus */

/* événements : i >= 0, c'est la ligne choisie */
i = ui_list_touch(&list, &t, &redraw);	/* après ui_touch_event(), avant t.was = t.down */
i = ui_list_key(&list, &e, &redraw);	/* pour chaque événement des boutons */
```

## 6. La tuile

L'accueil est une liste verticale, une ligne par app (comme les menus des
anciens iPod). Une app, c'est une ligne du tableau `tiles[]` de `perso/home.c` :

```c
	{ L_HOME_ESSAI, L_HOME_ESSAI_HINT, 0x03, 0xff9a6700u, { "/apps/essai", NULL } },
```

| Champ | Contrainte |
|---|---|
| nom | **10 caractères** au plus (au-delà il est coupé) ; une clé de `lang/` (`L_HOME_...`), ou un texte entre guillemets s'il ne change pas avec la langue |
| sous-titre | 21 caractères au plus, sous le nom |
| icône | un code de la table du [§4](#4-lécran) |
| couleur | `0xffRRGGBB` |
| commande | le programme et ses arguments, 5 mots au plus, terminés par `NULL` |

Les lignes sont dans l'ordre du tableau. Neuf tiennent à l'écran ; au-delà, la
liste défile : glisse le doigt vers le haut ou le bas, ou déplace la
surbrillance avec Volume + / − et ouvre avec Lecture/pause. Une barre fine, à
droite, montre où on en est.

La dernière ligne, **Outils** (**Tools**), ouvre une seconde liste, `tools[]`
(même format) : le Shell et les outils Bluetooth dont on se sert moins (Test
BT, Lien PC, Mobile). Une app peu utilisée peut y aller. Une ligne dont la
commande est `{ NULL }` change de liste (Outils, Retour) ; Home revient
aussi à l'accueil.

**Retirer une app** : supprime sa ligne de `tiles[]` (ou `tools[]`), son
fichier `perso/apps/NOM.c` et ses clés dans `lang/`.

**Tuile qui lance un script ou une commande** : passe par `term`, le terminal
à l'écran avec son clavier, avec la macro `TERM_TILE` de `perso/home.c`.

```c
	{ L_HOME_INFOS, L_HOME_INFOS_HINT, '?', 0xff57606au, TERM_TILE("mon-script") },
```

Après le script, la tuile affiche « Play ou Home : retour » et garde le
résultat à l'écran jusqu'à ce qu'on appuie sur Play ou Home. `term` affiche 30 colonnes sur 29 lignes au-dessus du clavier (davantage
clavier caché : toucher le texte le cache ou le rappelle), **un caractère par octet : pas
d'accents** dans ce que le script affiche.

## 7. Scripts et outils sans écran

- `perso/scripts/NOM` : un script shell (BusyBox `sh`), qui devient `/bin/NOM`.
  Exemples : `bt-test` et `bt-link`, les scripts des tuiles Test BT et Lien PC.
  La première ligne est `#!/bin/sh`. Pas besoin de `chmod` : il est installé
  exécutable.
- `perso/tools/NOM.c` : un programme C sans écran, qui devient `/bin/NOM`.
  Exemples : `btlink` et `btping`.

Les commandes disponibles dans un script sont celles de BusyBox 1.37 (`sh`,
`awk`, `sed`, `grep`, `dd`, `base64`, `sha256sum`, `devmem`, `ps`, `killall`…),
plus les programmes du dépôt : `bt`, `btlink`, `btping`, `term`, `settings`,
`usbserial`, `nano-shot`. Il n'y a ni Python ni aucun autre langage sur
l'iPod.

Un script qui affiche du texte le prend dans `/etc/nanopen-lang` (les clés
`SH_` de `lang/`, sans accents : `term` n'affiche que l'ASCII) : voir
`perso/scripts/bt-test`.

## 8. Ce qu'une app peut utiliser

| Besoin | Ce qu'il y a |
|---|---|
| Fichiers de l'iPod | `/mnt/ipod`, le disque de l'iPod **en lecture seule** (musique, `iOS/`…). Absent dans l'émulateur. |
| Fichiers temporaires | `/tmp`, en mémoire vive : perdu au redémarrage, et pris sur les 62 Mo. |
| Garder des données | **Impossible.** Aucune écriture sur l'iPod n'est compilée dans le noyau. Ce qui doit durer part vers le PC en Bluetooth. |
| Heure | `time()` et `date` donnent l'heure réelle en UTC : le noyau lit l'horloge de l'iPod au démarrage (vu dans l'émulateur ; pas contrôlé sur l'iPod). Pas de fuseau horaire. |
| Bluetooth | des sockets L2CAP vers un PC : [BLUETOOTH.md](BLUETOOTH.md). |
| Son | la prise casque seulement (pas de haut-parleur), plafonnée à −20 dB par le noyau. `play FICHIER` joue un WAV, un MP3 ou un M4A ; `play -t 440 1` un son de test. Depuis le C : `sound/nanosnd.h` (ajoute `-Isound` à `PERSO_CC` dans le `Makefile`). **Pas essayé depuis une app de `perso/`.** |
| Lancer une commande | `system()` et `popen()` marchent (`remote.c` lance `bt on` ainsi). |
| Réseau | aucun : pas de Wi-Fi sur l'iPod, et l'USB ne sert qu'à la console série. |
| Registres du matériel | `devmem ADRESSE` dans un shell (`/dev/mem` est dans ce bundle). À manier en sachant ce qu'on fait. |

Ce qu'il n'y a **pas** de pilote pour lire ou régler : le niveau de batterie,
la luminosité, l'accéléromètre. L'écran reste allumé tant que Linux tourne.

## 9. Compiler

```sh
make              # -> build/linux.bin
```

- Tous les fichiers de `perso/apps/`, `perso/tools/` et `perso/scripts/` sont
  pris automatiquement.
- **Une app = un seul fichier `.c`.** Elle peut inclure des en-têtes de
  `perso/` (comme `l2cap.h`) et d'`initramfs/` (`ui.h`, qui inclut
  `lang.h`). Pour une app en
  plusieurs fichiers, mets le code partagé dans un `.h` en fonctions
  `static`, comme `ui.h` et `l2cap.h`.
- Options : `-O2 -Wall -Wextra`. Garde zéro avertissement.
- Seule bibliothèque : la libc (musl 1.2.5, maths et threads compris). Rien
  d'autre n'est installé pour la cible.
- Une option du noyau en plus : une ligne dans `perso/perso.config` (ajouté à
  `kernel/nano7.config`).
- Un argument de démarrage du noyau en plus :
  `make PERSO_ARGS=nano7_bt.tx_dma=0`.
- Première compilation complète : environ 7 minutes et demie sur le PC de
  développement, téléchargements non compris (musl, BusyBox, les programmes
  Bluetooth, le noyau). Ensuite : une dizaine de secondes après un changement
  dans `perso/`.

## 10. Essayer dans l'émulateur

Il faut NanoEmu, installé comme dans le `INSTALLATION.md`
d'[OSoniPodNano-perso](https://github.com/TomuCard/OSoniPodNano-perso)
(dans `third_party/NanoEmu`, ou `NANOEMU=...`).

```sh
make run EMU_ARGS="-vnc 127.0.0.1:5"
```

- **L'écran** : un visionneur VNC (Remmina, par exemple) sur `127.0.0.1:5905`.
  L'image est en portrait, comme l'écran physique : l'app paraît tournée d'un
  quart de tour.
- **Le tactile** : la souris. **Les boutons** : `h` Home, `p` Power, espace
  Lecture/pause, flèches haut et bas pour Volume + et −. `p` « éteint »
  l'écran : l'émulateur n'a pas de rétroéclairage, l'image se fige jusqu'à
  `p` ou `h`.
- **Le journal** : le terminal où tourne `make run` montre la console de
  Linux, donc les `printf` de tes apps.
- **Taper une commande** dans le shell de Linux, depuis un autre terminal :

  ```sh
  echo 'ps; ls /apps' >> build/console-in.txt
  ```

- `Ctrl+C` arrête l'émulateur.

Ce que l'émulateur ne fait pas : il n'a pas les fichiers de l'iPod
(`/mnt/ipod` est vide) et **aucun PC ne peut s'y connecter en Bluetooth**. Son
Bluetooth démarre (`bt on`) et un `bt scan` y trouve une manette factice, rien
de plus. Pour une app Bluetooth, vois la porte de test du
[§12](#12-écrire-un-test).

## 11. Essayer sur le vrai iPod

**Le cycle complet** (à chaque nouveau `linux.bin`) :

1. sur l'iPod, Power 2 secondes : retour au système d'origine ;
2. sur le PC : `./start remount` dans NanoApps, `make copy`, `./start eject` ;
3. sur l'iPod : la tuile Linux.

Le détail est dans le [README](../../README.fr.md#la-copie).

**Le cycle court**, sans refaire `linux.bin` : `perso/pc/ipod.py` parle au
Linux de l'iPod par le câble. Sur l'iPod : tuile Linux, **Réglages**,
**Console** sur « on ». Le PC voit alors un port série `/dev/ttyACM0`
(il faut être dans le groupe `dialout` et avoir `python3-serial`).

```sh
python3 perso/pc/ipod.py log                  # le journal du noyau
python3 perso/pc/ipod.py sh 'bt status' 'ps'  # des commandes dans un shell de l'iPod
python3 perso/pc/ipod.py put build/tools/btlink /tmp/btlink   # un fichier dans sa mémoire
python3 perso/pc/ipod.py try build/apps/essai   # envoie l'app et la lance à l'écran
```

`try` envoie le programme dans `/tmp` (environ 2 Ko par seconde, soit une
demi-minute pour une app), met l'accueil en pause, lance l'app sur l'écran de
l'iPod et affiche ses `printf` sur le PC. Home dans l'app, ou `Ctrl+C` sur le
PC, la termine et rend l'écran à l'accueil. Tout ça vit dans la mémoire vive :
au prochain démarrage il ne reste rien.

État de cet outil : le journal, les commandes et l'envoi de fichiers ont servi
tels quels sur l'iPod le 8 décembre 2026, sous forme de scripts séparés.
Regroupés dans `ipod.py`, ils ont été essayés contre une fausse console sur le
PC, et la mise en pause de l'accueil dans l'émulateur, **pas encore sur
l'iPod**.

À savoir :

- la console série s'éteint à chaque démarrage de Linux : il faut la rallumer
  dans Réglages ;
- sans `ipod.py` : `screen /dev/ttyACM0`, puis tape `shell` et Entrée
  (`exit` revient au journal, `log` le réaffiche) ;
- les `printf` d'une app lancée depuis l'accueil vont sur une console que le
  câble ne transporte pas : seul le journal du noyau passe. Pour voir ceux de
  ton app, lance-la avec `try` ;
- à la connexion, ModemManager (Ubuntu) interroge le port quelques secondes.
  C'est sans effet, `ipod.py` en tient compte.

## 12. Écrire un test

NanoPen n'a pas gardé la suite de tests dans l'émulateur
d'OSoniPodNano-perso (`make perso-test`, `tests/perso_emu.py`) : c'est là
qu'il faut regarder pour taper sur l'écran et appuyer sur les boutons depuis
un script Python. Ce qui sert ici :

- les `printf("nom: ...")` + `fflush(stdout)` de l'app, que `make run` et
  `perso/pc/ipod.py try` affichent ;
- **une porte de test pour une app Bluetooth**, qui n'a pas de PC ou de
  téléphone en face dans l'émulateur. La solution de `perso/apps/remote.c` :
  au démarrage, si la FIFO `/tmp/remote.test` existe, les lignes qu'on y
  écrit sont traitées comme des messages reçus du PC
  (`mkfifo /tmp/remote.test`, puis `echo 'button Essai' > /tmp/remote.test`
  depuis le shell). `perso/apps/music.c` fait de même avec
  `/tmp/music.test`. Le code qui traite un message est donc testé ; seul le
  transport radio ne l'est pas.

## 13. Règles du dépôt

- **Code et commentaires en anglais**, factuels, sans note personnelle ni
  chemin propre à une machine. **Textes à l'écran dans `lang/`** : en
  anglais dans `lang/en.txt`, traduits dans les autres.
- Chaque fichier commence par sa licence : `// SPDX-License-Identifier:
  GPL-2.0` pour le C qui inclut `ui.h` (la police vient du noyau), `MIT` pour
  les scripts du PC.
- Le commentaire d'en-tête d'une app dit ce qu'elle fait, ses touches, et son
  protocole si elle en a un : c'est la documentation de référence de l'app.
- Indentation par tabulations, style du noyau Linux.
- Le fichier `bcm2076b1_patchram.hcd` (le correctif de la puce Bluetooth)
  appartient à Broadcom et Apple : il ne va **jamais** dans le dépôt
  (`.gitignore` le refuse).

## 14. Avant de copier sur l'iPod

- [ ] `make` sans avertissement ;
- [ ] `python3 tools/lang.py --check` sans erreur, et chaque nouveau texte
      dans `lang/en.txt` et `lang/fr.txt` ;
- [ ] l'app quitte avec Home, et rien ne tourne en boucle sans `poll()` ;
- [ ] le nom de la ligne tient à l'écran (12 caractères environ) ;
- [ ] toutes les couleurs commencent par `0xff` ;
- [ ] pas d'accent hors de la liste du [§4](#4-lécran) (`make` prévient).
