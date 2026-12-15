/*
 * internal_midi.c -- Midi Wavetable Processing library
 *
 * Copyright (C) WildMIDI Developers 2001-2016
 *
 * This file is part of WildMIDI.
 *
 * WildMIDI is free software: you can redistribute and/or modify the player
 * under the terms of the GNU General Public License and you can redistribute
 * and/or modify the library under the terms of the GNU Lesser General Public
 * License as published by the Free Software Foundation, either version 3 of
 * the licenses, or(at your option) any later version.
 *
 * WildMIDI is distributed in the hope that it will be useful, but WITHOUT
 * ANY WARRANTY; without even the implied warranty of MERCHANTABILITY or
 * FITNESS FOR A PARTICULAR PURPOSE. See the GNU General Public License and
 * the GNU Lesser General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License and the
 * GNU Lesser General Public License along with WildMIDI.  If not,  see
 * <http://www.gnu.org/licenses/>.
 */

#include "config.h"

#define __STDC_LIMIT_MACROS
#include <stdint.h>
#include <limits.h>
#include <errno.h>
#include <stdlib.h>
#include <string.h>
#include <stdio.h>
#include <math.h>

#include "common.h"
#include "lock.h"
#include "wm_error.h"
#include "reverb.h"
#include "sample.h"
#include "wildmidi_lib.h"
#include "patches.h"
#include "internal_midi.h"
#ifdef WILDMIDI_SF2
#include "sf2.h"
#endif
#ifdef WILDMIDI_MAFM
#include "mafm.h"
#endif

#ifndef SIZE_MAX
#define SIZE_MAX ((size_t) (-1))
#endif

#define HOLD_OFF 0x02

/* #define DEBUG_MIDI */

#ifdef DEBUG_MIDI
#define MIDI_EVENT_DEBUG(dx,dy,dz) fprintf(stderr,"\r%s, 0x%.2x, 0x%.8x\n",dx,dy,dz)
#define MIDI_EVENT_SDEBUG(dx,dy,dz) fprintf(stderr,"\r%s, 0x%.2x, %s\n",dx,dy,dz)
#else
#define MIDI_EVENT_DEBUG(dx,dy,dz)
#define MIDI_EVENT_SDEBUG(dx,dy,dz)
#endif

/* f: ( VOLUME / 127.0 ) * 1024.0 */
int16_t _WM_lin_volume[] = { 0, 8, 16, 24, 32, 40, 48, 56, 64, 72, 80, 88, 96,
    104, 112, 120, 129, 137, 145, 153, 161, 169, 177, 185, 193, 201, 209, 217,
    225, 233, 241, 249, 258, 266, 274, 282, 290, 298, 306, 314, 322, 330, 338,
    346, 354, 362, 370, 378, 387, 395, 403, 411, 419, 427, 435, 443, 451, 459,
    467, 475, 483, 491, 499, 507, 516, 524, 532, 540, 548, 556, 564, 572, 580,
    588, 596, 604, 612, 620, 628, 636, 645, 653, 661, 669, 677, 685, 693, 701,
    709, 717, 725, 733, 741, 749, 757, 765, 774, 782, 790, 798, 806, 814, 822,
    830, 838, 846, 854, 862, 870, 878, 886, 894, 903, 911, 919, 927, 935, 943,
    951, 959, 967, 975, 983, 991, 999, 1007, 1015, 1024 };

/* f: As per midi 2 standard */
static double dBm_volume[] = { -999999.999999, -84.15214884, -72.11094901,
    -65.06729865, -60.06974919, -56.19334866, -53.02609882, -50.34822724,
    -48.02854936, -45.98244846, -44.15214884, -42.49644143, -40.984899,
    -39.59441475, -38.30702741, -37.10849848, -35.98734953, -34.93419198,
    -33.94124863, -33.0020048, -32.11094901, -31.26337705, -30.45524161,
    -29.6830354, -28.94369917, -28.23454849, -27.55321492, -26.89759827,
    -26.26582758, -25.65622892, -25.06729865, -24.49768108, -23.94614971,
    -23.41159124, -22.89299216, -22.38942706, -21.90004881, -21.42407988,
    -20.96080497, -20.50956456, -20.06974919, -19.64079457, -19.22217722,
    -18.81341062, -18.41404178, -18.02364829, -17.64183557, -17.26823452,
    -16.90249934, -16.54430564, -16.19334866, -15.84934179, -15.51201509,
    -15.18111405, -14.85639845, -14.53764126, -14.22462776, -13.91715461,
    -13.6150291, -13.31806837, -13.02609882, -12.73895544, -12.45648126,
    -12.17852686, -11.90494988, -11.63561457, -11.37039142, -11.10915673,
    -10.85179233, -10.59818521, -10.34822724, -10.10181489, -9.858848981,
    -9.619234433, -9.382880049, -9.149698303, -8.919605147, -8.692519831,
    -8.468364731, -8.247065187, -8.028549359, -7.812748083, -7.599594743,
    -7.389025143, -7.180977396, -6.97539181, -6.772210788, -6.571378733,
    -6.372841952, -6.176548572, -5.982448461, -5.790493145, -5.600635744,
    -5.412830896, -5.227034694, -5.043204627, -4.861299517, -4.681279468,
    -4.503105811, -4.326741054, -4.152148838, -3.979293887, -3.808141968,
    -3.63865985, -3.470815266, -3.304576875, -3.139914228, -2.976797731,
    -2.815198619, -2.655088921, -2.496441432, -2.339229687, -2.183427931,
    -2.029011099, -1.875954785, -1.724235224, -1.573829269, -1.424714368,
    -1.276868546, -1.130270383, -0.9848989963, -0.8407340256, -0.6977556112,
    -0.5559443807, -0.4152814317, -0.2757483179, -0.1373270335, 0.0 };

/* f: As per midi 2 standard */
static double dBm_pan_volume[] = { -999999.999999, -38.15389834, -32.13396282,
    -28.61324502, -26.1160207, -24.179814, -22.5986259, -21.26257033,
    -20.10605521, -19.08677237, -18.17583419, -17.35263639, -16.60196565,
    -15.91226889, -15.2745658, -14.6817375, -14.12804519, -13.60879499,
    -13.12009875, -12.65869962, -12.22184237, -11.80717543, -11.41267571,
    -11.03659017, -10.67738981, -10.33373306, -10.00443638, -9.6884504,
    -9.384840381, -9.092770127, -8.811488624, -8.540318866, -8.278648457,
    -8.025921658, -7.781632628, -7.545319633, -7.316560087, -7.094966257,
    -6.880181552, -6.671877289, -6.46974987, -6.273518306, -6.082922045,
    -5.897719045, -5.717684082, -5.542607236, -5.372292553, -5.206556845,
    -5.045228616, -4.888147106, -4.735161423, -4.586129765, -4.44091872,
    -4.299402626, -4.161462998, -4.026988004, -3.895871989, -3.76801504,
    -3.643322591, -3.52170506, -3.403077519, -3.287359388, -3.174474158,
    -3.064349129, -2.956915181, -2.852106549, -2.749860626, -2.650117773,
    -2.55282115, -2.457916557, -2.36535228, -2.27507896, -2.187049463,
    -2.101218759, -2.017543814, -1.935983486,-1.856498429, -1.779051001,
    -1.703605184, -1.630126502, -1.558581949, -1.48893992, -1.421170148,
    -1.35524364, -1.291132623, -1.228810491, -1.168251755, -1.109431992,
    -1.052327808, -0.9969167902, -0.9431774708, -0.8910892898, -0.8406325604,
    -0.7917884361, -0.7445388804, -0.6988666373, -0.6547552046, -0.612188808,
    -0.5711523768, -0.5316315211, -0.4936125107, -0.4570822543, -0.4220282808,
    -0.3884387214, -0.3563022927, -0.3256082808, -0.2963465264, -0.2685074109,
    -0.2420818435, -0.2170612483, -0.1934375538, -0.1712031815, -0.1503510361,
    -0.1308744964, -0.1127674066, -0.09602406855, -0.08063923423,
    -0.06660809932, -0.05392629701, -0.04258989258, -0.03259537844,
    -0.02393966977, -0.01662010072, -0.01063442111, -0.005980793601,
    -0.002657791522, -0.000664397052, 0.0 };

