# QuasselGlow

QuasselGlow is a small, fast desktop client for the [Quassel](https://quassel-irc.org) IRC core. It runs on macOS and Linux and is written in [Blood](https://github.com/anomalyco/blood).

![QuasselGlow with the light Glow theme](docs/screenshots/light.jpg)

<details>
<summary>More screenshots</summary>

The dark theme, in the space-saving view:

![QuasselGlow with the dark Glow theme](docs/screenshots/dark.jpg)

Settings:

![QuasselGlow settings](docs/screenshots/settings.jpg)

</details>

## Features

- **Connection:** encrypted connection to a Quassel core, with optional connection at startup and automatic reconnection when an active connection is lost.
- **Chat:** channels, private chats and topics, with IRC colours and text styles, clickable links and a steady colour for each nick.
- **Writing:** nick completion with `Tab`, and an emoji picker with search and skin tones.
- **Users:** the user under the pointer is highlighted, and stays marked while the right-click menu is open.
- **Alerts:** unread counts, and desktop notifications for mentions and private messages.
- **Appearance:** 21 themes, each light and dark, and 35 languages.
- **Low screens:** the space-saving view folds the top cards away. It turns on by itself in a low window, and can be kept on in Settings.
- **DCC CHAT:** incoming offers open in their own window, for conversations and MUD games.

## Install

Download the package for your system from the [latest release](https://github.com/oddhap/QuasselGlow/releases/latest):

| System | Package |
| --- | --- |
| macOS 15 or newer, Apple silicon | `quasselglow-blood-VERSION-macos-arm64.dmg` |
| Debian and Ubuntu, x64 | `quasselglow-blood-VERSION-linux-amd64.deb` |
| Debian and Ubuntu, arm64 | `quasselglow-blood-VERSION-linux-arm64.deb` |
| Other Linux | the `.tar.gz` for the same processor |

The Linux packages are built on Ubuntu 24.04, and may not start on systems older than that. On macOS, drag the app to Applications. On Debian and Ubuntu, install the package with `sudo apt install ./FILE.deb`.

Windows is not supported. The macOS app is not notarized by Apple, so macOS may ask you to confirm it under **System Settings → Privacy & Security** the first time.

## Build

Run the commands from the `blood` folder. Use the newest Blood compiler from its [releases](https://github.com/anomalyco/blood/releases), and have `blood` on your `PATH`.

### macOS

OpenSSL is linked into the app:

```bash
brew install openssl@4
packaging/macos.sh vendor
```

```bash
blood pkg update
blood build quasselglow.main -o build/quasselglow
packaging/macos.sh pack
```

The app is then in `build/dmg/`, and the `.dmg` in `dist/`.

### Linux

The system packages and the steps used on Ubuntu 24.04 are in [the workflow](.github/workflows/blood.yml). `packaging/toolchain.sh FOLDER` fetches the compiler and `wgpu-native`, and prints the environment variables the build needs. Then:

```bash
blood pkg update
blood build quasselglow.main -o build/quasselglow
packaging/linux.sh pack
```

### Check and try

```bash
blood check
blood test
```

`build/quasselglow --demo 200` opens the client with 200 made-up messages, without a core.

## DCC CHAT and MUD games

An active `DCC CHAT` offer is shown with **Accept DCC chat** and **Decline**. For OpenMUD, send `!play` in its private chat, then accept the offer before it expires.

- `Enter` sends a line, and the up and down arrows go through earlier ones.
- What follows `!login` and `/login` is neither shown nor remembered.
- Colours and text styles are shown, but this is not a full terminal: terminal commands are removed.

The connection goes straight from your computer to the other side. It is **not encrypted**, and the other side sees your IP address. Offers are never accepted automatically, and old offers in the history cannot be accepted. Outgoing offers, file transfers and passive DCC are not supported.

Some Quassel cores drop the address in the offer, so that no client can answer it. [DCC core fix](docs/DCC_CORE_FIX.md) has a patch for the core.

## Where things are kept

Connection settings and appearance are in `~/.config/quasselglow/`. A remembered password is kept in the macOS Keychain, or in the desktop keyring on Linux, never in those files.

## Repository

- `blood/`: the client and its tests
  - `native/`: the parts in C and Objective-C, for sockets, TLS, the keyring, notifications and emoji
  - `packaging/`: packages for macOS and Linux
  - `tools/`: test tools, and `catalog/`, which writes `themes.blood` and `words.blood` from the theme and translation catalogues (needs the .NET 10 SDK)
- `assets/icons/`: the app icon
- `docs/`, `patches/`, `scripts/`: the DCC patch for the Quassel core, and its test

## The earlier C# client

QuasselGlow was first written in C# with Avalonia, and also ran on Windows. That client is no longer developed. Its source is kept in the [`archive/csharp-client`](https://github.com/oddhap/QuasselGlow/tree/archive/csharp-client) branch, and its last release is [v0.3.4](https://github.com/oddhap/QuasselGlow/releases/tag/v0.3.4).

The C# client's local message cache and wallpaper-matched theme are not in this one.

## Notes

This project is not an official Quassel release. See [LICENSE](LICENSE) for the licence.
