# INFANT FACE SLIDER UNLOCK

This mod enables face sliders for infants, as well as making the infant stage accessible for editing in Body Shop.

Download from the [releases page](https://github.com/ran-amok/ts2-infant-face-slider-unlock/releases).

Created with Claude Code. ASI compiled from source through GitHub Actions.

https://github.com/user-attachments/assets/3d040d8a-5f05-4f34-87a1-3fe1c392ef01

## REQUIREMENTS:
- Ultimate Collection, Legacy Collection, or disc-based install including Mansions & Gardens. Not tested under EA App/Origin.
- Face templates with infant faces. You can use [meowingcookie's Maxis-match templates](https://modthesims.info/d/676276/maxis-infant-face-templates.html) or any other default replacement or custom face templates with infant faces.
- Infant hairs. Not a hard requirement, but without them, you may get infants with missing scalps. I've included the three vanilla infant hairs as an optional download, **maxis_infant_hairs.package**. (Yes, there are three infant hairs in the game files, even though only one gets used normally). These have been extracted by other modders before, so if you have another version of them or other custom infant hairs, those will work too.
- ["Mannequin babies can be born" mod by bloodredtoe](https://modthesims.info/d/292423/mannequin-babies-can-be-born.html), if using the mod for Body Shop. This adds infant textures for the mannequin skintone, which is required for preview icons for infants to be generated correctly in the Body Shop UI.
- [Ultimate ASI Loader](https://github.com/ThirteenAG/Ultimate-ASI-Loader/releases):
  * If you use [TS2-Extender](https://github.com/LazyDuchess/TS2-Extender) or other ASI mods, you should already have the appropriate DLL for the main game (but probably not Body Shop).
  * From the *Win32* section, you need **wininet.dll** for **Legacy Collection**, **dsound.dll** for **Ultimate Collection/disc**, and/or **version.dll** for **Body Shop.** 
  * If you are playing on Linux with Wine/Proton, you need an extra step to make Wine use the UAL DLL overrides instead of Wine's own versions. 
       - UC/disc: Key **dsound** → Value **n,b** or **Native, then Builtin**
       - Legacy: Key **wininet** → Value **n,b** or **Native, then Builtin**
       - Body Shop: Key **version**→ Value **n,b** or **Native, then Builtin**;
         - Plus Key **d3d9** → Value **n,b**  or **Native, then Builtin** if using Clean UI/Starship UI

	  This is where to find this setting, depending how you manage your game prefix:
    + winecfg: Libraries → New override for library
    + Lutris: Configure → Runner options → DLL overrides → Add
    + Bottles: Settings → DLL Overrides 
    + Steam Legacy: launch options → WINEDLLOVERRIDES="wininet=n,b" %command%

## INSTALLATION AND USAGE:
infantface-game.asi is for the game. Same .asi for either Legacy or UC/disc.
infantface-bodyshop.asi is for Body Shop.

### FOR THE GAME:
Drop infantface-game.asi in the TSBin folder next to Sims2EP9.exe in your game installation path (NOT THE DOWNLOADS FOLDER). Most likely either The Sims 2 Legacy Collection\EP9\TSBin or The Sims 2 Ultimate Collection\Fun with Pets\SP9\TSBin.
As explained above, make sure you have Win32 wininet.dll or dsound.dll from [Ultimate ASI Loader](https://github.com/ThirteenAG/Ultimate-ASI-Loader/releases).
With this mod, slider edits made to Sims will apply to their infant template and thus will pass on to their offspring. This mod does not make infants accessible in CAS. [Lord Crumps' Additional CAS Options](https://www.lordcrumps.com/ai-assisted-1/additional-cas-options) does, but it disables sliders for them in the UI. I'm looking into how to make these mods work together.

### FOR BODY SHOP:
Drop infantface-bodyshop.asi in the CSBin folder next to TS2BodyShop.exe in your game installation path (NOT THE DOWNLOADS FOLDER). The Legacy Collection does not include Body Shop, but you can get it with [CroconawSims' installer](https://modthesims.info/d/690428/body-shop-installer-for-legacy-collection.html).
As explained above, make sure you have Win32 version.dll from the [Ultimate ASI Loader](https://github.com/ThirteenAG/Ultimate-ASI-Loader/releases) page.

#### VANILLA BODYSHOP:
- Drop infantface_vanilla_bodyshop_UI_edit.package in your Downloads. Do not use this if you have Clean UI/Starship UI.
- In the vanilla Body Shop version, you have to click the central knob that cycles between age stages (not the wedges, but the circle in the middle); infant will appear between elder and toddler. (I don't really use vanilla Body Shop, so I didn't spend the time to try to add extra buttons to it, but it is workable.)

#### CLEAN UI/STARSHIP UI:
- Four options are available: edits of [SmugTomato's original Clean UI for Body Shop](https://modthesims.info/d/654010/body-shop-clean-ui-amp-widescreen.html) and [simstate's Starship UI edit](https://modthesims.info/d/661757/starship-ui-dark-mode-clean-ui-mod.html), each in the original 1600x900 or a larger 1920x1080. You need the original files from those mods (BodyShopHack.ini, d3d9.dll, SmugTomato_bs_cleanui.package, and CSResources.ini).
    + Download the version you want.
    + As with the original, copy this mod's files from to_csbin to your CSBin and to_tsdata to your TSData. Let them overwrite the original Clean UI files. (Only the 1920x1080 versions will have the CSBin folder; an edit to BodyShopHack.ini is only needed to change the resolution.)
- In the Clean UI/Starship UI version, there is a dedicated button to to reach the infant age.

#### EDITING INFANTS IN BODY SHOP:

Sliders, face templates, and other options should work on infants the same as any other age. Custom sliders should work - at least, the ones I tested did. If you have custom infant clothes, they should show up as well.

#### LOCKING EDITS:

This is a new feature which toggles whether your edits apply to the Sim's entire face template (all ages/genders), or just the specific face that you are currently editing.
- In the Clean UI/Starship UI version, this button is at the top left, above the age buttons.
- In the vanilla Body Shop version, this button replaces the body type toggle (again, not the wedges, but the circle in the middle). Yeah, it's kinda ugly, sorry.

The tooltip specifies which mode you are on. By default it's on edit all (the normal way).

The idea is that this allows easier tweaking of infant faces in isolation from the rest of the Sim's template. After all, a lot of custom infant faces tend to look kinda wack; presumably this is why Maxis elected to make all infants Face 2 (or alien). So if you sculpt your adult Sim's face to perfection, and then switch to the infant face and see a crunchy mess, you can toggle this button to "Edit current face only" and smooth out that baby, and the rest of the ages will be unaffected. Of course, this can be used for any face you want to adjust separately, not just infants.

Note that when this is in "Edit current face only" mode, whenever you switch to a different face, the sliders will reset to the middle. This doesn't affect the Sim, just the slider position in the UI. Of course, if you want, you can abuse this to continuously reset the sliders to keep dragging them to increasingly extreme positions :smile_cat:

