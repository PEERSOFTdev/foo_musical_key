#pragma once

#define IDD_PREFERENCES     101
#define IDD_MANUAL_KEY      102

// Preferences -- existing controls
#define IDC_TAG_NAME        1001
#define IDC_NOTATION        1002

// Manual key dialog controls
#define IDC_KEY_DISPLAY     1010
#define IDC_NOTES_PLAYED    1011
#define IDC_CLEAR_NOTES     1012

// Preferences -- new controls (v1.2.0)
#define IDC_SKIP_EXISTING       1020
#define IDC_AUTO_WRITE          1021
// Tracks analysed at once (combo box: Automatic, 1 .. logical processors)
#define IDC_THREADS             1023
#define IDC_LOAD_PRESET         1025
#define IDC_LOAD_PRESET_BTN     1026

// Custom key code grid: IDC_KEY_CODE_0 .. IDC_KEY_CODE_24
// Slots 0..11 = major keys (key_t 0,2,4,6,8,10,12,14,16,18,20,22)
// Slots 12..23 = minor keys (key_t 1,3,5,7,9,11,13,15,17,19,21,23)
// Slot 24 = silence
#define IDC_KEY_CODE_0      1030
#define IDC_KEY_CODE_1      1031
#define IDC_KEY_CODE_2      1032
#define IDC_KEY_CODE_3      1033
#define IDC_KEY_CODE_4      1034
#define IDC_KEY_CODE_5      1035
#define IDC_KEY_CODE_6      1036
#define IDC_KEY_CODE_7      1037
#define IDC_KEY_CODE_8      1038
#define IDC_KEY_CODE_9      1039
#define IDC_KEY_CODE_10     1040
#define IDC_KEY_CODE_11     1041
#define IDC_KEY_CODE_12     1042
#define IDC_KEY_CODE_13     1043
#define IDC_KEY_CODE_14     1044
#define IDC_KEY_CODE_15     1045
#define IDC_KEY_CODE_16     1046
#define IDC_KEY_CODE_17     1047
#define IDC_KEY_CODE_18     1048
#define IDC_KEY_CODE_19     1049
#define IDC_KEY_CODE_20     1050
#define IDC_KEY_CODE_21     1051
#define IDC_KEY_CODE_22     1052
#define IDC_KEY_CODE_23     1053
#define IDC_KEY_CODE_24     1054

// Static caption labels for the custom key code grid (0..23 = keys, 24 = silence).
// Unique IDs so the whole grid can be hidden/shown as a unit.
#define IDC_KEY_LABEL_0     1060
#define IDC_KEY_LABEL_1     1061
#define IDC_KEY_LABEL_2     1062
#define IDC_KEY_LABEL_3     1063
#define IDC_KEY_LABEL_4     1064
#define IDC_KEY_LABEL_5     1065
#define IDC_KEY_LABEL_6     1066
#define IDC_KEY_LABEL_7     1067
#define IDC_KEY_LABEL_8     1068
#define IDC_KEY_LABEL_9     1069
#define IDC_KEY_LABEL_10    1070
#define IDC_KEY_LABEL_11    1071
#define IDC_KEY_LABEL_12    1072
#define IDC_KEY_LABEL_13    1073
#define IDC_KEY_LABEL_14    1074
#define IDC_KEY_LABEL_15    1075
#define IDC_KEY_LABEL_16    1076
#define IDC_KEY_LABEL_17    1077
#define IDC_KEY_LABEL_18    1078
#define IDC_KEY_LABEL_19    1079
#define IDC_KEY_LABEL_20    1080
#define IDC_KEY_LABEL_21    1081
#define IDC_KEY_LABEL_22    1082
#define IDC_KEY_LABEL_23    1083
#define IDC_KEY_LABEL_24    1084

// Groupbox frame and "Load preset:" caption for the custom key code section.
#define IDC_CUSTOM_GROUPBOX 1085
#define IDC_LOAD_PRESET_CAP 1086
