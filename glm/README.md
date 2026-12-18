# Régression linéaire Goscript

Ce premier modèle entraîne une couche dense `2 -> 1` avec les APIs `nn` et
`tensor`. Le générateur produit un dataset JSONL déterministe de 100 000 lignes
avec la cible :

```text
y = 2*x - 1.5*z + 0.75
```

Les données et le modèle entraîné sont générés localement et ne sont pas
commités.

Depuis la racine du dépôt :

```bash
./build/bin/gd glm/generate_dataset.gjs
./build/bin/gd glm/train.gjs
```

Le script d’entraînement affiche la perte MSE, exécute une prédiction tensorielle
sur `(x=0.25, z=0.5)` (cible attendue `0.5`) et sauvegarde `glm/linear.gsm`.
