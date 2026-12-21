# NanoPen

**An iPod nano 7th generation (2012 / 2015) that starts Linux by itself,
with Bluetooth on: a home screen, a remote for your phone's music, your
phone's notifications, buttons that run commands on your computer, and a
shell.**

<p align="center">
  <img src="linux/docs/img/screens-en.png" width="960" alt="The home screen, a notification banner, the notification list and the music remote">
</p>

Nothing here replaces the iPod's own software. NanoPen relies on the
Auto-Boot of [NanoApps](https://github.com/nfzerox/NanoApps), which runs
**before** the iPod's home screen and is skipped by holding a button. Linux
runs entirely in RAM: it never writes to the iPod's disk, and the iPod's
own software is one button press away. *(French version:
[README.fr.md](README.fr.md).)*

> NanoPen is a hobby project, not affiliated with Apple. Everything here
> was tried on real iPods, but it is experimental software that boots on
> hardware it was not made for: use it at your own risk.

**Contents:**
[what is in this repository](#what-is-in-this-repository) ·
[status](#status) ·
[what you need](#0-what-you-need) ·
[1. NanoApps](#1-nanoapps-on-the-ipod) ·
[2. Build and copy Linux](#2-build-and-copy-linux) ·
[3. Start Linux at power-on](#3-start-linux-at-power-on) ·
[4. Using it](#4-using-it) ·
[5. Phone notifications](#5-your-phones-notifications) ·
[6. Keep the pairing](#6-keep-the-bluetooth-pairing-across-restarts) ·
[7. Computer tools](#7-tools-for-the-computer) ·
[8. Languages](#8-languages) ·
[9. Write an app](#9-write-your-own-app) ·
[troubleshooting](#troubleshooting) ·
[undo](#undo-everything) ·
[limits](#limits) ·
[credits](#credits-and-licences)

## What is in this repository

| Folder | Comes from | What it holds |
|---|---|---|
| [`nanoapps/`](nanoapps/) | [NanoApps](https://github.com/nfzerox/NanoApps) (nfzerox, MIT), commit `e81e150` | the `./start` installer, the resident, the SDK, the firmware tool, and **two apps**: *iOS* (which starts Linux, also at power-on) and the *Linux* tile |
| [`linux/`](linux/) | [OSoniPodNano-perso](https://github.com/TomuCard/OSoniPodNano-perso), commit `da44d7a` (itself from Shimku's OSoniPodNano) | the kernel and its drivers, BusyBox, Bluetooth (BlueZ), the home screen and its apps |
| [`android/`](android/) | new | **NanoPen Notifs**, the Android app that sends the phone's notifications to the iPod |

What was left out: the 50 other NanoApps apps, their data, the ported iOS
games; on the Linux side, Android, Sailfish, Chat (the language models),
the local music player, Story, Paint, the release kits and the test
suites. The two original repositories remain the reference for all of it.

## Status

| Part | Status |
|---|---|
| Linux, the home screen and Bluetooth | ✅ on a real iPod (December 2026) |
| Linux started at power-on (Auto-Boot) | ✅ on a real iPod |
| Bluetooth on at start-up, without sound | ✅ on a real iPod |
| Music remote for a phone (AVRCP and HID keys) | ✅ with an Android phone, 21 December 2026 |
| Phone notifications on the iPod (Android app) | ✅ with an Android phone, 21 December 2026 |
| Pairing kept across restarts, the iPod calls the phone at start | ✅ on a real iPod with an Android phone |
| Remote: buttons on the iPod that run commands on a Linux PC | ✅ on a real iPod (8 December 2026) |
| English and French screens | ✅ both build; French used on a real iPod, English checked in screenshots on the PC |
| Bluetooth serial port for a phone terminal app (Mobile tile) | 🔧 written, **not tried yet** |
| Sound to Bluetooth headphones | 🔧 written, **not tried yet** |

## 0. What you need

- An **iPod nano 7th generation** (the 2012 model or the mid-2015 one).
- A **computer running Linux** (everything was tried on Ubuntu), with
  Bluetooth if you want the computer tools.
- The iPod's cable.
- To build Linux:

  ```sh
  sudo apt install git make gcc gcc-arm-none-eabi curl xz-utils bc cpio python3 \
      flex bison pkg-config ninja-build meson autoconf automake libtool \
      libglib2.0-dev-bin sg3-utils python3-serial
  ```

  `./start` (NanoApps) installs what it needs itself.
- For the notifications: an **Android phone** (Android 8.0 or newer), and
  Java 17 with the Android SDK to build the app ([section 5](#5-your-phones-notifications)).
  An iPhone cannot be used: iOS does not let apps read other apps'
  notifications or use classic Bluetooth serial ports.

## 1. NanoApps on the iPod

```sh
git clone https://github.com/TomuCard/NanoPen.git
cd NanoPen/nanoapps
./start
```

Choose **Install all apps**. The first time, `./start` builds the NanoApps
firmware and tells you how to install it with Finder or iTunes
(Option/Shift + "Check for Update"), then installs the resident and the two
apps. The iPod restarts with two new icons on its home screen: **iOS** and
**Linux**.

If NanoApps is already on the iPod, `./start install ios linux` is enough:
NanoPen's iOS app replaces the NanoApps one (same identifier, `hb.ios`).

## 2. Build and copy Linux

```sh
cd NanoPen/linux
make                      # -> build/linux.bin (about 7 minutes the first time, plus downloads)
```

The sources (Linux 6.18, BusyBox, musl, BlueZ, D-Bus...) are downloaded at
fixed versions and checked against their SHA-256 at build time; none of
them is kept in this repository. A rebuild after a change takes a few
seconds.

### Your settings: `.env`

The iPod's Bluetooth name, its pairing code, the screen's language, your
phone... are in `linux/.env`, made from the example:

```sh
cd NanoPen/linux
cp .env.example .env      # then edit .env
make                      # the values go into linux.bin
```

| Setting | Default | What it does |
|---|---|---|
| `NANOPEN_LANG` | `en` | the language of the iPod's screen: `en` or `fr`, or one you add ([section 8](#8-languages)) |
| `NANOPEN_BT_NAME` | `iPod nano` | the name phones and computers see (32 characters at most, no apostrophe) |
| `NANOPEN_BT_PIN` | `0000` | the code given to a device that asks for one when pairing, 4 to 16 digits (most phones do not ask) |
| `NANOPEN_BT_VISIBLE` | `180` | seconds the iPod stays visible when the Music or Mobile tile opens (0: as long as it is open) |
| `NANOPEN_PHONE` | empty | your phone's Bluetooth address, like `12:34:56:78:9A:BC`: the Music tile calls it directly, and the iPod calls it at start for the notifications. Empty: the Music tile makes the iPod visible, and the iPod calls every paired phone |
| `NANOPEN_NOTIFS` | `1` | `1`: the iPod waits for the phone's notifications as soon as Bluetooth is on; `0`: it does not |

Without `.env`, the defaults are used. `make` refuses a wrong value and
says which one. `.env` stays out of git (`.gitignore`). On the iPod, the
values are in `/etc/nanopen.env`. You can also give one on the command
line, for one build: `make NANOPEN_LANG=fr`.

### The Bluetooth chip's patch (once)

Without it, the Bluetooth chip turns on but its radio neither sends nor
receives. It is read from the memory of **your own** iPod, without writing
anything to it:

```sh
python3 perso/get-bt-patch.py   # the iPod on its cable, on its own home screen (not Linux)
                                # -> build/bcm2076b1_patchram.hcd, then BT_PATCH_OK
```

It asks for your sudo password (`sg_raw` needs it). The file belongs to
Broadcom and Apple: it stays on your computer and your iPod, and
`.gitignore` keeps it out of the repository.

### Copy to the iPod

```sh
cd NanoPen/nanoapps && ./start remount     # mounts the iPod at /mnt/nanoapps-ipod
cd NanoPen/linux    && make copy           # linux.bin + the patch, read back and checked
cd NanoPen/nanoapps && ./start eject
```

`make copy` must end with `PERSO_COPY_OK`. The iPod's `iOS/` folder then
holds `linux.bin` and `bcm2076b1_patchram.hcd` (and
`nanopen-bt-keys.tar`, once you [keep the pairing](#6-keep-the-bluetooth-pairing-across-restarts)).
A file of the same name that was already there and differs is saved first
in `~/nano7-tests/ipod-originals/`.

### Try it by hand

On the iPod: the **Linux** icon → the Linux home screen. Bluetooth starts
by itself in the background (under a minute), **without sound**. Open
**Tools**, **Test BT**: it must say `=> WORKING` and find devices nearby.

- **Home held 1 second** closes the open app and goes back to the Linux
  home screen.
- **Power** (the top button) **held 2 seconds** restarts the iPod into its
  own software.
- **Power** pressed briefly turns the screen off; Power or Home turns it
  back on. Left untouched for 3 minutes, it turns off by itself.

**Only set up the automatic start once all of this works**: an automatic
start that crashes is an iPod that restarts in a loop (with a way out, see
below).

## 3. Start Linux at power-on

On the iPod's disk (mounted with `./start remount`):

```sh
printf 'linux.bin\n' > /mnt/nanoapps-ipod/iOS/.autoboot
```

Advised at first, in `iOS/settings.cfg`:

```
v=0
b=1
w=0
```

`b=1`: holding a button at start-up **turns the Auto-Boot off** (it deletes
`.autoboot`) instead of skipping it just once.

Eject (`./start eject`), turn the iPod off, and turn it on **without
touching any button**: it goes from the Apple logo to Linux.

### Getting back to the iPod's own software

**Read this before you turn the automatic start on.**

"Power held 2 seconds" in Linux **restarts** the iPod... which starts Linux
again. To get the iPod's own software:

> Hold Power 2 s in Linux, then **hold Volume +** while the iPod restarts,
> until its home screen shows.

Volume − or Home work too. It is the same way out if Linux crashes in a
loop (the kernel restarts the iPod 10 seconds after a fatal error).

## 4. Using it

### The buttons

The iPod is held upright, the Home button below the screen.

| Button | In Linux |
|---|---|
| Home | back (in every app) |
| Home, held 1 s | closes the open app, whatever it does |
| Power | turns the screen off; Power or Home turns it back on (done by the kernel) |
| Power, held 2 s | restarts the iPod into its own software (done by the kernel) |
| Volume + / − | on the home screen: moves the highlight; in Music: the phone's volume |
| Play/pause | opens the highlighted line; in Music: play/pause |
| a tap | opens a line; dragging up or down scrolls a list |

The screen also turns off by itself after **3 minutes** without a touch or a
button. While it is off, the backlight is off, nothing is sent to the panel
and the touch screen is not read; the apps keep running, Bluetooth stays
connected, and Play/pause and Volume still work (Music keeps driving the
phone). The Power or Home press that turns it back on goes no further: it
does not close the app. In the Shell, a tap on the text hides or shows the
keyboard. To change the delay until the next start:
`echo 600 > /sys/module/nano7_sleep/parameters/idle_secs` (in seconds, `0`:
never).

### The home screen

At the top: the time (the iPod's clock), the free memory, and **BT**: grey
when Bluetooth is off, white when it is on, green when a device is linked.

| Line | What it does |
|---|---|
| **Settings** | the USB console (for the [computer tools](#7-tools-for-the-computer)), Bluetooth on/off, Headphones, a search for nearby devices, pairing and unpairing |
| **Music** | a remote for the music your phone plays: title, artist, progress; play/pause, next, previous by touch or with the iPod's buttons, Volume +/− for the phone's volume. The sound stays on the phone |
| **Notifs** | your phone's last 20 notifications ([section 5](#5-your-phones-notifications)); a new one also shows for 5 seconds as a banner at the top of any screen |
| **Remote** | buttons sent by your computer, which run commands on it ([section 7](#7-tools-for-the-computer)) |
| **Tools** | **Shell** (a terminal with an on-screen keyboard), **Test BT** (Bluetooth start-up check), **PC link** (lines of text with a Linux computer), **Mobile** (a Bluetooth serial port for a phone terminal app) |

### Music

The first time: open **Music** on the iPod (it becomes visible for 3
minutes), then on the phone: Settings, Bluetooth, pair a new device,
**iPod nano**. The iPod shows the phone's address at the top once linked:
put it in `NANOPEN_PHONE` in `.env` if you like. Then start some music on
the phone. Play/pause, next, previous and the volume go through Bluetooth
HID keys (Android ignores most AVRCP commands): if a line "For pause, next
and volume..." shows under the buttons, on the phone tap Bluetooth,
iPod nano, **Connect**.

Details, screens and troubleshooting (in French):
[linux/docs/MUSIQUE.md](linux/docs/MUSIQUE.md).

### Mobile: text with a phone (not tried yet)

**Tools**, **Mobile**: the iPod becomes visible for 3 minutes and opens a
**Bluetooth serial port** (RFCOMM, SPP profile), which Bluetooth terminal
apps use (on Android, for instance "Serial Bluetooth Terminal"). Pair
"iPod nano" (code `0000` if asked), connect from the app: what the phone
sends shows on the iPod, and a line typed on the iPod goes to the phone.
While the tile is open, **any device nearby can pair without a code**:
close it when you are done. Nothing the phone sends is run, it is only
shown.

### Sound to headphones (not tried yet)

**Settings**, Bluetooth on: the **Headphones** line unpacks the sound
programs (bluealsa) and starts them; a second tap stops them and gives the
memory back. In the Shell: `bt audio on`, `bt audio off`. To have it from
start-up: `make PERSO_ARGS=btaudio`.

| Bluetooth | Programs unpacked in RAM |
|---|---|
| off | none (the two archives stay inside `linux.bin`: 0.9 + 1.2 MB) |
| on, without sound (at start-up) | 3.8 MB: dbus-daemon, dbus-send, bluetoothd, btaddr, btserial |
| on, with sound | 7.6 MB: plus bluealsa, bluealsa-cli, btpcm |

## 5. Your phone's notifications

The Android app in [`android/`](android/), **NanoPen Notifs**, sends each
notification of the phone to the iPod over Bluetooth: a 5-second banner at
the top of the iPod's screen, over whatever app is open, and the last 20 in
**Notifs** (in RAM only). Media players' notifications are left out. The
app follows the phone's language (English or French).

### Build the app

You need Java 17 and the Android SDK (platform 34). Without Android
Studio and without sudo, in `~/Android` (about 1 GB):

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

Then, for each build:

```sh
cd NanoPen/android
export JAVA_HOME=~/Android/jdk-17 ANDROID_HOME=~/Android/Sdk
./gradlew test assembleDebug        # the tests, then the APK
```

The first time, `gradlew` downloads Gradle and the Android plugin (a few
minutes). The APK is `android/app/build/outputs/apk/debug/app-debug.apk`
(about 850 KB), signed with your computer's debug key: enough to install
it yourself, not to publish it.

### Install it on the phone

**With the USB cable and `adb` (advised).** Once, on the phone: Settings,
About phone, tap **Build number** 7 times (the developer options appear),
then Settings, System, Developer options, **USB debugging**. Plug the phone
in, accept "Allow USB debugging?", then:

```sh
adb devices                                                   # the phone, "device"
adb install -r android/app/build/outputs/apk/debug/app-debug.apk
```

`-r` replaces a version already installed (its settings are kept).

**Without a cable.** Copy `app-debug.apk` to the phone, open it in the
Files app, allow "Install unknown apps" for it, then **Install**. Android
13 and newer then block the notification access ("restricted setting"):
Settings, Apps, **NanoPen Notifs**, the ⋮ menu at the top right, **Allow
restricted settings**.

### Set it up

1. **The iPod**: Linux running, wait a minute for Bluetooth. Open
   **Notifs**: "Waiting for the phone" under the title.
2. **Pair** the phone with the iPod if it is not: open **Music** on the
   iPod (visible for 3 minutes), then pair **iPod nano** on the phone.
3. **The app**, on the phone:
   1. **Open the setting**, turn on **NanoPen Notifs**, confirm;
   2. **Allow** ("Nearby devices");
   3. tick **iPod nano** in the list;
   4. **Status** turns to "Linked to iPod nano" within seconds, and the
      iPod's Notifs shows "Phone linked".
4. **Send a test notification** (the app's button): a banner on the iPod
   for 5 seconds, then the notification in Notifs.

In the app, untick the apps whose notifications should stay on the phone;
"Ignore silent notifications" is on by default. If the notifications stop
after a few hours, Android has stopped the app: Settings, Apps,
NanoPen Notifs, Battery, **Unrestricted**.

If the link drops (iPod off, out of reach), the app calls again after 5 s,
10, 20... up to 2 minutes, at once when a new notification comes or when
the iPod calls it; what was not delivered goes at the next link (20 at
most). Try it without the phone: `python3 linux/perso/pc/notif.py
IPOD_ADDRESS "Hello" "From the PC"` from a Linux computer, or in the iPod's
Shell:

```sh
echo '{"app":"Test","title":"Hello","text":"It works"}' | /tmp/bt/bin/btnotif -
```

The protocol, the filter rules, the tests and every problem met so far are
in [linux/docs/NOTIFS.md](linux/docs/NOTIFS.md) (in French).

## 6. Keep the Bluetooth pairing across restarts

Linux keeps its pairings in RAM and cannot write to the iPod's disk: at
each start the iPod has forgotten the phone (the phone has not), and you
would have to pair again. The computer can write them for it. **Once**,
with the phone paired and Linux running:

1. On the iPod: **Settings**, **Console** on, the iPod on its cable.
2. On the computer:

   ```sh
   cd NanoPen/linux
   python3 perso/pc/bt-keys.py            # -> build/nanopen-bt-keys.tar
   ```

3. Back to the iPod's software (Power 2 s, Volume + held), then
   `./start remount`, `make copy`, `./start eject`.

`make copy` puts the keys in `iOS/nanopen-bt-keys.tar`, and `bt on` brings
them back at each start, before bluetoothd starts. From then on, at each
start the iPod **calls the phone first** (`NANOPEN_PHONE`, else every paired
phone), the app links at once, and Music finds the phone without pairing
again.

- A phone paired again ("Forget", then pair) has a new key: run
  `bt-keys.py` again, then `make copy`.
- **This file holds the link keys**: whoever has it can pass for the iPod
  to your phone. It stays in `build/` (out of git, readable by you only)
  and on the iPod. To forget them: delete `iOS/nanopen-bt-keys.tar` on the
  iPod and `build/nanopen-bt-keys.tar`.
- `python3 perso/pc/bt-keys.py --show` lists the iPod's pairings without
  writing anything.

## 7. Tools for the computer

All in `linux/perso/pc/`, Python 3, for a Linux computer. Run them from
`NanoPen/linux`.

| Tool | What it does | Needs |
|---|---|---|
| `remote.py [ADDRESS]` | the computer's side of the **Remote** tile: the list of buttons, and the command each one starts on the computer | Bluetooth |
| `btlink.py ADDRESS` | lines of text each way with the **PC link** tile (one L2CAP channel) | Bluetooth |
| `notif.py ADDRESS "Title" ["Text"]` | sends a notification to the iPod, as the Android app does | Bluetooth |
| `ipod.py log`, `ipod.py sh 'CMD'`, `ipod.py put FILE`, `ipod.py try APP` | the kernel's log, commands in a shell on the iPod, a file into its RAM, an app run on its screen without a new `linux.bin` | the USB console |
| `bt-keys.py [--show]` | saves the iPod's Bluetooth pairings for its next starts ([section 6](#6-keep-the-bluetooth-pairing-across-restarts)) | the USB console |
| `../get-bt-patch.py` | reads the Bluetooth chip's patch from the iPod ([section 2](#the-bluetooth-chips-patch-once)) | the iPod on its own software, sudo |

**The USB console**: on the iPod, **Settings**, **Console** on (it is off
at each start), the iPod on its cable. The computer sees a serial port,
`/dev/ttyACM0`; your user must be in the `dialout` group
(`sudo usermod -aG dialout $USER`, then log in again) and `python3-serial`
must be installed.

**The iPod's address**: the Remote tile shows it while it waits for the
computer. It is `20:78:A0:0A:AA:AA` on every iPod running this Linux, so
`ADDRESS` can usually be left out.

**The Remote tile.** Leave `python3 perso/pc/remote.py` running on the
computer (in a terminal of your desktop session); open **Remote** on the
iPod: the buttons show within ten seconds. To add a button, add a line to
`COMMANDS` in `remote.py` and start it again; nothing changes on the iPod:

```python
COMMANDS = {
    "Open Firefox": ["firefox"],
    "Volume +": ["wpctl", "set-volume", "-l", "1.0", "@DEFAULT_AUDIO_SINK@", "5%+"],
    "Volume -": ["wpctl", "set-volume", "@DEFAULT_AUDIO_SINK@", "5%-"],
    "Mute": ["wpctl", "set-mute", "@DEFAULT_AUDIO_SINK@", "toggle"],
    "Lock": ["loginctl", "lock-session"],
}
```

The computer only ever runs the commands of this list, but nothing proves
that the device asking is your iPod (the address is shared, see above):
only put harmless commands there. The protocol:
[linux/docs/TELECOMMANDE.md](linux/docs/TELECOMMANDE.md) (in French).

## 8. Languages

Everything the iPod shows on its screen is in one file per language, in
[`linux/lang/`](linux/lang/): `en.txt` (English, the reference) and
`fr.txt` (French). The language is chosen when `linux.bin` is built, with
`NANOPEN_LANG` in `linux/.env` (English when it is not set); it cannot be
changed on the iPod.

```sh
echo NANOPEN_LANG=fr >> linux/.env
cd linux && make && make copy        # then the iPod speaks French
```

**Adding a language**:

1. `cp lang/en.txt lang/de.txt` (the language's code as the name);
2. translate the text between the quotes, keeping each `%s` and `%d` in
   the same order. The head of `en.txt` explains the format and how much
   room each text has on the screen;
3. `NANOPEN_LANG=de` in `.env`, then `make`.

`make` checks the file as it builds (`tools/lang.py`): a key you left out
shows the English text and `make` names it; a key that is not in `en.txt`,
or a `%s` that changed, stops the build; a letter the iPod's font cannot
draw (it shows as `?`) gives a warning. `python3 tools/lang.py --check`
checks every language without building. The font draws ASCII plus most
Western European accented letters (`é è à ç ñ ö ß`...): the full list is at
the top of `lang/en.txt`.

The Android app has its own text, in `android/app/src/main/res/values/strings.xml`
(English) and `values-fr/strings.xml` (French); a `values-XX/strings.xml`
adds a language there.

## 9. Write your own app

An app is one C file, `linux/perso/apps/NAME.c`, which becomes
`/apps/NAME` in `linux.bin`; it draws with `linux/initramfs/ui.h` (240 ×
432 pixels, one 8 × 8 font scaled up, touch and buttons) and is linked
statically with musl. `linux/perso/template/hello.c` is the one to copy:

```sh
cd NanoPen/linux
cp perso/template/hello.c perso/apps/mine.c
sed -i 's/hello/mine/g; s/HELLO/MINE/g' perso/apps/mine.c
for f in lang/en.txt lang/fr.txt; do
	grep '^HELLO_' $f | sed 's/^HELLO_/MINE_/' > keys.tmp && cat keys.tmp >> $f
done; rm keys.tmp
```

Change the `MINE_...` lines at the end of the `lang/` files, add a line to
`tiles[]` in `perso/home.c`, before the Tools line:

```c
	{ L_HOME_MINE, L_HOME_MINE_HINT, 0x03, 0xff9a6700u, { "/apps/mine", NULL } },
```

with its name in `lang/en.txt` (and `fr.txt`):

```
HOME_MINE            = "Mine"
HOME_MINE_HINT       = "my first app"
```

then `make` and `make copy`. Without a new `linux.bin`,
`python3 perso/pc/ipod.py try build/apps/mine` sends the app over the USB
console and runs it on the iPod's screen. `make run` boots `linux.bin` in
the NanoEmu emulator (installed as OSoniPodNano-perso explains).

The full guide (drawing, touch, buttons, lists, Bluetooth, tests) is
[linux/docs/APPS.md](linux/docs/APPS.md), and Bluetooth from an app is
[linux/docs/BLUETOOTH.md](linux/docs/BLUETOOTH.md) (both in French). Code
and comments are in English; the screen's text goes in `lang/`.

## Troubleshooting

| What you see | What to do |
|---|---|
| `make copy`: `nothing is mounted at /mnt/nanoapps-ipod` | `./start remount` in `nanoapps/` first |
| Test BT does not say `=> WORKING`, or finds nothing | the chip's patch is missing: `perso/get-bt-patch.py`, then `make copy` |
| The BT label stays grey | Bluetooth did not start: **Tools**, **Test BT** says why; `cat /tmp/bt-boot.log` in the Shell shows what `bt on` said at start-up |
| Music: "No link" with `Authentication Failed` | the phone has an old key: forget the iPod on the phone and pair again |
| Music: only play works | on the phone: Bluetooth, iPod nano, **Connect** (the HID keys) |
| Notifs: "Waiting for the phone" forever | the app's three steps; the phone paired with the iPod since its last start ([section 6](#6-keep-the-bluetooth-pairing-across-restarts)) |
| Phone app: "the iPod does not answer" | iPod off, in its own software, its Bluetooth off, or restarted without the kept pairing |
| Phone app: step 1 greyed out, "restricted setting" | Allow restricted settings ([section 5](#install-it-on-the-phone)) |
| `remote.py`: "the iPod answers, but its Remote app is not open" | normal while the tile is closed: open it |
| A graphical app does not open from Remote ("cannot open display") | start `remote.py` from a terminal of your desktop, not over SSH |
| The iPod restarts into Linux again and again | hold **Volume +** while it restarts ([section 3](#getting-back-to-the-ipods-own-software)) |

The logs are in the iPod's RAM: `/tmp/btmedia.log` (Music),
`/tmp/btnotif.log` (notifications; the app's name only, never what a
notification says), `/tmp/bt-boot.log`. Read them in the Shell (**Tools**,
**Shell**: `cat /tmp/btnotif.log`) or from the computer:
`python3 perso/pc/ipod.py sh 'cat /tmp/btnotif.log'`.

## Undo everything

From the computer, the iPod mounted with `./start remount`:

| To remove | Do |
|---|---|
| the automatic start | delete `iOS/.autoboot` (or hold a button at start-up, with `b=1`) |
| Linux | delete `iOS/linux.bin`, `iOS/bcm2076b1_patchram.hcd` and `iOS/nanopen-bt-keys.tar` |
| Bluetooth at start-up | build with `make PERSO_ARGS=nobt`, then `make copy` |
| NanoPen's iOS app | install the NanoApps one again from its own repository (`./start install ios`) |
| the Android app | uninstall NanoPen Notifs on the phone |

If the iPod no longer starts its own software at all (it never happened so
far): LeUnBrIck (a nano 7G recovery tool) and an iTunes/Finder restore.

## Limits

- **Nothing is kept**: Linux runs in RAM and cannot write to the iPod.
  What must last goes to a computer over Bluetooth. The one exception,
  written by the computer: the pairings kept by `bt-keys.py`.
- **Memory**: 62 MB for Linux; Bluetooth takes 3.8 MB of unpacked
  programs in `/tmp`, 7.6 MB with sound. The home screen shows what is
  left.
- **Phones**: Android (Music, notifications, Mobile). No iPhone.
- **Bluetooth**: classic only (L2CAP, RFCOMM; no Bluetooth LE). Towards a
  computer, the iPod waits and the computer (Linux) calls, about 0.5 KB/s
  from the computer to the iPod. Every iPod running this Linux has the same
  address, `20:78:A0:0A:AA:AA`.
- **Only the screen sleeps**: after 3 minutes or a short Power press the
  screen turns off, but Linux keeps running (Bluetooth too), so the battery
  still drains, only slower. An iPod that always starts Linux is an iPod you
  must remember to turn off (Power 2 s, then the iPod's own way).
- No battery level, no brightness setting, no accelerometer: there are no
  drivers for them yet.

## What changed from the originals

| Files | Change |
|---|---|
| `nanoapps/apps/ios/ios.c` | Shimku's iOS app (NanoApps, branch `claude/os-tiles`, `e52fae7`), which can start Linux, instead of nfzerox's. Plus: `linux.bin` in `iOS/.autoboot` starts Linux at power-on, through the same path and checks as its "Linux" line. If Linux cannot start, the iPod finishes starting normally |
| `nanoapps/apps/linux/` | the Linux tile: the same `ios.c`, built with `BOOT_TARGET="linux"` |
| `linux/initramfs/init` | `bt on` in the background at start-up, only if the patch is on the iPod and without `nobt` on the kernel command line; `btaudio` adds the sound |
| `linux/bt/bt`, `linux/bt/bt.mk` | two archives instead of one: `bt on` no longer starts bluealsa, `bt audio on/off` adds or removes the sound; the pairings are restored from `iOS/nanopen-bt-keys.tar`; one `bt on` at a time |
| `linux/bt/btserial.c`, `btmedia.c`, `btnotif.c` | one program with several names (one static copy of libdbus): the serial port for a phone, the music remote (AVRCP, HID keys), the notifications (RFCOMM channel 3, the banner, the call to the phone at start) |
| `linux/perso/home.c`, `linux/perso/apps/` | the home screen as a vertical list with Settings, Music, Notifs, Remote and Tools; the clock, free memory and BT in the top bar; Home held 1 s closes the open app |
| `linux/kernel/arch/arm/mach-nano7/buttons.c` | Power held 2 s (instead of Home) restarts the iPod into its own software; a short press turns the screen off, and Power is no longer passed to the apps |
| `linux/kernel/arch/arm/mach-nano7/sleep.c` (new), `lcd.c`, `touch.c` | the screen turns off after 3 minutes untouched or at a short Power press: backlight off (PMU register 0x26, as the iOS port does), no frames sent, touch screen not read |
| `linux/initramfs/term.c` | the Shell's keyboard is hidden or shown by a tap on the text (Power did it) |
| `linux/lang/`, `linux/tools/lang.py` | every on-screen text in one file per language, chosen at build time |
| `linux/.env.example`, `linux/Makefile` | your settings in `.env`, copied to `/etc/nanopen.env` on the iPod; one `linux.bin` (`build/linux.bin`) instead of a base bundle plus a personal layer |
| `linux/kernel/nano7.config` | `CONFIG_BT_RFCOMM=y` (sockets only, no `/dev/rfcomm`) |
| `linux/bt/main.conf` | `Experimental = true`, for `ConnectDevice` (reaching the phone of `.env` without a search) |
| `android/` | new: the NanoPen Notifs app |

Why the iOS app: the NanoApps resident (`system/silver_resident`,
`hb_try_preboot_ios`) only starts the app whose identifier is `hb.ios`
before the home screen. So that is the one that must know how to start
Linux.

## Credits and licences

- [nfzerox](https://github.com/nfzerox) and the other authors of NanoApps:
  the installer, the resident, the SDK, the Auto-Boot. MIT
  ([nanoapps/LICENSE](nanoapps/LICENSE)).
- [Nikita Shimkus](https://github.com/Shimku): OSoniPodNano (the kernel,
  its drivers, Bluetooth under Linux, the iOS app that starts Linux).
- [OSoniPodNano-perso](https://github.com/TomuCard/OSoniPodNano-perso):
  the home screen, the apps, Bluetooth to the computer.
- Each source file of `linux/` names its licence (MIT or GPL-2.0, see
  [linux/LICENSE](linux/LICENSE) and [linux/LICENSES](linux/LICENSES)).
- The Bluetooth chip's patch (`bcm2076b1_patchram.hcd`) belongs to
  Broadcom and Apple: it is not in this repository and must never be.

The detailed documents in [`linux/docs/`](linux/docs/) are in French:
[APPS.md](linux/docs/APPS.md) (writing an app),
[BLUETOOTH.md](linux/docs/BLUETOOTH.md),
[MUSIQUE.md](linux/docs/MUSIQUE.md) (music remote),
[NOTIFS.md](linux/docs/NOTIFS.md) (notifications),
[TELECOMMANDE.md](linux/docs/TELECOMMANDE.md) (the Remote tile). Their
commands and file names are the same in English.
