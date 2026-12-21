#!/usr/bin/env python3
# SPDX-License-Identifier: MIT
"""The computer's side of the iPod's Telecommande app
(perso/apps/telecommande.c): the buttons the iPod shows, and what each one
starts on this computer. Linux, Python 3, nothing to install, no root.

  python3 perso/pc/telecommande.py [ADDRESS]

ADDRESS is the iPod's Bluetooth address, as the app shows it while it waits;
without it, the one an iPod has under Linux with its chip patch. Leave it
running: it calls the iPod every few seconds until the app is open there,
sends it the buttons, then runs a button's command each time the iPod says
it was touched. When the app is closed it goes back to calling.

A new button: one more line in COMMANDS, then start this again. Nothing
changes on the iPod. A name is shown on one line up to 12 characters, on
two when it has a space; the iPod draws a few accented letters only.

Only what is in COMMANDS can be started: a name that is not there is
refused, whatever sends it. The link is encrypted, and nothing proves that
the device at ADDRESS is the iPod.
"""
import errno
import os
import select
import socket
import subprocess
import sys
import time
from datetime import datetime

# Button on the iPod -> command started on this computer. The order is the
# order of the buttons, top to bottom.
COMMANDS = {
    "Ouvrir Firefox": ["firefox"],
    "Volume +": ["wpctl", "set-volume", "-l", "1.0", "@DEFAULT_AUDIO_SINK@", "5%+"],
    "Volume -": ["wpctl", "set-volume", "@DEFAULT_AUDIO_SINK@", "5%-"],
    "Muet": ["wpctl", "set-mute", "@DEFAULT_AUDIO_SINK@", "toggle"],
    "Verrouiller": ["loginctl", "lock-session"],
}

IPOD = "20:78:A0:0A:AA:AA"      # every iPod under Linux with the chip patch
PSM = 0x1003
RETRY_S = 3


def log(text):
    print("%s %s" % (datetime.now().strftime("%H:%M:%S"), text), flush=True)


def session_env():
    """The commands' environment. Started outside the graphical session (an
    editor, SSH, a service) this may lack WAYLAND_DISPLAY, and a program
    with a window then fails with "cannot open display": take the session's
    socket when it is there."""
    env = dict(os.environ)
    runtime = env.setdefault("XDG_RUNTIME_DIR", "/run/user/%d" % os.getuid())
    if "WAYLAND_DISPLAY" not in env and os.path.exists(os.path.join(runtime, "wayland-0")):
        env["WAYLAND_DISPLAY"] = "wayland-0"
    return env


def serve(c, commands, env):
    """One open channel, until the iPod closes it."""
    def say(text):
        c.send(text.encode()[:672])

    say("buttons")
    for name in commands:
        say("button " + name)
    plural = "s" if len(commands) > 1 else ""
    say("status %d bouton%s reçu%s du PC" % (len(commands), plural, plural))
    running = []
    while True:
        ready, _, _ = select.select([c], [], [], 0.5)
        for name, proc in running[:]:
            code = proc.poll()
            if code is None:
                continue
            running.remove((name, proc))
            if code:
                log("échec : %s s'est terminé avec le code %d" % (name, code))
                say("status %s : échec sur le PC (code %d)" % (name, code))
        if not ready:
            continue
        msg = c.recv(4096)
        if not msg:
            return
        text = msg.decode("utf-8", "replace")
        if not text.startswith("press "):
            log("message ignoré : %r" % text[:60])
            continue
        name = text[6:]
        if name not in commands:
            log("bouton inconnu, rien lancé : %r" % name[:60])
            say("status %s : inconnu du PC" % name[:40])
            continue
        log("bouton : %s -> %s" % (name, " ".join(commands[name])))
        try:
            running.append((name, subprocess.Popen(commands[name], start_new_session=True, env=env,
                                                   stdin=subprocess.DEVNULL, stdout=subprocess.DEVNULL,
                                                   stderr=subprocess.DEVNULL)))
            say("status %s : lancé sur le PC" % name)
        except OSError as e:
            log("échec : %s" % e)
            say("status %s : échec sur le PC" % name)


def main():
    if len(sys.argv) > 2 or (len(sys.argv) == 2 and sys.argv[1].startswith("-")):
        sys.exit(__doc__)
    addr = sys.argv[1] if len(sys.argv) == 2 else IPOD
    env = session_env()
    log("%d bouton(s) ; appel de l'iPod %s toutes les %d s (Ctrl+C pour arrêter)" %
        (len(COMMANDS), addr, RETRY_S))
    why = None
    while True:
        c = socket.socket(socket.AF_BLUETOOTH, socket.SOCK_SEQPACKET, socket.BTPROTO_L2CAP)
        try:
            c.connect((addr, PSM))
        except OSError as e:
            c.close()
            if e.errno != why:
                why = e.errno
                log("l'iPod répond, mais l'app Télécommande n'y est pas ouverte"
                    if why == errno.ECONNREFUSED else
                    "pas d'iPod à portée avec le Bluetooth en marche (%s)" % (e.strerror or e))
            time.sleep(RETRY_S)
            continue
        why = None
        log("iPod connecté : boutons envoyés")
        try:
            serve(c, COMMANDS, env)
        except OSError as e:
            log("liaison perdue : %s" % (e.strerror or e))
        c.close()
        log("iPod déconnecté")
        time.sleep(1)


if __name__ == "__main__":
    try:
        main()
    except KeyboardInterrupt:
        pass
