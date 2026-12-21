# Les notifications du téléphone sur l'iPod

> Les noms de tuiles cités ici sont ceux de l'iPod compilé en français
> (`NANOPEN_LANG=fr` dans `linux/.env`). En anglais, la langue par défaut :
> Réglages = Settings, Musique = Music, Télécom. = Remote,
> Outils = Tools, Lien PC = PC link.

Une petite appli Android envoie chaque notification du téléphone à l'iPod
par Bluetooth. L'iPod l'affiche **5 secondes en bannière** en haut de
l'écran, par-dessus l'appli ouverte, et garde **les 20 dernières** dans la
ligne **Notifs** de l'accueil. Elles restent en mémoire vive : un
redémarrage les efface, et rien n'est écrit sur l'iPod.

<p>
  <img src="img/notifs-banniere.png" width="240" alt="Une bannière sur l'accueil">
  <img src="img/notifs-liste.png" width="240" alt="La liste des notifications">
  <img src="img/notifs-detail.png" width="240" alt="Une notification en entier">
</p>

> **État : marche avec un téléphone Android, essayé le 21 décembre
> 2026.** L'appli se relie à l'iPod ; la notification d'essai et celles d'une
> vraie appli (Spotify) s'affichent en bannière et dans Notifs. Depuis un PC
> par Bluetooth (`perso/pc/notif.py`) : 6 envois sur 7, le raté juste après
> un redémarrage de `btnotif`. Sur PC : le décodage JSON, la liste des 20, la
> bannière (60 vérifications), les règles de l'appli Android (6 tests). Voir
> [ce qui reste à vérifier](#ce-qui-reste-à-vérifier).

| Côté | Fichier | Rôle |
|---|---|---|
| iPod | `bt/btnotif.c` (`/tmp/bt/bin/btnotif`) | reçoit les notifications, garde les 20 dernières, dessine la bannière |
| iPod | `perso/apps/notifications.c` (ligne **Notifs** de l'accueil) | la liste, et chaque notification en entier |
| iPod | `initramfs/notif.h` | ce que ces deux-là partagent avec les autres écrans (la bannière) |
| Téléphone | `android/` (appli **NanoPen Notifs**) | lit les notifications, les envoie à l'iPod |
| PC | `perso/pc/notif.py` | envoie une notification d'essai sans le téléphone |
| PC | `.env` : `NANOPEN_NOTIFS` | `0` : l'iPod n'attend pas les notifications |

## Comment ça marche

```
téléphone                                     iPod
NotificationListenerService                   btnotif (lancé par « bt on »)
  -> filtre (appli cochée, pas muette...)       -> /tmp/notifs (les 20 dernières)
  -> une ligne JSON  ===== Bluetooth =====>     -> bannière 5 s en haut de l'écran
     (RFCOMM, port série)  <== « ok » ==        appli Notifs : lit /tmp/notifs
```

- **Le lien** : un port série Bluetooth (RFCOMM, comme le profil SPP), avec
  son propre identifiant (UUID `50f43fba-829d-48c2-b8e3-89b2e362d6cf`, canal
  3). Il ne gêne pas la tuile Mobile (SPP, canal 1). Le téléphone doit être
  **associé** à l'iPod : le lien est chiffré. `btnotif` rend l'iPod
  **joignable** (il répond à qui appelle son adresse) sans le rendre visible
  à une recherche, comme le font déjà Télécom. et Lien PC.
- **L'iPod appelle d'abord le téléphone.** Dès que son Bluetooth s'allume,
  `btnotif` ouvre un court lien vers le téléphone (`NANOPEN_PHONE` de
  `.env`, sinon chaque téléphone associé) : l'appli le voit et se relie
  aussitôt. Pas de réponse (téléphone loin, éteint) : l'iPod attend, comme
  sans cet appel.
- **Le téléphone garde le lien ouvert.** S'il tombe (iPod éteint, hors de
  portée), l'appli rappelle après 5 s, puis 10, 20... jusqu'à 2 minutes, et
  tout de suite à la notification suivante, quand l'iPod l'appelle, ou
  quand le Bluetooth du téléphone se rallume. Une notification envoyée sans
  réponse « ok » repart à la connexion suivante ; 20 au plus attendent.
- **Une ligne par notification**, en UTF-8, terminée par un saut de ligne :

  ```json
  {"app":"WhatsApp","title":"Alice","text":"On part à 8 h ?","time":"14:32"}
  ```

  L'iPod répond `nanopen notifs 1` à la connexion, puis `ok` (gardée) ou
  `err` (pas une notification) à chaque ligne. L'heure vient du téléphone :
  l'iPod sous Linux n'a pas d'horloge à l'heure.
- **La bannière** : `btnotif` dessine directement dans l'écran, puis remet ce
  qu'elle cachait. Pendant ces 5 secondes, les autres programmes ne
  redessinent pas ces 80 lignes du haut (`ui_flush()` de `ui.h`, et le
  Shell), donc elle ne clignote pas.
- **Ce que la police de l'iPod ne sait pas dessiner** est simplifié : une
  émoji, même composée, devient un ☺ ; apostrophes et guillemets
  typographiques, tirets, « … », espaces insécables et `€` deviennent leurs
  équivalents simples. Les lettres accentuées du français restent.

**Mémoire** : aucune bibliothèque de plus. `btnotif` est un autre nom du
programme `btserial`, qui contient déjà libdbus. En marche : un processus de
plus, 612 Ko mesurés sur l'iPod après une bannière (dont 150 Ko pour ses
pixels), et `/tmp/notifs` (moins de 16 Ko).