uint32_t _WM_freq_table[] = { 837201792, 837685632, 838169728,
    838653568, 839138240, 839623232, 840108480, 840593984, 841079680,
    841565184, 842051648, 842538240, 843025152, 843512320, 843999232,
    844486976, 844975040, 845463360, 845951936, 846440320, 846929536,
    847418944, 847908608, 848398656, 848888960, 849378944, 849869824,
    850361024, 850852416, 851344192, 851835584, 852327872, 852820480,
    853313280, 853806464, 854299328, 854793024, 855287040, 855781312,
    856275904, 856770752, 857265344, 857760704, 858256448, 858752448,
    859248704, 859744768, 860241600, 860738752, 861236160, 861733888,
    862231360, 862729600, 863228160, 863727104, 864226176, 864725696,
    865224896, 865724864, 866225152, 866725760, 867226688, 867727296,
    868228736, 868730496, 869232576, 869734912, 870236928, 870739904,
    871243072, 871746560, 872250368, 872754496, 873258240, 873762880,
    874267840, 874773184, 875278720, 875783936, 876290112, 876796480,
    877303232, 877810176, 878317504, 878824512, 879332416, 879840576,
    880349056, 880857792, 881366272, 881875712, 882385280, 882895296,
    883405440, 883915456, 884426304, 884937408, 885448832, 885960512,
    886472512, 886984192, 887496768, 888009728, 888522944, 889036352,
    889549632, 890063680, 890578048, 891092736, 891607680, 892122368,
    892637952, 893153792, 893670016, 894186496, 894703232, 895219648,
    895737024, 896254720, 896772672, 897290880, 897808896, 898327744,
    898846912, 899366336, 899886144, 900405568, 900925952, 901446592,
    901967552, 902488768, 903010368, 903531584, 904053760, 904576256,
    905099008, 905622016, 906144896, 906668480, 907192512, 907716800,
    908241408, 908765632, 909290816, 909816256, 910342144, 910868160,
    911394624, 911920768, 912447680, 912975104, 913502720, 914030592,
    914558208, 915086784, 915615552, 916144768, 916674176, 917203968,
    917733440, 918263744, 918794496, 919325440, 919856704, 920387712,
    920919616, 921451840, 921984320, 922517184, 923049728, 923583168,
    924116928, 924651008, 925185344, 925720000, 926254336, 926789696,
    927325312, 927861120, 928397440, 928933376, 929470208, 930007296,
    930544768, 931082560, 931619968, 932158464, 932697152, 933236160,
    933775488, 934315072, 934854464, 935394688, 935935296, 936476224,
    937017344, 937558208, 938100160, 938642304, 939184640, 939727488,
    940269888, 940813312, 941357056, 941900992, 942445440, 942990016,
    943534400, 944079680, 944625280, 945171200, 945717440, 946263360,
    946810176, 947357376, 947904832, 948452672, 949000192, 949548608,
    950097280, 950646400, 951195776, 951745472, 952294912, 952845184,
    953395904, 953946880, 954498176, 955049216, 955601088, 956153408,
    956705920, 957258816, 957812032, 958364928, 958918848, 959472960,
    960027456, 960582272, 961136768, 961692224, 962248000, 962804032,
    963360448, 963916608, 964473600, 965031040, 965588736, 966146816,
    966705152, 967263168, 967822144, 968381440, 968941120, 969501056,
    970060736, 970621376, 971182272, 971743488, 972305088, 972866368,
    973428608, 973991104, 974554048, 975117312, 975680768, 976243968,
    976808192, 977372736, 977937536, 978502656, 979067584, 979633344,
    980199488, 980765888, 981332736, 981899200, 982466688, 983034432,
    983602624, 984171008, 984739776, 985308160, 985877632, 986447360,
    987017472, 987587904, 988157952, 988729088, 989300416, 989872192,
    990444224, 991016000, 991588672, 992161728, 992735168, 993308864,
    993882880, 994456576, 995031296, 995606336, 996181696, 996757440,
    997332800, 997909184, 998485888, 999062912, 999640256, 1000217984,
    1000795392, 1001373696, 1001952448, 1002531520, 1003110848, 1003689920,
    1004270016, 1004850304, 1005431040, 1006012160, 1006592832, 1007174592,
    1007756608, 1008339008, 1008921792, 1009504768, 1010087552, 1010671296,
    1011255360, 1011839808, 1012424576, 1013009024, 1013594368, 1014180160,
    1014766272, 1015352768, 1015938880, 1016526016, 1017113472, 1017701248,
    1018289408, 1018877824, 1019465984, 1020055104, 1020644672, 1021234496,
    1021824768, 1022414528, 1023005440, 1023596608, 1024188160, 1024780096,
    1025371584, 1025964160, 1026557120, 1027150336, 1027744000, 1028337920,
    1028931520, 1029526144, 1030121152, 1030716480, 1031312128, 1031907456,
    1032503808, 1033100480, 1033697536, 1034294912, 1034892032, 1035490048,
    1036088512, 1036687232, 1037286336, 1037885824, 1038484928, 1039085056,
    1039685632, 1040286464, 1040887680, 1041488448, 1042090368, 1042692608,
    1043295168, 1043898176, 1044501440, 1045104384, 1045708288, 1046312640,
    1046917376, 1047522368, 1048127040, 1048732800, 1049338816, 1049945280,
    1050552128, 1051158528, 1051765952, 1052373824, 1052982016, 1053590592,
    1054199424, 1054807936, 1055417600, 1056027456, 1056637760, 1057248448,
    1057858752, 1058470016, 1059081728, 1059693824, 1060306304, 1060918336,
    1061531392, 1062144896, 1062758656, 1063372928, 1063987392, 1064601664,
    1065216896, 1065832448, 1066448448, 1067064704, 1067680704, 1068297728,
    1068915136, 1069532864, 1070150976, 1070768640, 1071387520, 1072006720,
    1072626240, 1073246080, 1073866368, 1074486272, 1075107200, 1075728512,
    1076350208, 1076972160, 1077593856, 1078216704, 1078839680, 1079463296,
    1080087040, 1080710528, 1081335168, 1081960064, 1082585344, 1083211008,
    1083836928, 1084462592, 1085089280, 1085716352, 1086343936, 1086971648,
    1087599104, 1088227712, 1088856576, 1089485824, 1090115456, 1090745472,
    1091375104, 1092005760, 1092636928, 1093268352, 1093900160, 1094531584,
    1095164160, 1095796992, 1096430336, 1097064064, 1097697280, 1098331648,
    1098966400, 1099601536, 1100237056, 1100872832, 1101508224, 1102144768,
    1102781824, 1103419136, 1104056832, 1104694144, 1105332608, 1105971328,
    1106610432, 1107249920, 1107889152, 1108529408, 1109170048, 1109811072,
    1110452352, 1111094144, 1111735552, 1112377984, 1113020928, 1113664128,
    1114307712, 1114950912, 1115595264, 1116240000, 1116885120, 1117530624,
    1118175744, 1118821888, 1119468416, 1120115456, 1120762752, 1121410432,
    1122057856, 1122706176, 1123355136, 1124004224, 1124653824, 1125303040,
    1125953408, 1126604160, 1127255168, 1127906560, 1128557696, 1129209984,
    1129862528, 1130515456, 1131168768, 1131822592, 1132475904, 1133130368,
    1133785216, 1134440448, 1135096064, 1135751296, 1136407680, 1137064448,
    1137721472, 1138379008, 1139036800, 1139694336, 1140353024, 1141012096,
    1141671424, 1142331264, 1142990592, 1143651200, 1144312192, 1144973440,
    1145635200, 1146296448, 1146958976, 1147621760, 1148285056, 1148948608,
    1149612672, 1150276224, 1150940928, 1151606144, 1152271616, 1152937600,
    1153603072, 1154269824, 1154936832, 1155604352, 1156272128, 1156939648,
    1157608192, 1158277248, 1158946560, 1159616384, 1160286464, 1160956288,
    1161627264, 1162298624, 1162970240, 1163642368, 1164314112, 1164987008,
    1165660160, 1166333824, 1167007872, 1167681536, 1168356352, 1169031552,
    1169707136, 1170383104, 1171059584, 1171735552, 1172412672, 1173090304,
    1173768192, 1174446592, 1175124480, 1175803648, 1176483072, 1177163008,
    1177843328, 1178523264, 1179204352, 1179885824, 1180567680, 1181249920,
    1181932544, 1182614912, 1183298304, 1183982208, 1184666368, 1185351040,
    1186035328, 1186720640, 1187406464, 1188092672, 1188779264, 1189466368,
    1190152960, 1190840832, 1191528960, 1192217600, 1192906624, 1193595136,
    1194285056, 1194975232, 1195665792, 1196356736, 1197047296, 1197739136,
    1198431360, 1199123968, 1199816960, 1200510336, 1201203328, 1201897600,
    1202592128, 1203287040, 1203982464, 1204677504, 1205373696, 1206070272,
    1206767232, 1207464704, 1208161664, 1208859904, 1209558528, 1210257536,
    1210956928, 1211656832, 1212356224, 1213056768, 1213757952, 1214459392,
    1215161216, 1215862656, 1216565376, 1217268352, 1217971840, 1218675712,
    1219379200, 1220083840, 1220788992, 1221494528, 1222200448, 1222906752,
    1223612672, 1224319872, 1225027456, 1225735424, 1226443648, 1227151616,
    1227860864, 1228570496, 1229280512, 1229990912, 1230700928, 1231412096,
    1232123776, 1232835840, 1233548288, 1234261248, 1234973696, 1235687424,
    1236401536, 1237116032, 1237831040, 1238545536, 1239261312, 1239977472,
    1240694144, 1241411072, 1242128512, 1242845568, 1243563776, 1244282496,
    1245001600, 1245721088, 1246440192, 1247160448, 1247881216, 1248602368,
    1249324032, 1250045184, 1250767616, 1251490432, 1252213632, 1252937344,
    1253661440, 1254385152, 1255110016, 1255835392, 1256561152, 1257287424,
    1258013184, 1258740096, 1259467648, 1260195456, 1260923648, 1261651584,
    1262380800, 1263110272, 1263840256, 1264570624, 1265301504, 1266031872,
    1266763520, 1267495552, 1268227968, 1268961024, 1269693440, 1270427264,
    1271161472, 1271896064, 1272631168, 1273365760, 1274101632, 1274838016,
    1275574784, 1276311808, 1277049472, 1277786624, 1278525056, 1279264000,
    1280003328, 1280743040, 1281482368, 1282222976, 1282963968, 1283705344,
    1284447232, 1285188736, 1285931392, 1286674560, 1287418240, 1288162176,
    1288906624, 1289650688, 1290395904, 1291141760, 1291887872, 1292634496,
    1293380608, 1294128128, 1294875904, 1295624320, 1296373120, 1297122304,
    1297870976, 1298621056, 1299371520, 1300122496, 1300873856, 1301624832,
    1302376960, 1303129600, 1303882752, 1304636288, 1305389312, 1306143872,
    1306898688, 1307654016, 1308409600, 1309165696, 1309921536, 1310678528,
    1311435904, 1312193920, 1312952192, 1313710080, 1314469248, 1315228928,
    1315988992, 1316749568, 1317509632, 1318271104, 1319032960, 1319795200,
    1320557952, 1321321088, 1322083840, 1322847872, 1323612416, 1324377216,
    1325142656, 1325907584, 1326673920, 1327440512, 1328207744, 1328975360,
    1329742464, 1330510976, 1331279872, 1332049152, 1332819072, 1333589248,
    1334359168, 1335130240, 1335901824, 1336673920, 1337446400, 1338218368,
    1338991744, 1339765632, 1340539904, 1341314560, 1342088832, 1342864512,
    1343640576, 1344417024, 1345193984, 1345971456, 1346748416, 1347526656,
    1348305408, 1349084672, 1349864320, 1350643456, 1351424000, 1352205056,
    1352986496, 1353768448, 1354550784, 1355332608, 1356115968, 1356899712,
    1357683840, 1358468480, 1359252608, 1360038144, 1360824192, 1361610624,
    1362397440, 1363183872, 1363971712, 1364760064, 1365548672, 1366337792,
    1367127424, 1367916672, 1368707200, 1369498240, 1370289664, 1371081472,
    1371873024, 1372665856, 1373459072, 1374252800, 1375047040, 1375840768,
    1376635904, 1377431552, 1378227584, 1379024000, 1379820928, 1380617472,
    1381415296, 1382213760, 1383012480, 1383811840, 1384610560, 1385410816,
    1386211456, 1387012480, 1387814144, 1388615168, 1389417728, 1390220672,
    1391024128, 1391827968, 1392632320, 1393436288, 1394241536, 1395047296,
    1395853568, 1396660224, 1397466368, 1398274048, 1399082112, 1399890688,
    1400699648, 1401508224, 1402318080, 1403128576, 1403939456, 1404750848,
    1405562624, 1406374016, 1407186816, 1408000000, 1408813696, 1409627904,
    1410441728, 1411256704, 1412072320, 1412888320, 1413704960, 1414521856,
    1415338368, 1416156288, 1416974720, 1417793664, 1418612992, 1419431808,
    1420252160, 1421072896, 1421894144, 1422715904, 1423537280, 1424359808,
    1425183104, 1426006784, 1426830848, 1427655296, 1428479488, 1429305088,
    1430131072, 1430957568, 1431784576, 1432611072, 1433438976, 1434267392,
    1435096192, 1435925632, 1436754432, 1437584768, 1438415616, 1439246848,
    1440078720, 1440910848, 1441742720, 1442575872, 1443409664, 1444243584,
    1445078400, 1445912576, 1446748032, 1447584256, 1448420864, 1449257856,
    1450094464, 1450932480, 1451771008, 1452609920, 1453449472, 1454289408,
    1455128960, 1455969920, 1456811264, 1457653248, 1458495616, 1459337600,
    1460180864, 1461024768, 1461869056, 1462713984, 1463558272, 1464404096,
    1465250304, 1466097152, 1466944384, 1467792128, 1468639488, 1469488256,
    1470337408, 1471187200, 1472037376, 1472887168, 1473738368, 1474589952,
    1475442304, 1476294912, 1477148160, 1478000768, 1478854912, 1479709696,
    1480564608, 1481420288, 1482275456, 1483132160, 1483989248, 1484846976,
    1485704960, 1486562688, 1487421696, 1488281344, 1489141504, 1490002048,
    1490863104, 1491723776, 1492585856, 1493448448, 1494311424, 1495175040,
    1496038144, 1496902656, 1497767808, 1498633344, 1499499392, 1500365056,
    1501232128, 1502099712, 1502967808, 1503836416, 1504705536, 1505574016,
    1506444032, 1507314688, 1508185856, 1509057408, 1509928576, 1510801280,
    1511674240, 1512547840, 1513421952, 1514295680, 1515170816, 1516046464,
    1516922624, 1517799296, 1518676224, 1519552896, 1520431104, 1521309824,
    1522188928, 1523068800, 1523948032, 1524828672, 1525709824, 1526591616,
    1527473792, 1528355456, 1529238784, 1530122496, 1531006720, 1531891712,
    1532776832, 1533661824, 1534547968, 1535434880, 1536322304, 1537210112,
    1538097408, 1538986368, 1539875840, 1540765696, 1541656192, 1542547072,
    1543437440, 1544329472, 1545221888, 1546114944, 1547008384, 1547901440,
    1548796032, 1549691136, 1550586624, 1551482752, 1552378368, 1553275520,
    1554173184, 1555071232, 1555970048, 1556869248, 1557767936, 1558668288,
    1559568896, 1560470272, 1561372032, 1562273408, 1563176320, 1564079616,
    1564983424, 1565888000, 1566791808, 1567697408, 1568603392, 1569509760,
    1570416896, 1571324416, 1572231424, 1573140096, 1574049152, 1574958976,
    1575869184, 1576778752, 1577689984, 1578601728, 1579514112, 1580426880,
    1581339264, 1582253056, 1583167488, 1584082432, 1584997888, 1585913984,
    1586829440, 1587746304, 1588663936, 1589582080, 1590500736, 1591418880,
    1592338560, 1593258752, 1594179584, 1595100928, 1596021632, 1596944000,
    1597866880, 1598790272, 1599714304, 1600638848, 1601562752, 1602488320,
    1603414272, 1604340992, 1605268224, 1606194816, 1607123072, 1608051968,
    1608981120, 1609911040, 1610841344, 1611771264, 1612702848, 1613634688,
    1614567168, 1615500288, 1616432896, 1617367040, 1618301824, 1619237120,
    1620172800, 1621108096, 1622044928, 1622982272, 1623920128, 1624858752,
    1625797632, 1626736256, 1627676416, 1628616960, 1629558272, 1630499968,
    1631441152, 1632384000, 1633327232, 1634271232, 1635215744, 1636159744,
    1637105152, 1638051328, 1638998016, 1639945088, 1640892928, 1641840128,
    1642788992, 1643738368, 1644688384, 1645638784, 1646588672, 1647540352,
    1648492416, 1649445120, 1650398464, 1651351168, 1652305408, 1653260288,
    1654215808, 1655171712, 1656128256, 1657084288, 1658041856, 1659000064,
    1659958784, 1660918272, 1661876992, 1662837376, 1663798400, 1664759936,
    1665721984, 1666683520, 1667646720, 1668610560, 1669574784, 1670539776,
    1671505024, 1672470016, 1673436544 };


#if 0 /* NOT NEEDED USES TOO MUCH CPU */

void _WM_DynamicVolumeAdjust(struct _mdi *mdi, int32_t *tmp_buffer, uint32_t buffer_used) {

    uint32_t i = 0;
    uint32_t j = 0;

    int8_t peak_set = 0;
    int32_t prev_val = 0;
    uint32_t peak_ofs = 0;
    int32_t peak = mdi->dyn_vol_peak;

    double volume_to_reach = mdi->dyn_vol_to_reach;
    double volume = mdi->dyn_vol;
    double volume_adjust = mdi->dyn_vol_adjust;
    double tmp_output = 0.0;

#define MAX_DYN_VOL 1.0

    for (i = 0; i < buffer_used; i++) {
        if ((i == 0) || (i > peak_ofs)) {
            /* Find Next Peak/Troff */
            peak_set = 0;
            prev_val = peak;
            peak_ofs = 0;
            for (j = i; j < buffer_used; j++) {
                if (peak_set == 0) {
                    /* find what direction the data is going */
                    if (prev_val > tmp_buffer[j]) {
                        /* Going Down */
                        peak_set = -1;
                    } else if (prev_val < tmp_buffer[j]) {
                        /* Doing Up */
                        peak_set = 1;
                    } else {
                        /* No direction, keep looking */
                        prev_val = tmp_buffer[j];
                        continue;
                    }
                }

                if (peak_set == 1) {
                    /* Data is going up */
                    if (peak < tmp_buffer[j]) {
                        peak = tmp_buffer[j];
                        peak_ofs = j;
                    } else if (peak > tmp_buffer[j]) {
                        /* Data is starting to go down, we found the peak */
                        break;
                    }
                } else { /* assume peak_set == -1 */
                    /* Data is going down */
                    if (peak > tmp_buffer[j]) {
                        peak = tmp_buffer[j];
                        peak_ofs = j;
                    } else if (peak < tmp_buffer[j]) {
                        /* Data is starting to go up, we found the troff */
                        break;
                    }
                }

                prev_val = tmp_buffer[j];
            }

            if (peak_set != 0) {
                if (peak_set == 1) {
                    if (peak > 32767) {
                        volume_to_reach = 32767.0 / (double)peak;
                    } else {
                        volume_to_reach = MAX_DYN_VOL;
                    }
                } else { /* assume peak_set == -1 */
                    if (peak < -32768) {
                        volume_to_reach = -32768.0 / (double)peak;
                    } else {
                        volume_to_reach = MAX_DYN_VOL;
                    }
                }
            } else {
                /* No peak found, set volume we want to normal */
                volume_to_reach = MAX_DYN_VOL;
            }

            if (volume != volume_to_reach) {
                if (volume_to_reach == MAX_DYN_VOL) {
                    /* if we want normal volume then adjust to it slower */
                    volume_adjust = (volume_to_reach - volume) / ((double)_WM_SampleRate * 0.1);
                } else {
                    /* if we want to clamp the volume then adjust quickly */
                    volume_adjust = (volume_to_reach - volume) / ((double)_WM_SampleRate * 0.0001);
                }
            }
        }

        /* First do we need to do volume adjustments */
        if ((volume_adjust != 0.0) && (volume != volume_to_reach)) {
                volume += volume_adjust;
                if (volume_adjust > 0.0) {
                    /* if increasing the volume */
                    if (volume >= MAX_DYN_VOL) {
                        /* we dont boost volume */
                        volume = MAX_DYN_VOL;
                        volume_adjust = 0.0;
                    } else if (volume > volume_to_reach) {
                        /* we dont want to go above the level we wanted */
                        volume = volume_to_reach;
                        volume_adjust = 0.0;
                    }
                } else {
                    /* decreasing the volume */
                    if (volume < volume_to_reach) {
                        /* we dont want to go below the level we wanted */
                        volume = volume_to_reach;
                        volume_adjust = 0.0;
                    }
                }
            }

        /* adjust buffer volume */
        tmp_output = (double)tmp_buffer[i] * volume;
        tmp_buffer[i] = (int32_t)tmp_output;
    }

    /* store required values */
    mdi->dyn_vol_adjust = volume_adjust;
    mdi->dyn_vol_peak = peak;
    mdi->dyn_vol = volume;
    mdi->dyn_vol_to_reach = volume_to_reach;
}

#endif

