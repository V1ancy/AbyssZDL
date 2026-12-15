# Abyss (ZDL)

Delay qui se transforme en reverb, d'après l'idée de Valhalla Supermassive, réduit à six
réglages, pour Zoom MultiStomp (MS-70CDR). Le code est dans `src/custom/abyss/`
(voir son README). Jamais testé sur pédale.

Le workflow GitHub Actions clone themanro/ZoomMultistompZDL, y copie Abyss, applique
`selector_metadata.patch` et compile `Abyss.ZDL` (artifact du run).
