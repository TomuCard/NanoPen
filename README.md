# NanoPen

**Un iPod nano 7G (2015) qui démarre tout seul sur Linux, avec le Bluetooth
en marche.**

NanoPen ne garde que ce qui sert à ça, pris dans deux projets :

| Dossier | Vient de | Ce qui est gardé |
|---|---|---|
| [`nanoapps/`](nanoapps/) | [NanoApps](https://github.com/nfzerox/NanoApps) (nfzerox, MIT), commit `e81e150` | l'installateur `./start`, le résident, le SDK, l'outil de micrologiciel, et **deux apps** : iOS (qui démarre Linux, y compris à l'allumage) et la tuile Linux |
| [`linux/`](linux/) | [OSoniPodNano-perso](https://github.com/TomuCard/OSoniPodNano-perso), commit `da44d7a` | le noyau et ses pilotes, BusyBox, le Bluetooth (BlueZ), l'écran d'accueil, le Shell, Réglages, Test BT, Lien PC, Télécom. |
| [`android/`](android/) | nouveau | l'appli Android **NanoPen Notifs**, qui envoie les notifications du téléphone à l'iPod ([NOTIFS.md](linux/docs/NOTIFS.md)) |

Ce qui a été enlevé : les 50 autres apps NanoApps, leurs données, les jeux
iOS portés, les captures d'écran, les sondes de mise au point ; côté Linux,
Android, Sailfish, Chat (les modèles de langage), Musique, Histoire, Dessin,
les kits de diffusion et les suites de tests. Ces deux dépôts restent la
référence pour tout le reste.

Rien de tout cela ne remplace le système de l'iPod. On s'appuie sur
l'Auto-Boot de NanoApps, qui tourne **avant** l'écran d'accueil de l'iPod et
qui se contourne en tenant un bouton.

Sommaire : [état](#état) · [ce qu'il faut](#0-ce-quil-faut) ·
[1. NanoApps sur l'iPod](#1-nanoapps-sur-lipod) ·
[2. Linux](#2-compiler-et-copier-linux) ·
[3. Démarrage automatique](#3-armer-le-démarrage-automatique) ·
[4. Vérifier](#4-vérifier-sur-lipod) · [5. Revenir en arrière](#5-revenir-en-arrière) ·
[ce qui a changé](#ce-qui-a-changé-par-rapport-aux-originaux) ·
[limites](#limites-à-garder-en-tête) · [crédits](#crédits-et-licences)

## État

| Élément | État |
|---|---|
| Linux, l'accueil et le Bluetooth lancés à la main | ✅ vérifié sur un vrai iPod le 8 décembre 2026 (dans OSoniPodNano-perso) |
| `nanoapps/` réduit : `./start build`, le résident et le paquet des deux apps | ✅ compilent (16 décembre 2026) |
| `linux/` réduit | ✅ compile en entier : `build/linux.bin` fait 4,25 Mo (4,7 Mo pour celui d'OSoniPodNano-perso) |
| Démarrage automatique de Linux | 🔧 code écrit, **pas encore essayé sur l'iPod** |
| Bluetooth allumé au démarrage, sans le son | 🔧 code écrit, **pas encore essayé sur l'iPod** |
| Ligne « Son (casque) » dans Réglages pour le son vers un casque | 🔧 code écrit, **pas encore essayé sur l'iPod** |
| Port série Bluetooth pour un téléphone (tuile Mobile) | 🔧 code écrit, **pas encore essayé** (ni iPod, ni téléphone) |
| Télécommande de la musique du téléphone (tuile Musique, AVRCP et touches HID) | ✅ essayée le 21 décembre 2026 avec un téléphone Android : [MUSIQUE.md](linux/docs/MUSIQUE.md) |
| Notifications du téléphone sur l'iPod (ligne Notifs, appli Android `android/`) | ✅ essayées le 21 décembre 2026 avec un téléphone Android : [NOTIFS.md](linux/docs/NOTIFS.md) |

## 0. Ce qu'il faut

- Un **iPod nano 7G** (modèle 2012 ou mi-2015).
- Un **PC sous Linux** (Ubuntu pour tout ce qui a été essayé), avec le
  Bluetooth si tu veux parler à l'iPod.
- Le câble de l'iPod.
- Pour compiler Linux :

  ```sh
  sudo apt install git make gcc gcc-arm-none-eabi curl xz-utils bc cpio python3 \
      flex bison pkg-config ninja-build meson autoconf automake libtool \
      libglib2.0-dev-bin sg3-utils
  ```

  `./start` (NanoApps) installe lui-même ce qui lui manque.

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

Le nom Bluetooth de l'iPod, le code d'association et la durée de visibilité
sont dans `linux/.env`, à créer depuis l'exemple :

```sh
cd NanoPen/linux
cp .env.example .env      # puis modifie .env
make && make copy         # les valeurs partent dans linux.bin
```

| Valeur | Par défaut | Sert à |
|---|---|---|
| `NANOPEN_BT_NAME` | `iPod nano` | le nom que voient le téléphone et le PC (32 caractères au plus, sans apostrophe) |
| `NANOPEN_BT_PIN` | `0000` | le code donné à un appareil qui en demande un (tuile Mobile), 4 à 16 chiffres |
| `NANOPEN_BT_VISIBLE` | `180` | les secondes de visibilité à l'ouverture des tuiles Mobile et Musique (0 : tant qu'elle est ouverte) |
| `NANOPEN_PHONE` | vide | l'adresse du téléphone que pilote la tuile Musique (elle l'affiche à la première association) ; vide : la tuile rend l'iPod visible |

Sans `.env`, ce sont les valeurs par défaut. `make` refuse une valeur
invalide en disant laquelle. `.env` reste hors du dépôt (`.gitignore`). Sur
l'iPod, les valeurs sont dans `/etc/nanopen.env`.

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
en arrière-plan (moins d'une minute), **sans le son** : de quoi faire passer
des messages et des données vers un PC, rien de plus. **Outils**, **Test BT** : il doit finir par
`=> EN MARCHE` et trouver des appareils. Home tenu 1 seconde ramène à
l'accueil Linux ; Power (le bouton du haut) tenu 2 secondes ramène à l'iPod.

**N'arme le démarrage automatique que si tout ça marche** : un démarrage
automatique qui plante, c'est un iPod qui redémarre en boucle (avec une sortie,
voir plus bas).

### Échanger du texte avec un téléphone

**Outils**, **Mobile** : l'iPod devient visible 3 minutes sous le nom « iPod nano »
et ouvre un **port série Bluetooth** (RFCOMM, profil SPP), ce que lisent les
applis de terminal Bluetooth (sur Android, par exemple « Serial Bluetooth
Terminal »).

1. Sur le téléphone, réglages Bluetooth : associer « iPod nano ». Aucun code à
   comparer ; si le téléphone en demande un, c'est `0000`.
2. Dans l'appli terminal : se connecter à « iPod nano ».
3. Ce que le téléphone envoie s'affiche sur l'iPod ; une ligne tapée sur
   l'iPod part vers le téléphone.

Tant que la tuile est ouverte, **n'importe quel appareil proche peut
s'associer sans code** : ferme-la quand tu as fini. Rien de ce que le
téléphone envoie n'est exécuté, c'est seulement affiché. Dans le Shell :
`btserial` (visible 3 min), `btserial 0` (visible tant qu'il tourne).

Un iPhone ne marchera pas : iOS ne laisse pas les applis utiliser le port
série Bluetooth classique.

### Piloter la musique du téléphone

Ligne **Musique** de l'accueil : titre, artiste et avancement du
morceau que joue le téléphone ; lecture/pause, suivant, précédent au toucher
ou aux boutons de l'iPod, Volume +/− pour celui du téléphone. Le son reste sur
le téléphone. Association, test et dépannage :
[linux/docs/MUSIQUE.md](linux/docs/MUSIQUE.md).

### Les notifications du téléphone

L'appli Android du dossier `android/` (**NanoPen Notifs**) envoie chaque
notification du téléphone à l'iPod par Bluetooth : bannière de 5 secondes en
haut de l'écran, et les 20 dernières dans la ligne **Notifs** de l'accueil
(en mémoire vive seulement). Construire et installer l'APK, essayer,
dépanner : [linux/docs/NOTIFS.md](linux/docs/NOTIFS.md).

### Le son vers un casque, seulement si tu en as besoin

Tuile **Réglages**, Bluetooth allumé : la ligne **Son (casque)**. Elle décompresse les
programmes du son (bluealsa) et les lance ; un second appui les arrête et rend
la mémoire. Dans le Shell : `bt audio on`, `bt audio off`, `bt audio`.
Rien n'est conservé d'un démarrage à l'autre : pour l'avoir dès l'allumage,
compile avec `make PERSO_ARGS=btaudio`.

| Bluetooth | Programmes décompressés en mémoire vive |
|---|---|
| éteint | 0 (les deux archives restent dans `linux.bin` : 0,9 + 1,2 Mo) |
| allumé, sans le son (au démarrage) | 3,8 Mo : dbus-daemon, dbus-send, bluetoothd, btaddr, btserial (qui fait aussi btscan) |
| allumé, avec le son | 7,6 Mo : en plus bluealsa, bluealsa-cli, btpcm |

La mémoire que prennent ces programmes en tournant s'ajoute et n'a pas encore
été mesurée.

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

### ⚠️ Revenir à l'iPod une fois que c'est armé

« Power tenu 2 secondes » dans Linux **redémarre** l'iPod… qui relance donc
Linux. Pour retrouver le système de l'iPod :

> Power tenu 2 s dans Linux, puis **tiens Volume +** pendant que l'iPod
> redémarre, jusqu'à son écran d'accueil.

Volume −, ou Home, marchent aussi. C'est la même sortie si Linux plante en
boucle (le noyau redémarre l'iPod 10 secondes après une erreur grave).

## 4. Vérifier sur l'iPod

1. iPod éteint, aucun bouton tenu : allumage → logo Apple → Linux.
2. Une minute plus tard, tuile **Réglages** : le Bluetooth est sur « on ». Ou
   dans le Shell (Outils) : `bt status` répond `bt: on, ...` ; `cat /tmp/bt-boot.log`
   montre ce qu'a dit `bt on` au démarrage.
3. Sur le PC : `python3 linux/perso/pc/telecommande.py`, puis la tuile
   **Télécom.** : les boutons doivent répondre.
4. Power 2 s puis Volume + tenu : l'iPod revient sur son système.

Si une étape rate, note ce que tu vois et à quelle étape.

## 5. Revenir en arrière

Depuis le PC, iPod monté avec `./start remount` :

| Pour enlever | Fais |
|---|---|
| le démarrage automatique | supprime `iOS/.autoboot` (ou tiens un bouton au démarrage avec `b=1`) |
| Linux | supprime `iOS/linux.bin` et `iOS/bcm2076b1_patchram.hcd` |
| le Bluetooth au démarrage | recompile avec `make PERSO_ARGS=nobt`, puis `make copy` |
| le son | ligne Son (casque) de Réglages, ou `bt audio off` |
| l'app iOS de NanoPen | réinstalle celle de NanoApps depuis son dépôt d'origine (`./start install ios`) |

Si l'iPod ne démarre plus du tout sur son système (jamais arrivé à ce jour) :
LeUnBrIck (outil de récupération du nano 7G) et une restauration
iTunes/Finder.

## Ce qui a changé par rapport aux originaux

| Fichier | Changement |
|---|---|
| `nanoapps/apps/ios/ios.c` | l'app iOS de Shimku/NanoApps (`claude/os-tiles`, `e52fae7`), qui sait démarrer Linux, à la place de celle de nfzerox. En plus : `linux.bin` dans `iOS/.autoboot` démarre Linux à l'allumage, par le même chemin et les mêmes vérifications que sa ligne « Linux » (`payload_entry`). Si Linux ne peut pas démarrer, l'iPod finit de démarrer normalement. |
| `nanoapps/apps/linux/` | la tuile Linux : le même `ios.c`, compilé avec `BOOT_TARGET="linux"` |
| `linux/initramfs/init` | `bt on` en arrière-plan au démarrage, seulement si le correctif est sur l'iPod et sans `nobt` sur la ligne de commande du noyau ; `btaudio` y ajoute le son |
| `linux/bt/bt`, `linux/bt/bt.mk` | deux archives au lieu d'une : `bt on` ne lance plus bluealsa ; `bt audio on/off` ajoute ou retire le son. `pair` et `connect` n'envoient le son au casque que s'il est allumé |
| `linux/initramfs/settings.c` | la ligne Son (casque), et tout l'écran en liste verticale |
| `linux/bt/btserial.c`, `linux/perso/scripts/bt-phone`, tuile Mobile | le port série pour un téléphone : un agent d'association qui accepte tout, le service SPP sur le canal RFCOMM 1, le texte dans les deux sens. Le même programme fait `btscan` (une seule copie de libdbus) |
| `linux/.env.example`, `linux/Makefile` | le nom, le PIN et la visibilité dans `.env`, copiés en `/etc/nanopen.env` sur l'iPod ; `bt on` donne le nom à l'adaptateur |
| `linux/kernel/nano7.config` | `CONFIG_BT_RFCOMM=y` (sockets seulement, sans `/dev/rfcomm`) : +20 Ko pour `linux.bin` |
| `linux/perso/home.c` | sans les tuiles Musique (le lecteur local) et Chat : Réglages, Musique (la télécommande du téléphone), Notifs, Télécom. et Outils (Shell, Test BT, Lien PC, Mobile), en liste verticale, iPod debout ; en haut l'heure de l'iPod, la mémoire libre et BT (vert : un appareil relié) ; Home tenu 1 s ferme l'app ouverte |
| `linux/kernel/arch/arm/mach-nano7/buttons.c` | Power tenu 2 s (au lieu de Home) redémarre l'iPod sur son système |
| `linux/bt/btnotif.c`, `linux/perso/apps/notifications.c`, `linux/initramfs/notif.h`, `android/` | les notifications du téléphone : `btnotif` (un nom de plus de `btserial`) les reçoit sur le canal RFCOMM 3, garde les 20 dernières dans `/tmp` et dessine la bannière ; la ligne Notifs les liste ; l'appli Android les envoie. `NANOPEN_NOTIFS` dans `.env` |
| `linux/bt/btmedia.c`, `linux/perso/apps/musique.c` | la télécommande de la musique du téléphone : `btmedia` (un nom de plus du programme `btserial`, donc sans nouvelle bibliothèque) ouvre la liaison AVRCP par bluetoothd ; la tuile affiche titre, artiste, avancement et envoie lecture/pause, suivant, précédent, volume. `NANOPEN_PHONE` dans `.env` |
| `linux/bt/bt` | un seul `bt on` à la fois : une tuile ouverte pendant la mise en route du démarrage l'attend au lieu de rallumer la puce |
| `linux/bt/main.conf` | `Experimental = true`, pour `ConnectDevice` (joindre le téléphone de `.env` sans recherche) |
| `linux/Makefile` | un seul `linux.bin` (`build/linux.bin`) au lieu du bundle de base plus la couche perso |
| `linux/initramfs/files.list`, `linux/bt/bt.mk` | sans les programmes enlevés ni leurs tests |

Pourquoi l'app iOS : le résident NanoApps (`system/silver_resident`,
`hb_try_preboot_ios`) ne lance avant l'écran d'accueil **que** l'app
d'identifiant `hb.ios`. C'est donc elle qui doit savoir démarrer Linux.

## Limites à garder en tête

- **Rien n'est conservé** : Linux tourne en mémoire vive et ne peut pas écrire
  sur l'iPod. Ce qui doit durer part vers le PC en Bluetooth.
- **Mémoire** : le Bluetooth allumé prend 3,8 Mo de programmes décompressés
  dans `/tmp`, 7,6 Mo avec le son, sur 62 Mo.
- **Téléphone** : Android (Musique, Notifs, le port série de la tuile
  Mobile) ; pas d'iPhone.
  Le lien PC (tuile Lien PC, L2CAP) reste réservé à un PC sous Linux.
- **Bluetooth** : classique seulement (L2CAP, RFCOMM ; pas de LE). Vers un
  PC, l'iPod attend et c'est le PC (Linux) qui appelle, 0,5 Ko/s du PC vers
  l'iPod. Casque Bluetooth **pas essayé**.
- **Pas de mise en veille** sous Linux : l'écran reste allumé. Un iPod qui
  démarre toujours sur Linux, c'est un iPod qu'il faut penser à éteindre.
- Le détail : [linux/docs/BLUETOOTH.md](linux/docs/BLUETOOTH.md),
  [linux/docs/APPS.md](linux/docs/APPS.md) (écrire une app),
  [linux/docs/TELECOMMANDE.md](linux/docs/TELECOMMANDE.md),
  [linux/docs/MUSIQUE.md](linux/docs/MUSIQUE.md),
  [linux/docs/NOTIFS.md](linux/docs/NOTIFS.md). Les trois premiers
  viennent d'OSoniPodNano-perso : ils citent parfois des tuiles ou des
  commandes (`make perso`, Musique, Chat) qui ne sont plus dans NanoPen.

## Crédits et licences

- [nfzerox](https://github.com/nfzerox) et les autres auteurs de NanoApps :
  l'installateur, le résident, le SDK, l'Auto-Boot. MIT
  ([nanoapps/LICENSE](nanoapps/LICENSE)).
- [Nikita Shimkus](https://github.com/Shimku) : OSoniPodNano (le noyau, ses
  pilotes, le Bluetooth sous Linux, l'app iOS qui démarre Linux).
- [OSoniPodNano-perso](https://github.com/TomuCard/OSoniPodNano-perso) :
  l'accueil en français, les apps, le Bluetooth vers le PC.
- Chaque fichier source de `linux/` nomme sa licence (MIT ou GPL-2.0, voir
  [linux/LICENSE](linux/LICENSE) et [linux/LICENSES](linux/LICENSES)).
- Le correctif de la puce Bluetooth (`bcm2076b1_patchram.hcd`) appartient à
  Broadcom et Apple : il n'est pas dans ce dépôt et ne doit pas y entrer.
