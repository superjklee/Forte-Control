# Forte Control · Beta

**Keep your Forte alive.** An unofficial macOS app for the Focusrite Forte, built by a Forte user for Forte users.

## [Download the Mac beta ↓](https://github.com/superjklee/Forte-Control/releases/download/v1.2.12-beta.81/Forte-Control-1.2.12-beta.81-universal.zip)

**1.2.12 · Build 81** · macOS 14 or later · Universal ZIP (1 MB) · [Release notes](https://github.com/superjklee/Forte-Control/releases/tag/v1.2.12-beta.81)

> [!IMPORTANT]
> **Beta software.** Tested on an Intel Mac mini with macOS Sonoma 14.8.10. Apple silicon is included but untested. This download is not notarized by Apple.

| Speaker mix | Spectrum analyzer |
| :---: | :---: |
| [![Dark mixer with input gains and speaker faders](screenshots/mixer.png)](screenshots/mixer.png) | [![Light analyzer with a stereo frequency spectrum](screenshots/spectrum.png)](screenshots/spectrum.png) |

*Previews use simulated audio levels. Click either image to enlarge.*

## Install

1. Unzip the download and drag **Forte Control** into **Applications**.
2. Turn down your monitors and take off your headphones before opening the app.
3. If macOS blocks the app, review [Apple’s guidance](https://support.apple.com/102445). Only proceed if you trust the download.

## Known issues

Presets are disabled. Intermittent USB timeouts remain unresolved.

> **Before reconnecting**, stop playback, turn down your monitors, and remove your headphones. USB timeouts remain unresolved, and audio may continue while the panel is offline.

## Build

With Xcode Command Line Tools installed, run this from the repository root.

```sh
sh src/build.sh
```

Find the app in `versions/1.2.12-81/`.

## Feedback

[Share your results or report a bug](https://github.com/superjklee/Forte-Control/issues). Please include your Mac model, chip, and macOS version.
