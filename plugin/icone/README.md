# Pictures of Car Image Plus

Pictures of the owner of the project, DeathWalkeR (`app.png` and `ripristina.png` given on 14/12/2026, `bmw.png` drawn
for Velox). Used by `plugin/make.py`:

| File | Used for |
|---|---|
| `app.png` | icon of the entry in MINI Connected (in its colours, fitted in 63 x 54) |
| `ripristina.png` | icon of the row "Rimetti quelle di fabbrica" (in its colours, fitted in 52 x 48 at x 10 of the 63 x 54 icon: the first columns are for the mark of the row with the focus) |
| `bmw.png` | icon of the entry in ConnectedDrive: the car silhouette drawn for Velox, made white (no BMW icon of its own yet) |

`make.py` cuts `app.png` and `ripristina.png` to what they draw (alpha over 40) before fitting them.
