"""Créateur de personnage (CAS) : composer toute la famille avant de commencer la partie."""
import random

from direct.gui import DirectGuiGlobals as DGG
from direct.gui.DirectGui import DirectEntry, DirectSlider

from afrilife import save_system
from afrilife.cas.appearance import FIRST_NAMES, Appearance
from afrilife.cas.catalog import Catalog
from afrilife.cas.character import CharacterView
from afrilife.screens.base import Screen
from afrilife.stage import STAGE_TOP
from afrilife.ui.item_grid import GridEntry, ItemGrid
from afrilife.ui.widgets import MenuItem, PillButton, card, label

MAX_MEMBERS = 8
CATEGORIES = [("hair", "Coiffure"), ("outfit", "Tenue"), ("shoes", "Chaussures"), ("hat", "Chapeau"),
              ("brows", "Sourcils"), ("eyes", "Yeux"), ("skin", "Peau")]
OPTIONAL = {"hair": "Sans", "hat": "Aucun", "shoes": "Pieds nus"}
CHIP_COLORS = ["green", "yellow", "red", "glow", "accent", "primary", "danger", "thumb_a2"]
ROTATE_STEP = 30


class CreateCharacter(Screen):
    def build(self):
        if not Catalog.exists():
            return self._build_missing_assets()
        self.catalog = Catalog()
        self.rng = random.Random()
        self.members = [Appearance.random(self.catalog, "F", self.rng)]
        self.current = 0
        self.undo = [[]]
        self.redo = [[]]
        self.category = "outfit"
        self._last_action = None
        self._confirm_quit = False
        self._drag_x = None

        stage = self.app.stage
        stage.framing, stage.orbit = "cas", False
        stage.hero.hide()
        self.view = CharacterView(self.app, self.catalog, stage.root)
        self.view.actor.setZ(STAGE_TOP)

        self._build_identity()
        self._build_silhouette()
        self._build_categories()
        self._build_household()
        self._build_toolbar()
        self._bind_inputs()
        self._load_member()

    # ================================================================ construction de l'interface
    def _build_identity(self):
        s, top_left = self.style, self.anchor("a2dTopLeft")
        card(top_left, s, 0.05, -0.05, 0.98, 0.22, color="glass", alpha=0.88, radius=0.035)
        label(top_left, s, "PRÉNOM", (0.1, -0.11), scale=0.026, color="accent", font=s.bold)
        label(top_left, s, "FAMILLE", (0.58, -0.11), scale=0.026, color="accent", font=s.bold)
        self.first_entry = DirectEntry(parent=top_left, scale=0.05, width=8.6, pos=(0.1, 0, -0.195),
                                       relief=None, entryFont=s.bold, text_fg=s.color("text"), numLines=1)
        self.family_entry = DirectEntry(parent=top_left, scale=0.05, width=8.2, pos=(0.58, 0, -0.195),
                                        relief=None, entryFont=s.bold, text_fg=s.color("text"), numLines=1,
                                        initialText="", focus=1)
        self.error = label(top_left, s, "", (0.1, -0.33), scale=0.032, color="danger", font=s.semibold)

    def _build_silhouette(self):
        s, left = self.style, self.anchor("a2dLeftCenter")
        self.sex_buttons = {
            "F": PillButton(left, s, "Femme", lambda: self._set_sex("F"), (0.22, 0.42), size=(0.3, 0.075),
                            text_scale=0.034),
            "M": PillButton(left, s, "Homme", lambda: self._set_sex("M"), (0.54, 0.42), size=(0.3, 0.075),
                            text_scale=0.034),
        }
        card(left, s, 0.05, 0.33, 0.66, 0.6, color="glass", alpha=0.85, radius=0.035)
        label(left, s, "SILHOUETTE", (0.1, 0.26), scale=0.026, color="accent", font=s.bold)
        self.sliders = {}
        for i, slider in enumerate(self.catalog.sliders):
            y = 0.15 - i * 0.15
            label(left, s, slider.label, (0.1, y + 0.03), scale=0.034, font=s.semibold)
            widget = DirectSlider(
                parent=left, range=(-1, 1), value=0, pageSize=0.1, pos=(0.38, 0, y - 0.03), scale=0.26,
                frameSize=(-1, 1, -0.02, 0.02), frameColor=s.color("button", 1.0),
                thumb_relief=DGG.FLAT, thumb_frameSize=(-0.05, 0.05, -0.1, 0.1),
                thumb_frameColor=s.color("accent"), command=self._on_slider, extraArgs=[slider.id])
            self.sliders[slider.id] = widget

    def _build_categories(self):
        s, right = self.style, self.anchor("a2dRightCenter")
        self.category_buttons = {}
        for i, (cat, text) in enumerate(CATEGORIES):
            self.category_buttons[cat] = PillButton(right, s, text, lambda c=cat: self._set_category(c),
                                                    (-1.26, 0.5 - i * 0.105), size=(0.28, 0.08), text_scale=0.031)
        card(right, s, -1.1, 0.72, 1.05, 1.44, color="glass", alpha=0.88, radius=0.04)
        self.grid_title = label(right, s, "", (-1.05, 0.63), scale=0.042, font=s.bold)
        self.grid = ItemGrid(self.app, right, s, (-1.055, 0.57), self._on_pick)

    def _build_household(self):
        s = self.style
        self.household = self.anchor("a2dBottomLeft")
        label(self.household, s, "FOYER", (0.08, 0.27), scale=0.026, color="accent", font=s.bold)
        self.remove_item = MenuItem(self.household, s, "Retirer ce membre", self._remove_member, (0.28, 0.27),
                                    scale=0.03)
        self.chips = []

    def _build_toolbar(self):
        s, bottom = self.style, self.anchor("a2dBottomCenter")
        card(bottom, s, -0.62, 0.17, 1.24, 0.11, color="glass", alpha=0.88, radius=0.055)
        PillButton(bottom, s, "<", lambda: self._rotate(-ROTATE_STEP), (-0.52, 0.115), size=(0.12, 0.075))
        PillButton(bottom, s, "Aléatoire", self._randomize, (-0.27, 0.115), size=(0.3, 0.075), text_scale=0.032)
        PillButton(bottom, s, "Annuler", self._undo, (0.05, 0.115), size=(0.26, 0.075), text_scale=0.032)
        PillButton(bottom, s, "Rétablir", self._redo, (0.33, 0.115), size=(0.26, 0.075), text_scale=0.032)
        PillButton(bottom, s, ">", lambda: self._rotate(ROTATE_STEP), (0.52, 0.115), size=(0.12, 0.075))

        bottom_right = self.anchor("a2dBottomRight")
        PillButton(bottom_right, s, "Valider la famille", self._validate, (-0.3, 0.115), size=(0.46, 0.1),
                   kind="primary", text_scale=0.038)
        self.quit_btn = PillButton(bottom_right, s, "Quitter", self._quit, (-0.3, 0.24), size=(0.46, 0.075),
                                   text_scale=0.032)

    def _bind_inputs(self):
        self.accept("escape", self._quit)
        self.accept("wheel_up", lambda: self.grid.scroll(-1))
        self.accept("wheel_down", lambda: self.grid.scroll(1))
        self.accept("control-z", self._undo)
        self.accept("control-y", self._redo)
        self.accept("mouse1", self._start_drag)
        self.accept("mouse1-up", self._stop_drag)
        self.add_task(self._update, "cas-update")

    def _build_missing_assets(self):
        s, root = self.style, self.anchor()
        card(root, s, -0.8, 0.3, 1.6, 0.6, color="glass", alpha=0.94, radius=0.04)
        label(root, s, "Contenus du créateur introuvables", (0, 0.15), scale=0.05, font=s.bold, align="center")
        label(root, s, "Génère-les dans Blender avec tools/blender/build_cas_assets.py", (0, 0.06),
              scale=0.034, color="text_muted", align="center")
        PillButton(root, s, "Retour", self._back_to_menu, (0, -0.15))
        self.accept("escape", self._back_to_menu)

    # ================================================================ état
    @property
    def look(self) -> Appearance:
        return self.members[self.current]

    def _load_member(self):
        """Affiche le membre courant : modèle 3D, champs, curseurs, foyer."""
        self.first_entry.enterText(self.look.first_name)
        for slider_id, widget in self.sliders.items():
            widget["value"] = self.look.sliders.get(slider_id, 0.0)
        self._refresh_all()

    def _refresh_all(self):
        self.view.apply(self.look)
        for sex, button in self.sex_buttons.items():
            button.bg.setColorScale(*(self.style.color("primary") if sex == self.look.sex else (1, 1, 1, 1)))
        for cat, button in self.category_buttons.items():
            button.bg.setColorScale(*(self.style.color("primary") if cat == self.category else (1, 1, 1, 1)))
        self._refresh_grid()
        self._refresh_household()

    def _change(self, mutate, action=None):
        """Toute modification passe par ici : historique d'annulation par membre."""
        if action is None or action != self._last_action:
            self.undo[self.current].append(self.look.to_dict())
            self.redo[self.current].clear()
        self._last_action = action
        mutate(self.look)
        self._refresh_all()

    # ================================================================ grille de contenus
    def _entries(self):
        sex, cat = self.look.sex, self.category
        if cat == "skin":
            return [GridEntry(s.id, "", color=s.color) for s in self.catalog.skins_for(sex)]
        if cat == "eyes":
            return [GridEntry(e.id, "", color=e.color) for e in self.catalog.eyes]
        entries = [GridEntry(None, OPTIONAL[cat])] if cat in OPTIONAL else []
        return entries + [GridEntry(i.id, i.label, thumb=i.thumb) for i in self.catalog.items(cat, sex)]

    def _selected_value(self):
        return {"skin": self.look.skin, "eyes": self.look.eyes}.get(self.category, getattr(self.look, self.category, None))

    def _refresh_grid(self):
        title = dict(CATEGORIES)[self.category]
        self.grid_title.setText(title)
        entries = self._entries()
        if [e.id for e in entries] != [e.id for e in self.grid.entries]:
            self.grid.show(entries, self._selected_value())
        else:
            self.grid.select(self._selected_value())

    def _set_category(self, cat):
        self.category = cat
        self._refresh_all()

    def _on_pick(self, value):
        self._change(lambda look: setattr(look, self.category, value))

    def _on_slider(self, slider_id):
        value = round(float(self.sliders[slider_id]["value"]), 3)
        if abs(self.look.sliders.get(slider_id, 0.0) - value) > 1e-3:
            self._change(lambda look: look.sliders.__setitem__(slider_id, value), action=("slider", slider_id))

    def _set_sex(self, sex):
        if sex == self.look.sex:
            return
        name = self.look.first_name

        def mutate(look):
            new = Appearance.random(self.catalog, sex, self.rng)
            new.first_name = name if name not in FIRST_NAMES[look.sex] else new.first_name
            look.__dict__.update(new.__dict__)
        self._change(mutate)
        self._load_member()

    # ================================================================ actions de la barre
    def _randomize(self):
        name = self.look.first_name
        self._change(lambda look: look.__dict__.update(
            Appearance.random(self.catalog, look.sex, self.rng).__dict__, first_name=name))
        self._load_member()

    def _undo(self):
        self._step(self.undo, self.redo)

    def _redo(self):
        self._step(self.redo, self.undo)

    def _step(self, source, target):
        if source[self.current]:
            target[self.current].append(self.look.to_dict())
            self.members[self.current] = Appearance.from_dict(source[self.current].pop())
            self._last_action = None
            self._load_member()

    def _rotate(self, degrees):
        self.view.actor.setH(self.view.actor.getH() + degrees)

    # ================================================================ foyer
    def _refresh_household(self):
        for chip in self.chips:
            chip.removeNode()
        self.chips = []
        s = self.style
        for i, member in enumerate(self.members):
            x = 0.08 + i * 0.13
            node = self.household.attachNewNode(f"chip{i}")
            if i == self.current:
                card(node, s, x - 0.01, 0.21, 0.13, 0.13, color="text", alpha=1.0, radius=0.065)
            card(node, s, x, 0.2, 0.11, 0.11, color=CHIP_COLORS[i % len(CHIP_COLORS)], alpha=1.0, radius=0.055)
            initial = (member.first_name[:1] or "?").upper()
            label(node, s, initial, (x + 0.055, 0.128), scale=0.05, font=s.black, align="center", shadow=False)
            button = PillButton(node, s, "", lambda idx=i: self._select_member(idx), (x + 0.055, 0.145),
                                size=(0.11, 0.11))
            button.bg.hide()
            self.chips.append(node)
        if len(self.members) < MAX_MEMBERS:
            x = 0.08 + len(self.members) * 0.13
            node = self.household.attachNewNode("chip-add")
            PillButton(node, s, "+", self._add_member, (x + 0.055, 0.145), size=(0.11, 0.11), text_scale=0.06)
            self.chips.append(node)
        self.remove_item.button["state"] = DGG.NORMAL if len(self.members) > 1 else DGG.DISABLED

    def _select_member(self, index):
        self._sync_first_name()
        self.current = index
        self._last_action = None
        self._load_member()

    def _add_member(self):
        self._sync_first_name()
        self.members.append(Appearance.random(self.catalog, rng=self.rng))
        self.undo.append([])
        self.redo.append([])
        self._select_member(len(self.members) - 1)

    def _remove_member(self):
        if len(self.members) <= 1:
            return
        for lst in (self.members, self.undo, self.redo):
            del lst[self.current]
        self.current = min(self.current, len(self.members) - 1)
        self._load_member()

    # ================================================================ boucle & validation
    def _sync_first_name(self):
        name = self.first_entry.get().strip()
        if name and name != self.look.first_name:
            self.look.first_name = name
            return True
        return False

    def _update(self, task):
        if self._sync_first_name():
            self._refresh_household()
        if self._drag_x is not None and self.app.mouseWatcherNode.hasMouse():
            x = self.app.mouseWatcherNode.getMouseX()
            self.view.actor.setH(self.view.actor.getH() + (x - self._drag_x) * 180)
            self._drag_x = x
        return task.cont

    def _start_drag(self):
        if self.app.mouseWatcherNode.hasMouse():
            self._drag_x = self.app.mouseWatcherNode.getMouseX()

    def _stop_drag(self):
        self._drag_x = None

    def _validate(self):
        self._sync_first_name()
        family = self.family_entry.get().strip()
        if not family:
            self.error.setText("Donne un nom à ta famille pour continuer.")
            return
        for member in self.members:
            member.first_name = member.first_name or self.rng.choice(FIRST_NAMES[member.sex])
        save = save_system.create_save(family, [m.to_dict() for m in self.members])
        from afrilife.screens.play import Play
        self.app.show(Play, save)

    def _quit(self):
        if not self._confirm_quit:  # 1er appui : demande de confirmation
            self._confirm_quit = True
            self.quit_btn.set_text("Quitter sans enregistrer ?")
            return
        self._back_to_menu()

    def _back_to_menu(self):
        from afrilife.screens.main_menu import MainMenu
        self.app.show(MainMenu)

    def destroy(self):
        super().destroy()
        if hasattr(self, "view"):
            self.view.destroy()
            stage = self.app.stage
            stage.framing = "menu"
            stage.hero.show()
