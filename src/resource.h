//---------------------------------------------------------------------------
// Resource and command ids
//---------------------------------------------------------------------------
#ifndef _RESOURCE_H
#define _RESOURCE_H

//---------------------------------------------------------------------------
// Icons, menus and accelerators
//---------------------------------------------------------------------------
#define IDI_MAINAPP                 1       // the only one that the exe has too

//
// Icons for the image lists.  All of these are files in the default skin, see skin.cpp.
//
// WARNING!  Must be consecutive, and in the same order as the II_* values
//
#define IDI_FIRSTIMAGE              2
#define IDI_MYWINDHAWK              2
#define IDI_MOD                     3
#define IDI_SEARCH                  4
#define IDI_QUEUE                   5
#define IDI_NEWMOD                  6
#define IDI_EDIT                    7
#define IDI_REMOVE                  8
#define IDI_FOLDER                  9
#define IDI_FOLDEROPEN              10
#define IDI_INFO                    11
#define IDI_UPDATE                  12
#define IDI_NEWSEARCH               13
#define IDI_SEARCHFIELD             14
#define IDI_ADDTOQUEUE              15
#define IDI_INSTALL                 16
#define IDI_START                   17
#define IDI_STOP                    18
#define IDI_MOVEUP                  19
#define IDI_MOVEDOWN                20
#define IDI_RETRY                   21
#define IDI_CLEAR                   22
#define IDI_NEWPACK                 23
#define IDI_STAR                    24
#define IDI_STARHALF                25
#define IDI_STAREMPTY               26
#define IDI_COMPILE                 27
#define IDI_NEWS                    28
#define IDI_REFRESH                 29
#define IDI_FORK                    30
#define IDI_LASTIMAGE               30

// These are only for the alerts, there is no II_* value for them
#define IDI_ALERTUPDATES            31
#define IDI_ALERTDONE               32
#define IDI_ALERTFAILED             33

// And these for the status bar
#define IDI_FIRSTSTATUS             34
#define IDI_NOTCONNECTED            34
#define IDI_CONNECTING              35
#define IDI_CONNECTED               36
#define IDI_NOCONNECTION            37
#define IDI_READY                   38
#define IDI_NOTREADY                39
#define IDI_LASTSTATUS              39
#define IDI_LASTICON                39

#define IDB_ABOUT                   1
#define IDB_ALERTUPDATES            2
#define IDB_ALERTDONE               3
#define IDB_ALERTFAILED             4
#define IDB_ADVERT                  5

#define IDR_MAINMENU                10
#define IDR_MAINACCEL               11
#define IDR_PACKMENU                12
#define IDR_MODMENU                 13
#define IDR_FOLDERMENU              14
#define IDR_RESULTMENU              15
#define IDR_CHECKEDMENU             16
#define IDR_SEARCHMENU              17
#define IDR_QUEUEMENU               18
#define IDR_FINISHEDMENU            19
#define IDR_TRAYMENU                20
#define IDR_NEWMOD                  21
#define IDR_DRAFTMENU               22
#define IDR_LICENSE                 23
#define IDR_LICENSEMD4C             24

//---------------------------------------------------------------------------
// Dialogs
//---------------------------------------------------------------------------
#define IDD_SEARCHFORM              20
#define IDD_SETTINGS                22
#define IDD_SETTINGSFORM            23
#define IDD_PACK                    24
#define IDD_PACKSETTINGS            25
#define IDD_COLUMNS                 26
#define IDD_ABOUT                   27
#define IDD_OPT_GENERAL             28
#define IDD_OPT_ADVANCED            29
#define IDD_OPT_ENGINE              30
#define IDD_LOG                     31
#define IDD_INSTALLFILES            32
#define IDD_DETAILS                 33
#define IDD_OPT_LOOK                34
#define IDD_PACKEXPORT              35
#define IDD_PACKINSTALL             36
#define IDD_SOURCE                  37
#define IDD_VERSIONS                38
#define IDD_LICENSE                 39
#define IDD_PACKREVIEW              40
#define IDD_UPDATE                  41

