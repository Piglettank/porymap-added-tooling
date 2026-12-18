# Porymap – Added Tooling

An extension of [Porymap](https://github.com/huderlem/porymap), the map editor for the Pokémon generation 3 decompilation projects. It adds tools for placing items and setting up trainers, aimed at [pokeemerald-expansion](https://github.com/rh-hideout/pokeemerald-expansion).

Everything Porymap can do still works the same way. For Porymap itself, see the [official guide](https://huderlem.github.io/porymap/).

## Added features

- [Item balls with automatic flags](#item-balls-with-automatic-flags)
- [Hidden items with automatic flags](#hidden-items-with-automatic-flags)
- [Trainer editor](#trainer-editor)

### Item balls with automatic flags

**New Object → New Item Ball** asks for the item, the quantity and a flag name, then places a ready-made item ball.

- **Flag:** a free `FLAG_UNUSED_0x…` in `include/constants/flags.h` is renamed to the flag name you chose (e.g. `FLAG_ITEM_ROUTE102_POTION`).
- **Free flags:** the dialog shows how many are left.
- **Deleting:** deleting the item ball and saving the map frees its flag again, and the line goes back to exactly how it looked.

![Adding an item ball](readme-media/item-ball.gif)

### Hidden items with automatic flags

**New Hidden Item** works the same way. It has item, quantity, an *Underfoot* option (Itemfinder only) and a flag that is created for you.

- **Which flags:** hidden items need a flag at or above `FLAG_HIDDEN_ITEMS_START`, so they only use free flags from there up.
- **Item balls:** they use the lower flags first, keeping the higher ones free for hidden items.

![Adding a hidden item](readme-media/hidden-item.gif)

### Trainer editor

The raw *Trainer Type* field on objects is replaced by a **Trainer** checkbox.

- **Ticked:** the object panel shows the trainer type (starting at Normal), the sight radius, which trainer the object battles, and **Open Trainer Editor…**.
- **Unticked:** the object is saved as `TRAINER_TYPE_NONE`.

You can also open the editor from **Tools → Trainer Editor…**, without an object. It works on both existing trainers and new ones.

![Opening the trainer editor from an object](readme-media/opening-trainer-editor.gif)

In the editor:

- **Look:** choose from a grid of every trainer picture.
  - **Sets automatically:** the class/title, gender, encounter music and the object's overworld sprite.
  - **Class:** it comes from the picture.
- **Team:** up to six Pokémon with species, level and held item.
  - **Held items:** the list starts with common held items (Oran, Sitrus and other berries, then popular battle items).
  - **Advanced section:** moves, ability, nature, IVs/EVs, shiny, ball, nickname, tera type and more.
- **Lines:** everything the trainer can say.
  - intro, defeat, after-defeat and "not enough Pokémon"
  - all in-battle trainer slides
- **Script for a new trainer object:** written as **Poryscript** (`scripts.pory`) or **assembly** (`scripts.inc`), your choice.
  - **Reusing a script:** existing trainer scripts can be reused, and the dropdown shows which maps use each one.
- **Prize money:** shown in the editor. Hover it to see how it's calculated.
- **New trainers:** they get a `TRAINER_*` id in `opponents.h`. The editor shows how many free trainer slots are left.

Saving writes only the parts you changed:

- `src/data/trainers.party`
- the trainer's text and script
- `src/trainer_slide.c`
- `opponents.h`
- the map object

![Trainer editor](readme-media/trainer-editor.gif)

## Requirements

- **Project:** the item and trainer tools are made for **pokeemerald-expansion**. They rely on:
  - `src/data/trainers.party`
  - the shared item ball script
  - expansion's flag layout
- **Other projects:** Porymap's normal features work as usual.
- **Poryscript:** to build a map that uses Poryscript, your project needs a poryscript binary that runs on your system, in `tools/poryscript/`.

## Building

Build it the same way as Porymap. See [INSTALL.md](INSTALL.md). On macOS with Homebrew:

```sh
brew install qt
mkdir build && cd build
qmake ../porymap.pro
make -j10
open porymap.app
```

## Credits and license

Based on [Porymap](https://github.com/huderlem/porymap) by huderlem and contributors. Licensed under the same terms; see [LICENSE.md](LICENSE.md).
