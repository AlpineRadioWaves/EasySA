# EasySA WebFlasher

`index.html` and `dfuse.js` install a firmware on the tinySA Ultra over WebUSB
(STM32 DfuSe), served by GitHub Pages from `/docs`:
<https://alpineradiowaves.github.io/EasySA/#flasher> (the page in `docs/index.html`,
`docs/site/flasher.js`; this folder keeps `dfuse.js`, the firmware and a redirect).

Only the pages the firmware needs are erased (from 0x08000000, below 0x0803C000):
the calibration and settings are never touched. There is no mass erase.

**A new release:** copy the release .bin into `firmware/` and update
`firmware/latest.json` (version, file, size, sha256; EasySA Lite in `lite`). The page checks the
SHA-256 after the download. Old .bin files can be removed from `firmware/`.
