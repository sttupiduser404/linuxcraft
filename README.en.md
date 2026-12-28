<p align="center"><img src="packaging/icons/256x256/linuxcraft.png" width="160" alt="A penguin made of a grass block"></p>

# LinuxCraft

[Русский](README.md) · **English**

A Linux app that runs a Minecraft Java Edition server. You pick a version, and it takes care of downloads, Java, settings and an address for friends.

## Features

- **Downloads the server** from official sites: Paper, Vanilla, Fabric, Forge and NeoForge. Checksums are verified for all of them except Fabric, which does not publish any.
- **Installs plugins and mods** from Modrinth in one click, with required dependencies and for your exact version.
- **Changes the game version.** The world stays, and a copy goes to the `backups` folder first.
- **Manages players:** admins, whitelist, kicks and bans.
- **Edits `server.properties`** with plain fields, plus a table with every setting. Comments and unknown settings are kept.
- **Shows up in the local server list.** A running server appears in Multiplayer for everyone on your home network.
- **Opens the server to friends** through [playit.gg](https://playit.gg), with no port forwarding or router setup.
- **Finds the right Java.** If your system does not have it, Eclipse Temurin is downloaded to the app's own folder. System Java is left alone.
- **Speaks English and Russian.** Switch the language at the bottom left.

![Plugin catalog](docs/plugins.en.png)

![Players](docs/players.en.png)

## Install

```sh
curl -fsSL https://raw.githubusercontent.com/sttupiduser404/linuxcraft/main/install.sh | sh
```

On Ubuntu 24.04+ and Debian 13+ the script installs the `.deb` and asks for your sudo password. On other distributions it puts the AppImage in `~/.local`, without sudo.

You can also download the files from [Releases](https://github.com/sttupiduser404/linuxcraft/releases). To remove the app, run `./install.sh --uninstall`. Servers and worlds stay.

> This is a test version (alpha). Back up worlds you care about.

To build from source, clone the repository and run `./install.sh --source`. It knows Debian, Ubuntu, Arch, Fedora and openSUSE.

## Inviting friends

1. On the Friends tab, click "Link account".
2. Sign in to playit.gg and confirm. You only do this once.
3. Start the server. The address appears on the same tab.

Google does not allow signing in inside app windows, so for Google the page opens in your browser.

## Safety

- Anyone with the playit.gg address can join. If you only play with friends, turn on the whitelist.
- Turning off the license check (`online-mode`) without a whitelist and a password plugin is dangerous: anyone can join under an admin's name.
- Plugins and mods run with your user's permissions. Install only what you trust.
- Everything is stored in `~/.local/share/linuxcraft`. Never share the `playit/` and `web/` folders: they give access to your playit.gg account. The app does not store your password.

## License

The code is under the [MIT](LICENSE) license. Minecraft servers, Java, add-ons and the playit agent are downloaded from their authors' sites under their own terms.

LinuxCraft is not affiliated with Mojang, Microsoft, Modrinth or playit.gg. Not an official Minecraft product.
