# La télécommande

> Les noms de tuiles cités ici sont ceux de l'iPod compilé en français
> (`NANOPEN_LANG=fr` dans `linux/.env`). En anglais, la langue par défaut :
> Réglages = Settings, Musique = Music, Télécom. = Remote,
> Outils = Tools, Lien PC = PC link.

Des boutons sur l'iPod qui lancent des commandes sur un PC sous Linux, en
Bluetooth. Essayée sur le vrai iPod le 8 décembre 2026.

<p>
  <img src="img/remote-waiting.png" width="240" alt="L'écran d'attente de la télécommande">
  <img src="img/remote.png" width="240" alt="Les boutons envoyés par le PC">
</p>

| Côté | Fichier | Rôle |
|---|---|---|
| iPod | `perso/apps/remote.c` (tuile **Télécom.**, **Remote** en anglais) | affiche les boutons qu'on lui envoie, dit lequel a été touché |
| PC | `perso/pc/remote.py` | tient la liste des boutons et lance les commandes |

**La liste des boutons est sur le PC.** Ajouter, renommer ou retirer un bouton
ne demande ni de recompiler ni de recopier quoi que ce soit sur l'iPod.

## Utilisation

1. Sur le PC, dans un terminal de ta session graphique, à la racine du dépôt :

   ```sh
   python3 perso/pc/remote.py
   ```

   Laisse-le tourner. Il appelle l'iPod toutes les 3 secondes.

2. Sur l'iPod : tuile Linux, puis **Télécom.** dans la liste de l'accueil Le Bluetooth s'allume s'il
   est éteint (une minute au plus la première fois), puis l'écran attend le PC.
   Les boutons apparaissent en moins de dix secondes.

3. Touche un bouton. La ligne du bas dit ce qui s'est passé :

   | Ligne du bas | Sens |
   |---|---|
   | `Nom : envoyé` | le message est parti |
   | `Nom: started on the PC` | le PC a démarré la commande |
   | `Nom: failed on the PC (code N)` | la commande s'est terminée en erreur |
   | `Nom: unknown to the PC` | ce nom n'est pas dans la liste du PC |

   Les trois dernières lignes viennent du PC (`remote.py`), en anglais.
   | `Nom : pas de PC, rien envoyé` | le canal est fermé |

Les boutons sont une liste verticale : touche une ligne, ou descends avec
Volume − et envoie avec Lecture/pause. Au-delà de cinq, la liste défile au doigt. **Home** revient à l'accueil ; le PC se remet alors à appeler, et
les boutons reviennent dès que tu rouvres l'app.

Si l'écran d'attente de l'iPod affiche une adresse autre que
`20:78:A0:0A:AA:AA`, donne-la au script :
`python3 perso/pc/remote.py XX:XX:XX:XX:XX:XX`.

## Ajouter un bouton

Dans `perso/pc/remote.py`, une ligne de plus dans `COMMANDS`, puis
relance le script :

```python
COMMANDS = {
    "Open Firefox": ["firefox"],
    "Volume +": ["wpctl", "set-volume", "-l", "1.0", "@DEFAULT_AUDIO_SINK@", "5%+"],
    "Volume -": ["wpctl", "set-volume", "@DEFAULT_AUDIO_SINK@", "5%-"],
    "Mute": ["wpctl", "set-mute", "@DEFAULT_AUDIO_SINK@", "toggle"],
    "Lock": ["loginctl", "lock-session"],
    "Mes notes": ["xdg-open", "/home/moi/notes.txt"],          # un bouton de plus
}
```

- La clé est le texte du bouton ; l'ordre du dictionnaire est l'ordre à
  l'écran, du haut vers le bas, **24 boutons au plus**.
- La valeur est la commande, **un mot par élément** de la liste. Elle n'est
  pas passée à un shell : pour un `|`, un `&&` ou une redirection, écris
  `["sh", "-c", "commande1 && commande2"]`.
- Un nom s'affiche en grand sur une ligne jusqu'à 12 caractères, sur deux
  lignes s'il contient un espace, en petit au-delà. 47 octets au plus.
