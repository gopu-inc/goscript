# GS Desktop

GS Desktop est le premier IDE graphique Goscript, écrit en GoScript avec Rt
et Qt6. Il fournit un éditeur de script, l'ouverture et l'enregistrement de
fichiers `.gjs`, un explorateur affichant le contenu du dossier projet, une
commande d'exécution et un shell intégré.

## Lancer depuis le dépôt

Prérequis : compiler Goscript et installer les dépendances de développement
Qt6 Widgets. À la racine du dépôt :

```sh
make gs-desktop
```

Le bouton **Exécuter** enregistre le fichier courant puis lance `gd <fichier>`
dans le shell intégré. Le terminal est un shell persistant avec entrée et
sortie, mais ne fournit pas encore de pseudo-terminal pour les programmes
interactifs plein écran.

Le bouton **Créer l'application** construit un paquet `.deb` autonome pour le
projet actif. Il inclut son propre runtime `gd` et la bibliothèque standard;
aucune installation séparée de GoScript n'est requise sur la machine cible.
Le format `.deb` s'adresse aux distributions Linux basées sur Debian.

Le bouton **Compiler natif** crée un exécutable machine pour l'ordinateur qui
fait la compilation. Il utilise l'API GoScript `compiler::compile_native` et le
compilateur C `cc` installé sur cette machine. Ce backend couvre actuellement
un sous-ensemble du langage (fonctions et valeurs `int`/`bool`, conditions,
boucles `while`, retours et impression simple); il ne compile pas encore les
imports, structures, appels au runtime ou cibles Windows. Voir
[la documentation de compilation](app-builds.md).

Le thème par défaut est **Noir + néo bleu**, avec un fond noir, du texte blanc
et un accent bleu ciel. Graphite, Menthe et Liquid Glass restent disponibles.

Les boutons **VS Code**, **PyCharm** et **IntelliJ** ouvrent le projet courant
avec les commandes locales `code`, `pycharm` et `idea`. Elles doivent être
installées et présentes dans le `PATH`. Le champ Marketplace ouvre la recherche
officielle VS Code; **Installer** délègue l'installation à `code
--install-extension éditeur.extension`. Les extensions VS Code ne sont pas des
plugins GoScript: leur exécution et leur compatibilité restent gérées par VS
Code.

L'explorateur affiche les dossiers imbriqués du projet. Double-clique sur un
dossier pour le développer ou le réduire; sélectionne-le puis choisis **Ouvrir**
pour en faire le projet actif. Les nouveaux fichiers et dossiers
sont créés dans le dossier sélectionné. Certaines fonctionnalités, comme le
débogueur et les cibles de compilation Windows/macOS, restent à construire.
