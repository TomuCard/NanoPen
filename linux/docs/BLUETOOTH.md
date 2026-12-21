# Le Bluetooth

> Les noms de tuiles cités ici sont ceux de l'iPod compilé en français
> (`NANOPEN_LANG=fr` dans `linux/.env`). En anglais, la langue par défaut :
> Réglages = Settings, Musique = Music, Télécom. = Remote,
> Outils = Tools, Lien PC = PC link.

Comment le Bluetooth de l'iPod marche sous Linux, ce qu'une app peut en faire,
ce qui a été mesuré sur un vrai iPod (8 décembre 2026) et ce qui ne marche
pas. Pour écrire l'app elle-même : [APPS.md](APPS.md). L'exemple complet est
la télécommande : [TELECOMMANDE.md](TELECOMMANDE.md).

Sommaire : [en bref](#1-en-bref) · [les couches](#2-les-couches) ·
[la mise en route](#3-la-mise-en-route) · [la commande bt](#4-la-commande-bt) ·
[parler à un PC](#5-parler-à-un-pc--un-canal-l2cap) ·
[qui appelle qui](#6-qui-appelle-qui) ·
[appairage et sécurité](#7-appairage-et-sécurité) · [débits](#8-débits-mesurés) ·
[concevoir un protocole](#9-concevoir-son-protocole) ·
[limites](#10-limites) · [dépannage](#11-dépannage) ·
[sous le capot](#12-sous-le-capot)

## 1. En bref

- L'iPod et un **PC sous Linux** échangent des messages dans les deux sens par
  un **canal L2CAP** (Bluetooth classique). Côté iPod c'est un socket en C,
  côté PC un socket Python, sans rien installer et sans droits root.
- **L'iPod attend, le PC appelle.** Pas d'appairage à faire, pas de question
  posée.
- De l'iPod vers le PC c'est rapide (50 Ko/s), du PC vers l'iPod c'est lent
  (0,5 Ko/s).
- Il faut sur l'iPod le **correctif de la puce** (`bcm2076b1_patchram.hcd`),
  qu'on extrait de son propre iPod. Sans lui la radio n'émet ni ne reçoit.
- Pas de Bluetooth LE, pas de clavier ou souris Bluetooth, et un téléphone ne
  peut pas jouer le rôle du PC. Le port série Bluetooth (RFCOMM) sert à un
  téléphone : tuile Mobile (canal 1) et notifications ([NOTIFS.md](NOTIFS.md),
  canal 3).

## 2. Les couches

```
        iPod                                             PC (Linux)
 ┌───────────────────────┐                        ┌──────────────────────┐
 │ ton app (C)           │                        │ ton script (Python)  │
 │ perso/l2cap.h         │   messages L2CAP       │ socket AF_BLUETOOTH  │
 ├───────────────────────┤ ◀────────────────────▶ ├──────────────────────┤
 │ noyau : L2CAP, HCI    │                        │ noyau + BlueZ        │
 │ hci_uart + hci_bcm    │                        │                      │
 ├───────────────────────┤                        └──────────────────────┘
 │ nano7-bt.c (UART1)    │
 ├───────────────────────┤     radio 2,4 GHz
 │ puce BCM2076B1        │ ◀──────────────────▶
 └───────────────────────┘
   à côté : dbus-daemon, bluetoothd, bluealsa (BlueZ), lancés par « bt on »
```

- **La puce** est une Broadcom BCM2076B1, reliée au processeur par le port
  série UART1.
- **`kernel/arch/arm/mach-nano7/nano7-bt.c`** est le pilote de ce port série,
  écrit pour cet iPod : alimentation et reset de la puce, lecture et écriture
  des octets. Il présente le port au noyau, dont les pilotes standard
  (`hci_uart`, `hci_bcm`, `btbcm`) configurent la puce.
- **Le noyau** fournit ensuite le Bluetooth classique : HCI et L2CAP. C'est
  tout ce qui est compilé (`kernel/nano7.config` : `CONFIG_BT_BREDR` et
  `CONFIG_BT_RFCOMM`, sans `BT_LE`, `BT_HIDP` ni `BT_BNEP`).
- **BlueZ** (D-Bus 1.14.10, `bluetoothd` 5.79, bluez-alsa 4.3.1) tourne à côté.
  Il sert à la gestion : allumer l'adaptateur, chercher des appareils, appairer
  un casque. Une app qui ouvre un socket L2CAP ne lui parle pas, mais il doit
  tourner.

## 3. La mise en route

Le Bluetooth est **éteint à chaque démarrage** de Linux. Rien ne touche la puce
tant qu'on ne l'allume pas, par l'un de ces moyens :

- la tuile **Réglages**, interrupteur Bluetooth ;
- **Télécom.**, et **Test BT** et **Lien PC** (dans **Outils**), qui l'allument si besoin ;
- `bt on` dans un shell, ou `system("bt on")` dans une app.

Ce que fait `bt on` (`bt/bt`) :

1. décompresse les programmes BlueZ dans `/tmp/bt/bin` (7,6 Mo de mémoire
   vive, rendus par `bt off`) ;
2. cherche le correctif de la puce sur le disque de l'iPod :
   `iOS/bcm2076b1_patchram.hcd` ;
3. met la puce sous tension, la sort du reset, lui parle à 115 200 bauds puis
   750 000 ; le noyau lui envoie le correctif (31 103 octets, 4 secondes) ;
4. lance `dbus-daemon`, `bluetoothd` et `bluealsa`, et allume l'adaptateur.

Le tout prend moins d'une minute (pas chronométré plus finement ; les écrans
annoncent « 1 minute au plus »). `bt on` rend `0` quand c'est en marche. Le Bluetooth reste ensuite
allumé, même quand l'app qui l'a lancé se termine, jusqu'à `bt off`,
l'interrupteur de Réglages ou le retour au système de l'iPod.

**Le correctif** est le micrologiciel que le système d'origine de l'iPod
charge lui-même dans la puce. Sans lui la puce répond aux commandes mais une
recherche ne trouve rien et rien ne voit l'iPod. `perso/get-bt-patch.py` le
lit dans la mémoire de ton iPod et `perso/copy-to-ipod.sh` le copie à côté de
`linux.bin` : [README](../../README.fr.md#le-correctif-de-la-puce-bluetooth-une-seule-fois).

## 4. La commande bt

| Commande | Effet |
|---|---|
| `bt on` | tout allumer (voir ci-dessus) |
| `bt off` | tout éteindre, puce en reset, mémoire rendue |
| `bt status` | une ligne : `bt: off`, ou `bt: on, ...` |
| `bt scan [S]` | cherche les appareils visibles pendant `S` secondes (8) |
| `bt devices` | `ADRESSE\|nom\|paired\|connected`, un par ligne |
| `bt pair ADRESSE` | appaire un casque et s'y connecte (**pas essayé sur l'iPod**) |
| `bt connect ADRESSE`, `bt disconnect [ADRESSE]` | idem, pour un casque déjà appairé |

Deux outils de ce dépôt, pour le shell :

- `btping ADRESSE [N]` : `N` allers-retours vers n'importe quel appareil
  Bluetooth allumé, appairé ou non. Le test le plus court que la radio marche.
- `btlink -l` et `btlink ADRESSE` : des lignes de texte dans les deux sens
  (la tuile Lien PC, ci-dessous ; en face, `python3 perso/pc/btlink.py ADRESSE`
  sur le PC).

<img src="img/pc-link.png" width="240" alt="La tuile Lien PC en attente du PC">

## 5. Parler à un PC : un canal L2CAP

Un canal L2CAP ressemble à un socket TCP qui garderait les limites des
messages : ce qui part en un `send()` arrive en un `recv()`. Un message fait
au plus **672 octets** (`L2_MAX`). Le canal est identifié par un numéro, le
**PSM**, comme un port.

**Choisir un PSM** : impair, à partir de `0x1001`, et l'octet de poids fort
pair (`0x1001`, `0x1003`… `0x10ff`, puis `0x1201`…). En dessous de `0x1001`
Linux demande les droits root.

| PSM | Utilisé par |
|---|---|
| `0x1001` | `btlink` (tuile Lien PC) |
| `0x1003` | la télécommande |
| `0x1005` et suivants | libres |

### Côté iPod : `perso/l2cap.h`

| Fonction | Rôle |
|---|---|
| `l2_listen(psm)` | un socket qui attend sur ce PSM ; `accept()` rend ensuite chaque canal ouvert. `-1` et `errno` si le Bluetooth est éteint. |
| `l2_connectable()` | l'iPod répond à qui appelle son adresse. À faire une fois après `l2_listen()` ; reste vrai jusqu'à `bt off`. `0` si ça a marché. |
| `l2_connect("XX:XX:XX:XX:XX:XX", psm)` | ouvre un canal vers un appareil ; `-1` et `errno` |
| `l2_peer(fd, texte)` | l'adresse de l'autre bout d'un canal ouvert (18 octets) |
| `l2_own_addr(texte)` | l'adresse Bluetooth de cet iPod (18 octets) ; `0` ou `-1` |

Sur un canal ouvert, ce sont les appels habituels : `send()`, `recv()`,
`poll()`, `close()`. `recv()` rend `0` quand l'autre côté a fermé.

Un outil minimal, qui renvoie ce qu'il reçoit (à poser dans
`perso/tools/btecho.c` ; il compile tel quel, mais seul `btlink.c`, plus
complet, a tourné sur l'iPod) :

```c
// SPDX-License-Identifier: GPL-2.0
#include "l2cap.h"

int main(void)
{
	char peer[18], m[L2_MAX];
	int s = l2_listen(0x1005);
	ssize_t n;

	if (s < 0) {
		perror("btecho: l2_listen (\"bt on\" first?)");
		return 1;
	}
	l2_connectable();
	for (;;) {
		int c = accept(s, NULL, NULL);

		if (c < 0)
			continue;
		l2_peer(c, peer);
		fprintf(stderr, "btecho: channel open from %s\n", peer);
		while ((n = recv(c, m, sizeof(m), 0)) > 0)
			send(c, m, n, MSG_NOSIGNAL);
		close(c);
	}
}
```

Dans une **app avec écran**, le socket d'attente et le canal ouvert vont dans
le même `poll()` que le tactile et les boutons : voir la boucle de
`perso/apps/remote.c`, qui tient en une page.

### Côté PC : Python

Le module `socket` de Python 3 sait ouvrir un canal L2CAP sous Linux. Rien à
installer, pas de `sudo` :

```python
import socket

c = socket.socket(socket.AF_BLUETOOTH, socket.SOCK_SEQPACKET, socket.BTPROTO_L2CAP)
c.connect(("20:78:A0:0A:AA:AA", 0x1005))    # l'adresse de l'iPod, le PSM
c.send("bonjour".encode())
print(c.recv(672).decode())
c.close()
```

`perso/pc/btlink.py` et `perso/pc/remote.py` sont les versions complètes
(reconnexion, erreurs, lecture du clavier sans blocage).

**L'adresse de l'iPod** : avec le correctif, c'est `20:78:A0:0A:AA:AA`. Les
écrans d'attente de Lien PC et de Télécom. l'affichent, et `l2_own_addr()` la
donne à une app.

## 6. Qui appelle qui

**L'iPod attend (`l2_listen` + `l2_connectable`), le PC ouvre le canal.** C'est
le seul sens qui marche sans rien régler.

Dans l'autre sens (l'iPod qui appelle le PC), le PC refuse la connexion
(« Connection refused ») sauf s'il est visible à ce moment-là, par exemple
fenêtre des réglages Bluetooth ouverte : son BlueZ n'accepte que les appareils
qu'il connaît. Déclarer l'iPod de confiance sur le PC (`bluetoothctl trust`)
devrait lever ce refus ; **pas essayé**.

Conséquence pour une app : le PC fait la boucle « appeler, réessayer dans 3
secondes ». `remote.py` montre comment distinguer les deux échecs :

| Erreur côté PC | Sens |
|---|---|
| « Host is down » (`EHOSTDOWN`), après quelques secondes | pas d'iPod à portée avec le Bluetooth allumé, ou aucune app n'a encore appelé `l2_connectable()` |
| « Connection refused » (`ECONNREFUSED`), tout de suite | l'iPod répond, mais aucun programme n'attend sur ce PSM |

L'iPod est joignable par son adresse mais **n'est pas visible** dans une
recherche : il n'apparaît pas dans la liste des appareils du PC ou d'un
téléphone.

## 7. Appairage et sécurité

- Les deux appareils s'appairent tout seuls à l'ouverture du canal (« Just
  Works »), sans question ni code. La liaison est chiffrée.
- Aucune clé n'est gardée : ni sur le PC (l'iPod n'apparaît pas dans ses
  appareils), ni sur l'iPod (tout est en mémoire vive).
- **Rien n'authentifie l'autre bout.** N'importe quel appareil à portée qui
  connaît l'adresse peut ouvrir un canal vers l'iPod pendant qu'il attend.
- **Tous les iPod ont la même adresse** sous ce Linux : `20:78:A0:0A:AA:AA`
  est la valeur par défaut du correctif. Deux iPod ainsi équipés à portée l'un
  de l'autre se gênent, et un appareil peut se faire passer pour l'iPod.

À en tirer pour une app : le PC ne doit exécuter que ce qu'il a lui-même
décidé de permettre (la télécommande n'accepte que les noms de sa propre
liste), et rien de confidentiel ne doit dépendre de « c'est forcément mon
iPod ».

## 8. Débits mesurés

Sur un vrai iPod, un canal L2CAP, le PC à côté :

| Sens | Mesure | Débit |
|---|---|---|
| iPod → PC | 120 000 octets en 2,35 s | **49,6 Ko/s** |
| PC → iPod | 24 000 octets en 47,5 s | **0,5 Ko/s** |

Rien n'a été perdu dans aucun sens. `btping` vers le PC : 6 réponses sur 6, de
151 à 190 ms l'aller-retour (mesuré avant l'envoi rapide).

Pourquoi cette différence : les octets à **envoyer** partent par DMA, par
blocs d'un kilo-octet. Les octets **reçus**, eux, sont lus par le processeur
une fois toutes les 10 ms, dans un tampon de 16 octets ; quand il est plein,
la puce attend. La réception par DMA réglerait ça, elle n'est pas faite.

Non mesuré : la portée, la consommation, et le temps qu'il faut pour
remarquer qu'une liaison est tombée sans avoir été fermée.

## 9. Concevoir son protocole

Ce qui a bien marché pour la télécommande :

- **Une ligne de texte par message**, un mot-clé puis des arguments
  (`press Volume +`). Lisible dans un journal, facile à tester à la main avec
  `btlink`.
- **Des messages courts vers l'iPod.** À 0,5 Ko/s, une liste de dix boutons
  passe en une demi-seconde ; une image de 100 Ko mettrait plus de trois
  minutes. Les gros volumes vont de l'iPod vers le PC, pas l'inverse.
- **L'état et la configuration sur le PC.** L'iPod ne garde rien d'un
  démarrage à l'autre et changer son programme demande de recopier
  `linux.bin`. La télécommande reçoit donc sa liste de boutons du PC à chaque
  connexion : un nouveau bouton ne demande qu'une ligne dans un script Python.
- **Tout renvoyer à chaque connexion.** Le canal peut tomber (iPod éloigné,
  app fermée) ; le PC rappelle et renvoie tout l'état, sans supposer que l'iPod
  se souvient.
- **Un accusé de réception à l'écran.** L'iPod affiche « envoyé » quand
  `send()` a réussi, puis ce que le PC répond (« lancé sur le PC »). Sans PC,
  il le dit.
- **Une porte de test.** Dans l'émulateur aucun PC ne peut se connecter :
  prévois une entrée qui injecte des messages comme s'ils venaient du canal
  ([APPS.md](APPS.md#12-écrire-un-test)).

## 10. Limites

| Limite | Détail |
|---|---|
| Le correctif est obligatoire | sans `bcm2076b1_patchram.hcd` sur l'iPod, la radio est muette. Le fichier appartient à Broadcom et Apple : chacun l'extrait de son iPod, il n'est pas dans le dépôt. |
| Bluetooth classique seulement | pas de Bluetooth LE (donc pas de capteurs, montres, balises), pas de HID (clavier, souris, manette), pas de réseau. Ces options existent dans le noyau Linux mais ne sont pas compilées, et **aucune n'a été essayée** sur cet iPod. |
| L'autre bout est un PC sous Linux | le L2CAP n'est offert par le module `socket` de Python que sous Linux. Les téléphones ne donnent pas le L2CAP classique à leurs applications. |
| L'iPod attend, le PC appelle | l'inverse est refusé par le PC ([§6](#6-qui-appelle-qui)). |
| Réception lente | 0,5 Ko/s du PC vers l'iPod ([§8](#8-débits-mesurés)). |
| Pas d'authentification | et une adresse commune à tous les iPod ([§7](#7-appairage-et-sécurité)). |
| Éteint à chaque démarrage | la mise en route prend jusqu'à une minute et 7,6 Mo de mémoire. |
| Rien n'est gardé | ni appairage ni réglage ne survit au retour à l'iPod. |
| Pas testable de bout en bout dans l'émulateur | il n'a qu'une manette factice en face. |
| Casque et son : pas essayés | le code du projet d'origine est là (`bt pair`, la tuile Réglages, `bluealsa`), mais **rien n'a été essayé avec un vrai casque**. |
| Un seul iPod essayé | toutes les mesures viennent du même appareil. |

## 11. Dépannage

| Symptôme | Cause probable |
|---|---|
| Le PC dit « Host is down » | Bluetooth éteint sur l'iPod, iPod hors de portée, ou app pas encore ouverte depuis l'allumage (l'iPod ne répond aux appels qu'après un premier `l2_connectable()`). |
| Le PC dit « Connection refused » | l'iPod répond mais aucun programme n'attend sur ce PSM : app fermée, ou mauvais PSM. |
| `bt scan` ne trouve rien, alors que des appareils sont visibles à côté | le correctif n'est pas sur l'iPod. Le journal du noyau dit alors « build 0000 » au lieu de « build 0122 ». |
| `bt on` finit par « bluetoothd found no controller » | la puce n'a pas reçu ses commandes. Vu avec un ancien `linux.bin` (mauvais numéro de requête DMA) ; essaie `make perso PERSO_ARGS=nano7_bt.tx_dma=0`, qui envoie sans DMA. |
| `l2_listen()` échoue avec « Address already in use » | un autre programme attend déjà sur ce PSM (un `btlink -l` resté en route : `killall btlink`). |

Pour voir ce que le noyau dit de la puce :

```sh
dmesg | grep -i -E 'bluetooth|hci0|nano7-bt'
```

sur l'iPod (Outils, Shell, ou depuis le PC avec
`python3 perso/pc/ipod.py sh "dmesg | grep -i hci0"`).

## 12. Sous le capot

Le détail est dans l'en-tête de `kernel/arch/arm/mach-nano7/nano7-bt.c` et dans
[bt/README.md](../../bt/README.md) (en anglais). L'essentiel :

- **Rien ne tourne par interruption.** Le pilote regarde le port série à
  chaque battement du noyau (10 ms), seulement quand le Bluetooth est allumé.
- **Envoi par DMA** : moteur DMA 1, canal 4, **requête n° 8**. Ce numéro a été
  trouvé sur le vrai iPod en essayant chaque valeur à la main avec `devmem` ;
  les notes de l'émulateur disaient 4, et avec 4 aucun transfert ne
  finissait. `nano7_bt.tx_dma=0` sur la ligne de commande du noyau (ou dans
  `/sys/module/nano7_bt/parameters/tx_dma`, Bluetooth éteint) revient à
  l'envoi par le processeur, 16 octets par battement.
- **Réception** : par le processeur, avec contrôle de flux matériel (RTS/CTS)
  pour que la puce n'écrase pas le tampon de 16 octets.
- **Alimentation** : deux registres du circuit d'alimentation (PMU), puis le
  reset. « Éteindre » remet seulement la puce en reset.
- **Pour activer une option du noyau** (par exemple `CONFIG_BT_RFCOMM=y`),
  ajoute-la à `perso/perso.config` et refais `make perso`. C'est du terrain
  inexploré : note ce que tu trouves dans `bt/README.md`.