//---------------------------------------------------------------------------
// Strings
//---------------------------------------------------------------------------
#define IDS_APPTITLE                100
#define IDS_MYWINDHAWK              101
#define IDS_SEARCH                  102
#define IDS_QUEUECOUNT              103
#define IDS_FOLDERS                 104
#define IDS_SEARCHFIELD             105
#define IDS_MOREINFO                106
#define IDS_QUEUE                   107
#define IDS_FINISHED                108
#define IDS_SEARCHFOR               109
#define IDS_TITLEFORMAT             110
#define IDS_NEWS                    111
#define IDS_ADVERTISEMENT           112
#define IDS_SEARCHMYMODS            113
#define IDS_MENU                    114

#define IDS_NEWMOD                  120
#define IDS_EDIT                    121
#define IDS_REMOVE                  122
#define IDS_UPDATEALL               123
#define IDS_NEWSEARCH               124
#define IDS_ADDTOQUEUE              125
#define IDS_START                   126
#define IDS_MOVEUP                  127
#define IDS_MOVEDOWN                128
#define IDS_RETRY                   129
#define IDS_CLEARFINISHED           130
#define IDS_STOP                    131
#define IDS_INSTALLNOW              132
#define IDS_NEWPACK                 133
#define IDS_EDITPACK                134
#define IDS_ENABLE                  135
#define IDS_DISABLE                 136
#define IDS_COMPILE                 137
#define IDS_REFRESH                 138
#define IDS_FORK                    139

#define IDS_COL_TITLE               140
#define IDS_COL_AUTHOR              141
#define IDS_COL_VERSION             142
#define IDS_COL_PROCESSES           143
#define IDS_COL_USERS               144
#define IDS_COL_RATING              145
#define IDS_COL_UPDATED             146
#define IDS_COL_STATUS              147
#define IDS_COL_PROGRESS            148
#define IDS_COL_MODS                149
#define IDS_COL_RESULT              150
#define IDS_COL_MOD                 151
#define IDS_COL_SETTING             152
#define IDS_COL_YOURS               153
#define IDS_COL_PACKS               154
#define IDS_COL_FILE                155
#define IDS_COL_MODIFIED            156
#define IDS_COL_FROM                157
#define IDS_COL_RELEASED            158

#define IDS_FOLDER_ALL              160
#define IDS_FOLDER_ENABLED          161
#define IDS_FOLDER_DISABLED         162
#define IDS_FOLDER_UPDATES          163
#define IDS_FOLDER_LOCAL            164
#define IDS_FOLDER_PACKS            165
#define IDS_FOLDER_PACK             166
#define IDS_FOLDER_UPDATESUNKNOWN   167
#define IDS_FOLDER_DRAFTS           168

#define IDS_FACT_ARCHITECTURE       170
#define IDS_FACT_IDENTIFIER         171

#define IDS_TAB_DETAILS             180
#define IDS_TAB_SETTINGS            181
#define IDS_TAB_SOURCE              182
#define IDS_TAB_LOG                 183
#define IDS_TAB_ADVANCED            184
#define IDS_TAB_CHANGELOG           185
#define IDS_TAB_REVIEWS             417
#define IDS_VERSION_LATEST          186
#define IDS_VERSION_NEEDS           187
#define IDS_VERSION_HELD            188
#define IDS_VERSION_BLOCKED         189

#define IDS_QUEUEBUTTON             190
#define IDS_NOSETTINGS              191
#define IDS_NOREADME                193
#define IDS_SOURCEFORMAT            194
#define IDS_BADSETTINGS             195
#define IDS_INSTALLBUTTON           197
#define IDS_CONFIRMREMOVE           198
#define IDS_CONFIRMDELETEPACK       199

#define IDS_ANYAUTHOR               200
#define IDS_NOBROWSER               201
#define IDS_MORECOLUMNS             202
#define IDS_COLUMNSCAPTION          203
#define IDS_LOG_ON                  204
#define IDS_LOADTEXT                205
#define IDS_SAVETEXT                206
#define IDS_NOWINDHAWK              207
#define IDS_NOWINDHAWKDESC          208
#define IDS_NOTANUMBER              209
#define IDS_SAVEDENIED              210
#define IDS_SAVENOMOD               211
#define IDS_SAVETOOLONG             212
#define IDS_SAVEFAILED              213
#define IDS_CONFIRMREMOVELOCAL      214
#define IDS_CONFIRMENABLEONLY       215
#define IDS_PACKSNOTSAVED           216
#define IDS_PACKSNOTLOADED          217
#define IDS_PACKSDAMAGED            218

