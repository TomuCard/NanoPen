# NanoPen

**Un iPod nano 7G (2015) qui démarre tout seul sur Linux, avec le Bluetooth
en marche.**

NanoPen part de ce que fait déjà
[OSoniPodNano-perso](https://github.com/TomuCard/OSoniPodNano-perso) : un
Linux en mémoire vive, lancé depuis une tuile NanoApps, avec un écran
d'accueil en français et le Bluetooth vers un PC. Ce README donne les étapes
pour aller deux pas plus loin :

1. **le démarrage automatique** : à l'allumage, l'iPod passe directement du
   logo Apple à Linux, sans toucher l'écran d'accueil de l'iPod ;
2. **le Bluetooth allumé d'office** : plus besoin d'ouvrir Réglages ou Test BT,
   il est prêt peu après l'arrivée sur l'accueil Linux.

Rien de tout cela ne remplace le système de l'iPod ni n'écrit dans son
micrologiciel. On s'appuie sur le crochet « Auto-Boot » de NanoApps, qui tourne
**avant** l'écran d'accueil de l'iPod et qui se contourne en tenant un bouton.

Sommaire : [état](#état) · [ce qu'il faut](#0-ce-quil-faut) ·
[1. Linux qui marche à la main](#1-avoir-un-linux-qui-marche-à-la-main) ·
[2. Démarrage automatique](#2-le-démarrage-automatique) ·
[3. Bluetooth au démarrage](#3-le-bluetooth-allumé-au-démarrage) ·
[4. Vérifier](#4-vérifier-sur-liPod) · [5. Revenir en arrière](#5-revenir-en-arrière) ·
[limites](#limites-à-garder-en-tête) · [crédits](#crédits)

## État

| Étape | État |
|---|---|
| Linux + accueil + Bluetooth lancés à la main par la tuile Linux | ✅ vérifié sur un vrai iPod le 8 décembre 2026 (OSoniPodNano-perso) |
| Démarrage automatique de Linux | 🔧 à faire : une modification de `ios.c` décrite à l'étape 2, **pas encore essayée** |
| Bluetooth allumé au démarrage | 🔧 à faire : quelques lignes dans `initramfs/init`, **pas encore essayées** |

## 0. Ce qu'il faut

- Un **iPod nano 7G** (modèle 2012 ou mi-2015) avec
  [NanoApps](https://github.com/nfzerox/NanoApps) installé, et le dépôt
  NanoApps sur le PC (`./start` monte, installe et éjecte).
- Un **PC sous Linux** (Ubuntu pour tout ce qui a été essayé), avec le
  Bluetooth si tu veux parler à l'iPod.
- Le câble de l'iPod.
- Les outils de compilation : la liste est dans
  [INSTALLATION.md d'OSoniPodNano-perso](https://github.com/TomuCard/OSoniPodNano-perso/blob/main/perso/docs/INSTALLATION.md#1-ce-quil-faut).

## 1. Avoir un Linux qui marche à la main

C'est la base. Tant que la tuile **Linux** ne démarre pas correctement, inutile
de passer à l'automatique : un démarrage automatique qui plante, c'est un iPod
qui redémarre en boucle.

```sh
git clone https://github.com/TomuCard/OSoniPodNano-perso.git
cd OSoniPodNano-perso
make perso                      # -> build/perso/linux-perso.bin (≈ 7 min la 1re fois)
```

### Le correctif de la puce Bluetooth (une seule fois)

Sans lui la puce s'allume mais sa radio n'émet ni ne reçoit. On le lit dans la
mémoire de **ton** iPod, sans rien y écrire :

```sh
python3 perso/get-bt-patch.py   # iPod branché, sur son écran d'accueil d'origine
                                # -> build/perso/bcm2076b1_patchram.hcd, puis BT_PATCH_OK
```

Ce fichier appartient à Broadcom et Apple : **il ne va jamais dans un dépôt**,
ni celui-ci ni un autre. Ajoute-le au `.gitignore` de NanoPen dès qu'il y a du
code.

### La tuile Linux (une seule fois)

```sh
cp -r perso/nanoapps-tile/linux CHEMIN/VERS/NanoApps/apps/linux
cd CHEMIN/VERS/NanoApps && ./start install linux
```

### Copier Linux sur l'iPod

```sh
cd CHEMIN/VERS/NanoApps && ./start remount         # monte l'iPod sur /mnt/nanoapps-ipod
cd CHEMIN/VERS/OSoniPodNano-perso && make perso-copy   # linux.bin + correctif, vérifiés
cd CHEMIN/VERS/NanoApps && ./start eject
```

`make perso-copy` doit finir par `PERSO_COPY_OK`. Sur l'iPod, deux fichiers
sont apparus dans le dossier `iOS/` : `linux.bin` et
`bcm2076b1_patchram.hcd`.

### Le test

Sur l'iPod : tuile **Linux** → l'accueil Linux → tuile **Test BT**. Elle doit
finir par `=> EN MARCHE` et trouver des appareils. Home tenu 2 secondes ramène
à l'iPod.

**Ne passe à l'étape 2 que si tout ça marche.**

## 2. Le démarrage automatique

### Comment ça marche aujourd'hui

À l'allumage, le résident de NanoApps (`system/silver_resident`) regarde, avant
de dessiner l'écran d'accueil de l'iPod, si le fichier `iOS/.autoboot` existe :

- si **Volume +, Volume − ou Home** est tenu, il ne fait rien et l'iPod
  démarre normalement (c'est la porte de sortie) ;
- sinon il charge l'app NanoApps dont l'identifiant est **`hb.ios`** (l'app du
  dossier `apps/ios`) et l'appelle en mode « pré-bureau » ;
- si l'app rend la main, l'iPod finit de démarrer normalement.

Dans l'app iOS (`ios.c`), le mode pré-bureau ne sait démarrer qu'une **image
iOS** dont le nom est écrit dans `iOS/.autoboot`. `linux.bin` en est exclu
volontairement (« never Auto-Boot »). Il faut donc deux choses : que l'app
`hb.ios` soit une version qui connaît Linux, et qu'elle accepte `linux.bin`
dans `.autoboot`.

### 2a. Remplacer l'app iOS de NanoApps par celle qui connaît Linux

L'app `apps/ios` de NanoApps est plus ancienne et ne sait pas démarrer Linux.
Celle d'OSoniPodNano-perso (`perso/nanoapps-tile/linux/ios.c`, reprise de
Shimku/NanoApps) le sait. Compilée **sans** `BOOT_TARGET`, c'est l'app iOS
complète, avec une ligne « Linux » :

```sh
cd CHEMIN/VERS/NanoApps
cp apps/ios/ios.c apps/ios/ios.c.orig                       # garder l'original
cp CHEMIN/VERS/OSoniPodNano-perso/perso/nanoapps-tile/linux/ios.c    apps/ios/ios.c
cp CHEMIN/VERS/OSoniPodNano-perso/perso/nanoapps-tile/linux/n7boot.h apps/ios/n7boot.h
```

Le `Makefile` de `apps/ios` ne change pas (pas de `-DBOOT_TARGET`).

### 2b. Autoriser `linux.bin` dans le démarrage automatique

Dans `apps/ios/ios.c`, fonction `payload_entry`, le bloc pré-bureau
(`if (hb_shared && hb_shared->preboot.magic == HB_PREBOOT_MAGIC)`) ne parcourt
que les images iOS. Ajoute, **avant** la boucle sur `s_imgs` :

```c
        /* NanoPen : "linux.bin" dans /iOS/.autoboot démarre Linux */
        if (cstr_eq_ci(s_autoboot_img, "linux.bin") && s_linux_size >= 0x2000u) {
            launch_nanort(2);   /* même chemin que la ligne Linux : mêmes vérifications */
            return;             /* pas de handoff -> l'iPod démarre normalement */
        }
```

`launch_nanort(2)` est exactement ce que fait la ligne « Linux » de l'app :
mêmes contrôles (taille, somme de contrôle), même carte en lecture seule du
disque, rien d'écrit sur l'iPod. Si Linux ne peut pas démarrer, la fonction
rend la main et l'iPod finit de démarrer sur son système.

Puis :

```sh
./start install ios
```

Vérifie d'abord à la main : ouvre l'app **iOS** sur l'iPod, touche la ligne
**Linux**. Linux doit démarrer comme avec la tuile.

### 2c. Armer le démarrage automatique

Sur le disque de l'iPod (monté avec `./start remount`) :

```sh
printf 'linux.bin\n' > /mnt/nanoapps-ipod/iOS/.autoboot
```

Facultatif, `iOS/settings.cfg` :

```
v=0
b=1
w=0
```

- `b=1` : tenir un bouton au démarrage **désarme** le démarrage automatique
  (efface `.autoboot`) au lieu de le sauter une fois. Recommandé au début :
  une seule pression et tu es tranquille.
- `w=0` : ne concerne que iOS ; Linux n'écrit jamais sur l'iPod.

Éjecte (`./start eject`), puis éteins et rallume l'iPod **sans toucher de
bouton** : il doit passer du logo Apple à Linux.

### ⚠️ Comment revenir à l'iPod une fois que c'est armé

« Home tenu 2 secondes » dans Linux **redémarre** l'iPod… qui relance donc
Linux. Pour retrouver le système de l'iPod :

> Home tenu 2 s dans Linux, puis **tiens Volume +** pendant que l'iPod
> redémarre, jusqu'à son écran d'accueil.

C'est aussi la sortie si Linux plante en boucle (le noyau redémarre l'iPod 10
secondes après une erreur grave, `panic=10`).

## 3. Le Bluetooth allumé au démarrage

Aujourd'hui le Bluetooth est éteint à chaque démarrage de Linux. Il s'allume
avec `bt on` (Réglages, Test BT, Lien PC, Télécom.). `bt on` décompresse
BlueZ en mémoire (7,6 Mo), charge le correctif dans la puce, lance
`dbus-daemon`, `bluetoothd` et `bluealsa`, et allume l'adaptateur. Il prend
jusqu'à une minute.

Pour qu'il s'allume tout seul, dans **OSoniPodNano-perso**, fichier
`initramfs/init`, juste avant le bloc qui lance `launcher` (« The screen: the
launcher ») :

```sh
# NanoPen : Bluetooth allumé au démarrage, en arrière-plan pour ne pas
# retarder l'accueil. Seulement si le correctif est là ; trace dans /tmp/bt-boot.log.
if [ -x /bin/bt ] && [ -f /mnt/ipod/iOS/bcm2076b1_patchram.hcd ] &&
   ! grep -qw nobt /proc/cmdline; then
    ( sleep 2; bt on ) </dev/null >/tmp/bt-boot.log 2>&1 &
fi
```

- **En arrière-plan** : l'accueil Linux s'affiche tout de suite, le Bluetooth
  suit dans la minute.
- **Seulement avec le correctif** : sans lui, la radio ne servirait à rien et
  on garderait 7,6 Mo de mémoire.
- **`nobt`** : une porte pour le couper sans modifier le code,
  `make perso PERSO_ARGS=nobt`.
- Les tuiles qui allument le Bluetooth « si besoin » le trouvent déjà allumé.

Puis refais le bundle et recopie-le (étape 1, « Copier Linux sur l'iPod ») :

```sh
make perso && make perso-test && make perso-copy
```

Dans l'émulateur, `cat /tmp/bt-boot.log` montre ce qu'a fait `bt on` (il n'y
a pas de correctif dans l'émulateur, donc rien ne se lance : c'est attendu).

## 4. Vérifier sur l'iPod

1. iPod éteint, aucun bouton tenu : allumage → logo Apple → Linux.
2. Une minute plus tard, tuile **Réglages** : l'interrupteur Bluetooth est sur
   « on ». Ou dans le Shell : `bt status` répond `bt: on, ...`.
3. Sur le PC : `python3 perso/pc/telecommande.py`, puis la tuile **Télécom.** :
   les boutons doivent répondre.
4. Home 2 s puis Volume + tenu : l'iPod revient sur son système.
5. Rallumage sans bouton : de nouveau Linux (sauf si `b=1` a désarmé
   l'Auto-Boot à l'étape 4 ; réarme avec 2c).

Si une étape rate, note ce que tu vois et à quelle étape : c'est le plus
utile pour corriger.

## 5. Revenir en arrière

Tout se défait depuis le PC, iPod monté avec `./start remount` :

| Pour enlever | Fais |
|---|---|
| le démarrage automatique | supprime `iOS/.autoboot` (ou tiens un bouton au démarrage avec `b=1`) |
| l'app iOS modifiée | remets `apps/ios/ios.c.orig` à sa place, puis `./start install ios` |
| Linux | supprime `iOS/linux.bin` et `iOS/bcm2076b1_patchram.hcd` |
| la tuile Linux | comme toute app NanoApps |

Si l'iPod ne démarre plus du tout sur son système (jamais arrivé à ce jour) :
LeUnBrIck (outil de récupération du nano 7G) et une restauration
iTunes/Finder.

## Limites à garder en tête

- **Rien n'est conservé** : Linux tourne en mémoire vive et ne peut pas écrire
  sur l'iPod. Ce qui doit durer part vers le PC en Bluetooth.
- **Bluetooth** : classique et L2CAP seulement (pas de LE, de RFCOMM, de
  clavier/souris), l'iPod attend et c'est le PC (Linux) qui appelle, 0,5 Ko/s
  du PC vers l'iPod. Casque Bluetooth **pas essayé**.
- **Pas de mise en veille** sous Linux : l'écran reste allumé, la batterie
  descend. Un iPod qui démarre toujours sur Linux, c'est un iPod qu'il faut
  penser à éteindre.
- Le détail complet :
  [LIMITES.md](https://github.com/TomuCard/OSoniPodNano-perso/blob/main/perso/docs/LIMITES.md)
  et
  [BLUETOOTH.md](https://github.com/TomuCard/OSoniPodNano-perso/blob/main/perso/docs/BLUETOOTH.md).

## Crédits

- [Nikita Shimkus](https://github.com/Shimku) : OSoniPodNano (le noyau, ses
  pilotes, le Bluetooth sous Linux, l'app iOS qui démarre Linux).
- [nfzerox](https://github.com/nfzerox) : NanoApps, son résident et son
  Auto-Boot pré-bureau.
- [OSoniPodNano-perso](https://github.com/TomuCard/OSoniPodNano-perso) : l'accueil
  en français, les apps, le Bluetooth vers le PC.