/* Should be called in any function that effects note volumes */
void _WM_AdjustNoteVolumes(struct _mdi *mdi, uint8_t ch, struct _note *nte) {
    double premix_dBm;
    double premix_lin;
    int pan_ofs;
    double premix_dBm_left;
    double premix_dBm_right;
    double premix_left;
    double premix_right;
    double volume_adj;
    uint32_t vol_ofs;

    /*
     Pointless CPU heating checks to shoosh up a compiler
     */
    if (ch > 0x0f) ch = 0x0f;

    if (nte->ignore_chan_events) return;

    pan_ofs = mdi->channel[ch].balance + mdi->channel[ch].pan - 64;

    vol_ofs = (nte->velocity * ((mdi->channel[ch].expression * mdi->channel[ch].volume) / 127)) / 127;
    if (vol_ofs > 127) vol_ofs = 127;

    /*
     This value is to reduce the chance of clipping.
     Higher value means lower overall volume,
     Lower value means higher overall volume.
     NOTE: The lower the value the higher the chance of clipping.
     FIXME: Still needs tuning. Clipping heard at a value of 3.75
     */
#define VOL_DIVISOR 4.0
    volume_adj = ((double)_WM_MasterVolume / 1024.0) / VOL_DIVISOR;

    MIDI_EVENT_DEBUG(_WM_FUNCTION,ch, 0);

    if (pan_ofs > 127) pan_ofs = 127;
    else if (pan_ofs < 0) pan_ofs = 0;
    premix_dBm_left = dBm_pan_volume[(127-pan_ofs)];
    premix_dBm_right = dBm_pan_volume[pan_ofs];

    if (mdi->extra_info.mixer_options & WM_MO_LOG_VOLUME) {
        premix_dBm = dBm_volume[vol_ofs];

        premix_dBm_left += premix_dBm;
        premix_dBm_right += premix_dBm;

        premix_left = (pow(10.0, (premix_dBm_left / 20.0))) * volume_adj;
        premix_right = (pow(10.0, (premix_dBm_right / 20.0))) * volume_adj;
    } else {
        premix_lin = (double)(_WM_lin_volume[vol_ofs]) / 1024.0;

        premix_left = premix_lin * pow(10.0, (premix_dBm_left / 20)) * volume_adj;
        premix_right = premix_lin * pow(10.0, (premix_dBm_right / 20)) * volume_adj;
    }
    nte->left_mix_volume = (int32_t)(premix_left * 1024.0);
    nte->right_mix_volume = (int32_t)(premix_right * 1024.0);
}

/* Should be called in any function that effects channel volumes */
/* Calling this function with a value > 15 will make it adjust notes on all channels */
void _WM_AdjustChannelVolumes(struct _mdi *mdi, uint8_t ch) {
    struct _note *nte = mdi->note;
    if (nte != NULL) {
        do {
            if (ch <= 15) {
                if ((nte->noteid >> 8) == ch) {
                    goto _DO_ADJUST;
                }
            } else {
            _DO_ADJUST:
                if (!nte->ignore_chan_events) {
                    _WM_AdjustNoteVolumes(mdi, ch, nte);
                    if (nte->replay) _WM_AdjustNoteVolumes(mdi, ch, nte->replay);
                }
            }
            nte = nte->next;
        } while (nte != NULL);
    }
}

float _WM_GetSamplesPerTick(uint32_t divisions, uint32_t tempo) {
    float microseconds_per_tick;
    float secs_per_tick;
    float samples_per_tick;

    /* Slow but needed for accuracy */
    microseconds_per_tick = (float) tempo / (float) divisions;
    secs_per_tick = microseconds_per_tick / 1000000.0f;
    samples_per_tick = _WM_SampleRate * secs_per_tick;

    return (samples_per_tick);
}

int _WM_AddDelayToLastEvent(struct _mdi *mdi, float sample_count_f,
                            float *sample_remainder) {
    uint32_t sample_count;

    /* the song length is a uint32_t sample count, about 27 hours at 44.1kHz */
    if (sample_count_f < 0.0f || sample_count_f >= 4294967296.0f) goto too_long;
    sample_count = (uint32_t) sample_count_f;
    if (sample_count > UINT32_MAX - mdi->extra_info.approx_total_samples) goto too_long;

    *sample_remainder = sample_count_f - (float) sample_count;
    mdi->events[mdi->event_count - 1].samples_to_next += sample_count;
    mdi->extra_info.approx_total_samples += sample_count;
    return (0);

too_long:
    _WM_GLOBAL_ERROR(WM_ERR_CORUPT, "(song too long)", 0);
    return (-1);
}

/* returns 0 on success, -1 if the pool couldn't be grown. Callers must abort
   their write on -1, since events[event_count] is not valid to touch */
static int _WM_CheckEventMemoryPool(struct _mdi *mdi) {
    if ((mdi->event_count + 1) >= mdi->events_size) {
        uint32_t new_size = mdi->events_size + MEM_CHUNK;
        size_t bytes = (size_t)new_size * sizeof(struct _event);
        struct _event *new_events;
        /* refuse on uint32_t wrap or size_t overflow on the byte-size math
           (the byte overflow only bites on 32-bit hosts) */
        if (new_size < mdi->events_size
            || bytes / sizeof(struct _event) != new_size) {
            _WM_GLOBAL_ERROR(WM_ERR_MEM, NULL, 0);
            return (-1);
        }
        new_events = (struct _event *) realloc(mdi->events, bytes);
        if (new_events == NULL) {
            _WM_GLOBAL_ERROR(WM_ERR_MEM, NULL, errno);
            return (-1);
        }
        mdi->events = new_events;
        mdi->events_size = new_size;
    }
    return (0);
}

void _WM_do_note_off_extra(struct _note *nte) {

    MIDI_EVENT_DEBUG(_WM_FUNCTION,0, 0);
    nte->is_off = 0;

    if (!(nte->modes & SAMPLE_ENVELOPE)) {
        if (nte->modes & SAMPLE_LOOP) {
            nte->modes ^= SAMPLE_LOOP;
        }
        nte->env_inc = 0;

    } else if (nte->hold) {
        nte->hold |= HOLD_OFF;
    } else if (nte->modes & SAMPLE_CLAMPED) {
        if (nte->env < 5) {
            nte->env = 5;
            if (nte->env_level > nte->sample->env_target[5]) {
                nte->env_inc = -nte->sample->env_rate[5];
            } else {
                nte->env_inc = nte->sample->env_rate[5];
            }
        }
    } else if (nte->env < 3) {
        /* GUS/timidity release semantics: the envelope resumes at stage 3
           on note off (stages 3-5 are the release phases). Entering at 4
           skips the release entirely on patches that keep it in stage 3
           (issue #229). */
        nte->env = 3;
        if (nte->env_level > nte->sample->env_target[3]) {
            nte->env_inc = -nte->sample->env_rate[3];
        } else {
            nte->env_inc = nte->sample->env_rate[3];
        }
    }
}


void _WM_do_midi_divisions(struct _mdi *mdi, struct _event_data *data) {
    /* placeholder function so we can record divisions in the event stream
       for conversion function _WM_Event2Midi() */
    WMIDI_UNUSED(mdi);
    WMIDI_UNUSED(data);
    return;
}

void _WM_do_note_off(struct _mdi *mdi, struct _event_data *data) {
    struct _note *nte;
    uint8_t ch = data->channel;

    MIDI_EVENT_DEBUG(_WM_FUNCTION,ch, data->data.value);

    nte = &mdi->note_table[0][ch][(data->data.value >> 8)];
    if (!nte->active) {
        nte = &mdi->note_table[1][ch][(data->data.value >> 8)];
        if (!nte->active) {
            return;
        }
    }

    if ((mdi->channel[ch].isdrum) && (!(nte->modes & SAMPLE_LOOP))) {
        return;
    }

    if ((nte->modes & SAMPLE_ENVELOPE) && (nte->env == 0)) {
        /* This is a fix for notes that end before the
           initial step of the envelope has completed
           making it impossible to hear them at times. */
        nte->is_off = 1;
    } else {
        _WM_do_note_off_extra(nte);
    }
}

/* cents_adjust is an extra detune applied on top of the channel pitch bend,
   used by the vibrato LFO. Pass 0 for the unmodulated increment. */
static inline uint32_t get_inc_detune(struct _mdi *mdi, struct _note *nte,
                                      int32_t cents_adjust) {
    int ch = nte->noteid >> 8;
    int32_t note_f;
    uint32_t freq;

    if (__builtin_expect((nte->patch->note != 0), 0)) {
        note_f = nte->patch->note * 100;
    } else {
        note_f = (nte->noteid & 0x7f) * 100;
    }
    note_f += mdi->channel[ch].pitch_adjust + cents_adjust;
    {
        /* Apply GUS keyboard frequency scaling (Ultrasound SDK 13.4).
           int64 intermediate: guards against int32 overflow on corrupt
           patch fields; the note_f clamp below then bounds the result. */
        int32_t pivot = (int32_t)nte->sample->scale_frequency * 100;
        int64_t scaled = (int64_t)(note_f - pivot) * (int32_t)nte->sample->scale_factor / 1024;
        note_f = (int32_t)(pivot + scaled);
    }
    if (__builtin_expect((note_f < 0), 0)) {
        note_f = 0;
    } else if (__builtin_expect((note_f > 12700), 0)) {
        note_f = 12700;
    }
    freq = _WM_freq_table[(note_f % 1200)] >> (10 - (note_f / 1200));
    if (__builtin_expect((nte->sample->inc_div == 0), 0)) {
        return 0;
    }
    return (((freq / ((_WM_SampleRate * 100) / 1024)) * 1024
             / nte->sample->inc_div));
}

static inline uint32_t get_inc(struct _mdi *mdi, struct _note *nte) {
    return get_inc_detune(mdi, nte, 0);
}

/*
 * Vibrato depth for a channel, in cents at full LFO travel. Zero means the
 * note needs no LFO processing at all, which is the common case.
 */
static inline int32_t get_vib_depth(struct _mdi *mdi, uint8_t ch) {
    int32_t depth;

    if (mdi->channel[ch].modulation == 0)
        return 0;

    depth = ((int32_t)mdi->channel[ch].modulation
             * mdi->channel[ch].mod_depth_range) / 127;

    if (depth > VIB_DEPTH_MAX)
        depth = VIB_DEPTH_MAX;
    return depth;
}

/*
 * Set up (or tear down) the LFO on a single note. Called when CC1 changes and
 * at note-on. Resets LFO phase so vibrato always starts from centre pitch.
 */
static void set_note_vibrato(struct _mdi *mdi, struct _note *nte) {
    uint8_t ch = nte->noteid >> 8;
    int32_t depth = get_vib_depth(mdi, ch);

    nte->vib_depth = depth;
    /* Phase 0 is the centre of the triangle, so sample_inc is the plain
       unmodulated increment either way; the LFO takes over from the next
       block onwards. */
    nte->vib_phase = 0;
    nte->sample_inc = get_inc(mdi, nte);

    if (depth == 0) {
        nte->vib_inc = 0;
        return;
    }

    /* phase advance per VIB_BLOCK samples for a VIB_RATE_HZ cycle, rounded
       to nearest so the LFO rate stays accurate at any sample rate */
    nte->vib_inc = (uint16_t)((((uint32_t)VIB_RATE_HZ * VIB_BLOCK
                                * (VIB_PHASE_MASK + 1))
                               + (_WM_SampleRate / 2)) / _WM_SampleRate);
    if (nte->vib_inc == 0)
        nte->vib_inc = 1;
}

/*
 * Advance one note's LFO by a block and recompute its sample_inc.
 * Triangle wave: cheap, and matches the GUS/TiMidity heritage.
 */
void _WM_update_note_vibrato_at_phase(struct _mdi *mdi, struct _note *nte) {
    int32_t tri;
    int32_t cents;

    /* map phase to a symmetric bipolar triangle in [-32768, +32768] */
    tri = (int32_t)nte->vib_phase;
    if (tri < 16384) {
        tri = tri * 2;                    /* rise 0 -> +32768 */
    } else if (tri < 49152) {
        tri = 65536 - (tri * 2);          /* fall +32768 -> -32768 */
    } else {
        tri = (tri * 2) - 131072;         /* rise -32768 -> 0 */
    }

    cents = (nte->vib_depth * tri) / 32768;
    nte->sample_inc = get_inc_detune(mdi, nte, cents);
}

/*
 * Advance the LFO one block, then apply it.
 */
void _WM_update_note_vibrato(struct _mdi *mdi, struct _note *nte) {
    nte->vib_phase = (uint16_t)((nte->vib_phase + nte->vib_inc)
                                & VIB_PHASE_MASK);
    _WM_update_note_vibrato_at_phase(mdi, nte);
}

/*
 * Re-evaluate vibrato for every active note on a channel.
 */
static void set_channel_vibrato(struct _mdi *mdi, uint8_t ch) {
    struct _note *note_data = mdi->note;

    while (note_data) {
        if ((note_data->noteid >> 8) == ch) {
            set_note_vibrato(mdi, note_data);
        }
        note_data = note_data->next;
    }
}

void _WM_do_note_on(struct _mdi *mdi, struct _event_data *data) {
    struct _note *nte;
    struct _note *prev_nte;
    struct _note *nte_array;
    uint32_t freq = 0;
    struct _patch *patch;
    struct _sample *sample;
    uint8_t ch = data->channel;
    uint8_t note = (data->data.value >> 8);
    uint8_t velocity = (data->data.value & 0xFF);

    if (velocity == 0x00) {
        _WM_do_note_off(mdi, data);
        return;
    }

    MIDI_EVENT_DEBUG(_WM_FUNCTION,ch, data->data.value);

    if (!mdi->channel[ch].isdrum) {
        patch = mdi->channel[ch].patch;
        if (patch == NULL) {
            return;
        }
        freq = _WM_freq_table[(note % 12) * 100] >> (10 - (note / 12));
    } else {
        patch = _WM_get_patch_data(mdi,
                               ((mdi->channel[ch].bank << 8) | note | 0x80));
        if (patch == NULL) {
            return;
        }
        if (patch->note) {
            freq = _WM_freq_table[(patch->note % 12) * 100]
            >> (10 - (patch->note / 12));
        } else {
            freq = _WM_freq_table[(note % 12) * 100] >> (10 - (note / 12));
        }
    }

    sample = _WM_get_sample_data(patch, (freq / 100));
    if (sample == NULL) {
        return;
    }

    nte = &mdi->note_table[0][ch][note];

    if (nte->active) {
        if ((nte->modes & SAMPLE_ENVELOPE) && (nte->env < 3)
            && (!(nte->hold & HOLD_OFF)))
            return;
        nte->replay = &mdi->note_table[1][ch][note];
        nte->env = 6;
        nte->env_inc = -nte->sample->env_rate[6];
        nte = nte->replay;
    } else {
        if (mdi->note_table[1][ch][note].active) {
            if ((nte->modes & SAMPLE_ENVELOPE) && (nte->env < 3)
                && (!(nte->hold & HOLD_OFF)))
                return;
            mdi->note_table[1][ch][note].replay = nte;
            mdi->note_table[1][ch][note].env = 6;
            mdi->note_table[1][ch][note].env_inc =
            -mdi->note_table[1][ch][note].sample->env_rate[6];
        } else {
            nte_array = mdi->note;
            if (nte_array == NULL) {
                mdi->note = nte;
            } else {
                do {
                    prev_nte = nte_array;
                    nte_array = nte_array->next;
                } while (nte_array);
                prev_nte->next = nte;
            }
            nte->active = 1;
            nte->next = NULL;
        }
    }
    nte->noteid = (ch << 8) | note;
    nte->patch = patch;
    nte->sample = sample;
    nte->sample_pos = 0;
    /* sets base_inc, sample_inc and any vibrato state for this channel */
    set_note_vibrato(mdi, nte);
    nte->velocity = velocity;
    nte->env = 0;
    nte->env_inc = nte->sample->env_rate[0];
    nte->env_level = 0;
    nte->modes = sample->modes;
    nte->hold = mdi->channel[ch].hold;
    nte->replay = NULL;
    nte->is_off = 0;
    nte->ignore_chan_events = 0;
    _WM_AdjustNoteVolumes(mdi, ch, nte);
}

