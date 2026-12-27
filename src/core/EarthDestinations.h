#pragma once
#include <cstddef>

namespace OASIS::Tour {
struct Place {
    const wchar_t* spoken;
    const char* title;
    const char* region;
    double lat,lon,widthMetres; // intended ground span across the common stereo view
};
struct Group {
    const wchar_t* spoken;
    const char* title;
    Place places[9];
    constexpr int Count()const{
        int n=0;
        while(n<9&&places[n].title)++n;
        return n;
    }
};
inline constexpr Group groups[]={
    {L"Groupe Aventure","AVENTURE",{
        {L"Chutes du Niagara","CHUTES DU NIAGARA","CANADA ETATS UNIS",43.0773,-79.0753,480},
        {L"Grand Canyon","GRAND CANYON","COLORADO ARIZONA",36.0997,-112.0939,440},
        {L"Amazonie","AMAZONIE","RENCONTRE DES EAUX MANAUS",-3.137,-59.905,4200},
        {L"Mont Roraima","MONT RORAIMA","VENEZUELA GUYANA BRESIL",5.143,-60.763,1900},
        {L"Everest","EVEREST","NEPAL TIBET",27.9881,86.925,1650},
        {L"Dune 45","DUNE 45","NAMIBIE",-24.728,15.472,620},
        {L"Bora Bora","BORA BORA","MONT OTEMANU POLYNESIE",-16.504,-151.734,1100},
        {L"Mont Erebus","MONT EREBUS","ILE DE ROSS ANTARCTIQUE",-77.53,167.17,900},
    }},
    {L"Groupe Constructions titanesques","CONSTRUCTIONS TITANESQUES",{
        {L"Grande Muraille de Chine","GRANDE MURAILLE DE CHINE","BADALING",40.3597,116.0201,360},
        {L"Barrage L G deux","BARRAGE LG2","ROBERT BOURASSA QUEBEC",53.78572,-77.45432,1400},
        {L"Canal de Panama","CANAL DE PANAMA","ECLUSES DE MIRAFLORES",8.996,-79.591,880},
        {L"Pyramides de Gizeh","PYRAMIDES DE GIZEH","EGYPTE",29.9792,31.1342,390},
        {L"Golden Gate","GOLDEN GATE","SAN FRANCISCO",37.8199,-122.4783,1300},
        {L"Barrage Hoover","BARRAGE HOOVER","NEVADA ARIZONA",36.0156,-114.7378,510},
        {L"Barrage Itaipu","BARRAGE ITAIPU","BRESIL PARAGUAY",-25.408,-54.588,2100},
        {L"Canal de Suez","CANAL DE SUEZ","ISMAILIA EGYPTE",30.585,32.315,920},
    }},
    {L"Groupe Chutes et cascades","CHUTES ET CASCADES",{
        {L"Chutes Victoria","CHUTES VICTORIA","ZAMBIE ZIMBABWE",-17.924,25.856,900},
        {L"Gorge du Diable","GORGE DU DIABLE","IGUAZU ARGENTINE BRESIL",-25.695,-54.437,450},
        {L"Chute Montmorency","CHUTE MONTMORENCY","QUEBEC",46.8906,-71.147,220},
        {L"Salto Angel","SALTO ANGEL","VENEZUELA",5.968,-62.536,520},
        {L"Dettifoss","DETTIFOSS","ISLANDE",65.814,-16.384,310},
        {L"Chutes du Rhin","CHUTES DU RHIN","SUISSE",47.678,8.615,340},
        {L"Chutes de Kaieteur","CHUTES DE KAIETEUR","GUYANA",5.175,-59.481,360},
        {L"Chutes du Nil Bleu","CHUTES DU NIL BLEU","ETHIOPIE",11.491,37.588,560},
    }},
    {L"Groupe Canyons et gorges","CANYONS ET GORGES",{
        {L"Horseshoe Bend","HORSESHOE BEND","ARIZONA",36.879,-111.51,1100},
        {L"Gorges du Verdon","GORGES DU VERDON","POINT SUBLIME FRANCE",43.795,6.398,660},
        {L"Canyon de Colca","CANYON DE COLCA","PEROU",-15.61,-71.904,820},
        {L"Canyon de la Fish River","CANYON DE LA FISH RIVER","NAMIBIE",-27.59,17.61,1600},
        {L"Gorges du Tigre","GORGES DU TIGRE","YUNNAN CHINE",27.23,100.13,740},
        {L"Canyon de Waimea","CANYON DE WAIMEA","KAUAI HAWAI",22.072,-159.661,1200},
        {L"Gorges du Tarn","GORGES DU TARN","LES DETROITS FRANCE",44.31,3.26,540},
        {L"Canyon de Blyde","CANYON DE BLYDE","AFRIQUE DU SUD",-24.57,30.8,1450},
    }},
    {L"Groupe Toits du monde","TOITS DU MONDE",{
        {L"Mont Blanc","MONT BLANC","ALPES",45.8326,6.8652,1200},
        {L"Cervin","CERVIN","SUISSE ITALIE",45.9763,7.6586,880},
        {L"Denali","DENALI","ALASKA",63.069,-151.007,2100},
        {L"Aconcagua","ACONCAGUA","ARGENTINE",-32.653,-70.011,1750},
        {L"K2","K2","KARAKORAM",35.881,76.515,1400},
        {L"Kilimandjaro","KILIMANDJARO","TANZANIE",-3.076,37.353,2200},
        {L"Mont Cook","MONT COOK","NOUVELLE ZELANDE",-43.595,170.142,1280},
        {L"Puncak Jaya","PUNCAK JAYA","PAPOUASIE INDONESIE",-4.078,137.158,1100},
    }},
    {L"Groupe Volcans","VOLCANS",{
        {L"Mont Fuji","MONT FUJI","JAPON",35.3606,138.7274,990},
        {L"Vésuve","VESUVE","ITALIE",40.821,14.426,820},
        {L"Etna","ETNA","SICILE",37.751,14.993,1250},
        {L"Bromo","BROMO","JAVA INDONESIE",-7.942,112.953,760},
        {L"Kilauea","KILAUEA","HAWAI",19.407,-155.283,1800},
        {L"Nyiragongo","NYIRAGONGO","CONGO KINSHASA",-1.52,29.25,1700},
        {L"Cotopaxi","COTOPAXI","EQUATEUR",-0.681,-78.437,940},
        {L"Piton de la Fournaise","PITON DE LA FOURNAISE","LA REUNION",-21.244,55.708,1380},
    }},
    {L"Groupe Déserts","DESERTS",{
        {L"Sahara","SAHARA","ERG CHEBBI MAROC",31.15,-3.98,780},
        {L"Rub al Khali","RUB AL KHALI","LIWA EMIRATS",22.98,53.79,940},
        {L"Gobi","GOBI","KHONGORYN ELS MONGOLIE",43.76,102.31,1600},
        {L"Atacama","ATACAMA","VALLEE DE LA LUNE CHILI",-22.924,-68.295,810},
        {L"Uluru","ULURU","AUSTRALIE",-25.344,131.036,2600},
        {L"Vallée de la Mort","VALLEE DE LA MORT","BADWATER CALIFORNIE",36.23,-116.767,1120},
        {L"Wadi Rum","WADI RUM","JORDANIE",29.576,35.42,1500},
        {L"Désert du Thar","DESERT DU THAR","SAM INDE",26.83,70.53,690},
    }},
    {L"Groupe Mondes de glace","MONDES DE GLACE",{
        {L"Antarctique","ANTARCTIQUE","VALLEE TAYLOR",-77.72,162.27,2800},
        {L"Groenland","GROENLAND","FJORD DE GLACE ILULISSAT",69.16,-50.98,3200},
        {L"Glacier Perito Moreno","GLACIER PERITO MORENO","ARGENTINE",-50.48,-73.04,980},
        {L"Mer de Glace","MER DE GLACE","CHAMONIX FRANCE",45.917,6.94,770},
        {L"Glacier Athabasca","GLACIER ATHABASCA","ALBERTA",52.19,-117.26,1540},
        {L"Lagune de Jokulsarlon","LAGUNE DE JOKULSARLON","ISLANDE",64.05,-16.18,1200},
        {L"Glacier Franz Josef","GLACIER FRANZ JOSEF","NOUVELLE ZELANDE",-43.49,170.18,860},
        {L"Svalbard","SVALBARD","GLACIER DE MONACO",79.49,12.56,2600},
    }},
    {L"Groupe Îles et lagons","ILES ET LAGONS",{
        {L"Grande Barrière de corail","GRANDE BARRIERE DE CORAIL","ILE HERON AUSTRALIE",-23.442,151.914,1250},
        {L"Maldives","MALDIVES","MALE",4.175,73.51,2400},
        {L"Seychelles","SEYCHELLES","ANSE SOURCE ARGENT",-4.371,55.827,420},
        {L"Santorin","SANTORIN","CALDEIRA GRECE",36.404,25.396,5400},
        {L"Galapagos","GALAPAGOS","BARTOLOME EQUATEUR",-0.285,-90.55,980},
        {L"Île de Pâques","ILE DE PAQUES","RANO KAU CHILI",-27.186,-109.435,1850},
        {L"Fidji","FIDJI","ILE MONURIKI",-17.609,177.039,920},
        {L"Palawan","PALAWAN","EL NIDO PHILIPPINES",11.15,119.32,1360},
    }},
    {L"Groupe Fjords et falaises","FJORDS ET FALAISES",{
        {L"Fjord du Saguenay","FJORD DU SAGUENAY","CAP TRINITE QUEBEC",48.36,-70.34,1300},
        {L"Geirangerfjord","GEIRANGERFJORD","SEPT SOEURS NORVEGE",62.107,7.095,1450},
        {L"Milford Sound","MILFORD SOUND","PIC MITRE NOUVELLE ZELANDE",-44.636,167.836,1680},
        {L"Falaises de Moher","FALAISES DE MOHER","IRLANDE",52.972,-9.43,550},
        {L"Étretat","ETRETAT","PORTE AVAL FRANCE",49.707,0.195,350},
        {L"Douze Apôtres","DOUZE APOTRES","VICTORIA AUSTRALIE",-38.665,143.104,490},
        {L"Cap de Bonne Espérance","CAP DE BONNE ESPERANCE","AFRIQUE DU SUD",-34.357,18.474,920},
        {L"Baie de Ha Long","BAIE DE HA LONG","VIETNAM",20.85,107.09,1720},
    }},
    {L"Groupe Fleuves et deltas","FLEUVES ET DELTAS",{
        {L"Delta du Nil","DELTA DU NIL","ROSETTE EGYPTE",31.47,30.36,2150},
        {L"Delta du Gange","DELTA DU GANGE","SUNDARBANS BANGLADESH",21.93,89.59,4200},
        {L"Delta de la Léna","DELTA DE LA LENA","SIBERIE",72.5,126.7,8800},
        {L"Delta du Mékong","DELTA DU MEKONG","VIETNAM",9.63,106.52,4900},
        {L"Delta de Okavango","DELTA DE OKAVANGO","BOTSWANA",-19.3,22.8,3200},
        {L"Mississippi","MISSISSIPPI","LOUISIANE",29.15,-89.25,5400},
        {L"Danube","DANUBE","SULINA ROUMANIE",45.16,29.66,1850},
        {L"Saint Laurent","SAINT LAURENT","TADOUSSAC QUEBEC",48.134,-69.71,2300},
    }},
    {L"Groupe Lacs extraordinaires","LACS EXTRAORDINAIRES",{
        {L"Lac Baïkal","LAC BAIKAL","OLKHON RUSSIE",53.2,107.34,2800},
        {L"Lac Titicaca","LAC TITICACA","ILE DU SOLEIL BOLIVIE",-16.02,-69.18,3100},
        {L"Mer Morte","MER MORTE","LITTORAL DE EIN GEDI",31.46,35.4,1600},
        {L"Lac Louise","LAC LOUISE","ALBERTA",51.416,-116.218,1800},
        {L"Lac de cratère","LAC DE CRATERE","ILE WIZARD OREGON",42.94,-122.15,1200},
        {L"Lac Natron","LAC NATRON","TANZANIE",-2.36,36,3500},
        {L"Lac Toba","LAC TOBA","SAMOSIR INDONESIE",2.65,98.86,7800},
        {L"Lac Léman","LAC LEMAN","CHATEAU DE CHILLON SUISSE",46.414,6.9275,300},
    }},
    {L"Groupe Héritage humain","HERITAGE HUMAIN",{
        {L"Machu Picchu","MACHU PICCHU","PEROU",-13.1631,-72.545,430},
        {L"Pétra","PETRA","JORDANIE",30.322,35.451,360},
        {L"Angkor Vat","ANGKOR VAT","CAMBODGE",13.4125,103.867,1250},
        {L"Taj Mahal","TAJ MAHAL","AGRA INDE",27.1751,78.0421,330},
        {L"Colisée","COLISEE","ROME ITALIE",41.8902,12.4922,290},
        {L"Chichen Itza","CHICHEN ITZA","MEXIQUE",20.6829,-88.5686,230},
        {L"Borobudur","BOROBUDUR","JAVA INDONESIE",-7.6079,110.2038,270},
        {L"Grand Zimbabwe","GRAND ZIMBABWE","ZIMBABWE",-20.267,30.934,520},
    }},
    {L"Groupe Villes du monde","VILLES DU MONDE",{
        {L"Montréal","MONTREAL","MONT ROYAL QUEBEC",45.504,-73.587,970},
        {L"Rio de Janeiro","RIO DE JANEIRO","PAIN DE SUCRE BRESIL",-22.949,-43.156,690},
        {L"Paris","PARIS","TOUR EIFFEL FRANCE",48.8583,2.2945,610},
        {L"Istanbul","ISTANBUL","BOSPHORE TURQUIE",41.045,29.034,1750},
        {L"Hong Kong","HONG KONG","PORT VICTORIA",22.29,114.17,2100},
        {L"Sydney","SYDNEY","BAIE DE SYDNEY AUSTRALIE",-33.853,151.213,1050},
        {L"Le Cap","LE CAP","MONTAGNE DE LA TABLE",-33.962,18.41,1800},
        {L"New York","NEW YORK","LIBERTE SUR HUDSON",40.6892,-74.0445,280},
    }},
};
}
