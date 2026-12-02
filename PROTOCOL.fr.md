# TuxedoSSH for PC — profil d’implémentation de TuxedoUI protocol v1

[English](PROTOCOL.md) · **Français**

> **Spécification normative :** [TuxedoUI protocol — version 1](https://github.com/2nil-web/TuxedoUIProtocol/blob/master/PROTOCOL.fr.md) ([English](https://github.com/2nil-web/TuxedoUIProtocol/blob/master/PROTOCOL.md) · [Español](https://github.com/2nil-web/TuxedoUIProtocol/blob/master/PROTOCOL.es.md)). Copie locale : `../00-TuxedoUIProtocol/PROTOCOL.fr.md`.
>
> Ce document est **non normatif**. Il décrit le sous-ensemble implémenté par TuxedoSSH for PC et indique, pour chaque point, la ou les sections de la référence sur lesquelles il se base. En cas de divergence, la spécification de référence prévaut.

Dans les termes de la référence (§0), TuxedoSSH for PC est un **moteur Tuxedo** : il analyse, valide de façon minimale, affiche et distribue les événements. Le script serveur qui émet les documents est le **requêteur**. Ce moteur n’implémente que la liaison optionnelle sur flux de terminal (§1.1) via SSH ; le JSON strict est le format de base et l’entrée JSON5 est activable (§1.3).

Le cœur couvre **partiellement le niveau A (« Static »)** des [niveaux de conformité](https://github.com/2nil-web/TuxedoUIProtocol/blob/master/README.md#conformance-levels) de la référence, avec les écarts listés en §8. Les niveaux B, C et D ne sont pas implémentés ni revendiqués, et aucun harnais de conformité n’est fourni (référence §9).

---

## 1. Transport et encadrement (référence §§1, 1.1, 1.3)

Les transports et encadrements décrits par la référence sont indicatifs et non exhaustifs : un implémenteur PEUT en spécifier un autre, à condition d’en documenter le fonctionnement et de préserver les formats de document et de réponse qu’il déclare (§1). TuxedoSSH for PC implémente une liaison : les documents sont des blocs OSC dans le flux de sortie SSH ; les réponses sont écrites sur cette session. Les vues **Interprétée** / **Brut** sont des détails d’interface, pas des règles du protocole.

```text
ESC ] 7770 ; <payload> BEL          ESC = 0x1B, BEL = 0x07
ESC ] 7770 ; <payload> ESC \        le terminateur « ST » est aussi accepté
```

- OSC (Operating System Command) est une séquence de contrôle de terminal générale ; `7770` est un identifiant propre à cette application pour cette liaison optionnelle, et non un format propre à un produit.
- `<payload>` DOIT être un objet UTF-8 : JSON strict par défaut, ou JSON5 lorsqu’il est explicitement activé (§1.1). Il NE DOIT PAS contenir de `BEL` ni d’`ESC` bruts ; en JSON ils s’écrivent `\u0007` et `\u001b`, les retours à la ligne `\n`. Limite actuelle : un `ESC` brut non suivi de `\` est ajouté au payload au lieu de terminer le bloc (§8).
- Taille maximale d’un bloc : **1 Mio** ; au-delà, le bloc est ignoré et signalé par un diagnostic local. Le flux peut être coupé n’importe où entre deux lectures : les morceaux sont recollés (§1.1).
- Les données de document invalides ne sont pas perdues en silence : un diagnostic indique la cause et un début du texte fautif (§1.1).
- **Le JSON strict est le format de données de base et le défaut, pour les documents comme pour les réponses** (§1.3). L’entrée JSON5 s’active dans les **Réglages**, par profil (tri-état : réglage général / activer / strict), ou pour un lancement avec `--json5` / `--no-json5`. Elle accepte les commentaires, virgules finales, clés non citées, guillemets simples, nombres hexadécimaux / signés / commençant par un point, `Infinity`, `NaN` et les échappements étendus ; les échappements ES6 `\u{...}` sont refusés. Le HJSON n’est pas implémenté. Le dialecte activé est donc documenté explicitement, comme l’exige §1.3.
- Les réponses sont des objets JSON stricts, un par ligne. Aucun `replyFormat` n’est annoncé ; d’après §1.3 et §7, le défaut JSON strict s’applique.

## 2. Document (référence §§2.1, 2.2, 2.3)

```json
{
  "v": 1,
  "spec": "tuxedo-ui/1",
  "id": "menu",
  "title": "Menu principal",
  "mode": "replace",
  "reset": false,
  "widgets": []
}
```

`v` est informatif (§2.1). `spec` est l’identifiant optionnel de spécification défini en §2.1 : il PEUT être présent et est sinon ignoré comme tout champ inconnu. Cette version ne l’émet pas encore.

| Champ | État dans cette implémentation | Référence |
|---|---|---|
| `id` (défaut `"main"`) | Implémenté ; réutiliser un `id` met à jour l’écran | §2.1, §2.2 |
| `title`, `icon` | Implémentés : absent = conserve, `null` = retire ; rendu des icônes partiel (§8) | §2.1, §2.3 |
| `mode` | `replace`, `append`, `clear` implémentés (insensible à la casse) ; `update` retombe sur un remplacement complet | §2.1, §2.2 |
| `reset` | Implémenté : oublie les valeurs saisies | §2.1 |
| `widgets` | Implémenté ; un élément utilisé comme racine du document est accepté comme écran à un seul élément | §2.2 |
| `ping`, `exit` | Implémentés (`exit` : `true`/`"session"` ferme la session ; `"app"` ne ferme actuellement que la fenêtre de session) | §2.1, §7 |
| `layout`, `theme`, `state`, `on`, `scripts`, `meta` | Ignorés sans erreur, sans effet sur l’affichage | §2.1, §3, §5 |
| champs inconnus | Ignorés (compatibilité ascendante) | §2.2 |

Les écrans apparaissent dans l’ordre de première apparition ; un nouvel écran fait défiler la vue jusqu’à lui, une mise à jour non. Les valeurs saisies sont conservées tant que les `id` d’éléments ne changent pas, et effacées par `clear` ou `reset` (§2.2). Un bloc sans `widgets` ne crée aucun écran.

### Icônes (§2.3)

Le champ `icon` d’un écran ou d’un bouton accepte une URI de données PNG en base64, une URI de données SVG en base64 ou du SVG brut, jusqu’à 200 000 caractères ; une icône illisible est ignorée plutôt que signalée comme erreur. Limitations actuelles : les PNG de plus de 4 millions de pixels ne sont pas refusés, un SVG sans `viewBox`/`width`/`height` est accepté, et les images sont redimensionnées en carré sans conserver les proportions (§8).

## 3. Éléments (référence §4)

Chaque élément est un objet avec un champ `type` ; les éléments inconnus sont affichés « (élément inconnu : …) » et ne provoquent jamais d’erreur (§2.2, §4). Types implémentés :

- `text` avec les styles `normal`, `title`, `subtitle`, `muted`, `error`, `success`, `warning`, `code` (§4) ;
- `divider`, `table` (`columns`, `rows`), `kv` (objet ou liste de paires) (§4) ;
- `button` avec `label`, `id`, `style`, `send`, `newline`, `confirm`, `icon` (§4). Avec `send`, le texte est envoyé à la session et **aucun** `click` n’est émis ; les boutons consécutifs sont regroupés sur une ligne ;
- `input` (`secret` masque la saisie, `numeric` est accepté mais non appliqué à l’affichage), `select` (options chaîne ou `{label, value}`), `checkbox`, `progress` (`value` de 0 à 1 ou `percent` de 0 à 100) (§4). `secret: true` et `numeric: true` sont les synonymes définis en §4 ; le champ `kind` n’est pas lu.

Non implémentés : l’élément `image`, `table.dense`, `input.kind`, l’interpolation `{{state.key}}` / `{{values.key}}` (§4), ainsi que les champs de mise en page communs `span`, `order`, `show`, `hide`, `grow`, `class` (§3.3). Les conteneurs sont analysés et leurs enfants sont affichés : `column` empile ses enfants verticalement, tandis que `row`, `grid` et `tabs` les disposent en flux horizontal (les pistes de grille et la sélection d’onglet ne sont pas implémentées).

## 4. Messages vers le requêteur (référence §7)

Chaque réponse est un objet terminé par `\n` sur le canal de retour ; le JSON strict s’applique puisqu’aucun `replyFormat` n’est annoncé (§1.3, §7).

```json
{"event":"hello","app":"TuxedoSSH","protocol":1}
```

```json
{"event":"click","screen":"form","button":"submit","values":{"name":"backup","mode":"fast","dry":true}}
```

`hello` répond à `{"v":1,"ping":true}` et sert à détecter le moteur avant d’émettre des blocs (§7, §8). `click` porte la cible dans `button`, l’alias autorisé par §7 pour les événements `click`, et `values` contient la valeur courante de chaque `input`, `select` et `checkbox` ayant un `id` sur cet écran (§7). Aucun autre événement n’est émis : `change`, `custom`, `mount`/`unmount`, `resize`, `viewport` et `t` ne sont pas implémentés (§§5.1, 7). L’ordre `exit` est traité comme un champ de document (§2.1) et ferme la session ou sa fenêtre.

## 5. Bonnes pratiques côté requêteur (référence §8)

Les recommandations générales de §8 s’appliquent : détecter le moteur avec `ping`/`hello` plutôt que de supposer sa présence, utiliser des `id` stables et mettre à jour une carte par sujet, ne jamais mettre de secret dans un bloc, garder les gestionnaires courts et déterministes, et garder des icônes petites. Quand la liaison SSH de §1.1 est utilisée, deux points pratiques supplémentaires concernent le **script côté serveur** (pas le protocole) : désactiver l’écho du terminal pendant le dialogue évite que les lignes de réponse soient réaffichées dans le flux, et un requêteur qui lit ce flux PEUT ignorer les lignes qui ne sont pas du JSON, puisque l’utilisateur peut aussi taper dans le terminal.

## 6. Comportement propre au client (hors spécification de référence)

- La vue **Interprétée** est utilisée après une connexion réussie ; *Debug mode* / *Normal mode* bascule vers le flux brut. Plusieurs sessions SSH peuvent rester ouvertes en même temps (§1.1 s’applique par session).
- Les diagnostics (bloc invalide, bloc trop gros) sont affichés sous forme de texte terminal local ou de carte `_erreur` ; ce ne sont pas des messages protocole `error` (§5.1).

## 7. Exemples et harnais de conformité (référence §9)

Les exemples serveur pour ce client sont maintenus dans le [dépôt TuxedoSSH for Android](https://github.com/2nil-web/TuxedoSSH-for-Android/blob/master/server/README.md) ; ils implémentent le même sous-ensemble de niveau A en bash, Python et Node.js. La référence §9 exige un harnais de conformité pour chaque niveau revendiqué : ce dépôt n’en fournit **pas** encore (son répertoire `tools/` ne contient que des scripts de localisation). Aucun niveau de conformité n’est donc formellement revendiqué.

## 8. Écarts avec TuxedoUI protocol v1

| Fonctionnalité absente ou partielle | Section de référence | Conséquence |
|---|---|---|
| Un `ESC` brut dans un payload est ajouté au lieu de terminer le bloc | §1.1, §1.3 | Divergence d’encadrement pour les blocs mal formés |
| `spec` non émis ; `hello` sans `spec`, `engine`, `replyFormat`, `languages` ni `viewport` | §2.1, §5.4, §7 | Interopérabilité limitée ; `languages` est un MUST en §5.4 |
| `mode: "update"` retombe sur un remplacement complet | §2.2 | Un correctif peut silencieusement supprimer des éléments |
| `exit: "app"` ferme la fenêtre de session, pas l’application hôte ; un `exit` dans un lot n’arrête pas les blocs suivants du même lot | §2.1, §7 | Sémantique de commande incomplète |
| Contrôles d’icônes : PNG > 4 Mpx, `viewBox` SVG, proportions, icône dans la confirmation | §2.3 | Icônes trompeuses ou déformées |
| `layout`, points de rupture, `span`, ordre, visibilité, conteneurs | §3 | Aucune mise en page responsive (niveau B) |
| `theme`, `state`, interpolation, `on`, `scripts`, API de contexte, hôtes de langages | §§2.1, 4, 5 | Aucun scripting (niveau C) |
| Mode fichier et `mount`/`unmount` | §1.2 | Non pris en charge (niveau D) |
| `image`, `input.kind`, `table.dense`, `change` et autres événements | §§4, 5.1, 7 | Affichés comme inconnus ou ignorés |
| Aucun harnais de conformité | §9 | Aucun niveau ne peut être revendiqué formellement |

TuxedoUI protocol v1 est publié sous licence MIT ; son logo est Copyright © Denis LALANNE (voir le [`assets/README.md`](https://github.com/2nil-web/TuxedoUIProtocol/blob/master/assets/README.md) de référence). Ce document est fourni sous la même licence.
