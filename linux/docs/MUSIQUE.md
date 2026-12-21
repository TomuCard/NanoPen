# La tuile Musique : l'iPod télécommande la musique du téléphone

> Les noms de tuiles cités ici sont ceux de l'iPod compilé en français
> (`NANOPEN_LANG=fr` dans `linux/.env`). En anglais, la langue par défaut :
> Réglages = Settings, Musique = Music, Télécom. = Remote,
> Outils = Tools, Lien PC = PC link.

L'iPod affiche le titre, l'artiste et l'avancement du morceau que joue ton
téléphone, et le pilote : lecture / pause, suivant, précédent, volume. **Le son
reste sur le téléphone** (ou sur son casque) : l'iPod ne reçoit pas d'audio,
donc pas de bluealsa, et rien à installer sur le téléphone.

<p>
  <img src="img/musique-lecture.png" width="240" alt="La tuile Musique pendant la lecture">
  <img src="img/musique-associer.png" width="240" alt="L'écran d'association">
</p>

> **État : marche avec un téléphone Android, essayé le 21 décembre
> 2026.** Titre, artiste, lecture/pause, suivant, précédent et volume, par les
> touches HID ([pourquoi](#pourquoi-des-touches-hid)). La barre d'avancement
> n'apparaît pas avec le téléphone essayé : il donne une durée de 0 (voir
> [limites](#limites)).

| Côté | Fichier | Rôle |
|---|---|---|
| iPod | `perso/apps/music.c` (ligne **Musique** de l'accueil, **Music** en anglais) | l'écran, le tactile, les boutons |
| iPod | `bt/btmedia.c` (`/tmp/bt/bin/btmedia` une fois le Bluetooth allumé) | la liaison AVRCP avec le téléphone, par bluetoothd |
| PC | `.env` : `NANOPEN_PHONE` (facultatif) | l'adresse du téléphone, pour qu'il soit retrouvé seul |

## Comment ça marche

Un téléphone qui joue de la musique est une **cible AVRCP** (le profil
Bluetooth des télécommandes audio : boutons d'un autoradio, d'un casque). Le
bluetoothd de l'iPod sait déjà être la **télécommande** (contrôleur AVRCP) :
son module AVRCP est compilé dans `bt.tar.xz` depuis le début. Une fois relié,
il présente le lecteur du téléphone sur D-Bus (`org.bluez.MediaPlayer1` :
statut, titre, artiste, album, durée, position ; Play, Pause, Next, Previous,
Press).

`btmedia` fait le lien : il trouve le téléphone, l'associe s'il le faut, ouvre
la liaison AVRCP **depuis l'iPod** (un téléphone ne l'ouvre de lui-même qu'à
côté d'une liaison audio, que l'iPod n'offre pas), puis écrit une ligne par
changement. La tuile lit ces lignes et dessine.

### Pourquoi des touches HID

Android ignore les touches AVRCP d'un appareil qui n'est pas son **appareil
audio actif** : seule « lecture » passe (sa pile AVRCP, `device.cc`,
`HandlePassThrough`). Sans liaison audio, l'iPod ne l'est jamais. Pause,
suivant, précédent et volume restaient donc sans effet.

`btmedia` est aussi un **clavier qui n'a que des touches multimédia** (HID,
« Consumer Control ») : lecture/pause, suivant, précédent, volume +/−. Android
applique ces touches à l'appli qui joue, sans liaison audio, et le volume est
celui du téléphone. AVRCP reste là pour le titre, l'artiste et l'avancement.
bluetoothd annonce le service HID (sa fiche SDP vient de `btmedia`), et
`btmedia` attend lui-même les deux canaux HID (PSM 0x11 et 0x13).

- Quand le téléphone **s'associe depuis ses réglages**, il ouvre tout ce que
  l'iPod annonce, HID compris : rien à faire.
- Ensuite, à chaque ouverture de la tuile, c'est l'iPod qui rouvre HID dès
  qu'AVRCP est relié (3 essais).
- Si HID n'est pas relié, la tuile le dit sous les boutons. Sur le téléphone :
  Bluetooth, **iPod nano**, **Connecter** (ou l'interrupteur « Périphérique
  d'entrée »).

Un clavier qui n'a que des touches multimédia n'est pas un clavier « à
lettres » pour Android : le clavier à l'écran du téléphone reste.

**Mémoire** : aucune bibliothèque de plus. `btmedia` est un autre nom du
programme `btserial` (qui contient déjà libdbus) : `bt.tar.xz` grossit de
quelques Ko. En marche : un processus de plus, sans tampon audio.

## Flasher

Depuis ton PC, à la racine du dépôt, iPod branché :

```sh
cd NanoPen/linux
make                                   # -> build/linux.bin
cd ../nanoapps && ./start remount      # monte l'iPod sur /mnt/nanoapps-ipod
cd ../linux    && make copy            # doit finir par PERSO_COPY_OK
cd ../nanoapps && ./start eject
```

Rien d'autre à changer sur l'iPod : le correctif de la puce Bluetooth y est
déjà si la tuile Test BT marchait. Si `.autoboot` est armé, l'iPod redémarre
directement sur le nouveau Linux ; sinon icône **Linux**.

## Tester (environ 5 minutes)

1. **Bluetooth.** Accueil Linux, attends une minute (il s'allume au
   démarrage). Tuile **Réglages** : Bluetooth sur « on ». Sinon **Outils**,
   **Test BT**.
2. **La tuile.** Dans la liste de l'accueil, la ligne **Musique** (toucher,
   ou Volume +/− puis Play/Pause). L'écran « Associe ton téléphone » s'affiche : l'iPod est
   visible 3 minutes (`NANOPEN_BT_VISIBLE`).
3. **Associer.** Sur le téléphone : Réglages, Bluetooth, « Associer un nouvel
   appareil », touche **iPod nano** (`NANOPEN_BT_NAME`). Accepte. Pas de code
   en principe ; sinon `0000` (`NANOPEN_BT_PIN`).
4. **La liaison.** L'iPod passe à « Connexion... » puis à l'écran de lecture
   en quelques secondes. La ligne verte en haut donne l'adresse du téléphone :
   note-la (voir [au prochain démarrage](#au-prochain-démarrage)).
5. **Lance une musique** sur le téléphone (Spotify, YouTube Music, le lecteur
   du téléphone...). Titre, artiste et barre d'avancement doivent apparaître.
6. **Les commandes**, une par une :

   | Sur l'iPod | Attendu sur le téléphone |
   |---|---|
   | bouton du milieu, ou **Play/Pause** de l'iPod | pause, puis reprise |
   | bouton de droite, ou glisser le titre vers la gauche | morceau suivant, le titre change sur l'iPod |
   | bouton de gauche, ou glisser vers la droite | début du morceau, ou morceau précédent |
   | **Volume +** / **Volume −** de l'iPod | volume du téléphone |

   S'il y a une phrase « Pour pause, suivant et volume... » sous les boutons,
   les touches HID ne sont pas reliées : seule la lecture marchera (voir
   [pourquoi](#pourquoi-des-touches-hid)).

7. **Home** revient à l'accueil. La liaison reste ouverte ; rouvrir la tuile
   reprend tout de suite.

Note pour chaque étape ce que tu vois si ça rate, et récupère le journal (ci-dessous).

## Au prochain démarrage

Linux ne garde rien : au redémarrage, l'iPod a oublié l'association, le
téléphone non. Le mieux : **garder les clés** sur le disque de l'iPod, une
fois pour toutes (`python3 perso/pc/bt-keys.py` puis `make copy`, voir
[NOTIFS.md](NOTIFS.md#au-prochain-démarrage-de-lipod)) ; l'iPod retrouve
alors le téléphone sans nouvelle association. Sans cela, deux façons de
faire :

- **Avec `NANOPEN_PHONE`** (conseillé). Mets l'adresse notée à l'étape 4 dans
  `linux/.env`, puis `make && make copy` :

  ```
  NANOPEN_PHONE=12:34:56:78:9A:BC
  ```

  La tuile appelle alors directement ce téléphone, sans le rendre visible ni
  qu'il le soit. Comme l'iPod a perdu la clé, le téléphone redemande
  d'**accepter l'association** une fois par démarrage de l'iPod. Une
  association demandée par l'iPod n'ouvre pas les touches HID : la première
  fois, sur le téléphone, Bluetooth, iPod nano, **Connecter**.
- **Sans.** La tuile rend l'iPod visible à chaque fois. Sur le téléphone,
  « Oublier l'appareil » iPod nano puis réassocier.

## Les écrans

| Écran | Sens | Quoi faire |
|---|---|---|
| Bluetooth... | le Bluetooth s'allume (une minute au plus) | attendre |
| Pas de Bluetooth | `bt on` a échoué, ou `btmedia` s'est arrêté | Outils, Test BT |
| Associe ton téléphone | aucun téléphone connu, l'iPod est visible | étape 3 |
| Association... | l'iPod demande l'association au téléphone | accepter sur le téléphone |
| Connexion... | ouverture de la liaison AVRCP | attendre ; Bluetooth du téléphone allumé, à portée |
| Pas de liaison | l'étape a échoué ; la raison de bluetoothd est affichée | nouvel essai seul toutes les 15 s |
| Rien en cours | relié, le téléphone ne joue rien | lancer une musique, ou le bouton lecture |
| titre, artiste, barre | relié | — |

## Dépannage

Ce que dit `btmedia` est dans `/tmp/btmedia.log`. **Outils**, **Shell** :

```sh
cat /tmp/btmedia.log          # les erreurs de bluetoothd, mot pour mot
bt devices                    # ADRESSE|nom|paired|connected
```

Pour piloter à la main, sans la tuile (Shell, Bluetooth allumé) :

```sh
NANOPEN_PHONE=12:34:56:78:9A:BC /tmp/bt/bin/btmedia
```

Il écrit ce qu'il reçoit (`state linked`, `title ...`, `status playing`) ;
tape `toggle`, `next`, `prev`, `volup`, `voldown`, puis `quit`.

| Ce qu'on voit | Piste |
|---|---|
| « Pas de liaison » avec `Page Timeout` ou `Host is down` | Bluetooth du téléphone éteint ou trop loin |
| « Pas de liaison » avec `Authentication Failed` | le téléphone a une ancienne clé : l'oublier sur le téléphone, réassocier |
| « Pas de liaison » avec `Protocol not available` | le téléphone n'annonce pas de cible AVRCP : rare, mais à noter |
| relié mais titre vide pendant la lecture | l'appli musicale ne publie pas ses métadonnées (essayer une autre) |
| seule la lecture marche, phrase sous les boutons | HID non relié : sur le téléphone, Bluetooth, iPod nano, Connecter |
| `HID to the phone (3/3): Connection refused` dans le journal | le téléphone ne connaît pas encore l'iPod comme clavier : l'oublier sur le téléphone, puis l'associer **depuis le téléphone** |
| `HID PSM 0x11: Address in use` | un autre programme tient les canaux HID ; `btmedia` fonctionne alors sans les touches |

## Ce qui reste à vérifier

Essai du 21 décembre 2026 (un téléphone Android) : la liaison AVRCP sans
liaison audio marche (titre, artiste, lecture) ; les autres touches AVRCP
sont ignorées par Android, d'où HID. Associé depuis le téléphone, celui-ci
ouvre HID de lui-même et toutes les touches marchent. Reste à vérifier :

1. **La réouverture par l'iPod** : en quittant puis en rouvrant la tuile,
   l'iPod rouvre-t-il HID lui-même ?
2. **La durée** avec d'autres applis musicales (voir [limites](#limites)).

## Limites

- Android visé. Un iPhone est une cible AVRCP lui aussi : **pas essayé**.
- Pas de barre d'avancement si le téléphone ne donne pas la durée du morceau.
  Le téléphone essayé donne une durée de 0 et un état toujours « en pause »
  à l'iPod : Android garde le vrai état pour sa sortie audio, que l'iPod
  n'est pas. La tuile n'affiche alors ni barre ni temps.
- Pas de pochette : elle passe par OBEX (AVRCP 1.6), non compilé
  (`--disable-obex`), et coûterait de la mémoire.
- Pas de liste de lecture ni de recherche (navigation AVRCP) : seulement le
  morceau en cours.
- Un seul téléphone à la fois. La tuile Mobile et la tuile Musique utilisent
  le même agent d'association : une seule des deux ouverte à la fois.
- Pendant que l'iPod est visible (écran « Associe ton téléphone »),
  n'importe quel appareil proche peut s'associer sans code, comme avec la
  tuile Mobile. Rien n'est exécuté de ce qu'il envoie.
