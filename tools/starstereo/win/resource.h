/* RESOURCE.H -- StarStereo 93 for Windows: the commands and resources' numbers */
#define IDI_STAR      1
#define IDR_MENU      100
#define IDR_ACCEL     101

#define IDM_OPEN      1001
#define IDM_SAVEBMP   1002
#define IDM_EXPORT    1005
#define IDM_PRINT     1003
#define IDM_EXIT      1004
#define IDM_COPY      1010
#define IDM_PASTE     1011                /* Ctrl+V: into the cell, the table's cells, or (the net) a new layer */
#define IDM_PASTELAYER 1012               /* Edit > Paste as a new layer */
#define IDM_TCOPYALL  1013                /* the table's menu: Copy the whole table */
#define IDM_LIVE      1014                /* File > Let other programs drive this window (LIVE.C) */
#define IDM_POINTS    1020
#define IDM_CIRCLES   1021
#define IDM_STATS     1022
#define IDM_TOOLBAR   1023
#define IDM_STATUSBAR 1024
#define IDM_NET       1025
#define IDM_SCHMIDT   1030
#define IDM_WULFF     1031
#define IDM_PROJ      1032
#define IDM_COFF      1040
#define IDM_KAMB      1041
#define IDM_PCT       1042
#define IDM_CNEXT     1043
#define IDM_MKAMB     1044
#define IDM_KERNEL    1045
#define IDM_KALSBEEK  1086
#define IDM_CLEVELS   1046
#define IDM_CFILL     1047
#define IDM_CSPHERE   1048
#define IDM_OFPLANES  1050
#define IDM_OFLINES   1051
#define IDM_REPORT    1052
#define IDM_CASCADE   1060
#define IDM_TILE      1061
#define IDM_ARRANGE   1062
#define IDM_KEYS      1070
#define IDM_ABOUT     1071
#define IDM_FIRSTCHILD 2000

#define IDS_READY     1

#define IDM_ADD       1006
#define IDM_LPROPS    1080
#define IDM_LVIS      1081
#define IDM_LUP       1082
#define IDM_LDOWN     1083
#define IDM_LREMOVE   1084
#define IDM_LPROPWIN  1085

#define IDD_LAYER     200
#define IDC_NAME      201
#define IDC_COLOUR    202
#define IDC_POINTS    203
#define IDC_STATS     204
#define IDC_GC0       205
#define IDC_GC1       206
#define IDC_GCA       207
#define IDC_C0        208
#define IDC_C1        209
#define IDC_C2        210
#define IDC_C3        211
#define IDC_C4        212
#define IDC_C5        213                 /* (right after C2: one radio group) */
#define IDC_SLIP      364
#define IDC_PTAX      365
#define IDC_INTEXT    309

#define IDM_TABLE     1090
#define IDM_UNDO      1091
#define IDM_REDO      1092
#define IDM_TINSERT   1100
#define IDM_TDELETE   1101
#define IDM_TSELECT   1102
#define IDM_TADDCOL   1103
#define IDM_TRENAME   1104
#define IDM_TDELCOL   1105

#define IDD_COLUMN    220
#define IDC_CNAME     221
#define IDC_CTYPE     222
#define IDC_CDEC      223

#define IDM_SELALL    1110
#define IDM_SELNONE   1111
#define IDM_SELINV    1112
#define IDM_SELEXPR   1113
#define IDM_SELLAYER  1114
#define IDM_SELSET    1115
#define IDM_SELDEL    1116
#define IDM_CONE5     1120
#define IDM_CONE10    1121
#define IDM_CONE15    1122
#define IDM_CONE20    1123
#define IDM_CONE30    1124
#define IDM_BAND10    1125
#define IDM_BAND20    1126

#define IDD_SELEXPR   240
#define IDC_EXPR      241
#define IDC_MSET      242
#define IDC_MADD      243
#define IDC_MSUB      244
#define IDD_SETCOL    250
#define IDC_SCOL      251
#define IDC_SVAL      252
#define IDM_SMOOTH    1130

