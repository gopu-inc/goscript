# Faire reconnaître Goscript par GitHub

La barre « Languages » de GitHub est calculée par **github-linguist/linguist**.
Elle ne connaît que les langages présents dans sa base : le `.gitattributes`
du dépôt ne peut pas en créer un nouveau. `linguist-language=Goscript` est
donc ignoré tant que Goscript n'est pas dans Linguist.

## Ce qui est déjà fait dans ce dépôt
- `.gitattributes` : `*.gjs`, `*.gos` et `*.gscript` sont déclarés
  `linguist-language=Goscript` et `linguist-detectable`. Ces règles ne peuvent
  pas créer le langage dans GitHub Linguist; elles seront prises en compte
  lorsque Linguist connaîtra Goscript.
- Grammaire TextMate : `syntaxes/goscript.tmLanguage.json`
  (`scopeName: source.goscript`).
- Licence Apache-2.0 à la racine du dépôt.
- Parseurs Bison générés en Java et en C++ supprimés : c'étaient eux qui
  faisaient apparaître « Java » et « C++ » dans la barre.

## Ce qu'il reste à faire pour l'ajout upstream
1. **Usage** : Linguist ajoute les langages/extensions lorsqu'il existe
   suffisamment d'usage public sur GitHub. Vérifier les critères à jour dans
   [CONTRIBUTING.md](https://github.com/github-linguist/linguist/blob/main/CONTRIBUTING.md)
   et fournir une recherche GitHub démontrant cet usage.
2. **Conflit `.gjs`** : vérifier son attribution actuelle dans
   `languages.yml`; si elle est déjà associée à un autre langage, proposer
   `.gos` comme extension principale et une heuristique de désambiguïsation.
3. **Exemples** : ajouter de vrais programmes sous `samples/Goscript/` dans
   Linguist.
4. **Grammaire** : référencer ce dépôt dans `vendor/README.md` et lancer
   `script/add-grammar https://github.com/gopu-inc/goscript`.
5. Ajouter l'entrée de [languages-entry.yml](./languages-entry.yml) dans
   `languages.yml`, générer l'identifiant avec `script/update-ids`, puis
   ouvrir une pull request selon le modèle Linguist.

## En attendant
Pour d'autres dépôts, les utilisateurs peuvent ajouter ces lignes à leur
`.gitattributes` :

```gitattributes
*.gos linguist-language=Goscript linguist-detectable
*.gjs linguist-language=Goscript linguist-detectable
*.gscript linguist-language=Goscript linguist-detectable
```

Elles ne prendront effet qu'après l'ajout de Goscript à Linguist. La coloration
syntaxique de GitHub nécessite aussi que sa grammaire TextMate soit acceptée
dans Linguist; une grammaire présente uniquement dans ce dépôt ne configure pas
les autres dépôts GitHub.
