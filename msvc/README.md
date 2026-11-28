# Build Visual Studio (Windows 11, x64)

## Utilisation

1. Ouvrir `TuxedoSSH.sln` dans Visual Studio (testé avec VS 2026, toolset v145).
2. Choisir la configuration `Release` ou `Debug` avec la plateforme `x64`.
3. `Générer > Générer la solution` (ou `F7`).

Le résultat est dans `x64\Release\` (ou `x64\Debug\`) : `tuxssh.exe` seul.
L'icône Windows (ICO) et le PNG utilisé par FLTK sont **intégrés au binaire** :
aucune DLL libssh2 / OpenSSL / zlib et aucun fichier `SmartTuxSSH.png` ne sont
nécessaires à côté de l'exécutable.

Les profils, réglages et clés sont lus/écrits dans
`%USERPROFILE%\.config\tuxssh\` (pas dans l'ancien dossier `tuxssh-pc`).

L'interface est traduite en anglais, français, espagnol, allemand, italien,
portugais, arabe et chinois via des catalogues GNU gettext embarqués
(`po/*.mo`). Le choix se fait dans `Réglages > Langue` (`Système` ou l'une de ces
langues) et est enregistré dans `settings.json`. `Système` suit `TUXSSH_LANG`,
`LANGUAGE`, `LC_ALL`, `LC_MESSAGES` ou `LANG`, puis la langue de l'interface
Windows si aucune de ces variables n'est définie.

En ligne de commande, depuis un « Developer Command Prompt for VS » :

```bat
msbuild TuxedoSSH.sln /p:Configuration=Release /p:Platform=x64 /m
```

L'exécutable accepte aussi une connexion en paramètre, par exemple :

```bat
x64\Release\tuxssh.exe "Prod"
x64\Release\tuxssh.exe ssh://alice@srv.example:2222 --password secret
```

`--help` et `--list` s'affichent dans une fenêtre FLTK scrollable contenant
l'intégralité du texte (pas de console attachée). Voir le `README.md` racine
pour toutes les options.

## Prérequis installés sur cette machine

| Dépendance | Emplacement |
| --- | --- |
| FLTK 1.4.5 (bibliothèques statiques MSVC x64) | `C:\fltk\1.4.5` |
| libssh2 1.11.1 statique MSVC x64 | `msvc\lib\libssh2.lib` |
| OpenSSL 3.0.0 (`libcrypto`) statique MSVC x64 | `msvc\lib\libcrypto_static.lib` |

Ces deux bibliothèques sont compilées avec la CRT dynamique release (`/MD`),
comme les bibliothèques FLTK release. Pour éviter de mélanger les CRT, la
configuration `Debug` utilise elle aussi `/MD` (avec informations de debug) et
les bibliothèques FLTK release : seul le niveau d'optimisation change.

## Ce que contient `msvc/`

- `TuxedoSSH.props` : chemins par défaut (surchargeables).
- `include/libssh2.h` : en-tête public libssh2 (copié de MSYS2 1.11.1, licence BSD incluse).
  Les en-têtes MSYS2 ne peuvent pas être inclus directement car ils écrasent
  `corecrt.h` / `winnt.h` de MSVC.
- `include/openssl/sha.h` : shim minimal déclarant uniquement `SHA256()`,
  seule fonction OpenSSL utilisée par le code.
- `lib/libssh2.lib` : libssh2 1.11.1 statique (backend OpenSSL, compression zlib désactivée).
- `lib/libcrypto_static.lib` : OpenSSL 3.0.0 statique.
- `appicon.ico` : icône multi-tailles (16/32/48/64/128/256) générée depuis
  `SmartTuxSSH.png` (images PNG dans le conteneur ICO, format accepté par Windows Vista+).
- `resource.h` / `TuxedoSSH.rc` : ressources Windows. Le projet définit
  `TUXSSH_EMBEDDED_PNG` pour que `src/ui/AppIcon.cpp` lise le PNG depuis la
  ressource `RCDATA` (`IDR_APP_PNG`) au lieu de `SmartTuxSSH.png` sur disque
  (avec repli sur le fichier).
  Le `Makefile` utilise le même script avec `windres` sous Windows ; sous Linux
  le PNG est lié par `ld -r -b binary`, ce qui génère les symboles
  `_binary_SmartTuxSSH_png_start` / `_binary_SmartTuxSSH_png_end`.

L'éditeur de liens ajoute `crypt32.lib` pour OpenSSL et `ws2_32.lib` pour
libssh2/les sockets. La compression zlib n'étant pas activée, `zlib1.dll` n'est
plus requise. Il n'y a plus d'événement post-build.

Pour régénérer l'ICO après une modification du logo :

```bat
magick SmartTuxSSH.png -background none -define icon:auto-resize=256,128,64,48,32,16 msvc\appicon.ico
```

L'`appicon.ico` fourni a été régénéré depuis `SmartTuxSSH.png` sans outil
externe (redimensionnement avec `System.Drawing` de .NET, puis images PNG
encapsulées dans le conteneur ICO) ; les six tailles 16/32/48/64/128/256 sont
présentes et valides. ImageMagick n'est nécessaire que pour régénérer l'ICO
plus tard.

## Personnaliser les chemins

Modifier `msvc/TuxedoSSH.props`, ou passer des propriétés à MSBuild :

```bat
msbuild TuxedoSSH.sln /p:FLTK_ROOT=D:\fltk\1.4.5 /p:STATIC_LIB_DIR=D:\libs\msvc-x64
```

La plateforme est limitée à `x64` car seules les bibliothèques FLTK x64 sont
installées.

## Régénérer les bibliothèques statiques

`libssh2.lib` a été généré avec CMake/Ninja (fournis avec Visual Studio) et le
compilateur MSVC, en le liant à l'en-tête et à la bibliothèque statique
OpenSSL 3.0.0 :

```bat
cmake -S libssh2-1.11.1 -B build-libssh2 -G Ninja ^
  -DCMAKE_BUILD_TYPE=Release -DBUILD_SHARED_LIBS=OFF -DBUILD_STATIC_LIBS=ON ^
  -DBUILD_EXAMPLES=OFF -DBUILD_TESTING=OFF -DENABLE_ZLIB_COMPRESSION=OFF ^
  -DCRYPTO_BACKEND=OpenSSL -DOPENSSL_ROOT_DIR=<openssl-msvc> ^
  -DOPENSSL_INCLUDE_DIR=<openssl-msvc>\include ^
  -DOPENSSL_CRYPTO_LIBRARY=<openssl-msvc>\lib\libcrypto_static.lib ^
  -DOPENSSL_SSL_LIBRARY=<openssl-msvc>\lib\libssl_static.lib ^
  -DCMAKE_INSTALL_PREFIX=<dest>
cmake --build build-libssh2 --config Release
cmake --install build-libssh2 --config Release
```

Il faut exécuter ces commandes dans un « Developer Command Prompt for VS » avec
`cmake.exe` et `ninja.exe` dans le `PATH`. Remplacer alors
`msvc\lib\libssh2.lib` par la bibliothèque produite.

`PlatformToolset` utilise `$(DefaultPlatformToolset)` : le projet s'adapte donc
au Visual Studio installé (v143 pour VS 2022, v145 pour VS 2026).
