# La tuile Musique : l'iPod télécommande la musique du téléphone

L'iPod affiche le titre, l'artiste et l'avancement du morceau que joue ton
téléphone, et le pilote : lecture / pause, suivant, précédent, volume. **Le son
reste sur le téléphone** (ou sur son casque) : l'iPod ne reçoit pas d'audio,
donc pas de bluealsa, et rien à installer sur le téléphone.

<p>
  <img src="img/musique-lecture.png" width="432" alt="La tuile Musique pendant la lecture">
  <img src="img/musique-associer.png" width="432" alt="L'écran d'association">
</p>

> **État : écrit et testé contre un faux BlueZ, pas encore essayé sur un vrai
> iPod ni avec un vrai téléphone.** Voir [ce qui reste à vérifier](#ce-qui-reste-à-vérifier).

| Côté | Fichier | Rôle |
|---|---|---|
| iPod | `perso/apps/musique.c` (ligne **Musique** de l'accueil) | l'écran, le tactile, les boutons |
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
   démarrage). Tuile **Réglages** : Bluetooth sur « on ». Sinon tuile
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
   | **Volume +** / **Volume −** de l'iPod | volume du téléphone (beaucoup de téléphones l'ignorent : voir plus bas) |

7. **Home** revient à l'accueil. La liaison reste ouverte ; rouvrir la tuile
   reprend tout de suite.

Note pour chaque étape ce que tu vois si ça rate, et récupère le journal (ci-dessous).

## Au prochain démarrage

Linux ne garde rien : au redémarrage, l'iPod a oublié l'association, le
téléphone non. Deux façons de faire :

- **Avec `NANOPEN_PHONE`** (conseillé). Mets l'adresse notée à l'étape 4 dans
  `linux/.env`, puis `make && make copy` :

  ```
  NANOPEN_PHONE=12:34:56:78:9A:BC
  ```

  La tuile appelle alors directement ce téléphone, sans le rendre visible ni
  qu'il le soit. Comme l'iPod a perdu la clé, le téléphone redemande
  d'**accepter l'association** une fois par démarrage de l'iPod.
- **Sans.** La tuile rend l'iPod visible à chaque fois. Sur le téléphone,
  « Oublier l'appareil » iPod nano puis réassocier.

## Les écrans

| Écran | Sens | Quoi faire |
|---|---|---|
| Bluetooth... | le Bluetooth s'allume (une minute au plus) | attendre |
| Pas de Bluetooth | `bt on` a échoué, ou `btmedia` s'est arrêté | tuile Test BT |
| Associe ton téléphone | aucun téléphone connu, l'iPod est visible | étape 3 |
| Association... | l'iPod demande l'association au téléphone | accepter sur le téléphone |
| Connexion... | ouverture de la liaison AVRCP | attendre ; Bluetooth du téléphone allumé, à portée |
| Pas de liaison | l'étape a échoué ; la raison de bluetoothd est affichée | nouvel essai seul toutes les 15 s |
| Rien en cours | relié, le téléphone ne joue rien | lancer une musique, ou le bouton lecture |
| titre, artiste, barre | relié | — |

## Dépannage

Ce que dit `btmedia` est dans `/tmp/btmedia.log`. Tuile **Shell** :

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
| Volume +/− sans effet | normal sur beaucoup de téléphones (voir limites) |

## Ce qui reste à vérifier

Le code a été testé contre un faux bluetoothd (mêmes appels D-Bus, mêmes
signaux) et compile pour l'iPod. Sur le vrai matériel, deux inconnues :

1. **Un téléphone accepte-t-il une liaison AVRCP sans liaison audio ?** La
   pile Bluetooth d'Android semble prévoir ce cas (liaison « télécommande
   seule »), mais aucun essai ici. Si le téléphone refuse, le plan B est de déclarer
   l'iPod comme récepteur audio sans jamais lire le son ; c'est plus lourd et
   le téléphone enverrait alors son audio vers l'iPod, à éviter tant que
   possible.
2. **Les touches de volume.** AVRCP les envoie (`VOLUME UP/DOWN`), beaucoup
   de téléphones ne les appliquent qu'à une liaison audio.

## Limites

- Android visé. Un iPhone est une cible AVRCP lui aussi : **pas essayé**.
- Pas de pochette : elle passe par OBEX (AVRCP 1.6), non compilé
  (`--disable-obex`), et coûterait de la mémoire.
- Pas de liste de lecture ni de recherche (navigation AVRCP) : seulement le
  morceau en cours.
- Un seul téléphone à la fois. La tuile Mobile et la tuile Musique utilisent
  le même agent d'association : une seule des deux ouverte à la fois.
- Pendant que l'iPod est visible (écran « Associe ton téléphone »),
  n'importe quel appareil proche peut s'associer sans code, comme avec la
  tuile Mobile. Rien n'est exécuté de ce qu'il envoie.