void _WM_do_aftertouch(struct _mdi *mdi, struct _event_data *data) {
    struct _note *nte;
    uint8_t ch = data->channel;

    MIDI_EVENT_DEBUG(_WM_FUNCTION,ch, data->data.value);

    nte = &mdi->note_table[0][ch][(data->data.value >> 8)];
    if (!nte->active) {
        nte = &mdi->note_table[1][ch][(data->data.value >> 8)];
        if (!nte->active) {
            return;
        }
    }

    nte->velocity = data->data.value & 0xff;
    _WM_AdjustNoteVolumes(mdi, ch, nte);
    if (nte->replay) {
        nte->replay->velocity = data->data.value & 0xff;
        _WM_AdjustNoteVolumes(mdi, ch, nte->replay);
    }
}

void _WM_do_control_bank_select(struct _mdi *mdi, struct _event_data *data) {
    uint8_t ch = data->channel;
    MIDI_EVENT_DEBUG(_WM_FUNCTION,ch, data->data.value);
    mdi->channel[ch].bank = data->data.value;
}

void _WM_do_control_channel_modulation(struct _mdi *mdi,
                                       struct _event_data *data) {
    uint8_t ch = data->channel;
    MIDI_EVENT_DEBUG(_WM_FUNCTION,ch, data->data.value);

    if (mdi->channel[ch].modulation == data->data.value)
        return;

    mdi->channel[ch].modulation = data->data.value;

    /* Reset the LFO phase so vibrato starts from centre pitch instead of
       jumping mid-cycle, as TiMidity++ does in update_modulation_wheel(). */
    set_channel_vibrato(mdi, ch);
}

void _WM_do_control_data_entry_course(struct _mdi *mdi,
                                         struct _event_data *data) {
    uint8_t ch = data->channel;
    int data_tmp;
    MIDI_EVENT_DEBUG(_WM_FUNCTION,ch, data->data.value);

    if ((mdi->channel[ch].reg_non == 0)
        && (mdi->channel[ch].reg_data == 0x0000)) { /* Pitch Bend Range */
        data_tmp = mdi->channel[ch].pitch_range % 100;
        mdi->channel[ch].pitch_range = data->data.value * 100 + data_tmp;
    /*  printf("Data Entry Course: pitch_range: %i\n\r",mdi->channel[ch].pitch_range);*/
    /*  printf("Data Entry Course: data %li\n\r",data->data.value);*/
    } else if ((mdi->channel[ch].reg_non == 0)
        && (mdi->channel[ch].reg_data == 0x0005)) { /* Modulation Depth Range */
        /* GM2/SF2: MSB is in semitones, so 1 unit == 100 cents of vibrato
           depth at full wheel. */
        mdi->channel[ch].mod_depth_range = (int16_t)(data->data.value * 100);
        set_channel_vibrato(mdi, ch);
    }
}

void _WM_do_control_channel_volume(struct _mdi *mdi,
                                      struct _event_data *data) {
    uint8_t ch = data->channel;
    MIDI_EVENT_DEBUG(_WM_FUNCTION,ch, data->data.value);

    mdi->channel[ch].volume = data->data.value;
    _WM_AdjustChannelVolumes(mdi, ch);
}

void _WM_do_control_channel_balance(struct _mdi *mdi,
                                       struct _event_data *data) {
    uint8_t ch = data->channel;
    MIDI_EVENT_DEBUG(_WM_FUNCTION,ch, data->data.value);

    mdi->channel[ch].balance = data->data.value;
    _WM_AdjustChannelVolumes(mdi, ch);
}

void _WM_do_control_channel_pan(struct _mdi *mdi, struct _event_data *data) {
    uint8_t ch = data->channel;
    MIDI_EVENT_DEBUG(_WM_FUNCTION,ch, data->data.value);

    mdi->channel[ch].pan = data->data.value;
    _WM_AdjustChannelVolumes(mdi, ch);
}

void _WM_do_control_channel_expression(struct _mdi *mdi,
                                          struct _event_data *data) {
    uint8_t ch = data->channel;
    MIDI_EVENT_DEBUG(_WM_FUNCTION,ch, data->data.value);

    mdi->channel[ch].expression = data->data.value;
    _WM_AdjustChannelVolumes(mdi, ch);
}

void _WM_do_control_data_entry_fine(struct _mdi *mdi,
                                       struct _event_data *data) {
    uint8_t ch = data->channel;
    int data_tmp;
    MIDI_EVENT_DEBUG(_WM_FUNCTION,ch, data->data.value);

    if ((mdi->channel[ch].reg_non == 0)
      && (mdi->channel[ch].reg_data == 0x0000)) { /* Pitch Bend Range */
        data_tmp = mdi->channel[ch].pitch_range / 100;
        mdi->channel[ch].pitch_range = (data_tmp * 100) + data->data.value;
    /*  printf("Data Entry Fine: pitch_range: %i\n\r",mdi->channel[ch].pitch_range);*/
    /*  printf("Data Entry Fine: data: %li\n\r", data->data.value);*/
    } else if ((mdi->channel[ch].reg_non == 0)
      && (mdi->channel[ch].reg_data == 0x0005)) { /* Modulation Depth Range */
        /* LSB refines the semitone MSB in 128ths, i.e. ~0.78 cents per unit */
        data_tmp = (mdi->channel[ch].mod_depth_range / 100) * 100;
        mdi->channel[ch].mod_depth_range =
            (int16_t)(data_tmp + ((data->data.value * 100) / 128));
        set_channel_vibrato(mdi, ch);
    }
}

void _WM_do_control_channel_hold(struct _mdi *mdi, struct _event_data *data) {
    struct _note *note_data = mdi->note;
    uint8_t ch = data->channel;
    MIDI_EVENT_DEBUG(_WM_FUNCTION,ch, data->data.value);

    if (data->data.value > 63) {
        mdi->channel[ch].hold = 1;
    } else {
        mdi->channel[ch].hold = 0;
        if (note_data) {
            do {
                if ((note_data->noteid >> 8) == ch) {
                    if (note_data->hold & HOLD_OFF) {
                        if (note_data->modes & SAMPLE_ENVELOPE) {
                            if (note_data->modes & SAMPLE_CLAMPED) {
                                if (note_data->env < 5) {
                                    note_data->env = 5;
                                    if (note_data->env_level
                                        > note_data->sample->env_target[5]) {
                                        note_data->env_inc =
                                        -note_data->sample->env_rate[5];
                                    } else {
                                        note_data->env_inc =
                                        note_data->sample->env_rate[5];
                                    }
                                }
                            /*
                            } else if (note_data->modes & SAMPLE_SUSTAIN) {
                                if (note_data->env < 3) {
                                    note_data->env = 3;
                                    if (note_data->env_level
                                        > note_data->sample->env_target[3]) {
                                        note_data->env_inc =
                                        -note_data->sample->env_rate[3];
                                    } else {
                                        note_data->env_inc =
                                        note_data->sample->env_rate[3];
                                    }
                                }
                             */
                             } else if (note_data->env < 3) {
                                note_data->env = 3;
                                if (note_data->env_level
                                    > note_data->sample->env_target[3]) {
                                    note_data->env_inc =
                                    -note_data->sample->env_rate[3];
                                } else {
                                    note_data->env_inc =
                                    note_data->sample->env_rate[3];
                                }
                            }
                        } else {
                            if (note_data->modes & SAMPLE_LOOP) {
                                note_data->modes ^= SAMPLE_LOOP;
                            }
                            note_data->env_inc = 0;
                        }
                    }
                    note_data->hold = 0x00;
                }
                note_data = note_data->next;
            } while (note_data);
        }
    }
}

void _WM_do_control_data_increment(struct _mdi *mdi,
                                      struct _event_data *data) {
    uint8_t ch = data->channel;
    MIDI_EVENT_DEBUG(_WM_FUNCTION,ch, data->data.value);

    if ((mdi->channel[ch].reg_non == 0)
        && (mdi->channel[ch].reg_data == 0x0000)) { /* Pitch Bend Range */
        if (mdi->channel[ch].pitch_range < 0x3FFF)
            mdi->channel[ch].pitch_range++;
    }
}

void _WM_do_control_data_decrement(struct _mdi *mdi,
                                      struct _event_data *data) {
    uint8_t ch = data->channel;
    MIDI_EVENT_DEBUG(_WM_FUNCTION,ch, data->data.value);

    if ((mdi->channel[ch].reg_non == 0)
        && (mdi->channel[ch].reg_data == 0x0000)) { /* Pitch Bend Range */
        if (mdi->channel[ch].pitch_range > 0)
            mdi->channel[ch].pitch_range--;
    }
}
void _WM_do_control_non_registered_param_fine(struct _mdi *mdi,
                                            struct _event_data *data) {
    uint8_t ch = data->channel;
    MIDI_EVENT_DEBUG(_WM_FUNCTION,ch, data->data.value);
    mdi->channel[ch].reg_data = (mdi->channel[ch].reg_data & 0x3F80)
                                | data->data.value;
    mdi->channel[ch].reg_non = 1;
}

void _WM_do_control_non_registered_param_course(struct _mdi *mdi,
                                     struct _event_data *data) {
    uint8_t ch = data->channel;
    MIDI_EVENT_DEBUG(_WM_FUNCTION,ch, data->data.value);
    mdi->channel[ch].reg_data = (mdi->channel[ch].reg_data & 0x7F)
                                | (data->data.value << 7);
    mdi->channel[ch].reg_non = 1;
}

void _WM_do_control_registered_param_fine(struct _mdi *mdi,
                                          struct _event_data *data) {
    uint8_t ch = data->channel;
    MIDI_EVENT_DEBUG(_WM_FUNCTION,ch, data->data.value);
    mdi->channel[ch].reg_data = (mdi->channel[ch].reg_data & 0x3F80)
                                | data->data.value;
    mdi->channel[ch].reg_non = 0;
}

void _WM_do_control_registered_param_course(struct _mdi *mdi,
                                            struct _event_data *data) {
    uint8_t ch = data->channel;
    MIDI_EVENT_DEBUG(_WM_FUNCTION,ch, data->data.value);
    mdi->channel[ch].reg_data = (mdi->channel[ch].reg_data & 0x7F)
                                | (data->data.value << 7);
    mdi->channel[ch].reg_non = 0;
}

void _WM_do_control_channel_sound_off(struct _mdi *mdi,
                                      struct _event_data *data) {
    struct _note **note_data_p = &mdi->note;
    uint8_t ch = data->channel;
    MIDI_EVENT_DEBUG(_WM_FUNCTION,ch, data->data.value);

    while (*note_data_p) {
        struct _note *note_data = *note_data_p;
        if ((note_data->noteid >> 8) == ch) {
            note_data->active = 0;
            note_data->replay = NULL;
            /* unlink it */
            *note_data_p = note_data->next;
        } else {
            note_data_p = &note_data->next;
        }
    }
}

void _WM_do_control_channel_controllers_off(struct _mdi *mdi,
                                            struct _event_data *data) {
    uint8_t ch = data->channel;
    MIDI_EVENT_DEBUG(_WM_FUNCTION,ch, data->data.value);

    mdi->channel[ch].expression = 127;
    mdi->channel[ch].pressure = 127;
    mdi->channel[ch].reg_data = 0xffff;
    mdi->channel[ch].pitch_range = 200;
    mdi->channel[ch].pitch = 0;
    mdi->channel[ch].pitch_adjust = 0;
    mdi->channel[ch].hold = 0;
    mdi->channel[ch].modulation = 0;
    mdi->channel[ch].mod_depth_range = VIB_DEPTH_DEFAULT;
    set_channel_vibrato(mdi, ch);

    _WM_AdjustChannelVolumes(mdi, ch);
}

void _WM_do_control_channel_notes_off(struct _mdi *mdi,
                                      struct _event_data *data) {
    struct _note *note_data = mdi->note;
    uint8_t ch = data->channel;
    MIDI_EVENT_DEBUG(_WM_FUNCTION,ch, data->data.value);

    if (mdi->channel[ch].isdrum)
        return;
    if (note_data) {
        do {
            if ((note_data->noteid >> 8) == ch) {
                /* All Notes Off releases each note as if a note off was
                   received (normal release); only All Sound Off (CC 120)
                   silences immediately. */
                if ((note_data->modes & SAMPLE_ENVELOPE)
                    && (note_data->env == 0)) {
                    /* defer release until the initial envelope step has
                       completed, same as _WM_do_note_off */
                    note_data->is_off = 1;
                } else {
                    _WM_do_note_off_extra(note_data);
                }
            }
            note_data = note_data->next;
        } while (note_data);
    }
}

void _WM_do_control_dummy(struct _mdi *mdi, struct _event_data *data) {
#ifdef DEBUG_MIDI
    uint8_t ch = data->channel;
    MIDI_EVENT_DEBUG(_WM_FUNCTION, ch, data->data.value);
#else
    WMIDI_UNUSED(data);
#endif
    WMIDI_UNUSED(mdi);
}

void _WM_do_patch(struct _mdi *mdi, struct _event_data *data) {
    uint8_t ch = data->channel;
    MIDI_EVENT_DEBUG(_WM_FUNCTION,ch, data->data.value);
    if (!mdi->channel[ch].isdrum) {
        mdi->channel[ch].patch = _WM_get_patch_data(mdi,
                                                ((mdi->channel[ch].bank << 8) | data->data.value));
    } else {
        mdi->channel[ch].bank = data->data.value;
    }
}

void _WM_do_channel_pressure(struct _mdi *mdi, struct _event_data *data) {
    uint8_t ch = data->channel;
    struct _note *note_data = mdi->note;
    MIDI_EVENT_DEBUG(_WM_FUNCTION,ch, data->data.value);

    mdi->channel[ch].pressure = data->data.value;

    while (note_data) {
        if (!note_data->ignore_chan_events) {
            if ((note_data->noteid >> 8) == ch) {
                note_data->velocity = data->data.value & 0xff;
                _WM_AdjustNoteVolumes(mdi, ch, note_data);
                if (note_data->replay) {
                    note_data->replay->velocity = data->data.value & 0xff;
                    _WM_AdjustNoteVolumes(mdi, ch, note_data->replay);
                }
            }
        }
        note_data = note_data->next;
    }
}

