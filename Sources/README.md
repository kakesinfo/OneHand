# One Hand sous Linux

Un point lumineux fixé sur une casquette pilote la vitesse de rotation du jeu. Le retour au centre arrête le mouvement. Le programme suit une position 2D, sans reconnaissance faciale ni estimation de pose 3D.

## Compilation et tests

Depuis la racine, avec CMake ≥ 3.20, un compilateur et une bibliothèque standard C++23, et les en-têtes Linux V4L2 et uinput.

```sh
cmake -S Sources -B /tmp/one-hand-build -DCMAKE_BUILD_TYPE=Release
cmake --build /tmp/one-hand-build
ctest --test-dir /tmp/one-hand-build --output-on-failure
cd /tmp/one-hand-build
./one-hand --list
```

Le test utilise des images synthétiques et un répertoire temporaire simulant l'apparition de DroidCam. Il ne crée aucune souris. Le programme affiche les déplacements calculés par défaut.

## Pixel 7 et DroidCam

Lancer le client DroidCam sur le PC et établir la connexion au téléphone. Le client doit exposer un périphérique vidéo V4L2 Linux. Une source uniquement visible dans OBS ou un flux réseau direct ne suffit pas.

```sh
./one-hand --watch
```

La liste de /sys/class/video4linux se met à jour chaque seconde en cas de changement. Arrêter avec Ctrl+C. Elle peut aussi contenir des nœuds de métadonnées ou de sortie. « inaccessible » indique un chemin absent ou sans accès en lecture et écriture. Choisir le nom affiché ou le chemin correspondant, par exemple avec **une** des commandes suivantes.

```sh
./one-hand --name DroidCam --wait
./one-hand --device /dev/video2 --threshold 210 --speed 600
```

Le nom partiel ignore la casse. En cas de doublon, utiliser le chemin. Sans sélection, le programme ouvre /dev/video0. L'option --wait attend l'apparition initiale du périphérique, y compris par chemin. Un périphérique virtuel peut déjà exister quand le téléphone est hors ligne. Après une erreur de capture, reconnecter le client et relancer. Le numéro peut changer.

## Calibration et utilisation

1. Cadrer un seul point lumineux sur fond sombre. Vérifier en simulation que les coordonnées suivent la tête. Ajuster --threshold (1 à 254, défaut 210) selon la luminosité. Une seule région de 9 à 1200 pixels doit être détectée, sans toucher un bord.
2. Garder la tête au centre pendant 20 images stables (tolérance de 4 pixels). Attendre « Calibré ». Décaler la tête pour vérifier les deux axes. La caméra est supposée frontale, sans effet miroir.
3. Après vérification, quitter avec Ctrl+C puis lancer par exemple `./one-hand --name DroidCam --speed 300 --live`. Refaire la calibration. Seul --live ouvre /dev/uinput, qui doit être accessible en écriture. La souris virtuelle agit sur toute la session. Ctrl+C ou SIGTERM quitte le programme.

La zone neutre vaut 5 pixels par axe. La vitesse augmente jusqu'à 80 pixels d'écart. --speed fixe le maximum par axe en unités relatives par seconde (1 à 2000, défaut 600). La sensibilité du jeu et l'accélération du bureau modifient le résultat.

Une perte, une ambiguïté, un saut supérieur à 60 pixels ou une interruption de plus de 150 ms suspend les déplacements et impose une nouvelle calibration automatique. Revenir au centre avant de stabiliser le point. Un reflet isolé ou une image figée réémise avec des horodatages récents peut tromper le suivi. Garder un moyen de quitter à portée de main.

## Compatibilité et références

Capture V4L2 MMAP monoplan, demande YUYV 640 × 480, accepte aussi YUV420, YVU420, NV12 et GREY. Les images doivent avoir un horodatage monotone ou temps réel de moins de 150 ms. Les flux compressés seuls et les pilotes sans horodatage exploitable ne conviennent pas. La résolution change la sensibilité. Certains jeux ignorent les souris virtuelles.

- OpenTrack, `ThirdParty/opentrack/tracker-pt/module/point_extractor.cpp` a inspiré le seuillage, les composantes connexes et le filtrage par taille. Ici le centre est pondéré par la luminance au-dessus du seuil.
- LinuxTrack, `ThirdParty/linuxtrack/src/webcam_driver.c` et `src/mickey/uinput_ifc.c` ont servi de références pour les tampons MMAP, la lecture de luminance et les événements REL_X, REL_Y, SYN_REPORT.

Implémentation autonome, sans compilation ni modification des deux dépôts.