#define IDS_STATUS_MODS             220
#define IDS_STATUS_FOUND            221
#define IDS_STATUS_QUEUE            222
#define IDS_STATUS_NOUPDATES        223
#define IDS_STATUS_ENGINE           224
#define IDS_STATUS_INSTALLING       225
#define IDS_STATUS_QUEUEREADY       229
#define IDS_STATUS_FOUNDCHECKED     230
#define IDS_STATUS_MODSCHANGED      231
#define IDS_STATUS_UPDATESUNKNOWN   232
#define IDS_STATUS_CHECKING         233
#define IDS_STATUS_UPDATES          234
#define IDS_STATUS_ENGINESTOPPED    235
#define IDS_STATUS_NOWINDHAWK       236

#define IDS_STATE_INSTALLED         242
#define IDS_STATE_QUEUED            243
#define IDS_STATE_WAITING           244
#define IDS_STATE_INSTALLING        245
#define IDS_STATE_UPDATE            246
#define IDS_RESULT_COMPLETED        247
#define IDS_RESULT_FAILED           248
#define IDS_RESULT_NODOWNLOAD       300
#define IDS_RESULT_DAMAGED          301
#define IDS_RESULT_UNSUPPORTED      302
#define IDS_RESULT_TOOOLD           303
#define IDS_RESULT_NOWINDHAWK       304
#define IDS_RESULT_DENIED           305
#define IDS_RESULT_NOFILE           306
#define IDS_RESULT_NOTAMOD          307
#define IDS_RESULT_BADID            308
#define IDS_RESULT_BADPROCESSES     309
#define IDS_RESULT_BADVERSION       310
#define IDS_RESULT_BADSETTINGS      311
#define IDS_RESULT_OTHERID          312
#define IDS_RESULT_IDTAKEN          313
#define IDS_RESULT_NOCOMPILER       314
#define IDS_RESULT_NOTCOMPILED      315
#define IDS_RESULT_NODEVTOOLS       317
#define IDS_STATE_COMPILING         316
#define IDS_STATE_HELD              368
#define IDS_STATE_BLOCKED           318
#define IDS_MODBLOCKED              319
#define IDS_CREDITS                 369
#define IDS_LICENSEMD4C             370
#define IDS_BADDEFAULTSKIN          376
#define IDS_ADDELEMENT              377
#define IDS_STATUS_NOTCONNECTED     371
#define IDS_STATUS_CONNECTING       372
#define IDS_STATUS_CONNECTED        373
#define IDS_STATUS_NOCONNECTION     374
#define IDS_STATUS_ONEUPDATE        375

#define IDS_PACK_ON                 250
#define IDS_PACK_OFF                251
#define IDS_PACK_PARTLYON           252
#define IDS_PACK_EMPTY              253
#define IDS_PACK_ONMODIFIED         254
#define IDS_PACK_MODS               255
#define IDS_PACK_CHANGED            256
#define IDS_PACK_QUESTION           257
#define IDS_VALUE_BLANK             258
#define IDS_PACK_MISSING            259
#define IDS_PACK_MISSINGMOD         276
#define IDS_PACK_NOTINSTALLED       277
#define IDS_PACK_VERSIONBY          278
#define IDS_PACK_NOCATALOG          279

#define IDS_ADV_LOGGING             260
#define IDS_ADV_LOGGINGDESC         261
#define IDS_ADV_LOGNONE             262
#define IDS_ADV_LOGMOD              263
#define IDS_ADV_LOGDETAILED         264
#define IDS_ADV_MODSETTINGS         265
#define IDS_ADV_MODSETTINGSDESC     266
#define IDS_ADV_INVALIDDATA         267
#define IDS_ADV_INCLUDE             268
#define IDS_ADV_INCLUDEDESC         269
#define IDS_ADV_EXCLUDE             270
#define IDS_ADV_EXCLUDEDESC         271
#define IDS_ADV_CUSTOMONLY          272
#define IDS_ADV_CUSTOMONLYDESC      273
#define IDS_ADV_PATTERNS            274
#define IDS_ADV_PATTERNSDESC        275
#define IDS_ADV_USER                226
#define IDS_ADV_USERDESC            227

#define IDS_OPTIONS                 280
#define IDS_LOG_NONE                281
#define IDS_LOG_ERROR               282
#define IDS_LOG_VERBOSE             283
#define IDS_OPT_NOTASK              284
#define IDS_TRAYTIP                 285
#define IDS_TRAYFIRSTTIP            286
#define IDS_LOG_BUSY                287
#define IDS_LOG_LOST                288

