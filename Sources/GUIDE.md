# Guide de réglage et de dépannage

1. Regarder le centre de l’écran dans une posture confortable. Le cadre jaune entoure la tête pendant 20 images stables, puis devient vert.
2. Tourner légèrement la tête à droite et à gauche, puis lever et baisser le menton. Le cercle bleu représente la zone neutre. Le repère jaune montre la direction de commande. Les angles H et V indiquent les écarts en degrés par rapport à la position calibrée. Les valeurs positives commandent la droite et le bas. Si nécessaire, relancer avec `--invert-x` ou `--invert-y`.
3. Revenir au centre pour arrêter le mouvement. Une rotation maintenue hors de la zone neutre produit un mouvement continu. Le suivi mesure l’orientation de la tête, indépendamment de la direction du regard.
4. Ajuster les réglages dans la fenêtre. Pour les conserver au lancement suivant, les reporter dans la commande.

| Touche dans la fenêtre | Action |
|---|---|
| Espace | Recalibrer en position confortable |
| ↑ / ↓ | Augmenter ou diminuer la vitesse par pas de 50 |
| ← / → | Réduire ou élargir la zone neutre par pas de 1° |
| Échap | Quitter |

La simulation est le mode par défaut. Après vérification du sens des mouvements, quitter la simulation. Pour activer la souris avec une vitesse initiale modérée, lancer par exemple

```sh
/tmp/one-hand-build/one-hand --live --speed 350 --deadzone 4
```

Seul `--live` ouvre /dev/uinput en écriture. La souris virtuelle agit sur toute la session. Les touches de la fenêtre nécessitent le focus. Garder le terminal accessible pour quitter avec Ctrl+C. Certains jeux ignorent les souris virtuelles. La sensibilité du jeu et l’accélération du bureau affectent le résultat.

- `--deadzone` règle le rayon de la zone neutre de 1 à 15° (3° par défaut). La vitesse dépend de la distance au centre, toutes directions confondues. Elle augmente linéairement jusqu’à 16° au-delà du cercle. Avec le réglage par défaut, un écart de 11° donne 50 % et 19° donne 100 %, même en diagonale. Le pourcentage apparaît dans la fenêtre. La commande suit directement la mesure, sans lissage temporel. Si la vue tremble au repos, élargir le cercle.
- `--speed` fixe la vitesse maximale totale en unités de souris par seconde de 1 à 2000 (600 par défaut).
- `--no-window` remplace l’aperçu OpenGL par les mesures brutes et les déplacements simulés dans le terminal.
- `--point` active l’ancien suivi d’un point lumineux de 9 à 1200 pixels. Dans ce mode ↑ et ↓ modifient le seuil de luminance (`--threshold`, 1 à 254, défaut 210). La zone neutre est de 5 pixels et la vitesse maximale est atteinte à 80 pixels. Les options angulaires et d’inversion concernent le mode facial.

En mode facial, la vitesse mesurée est répartie en petits déplacements toutes les 4 ms environ (250 Hz), indépendamment de la caméra. À faible vitesse, les fractions sont cumulées jusqu’à produire un déplacement entier. Le terminal affiche le total simulé depuis l’image précédente. La zone neutre et la perte du suivi annulent la commande dès leur détection. Sans nouvelle mesure, elle expire 150 ms après la capture, même si le traitement se bloque.

## Aperçu Full HD

Démarrer DroidCam avant One Hand. Vérifier la résolution active avec `v4l2-ctl -d /dev/video0 --get-fmt-video`. Sur le périphérique virtuel, One Hand lit directement le format fourni, par exemple YU12 1920 × 1080 ou 640 × 480. Le titre indique les dimensions reçues. Agrandir la fenêtre avant de calibrer. La vidéo en niveaux de gris remplit la place disponible en conservant ses proportions. Les éventuelles bandes et la barre d’état sont exclues des calculs de position.

Les neuf cibles et le test B utilisent toujours une grille de référence 640 × 480 projetée sur la vidéo. Un écart vertical de 20 unités correspond à 45 pixels de la source 1080p. Le détecteur recherche les yeux sur une région réduite à 256 pixels de large au maximum. Il revient ensuite à la capture native pour calculer les contrastes sur 32 × 16 valeurs par œil en HD (dès 1280 × 720), 16 × 8 en SD. À la fermeture de `--gaze`, le terminal indique la cadence et le temps de traitement moyen des images reçues par le rendu, hors attente caméra et affichage.

## Mode combiné

Après calibration dans `--gaze`, lancer la simulation, puis la quitter avant de lancer la seconde commande pour jouer.

```sh
/tmp/one-hand-build/one-hand --hybrid --device /dev/video0 --speed 600 --deadzone 3
/tmp/one-hand-build/one-hand --hybrid --device /dev/video0 --speed 600 --deadzone 3 --live
```

Le profil tête et regard compatible est lu sans écriture. Garder la tête centrée pendant 20 images. Hors du cercle bleu, la tête garde la priorité et sa vitesse habituelle, même si les yeux deviennent invisibles. La perte de tête ou une image de 150 ms arrête toute commande. La perte des yeux annule la correction oculaire.

