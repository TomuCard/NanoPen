# NanoPen

**Un iPod nano 7G (2012 / 2015) qui démarre tout seul sur Linux, avec le
Bluetooth en marche : un écran d'accueil, une télécommande pour la musique
du téléphone, ses notifications, des boutons qui lancent des commandes sur
le PC, et un Shell.**

*(English: [README.md](README.md), la version la plus complète.)*

Rien de tout cela ne remplace le système de l'iPod. On s'appuie sur
l'Auto-Boot de [NanoApps](https://github.com/nfzerox/NanoApps), qui tourne
**avant** l'écran d'accueil de l'iPod et qui se contourne en tenant un
bouton. Linux tourne entièrement en mémoire vive : il n'écrit jamais sur le
disque de l'iPod.

| Dossier | Vient de | Ce qui est gardé |
|---|---|---|
| [`nanoapps/`](nanoapps/) | [NanoApps](https://github.com/nfzerox/NanoApps) (nfzerox, MIT), commit `e81e150` | l'installateur `./start`, le résident, le SDK, l'outil de micrologiciel, et **deux apps** : iOS (qui démarre Linux, y compris à l'allumage) et la tuile Linux |
| [`linux/`](linux/) | [OSoniPodNano-perso](https://github.com/TomuCard/OSoniPodNano-perso), commit `da44d7a` | le noyau et ses pilotes, BusyBox, le Bluetooth (BlueZ), l'écran d'accueil et ses apps |
| [`android/`](android/) | nouveau | l'appli Android **NanoPen Notifs**, qui envoie les notifications du téléphone à l'iPod |

Sommaire : [état](#état) · [ce qu'il faut](#0-ce-quil-faut) ·
[1. NanoApps](#1-nanoapps-sur-lipod) ·
[2. Linux](#2-compiler-et-copier-linux) ·
[3. Démarrage automatique](#3-armer-le-démarrage-automatique) ·
[4. Vérifier](#4-vérifier-sur-lipod) · [5. Revenir en arrière](#5-revenir-en-arrière) ·
[langues](#les-langues) · [écrire une app](#écrire-une-app) ·
[ce qui a changé](#ce-qui-a-changé-par-rapport-aux-originaux) ·
[limites](#limites-à-garder-en-tête) · [crédits](#crédits-et-licences)

## État

| Élément | État |
|---|---|
| Linux, l'accueil et le Bluetooth | ✅ sur un vrai iPod (décembre 2026) |
| Démarrage automatique de Linux | ✅ sur un vrai iPod |
| Bluetooth allumé au démarrage, sans le son | ✅ sur un vrai iPod |
| Télécommande de la musique du téléphone (AVRCP et touches HID) | ✅ avec un téléphone Android, le 21 décembre 2026 : [MUSIQUE.md](linux/docs/MUSIQUE.md) |
| Notifications du téléphone sur l'iPod (appli Android `android/`) | ✅ avec un téléphone Android, le 21 décembre 2026 : [NOTIFS.md](linux/docs/NOTIFS.md) |
| Associations gardées d'un démarrage à l'autre, l'iPod appelle le téléphone au démarrage | ✅ sur un vrai iPod avec un téléphone Android |
| Télécommande du PC (tuile Télécom.) | ✅ sur un vrai iPod (8 décembre 2026) : [TELECOMMANDE.md](linux/docs/TELECOMMANDE.md) |
| Écrans en français et en anglais | ✅ les deux compilent ; le français tourne sur un vrai iPod, l'anglais vérifié en captures sur le PC |
| Port série Bluetooth pour un téléphone (tuile Mobile) | 🔧 code écrit, **pas encore essayé** |
| Son vers un casque Bluetooth | 🔧 code écrit, **pas encore essayé** |

## 0. Ce qu'il faut

- Un **iPod nano 7G** (modèle 2012 ou mi-2015).
- Un **PC sous Linux** (Ubuntu pour tout ce qui a été essayé), avec le
  Bluetooth pour les outils du PC.
- Le câble de l'iPod.
- Pour compiler Linux :

  ```sh
  sudo apt install git make gcc gcc-arm-none-eabi curl xz-utils bc cpio python3 \
      flex bison pkg-config ninja-build meson autoconf automake libtool \
      libglib2.0-dev-bin sg3-utils python3-serial
  ```

  `./start` (NanoApps) installe lui-même ce qui lui manque.
- Pour les notifications : un **téléphone Android** (8.0 ou plus), et Java
  17 avec le SDK Android pour construire l'appli
  ([NOTIFS.md](linux/docs/NOTIFS.md#1-construire-lapk-sur-le-pc)). Pas
  d'iPhone.

## 1. NanoApps sur l'iPod

```sh
git clone https://github.com/TomuCard/NanoPen.git
cd NanoPen/nanoapps
./start
```

Choisis **Install all apps**. La première fois, `./start` fabrique le
micrologiciel NanoApps et te dit comment l'installer par le Finder ou iTunes
(Option ou Maj + « Rechercher les mises à jour »), puis installe le résident et
les deux apps. L'iPod redémarre : deux icônes, **iOS** et **Linux**,
apparaissent sur son écran d'accueil.

Si NanoApps est déjà sur l'iPod, `./start install ios linux` suffit : l'app
iOS de NanoPen remplace celle de NanoApps (même identifiant, `hb.ios`).

## 2. Compiler et copier Linux

```sh
cd NanoPen/linux
make                      # -> build/linux.bin (≈ 7 min la 1re fois, plus les téléchargements)
```

### Tes valeurs : `.env`

```sh
cd NanoPen/linux
cp .env.example .env      # puis modifie .env
make && make copy         # les valeurs partent dans linux.bin
```

| Valeur | Par défaut | Sert à |
|---|---|---|
| `NANOPEN_LANG` | `en` | la langue de l'écran de l'iPod : `fr` pour le français ([les langues](#les-langues)) |
| `NANOPEN_BT_NAME` | `iPod nano` | le nom que voient le téléphone et le PC (32 caractères au plus, sans apostrophe) |
| `NANOPEN_BT_PIN` | `0000` | le code donné à un appareil qui en demande un, 4 à 16 chiffres |
| `NANOPEN_BT_VISIBLE` | `180` | les secondes de visibilité à l'ouverture des tuiles Mobile et Musique (0 : tant qu'elle est ouverte) |
| `NANOPEN_PHONE` | vide | l'adresse du téléphone que pilote la tuile Musique (elle l'affiche à la première association), et que l'iPod appelle au démarrage pour les notifications ; vide : la tuile rend l'iPod visible, l'iPod appelle chaque téléphone associé |
| `NANOPEN_NOTIFS` | `1` | `1` : l'iPod attend les notifications du téléphone dès que le Bluetooth est allumé ; `0` : non |

Sans `.env`, ce sont les valeurs par défaut (donc l'iPod **en anglais**).
`make` refuse une valeur invalide en disant laquelle. `.env` reste hors du
dépôt (`.gitignore`). Sur l'iPod, les valeurs sont dans `/etc/nanopen.env`.

### Le correctif de la puce Bluetooth (une seule fois)

Sans lui la puce s'allume mais sa radio n'émet ni ne reçoit. On le lit dans la
mémoire de **ton** iPod, sans rien y écrire :

```sh
python3 perso/get-bt-patch.py   # iPod branché, sur son écran d'accueil d'origine
                                # -> build/bcm2076b1_patchram.hcd, puis BT_PATCH_OK
```

Ce fichier appartient à Broadcom et Apple : il reste sur ton PC et ton iPod,
et `.gitignore` le tient hors du dépôt.

### La copie

```sh
cd NanoPen/nanoapps && ./start remount     # monte l'iPod sur /mnt/nanoapps-ipod
cd NanoPen/linux    && make copy           # linux.bin + correctif, relus et vérifiés
cd NanoPen/nanoapps && ./start eject
```

`make copy` doit finir par `PERSO_COPY_OK`. Le dossier `iOS/` de l'iPod
contient alors `linux.bin` et `bcm2076b1_patchram.hcd`.

### Le test à la main

Sur l'iPod : icône **Linux** → l'accueil Linux. Le Bluetooth s'allume tout seul
en arrière-plan (moins d'une minute), **sans le son**. **Outils**,
**Test BT** : il doit finir par `=> EN MARCHE` et trouver des appareils.
Home tenu 1 seconde ramène à l'accueil Linux ; Power (le bouton du haut)
tenu 2 secondes ramène à l'iPod. Un appui court sur Power éteint l'écran
(Power ou Home le rallume) ; sans qu'on y touche, il s'éteint tout seul au
bout de 3 minutes.

**N'arme le démarrage automatique que si tout ça marche** : un démarrage
automatique qui plante, c'est un iPod qui redémarre en boucle (avec une sortie,
voir plus bas).

### Échanger du texte avec un téléphone (pas encore essayé)

**Outils**, **Mobile** : l'iPod devient visible 3 minutes sous le nom « iPod nano »
et ouvre un **port série Bluetooth** (RFCOMM, profil SPP), ce que lisent les
applis de terminal Bluetooth (sur Android, par exemple « Serial Bluetooth
Terminal »). Associe « iPod nano » (code `0000` s'il en demande un), puis
connecte-toi depuis l'appli. Tant que la tuile est ouverte, **n'importe quel
appareil proche peut s'associer sans code** : ferme-la quand tu as fini.
Rien de ce que le téléphone envoie n'est exécuté, c'est seulement affiché.

### Piloter la musique du téléphone

Ligne **Musique** de l'accueil : titre, artiste et avancement du
morceau que joue le téléphone ; lecture/pause, suivant, précédent au toucher
ou aux boutons de l'iPod, Volume +/− pour celui du téléphone. Le son reste sur
le téléphone. Association, test et dépannage :
[linux/docs/MUSIQUE.md](linux/docs/MUSIQUE.md).

### Les notifications du téléphone

L'appli Android du dossier `android/` (**NanoPen Notifs**, en français sur
un téléphone en français) envoie chaque notification du téléphone à l'iPod
par Bluetooth : bannière de 5 secondes en haut de l'écran, et les 20
dernières dans la ligne **Notifs** de l'accueil (en mémoire vive
seulement). Construire et installer l'APK, essayer, dépanner :
[linux/docs/NOTIFS.md](linux/docs/NOTIFS.md).

**Ne plus réassocier le téléphone à chaque démarrage** : une fois, le
téléphone associé et Linux en marche (Réglages, Console sur « on », câble
branché), `python3 perso/pc/bt-keys.py`, puis `make copy`. Les clés vont sur
le disque de l'iPod (`iOS/nanopen-bt-keys.tar`) et `bt on` les remet en
place à chaque démarrage ; l'iPod appelle alors le téléphone dès que son
Bluetooth s'allume ([détails](linux/docs/NOTIFS.md#au-prochain-démarrage-de-lipod)).

### Le son vers un casque (pas encore essayé)

Tuile **Réglages**, Bluetooth allumé : la ligne **Son casque**. Elle décompresse
les programmes du son (bluealsa) et les lance ; un second appui les arrête
et rend la mémoire. Dans le Shell : `bt audio on`, `bt audio off`. Pour
l'avoir dès l'allumage : `make PERSO_ARGS=btaudio`.

| Bluetooth | Programmes décompressés en mémoire vive |
|---|---|
| éteint | 0 (les deux archives restent dans `linux.bin` : 0,9 + 1,2 Mo) |
| allumé, sans le son (au démarrage) | 3,8 Mo : dbus-daemon, dbus-send, bluetoothd, btaddr, btserial |
| allumé, avec le son | 7,6 Mo : en plus bluealsa, bluealsa-cli, btpcm |

## 3. Armer le démarrage automatique

Sur le disque de l'iPod (monté avec `./start remount`) :

```sh
printf 'linux.bin\n' > /mnt/nanoapps-ipod/iOS/.autoboot
```

Conseillé au début, `iOS/settings.cfg` :

```
v=0
b=1
w=0
```

`b=1` : tenir un bouton au démarrage **désarme** l'Auto-Boot (efface
`.autoboot`) au lieu de le sauter une seule fois.

Éjecte (`./start eject`), éteins l'iPod, rallume-le **sans toucher de
bouton** : il doit passer du logo Apple à Linux.

### Revenir à l'iPod une fois que c'est armé

« Power tenu 2 secondes » dans Linux **redémarre** l'iPod… qui relance donc
Linux. Pour retrouver le système de l'iPod :

> Power tenu 2 s dans Linux, puis **tiens Volume +** pendant que l'iPod
> redémarre, jusqu'à son écran d'accueil.

Volume −, ou Home, marchent aussi. C'est la même sortie si Linux plante en
boucle (le noyau redémarre l'iPod 10 secondes après une erreur grave).

## 4. Vérifier sur l'iPod

1. iPod éteint, aucun bouton tenu : allumage → logo Apple → Linux.
2. Une minute plus tard, en haut de l'accueil, **BT** est blanc (vert si un
   appareil est relié). Ou dans le Shell (Outils) : `bt status` répond
   `bt: on, ...` ; `cat /tmp/bt-boot.log` montre ce qu'a dit `bt on` au
   démarrage.
3. Sur le PC : `python3 linux/perso/pc/remote.py`, puis la tuile
   **Télécom.** : les boutons doivent répondre.
4. Power 2 s puis Volume + tenu : l'iPod revient sur son système.

## 5. Revenir en arrière

Depuis le PC, iPod monté avec `./start remount` :

| Pour enlever | Fais |
|---|---|
| le démarrage automatique | supprime `iOS/.autoboot` (ou tiens un bouton au démarrage avec `b=1`) |
| Linux | supprime `iOS/linux.bin`, `iOS/bcm2076b1_patchram.hcd` et `iOS/nanopen-bt-keys.tar` |
| le Bluetooth au démarrage | recompile avec `make PERSO_ARGS=nobt`, puis `make copy` |
| le son | ligne Son casque de Réglages, ou `bt audio off` |
| l'app iOS de NanoPen | réinstalle celle de NanoApps depuis son dépôt d'origine (`./start install ios`) |

Si l'iPod ne démarre plus du tout sur son système (jamais arrivé à ce jour) :
LeUnBrIck (outil de récupération du nano 7G) et une restauration
iTunes/Finder.

## Les langues

Tout ce que l'iPod affiche est dans un fichier par langue,
[`linux/lang/`](linux/lang/) : `en.txt` (l'anglais, la référence) et
`fr.txt`. La langue se choisit à la compilation, `NANOPEN_LANG` dans
`linux/.env` (anglais sinon) :

```sh
echo NANOPEN_LANG=fr >> linux/.env
cd linux && make && make copy
```

Une nouvelle langue : copie `lang/en.txt` en `lang/XX.txt`, traduis entre
les guillemets en gardant les `%s` et `%d` dans le même ordre,
`NANOPEN_LANG=XX` dans `.env`, `make`. `make` vérifie le fichier (une clé
oubliée affiche l'anglais, une lettre que la police ne sait pas dessiner
donne un avertissement) ; `python3 tools/lang.py --check` vérifie tout sans
compiler. L'appli Android suit la langue du téléphone
(`android/app/src/main/res/values*/strings.xml`).

## Écrire une app

Une app, c'est un fichier C, `linux/perso/apps/NOM.c`, qui devient
`/apps/NOM` ; son texte va dans `lang/`. Le modèle à copier est
`linux/perso/template/hello.c`, et la recette complète est dans
[linux/docs/APPS.md](linux/docs/APPS.md#2-première-app-en-cinq-minutes).

## Ce qui a changé par rapport aux originaux

| Fichier | Changement |
|---|---|
| `nanoapps/apps/ios/ios.c` | l'app iOS de Shimku/NanoApps (`claude/os-tiles`, `e52fae7`), qui sait démarrer Linux, à la place de celle de nfzerox. En plus : `linux.bin` dans `iOS/.autoboot` démarre Linux à l'allumage, par le même chemin et les mêmes vérifications que sa ligne « Linux ». Si Linux ne peut pas démarrer, l'iPod finit de démarrer normalement. |
| `nanoapps/apps/linux/` | la tuile Linux : le même `ios.c`, compilé avec `BOOT_TARGET="linux"` |
| `linux/initramfs/init` | `bt on` en arrière-plan au démarrage, seulement si le correctif est sur l'iPod et sans `nobt` sur la ligne de commande du noyau ; `btaudio` y ajoute le son |
| `linux/bt/bt`, `linux/bt/bt.mk` | deux archives au lieu d'une : `bt on` ne lance plus bluealsa ; `bt audio on/off` ajoute ou retire le son ; les associations reviennent de `iOS/nanopen-bt-keys.tar` ; un seul `bt on` à la fois |
| `linux/bt/btserial.c`, `btmedia.c`, `btnotif.c` | un seul programme sous plusieurs noms (une seule copie de libdbus) : le port série pour un téléphone, la télécommande de la musique (AVRCP, touches HID), les notifications (canal RFCOMM 3, la bannière, l'appel au téléphone au démarrage) |
| `linux/perso/home.c`, `linux/perso/apps/` | l'accueil en liste verticale : Réglages, Musique, Notifs, Télécom. et Outils (Shell, Test BT, Lien PC, Mobile) ; en haut l'heure, la mémoire libre et BT ; Home tenu 1 s ferme l'app ouverte |
| `linux/kernel/arch/arm/mach-nano7/buttons.c` | Power tenu 2 s (au lieu de Home) redémarre l'iPod sur son système ; un appui court éteint l'écran, et les apps ne reçoivent plus Power |
| `linux/kernel/arch/arm/mach-nano7/sleep.c` (nouveau), `lcd.c`, `touch.c` | l'écran s'éteint après 3 minutes sans y toucher ou d'un appui court sur Power : rétroéclairage coupé (registre 0x26 du PMU, comme le portage iOS), plus d'image envoyée, tactile non lu |
| `linux/initramfs/term.c` | le clavier du Shell se cache et revient en touchant le texte (c'était Power) |
| `linux/lang/`, `linux/tools/lang.py` | tous les textes de l'écran dans un fichier par langue, choisie à la compilation |
| `linux/.env.example`, `linux/Makefile` | les réglages dans `.env`, copiés en `/etc/nanopen.env` sur l'iPod ; un seul `linux.bin` (`build/linux.bin`) |
| `linux/kernel/nano7.config` | `CONFIG_BT_RFCOMM=y` (sockets seulement, sans `/dev/rfcomm`) |
| `linux/bt/main.conf` | `Experimental = true`, pour `ConnectDevice` (joindre le téléphone de `.env` sans recherche) |
| `android/` | nouveau : l'appli NanoPen Notifs |

Pourquoi l'app iOS : le résident NanoApps (`system/silver_resident`,
`hb_try_preboot_ios`) ne lance avant l'écran d'accueil **que** l'app
d'identifiant `hb.ios`. C'est donc elle qui doit savoir démarrer Linux.

## Limites à garder en tête

- **Rien n'est conservé** : Linux tourne en mémoire vive et ne peut pas écrire
  sur l'iPod. Ce qui doit durer part vers le PC en Bluetooth. Seule
  exception, écrite par le PC : les associations Bluetooth sauvées par
  `perso/pc/bt-keys.py`.
- **Mémoire** : le Bluetooth allumé prend 3,8 Mo de programmes décompressés
  dans `/tmp`, 7,6 Mo avec le son, sur 62 Mo.
- **Téléphone** : Android (Musique, Notifs, la tuile Mobile) ; pas
  d'iPhone. Le lien PC (Lien PC, Télécom.) est réservé à un PC sous Linux.
- **Bluetooth** : classique seulement (L2CAP, RFCOMM ; pas de LE). Vers un
  PC, l'iPod attend et c'est le PC (Linux) qui appelle, 0,5 Ko/s du PC vers
  l'iPod. Tous les iPod sous ce Linux ont la même adresse,
  `20:78:A0:0A:AA:AA`.
- **Seul l'écran se met en veille** : au bout de 3 minutes sans y toucher,
  ou d'un appui court sur Power, l'écran s'éteint (rétroéclairage coupé,
  plus d'image envoyée, tactile non lu). Linux continue de tourner, le
  Bluetooth aussi : la batterie se vide quand même, moins vite. Les apps
  continuent, Lecture/pause et Volume marchent toujours ; l'appui sur Power
  ou Home qui rallume ne va pas plus loin (il ne ferme pas l'app). Dans le
  Shell, toucher le texte cache ou rappelle le clavier. Le délai, jusqu'au
  prochain démarrage : `echo 600 > /sys/module/nano7_sleep/parameters/idle_secs`
  (en secondes, `0` : jamais). Un iPod qui démarre toujours sur Linux, c'est
  un iPod qu'il faut penser à éteindre.
- Le détail : [linux/docs/BLUETOOTH.md](linux/docs/BLUETOOTH.md),
  [linux/docs/APPS.md](linux/docs/APPS.md) (écrire une app),
  [linux/docs/TELECOMMANDE.md](linux/docs/TELECOMMANDE.md),
  [linux/docs/MUSIQUE.md](linux/docs/MUSIQUE.md),
  [linux/docs/NOTIFS.md](linux/docs/NOTIFS.md). APPS.md et BLUETOOTH.md
  viennent d'OSoniPodNano-perso : ils citent parfois des programmes
  (`play`, le son depuis une app) qui ne sont plus dans NanoPen.

## Crédits et licences

- [nfzerox](https://github.com/nfzerox) et les autres auteurs de NanoApps :
  l'installateur, le résident, le SDK, l'Auto-Boot. MIT
  ([nanoapps/LICENSE](nanoapps/LICENSE)).
- [Nikita Shimkus](https://github.com/Shimku) : OSoniPodNano (le noyau, ses
  pilotes, le Bluetooth sous Linux, l'app iOS qui démarre Linux).
- [OSoniPodNano-perso](https://github.com/TomuCard/OSoniPodNano-perso) :
  l'accueil, les apps, le Bluetooth vers le PC.
- Chaque fichier source de `linux/` nomme sa licence (MIT ou GPL-2.0, voir
  [linux/LICENSE](linux/LICENSE) et [linux/LICENSES](linux/LICENSES)).
- Le correctif de la puce Bluetooth (`bcm2076b1_patchram.hcd`) appartient à
  Broadcom et Apple : il n'est pas dans ce dépôt et ne doit pas y entrer.
