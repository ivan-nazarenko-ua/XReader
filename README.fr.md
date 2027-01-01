<img src="resources/icon.svg" width="96" align="right" alt="">

# XReader

[Українська](README.md) | [English](README.en.md) | **Français**

Un lecteur portable de livres au format `.txt` pour Windows. Il ne nécessite aucune installation, fonctionne depuis une clé USB et retient où vous vous êtes arrêté dans chaque livre.

- une bibliothèque avec la progression de lecture ;
- des profils d'apparence : couleurs, tailles de police, image de fond ;
- un profil propre à chaque livre ;
- un balisage simple : titres, citations, surlignage ;
- l'export en HTML ;
- une interface en ukrainien, en anglais et en français.

![Un livre dans la fenêtre de lecture](docs/book-fr.jpg)

![La fenêtre principale de XReader](docs/main-fr.png)

## Configuration requise

- **Uniquement Windows 10 ou 11, 64 bits.** Le programme ne fonctionne pas sous Linux ni macOS.
- **Microsoft Edge WebView2 Runtime.** Il est inclus dans Windows 11 et déjà présent sur la plupart des ordinateurs sous Windows 10. S'il manque, le programme vous le signalera ; il se télécharge gratuitement [sur le site de Microsoft](https://developer.microsoft.com/microsoft-edge/webview2/).

## Démarrage

Téléchargez l'archive de la [dernière version](../../releases/latest), décompressez-la où vous voulez, par exemple sur une clé USB, puis lancez `XReader.exe`. Déplacez le dossier entier et pas seulement le `.exe` : les autres fichiers sont également nécessaires.

Le dossier doit être accessible en écriture, sinon les réglages et la progression ne seront pas enregistrés. Évitez donc `Program Files`.

Le programme n'est pas signé numériquement et il est compilé avec MinGW ; sous Windows, il peut donc déclencher une fausse alerte de Windows Defender (Microsoft Defender) ou de SmartScreen. Cela ne signifie pas qu'il contient un virus : son code source est ouvert et vous pouvez le compiler vous-même.

Pour éviter la fenêtre de SmartScreen, avant d'extraire l'archive téléchargée, faites un clic droit dessus, ouvrez **Propriétés**, cochez **Débloquer** en bas de l'onglet **Général**, puis cliquez sur **OK**. Ne le faites que si vous avez téléchargé l'archive depuis la page de ce projet.

## Lecture

1. Cliquez sur **Choisir un fichier…** et sélectionnez un livre.
2. Cliquez sur **Lire**.

Le livre s'ouvre là où vous vous étiez arrêté ; un livre nouveau ou terminé s'ouvre au début. L'encodage (UTF-8, UTF-16 ou Windows-1251) est détecté automatiquement.

Dans la fenêtre du livre :

| Action | Résultat |
|---|---|
| Double-clic ou `F11` | activer ou désactiver le plein écran |
| `Échap` | quitter le plein écran |
| `Début` (`Home`) | aller au début du livre, à la table des matières |
| Clic droit | menu avec la commande d'export |

Sous le titre du livre se trouve la table des matières : la liste de tous les titres de chapitres. Cliquez sur une entrée pour aller au chapitre. Un livre sans chapitres n'a pas de table des matières.

### Bibliothèque

Un livre apparaît dans la bibliothèque après le premier clic sur **Lire** ou avec le bouton **Ajouter…**. Les derniers livres lus sont en haut.

- **Un simple clic** sélectionne le livre.
- **Un double-clic** l'ouvre.
- **Ajouter…** ajoute un ou plusieurs livres d'un dossier sans les ouvrir. Maintenez Ctrl ou Maj pour sélectionner plusieurs fichiers.
- **Supprimer** retire le livre de la bibliothèque avec sa progression. Le fichier du livre reste à sa place.

Un livre est considéré comme terminé (100 %) lorsque son dernier paragraphe est visible. Si le fichier a été déplacé ou supprimé, le livre porte la mention « fichier introuvable ».

### Titre du livre

En général, le titre est la première ligne qui commence par un seul `#`. S'il n'y en a pas, le nom du fichier est utilisé.

Si le titre est simplement la première ligne du livre, cochez **Première ligne comme titre** : le programme prendra la première ligne contenant des lettres ou des chiffres. Ce réglage est propre à chaque livre.

## Profils

