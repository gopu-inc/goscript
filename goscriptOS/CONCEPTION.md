# Conception de GoscriptOS

## Vision

GoscriptOS est un système expérimental dont le noyau, les services et les applications sont écrits en Goscript. La première étape reste un environnement hébergé. L’objectif à terme est un système autonome démarrant sur une machine virtuelle.

## Que signifie 100 % Goscript ?

Le code source du système et de ses applications doit être en Goscript. Le compilateur peut être écrit dans un autre langage pendant la transition. Le démarrage dépend aussi des conventions du matériel. Si une partie exige du code spécifique à l’architecture, il faudra déterminer si Goscript peut l’exprimer ou reconnaître explicitement cette exception. Une image autonome entièrement issue de sources Goscript reste un objectif à valider.

## Organisation proposée

| Partie | Rôle |
| --- | --- |
| Noyau | Coordonne les ressources et le cycle de vie des tâches. |
| Mémoire | Gère l’allocation et la durée de vie des données. |
| Ordonnanceur | Organise l’exécution des tâches. Une première version peut être coopérative. |
| Entrées et sorties | Présente le clavier, l’affichage et le stockage à travers des interfaces communes. |
| Fichiers | Fournit une arborescence et les opérations de lecture et d’écriture. |
| Terminal | Lit les commandes et affiche leurs résultats. |
| Applications | Utilisent les services du système pour fournir des outils à l’utilisateur. |

Ces frontières sont des propositions de modules. Leur mise en œuvre dépend des capacités réelles du langage et du compilateur.

## Trajectoire

1. **0.1, prototype existant** : terminal hébergé, commandes et note en mémoire.
2. **0.2, système modulaire** : séparer terminal et fichiers virtuels en modules Goscript. Ajouter des tests de commandes et de fichiers.
3. **0.3, environnement persistant** : définir un format de stockage et sauvegarder les fichiers entre les sessions hébergées.
4. **Étude du compilateur** : déterminer les besoins en génération de code autonome, représentation mémoire et démarrage. Vérifier les dépendances au runtime actuel avant de choisir la cible.
5. **Premier démarrage autonome** : choisir une architecture et une machine virtuelle, puis obtenir un affichage minimal et une interaction élémentaire.
6. **Système utilisable** : ajouter progressivement stockage, tâches et applications sur la cible retenue.

## Critères de réussite

Le prototype hébergé doit permettre de lancer le terminal et de tester ses commandes. Le jalon autonome sera atteint lorsqu’une image démarrera dans la machine virtuelle choisie sans processus hôte `gd` et affichera une invite interactive. La provenance des sources de chaque composant sera documentée pour mesurer l’objectif de 100 % Goscript.

## Décisions ouvertes

Le choix de l’architecture cible, le modèle mémoire et la stratégie de compilation restent à établir. La persistance et le graphisme peuvent attendre le premier terminal autonome. Pour commencer, privilégier une interface texte simple et des modules faciles à tester.