void _WM_do_pitch(struct _mdi *mdi, struct _event_data *data) {
    struct _note *note_data = mdi->note;
    uint8_t ch = data->channel;

    MIDI_EVENT_DEBUG(_WM_FUNCTION,ch, data->data.value);
    mdi->channel[ch].pitch = data->data.value - 0x2000;

    if (mdi->channel[ch].pitch < 0) {
        mdi->channel[ch].pitch_adjust = mdi->channel[ch].pitch_range
        * mdi->channel[ch].pitch / 8192;
    } else {
        mdi->channel[ch].pitch_adjust = mdi->channel[ch].pitch_range
        * mdi->channel[ch].pitch / 8191;
    }

    if (note_data) {
        do {
            if ((note_data->noteid >> 8) == ch) {
                if (note_data->vib_depth == 0) {
                    note_data->sample_inc = get_inc(mdi, note_data);
                } else {
                    /* Re-apply the bend at the LFO's current phase so the
                       bend lands immediately rather than at the next block,
                       without disturbing the vibrato cycle. */
                    _WM_update_note_vibrato_at_phase(mdi, note_data);
                }
            }
            note_data = note_data->next;
        } while (note_data);
    }
}

void _WM_do_sysex_roland_drum_track(struct _mdi *mdi, struct _event_data *data) {
    uint8_t ch = data->channel;

    MIDI_EVENT_DEBUG(_WM_FUNCTION,ch, data->data.value);

    if (data->data.value > 0) {
        mdi->channel[ch].isdrum = 1;
        mdi->channel[ch].patch = NULL;
    } else {
        mdi->channel[ch].isdrum = 0;
        mdi->channel[ch].patch = _WM_get_patch_data(mdi, 0);
    }
}

void _WM_do_sysex_gm_reset(struct _mdi *mdi, struct _event_data *data) {
    int i;

    if (data != NULL) {
        MIDI_EVENT_DEBUG(_WM_FUNCTION,data->channel, data->data.value);
    } else {
        MIDI_EVENT_DEBUG(_WM_FUNCTION,0, 0);
    }

    for (i = 0; i < 16; i++) {
        mdi->channel[i].bank = 0;
        if (i != 9) {
            mdi->channel[i].patch = _WM_get_patch_data(mdi, 0);
        } else {
            mdi->channel[i].patch = NULL;
        }
        mdi->channel[i].hold = 0;
        mdi->channel[i].volume = 100;
        mdi->channel[i].pressure = 127;
        mdi->channel[i].expression = 127;
        mdi->channel[i].balance = 64;
        mdi->channel[i].pan = 64;
        mdi->channel[i].pitch = 0;
        mdi->channel[i].pitch_range = 200;
        mdi->channel[i].reg_data = 0xFFFF;
        mdi->channel[i].isdrum = 0;
        mdi->channel[i].modulation = 0;
        mdi->channel[i].mod_depth_range = VIB_DEPTH_DEFAULT;
        /* Clear vibrato on any sounding note too, the same way CC 121 does;
           otherwise a note held across the reset keeps modulating. */
        set_channel_vibrato(mdi, (uint8_t)i);
    }
    /* I would not expect notes to be active when this event
     triggers but we'll adjust active notes as well just in case */
    _WM_AdjustChannelVolumes(mdi,16); /* A setting > 15 adjusts all channels */

    mdi->channel[9].isdrum = 1;
}

void _WM_do_sysex_roland_reset(struct _mdi *mdi, struct _event_data *data) {
#ifdef DEBUG_MIDI
    uint8_t ch = data->channel;
    MIDI_EVENT_DEBUG(_WM_FUNCTION, ch, data->data.value);
#else
    WMIDI_UNUSED(data);
#endif
    _WM_do_sysex_gm_reset(mdi,data);
}

void _WM_do_sysex_yamaha_reset(struct _mdi *mdi, struct _event_data *data) {
#ifdef DEBUG_MIDI
    uint8_t ch = data->channel;
    MIDI_EVENT_DEBUG(_WM_FUNCTION, ch, data->data.value);
#else
    WMIDI_UNUSED(data);
#endif
    _WM_do_sysex_gm_reset(mdi,data);
}

void _WM_Release_Allowance(struct _mdi *mdi) {
    uint32_t release = 0;
    uint32_t longest_release = 0;

    struct _note *note = mdi->note;

    while (note != NULL) {

        if (note->modes & SAMPLE_ENVELOPE) {
            /* ensure envelope is in a release state; release starts at
               stage 3 (see _WM_do_note_off_extra) */
            if (note->env < 3) {
                note->env = 3;
            }

            /* make sure this is set */
            note->env_inc = -note->sample->env_rate[note->env];

            release = note->env_level / -note->env_inc;

            /* a non-looping sample can't ring longer than its
               remaining data */
            if (!(note->modes & SAMPLE_LOOP) && note->sample_inc) {
                uint32_t remaining = (note->sample->data_length
                                      - note->sample_pos) / note->sample_inc;
                if (remaining < release) release = remaining;
            }
        } else {
            /* Sample release */
            if (note->modes & SAMPLE_LOOP) {
                note->modes ^= SAMPLE_LOOP;
            }
            /* data_length/sample_pos are 22.10 fixed point */
            release = (note->sample->data_length - note->sample_pos)
                      / (note->sample_inc ? note->sample_inc : 1024);
        }

        if (release > longest_release) longest_release = release;
        note->replay = NULL;
        note = note->next;
    }

    mdi->samples_to_mix = longest_release;

    /* Don't retroactively grow approx_total_samples: current_sample is
       already at (or very near) the parse-time total by the time EOT
       fires, so extending would make the reported percentage regress.
       samples_to_mix keeps the tail rendering (see the `+= samples_to_next`
       in the GetOutput event loops); the player caps its display at 100. */

    return;
}

void _WM_do_meta_endoftrack(struct _mdi *mdi, struct _event_data *data) {
/* placeholder function so we can record eot in the event stream
 * for conversion function _WM_Event2Midi */
#ifdef DEBUG_MIDI
    uint8_t ch = data->channel;
    MIDI_EVENT_DEBUG(_WM_FUNCTION, ch, data->data.value);
#else
    WMIDI_UNUSED(data);
#endif

    _WM_Release_Allowance(mdi);
    /* The FM engine keeps its own voices; a sustaining one holds its level
     * until key-off, so release them here too or a score that ends without
     * keying every note off rings on to the caller's cut-off. */
#ifdef WILDMIDI_MAFM
    if (mdi->mafm_synth) _WM_MAFM_ReleaseAll(mdi->mafm_synth);
#endif
#ifdef WILDMIDI_SF2
    /* Same for the soundfont engine: without this a score that ends on a
     * still-held note sustains it until the render loop's 10s tail cap. */
    if (mdi->sf2_synth) _WM_SF2_ReleaseAll(mdi->sf2_synth);
#endif
    return;
}

void _WM_do_meta_tempo(struct _mdi *mdi, struct _event_data *data) {
/* placeholder function so we can record tempo in the event stream
 * for conversion function _WM_Event2Midi */
#ifdef DEBUG_MIDI
    uint8_t ch = data->channel;
    MIDI_EVENT_DEBUG(_WM_FUNCTION, ch, data->data.value);
#else
    WMIDI_UNUSED(data);
#endif
    WMIDI_UNUSED(mdi);
    return;
}

void _WM_do_meta_timesignature(struct _mdi *mdi, struct _event_data *data) {
/* placeholder function so we can record tempo in the event stream
 * for conversion function _WM_Event2Midi */
#ifdef DEBUG_MIDI
    uint8_t ch = data->channel;
    MIDI_EVENT_DEBUG(_WM_FUNCTION, ch, data->data.value);
#else
    WMIDI_UNUSED(data);
#endif
    WMIDI_UNUSED(mdi);
    return;
}

void _WM_do_meta_keysignature(struct _mdi *mdi, struct _event_data *data) {
/* placeholder function so we can record tempo in the event stream
 * for conversion function _WM_Event2Midi */
#ifdef DEBUG_MIDI
    uint8_t ch = data->channel;
    MIDI_EVENT_DEBUG(_WM_FUNCTION, ch, data->data.value);
#else
    WMIDI_UNUSED(data);
#endif
    WMIDI_UNUSED(mdi);
    return;
}

void _WM_do_meta_sequenceno(struct _mdi *mdi, struct _event_data *data) {
/* placeholder function so we can record tempo in the event stream
 * for conversion function _WM_Event2Midi */
#ifdef DEBUG_MIDI
    uint8_t ch = data->channel;
    MIDI_EVENT_DEBUG(_WM_FUNCTION, ch, data->data.value);
#else
    WMIDI_UNUSED(data);
#endif
    WMIDI_UNUSED(mdi);
    return;
}

void _WM_do_meta_channelprefix(struct _mdi *mdi, struct _event_data *data) {
/* placeholder function so we can record tempo in the event stream
 * for conversion function _WM_Event2Midi */
#ifdef DEBUG_MIDI
    uint8_t ch = data->channel;
    MIDI_EVENT_DEBUG(_WM_FUNCTION, ch, data->data.value);
#else
    WMIDI_UNUSED(data);
#endif
    WMIDI_UNUSED(mdi);
    return;
}

void _WM_do_meta_portprefix(struct _mdi *mdi, struct _event_data *data) {
/* placeholder function so we can record tempo in the event stream
 * for conversion function _WM_Event2Midi */
#ifdef DEBUG_MIDI
    uint8_t ch = data->channel;
    MIDI_EVENT_DEBUG(_WM_FUNCTION, ch, data->data.value);
#else
    WMIDI_UNUSED(data);
#endif
    WMIDI_UNUSED(mdi);
    return;
}

void _WM_do_meta_smpteoffset(struct _mdi *mdi, struct _event_data *data) {
/* placeholder function so we can record tempo in the event stream
 * for conversion function _WM_Event2Midi */
#ifdef DEBUG_MIDI
    uint8_t ch = data->channel;
    MIDI_EVENT_DEBUG(_WM_FUNCTION, ch, data->data.value);
#else
    WMIDI_UNUSED(data);
#endif
    WMIDI_UNUSED(mdi);
    return;
}

void _WM_do_meta_text(struct _mdi *mdi, struct _event_data *data) {
/* placeholder function so we can record tempo in the event stream
 * for conversion function _WM_Event2Midi */
#ifdef DEBUG_MIDI
    uint8_t ch = data->channel;
    MIDI_EVENT_SDEBUG(_WM_FUNCTION, ch, data->data.string);
#endif
    if (mdi->extra_info.mixer_options & WM_MO_TEXTASLYRIC) {
        mdi->lyric = data->data.string;
    }

    return;
}

void _WM_do_meta_copyright(struct _mdi *mdi, struct _event_data *data) {
/* placeholder function so we can record tempo in the event stream
 * for conversion function _WM_Event2Midi */
#ifdef DEBUG_MIDI
    uint8_t ch = data->channel;
    MIDI_EVENT_SDEBUG(_WM_FUNCTION, ch, data->data.string);
#else
    WMIDI_UNUSED(data);
#endif
    WMIDI_UNUSED(mdi);
    return;
}

void _WM_do_meta_trackname(struct _mdi *mdi, struct _event_data *data) {
/* placeholder function so we can record tempo in the event stream
 * for conversion function _WM_Event2Midi */
#ifdef DEBUG_MIDI
    uint8_t ch = data->channel;
    MIDI_EVENT_SDEBUG(_WM_FUNCTION, ch, data->data.string);
#else
    WMIDI_UNUSED(data);
#endif
    WMIDI_UNUSED(mdi);
    return;
}

void _WM_do_meta_instrumentname(struct _mdi *mdi, struct _event_data *data) {
/* placeholder function so we can record tempo in the event stream
 * for conversion function _WM_Event2Midi */
#ifdef DEBUG_MIDI
    uint8_t ch = data->channel;
    MIDI_EVENT_SDEBUG(_WM_FUNCTION, ch, data->data.string);
#else
    WMIDI_UNUSED(data);
#endif
    WMIDI_UNUSED(mdi);
    return;
}

void _WM_do_meta_lyric(struct _mdi *mdi, struct _event_data *data) {
/* placeholder function so we can record tempo in the event stream
 * for conversion function _WM_Event2Midi */
#ifdef DEBUG_MIDI
    uint8_t ch = data->channel;
    MIDI_EVENT_SDEBUG(_WM_FUNCTION, ch, data->data.string);
#endif
    if (!(mdi->extra_info.mixer_options & WM_MO_TEXTASLYRIC)) {
        mdi->lyric = data->data.string;
    }
    return;
}

void _WM_do_meta_marker(struct _mdi *mdi, struct _event_data *data) {
/* placeholder function so we can record tempo in the event stream
 * for conversion function _WM_Event2Midi */
#ifdef DEBUG_MIDI
    uint8_t ch = data->channel;
    MIDI_EVENT_SDEBUG(_WM_FUNCTION, ch, data->data.string);
#else
    WMIDI_UNUSED(data);
#endif
    WMIDI_UNUSED(mdi);
    return;
}

void _WM_do_meta_cuepoint(struct _mdi *mdi, struct _event_data *data) {
/* placeholder function so we can record tempo in the event stream
 * for conversion function _WM_Event2Midi */
#ifdef DEBUG_MIDI
    uint8_t ch = data->channel;
    MIDI_EVENT_SDEBUG(_WM_FUNCTION, ch, data->data.string);
#else
    WMIDI_UNUSED(data);
#endif
    WMIDI_UNUSED(mdi);
    return;
}

void _WM_ResetToStart(struct _mdi *mdi) {
    struct _event * event = NULL;

    mdi->current_event = mdi->events;
    mdi->samples_to_mix = 0;
    mdi->extra_info.current_sample = 0;

    _WM_do_sysex_gm_reset(mdi, NULL);

    /* Ensure last event is NULL. Unlike the setup_* callers, the terminator
       doesn't post-increment event_count, so the slot at events[event_count]
       is fine if event_count < events_size — only grow when truly out. */
    if (mdi->event_count >= mdi->events_size &&
        _WM_CheckEventMemoryPool(mdi) < 0) return; /* void — best we can do */
    mdi->events[mdi->event_count].evtype = ev_null;
    mdi->events[mdi->event_count].do_event = NULL;
    mdi->events[mdi->event_count].event_data.channel = 0;
    mdi->events[mdi->event_count].event_data.data.value = 0;
    mdi->events[mdi->event_count].samples_to_next = 0;

    if (_WM_MixerOptions & WM_MO_STRIPSILENCE) {
        event = mdi->events;
        /* Scan for first note on removing any samples as we go */
        if (event->evtype != ev_note_on) {
            do {
                if (event->samples_to_next != 0) {
                    mdi->extra_info.approx_total_samples -= event->samples_to_next;
                    event->samples_to_next = 0;
                }
                event++;
                if (event == NULL) break;
            } while (event->evtype != ev_note_on);
        }

        /* Reverse scan for last note off removing any samples as we go */
        event = &mdi->events[mdi->event_count - 1];
        if (event->evtype != ev_note_off) {
            do {
                mdi->extra_info.approx_total_samples -= event->samples_to_next;
                event->samples_to_next = 0;
                if (event == mdi->events) break; /* just to be safe */
                event--;
            } while (event->evtype != ev_note_off);
        }
        mdi->extra_info.approx_total_samples -= event->samples_to_next;
        event->samples_to_next = 0;
    }
}