Tête au neutre, fixer le centre pendant 150 ms jusqu’à « Yeux prêts ». Fixer ensuite une zone proche pendant au moins 100 ms. Le logiciel compare le regard brut et filtré et accepte un rayon de 50 à 150 pixels sur la grille logique 640 × 480. Une impulsion dure au plus 140 ms à 80 unités/s maximum. Revenir au centre (rayon de 32 px) pour réarmer. L’aperçu indique la commande et ses vitesses X/Y. Un élément d’interface dans cette zone peut provoquer une impulsion. Le résultat dépend de la sensibilité du jeu, de la position de la fenêtre lors de la calibration et du bruit de mesure.

**Espace** suspend ou reprend dans la fenêtre One Hand, **Échap** quitte. Ces touches demandent le focus. En jeu, revenir à la fenêtre avec **Alt+Tab**. Pour désactiver durablement les yeux, relancer sans `--hybrid`.

## Test du regard

```sh
/tmp/one-hand-build/one-hand --gaze --device /dev/video0
```

1. Agrandir la fenêtre avant la calibration. Éclairer le visage de face et vérifier que les deux points roses se placent sur les yeux.
2. Au premier essai, appuyer une fois sur **Espace**, puis suivre des yeux le seul anneau jaune de la grille 3 × 3. Garder la tête fixe. Chaque cible laisse une seconde pour viser, puis attend 20 mesures avec les deux yeux visibles et la tête à moins de 5° de la pose de référence. Les mesures atypiques sont rejetées selon leur distance au contraste médian. Si moins de 16 restent, la même cible est reprise automatiquement. Les neuf positions, coins compris, servent à calculer les deux axes.
3. En phase **2/2**, refixer les neuf cibles dans le même ordre. Le logiciel recueille de nouvelles mesures avec les mêmes contrôles et annonce si la correction est retenue. Seul le modèle final est enregistré au terme des deux passes. Les profils v1 existants restent utilisables. Appuyer sur **Espace** pour les refaire.
4. Le cadre de tête, la croix centrale, le cercle bleu et le vecteur jaune indiquent la commande simulée. La première ligne affiche les angles et le pourcentage de vitesse. Le suivi de tête reste visible si le regard se perd.
5. L’anneau vert estime la zone regardée dans l’aperçu. Pour vérifier, fixer successivement les bords sans chercher à suivre l’anneau vert. **Espace** recommence la calibration. **Échap** quitte.

Le terminal donne pour chaque cible le nombre de mesures conservées et les écarts types X et Y du regard estimé avant lissage, en pixels logiques. Une grande valeur indique une estimation dispersée. Les déplacements des zones détectées autour des yeux, les paupières, les mouvements de tête et du regard peuvent tous contribuer. Ce bilan réutilise les échantillons de calibration après rejet des aberrations. Il peut sous-estimer le bruit et ne valide pas indépendamment la précision.

La deuxième passe indique en pixels logiques 640 × 480 le décalage médian par axe (positif vers la droite et le bas) et la distance moyenne à chaque cible avant correction. Le bilan global donne le même poids aux neuf cibles. Pour la validation croisée, chaque cible est évaluée avec une correction calculée sur les huit autres. Le gain moyen doit atteindre 2 px et 5 %, avec au moins six cibles améliorées et aucune dégradation supérieure à 12 px. Le réglage global ajuste le décalage et l’échelle de chaque axe (±10 %, déplacement total limité à 48 px). Il vise les biais réguliers. Le bruit de fixation peut persister et la validation ne prédit pas la précision lors d’une autre séance.

Après calibration, appuyer sur **B** et fixer la croix jaune du bas sans bouger la tête. Le test attend une seconde puis affiche l’écart vertical médian de 15 mesures valides, en pixels de l’aperçu logique 640 × 480. « 20 px au-dessus » indique que le regard estimé descend 20 pixels trop peu. Appuyer à nouveau sur **B** pour répéter. La mesure utilise les estimations brutes et ne corrige jamais la calibration.

Le mode regard traite la caméra séparément de l’affichage OpenGL, qui vise 120 rendus/s selon la machine et l’écran. La vidéo conserve la cadence de la caméra. Seul l’anneau vert est animé entre deux mesures. Pour un grand écart, il amorce un petit mouvement puis accélère après confirmation. Chaque rendu avance de 36 pixels logiques au maximum. Cette transition ajoute un délai perceptible sur les grandes distances, surtout si la cadence de rendu baisse.

L’anneau disparaît dès la perte du regard ou l’expiration de l’image. Une interruption brève permet une reprise progressive. Après une perte prolongée, le repère réapparaît à la nouvelle position valide. Le test B reste calculé sur les mesures brutes. Aucun de ces réglages ne modifie la souris en jeu.

Pour reproduire les essais, lancer `ctest --test-dir /tmp/one-hand-build -V`. Le test OpenGL hors écran mesure les positions dessinées sur fond synthétique. Le test `gaze-filter` simule une caméra à 24 images/s et des rendus à 60 Hz, 120 Hz ou irréguliers. Il indique l’erreur RMS en pixels par rapport à la trajectoire, le pas maximal et le temps pour parcourir 90 % d’un saut de 440 pixels. Ces résultats ne mesurent pas la précision du regard réel.