#define IDM_NEW       1140
#define IDM_SAVEDOC   1141
#define IDM_SAVEDOCAS 1142
#define IDM_SAVECSV   1143
#define IDM_RECENT0   1150
#define IDD_MAP       260
#define IDC_MDIR      261
#define IDC_MDIP      262
#define IDC_MTYPE     263
#define IDC_MLABEL    264
#define IDC_MDD       265
#define IDC_MSTRIKE   266
#define IDC_MPLANES   267
#define IDC_MLINES    268
#define IDM_CORE      1160
#define IDD_CORE      270
#define IDC_CALPHA    271
#define IDC_CBETA     272
#define IDC_CGAMMA    273
#define IDC_CBOH      274
#define IDC_CTOH      275
#define IDC_CPLANES   276
#define IDC_CLINES    277
#define IDC_CSTRAIGHT 278
#define IDC_CAZI      279
#define IDC_CPL       280
#define IDC_CCOLS     281
#define IDC_CHAZI     282
#define IDC_CHDIP     283
#define IDC_CSURVEY   284
#define IDC_CSVFILE   285
#define IDC_CSVINFO   286
#define IDC_CHOLE     287
#define IDC_CDEPTH    288
#define IDM_FOLD      1161
#define IDM_BLIND     1162
#define IDM_GEOM      1163
#define IDM_ROTATE    1164
#define IDM_CLEAROV   1165
#define IDD_GEOM      280
#define IDC_GOP       281
#define IDC_GL1       282
#define IDC_GL2       283
#define IDC_GL3       284
#define IDC_GE1       285
#define IDC_GE2       286
#define IDC_GE3       287
#define IDC_GRES      288
#define IDC_GDRAW     289
#define IDD_ROT       290
#define IDC_RAXIS     291
#define IDC_RUNTILT   292
#define IDC_RLEVEL    293
#define IDC_RDECL     294
#define IDC_RL1       295
#define IDC_RE1       296
#define IDC_RL2       297
#define IDC_RE2       298
#define IDD_BLIND     300
#define IDC_BAZI      301
#define IDC_BPL       302
#define IDC_BALPHA    303
#define IDM_WEIGHTS   1166
#define IDM_CONE      1167
#define IDD_WEIGHTS   310
#define IDC_WCOL      311
#define IDC_WLINE     312
#define IDC_WCAP      313
#define IDC_WTERZ     314
#define IDD_SETS      320
#define IDC_SEM       321
#define IDC_SEMK      322
#define IDC_SKM       323
#define IDC_SK        324
#define IDC_SSPLIT    325
#define IDD_SPLIT     330
#define IDC_SPCOL     331
#define IDD_TEXT      340
#define IDC_TEXT      341
#define IDM_SETS      1168
#define IDM_SPLIT     1169
#define IDM_COMPARE   1170
#define IDD_COMPARE   350
#define IDC_CMPCOL    351
#define IDC_CMPA      352
#define IDC_CMPB      353
#define IDM_SPACING   1171
#define IDM_KENT      1172
#define IDM_BINGHAM   1173
#define IDM_FAULTS    1174
#define IDM_DIHEDRA   1175
#define IDM_SLIP      1176
#define IDM_PTAXES    1177
#define IDM_STRESS    1178
#define IDM_LGROUP    1179                /* the layer tree: a new group with this layer */
#define IDM_LOUT      1180                /* ... this layer out of its group */
#define IDM_GRENAME   1181
#define IDM_GUNGROUP  1182
#define IDM_GSHOW     1183
#define IDM_GHIDE     1184
#define IDM_TEND      1185
#define IDM_MOHR      1186
#define IDM_STRESSOPT 1187
#define IDM_PHASES    1188
#define IDM_KIN       1189
#define IDM_ROSE      1190
#define IDM_HIST      1191
#define IDM_UNC       1192
#define IDM_SAVEREP   1193
#define IDM_RUNSCRIPT 1204
#define IDM_REPTPL    1205
#define IDM_NSELECT   1210                /* the mouse on the net: select (the lasso), measure, rotate */
#define IDM_NMEASURE  1211
#define IDM_NROTATE   1212
#define IDM_MCLEAR    1213                /* the measurement: cleared; as a layer; kept drawn; the layer turned */
#define IDM_MPLANE    1214
#define IDM_MPOLE     1215
#define IDM_MENDS     1216
#define IDM_MAXIS     1217
#define IDM_MKEEP     1218
#define IDM_NRESET    1219                /* the view: north up again */
#define IDM_MSNAP     1220                /* a measurement's ends snapped to the data near them (or not) */
#define IDM_NLOOK     1221                /* the view turned to look down a direction (a datum, if one is there) */
#define IDM_LAYERS    1194
#define IDM_RACCOUNT  1195
#define IDM_RSHOW     1196
#define IDM_RNOTES    1197
#define IDM_RREMOVE   1198
#define IDM_CONSOLE   1199
#define IDM_RREPORT   1200
#define IDM_PROPS     1201
#define IDM_FLOATTOG  1202
#define IDM_ASSOC     1203
#define IDM_INSTALL   1206
#define IDM_SCRRUN0   1600                /* Scripts: the last five run (1600-1604, SCRIPTS.C) */
#define IDM_SCRRUNSEP 1605
#define IDM_SCRIPT0   1610                /* Scripts: My scripts and Examples, one each (1610-1689) */
#define IDM_SCRMY     1690
#define IDM_SCREX     1691
#define IDM_SCRNONE   1692
#define IDM_SCRDIR    1693                /* File > Install StarStereo on this computer (a copy not installed) */
#define IDD_PKIN      460
#define IDD_PROSE     461
#define IDD_PHIST     462
#define IDD_PUNC      463
#define IDD_PLAYER    464
#define IDD_CLEVELS   465
#define IDC_LV0       304
#define IDC_LV1       305
#define IDC_LV2       306
#define IDC_LV3       307
#define IDC_LVOWN     308
#define IDC_LVFILL    315
#define IDC_LVUNIT    316
#define IDD_NOTES     450
#define IDC_NOTES     451
#define IDD_UNC       440
#define IDC_UAZ       441
#define IDC_UDIP      442
#define IDC_UDR       443
#define IDC_U0        444                 /* (U0..U2 one radio group: drawn -- nothing, the answers' clouds, and each reading's) */
#define IDC_U1        445
#define IDC_U2        446
#define IDD_ROSE      400
#define IDD_HIST      410
#define IDC_R0        420                 /* (R0..R2 one radio group: strike, dip direction, trend -- RS_) */
#define IDC_R1        421
#define IDC_R2        422
#define IDC_RW        423
#define IDC_RO        424
#define IDC_RBI       425
#define IDC_RAR       426
#define IDC_RWT       427
#define IDC_RSM       428
#define IDC_H0        429                 /* (H0..H2: dip, plunge, rake -- HS_) */
#define IDC_H1        430
#define IDC_H2        431
#define IDC_HW        432
#define IDC_RF0       433                 /* (RF0..RF2: the rose's fill -- solid, hatched, outline: RF_) */
#define IDC_RF1       434
#define IDC_RF2       435
#define IDC_HF0       436                 /* (HF0..HF2: the histogram's) */
#define IDC_HF1       437
#define IDC_HF2       438
#define IDD_KIN       390
#define IDC_KFACE     372
#define IDC_KPHI      373
#define IDC_KLAT      374
#define IDC_KNOLIM    375
#define IDC_K0        376                 /* (K0..K3 one radio group: what's drawn -- none, planar, wedge, toppling: KM_) */
#define IDC_K1        377
#define IDC_K2        378
#define IDC_K3        379
#define IDC_KTLAT     3790                /* (flexural toppling's own lateral limits) */
#define IDD_INSTALL   3800                /* STAR93 /INSTALL (INSTALL.C) */
#define IDC_IDEST     3801
#define IDC_IDOS      3802
#define IDC_IGROUP    3803
#define IDC_INOTE     3804
#define IDC_IDESK     3805
#define IDC_IASSOC    3806
#define IDC_IRUN      3807
#define IDD_TEND      380
#define IDC_S1MAG     366
#define IDC_S3MAG     367
#define IDC_PF        368
#define IDC_T0        369                 /* (T0..T2 one radio group: off, slip, dilation) */
#define IDC_T1        370
#define IDC_T2        371
#define IDD_GNAME     370
#define IDD_SPACING   360
#define IDC_SPSET     361
#define IDC_SPPOS     362
#define IDC_SPLINE    363