int _WM_midi_setup_divisions(struct _mdi *mdi, uint32_t divisions) {
    MIDI_EVENT_DEBUG(_WM_FUNCTION,0,0);
    if (_WM_CheckEventMemoryPool(mdi) < 0) return (-1);
    mdi->events[mdi->event_count].evtype = ev_midi_divisions;
    mdi->events[mdi->event_count].do_event = _WM_do_midi_divisions;
    mdi->events[mdi->event_count].event_data.channel = 0;
    mdi->events[mdi->event_count].event_data.data.value = divisions;
    mdi->events[mdi->event_count].samples_to_next = 0;
    mdi->event_count++;
    return (0);
}

int _WM_midi_setup_noteoff(struct _mdi *mdi, uint8_t channel,
                           uint8_t note, uint8_t velocity) {
    MIDI_EVENT_DEBUG(_WM_FUNCTION,channel, note);
    if (_WM_CheckEventMemoryPool(mdi) < 0) return (-1);
    note &= 0x7f; /* silently bound note to 0..127 (github bug #180) */
    mdi->events[mdi->event_count].evtype = ev_note_off;
    mdi->events[mdi->event_count].do_event = _WM_do_note_off;
    mdi->events[mdi->event_count].event_data.channel = channel;
    mdi->events[mdi->event_count].event_data.data.value = (note << 8) | velocity;
    mdi->events[mdi->event_count].samples_to_next = 0;
    mdi->event_count++;
    return (0);
}

static int midi_setup_noteon(struct _mdi *mdi, uint8_t channel,
                             uint8_t note, uint8_t velocity) {
    MIDI_EVENT_DEBUG(_WM_FUNCTION,channel, note);
    if (_WM_CheckEventMemoryPool(mdi) < 0) return (-1);
    note &= 0x7f; /* silently bound note to 0..127 (github bug #180) */
    mdi->events[mdi->event_count].evtype = ev_note_on;
    mdi->events[mdi->event_count].do_event = _WM_do_note_on;
    mdi->events[mdi->event_count].event_data.channel = channel;
    mdi->events[mdi->event_count].event_data.data.value = (note << 8) | velocity;
    mdi->events[mdi->event_count].samples_to_next = 0;
    mdi->event_count++;

    if (mdi->channel[channel].isdrum)
        _WM_load_patch(mdi, ((mdi->channel[channel].bank << 8) | (note | 0x80)));
    return (0);
}

static int midi_setup_aftertouch(struct _mdi *mdi, uint8_t channel,
                                 uint8_t note, uint8_t pressure) {
    MIDI_EVENT_DEBUG(_WM_FUNCTION,channel, note);
    if (_WM_CheckEventMemoryPool(mdi) < 0) return (-1);
    note &= 0x7f; /* silently bound note to 0..127 (github bug #180) */
    mdi->events[mdi->event_count].evtype = ev_aftertouch;
    mdi->events[mdi->event_count].do_event = _WM_do_aftertouch;
    mdi->events[mdi->event_count].event_data.channel = channel;
    mdi->events[mdi->event_count].event_data.data.value = (note << 8) | pressure;
    mdi->events[mdi->event_count].samples_to_next = 0;
    mdi->event_count++;
    return (0);
}

static int midi_setup_control(struct _mdi *mdi, uint8_t channel,
                              uint8_t controller, uint8_t setting) {
    void (*tmp_event)(struct _mdi *mdi, struct _event_data *data);
    enum _event_type ev;

    MIDI_EVENT_DEBUG(_WM_FUNCTION,channel, controller);

    switch (controller) {
        /*
         **********************************************************************
         FIXME: Need to add dummy events for MIDI events we don't support.
         There is no reason not to store unsupported events in light of our
         out to midi option.
         **********************************************************************
         */
        case 0:
            ev = ev_control_bank_select;
            tmp_event = _WM_do_control_bank_select;
            mdi->channel[channel].bank = setting;
            break;
        case 1:
            ev = ev_control_channel_modulation;
            tmp_event = _WM_do_control_channel_modulation;
            break;
        case 6:
            ev = ev_control_data_entry_course;
            tmp_event = _WM_do_control_data_entry_course;
            break;
        case 7:
            ev = ev_control_channel_volume;
            tmp_event = _WM_do_control_channel_volume;
            mdi->channel[channel].volume = setting;
            break;
        case 8:
            ev = ev_control_channel_balance;
            tmp_event = _WM_do_control_channel_balance;
            break;
        case 10:
            ev = ev_control_channel_pan;
            tmp_event = _WM_do_control_channel_pan;
            break;
        case 11:
            ev = ev_control_channel_expression;
            tmp_event = _WM_do_control_channel_expression;
            break;
        case 38:
            ev = ev_control_data_entry_fine;
            tmp_event = _WM_do_control_data_entry_fine;
            break;
        case 64:
            ev = ev_control_channel_hold;
            tmp_event = _WM_do_control_channel_hold;
            break;
        case 96:
            ev = ev_control_data_increment;
            tmp_event = _WM_do_control_data_increment;
            break;
        case 97:
            ev = ev_control_data_decrement;
            tmp_event = _WM_do_control_data_decrement;
            break;
        case 98:
            ev = ev_control_non_registered_param_fine;
            tmp_event = _WM_do_control_non_registered_param_fine;
            break;
        case 99:
            ev = ev_control_non_registered_param_course;
            tmp_event = _WM_do_control_non_registered_param_course;
            break;
        case 100:
            ev = ev_control_registered_param_fine;
            tmp_event = _WM_do_control_registered_param_fine;
            break;
        case 101:
            ev = ev_control_registered_param_course;
            tmp_event = _WM_do_control_registered_param_course;
            break;
        case 120:
            ev = ev_control_channel_sound_off;
            tmp_event = _WM_do_control_channel_sound_off;
            break;
        case 121:
            ev = ev_control_channel_controllers_off;
            tmp_event = _WM_do_control_channel_controllers_off;
            break;
        case 123:
            ev = ev_control_channel_notes_off;
            tmp_event = _WM_do_control_channel_notes_off;
            break;
        default:
            ev = ev_control_dummy;
            tmp_event = _WM_do_control_dummy;
            break;
    }

    if (_WM_CheckEventMemoryPool(mdi) < 0) return (-1);
    mdi->events[mdi->event_count].evtype = ev;
    mdi->events[mdi->event_count].do_event = tmp_event;
    mdi->events[mdi->event_count].event_data.channel = channel;
    if (ev != ev_control_dummy) {
        mdi->events[mdi->event_count].event_data.data.value = setting;
    } else {
        mdi->events[mdi->event_count].event_data.data.value = (controller << 8) | setting;
    }
    mdi->events[mdi->event_count].samples_to_next = 0;
    mdi->event_count++;
    return (0);
}

static int midi_setup_patch(struct _mdi *mdi, uint8_t channel, uint8_t patch) {
    MIDI_EVENT_DEBUG(_WM_FUNCTION,channel, patch);
    if (_WM_CheckEventMemoryPool(mdi) < 0) return (-1);
    mdi->events[mdi->event_count].evtype = ev_patch;
    mdi->events[mdi->event_count].do_event = _WM_do_patch;
    mdi->events[mdi->event_count].event_data.channel = channel;
    mdi->events[mdi->event_count].event_data.data.value = patch;
    mdi->events[mdi->event_count].samples_to_next = 0;
    mdi->event_count++;

    if (mdi->channel[channel].isdrum) {
        mdi->channel[channel].bank = patch;
    } else {
        _WM_load_patch(mdi, ((mdi->channel[channel].bank << 8) | patch));
        mdi->channel[channel].patch = _WM_get_patch_data(mdi,
                                                     ((mdi->channel[channel].bank << 8) | patch));
    }
    return (0);
}

static int midi_setup_channel_pressure(struct _mdi *mdi, uint8_t channel,
                                       uint8_t pressure) {
    MIDI_EVENT_DEBUG(_WM_FUNCTION,channel, pressure);
    if (_WM_CheckEventMemoryPool(mdi) < 0) return (-1);
    mdi->events[mdi->event_count].evtype = ev_channel_pressure;
    mdi->events[mdi->event_count].do_event = _WM_do_channel_pressure;
    mdi->events[mdi->event_count].event_data.channel = channel;
    mdi->events[mdi->event_count].event_data.data.value = pressure;
    mdi->events[mdi->event_count].samples_to_next = 0;
    mdi->event_count++;
    return (0);
}

static int midi_setup_pitch(struct _mdi *mdi, uint8_t channel, uint16_t pitch) {
    MIDI_EVENT_DEBUG(_WM_FUNCTION,channel, pitch);
    if (_WM_CheckEventMemoryPool(mdi) < 0) return (-1);
    mdi->events[mdi->event_count].evtype = ev_pitch;
    mdi->events[mdi->event_count].do_event = _WM_do_pitch;
    mdi->events[mdi->event_count].event_data.channel = channel;
    mdi->events[mdi->event_count].event_data.data.value = pitch;
    mdi->events[mdi->event_count].samples_to_next = 0;
    mdi->event_count++;
    return (0);
}

static int midi_setup_sysex_roland_drum_track(struct _mdi *mdi,
                                              uint8_t channel, uint16_t setting) {
    MIDI_EVENT_DEBUG(_WM_FUNCTION,channel, setting);
    if (_WM_CheckEventMemoryPool(mdi) < 0) return (-1);
    mdi->events[mdi->event_count].evtype = ev_sysex_roland_drum_track;
    mdi->events[mdi->event_count].do_event = _WM_do_sysex_roland_drum_track;
    mdi->events[mdi->event_count].event_data.channel = channel;
    mdi->events[mdi->event_count].event_data.data.value = setting;
    mdi->events[mdi->event_count].samples_to_next = 0;
    mdi->event_count++;

    if (setting > 0) {
        mdi->channel[channel].isdrum = 1;
    } else {
        mdi->channel[channel].isdrum = 0;
    }
    return (0);
}

static int midi_setup_sysex_gm_reset(struct _mdi *mdi) {
    MIDI_EVENT_DEBUG(_WM_FUNCTION,0,0);

    if (_WM_CheckEventMemoryPool(mdi) < 0) return (-1);
    mdi->events[mdi->event_count].evtype = ev_sysex_roland_reset;
    mdi->events[mdi->event_count].do_event = _WM_do_sysex_roland_reset;
    mdi->events[mdi->event_count].event_data.channel = 0;
    mdi->events[mdi->event_count].event_data.data.value = 0;
    mdi->events[mdi->event_count].samples_to_next = 0;
    mdi->event_count++;
    _WM_do_sysex_gm_reset(mdi, NULL);
    return (0);
}

static int midi_setup_sysex_roland_reset(struct _mdi *mdi) {
    MIDI_EVENT_DEBUG(_WM_FUNCTION,0,0);
    if (_WM_CheckEventMemoryPool(mdi) < 0) return (-1);
    mdi->events[mdi->event_count].evtype = ev_sysex_roland_reset;
    mdi->events[mdi->event_count].do_event = _WM_do_sysex_roland_reset;
    mdi->events[mdi->event_count].event_data.channel = 0;
    mdi->events[mdi->event_count].event_data.data.value = 0;
    mdi->events[mdi->event_count].samples_to_next = 0;
    mdi->event_count++;
    _WM_do_sysex_gm_reset(mdi, NULL);
    return (0);
}

static int midi_setup_sysex_yamaha_reset(struct _mdi *mdi) {
    MIDI_EVENT_DEBUG(_WM_FUNCTION,0,0);
    if (_WM_CheckEventMemoryPool(mdi) < 0) return (-1);
    mdi->events[mdi->event_count].evtype = ev_sysex_roland_reset;
    mdi->events[mdi->event_count].do_event = _WM_do_sysex_roland_reset;
    mdi->events[mdi->event_count].event_data.channel = 0;
    mdi->events[mdi->event_count].event_data.data.value = 0;
    mdi->events[mdi->event_count].samples_to_next = 0;
    mdi->event_count++;
    _WM_do_sysex_gm_reset(mdi, NULL);
    return (0);
}

int _WM_midi_setup_endoftrack(struct _mdi *mdi) {
    MIDI_EVENT_DEBUG(_WM_FUNCTION,0,0);
    if (_WM_CheckEventMemoryPool(mdi) < 0) return (-1);
    mdi->events[mdi->event_count].evtype = ev_meta_endoftrack;
    mdi->events[mdi->event_count].do_event = _WM_do_meta_endoftrack;
    mdi->events[mdi->event_count].event_data.channel = 0;
    mdi->events[mdi->event_count].event_data.data.value = 0;
    mdi->events[mdi->event_count].samples_to_next = 0;
    mdi->event_count++;
    return (0);
}

int _WM_midi_setup_tempo(struct _mdi *mdi, uint32_t setting) {
    MIDI_EVENT_DEBUG(_WM_FUNCTION,0,setting);
    if (_WM_CheckEventMemoryPool(mdi) < 0) return (-1);
    mdi->events[mdi->event_count].evtype = ev_meta_tempo;
    mdi->events[mdi->event_count].do_event = _WM_do_meta_tempo;
    mdi->events[mdi->event_count].event_data.channel = 0;
    mdi->events[mdi->event_count].event_data.data.value = setting;
    mdi->events[mdi->event_count].samples_to_next = 0;
    mdi->event_count++;
    return (0);
}

static int midi_setup_timesignature(struct _mdi *mdi, uint32_t setting) {
    MIDI_EVENT_DEBUG(_WM_FUNCTION,0, setting);
    if (_WM_CheckEventMemoryPool(mdi) < 0) return (-1);
    mdi->events[mdi->event_count].evtype = ev_meta_timesignature;
    mdi->events[mdi->event_count].do_event = _WM_do_meta_timesignature;
    mdi->events[mdi->event_count].event_data.channel = 0;
    mdi->events[mdi->event_count].event_data.data.value = setting;
    mdi->events[mdi->event_count].samples_to_next = 0;
    mdi->event_count++;
    return (0);
}

static int midi_setup_keysignature(struct _mdi *mdi, uint32_t setting) {
    MIDI_EVENT_DEBUG(_WM_FUNCTION,0, setting);
    if (_WM_CheckEventMemoryPool(mdi) < 0) return (-1);
    mdi->events[mdi->event_count].evtype = ev_meta_keysignature;
    mdi->events[mdi->event_count].do_event = _WM_do_meta_keysignature;
    mdi->events[mdi->event_count].event_data.channel = 0;
    mdi->events[mdi->event_count].event_data.data.value = setting;
    mdi->events[mdi->event_count].samples_to_next = 0;
    mdi->event_count++;
    return (0);
}

