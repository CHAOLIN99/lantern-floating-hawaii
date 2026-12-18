# Lantern Floating Hawaiʻi

A sunset ocean with floating paper lanterns, rendered in real time in your browser. It is a CS 655
final project: a C++17 renderer (Gerstner waves, a curl-noise current, GPU ripples, particle fire and
smoke, planar reflections, HDR bloom) compiled to WebAssembly and drawn with WebGL 2.

**Open the site: <https://chaolin99.github.io/lantern-floating-hawaii/>**

| The scene | The ceremony it is modeled on |
|---|---|
| ![Reference shot](docs/screenshots/m9.png) | ![Reference photo](assets/reference/Lantern-floating-Hawaii.jpg) |

## What is on the site

- **Live render.** The renderer itself runs in the page. Beside the scene (below it on a phone) is
  a settings panel with the camera presets, pause, respawn and view switches, then every setting of
  the scene by tab and section, each with a slider and an exact-value field. Values outside a
  setting's range are refused, not clamped. Each section has a Reset.
- **Journey.** How the scene was built, chapter by chapter. Each chapter compares real renders of
  the commit before and after it, with a slider (drag it, use the arrow keys, or press Before /
  After).
- **References.** The published research the ocean draws on, and a card for each technique the
  renderer uses, with links to the code.

The Left and Right arrow keys move between the three pages (except while a text field or slider has
focus).

## Using the live render

Click the scene first, so it gets the keyboard. Then:

| Input | Action |
|---|---|
| Right mouse drag | Orbit (orbit camera) / look around (fly camera) |
| Scroll | Zoom (orbit) / change fly speed (fly) |
| Left click on the water | Drop a ripple |
| W A S D, Q / E | Fly forward, left, back, right, down, up (fly camera); hold Shift to go faster |
| Space | Pause or resume the simulation |
| 1 | Jump to the reference camera |
| F1 | Show the renderer's own panel, with its readouts and CPU-vs-GPU checks |
| Tab | Leave the scene and return to the page |

The scene pauses while you are on another page of the site or the browser tab is hidden, and
resumes when you come back.

## Browser requirements

The live render needs WebGL 2 with the `EXT_color_buffer_float` extension, which current Chrome,
Edge, Firefox and Safari provide on desktop GPUs. If WebGL 2 is missing (most often because the
browser's graphics acceleration is off or it has blocked the GPU), the page says so, explains how
to turn it on, and shows a still rendered by the desktop build instead (labelled as a still, not the
live render). The Journey and References pages work in any current browser.

The site has been checked in desktop Chrome on macOS (Apple Silicon). Other browsers and phones have
not been tested.

## The story behind the scene

The scene is modeled on **Shinnyo Lantern Floating Hawaiʻi**, held each Memorial Day at Ala Moana
Beach in Honolulu. Its Hawaiian name is *Ka Lei Moana*, and its theme is "Many Rivers, One Ocean."
The summary below is paraphrased from the organizers' page,
[The Ceremony](https://lanternfloatinghawaii.com/the-ceremony/).

- **Origins.** In 1970 the founder of Shinnyo-en, a Japanese Buddhist order, visited Hawaiʻi. After
  seeing the National Memorial Cemetery of the Pacific at Punchbowl and the USS Arizona Memorial, he
  wished for a lantern floating where people could share their hopes for peace. His successor, Her
  Holiness Shinso Ito, held the first ceremony on Memorial Day 1999. She was moved by the early
  Memorial Day story of Southern women who decorated the graves of soldiers from both sides of the
  Civil War. The first three ceremonies were at Keʻehi Lagoon. In 2002 it moved to Ala Moana Beach.
  From 2020 to 2022 it was broadcast instead of held on the beach. It returned in 2023 and marked its
  25th year in 2024.
- **Meaning.** Each candle-lit lantern carries remembrance, love and gratitude. People float them
  for loved ones who have died, hoping for their peace and happiness, and for courage and hope for
  the living. Six large Guiding Lanterns carry prayers on behalf of everyone. These are for all
  spirits, including victims of war, water accidents, disasters, famine and disease. The gratitude
  extends to all life, including endangered and extinct plants and animals. The ceremony is open to
  people of every faith and background. Its hope is that each person's quiet moment of reflection
  grows into shared harmony and aloha.
- **The ceremony.** It opens with the pū (conch shell). Taiko drumming, Hawaiian oli (chant) and
  hula follow, then the Guiding Lanterns are presented and adorned with lei. After a blessing come
  offerings of food and water, shōmyō (Buddhist chant), and the strewing of flowers. A bell then
  signals the floating of the lanterns, and the evening closes with "Hawaiʻi Aloha."

The lanterns in this project follow the ones floated there. Each is a paper box glowing from a
candle inside, wrapped around a hidden frame and tied at the base with twine. It sits on a wooden
board heaped with flowers. Every detail is built in code from geometry and shader noise, with no
image textures. Unlike the real lanterns, ours carry no handwritten messages.

## More

- Building, running and testing the renderer and the site yourself:
  [`docs/development.md`](docs/development.md)
- Project report: [`docs/report.md`](docs/report.md); demo video: [`demo.mp4` (v1.0 release)](https://github.com/CHAOLIN99/lantern-floating-hawaii/releases/download/v1.0/demo.mp4)
- Decisions and progress, milestone by milestone: [`docs/history/NOTES.md`](docs/history/NOTES.md)
- Favicon: the red paper lantern from [Twemoji](https://github.com/twitter/twemoji) v14.0.2 by Twitter, Inc and other contributors, licensed [CC-BY 4.0](https://creativecommons.org/licenses/by/4.0/).

## License

Code and shaders: [MIT](LICENSE). The reference photo in `assets/reference/` belongs to its photographer and is not covered by the MIT license. The favicon is CC-BY 4.0 (above).