### Ce que l'appli Android envoie

| Envoyé | Pas envoyé |
|---|---|
| les notifications des applis cochées | celles des applis décochées |
| un appel entrant, une fois | le GPS, les téléchargements (notifications « en cours ») |
| | les lecteurs (Spotify, YouTube, podcasts…) : Android les montre dans ses commandes multimédia, pas avec les notifications ; ce qui joue est dans la tuile **Musique** |
| une notification qui change de texte | la même notification republiée à l'identique |
| | le résumé d'un groupe (« 3 nouveaux messages ») : les messages viennent un par un |
| | les notifications silencieuses (case « Ignorer les notifications silencieuses », cochée au départ) |

Champs : le nom de l'appli (40 caractères au plus), le titre (120), le
texte (500, le texte long s'il y en a un), l'heure `HH:MM`.

## 1. Construire l'APK (sur le PC)

Il faut Java 17 et le SDK Android (plateforme 34). Sans Android Studio,
sans sudo, dans `~/Android` (environ 1 Go) :

```sh
mkdir -p ~/Android/jdk-17 ~/Android/Sdk/cmdline-tools && cd /tmp
curl -fLo jdk17.tar.gz "https://api.adoptium.net/v3/binary/latest/17/ga/linux/x64/jdk/hotspot/normal/eclipse"
tar -xzf jdk17.tar.gz -C ~/Android/jdk-17 --strip-components=1
curl -fLo cmdline.zip https://dl.google.com/android/repository/commandlinetools-linux-11076708_latest.zip
unzip -q cmdline.zip -d ~/Android/Sdk/cmdline-tools && mv ~/Android/Sdk/cmdline-tools/cmdline-tools ~/Android/Sdk/cmdline-tools/latest
export JAVA_HOME=~/Android/jdk-17 ANDROID_HOME=~/Android/Sdk
yes | ~/Android/Sdk/cmdline-tools/latest/bin/sdkmanager --licenses >/dev/null
~/Android/Sdk/cmdline-tools/latest/bin/sdkmanager "platforms;android-34" "build-tools;34.0.0"
```

Puis, à chaque construction :

```sh
cd NanoPen/android
export JAVA_HOME=~/Android/jdk-17 ANDROID_HOME=~/Android/Sdk
./gradlew test assembleDebug        # les tests, puis l'APK
```

La première fois, `gradlew` télécharge Gradle 8.9 et le greffon Android
(quelques minutes). L'APK : `android/app/build/outputs/apk/debug/app-debug.apk`
(environ 820 Ko), signé avec la clé de débogage du PC : de quoi l'installer
soi-même, pas de quoi le publier.

## 2. Installer l'APK sur le téléphone

**Avec le câble USB et `adb` (conseillé).** Une seule fois sur le
téléphone : Paramètres, À propos du téléphone, toucher 7 fois **Numéro de
build** (les « Options pour les développeurs » apparaissent), puis
Paramètres, Système, Options pour les développeurs, **Débogage USB**. Branche
le téléphone au PC, accepte la question « Autoriser le débogage USB ? », puis :

```sh
adb devices                                                  # le téléphone, « device »
adb install -r android/app/build/outputs/apk/debug/app-debug.apk
```

`-r` remplace une version déjà installée. Une appli installée par `adb`
n'est pas touchée par les « paramètres restreints » (ci-dessous).

**Sans câble.** Copie `app-debug.apk` sur le téléphone (Drive, mail,
câble en mode fichiers...), ouvre-le dans l'appli Fichiers, accepte
« Installer des applis inconnues » pour cette appli, puis **Installer**.
Android 13 et plus bloque alors l'accès aux notifications (« paramètre
restreint ») : Paramètres, Applis, **NanoPen Notifs**, menu ⋮ en haut à
droite, **Autoriser les paramètres restreints**. Ensuite l'étape 1 de
l'appli marche.