static int midi_setup_sequenceno(struct _mdi *mdi, uint32_t setting) {
    MIDI_EVENT_DEBUG(_WM_FUNCTION,0, setting);
    if (_WM_CheckEventMemoryPool(mdi) < 0) return (-1);
    mdi->events[mdi->event_count].evtype = ev_meta_sequenceno;
    mdi->events[mdi->event_count].do_event = _WM_do_meta_sequenceno;
    mdi->events[mdi->event_count].event_data.channel = 0;
    mdi->events[mdi->event_count].event_data.data.value = setting;
    mdi->events[mdi->event_count].samples_to_next = 0;
    mdi->event_count++;
    return (0);
}

static int midi_setup_channelprefix(struct _mdi *mdi, uint32_t setting) {
    MIDI_EVENT_DEBUG(_WM_FUNCTION,0, setting);
    if (_WM_CheckEventMemoryPool(mdi) < 0) return (-1);
    mdi->events[mdi->event_count].evtype = ev_meta_channelprefix;
    mdi->events[mdi->event_count].do_event = _WM_do_meta_channelprefix;
    mdi->events[mdi->event_count].event_data.channel = 0;
    mdi->events[mdi->event_count].event_data.data.value = setting;
    mdi->events[mdi->event_count].samples_to_next = 0;
    mdi->event_count++;
    return (0);
}

static int midi_setup_portprefix(struct _mdi *mdi, uint32_t setting) {
    MIDI_EVENT_DEBUG(_WM_FUNCTION,0, setting);
    if (_WM_CheckEventMemoryPool(mdi) < 0) return (-1);
    mdi->events[mdi->event_count].evtype = ev_meta_portprefix;
    mdi->events[mdi->event_count].do_event = _WM_do_meta_portprefix;
    mdi->events[mdi->event_count].event_data.channel = 0;
    mdi->events[mdi->event_count].event_data.data.value = setting;
    mdi->events[mdi->event_count].samples_to_next = 0;
    mdi->event_count++;
    return (0);
}

static int midi_setup_smpteoffset(struct _mdi *mdi, uint32_t setting) {
    MIDI_EVENT_DEBUG(_WM_FUNCTION,0, setting);
    if (_WM_CheckEventMemoryPool(mdi) < 0) return (-1);
    mdi->events[mdi->event_count].evtype = ev_meta_smpteoffset;
    mdi->events[mdi->event_count].do_event = _WM_do_meta_smpteoffset;
    mdi->events[mdi->event_count].event_data.channel = 0;
    mdi->events[mdi->event_count].event_data.data.value = setting;
    mdi->events[mdi->event_count].samples_to_next = 0;
    mdi->event_count++;
    return (0);
}

static void strip_text(char * text) {
    char * ch_loc = NULL;

    ch_loc = strrchr(text, '\n');
    while (ch_loc != NULL) {
        *ch_loc = ' ';
        ch_loc = strrchr(text, '\n');
    }
    ch_loc = strrchr(text, '\r');
    while (ch_loc != NULL) {
        *ch_loc = ' ';
        ch_loc = strrchr(text, '\r');
    }
}

static int midi_setup_text(struct _mdi *mdi, char * text) {
    MIDI_EVENT_SDEBUG(_WM_FUNCTION,0, text);
    strip_text(text);
    if (_WM_CheckEventMemoryPool(mdi) < 0) return (-1);
    mdi->events[mdi->event_count].evtype = ev_meta_text;
    mdi->events[mdi->event_count].do_event = _WM_do_meta_text;
    mdi->events[mdi->event_count].event_data.channel = 0;
    mdi->events[mdi->event_count].event_data.data.string = text;
    mdi->events[mdi->event_count].samples_to_next = 0;
    mdi->event_count++;
    return (0);
}

static int midi_setup_copyright(struct _mdi *mdi, char * text) {
    MIDI_EVENT_SDEBUG(_WM_FUNCTION,0, text);
    strip_text(text);
    if (_WM_CheckEventMemoryPool(mdi) < 0) return (-1);
    mdi->events[mdi->event_count].evtype = ev_meta_copyright;
    mdi->events[mdi->event_count].do_event = _WM_do_meta_copyright;
    mdi->events[mdi->event_count].event_data.channel = 0;
    mdi->events[mdi->event_count].event_data.data.string = text;
    mdi->events[mdi->event_count].samples_to_next = 0;
    mdi->event_count++;
    return (0);
}

static int midi_setup_trackname(struct _mdi *mdi, char * text) {
    MIDI_EVENT_SDEBUG(_WM_FUNCTION,0, text);
    strip_text(text);
    if (_WM_CheckEventMemoryPool(mdi) < 0) return (-1);
    mdi->events[mdi->event_count].evtype = ev_meta_trackname;
    mdi->events[mdi->event_count].do_event = _WM_do_meta_trackname;
    mdi->events[mdi->event_count].event_data.channel = 0;
    mdi->events[mdi->event_count].event_data.data.string = text;
    mdi->events[mdi->event_count].samples_to_next = 0;
    mdi->event_count++;
    return (0);
}

static int midi_setup_instrumentname(struct _mdi *mdi, char * text) {
    MIDI_EVENT_SDEBUG(_WM_FUNCTION,0, text);
    strip_text(text);
    if (_WM_CheckEventMemoryPool(mdi) < 0) return (-1);
    mdi->events[mdi->event_count].evtype = ev_meta_instrumentname;
    mdi->events[mdi->event_count].do_event = _WM_do_meta_instrumentname;
    mdi->events[mdi->event_count].event_data.channel = 0;
    mdi->events[mdi->event_count].event_data.data.string = text;
    mdi->events[mdi->event_count].samples_to_next = 0;
    mdi->event_count++;
    return (0);
}

static int midi_setup_lyric(struct _mdi *mdi, char * text) {
    MIDI_EVENT_SDEBUG(_WM_FUNCTION,0, text);
    strip_text(text);
    if (_WM_CheckEventMemoryPool(mdi) < 0) return (-1);
    mdi->events[mdi->event_count].evtype = ev_meta_lyric;
    mdi->events[mdi->event_count].do_event = _WM_do_meta_lyric;
    mdi->events[mdi->event_count].event_data.channel = 0;
    mdi->events[mdi->event_count].event_data.data.string = text;
    mdi->events[mdi->event_count].samples_to_next = 0;
    mdi->event_count++;
    return (0);
}

static int midi_setup_marker(struct _mdi *mdi, char * text) {
    MIDI_EVENT_SDEBUG(_WM_FUNCTION,0, text);
    strip_text(text);
    if (_WM_CheckEventMemoryPool(mdi) < 0) return (-1);
    mdi->events[mdi->event_count].evtype = ev_meta_marker;
    mdi->events[mdi->event_count].do_event = _WM_do_meta_marker;
    mdi->events[mdi->event_count].event_data.channel = 0;
    mdi->events[mdi->event_count].event_data.data.string = text;
    mdi->events[mdi->event_count].samples_to_next = 0;
    mdi->event_count++;
    return (0);
}

static int midi_setup_cuepoint(struct _mdi *mdi, char * text) {
    MIDI_EVENT_SDEBUG(_WM_FUNCTION,0, text);
    strip_text(text);
    if (_WM_CheckEventMemoryPool(mdi) < 0) return (-1);
    mdi->events[mdi->event_count].evtype = ev_meta_cuepoint;
    mdi->events[mdi->event_count].do_event = _WM_do_meta_cuepoint;
    mdi->events[mdi->event_count].event_data.channel = 0;
    mdi->events[mdi->event_count].event_data.data.string = text;
    mdi->events[mdi->event_count].samples_to_next = 0;
    mdi->event_count++;
    return (0);
}

struct _mdi *
_WM_initMDI(void) {
    struct _mdi *mdi;

    mdi = (struct _mdi *) malloc(sizeof(struct _mdi));
    memset(mdi, 0, (sizeof(struct _mdi)));

    mdi->extra_info.copyright = NULL;
    mdi->extra_info.mixer_options = _WM_MixerOptions;

    _WM_load_patch(mdi, 0x0000);

    mdi->events_size = MEM_CHUNK;
    mdi->events = (struct _event *) malloc(mdi->events_size * sizeof(struct _event));
    mdi->event_count = 0;
    mdi->current_event = mdi->events;

    mdi->samples_to_mix = 0;
    mdi->extra_info.current_sample = 0;
    mdi->extra_info.total_midi_time = 0;
    mdi->extra_info.approx_total_samples = 0;

    mdi->dyn_vol = 1.0;
    mdi->dyn_vol_adjust = 0.0;
    mdi->dyn_vol_peak = 0;
    mdi->dyn_vol_to_reach = 1.0;

    mdi->is_type2 = 0;

    mdi->lyric = NULL;

#ifdef WILDMIDI_SF2
    if (_WM_SF2_Active()) {
        mdi->sf2_synth = _WM_SF2_NewSynth(_WM_SampleRate);
    }
#endif

    _WM_do_sysex_gm_reset(mdi, NULL);
#ifdef WILDMIDI_SF2
    /* the reset above only touches mdi's own channel state; push its volumes
       into the synth too, so a channel that never sends CC7 still plays at
       wildmidi's default rather than TSF's unity gain */
    _WM_SF2_AdjustChannelVolumes(mdi);
#endif

    return (mdi);
}

void _WM_freeMDI(struct _mdi *mdi) {
    struct _sample *tmp_sample;
    uint32_t i;

    if (mdi->patch_count != 0) {
        _WM_Lock(&_WM_patch_lock);
        for (i = 0; i < mdi->patch_count; i++) {
            mdi->patches[i]->inuse_count--;
            if (mdi->patches[i]->inuse_count == 0) {
                /* free samples here */
                while (mdi->patches[i]->first_sample) {
                    tmp_sample = mdi->patches[i]->first_sample->next;
                    free(mdi->patches[i]->first_sample->data);
                    free(mdi->patches[i]->first_sample);
                    mdi->patches[i]->first_sample = tmp_sample;
                }
                mdi->patches[i]->loaded = 0;
            }
        }
        _WM_Unlock(&_WM_patch_lock);
        free(mdi->patches);
    }

    if (mdi->event_count != 0) {
        for (i = 0; i < mdi->event_count; i++) {
            /* Free up the string event storage */
            switch (mdi->events[i].evtype) {
            case ev_meta_text:
            case ev_meta_copyright:
            case ev_meta_trackname:
            case ev_meta_instrumentname:
            case ev_meta_lyric:
            case ev_meta_marker:
            case ev_meta_cuepoint:
                free(mdi->events[i].event_data.data.string);
                break;
            default:
                break;
            }
        }
    }

    free(mdi->events);
    _WM_free_reverb(mdi->reverb);
    free(mdi->mix_buffer);
#ifdef WILDMIDI_SF2
    _WM_SF2_FreeSynth(mdi->sf2_synth);
#endif
#ifdef WILDMIDI_MAFM
    _WM_MAFM_FreeSynth(mdi->mafm_synth);
#endif
    if (mdi->tmp_info) {
        free(mdi->tmp_info->copyright);
        free(mdi->tmp_info);
    }
    free(mdi->extra_info.copyright);
    free(mdi);
}

