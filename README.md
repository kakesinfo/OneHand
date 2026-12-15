# One Hand

Jouer d’une main sous Linux en pilotant la vue du jeu par les rotations de la tête. Une webcam suffit, sans accessoire. Le traitement reste sur le PC.

## Démarrage

Avec DroidCam connecté sur `/dev/video0`, lancer la simulation avec aperçu OpenGL.

```sh
/tmp/one-hand-build/one-hand
```

Regarder le centre de l’écran jusqu’au cadre vert. Plus la tête s’écarte du centre, plus la vue tourne vite. Maintenir cet angle pour continuer à tourner et revenir dans le cercle bleu pour arrêter. **Espace** recalibre, **↑ ↓** règlent la vitesse, **← →** ajustent la zone neutre et **Échap** quitte.

Pour activer la souris après l’essai, relancer avec `/tmp/one-hand-build/one-hand --live`. Les mouvements sont suspendus si le suivi se perd.

Pour essayer le [prototype de suivi du regard](Sources/GUIDE.md#test-du-regard), lancer `/tmp/one-hand-build/one-hand --gaze`. Au premier essai, appuyer sur **Espace** et suivre deux fois les neuf cibles (calibration puis vérification automatique). Ce mode visuel ne commande jamais la souris. Les calibrations sont rechargées automatiquement depuis le fichier privé placé à côté de l’exécutable.

Après calibration, lancer [le mode combiné](Sources/GUIDE.md#mode-combiné) avec `/tmp/one-hand-build/one-hand --hybrid`. La tête commande les rotations continues et les yeux donnent une brève correction au centre. Ajouter `--live` pour jouer. **Espace** dans cette fenêtre suspend ou reprend la commande.

## Compilation

Prévoir C++23, CMake ≥ 3.20, OpenCV 5, SDL2, Cairo, OpenGL, pkg-config et les en-têtes Linux V4L2 et uinput.

```sh
cmake -S Sources -B /tmp/one-hand-build -DCMAKE_BUILD_TYPE=Release
cmake --build /tmp/one-hand-build
ctest --test-dir /tmp/one-hand-build
```

**OpenTrack** fournit les deux modèles nécessaires au suivi facial, `head-localizer.onnx` et `head-pose-0.5-small.onnx`. Ils doivent être présents dans `ThirdParty/opentrack/tracker-neuralnet/models/` et ne sont pas inclus dans Git.

**LinuxTrack** a servi de référence pour la capture V4L2 et les mouvements relatifs via uinput. Il n’est pas requis à l’exécution.

[Réglages, autres webcams et dépannage](Sources/GUIDE.md)
