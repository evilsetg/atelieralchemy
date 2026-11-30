# Changelog

## 0.1.7

- Some antivirus programs flagged the plugin as malware. That was a false positive: the DLL
  carried unused Windows functions from the CommonLibSSE library, among them functions that are
  typical for malware, such as writing into other programs. The mod never called them. They are
  now left out of the build, and the DLL is a third smaller.
- The DLL now has version information (product name, author, version) in its Windows file
  properties.

## 0.1.6

- Simplified Chinese translation, by [SnackZQ](https://github.com/SnackZQ). It needs a Chinese
  font: on Windows the mod uses Microsoft YaHei; on Proton or Wine, set `FallbackFontPath` in
  `AtelierAlchemy.ini`.

## 0.1.5

### Translations

- The mod can now be translated through Skyrim's own translation files,
  `Interface/Translations/AtelierAlchemy_<LANGUAGE>.txt`. It uses the game's language, or
  `Language` in `AtelierAlchemy.ini`. Lines a translation lacks stay English.
- A German translation is included.
- Recipe names, descriptions, hints, effect lines, categories, traits and the mod's own magic
  effects are translated as well as the menu. Brewed potions are named after the translated
  recipe.
- The menu font now covers Latin Extended, Greek and Cyrillic. For Chinese, Japanese and Korean,
  the mod merges a fallback font: `FallbackFontPath` in the INI, a font named by the translation,
  or a Windows font for the language.
- Recipes now find their ingredients on non-English games. Ingredients and recipe templates are
  matched by form instead of by name.

### Signature brews

Four high-level recipes now brew effects that no ingredient carries. They come from
AtelierAlchemy.esp and are built like their vanilla counterparts.

- **Titan's Draught:**
  - Its Titan's Hide line gives Fortify Armor Rating (like Oakflesh, capped at +280) in place of
    Fortify Stamina.
  - It needs a Giant's Toe or Powdered Mammoth Tusk in place of any Monster Part.
  - The top tier of Second Breath gives one more potion instead of +20 quality.
  - Its effects last at least 10 minutes.
- **Dragonblood Tonic:** Resist Fire, Resist Frost, Fortify Shout Recovery (like the Blessing of
  Talos) and Fortify Health. It takes Remains in place of Monster Parts, and its effects last at
  least 3 minutes.
- **Ghostwalk Elixir:** Invisibility, Ethereal (like Become Ethereal, at most 20 seconds), Muffle
  and Fortify Illusion.
- **Shadow Draught:** Fortify Sneak up to 110%, its own Muffle line, and separate Lockpicking and
  Pickpocket lines. Waterbreathing is left to Mariner's Draught.
- Titan's Draught and Dragonblood Tonic brew at 1.25 potency. Their longer durations are priced
  at the vanilla duration.
- The menu no longer shows a magnitude for effects that only have a duration, such as
  Invisibility.

### Ingredients

- Claws, teeth, tusks, fat and similar parts now also count as Remains.
- Every Creation Club ingredient now has hand-picked categories. Before, 25 of them landed in
  Misc. A few base game and Dawnguard ingredients that were sorted badly were fixed too.
- Six rare ingredients have signature traits:

  | Ingredient | Traits |
  | --- | --- |
  | Ambrosia | Blessed, Soothing |
  | Heart of Order | Steady Hand, Quality Up+ |
  | Daedra Silk | Daedric Essence, Light |
  | Daedra Venin | Daedric Essence, Deadly Venom |
  | Void Essence | Daedric Essence, Spirit-Touched |
  | Minotaur Horn | Dense, Potent |

### For modders and translators

- `effects.json` entries take `base` (values for effects no ingredient has, so they scale with
  skill and perks), `magnitudeScale`, `maxMagnitude` and `maxDuration`. Recipes take
  `minDuration`.
- A recipe ingredient slot's `item` may be a list. Any listed item fills the slot.
- `ingredients.json` entries match by `form`, which may be a list when several records share a
  name. Only entries without a form are matched by name.
- `tools/i18n.py`:
  - It generates the English translation file and checks the placeholders in each translation.
  - `--sync LANGUAGE` starts or updates a translation.
  - It remembers which English each line was translated from (`i18n/<LANGUAGE>.json`) and
    reports lines whose English has changed since as outdated.
  - `--todo LANGUAGE` lists the lines that need work, and `--accept LANGUAGE KEY...` confirms
    that an old translation still fits.
