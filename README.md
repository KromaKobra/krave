<div align="center">

<img src="assets/logo-512.png" width="120" alt="Krave logo">

# Krave

### A music visualizer editor for Linux

**Turn a song into a video** with your own artwork and synced lyrics.<br>
Design the visualizer once and reuse it for your next track.

![Linux](https://img.shields.io/badge/Linux-x86__64-C5541A?style=for-the-badge&logo=linux&logoColor=white&labelColor=black)&nbsp;&nbsp;
![Qt 6.8+](https://img.shields.io/badge/Qt-6.8%2B-C5541A?style=for-the-badge&logo=qt&logoColor=white&labelColor=black)&nbsp;&nbsp;
[![Ko-fi](https://img.shields.io/badge/Ko--fi-Donate-C5541A?style=for-the-badge&logo=kofi&logoColor=white&labelColor=black)](https://ko-fi.com/kromakobra)

[**Try it**](#try-it) &nbsp;·&nbsp; [**Features**](#features) &nbsp;·&nbsp; [**Examples**](examples/) &nbsp;·&nbsp; [**Documentation**](docs/README.md)

<br>

<img src="docs/img/screenshot.png" width="840" alt="Krave showing a ring of orange and red spectrum bars around a logo, with the node graph on the left and frequency controls on the right">

<sub>Pick the frequencies on the right and watch the bars move around your logo.</sub>

</div>

## What is Krave?

Krave is a desktop app for making visuals that move with your music. Connect nodes to put a ring of bars around your cover art, then link the size of the cover to the bass so it pulses with each kick.

You can change the design while the song plays. Save it as a `.krv` project, import a different track and the same effects follow the new song.

## Features

- **Spectrum** — Draw bars or a smooth curve in a line, an arc or a circle.
- **Live preview** — Drag through the waveform to see how an effect looks at any point in the song.
- **Lyrics** — Import an `.lrc` file and bring in each line a word or a letter at a time.
- **Remix** — Slow the song down, boost the bass or try the nightcore preset. The lyrics and visuals stay in sync.
- **Export** — Choose your resolution and frame rate, then save an MP4 (H.264) to share or a MOV (ProRes 422 HQ) to edit.

## Try it

On Fedora or Arch Linux, [install the build dependencies](docs/guides/build-and-run.md), including ffmpeg. Run `./scripts/build.sh --run` from the project folder to build and open Krave.

1. Open [arc-bars.krv](examples/arc-bars.krv) with `Ctrl+O`.
2. Import a song with `Ctrl+I` and press `Space` to play it.
3. Click **Track title** on the canvas and enter your song's name under **Properties → Content → Text**.
4. Press `Ctrl+E` to export your video.

This app already has immense customizability so you can make your visualizer unique. However, it is unreleased because there are still many bugs, inadequate example projects to get the creativity flowing, and no support for Windows just yet. v1.0.0 is on its way. :)

## Where to go next

| I want to… | Go to |
| --- | --- |
| Try another design | [Example projects](examples/) |
| See what each node does | [Node reference](docs/4-code/node-reference.md) |
| Understand the code | [Documentation](docs/README.md) |
| Report a bug or request a feature | [Issues](https://github.com/KromaKobra/krave/issues) |
