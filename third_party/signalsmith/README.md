# Signalsmith Stretch

Changes how long a sound is without changing its pitch. Krave uses it in one file,
`src/core/TimeStretch.cpp`.

| File | From | Version |
|---|---|---|
| `signalsmith-stretch.h` | <https://github.com/Signalsmith-Audio/signalsmith-stretch> | 1.4.0, `a670068d9aeb64913331d5cc29337b19a457a7df` |
| `signalsmith-linear/stft.h`, `fft.h` | <https://github.com/Signalsmith-Audio/linear> | 0.6.4, `de55e6a50ffcf6f8f43f649692d94691c7025151` |

Both are under the MIT License, in the two `LICENSE` files here. The headers are unchanged.
Copied in rather than downloaded by the build, because they are three files, and a Nix build and
an offline one have no network.

To update: copy the same files from newer tags, the Linear version being the one Stretch's own
`CMakeLists.txt` names, and run `tst_remix`.
