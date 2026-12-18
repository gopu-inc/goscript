# Rt — interface graphique Qt6 pour Goscript

Rt fournit une API GoScript de widgets Qt6. Les handles de widgets sont des
pointeurs natifs opaques ; les fonctions Rt les transportent comme des valeurs
`int`, sans que les programmes aient à les manipuler directement.

## Compilation et installation

Installer Qt6 Widgets et ses outils de développement (`qt6-base-dev` sur
Debian/Ubuntu), puis construire Rt avec :

```sh
make rt
```

`make install` installe également le module Qt natif. Pour le construire
séparément, utiliser `make install-rt`.

## Exemple

```gjs
import rt

let clicks = 0
fn clicked() {
    clicks = clicks + 1
}

rt::application()
let window = rt::window("Mon application", 640, 420)
let layout = rt::vbox()
let title = rt::label("Bonjour depuis Rt")
let button = rt::button("Continuer")

rt::set_class(button, "primary")
rt::add(layout, title)
rt::add(layout, button)
rt::set_layout(window, layout)
rt::set_gcss(window, "window { background-color: #20242b; } button.primary { color: white; }")
rt::on_click(button, clicked)
rt::show(window)
rt::exec()
```

## Composants

L'API comprend fenêtres et widgets, labels, boutons, champs et zones de texte
éditables, cases à cocher, listes déroulantes, sliders, barres de progression,
layouts verticaux/horizontaux/en grille, marges et espacements, zones de
défilement, shell intégré, dialogues d'ouverture/enregistrement de fichiers et
de choix de dossier, message d'information, timers, visibilité, tailles,
tooltips et noms d'objets.

GCSS accepte les règles de style Qt ainsi que les sélecteurs de widgets
`window`, `widget`, `button`, `label`, `input`, `textarea`, `checkbox`,
`combobox`, `slider`, `progress` et `scrollarea`. Les sélecteurs `#nom` ciblent
`set_name`; `.classe` cible `set_class`. Les propriétés `width` et `height`
sont traduites en dimensions minimales et maximales Qt.

Les callbacks GoScript sont invoqués sur le thread de l'application Qt et ne
reçoivent pas encore les arguments propres aux signaux Qt. Rt couvre les
composants courants mais ne reproduit pas encore toute l'étendue de PySide6.
Le shell intégré conserve son état entre commandes, mais n'utilise pas encore de
pseudo-terminal et ne prend donc pas en charge les interfaces terminal plein écran.