#define IDS_INSTALLFILES            320
#define IDS_MODFILTER               321
#define IDS_TOOMANYFILES            322
#define IDS_FILE_NEW                323
#define IDS_FILE_REPLACES           324
#define IDS_FILE_SAMEID             325
#define IDS_FILE_QUEUED             326
#define IDS_NOTINSTALLED            327
#define IDS_DRAFTNOTSAVED           328
#define IDS_OLDDRAFT                329
#define IDS_NOEDITOR                330
#define IDS_OPT_BADEDITOR           331
#define IDS_PROGRAMFILTER           332

#define IDS_DRAFT_NEW               333
#define IDS_DRAFT_CHANGED           334
#define IDS_CONFIRMDELETEDRAFT      335
#define IDS_DRAFTNOTDELETED         336
#define IDS_DISABLEORIGINAL         337
#define IDS_FORKFAILED              338

#define IDS_DEFAULTSKIN             339

#define IDS_PACKFILTER              349
#define IDS_PACK_NOTHINGTOEXPORT    350
#define IDS_PACK_HASPATHS           351
#define IDS_PACK_NOTEXPORTED        352
#define IDS_PACK_NOTONWEB           353
#define IDS_PACK_NOTAPACK           354
#define IDS_PACK_NOTIMPORTED        355
#define IDS_PACK_NOSOURCE           356
#define IDS_PACK_WRONGID            357
#define IDS_PACK_FROMWEB            358
#define IDS_PACK_FROMFILE           359

#define IDS_ALERT_UPDATESTITLE      360
#define IDS_ALERT_UPDATES           361
#define IDS_ALERT_DONETITLE         362
#define IDS_ALERT_DONE              363
#define IDS_ALERT_DONEMANY          364
#define IDS_ALERT_FAILEDTITLE       365
#define IDS_ALERT_FAILED            366
#define IDS_ALERT_FAILEDMANY        367

#define IDS_PACK_BYLINE             378
#define IDS_PACK_NODESC             379
#define IDS_PACK_IMPORTOF           380
#define IDS_PACK_ISNEW              381
#define IDS_PACK_ISNEWER            382
#define IDS_PACK_ISSAME             383
#define IDS_PACK_ISOLDER            384
#define IDS_PACK_OTHERAUTHOR        385
#define IDS_PACK_ADDED              386
#define IDS_PACK_TAKENOUT           387
#define IDS_UPGRADE                 388
#define IDS_REPLACE                 389
#define IDS_INSTALLWINDHAWK         390
#define IDS_GETWINDHAWK             391
#define IDS_NEWWINDHAWK             392

#define IDS_UPDATE_CHECKING         400
#define IDS_UPDATE_LATEST           401
#define IDS_UPDATE_INSTALL          402
#define IDS_UPDATE_GET              403
#define IDS_UPDATE_DOWNLOADING      404
#define IDS_UPDATE_NOTCHECKED       405
#define IDS_UPDATE_NOTDOWNLOADED    406
#define IDS_UPDATE_DAMAGED          407
#define IDS_UPDATE_NOTINSTALLED     408
#define IDS_UPDATE_CANCEL           409
#define IDS_UPDATE_NO               410
#define IDS_UPDATE_CLOSE            411

#define IDS_NEWS_MODS               340
#define IDS_NEWS_APP                341
#define IDS_NEWS_FAILED             342
#define IDS_NEWS_BYLINE             343
#define IDS_NEWS_DATE               344
#define IDS_NEWS_MORE               345
#define IDS_STATUS_NEWS             346
#define IDS_STATUS_NONEWS           347