Un profil est un ensemble de couleurs, de tailles de police et une image de fond. Toutes les modifications sont enregistrées immédiatement. **Nouveau…** crée une copie du profil actuel.

- **Image de fond :** JPG ou PNG. Le programme en garde sa propre copie, vous pouvez donc supprimer l'original.
- **Voile sur l'image :** un fond translucide entre l'image et le texte, utile lorsqu'une image très colorée gêne la lecture. Sa couleur et son opacité sont réglables.

  ![Le voile est désactivé à gauche et activé à droite](docs/layer-fr.jpg)

- **Effets :** **Ombre des titres** s'applique au titre du livre et à ceux des chapitres, **Ombre du texte** au texte, aux citations et à la table des matières. L'aspect des ombres est défini dans `styles.css`.
- **Réinitialiser** rétablit les couleurs ou les tailles de police par défaut.

### Un profil pour un livre

Un livre sans profil propre s'ouvre avec celui qui est sélectionné dans le programme. Pour changer cela, sélectionnez le livre et le profil voulu, puis cliquez dans le cadre « Livre » sur :

- **Associer l'actuel** – le livre s'ouvrira toujours avec ce profil ;
- **Appliquer l'actuel** – seulement pour cette fois, jusqu'à la sélection d'un autre livre ;
- **Dissocier** – le livre suivra de nouveau le profil actuel du programme. Ce bouton apparaît lorsque le profil associé est justement celui qui est sélectionné.

## Balisage

Dans le texte d'un livre, vous pouvez utiliser :

```text
# Titre du livre
## Chapitre
Un paragraphe ordinaire avec du **texte surligné**.
'''
Une citation d'un
ou plusieurs paragraphes.
'''
```

- La première ligne avec un seul `#` est le titre du livre ; toutes les autres lignes avec `#` sont des sous-titres, qui forment la table des matières.
- Le surlignage et la citation durent jusqu'au prochain marqueur identique, même sur plusieurs paragraphes.
- `***` reste du texte ordinaire : les séparateurs de scènes sont préservés.
- Les lignes vides ne sont pas affichées.
- Les balises HTML sont supprimées ; tout autre texte entre chevrons est conservé.

Le programme ne modifie jamais les fichiers de vos livres.

## Export en HTML

Faites un clic droit dans la fenêtre du livre, choisissez **Exporter le livre…**, puis l'emplacement. Vous obtenez une page à l'apparence identique, lisible dans n'importe quel navigateur. S'il y a une image de fond, une copie est placée à côté : gardez les deux fichiers ensemble.

## Où sont les données

Tout se trouve dans le dossier du programme : les réglages, la bibliothèque et la progression dans `settings.json`, les images dans `resources`. Le programme ne laisse sur l'ordinateur ni fichiers ni entrées de registre qui lui soient propres.

Pour passer à une nouvelle version, remplacez les fichiers du programme, mais conservez `settings.json` et le dossier `resources`.

Pour affiner l'apparence, vous pouvez modifier `styles.css` et `container.html` à côté du programme. Les couleurs et les tailles de police de `styles.css` sont les valeurs par défaut : le premier profil les reçoit et **Réinitialiser** les rétablit. Les profils existants ne changent pas. En cas de problème, supprimez ces fichiers : le programme rétablira les versions par défaut.

## Compilation

Il faut Qt 6.12 pour MinGW, CMake et Ninja. Voici les commandes pour Git Bash, avec Qt installé dans `C:\Qt` :

```sh
export PATH=/c/Qt/Tools/mingw1510_64/bin:/c/Qt/6.12.1/mingw_64/bin:/c/Qt/Tools/CMake_64/bin:/c/Qt/Tools/Ninja:$PATH
cmake -S . -B build/release -G Ninja -DCMAKE_BUILD_TYPE=Release \
  -DCMAKE_CXX_COMPILER=C:/Qt/Tools/mingw1510_64/bin/g++.exe -DCMAKE_PREFIX_PATH=C:/Qt/6.12.1/mingw_64
cmake --build build/release
ctest --test-dir build/release --output-on-failure
cmake --build build/release --target portable
```

Le programme prêt à l'emploi se trouvera dans `dist/XReader`.

## Licences

- XReader – [MIT](LICENSE).
- Qt, WebView2 et les autres composants ont leurs propres licences : [liste et textes](licenses/README.md).