## 3. Mettre l'iPod à jour

Depuis le PC, iPod branché (comme pour [Musique](MUSIQUE.md#flasher)) :

```sh
cd NanoPen/linux
make                                   # -> build/linux.bin
cd ../nanoapps && ./start remount      # monte l'iPod sur /mnt/nanoapps-ipod
cd ../linux    && make copy            # doit finir par PERSO_COPY_OK
cd ../nanoapps && ./start eject
```

Rien d'autre : `btnotif` démarre avec le Bluetooth (`bt on`, au démarrage).

## 4. Essayer (environ 10 minutes)

1. **L'iPod.** Accueil Linux, attends une minute (le Bluetooth s'allume au
   démarrage). Ouvre **Notifs** : « En attente du téléphone » sous le titre.
   Sinon, voir [ça ne marche pas](#ça-ne-marche-pas).
2. **L'association.** Si le téléphone n'est pas associé à l'iPod depuis son
   dernier démarrage : sur l'iPod, ouvre **Musique** (l'iPod devient visible
   3 minutes) ; sur le téléphone, Bluetooth, oublie **iPod nano** s'il y est,
   puis associe-le. Reviens à l'accueil de l'iPod (Home).
3. **L'appli**, sur le téléphone : ouvre **NanoPen Notifs**.
   1. **Ouvrir le réglage**, active **NanoPen Notifs**, confirme. Retour.
   2. **Autoriser** (« Appareils à proximité »).
   3. Coche **iPod nano** dans la liste (déjà coché s'il n'y en a qu'un).
   4. **État** passe à « Relié à iPod nano » en quelques secondes. Sur
      l'iPod, dans Notifs : « Téléphone relié ».
4. **Envoyer une notification d'essai** (bouton de l'appli). Attendu :

   | Où | Quoi |
   |---|---|
   | iPod, n'importe quel écran | une bannière « NanoPen / Essai » pendant 5 s, puis l'écran d'avant revient |
   | iPod, Notifs | « Essai » en tête de liste ; un toucher l'ouvre en entier, avec un ☺ à la fin |
   | téléphone, État | « 1 notification(s) reçue(s) par l'iPod » |

5. **Une vraie** : fais-toi envoyer un message (SMS, WhatsApp...). Même
   bannière, avec le nom de l'appli et l'expéditeur.
6. **Le filtre** : décoche l'appli de ce message dans la liste de
   NanoPen Notifs, envoie-toi un autre message : rien sur l'iPod.
7. **La reconnexion** : éteins le Bluetooth de l'iPod (Réglages), envoie-toi
   un message, rallume-le. Dans les 2 minutes (ou au message suivant),
   l'appli se relie de nouveau et le message en attente arrive.
8. **Effacer**, sur l'iPod : touche **Effacer** en haut de Notifs, puis
   **Sûr ?** dans les 3 secondes : la liste est vide.

Note ce que tu vois à chaque étape qui rate, et récupère `/tmp/btnotif.log`
(Outils, Shell de l'iPod : `cat /tmp/btnotif.log`, ou depuis le PC avec la console
USB : `python3 perso/pc/ipod.py sh 'cat /tmp/btnotif.log'`).

### Essayer sans le téléphone

- Dans le **Shell** de l'iPod (Outils), ou par la console USB :

  ```sh
  echo '{"app":"Test","title":"Bonjour","text":"Ça marche"}' | /tmp/bt/bin/btnotif -
  ```

  `btnotif -` prend ses lignes sur son entrée au lieu du Bluetooth : bannière
  et liste comme pour une vraie.
- Depuis un **PC sous Linux**, par Bluetooth, le même chemin que le
  téléphone (le PC s'associe de lui-même la première fois) :

  ```sh
  python3 perso/pc/notif.py ADRESSE_DE_L_IPOD "Bonjour" "Depuis le PC"
  ```

  Il affiche `iPod: nanopen notifs 1` puis `iPod: ok`. L'adresse de l'iPod
  est affichée par la tuile Télécom.

## Au prochain démarrage de l'iPod

Linux garde les associations en mémoire vive, et ne peut pas écrire sur le
disque de l'iPod : à chaque démarrage, l'iPod a oublié la clé, le téléphone
non. Le PC, lui, peut l'écrire. **Une fois**, le téléphone associé et Linux
en marche (console USB sur « on ») :

```sh
cd NanoPen/linux
python3 perso/pc/bt-keys.py            # -> build/nanopen-bt-keys.tar
```

Puis sur l'iPod Power 2 s (Volume + tenu, jusqu'à l'accueil de l'iPod), et
`./start remount`, `make copy`, `./start eject` comme à
l'[étape 3](#3-mettre-lipod-à-jour). `make copy` dépose les clés dans
`iOS/nanopen-bt-keys.tar` ; `bt on` les remet en place à chaque démarrage,
avant de lancer bluetoothd. Ensuite, à chaque démarrage : l'iPod appelle le
téléphone, l'appli se relie, sans rien toucher. La tuile Musique retrouve
aussi le téléphone sans nouvelle association.

- **Le téléphone associé de nouveau** (« Oublier » puis associer) a une
  nouvelle clé : relance `bt-keys.py`, puis `make copy`.
- **Ce fichier contient les clés** : qui l'a peut se faire passer pour
  l'iPod auprès du téléphone. Il reste dans `build/` (hors de git, lisible
  par toi seul) et sur l'iPod. Pour les oublier : effacer
  `iOS/nanopen-bt-keys.tar` sur l'iPod, et `build/nanopen-bt-keys.tar`.