uint32_t _WM_SetupMidiEvent(struct _mdi *mdi, const uint8_t * event_data, uint32_t input_length, uint8_t running_event) {
    /*
     Only add standard MIDI and Sysex events in here.
     Non-standard events need to be handled by calling function
     to avoid compatibility issues.

     TODO:
     Add value limit checks
     */
    uint32_t ret_cnt = 0;
    uint8_t command = 0;
    uint8_t channel = 0;
    uint8_t data_1 = 0;
    uint8_t data_2 = 0;
    char *text = NULL;

    if (!input_length) goto shortbuf;

    if (event_data[0] >= 0x80) {
        command = *event_data & 0xf0;
        channel = *event_data++ & 0x0f;
        ret_cnt++;
        if (--input_length == 0) goto shortbuf;
    } else {
        command = running_event & 0xf0;
        channel = running_event & 0x0f;
    }

    switch(command) {
        case 0x80:
        _SETUP_NOTEOFF:
            if (input_length < 2) goto shortbuf;
            data_1 = *event_data++;
            data_2 = *event_data++;
            _WM_midi_setup_noteoff(mdi, channel, data_1, data_2);
            ret_cnt += 2;
            break;
        case 0x90:
            if (input_length < 2) goto shortbuf;
            if (event_data[1] == 0) goto _SETUP_NOTEOFF; /* A velocity of 0 in a note on is actually a note off */
            data_1 = *event_data++;
            data_2 = *event_data++;
            midi_setup_noteon(mdi, channel, data_1, data_2);
            ret_cnt += 2;
            break;
        case 0xa0:
            if (input_length < 2) goto shortbuf;
            data_1 = *event_data++;
            data_2 = *event_data++;
            midi_setup_aftertouch(mdi, channel, data_1, data_2);
            ret_cnt += 2;
            break;
        case 0xb0:
            if (input_length < 2) goto shortbuf;
            data_1 = *event_data++;
            data_2 = *event_data++;
            midi_setup_control(mdi, channel, data_1, data_2);
            ret_cnt += 2;
            break;
        case 0xc0:
            data_1 = *event_data++;
            midi_setup_patch(mdi, channel, data_1);
            ret_cnt++;
            break;
        case 0xd0:
            data_1 = *event_data++;
            midi_setup_channel_pressure(mdi, channel, data_1);
            ret_cnt++;
            break;
        case 0xe0:
            if (input_length < 2) goto shortbuf;
            data_1 = *event_data++;
            data_2 = *event_data++;
            midi_setup_pitch(mdi, channel, ((data_2 << 7) | (data_1 & 0x7f)));
            ret_cnt += 2;
            break;
        case 0xf0:
            if (channel == 0x0f) {
                /*
                 MIDI Meta Events
                 */
                uint32_t tmp_length = 0;

                if (input_length < 2)
                    goto shortbuf;
                if ((event_data[0] == 0x00) && (event_data[1] == 0x02)) {
                    /*
                     Sequence Number
                     We only setting this up here for WM_Event2Midi function
                     */
                    if (input_length < 4) goto shortbuf;
                    midi_setup_sequenceno(mdi, ((event_data[2] << 8) + event_data[3]));
                    ret_cnt += 4;
                } else if (event_data[0] == 0x01) {
                    /* Text Event */
                    /* Get Length */
                    event_data++;
                    ret_cnt++;
                    if (--input_length && *event_data > 0x7f) {
                        do {
                            if (!input_length) break;
                            tmp_length = (tmp_length << 7) + (*event_data & 0x7f);
                            event_data++;
                            input_length--;
                            ret_cnt++;
                        } while (input_length && *event_data > 0x7f);
                    }
                    if (!input_length) goto shortbuf;
                    tmp_length = (tmp_length << 7) + (*event_data & 0x7f);
                    event_data++;
                    ret_cnt++;
                    if (--input_length < tmp_length) goto shortbuf;
                    if (!tmp_length) break;/* broken file? */

                    text = (char *) malloc(tmp_length + 1);
                    memcpy(text, event_data, tmp_length);
                    text[tmp_length] = '\0';
                    midi_setup_text(mdi, text);

                    ret_cnt += tmp_length;

                } else if (event_data[0] == 0x02) {
                    /* Copyright Event */
                    /* Get Length */
                    event_data++;
                    ret_cnt++;
                    if (--input_length && *event_data > 0x7f) {
                        do {
                            if (!input_length) break;
                            tmp_length = (tmp_length << 7) + (*event_data & 0x7f);
                            event_data++;
                            input_length--;
                            ret_cnt++;
                        } while (input_length && *event_data > 0x7f);
                    }
                    if (!input_length) goto shortbuf;
                    tmp_length = (tmp_length << 7) + (*event_data & 0x7f);
                    event_data++;
                    ret_cnt++;
                    if (--input_length < tmp_length) goto shortbuf;
                    if (!tmp_length) break;/* broken file? */

                    /* Copy copyright info in the getinfo struct */
                    if (mdi->extra_info.copyright) {
                        size_t old_len = strlen(mdi->extra_info.copyright);
                        char *new_copyright;
                        /* refuse if the size math would wrap size_t */
                        if (tmp_length > SIZE_MAX - old_len - 2) {
                            _WM_GLOBAL_ERROR(WM_ERR_MEM, NULL, 0);
                            new_copyright = NULL;
                        } else {
                            new_copyright = (char *) realloc(mdi->extra_info.copyright,
                                                  old_len + 1 + tmp_length + 1);
                        }
                        if (new_copyright == NULL) {
                            _WM_GLOBAL_ERROR(WM_ERR_MEM, NULL, errno);
                            /* keep the copyright collected so far; drop just this fragment */
                        } else {
                            mdi->extra_info.copyright = new_copyright;
                            memcpy(&mdi->extra_info.copyright[old_len + 1], event_data, tmp_length);
                            mdi->extra_info.copyright[old_len + 1 + tmp_length] = '\0';
                            mdi->extra_info.copyright[old_len] = '\n';
                        }
                    } else {
                        mdi->extra_info.copyright = (char *) malloc(tmp_length + 1);
                        memcpy(mdi->extra_info.copyright, event_data, tmp_length);
                        mdi->extra_info.copyright[tmp_length] = '\0';
                    }

                    /* NOTE: free'd when events are cleared during closure of mdi */
                    text = (char *) malloc(tmp_length + 1);
                    memcpy(text, event_data, tmp_length);
                    text[tmp_length] = '\0';
                    midi_setup_copyright(mdi, text);

                    ret_cnt += tmp_length;

                } else if (event_data[0] == 0x03) {
                    /* Track Name Event */
                    /* Get Length */
                    event_data++;
                    ret_cnt++;
                    if (--input_length && *event_data > 0x7f) {
                        do {
                            if (!input_length) break;
                            tmp_length = (tmp_length << 7) + (*event_data & 0x7f);
                            event_data++;
                            input_length--;
                            ret_cnt++;
                        } while (input_length && *event_data > 0x7f);
                    }
                    if (!input_length) goto shortbuf;
                    tmp_length = (tmp_length << 7) + (*event_data & 0x7f);
                    event_data++;
                    ret_cnt++;
                    if (--input_length < tmp_length) goto shortbuf;
                    if (!tmp_length) break;/* broken file? */

                    text = (char *) malloc(tmp_length + 1);
                    memcpy(text, event_data, tmp_length);
                    text[tmp_length] = '\0';
                    midi_setup_trackname(mdi, text);

                    ret_cnt += tmp_length;

                } else if (event_data[0] == 0x04) {
                    /* Instrument Name Event */
                    /* Get Length */
                    event_data++;
                    ret_cnt++;
                    if (--input_length && *event_data > 0x7f) {
                        do {
                            if (!input_length) break;
                            tmp_length = (tmp_length << 7) + (*event_data & 0x7f);
                            event_data++;
                            input_length--;
                            ret_cnt++;
                        } while (input_length && *event_data > 0x7f);
                    }
                    if (!input_length) goto shortbuf;
                    tmp_length = (tmp_length << 7) + (*event_data & 0x7f);
                    event_data++;
                    ret_cnt++;
                    if (--input_length < tmp_length) goto shortbuf;
                    if (!tmp_length) break;/* broken file? */

                    text = (char *) malloc(tmp_length + 1);
                    memcpy(text, event_data, tmp_length);
                    text[tmp_length] = '\0';
                    midi_setup_instrumentname(mdi, text);

                    ret_cnt += tmp_length;

                } else if (event_data[0] == 0x05) {
                    /* Lyric Event */
                    /* Get Length */
                    event_data++;
                    ret_cnt++;
                    if (--input_length && *event_data > 0x7f) {
                        do {
                            if (!input_length) break;
                            tmp_length = (tmp_length << 7) + (*event_data & 0x7f);
                            event_data++;
                            input_length--;
                            ret_cnt++;
                        } while (input_length && *event_data > 0x7f);
                    }
                    if (!input_length) goto shortbuf;
                    tmp_length = (tmp_length << 7) + (*event_data & 0x7f);
                    event_data++;
                    ret_cnt++;
                    if (--input_length < tmp_length) goto shortbuf;
                    if (!tmp_length) break;/* broken file? */

                    text = (char *) malloc(tmp_length + 1);
                    memcpy(text, event_data, tmp_length);
                    text[tmp_length] = '\0';
                    midi_setup_lyric(mdi, text);

                    ret_cnt += tmp_length;

                } else if (event_data[0] == 0x06) {
                    /* Marker Event */
                    /* Get Length */
                    event_data++;
                    ret_cnt++;
                    if (--input_length && *event_data > 0x7f) {
                        do {
                            if (!input_length) break;
                            tmp_length = (tmp_length << 7) + (*event_data & 0x7f);
                            event_data++;
                            input_length--;
                            ret_cnt++;
                        } while (input_length && *event_data > 0x7f);
                    }
                    if (!input_length) goto shortbuf;
                    tmp_length = (tmp_length << 7) + (*event_data & 0x7f);
                    event_data++;
                    ret_cnt++;
                    if (--input_length < tmp_length) goto shortbuf;
                    if (!tmp_length) break;/* broken file? */

                    text = (char *) malloc(tmp_length + 1);
                    memcpy(text, event_data, tmp_length);
                    text[tmp_length] = '\0';
                    midi_setup_marker(mdi, text);

                    ret_cnt += tmp_length;

                } else if (event_data[0] == 0x07) {
                    /* Cue Point Event */
                    /* Get Length */
                    event_data++;
                    ret_cnt++;
                    if (--input_length && *event_data > 0x7f) {
                        do {
                            if (!input_length) break;
                            tmp_length = (tmp_length << 7) + (*event_data & 0x7f);
                            event_data++;
                            input_length--;
                            ret_cnt++;
                        } while (input_length && *event_data > 0x7f);
                    }
                    if (!input_length) goto shortbuf;
                    tmp_length = (tmp_length << 7) + (*event_data & 0x7f);
                    event_data++;
                    ret_cnt++;
                    if (--input_length < tmp_length) goto shortbuf;
                    if (!tmp_length) break;/* broken file? */

                    text = (char *) malloc(tmp_length + 1);
                    memcpy(text, event_data, tmp_length);
                    text[tmp_length] = '\0';
                    midi_setup_cuepoint(mdi, text);

                    ret_cnt += tmp_length;

                } else if ((event_data[0] == 0x20) && (event_data[1] == 0x01)) {
                    /*
                     Channel Prefix
                     We only setting this up here for WM_Event2Midi function
                     */
                    if (input_length < 3) goto shortbuf;
                    midi_setup_channelprefix(mdi, event_data[2]);
                    ret_cnt += 3;
                } else if ((event_data[0] == 0x21) && (event_data[1] == 0x01)) {
                    /*
                     Port Prefix
                     We only setting this up here for WM_Event2Midi function
                     */
                    if (input_length < 3) goto shortbuf;
                    midi_setup_portprefix(mdi, event_data[2]);
                    ret_cnt += 3;
                } else if ((event_data[0] == 0x2F) && (event_data[1] == 0x00)) {
                    /*
                     End of Track
                     Deal with this inside calling function
                     We only setting this up here for _WM_Event2Midi function
                     */
                    _WM_midi_setup_endoftrack(mdi);
                    ret_cnt += 2;
                } else if ((event_data[0] == 0x51) && (event_data[1] == 0x03)) {
                    /*
                     Tempo
                     Deal with this inside calling function.
                     We only setting this up here for _WM_Event2Midi function
                     */
                    if (input_length < 5) goto shortbuf;
                    _WM_midi_setup_tempo(mdi, ((event_data[2] << 16) + (event_data[3] << 8) + event_data[4]));
                    ret_cnt += 5;
                } else if ((event_data[0] == 0x54) && (event_data[1] == 0x05)) {
                    if (input_length < 7) goto shortbuf;
                    /*
                     SMPTE Offset
                     We only setting this up here for WM_Event2Midi function
                     */
                    midi_setup_smpteoffset(mdi, (((uint32_t)event_data[3] << 24) + (event_data[4] << 16) + (event_data[5] << 8) + event_data[6]));

                    /*
                     Because this has 5 bytes of data we gonna "hack" it a little
                     */
                    mdi->events[mdi->events_size - 1].event_data.channel = event_data[2];

                    ret_cnt += 7;
                } else if ((event_data[0] == 0x58) && (event_data[1] == 0x04)) {
                    /*
                     Time Signature
                     We only setting this up here for WM_Event2Midi function
                     */
                    if (input_length < 6) goto shortbuf;
                    midi_setup_timesignature(mdi, (((uint32_t)event_data[2] << 24) + (event_data[3] << 16) + (event_data[4] << 8) + event_data[5]));
                    ret_cnt += 6;
                } else if ((event_data[0] == 0x59) && (event_data[1] == 0x02)) {
                    /*
                     Key Signature
                     We only setting this up here for WM_Event2Midi function
                     */
                    if (input_length < 4) goto shortbuf;
                    midi_setup_keysignature(mdi, ((event_data[2] << 8) + event_data[3]));
                    ret_cnt += 4;
                } else {
                    /*
                     Unsupported Meta Event
                     */
                    event_data++;
                    ret_cnt++;
                    if (--input_length && *event_data > 0x7f) {
                        do {
                            if (!input_length) break;
                            tmp_length = (tmp_length << 7) + (*event_data & 0x7f);
                            event_data++;
                            input_length--;
                            ret_cnt++;
                        } while (input_length && *event_data > 0x7f);
                    }
                    if (!input_length) goto shortbuf;
                    tmp_length = (tmp_length << 7) + (*event_data & 0x7f);
                    ret_cnt++;
                    ret_cnt += tmp_length;
                    if (--input_length < tmp_length) goto shortbuf;
                }

            } else if ((channel == 0) || (channel == 7)) {
                /*
                 Sysex Events
                 */
                uint32_t sysex_len = 0;
                uint8_t *sysex_store = NULL;

                if (*event_data > 0x7f) {
                    do {
                        if (!input_length) break;
                        sysex_len = (sysex_len << 7) + (*event_data & 0x7F);
                        event_data++;
                        input_length--;
                        ret_cnt++;
                    } while (input_length && *event_data > 0x7f);
                }
                if (!input_length) goto shortbuf;
                sysex_len = (sysex_len << 7) + (*event_data & 0x7F);
                event_data++;
                ret_cnt++;
                if (--input_length < sysex_len) goto shortbuf;
                if (!sysex_len) break;/* broken file? */

                sysex_store = (uint8_t *) malloc(sizeof(uint8_t) * sysex_len);
                memcpy(sysex_store, event_data, sysex_len);

                if (sysex_store[sysex_len - 1] == 0xF7) {
                    uint8_t rolandsysexid[] = { 0x41, 0x10, 0x42, 0x12 };
                    /* The checksum loop below needs an F7 at index 6 or later
                     * to stop inside the buffer, and the handlers read up to
                     * sysex_store[7]. The shortest Roland message acted on
                     * here (ID, address, data, checksum, F7) is 10 bytes. */
                    if (sysex_len >= 10 && memcmp(rolandsysexid, sysex_store, 4) == 0) {
                        /* For Roland Sysex Messages */
                        /* checksum */
                        uint8_t sysex_cs = 0;
                        uint32_t sysex_ofs = 4;
                        do {
                            sysex_cs += sysex_store[sysex_ofs];
                            if (sysex_cs > 0x7F) {
                                sysex_cs -= 0x80;
                            }
                            sysex_ofs++;
                        } while (sysex_store[sysex_ofs + 1] != 0xf7);
                        sysex_cs = 128 - sysex_cs;
                        /* is roland sysex message valid */
                        if (sysex_cs == sysex_store[sysex_ofs]) {
                            /* process roland sysex event */
                            if (sysex_store[4] == 0x40) {
                                if (((sysex_store[5] & 0xf0) == 0x10) && (sysex_store[6] == 0x15)) {
                                    /* Roland Drum Track Setting */
                                    uint8_t sysex_ch = 0x0f & sysex_store[5];
                                    if (sysex_ch == 0x00) {
                                        sysex_ch = 0x09;
                                    } else if (sysex_ch <= 0x09) {
                                        sysex_ch -= 1;
                                    }
                                    midi_setup_sysex_roland_drum_track(mdi, sysex_ch, sysex_store[7]);
                                } else if ((sysex_store[5] == 0x00) && (sysex_store[6] == 0x7F) && (sysex_store[7] == 0x00)) {
                                    /* Roland GS Reset */
                                    midi_setup_sysex_roland_reset(mdi);
                                }
                            }
                        }
                    } else {
                        /* For non-Roland Sysex Messages */
                        uint8_t gm_reset[] = {0x7e, 0x7f, 0x09, 0x01, 0xf7};
                        uint8_t yamaha_reset[] = {0x43, 0x10, 0x4c, 0x00, 0x00, 0x7e, 0x00, 0xf7};

                        if (sysex_len >= 5 && memcmp(gm_reset, sysex_store, 5) == 0) {
                            /* GM Reset */
                            midi_setup_sysex_gm_reset(mdi);
                        } else if (sysex_len >= 8 && memcmp(yamaha_reset,sysex_store,8) == 0) {
                            /* Yamaha Reset */
                            midi_setup_sysex_yamaha_reset(mdi);
                        }
                    }
                }
                free(sysex_store);
                sysex_store = NULL;
                /*
                event_data += sysex_len;
                */
                ret_cnt += sysex_len;
            } else {
                _WM_GLOBAL_ERROR(WM_ERR_CORUPT, "(unrecognized meta type event)", 0);
                return 0;
            }
            break;

        default: /* Should NEVER get here */
            ret_cnt = 0;
            break;
    }
    if (ret_cnt == 0)
        _WM_GLOBAL_ERROR(WM_ERR_CORUPT, "(missing event)", 0);
    return ret_cnt;

shortbuf:
    _WM_GLOBAL_ERROR(WM_ERR_CORUPT, "(input too short)", 0);
    return 0;
}