#define IDS_LOADING                 290
#define IDS_SOURCEFAILED            291
#define IDS_CATALOGLOADING          292
#define IDS_CATALOGFAILED           293
#define IDS_CATALOGSTOPPED          294
#define IDS_NORESULTS               295
#define IDS_STATUS_NOCATALOG        296
#define IDS_CHANGELOGFAILED         298
#define IDS_VERSIONSFAILED          299
#define IDS_REVIEWSFAILED           412
#define IDS_REVIEW_BYLINE           413
#define IDS_REVIEW_HELPFUL          414
#define IDS_REVIEW_HELPFULONE       415
#define IDS_REVIEW_WRITE            416
#define IDS_PANE_LEFT               418
#define IDS_PANE_RIGHT              419
#define IDS_PANE_TOP                420
#define IDS_PANE_BOTTOM             421
#define IDS_PANE_SIDELEFT           422     // same order as the IDM_PANE_* values
#define IDS_PANE_SIDERIGHT          423
#define IDS_PANE_INFOLEFT           424
#define IDS_PANE_INFORIGHT          425
#define IDS_PANE_INFOTOP            426
#define IDS_PANE_INFOBOTTOM         427

//---------------------------------------------------------------------------
// Controls
//---------------------------------------------------------------------------
#define IDC_REBAR                   300
#define IDC_PLACES                  301
#define IDC_TOOLS                   302
#define IDC_QUICKSEARCH             303
#define IDC_STATUSBAR               304
#define IDC_TREE                    305
#define IDC_LIST                    306
#define IDC_FINISHEDLIST            307
#define IDC_TABS                    308
#define IDC_PACKLIST                309
#define IDC_MENUBAR                 310
#define IDC_DRAFTLIST               311

#define IDC_SEARCHICON              320
#define IDC_SEARCHHEADING           321
#define IDC_SEARCHTEXT              322
#define IDC_SORTPOPULARTOP          323     // the sort orders must be consecutive
#define IDC_SORTTRENDING            324
#define IDC_SORTPOPULAR             325
#define IDC_SORTTOPRATED            326
#define IDC_SORTNEWEST              327
#define IDC_SORTUPDATED             328
#define IDC_SEARCHAUTHOR            329
#define IDC_HIDEINSTALLED           330

#define IDC_SETTINGSTEXT            361
#define IDC_RESETSETTINGS           362
#define IDC_APPLYSETTINGS           363

#define IDC_PACKNAME                380
#define IDC_PACKMODS                381
#define IDC_PACKQUESTION            382
#define IDC_PACKCHANGES             383
#define IDC_PACKAUTHOR              384
#define IDC_PACKVERSION             385
#define IDC_PACKDESC                386
#define IDC_PACKTITLE               387
#define IDC_SETTINGVALUE            388

#define IDC_COLUMNS                 390
#define IDC_COLUMNUP                391
#define IDC_COLUMNDOWN              392
#define IDC_RESETCOLUMNS            393

#define IDC_OPT_LANGUAGE            400
#define IDC_OPT_UPDATES             401
#define IDC_OPT_DEVMODE             402
#define IDC_OPT_HIDETRAY            403
#define IDC_OPT_COMPILE             404
#define IDC_OPT_ELEVATION           405
#define IDC_OPT_TOOLKIT             406
#define IDC_OPT_DELAY               407
#define IDC_OPT_DELAYSPIN           408
#define IDC_OPT_APPLOGGING          409
#define IDC_OPT_ENGINELOGGING       410
#define IDC_OPT_EXCLUDE             411
#define IDC_OPT_CRITICAL            412
#define IDC_OPT_INCOMPATIBLE        413
#define IDC_OPT_GAMES               414
#define IDC_OPT_INCLUDELABEL        415
#define IDC_OPT_INCLUDE             416
#define IDC_OPT_TRAY                417
#define IDC_OPT_EDITOR              418
#define IDC_OPT_BROWSEEDITOR        419
#define IDC_LOGTEXT                 420
#define IDC_LOGSTATE                421
#define IDC_CLEARLOG                422

#define IDC_OPT_STARTVIEW           423
#define IDC_OPT_COMPACT             424
#define IDC_OPT_SKIN                425
#define IDC_OPT_OPENSKINS           426
#define IDC_OPT_PREVIEW             427
#define IDC_OPT_ALERTS              428
#define IDC_OPT_HIDEAD              429

#define IDC_FILES                   430
#define IDC_DETAILSMOD              431
#define IDC_DETAILSRESULT           432
#define IDC_DETAILSTEXT             433
#define IDC_ABOUTTITLE              434
#define IDC_VIEWSOURCE              435
#define IDC_SOURCETEXT              436
#define IDC_VERSIONMOD              437
#define IDC_VERSIONS                438
#define IDC_ABOUTICON               439
#define IDC_LICENSE                 440
#define IDC_LICENSETEXT             441
#define IDC_OPT_MENU                442
#define IDC_OPT_ARTPREVIEW          443
#define IDC_OPT_SKINLICENSE         444
#define IDC_OPT_APPUPDATES          445
#define IDC_UPDATETEXT              446
#define IDC_UPDATEPROGRESS          447
#define IDC_UPDATESKIP              448
#define IDC_UPDATEPAGE              449
#define IDC_OPT_STARTUP             450

