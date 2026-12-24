# GoscriptOS

Voir [la conception](CONCEPTION.md) pour la vision, l’architecture proposée et les étapes vers un système autonome.

Première version expérimentale d’un environnement système écrit en Goscript.
Le terminal, les commandes et les fichiers virtuels sont définis dans
`main.gjs`. Les entrées du terminal passent par la primitive `gs_read_line()`
de l’interpréteur.

## Démarrer

Depuis la racine du dépôt, après compilation de `gd` avec `make` si nécessaire :

```sh
./build/bin/gd goscriptOS/main.gjs
```

Tape `help` pour afficher les commandes. Avec `edit`, tu peux modifier
`note.txt`, puis lire son contenu avec `cat`. Les fichiers restent en mémoire
pendant la session et sont réinitialisés au prochain lancement. Une ligne vide
quitte également le terminal, car la primitive de lecture renvoie une chaîne
vide en fin d’entrée.

## Vérifier la syntaxe

```sh
./build/bin/gd --check goscriptOS/main.gjs
```

## Portée actuelle

GoscriptOS fonctionne dans un processus hébergé par `gd`, qui dépend lui-même
du système et du runtime natifs. Cette version ne produit pas d’image amorçable
et ne gère pas directement le matériel. Pour viser un système autonome, il
faudra choisir une architecture et développer les capacités de compilation et
de démarrage nécessaires. Les prochaines étapes possibles sont de séparer le
terminal et le stockage en modules Goscript, puis d’ajouter la persistance.
