# CoS Clock UI font

`ClockUI.ttf` is a renamed, static 400-weight subset of Noto Sans SC. It contains the characters used by the Simplified Chinese UI and basic ASCII. The original copyright and the SIL Open Font License are in [OFL.txt](OFL.txt).

- [Upstream Noto Sans SC source and license](https://github.com/google/fonts/tree/a85815a42757630ce188fdad368c2dfc444d4773/ofl/notosanssc)
- Source TTF SHA-256 `a3041811a78c361b1de50f953c805e0244951c21c5bd412f7232ef0d899af0da`

When UI text adds Chinese glyphs, update `chineseGlyphs` in `Addon.cpp` and run `python assets/make_subset.py <upstream-ttf>` with fontTools 4.58.5. The ordinary plugin build embeds the checked-in subset and license.