- `python3 perso/pc/bt-keys.py --show` liste les associations de l'iPod
  sans rien écrire.

Sans ce fichier : refais l'étape 2 (Musique sur l'iPod, oublier puis
associer sur le téléphone) ; l'appli se relie d'elle-même ensuite.

## Ça ne marche pas

| Ce que tu vois | Pourquoi | Que faire |
|---|---|---|
| iPod, Notifs : « Bluetooth éteint » | le Bluetooth n'a pas démarré | Réglages, Bluetooth ; sinon Outils, Test BT |
| iPod, Notifs : « Réception arrêtée » | `btnotif` ne tourne pas | `cat /tmp/btnotif.log` ; `NANOPEN_NOTIFS=0` dans `.env` ? |
| téléphone : « aucun iPod choisi » ou liste vide | l'iPod n'est pas associé | étape 2, puis **Actualiser la liste** |
| téléphone : « permission Bluetooth à accorder » | « Appareils à proximité » refusé | bouton **Autoriser**, ou Paramètres, Applis, NanoPen Notifs, Autorisations |
| téléphone : « iPod injoignable » | iPod éteint, sous iOS, Bluetooth de l'iPod éteint, ou l'iPod a redémarré sans les clés gardées | allumer Linux et son Bluetooth ; [garder les clés](#au-prochain-démarrage-de-lipod) |
| l'iPod n'appelle pas le téléphone au démarrage | pas de clé gardée, ou le téléphone associé de nouveau depuis | `cat /tmp/btnotif.log` (« called ... ») ; relancer `bt-keys.py` puis `make copy` |
| téléphone : relié, mais rien n'arrive | accès aux notifications pas accordé, ou appli décochée, ou notification silencieuse | étape 3.1 ; la liste des applis ; la case « silencieuses » |
| étape 3.1 grisée, « paramètre restreint » | APK installé depuis un fichier, Android 13 et plus | [Autoriser les paramètres restreints](#2-installer-lapk-sur-le-téléphone) |
| plus rien après quelques heures | Android a arrêté l'appli (économie d'énergie) | Paramètres, Applis, NanoPen Notifs, Batterie : **Sans restriction** |
| la bannière reste, ou des restes en haut | un programme qui dessine sans `ui.h` | ouvrir une autre appli puis revenir ; signale-le |

`/tmp/btnotif.log` dit qui s'est connecté, d'où vient chaque notification
(le nom de l'appli seulement, pas son texte) et pourquoi un lien s'est
fermé.

## Limites

- **Lecture seule** : pas de réponse, pas d'action (« Marquer comme lu »),
  pas d'icône d'appli, pas d'image.
- Un téléphone à la fois : une nouvelle connexion remplace l'ancienne.
- 20 notifications gardées, en mémoire vive seulement ; les plus longues
  coupées (titre 120 octets, texte 600).
- Pas de son ni de vibration : l'iPod nano n'a ni haut-parleur ni vibreur.
- Le Bluetooth de l'iPod doit rester allumé (c'est le cas par défaut, sans
  le son). Sous iOS, l'iPod ne reçoit rien.

## Ce qui reste à vérifier

1. La reconnexion après un Bluetooth coupé, et après un vrai redémarrage
   de l'iPod avec les clés gardées (essayé en simulant un redémarrage :
   associations effacées de la mémoire, remises depuis le fichier,
   `btnotif` a appelé le téléphone, relié en moins de 8 s sans nouvelle
   association).
2. La bannière par-dessus chaque appli (Musique, Réglages, Shell).
3. Le filtre sur plusieurs jours : les applis qui envoient trop, ou pas
   assez.
