// Table commune au moteur, à la carte orbitale et aux shaders.
// Modifier la couleur sRGB 0xRRGGBB et le sol, puis recompiler.
// Sols disponibles : Sable, Neige, Eau, Terre, BoueAmusante, BoueFatale.
// Couvertures facultatives : Herbe et Mousse. Garder les numéros de l'atlas.
BIOME( 0, 0x193044, Eau)           // Océan
BIOME( 1, 0x42864D, Herbe)         // Forêt tropicale humide
BIOME( 2, 0x76A058, Herbe)         // Forêt tropicale sèche
BIOME( 3, 0x699550, Herbe)         // Conifères tropicaux
BIOME( 4, 0x659B56, Herbe)         // Forêt tempérée mixte
BIOME( 5, 0x578C50, Herbe)         // Conifères tempérés
BIOME( 6, 0x598457, Mousse)        // Taïga
BIOME( 7, 0xBAA65E, Terre)         // Savane
BIOME( 8, 0x98AB60, Herbe)         // Prairies tempérées
BIOME( 9, 0x776342, BoueAmusante)  // Prairies inondables
BIOME(10, 0xA19980, Terre)         // Prairies de montagne
BIOME(11, 0x92987C, Mousse)        // Toundra
BIOME(12, 0xAB9D65, Terre)         // Maquis méditerranéen
BIOME(13, 0xE3AD65, Sable)         // Déserts
BIOME(14, 0x544731, BoueFatale)    // Mangroves
BIOME(15, 0xC8D7E9, Neige)         // Glace et neige permanentes
BIOME(16, 0x204958, Eau)           // Lacs et rivières