- Les lettres accentuées affichables sont celles de
  [APPS.md](APPS.md#4-lécran) ; les autres deviennent `?`.

## Le protocole

L'iPod attend sur le PSM `0x1003` et le PC ouvre le canal
([BLUETOOTH.md](BLUETOOTH.md#5-parler-à-un-pc--un-canal-l2cap)). Un message
est une ligne de texte en UTF-8, sans fin de ligne.

| Sens | Message | Sens du message |
|---|---|---|
| PC → iPod | `buttons` | oublie les boutons affichés |
| PC → iPod | `button NOM` | un bouton de plus, dans cet ordre |
| PC → iPod | `status TEXTE` | une ligne pour le bas de l'écran |
| iPod → PC | `press NOM` | ce bouton a été touché |

À chaque connexion le PC envoie `buttons`, un `button` par entrée de
`COMMANDS`, puis un `status`. L'iPod n'a aucun état à garder.

Pour l'essayer à la main sans le script, depuis le PC, app ouverte sur l'iPod :

```sh
python3 perso/pc/btlink.py 20:78:A0:0A:AA:AA --psm 0x1003
```

puis tape `buttons`, `button Essai`, `status bonjour` : chaque ligne part
comme un message, et un appui sur le bouton affiche `press Essai`.

## Sécurité

- Le PC ne lance **que** les commandes de `COMMANDS`. Un `press` avec un nom
  absent de la liste est refusé et noté, d'où qu'il vienne.
- En revanche **rien ne prouve que l'appareil qui répond est ton iPod** : pas
  d'authentification, et une adresse commune à tous les iPod sous ce Linux
  ([BLUETOOTH.md](BLUETOOTH.md#7-appairage-et-sécurité)). Un appareil à portée
  qui prendrait cette adresse pourrait déclencher les boutons de la liste.
- Ne mets donc dans `COMMANDS` que des commandes sans danger. Pas
  d'extinction, pas de suppression de fichiers, rien qui dépense de l'argent.

## Dépannage

Le script du PC écrit chaque événement avec l'heure :

```
15:11:44 5 button(s); calling the iPod 20:78:A0:0A:AA:AA every 3 s (Ctrl+C to stop)
15:11:44 the iPod answers, but its Remote app is not open
15:12:10 iPod connected: buttons sent
15:12:31 button: Open Firefox -> firefox
```

| Ce que dit le PC | Quoi faire |
|---|---|
| `no iPod in reach with Bluetooth on` | ouvre la tuile Télécom. sur l'iPod (elle allume le Bluetooth) ; rapproche l'iPod. Sans le correctif de la puce, la radio est muette : [README](../../README.fr.md#le-correctif-de-la-puce-bluetooth-une-seule-fois). |
| `the iPod answers, but its Remote app is not open` | normal tant que l'app est fermée ; ouvre-la. |
| `failed: ... ended with code N` | la commande a démarré puis échoué. Lance-la à la main dans un terminal pour voir son message. |
| `failed: [Errno 2] No such file or directory` | le programme n'existe pas sous ce nom sur le PC. |
| une app graphique ne s'ouvre pas (« cannot open display ») | le script a été lancé hors de la session graphique (SSH, service). Lance-le depuis un terminal du bureau. |
| `unknown button, nothing started` | l'iPod affiche encore une ancienne liste : ferme et rouvre l'app. |

Sur l'iPod, « Pas de Bluetooth » à la place de l'écran d'attente : la mise en
route a échoué ; **Outils**, **Test BT** dit pourquoi.

## Limites

- Le PC doit être sous Linux, avec le Bluetooth allumé.
- Le PC appelle l'iPod toutes les 3 secondes tant que l'app n'est pas ouverte.
- Les boutons Volume, Mute et Lock fournis supposent PipeWire (`wpctl`)
  et systemd (`loginctl`) : c'est le cas d'Ubuntu avec GNOME.
- Une seule liaison à la fois : un second PC qui se connecte prend la place du
  premier.
