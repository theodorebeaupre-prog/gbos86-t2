# gbOS86 sur Mac Intel avec puce T2

Adaptation de [gbos-x86](https://github.com/linuxkid473/gbos-x86) pour le MacBook Pro 2018. Les correctifs ciblent le commit amont `c1026f1`.

- `boot/` contient la configuration GRUB utilisée pour lancer le noyau T2.
- `kernel/` contient les correctifs de démarrage et les changements de configuration de compilation. Le port s'appuie sur [t2linux](https://github.com/t2linux/linux-t2-patches).
- `installer/` contient les correctifs de l'installateur et le script de mise à jour rapide. Les fichiers `*.patch` s'appliquent à la racine du dépôt amont avec `git apply`.
- `trackpad/` contient le service de défilement à deux doigts et son test.
- `glowbar/` contient le rendu et les scripts de la Touch Bar.

Ce dépôt de sources nécessite une installation gbOS86 existante ou une image de base obtenue séparément. Les pilotes doivent correspondre au noyau démarré. La configuration GRUB attend un noyau intégré à l'image EFI. Le Wi-Fi Broadcom nécessite le micrologiciel Apple pour le modèle exact. Les images système et le micrologiciel restent à fournir localement.

Sur Linux x86-64, le test du défilement se lance avec `cc -O2 -Wall -Wextra trackpad/test-scroll.c -o /tmp/test-scroll && /tmp/test-scroll`. Le démarrage du bureau sur le MacBook Pro a été confirmé. La dernière version du défilement et la sortie de veille restent à valider sur le Mac.