## Calibration enregistrée

One Hand charge automatiquement le fichier privé `one-hand.calibration` à côté du véritable exécutable, habituellement `/tmp/one-hand-build/one-hand.calibration`. Le format version 1 regroupe les coefficients du regard, la pose de référence, le centre de tête et, si utilisé, le centre et le seuil du mode point. Chaque profil correspond au chemin et au nom du périphérique, aux dimensions, au format vidéo et aux inversions. Le réglage de vitesse et la zone neutre restent des options de lancement. Aucun enregistrement d’image ni de mesure individuelle. Le fichier est personnel, en permissions 0600, sans chiffrement. Il disparaîtra si le dossier de compilation temporaire est purgé.

Le centre est appris automatiquement lors du premier suivi de tête ou de point. Le mode regard est purement visuel et exclut `--live`. Il sauvegarde la grille et le centre ensemble après validation. **Espace** relance la calibration dans la fenêtre. Une session interrompue ou un signal trop faible laisse la calibration enregistrée intacte. Une nouvelle calibration valide remplace le fichier par renommage atomique. Au démarrage et après une perte, le contrôle attend 20 observations valides près du centre mémorisé avant de pouvoir émettre un mouvement.

Une configuration différente démarre sans réutiliser le mauvais profil. Une autre personne, une caméra déplacée ou une fenêtre redimensionnée ne sont pas reconnues automatiquement. Recalibrer si nécessaire. Si le fichier est corrompu, non privé ou de version inconnue, il est ignoré et conservé. Le déplacer avant de relancer pour permettre une nouvelle sauvegarde. Si le dossier est non inscriptible, le terminal avertit et les changements restent en mémoire.

## Perte du suivi et limites

L’aperçu affiche la luminance en niveaux de gris. Une détection insuffisante, une variation de plus de 25° entre deux mesures, une image trop ancienne ou une interruption de plus de 150 ms suspend les mouvements. La dernière image peut rester visible avec une alerte et sans repère. Reprendre la position neutre pour réactiver le suivi. Utiliser Espace si la reprise s’est faite de travers.

Cadrer une seule personne bien éclairée, de préférence de face. Le modèle sélectionne une tête sans vérifier son identité. Une autre personne, une occultation, un éclairage difficile ou une rotation extrême peuvent fausser les mesures. Les angles estimés au-delà de 65° horizontalement ou de 50° verticalement sont rejetés. Une image figée réémise avec un horodatage récent peut tromper le suivi.

## Choisir une caméra

```sh
/tmp/one-hand-build/one-hand --list
/tmp/one-hand-build/one-hand --watch
/tmp/one-hand-build/one-hand --name DroidCam --wait
/tmp/one-hand-build/one-hand --device /dev/video0 --wait
```

Ces commandes sont indépendantes. La liste provient de /sys/class/video4linux. Elle peut inclure des nœuds de sortie ou de métadonnées. « inaccessible » indique un chemin absent ou sans accès en lecture et écriture. La surveillance actualise la liste chaque seconde en cas de changement. Ctrl+C la termine. Le nom partiel ignore la casse. En cas de doublon ou de nom générique, choisir le chemin. L’option --wait attend l’apparition initiale du périphérique. Un périphérique virtuel peut déjà exister quand le téléphone est hors ligne. Après déconnexion, relancer si nécessaire.

Capture V4L2 MMAP monoplan. One Hand conserve le format courant des périphériques avec sortie vidéo et demande YUYV 640 × 480 aux autres caméras. YUV420, YVU420, NV12 et GREY sont également acceptés. Les images doivent avoir un horodatage monotone ou temps réel exploitable. Les flux compressés seuls et les sources uniquement visibles dans OBS ne conviennent pas.

Pour diagnostiquer un gel, après fermeture de One Hand, essayer `ffplay -f v4l2 -input_format yuv420p -video_size 640x480 /dev/video0` pour un flux YU12 de cette taille, en remplaçant 640x480 par 1920x1080 en Full HD. Quitter avec q. Un lien ADB actif ne garantit pas la publication des images sur le périphérique virtuel.

## Notes techniques

Le dossier `Sources/` regroupe le point d’entrée dans `src/main.cpp`, les en-têtes dans `include/` et les onze tests dans `test/`. CMakeLists.txt et ce guide restent à la racine de `Sources/`. Les commandes de compilation du README sont inchangées.

Le chemin absolu des modèles est fixé à la compilation. Conserver le dossier des modèles et recompiler après déplacement du projet. Le prétraitement et la convention de quaternion suivent le fichier `model_adapters.cpp` d’OpenTrack. Son extracteur `tracker-pt/module/point_extractor.cpp` a inspiré le mode point.

Les tests chargent les réseaux locaux et vérifient les rotations synthétiques, la calibration, la perte de suivi, les commandes, les repères OpenGL et la sélection de caméra. Ils n’ouvrent ni caméra ni souris. Le test graphique utilise le pilote SDL hors écran et le rendu logiciel Mesa.
