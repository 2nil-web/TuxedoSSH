# Build Visual Studio (Windows 11, x64)

## Utilisation

1. Ouvrir `SshMaskFltk.sln` dans Visual Studio (testé avec VS 2026, toolset v145).
2. Choisir la configuration `Release` ou `Debug` avec la plateforme `x64`.
3. `Générer > Générer la solution` (ou `F7`).

Le résultat est dans `x64\Release\` (ou `x64\Debug\`) : `sshmask.exe` seul.
L'icône Windows (ICO) et le SVG utilisé par FLTK sont **intégrés au binaire** :
aucune DLL libssh2 / OpenSSL / zlib et aucun fichier `SshMask.svg` ne sont
nécessaires à côté de l'exécutable.

Les profils, réglages et clés sont lus/écrits dans
`%USERPROFILE%\.config\sshmask\` (pas dans l'ancien dossier `sshmask-pc`).

En ligne de commande, depuis un « Developer Command Prompt for VS » :

```bat
msbuild SshMaskFltk.sln /p:Configuration=Release /p:Platform=x64 /m
```

L'exécutable accepte aussi une connexion en paramètre, par exemple :

```bat
x64\Release\sshmask.exe "Prod"
x64\Release\sshmask.exe ssh://alice@srv.example:2222 --password secret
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

- `SshMask.props` : chemins par défaut (surchargeables).
- `include/libssh2.h` : en-tête public libssh2 (copié de MSYS2 1.11.1, licence BSD incluse).
  Les en-têtes MSYS2 ne peuvent pas être inclus directement car ils écrasent
  `corecrt.h` / `winnt.h` de MSVC.
- `include/openssl/sha.h` : shim minimal déclarant uniquement `SHA256()`,
  seule fonction OpenSSL utilisée par le code.
- `lib/libssh2.lib` : libssh2 1.11.1 statique (backend OpenSSL, compression zlib désactivée).
- `lib/libcrypto_static.lib` : OpenSSL 3.0.0 statique.
- `appicon.ico` : icône multi-tailles (16/32/48/64/128/256) générée depuis `SshMask.png`.
- `resource.h` / `SshMask.rc` : ressources Windows. Le projet définit
  `SSHMASK_EMBEDDED_SVG` pour que `src/ui/AppIcon.cpp` lise le SVG depuis la
  ressource `RCDATA` au lieu de `SshMask.svg` sur disque (avec repli sur le fichier).
  Le `Makefile` utilise le même script avec `windres` sous Windows ; sous Linux
  aucune ressource n'est générée et le fichier SVG reste utilisé.

L'éditeur de liens ajoute `crypt32.lib` pour OpenSSL et `ws2_32.lib` pour
libssh2/les sockets. La compression zlib n'étant pas activée, `zlib1.dll` n'est
plus requise. Il n'y a plus d'événement post-build.

Pour régénérer l'ICO après une modification du logo :

```bat
magick SshMask.png -background none -define icon:auto-resize=256,128,64,48,32,16 msvc\appicon.ico
```

## Personnaliser les chemins

Modifier `msvc/SshMask.props`, ou passer des propriétés à MSBuild :

```bat
msbuild SshMaskFltk.sln /p:FLTK_ROOT=D:\fltk\1.4.5 /p:STATIC_LIB_DIR=D:\libs\msvc-x64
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
