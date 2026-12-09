# ethfetch

[English](README.md) · [Русский](README.ru.md)

A neofetch-style fetch, but for your network card.

![ethfetch](docs/screenshot.png)
![ethfetch](docs/screenshot2.png)

I wanted something like neofetch for the part of the machine that actually gets me online. `ethtool`, `ip`, `lspci` and `speedtest-cli` each know a piece of the answer, but I never found one tool that puts it all on a single screen. So I wrote it.

It shows the card's model and driver, its IP, the speed it negotiated right now, the maximum speed the hardware supports, and a real download speed measured while you watch (there's a progress bar, because waiting for a number is boring).

## Install

You need a C compiler, `make` and the libcurl development files. A pci.ids database (`hwdata` or `pciutils`) is what turns hex IDs into readable model names. Most distros already have it.

```bash
# Arch
sudo pacman -S base-devel curl hwdata
# Debian / Ubuntu
sudo apt install build-essential libcurl4-openssl-dev hwdata
# Fedora
sudo dnf install gcc make libcurl-devel hwdata

git clone https://github.com/S1rlius/ethfetch.git
cd ethfetch
make
sudo make install        # installs to /usr/local/bin, or use PREFIX=...
```

## Usage

```bash
ethfetch                  # default interface, with speed test
ethfetch -n               # skip the speed test
ethfetch -a               # all wired interfaces
ethfetch -i enp3s0        # a specific interface
ethfetch -t 10            # longer test, a bit more accurate
ethfetch --logo-samsung   # I have a Realtek card, but I want Samsung
ethfetch -s m             # medium logo (l, m, s or auto)
ethfetch -L               # no logo
ethfetch --preview | less -R   # look at every logo
ethfetch --json -n        # for scripts
```

Run `ethfetch -h` for the full list. The logo size is picked automatically from your terminal's height and width, so it doesn't blow up a small window.

## What the numbers mean

- **Link** is what the card negotiated right now. It turns yellow when it's lower than the card can do, which usually means a bad cable or port.
- **Max (system)** is the highest speed the card and driver report as supported.
- **Max (internet)** is a download test: 8 parallel HTTPS connections to Cloudflare (OVH as a fallback), bound to the interface's IP. The first quarter of the test is ignored as warm-up, so TCP slow start doesn't drag the result down. Expect it to land near other speed tests, not exactly on them.

The test downloads data from a third-party server. Use `-n` to skip it, or `-u URL` to point it at your own file.

## Logos

Intel, Realtek (the crab), AMD, Samsung, NVIDIA (and Mellanox), Qualcomm (and Atheros), plus a plain RJ45 jack for everything else. Each one has three sizes. They are my own hand-tuned ASCII interpretations, not official artwork, and all trademarks belong to their owners. ethfetch isn't affiliated with any of them.

Missing your vendor? Add it to `src/logos.h` (the vendor ID comes from `lspci -nn`) and send a pull request, or open an issue and tell me the ID.

## Limitations

- Linux only. It uses `ethtool` ioctls and `/sys`, no external programs.
- Wired adapters only; Wi-Fi is skipped. IPv4 only for now.
- Mostly tested on Artix with a Realtek gigabit card. Other cards should work, but I haven't tried them all, so bug reports are welcome.

## License

GPL-3.0-or-later. See [LICENSE](LICENSE).

Inspired by neofetch and fastfetch. Device names come from the pci.ids and usb.ids databases on your system.
