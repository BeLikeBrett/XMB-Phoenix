# Real XMB geometry, measured from RPCS3

Source: firmware 4.93 vsh.self running in RPCS3 0.0.42, captured at 2560x1440
on DP-1 (`captures/xmb-crossbar.png`). Users column open, "*User" selected.

All figures normalised to **screen height**, which is how XMB Phoenix's renderer
works: `draw_image_a(icon, x, y, base_size, base_size)` yields an icon whose
width in pixels is `base_size * H`, because renderImage divides scaleX by the
aspect ratio.

## Measured (high confidence)

| Quantity | Real XMB | XMB Phoenix before |
| --- | --- | --- |
| Category icon width | 105 px = **0.0729 H** | base_size 0.075 when a column is open — close |
| Category icon spacing | 267 px = **0.1856 H** | base_size * 1.5 = 0.1125 H |
| **spacing / icon width** | **2.545** | **1.500** |
| Icon row centre | **0.2701 H** | base_pos.y 0.25 |

Method: compare each pixel against the median of its own row so the vertical
background gradient cancels, then group contiguous columns. Seven icons found,
consistent spacing.

**The spacing ratio is the single biggest geometric error.** At 1.5 the
crossbar is visibly cramped; the console leaves roughly two and a half icon
widths between centres.

## Measured (low confidence — do not trust yet)

Category label size. The label sits ~5px under the icon, but every band tried
also catches the background wave ribbon, which spans the full width. Estimates
ranged 0.23–0.36 of icon width depending on the band. Re-measure against a
frame where the wave is not behind the label, or with the wave disabled.

## Observed, not yet measured

- Background is a **teal/cyan top fading to violet/purple at the bottom**, not
  the flat blue XMB Phoenix draws. Wide, soft, translucent ribbons — not thin white
  lines — plus many small star particles.
- Submenu rows extend **above and below** the crossbar, not only below.
- The selected row's icon is notably larger than unselected ones, with a small
  diamond marker to its left.
- Unselected labels are dimmer; the selected one is white and larger.
- The clock sits in a **bordered box** top-right, with a small icon.
- User avatars are **rounded squares**, not the house glyph.
- Boot shows a **PHOTOSENSITIVE EPILEPSY** notice: black screen, white
  left-aligned text, before the XMB appears.

## Still to capture

- Held-direction scroll, recorded at high frame rate, to settle whether the
  crossbar accelerates while a direction is held (it appears to, from memory)
  and to replace the RetroArch-derived 167ms/out-quad currently in the code.