//---------------------------------------------------------------------------
// Commands
//
// Every command has a string with the same id.  It is used for the tooltip
// and for the status bar help while a menu is open.
//---------------------------------------------------------------------------
#define IDM_FIRST                   1000

#define IDM_FILE_NEWMOD             1000
#define IDM_FILE_NEWSEARCH          1001
#define IDM_FILE_CLOSE              1002
#define IDM_FILE_EXIT               1003
#define IDM_TRAY_OPEN               1004
#define IDM_FILE_INSTALL            1005

#define IDM_VIEW_NEWS               1009    // same order as the VIEW_* values
#define IDM_VIEW_MODS               1010
#define IDM_VIEW_SEARCH             1011
#define IDM_VIEW_QUEUE              1012
#define IDM_VIEW_LEFTPANE           1013
#define IDM_VIEW_MOREINFO           1014
#define IDM_VIEW_STATUSBAR          1015
#define IDM_VIEW_COLUMNS            1016
#define IDM_VIEW_REFRESH            1017
#define IDM_VIEW_MENUBAR            1018
#define IDM_VIEW_COMPACT            1019

#define IDM_MOD_TOGGLE              1020
#define IDM_MOD_EDIT                1021
#define IDM_MOD_REMOVE              1022
#define IDM_MOD_QUEUE               1023
#define IDM_MOD_INSTALL             1024

//
// The same two for the selected mod, no matter what is checked in the list.
// Used by the More Info pane and the shortcut menu.
//
#define IDM_INFO_QUEUE              1025
#define IDM_INFO_INSTALL            1026
#define IDM_MOD_UPDATE              1027
#define IDM_MOD_COMPILE             1028
#define IDM_MOD_FORK                1029

#define IDM_TOOLS_CHECKUPDATES      1030
#define IDM_TOOLS_UPDATEALL         1031
#define IDM_TOOLS_OPTIONS           1032
#define IDM_MOD_VERSIONS            1033
#define IDM_MOD_HOLD                1034
#define IDM_VIEW_ADVERT             1035

#define IDM_QUEUE_START             1040
#define IDM_QUEUE_MOVEUP            1041
#define IDM_QUEUE_MOVEDOWN          1042
#define IDM_QUEUE_REMOVE            1043
#define IDM_QUEUE_RETRY             1044
#define IDM_QUEUE_CLEAR             1045
#define IDM_QUEUE_STOP              1046
#define IDM_QUEUE_DETAILS           1047

#define IDM_SEARCH_NOW              1050
#define IDM_SEARCH_STOP             1051

#define IDM_HELP_DISCUSS            1061
#define IDM_HELP_ABOUT              1062
#define IDM_HELP_UPDATE             1063

#define IDM_PACK_NEW                1070
#define IDM_PACK_EDIT               1071
#define IDM_PACK_DELETE             1072
#define IDM_PACK_ENABLE             1073
#define IDM_PACK_DISABLE            1074
#define IDM_PACK_ENABLEONLY         1075
#define IDM_PACK_UPDATE             1076
#define IDM_PACK_RESTORE            1077
#define IDM_PACK_OPEN               1078
#define IDM_PACK_NEWWITHMOD         1079
#define IDM_PACK_INSTALL            1080
#define IDM_PACK_EXPORT             1081
#define IDM_PACK_IMPORT             1082

// Each of these plus one of the PS_* values.  The first one only has two of them.
#define IDM_PANE_SIDE               1084
#define IDM_PANE_INFO               1086
#define IDM_PANE_LAST               1089

// One for every modpack, in the shortcut menu for a mod.  These have no string.
#define IDM_PACK_FIRST              1100
#define IDM_PACK_LAST               1199

#define IDM_LAST                    1199

// The buttons of the menu bar.  These are not commands.
#define IDM_MENUBARFIRST            1200

#ifndef IDC_STATIC
#define IDC_STATIC                  (-1)
#endif  // IDC_STATIC

#endif  // _RESOURCE_H
